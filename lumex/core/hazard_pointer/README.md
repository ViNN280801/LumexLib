# LumexHazardPointer: hazard pointers from C++11 {#lumex_hazard_pointer}

`lumex::core::hazard_pointer` (target `lumex::hazard_pointer`) provides `hazard_pointer`, `hazard_pointer_obj_base<T, D>`, `make_hazard_pointer` and `swap` from C++11 on. These operations follow the [C++26 draft N5050](https://github.com/cplusplus/draft/blob/n5050/source/threads.tex#L12373-L12494), section `[saferecl.hp]`. The batch functions `make_hazard_pointer_batch` and `clear_hazard_pointer_batch` follow P3428R4, adopted for the next working draft in [N5055, LWG Poll 9](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/n5055.html).

```cpp
#include "lumex/core/hazard_pointer/LumexHazardPointer"

namespace hp = lumex::core::hazard_pointer;

struct Config : hp::hazard_pointer_obj_base<Config>
{
  int limit = 0;
};

std::atomic<Config *> g_config (new Config);

int read_limit ()
{
  hp::hazard_pointer holder = hp::make_hazard_pointer ();
  Config *config = holder.protect (g_config); // announced, validated
  return config->limit;                       // safe: nobody deletes it
}

void reload (Config *fresh)
{
  Config *old = g_config.exchange (fresh);
  old->retire (); // deleted once no hazard pointer protects it
}
```

## Origin

Hazard pointers use Maged M. Michael's technique (2004). A reader announces an address in a single-writer slot, issues a fence and checks that the shared pointer still names the object. The thread that removed the object hands it to the domain, which deletes it only when no slot holds its address. The engine draws on designs from Folly, the libc++ proposal and libcds. `THIRD-PARTY-NOTICES.md` credits the designs.

## Headers

| Header | Contents |
| --- | --- |
| `lumex/core/hazard_pointer/LumexHazardPointer` | Umbrella: everything below |
| `base/LumexHazardPointerObjBase.hpp` | `hazard_pointer_obj_base<T, D>`, `is_hazard_protectable<T>` |
| `holder/LumexHazardPointerHolder.hpp` | `hazard_pointer`, `make_hazard_pointer`, `swap`, `clean_up` |
| `holder/LumexHazardPointerBatch.hpp` | `make_hazard_pointer_batch`, `clear_hazard_pointer_batch` |
| `engine/LumexHazardPointerEngine.hpp` | Slots, nodes, the exported entry points, the reader fence, the contract checks |
| `engine/LumexHazardPointerDomain.cpp` | The compiled engine: slot pool, thread caches, retired lists, passes |

## Interface

The names are in `lumex::core::hazard_pointer` and nowhere else (`LumexHazardPointerGlobalNames` checks that the module declares nothing globally). A class named like its namespace is legal; write `hp::hazard_pointer` after a namespace alias, or a `using` declaration.

| Name | Notes |
| --- | --- |
| `hazard_pointer` | Move-only owner of one hazard slot; one pointer in size; default and moved-from are empty |
| `empty ()` | `[[nodiscard]]` |
| `protect (src)` | Loads `src` (relaxed), then `try_protect` until it holds; `[[nodiscard]]` |
| `try_protect (ptr, src)` | Announce, fence, reload with `acquire`, compare; on failure `ptr` is the new value and nothing is protected |
| `reset_protection (ptr)`, `reset_protection ()` | End the old protection and start one without checking a source (the caller must ensure safety); a null pointer ends it |
| `swap`, free `swap` | Exchange the slots; no protection starts or ends |
| `make_hazard_pointer ()` | The only call that may throw (`std::bad_alloc` when a block of slots cannot be allocated) |
| `make_hazard_pointer_batch (span)`, `clear_hazard_pointer_batch (span)` | All or nothing; the span is `lumex::core::span::view::span`, which converts from `std::span` |
| `hazard_pointer_obj_base<T, D = std::default_delete<T>>` | `retire (D d = D ())`, `noexcept`; copy and move make a fresh, not retired node; assignment leaves the node alone |
| `is_hazard_protectable<T>` (own classes) | exactly one public, non-virtual base `hazard_pointer_obj_base<T, D>`; cv is ignored |
| `clean_up ()` (extension) | Wait for outstanding deferred passes and reclaim unprotected retired objects. Returns immediately inside a pass. |
| `reclaim_or_retire (D d = D ())` (extension, member of `hazard_pointer_obj_base`) | Scans the hazard slots for this one object: reclaims it now when no slot names it (returns `true`, the deleter has run), else retires it like `retire` (returns `false`); `noexcept` |

Extension overloads of the module's own `hazard_pointer` (not in the standard):

| Member | Notes |
| --- | --- |
| `try_protect (ptr, source, filter)` | `source ()` loads the shared word (any ordering the structure needs, for example `seq_cst`) and `filter (word)` returns the `T *` it stands for, so tagged or packed words work |
| `protect (source, filter)` | the same, looped |

A hazard-protectable type `T` has exactly one public non-virtual base `hazard_pointer_obj_base<T, D>` and no base of any other specialization of that template. `try_protect`, `reset_protection (ptr)` and `retire` check this at compile time. The slot holds the address of the node inside that base, so a nonzero offset in a multiply inherited object works.

The candidate can expire between the initial load and the announcement. Until validation the reader treats it only as an address. It adds the retire node's byte offset to form the slot key. Only the pointer from the validating load is returned, including when another object has reused the same address. The caller's source and filter must also avoid accessing an unprotected candidate.

This calculation requires flat addresses and a target where copying and comparing a stale address preserves its bits. On targets using the Itanium C++ ABI the compiler converts a pointer to the node member to a pointer to a member of `T`. Its representation is the byte offset ([Itanium C++ ABI, section 2.3.1](https://itanium-cxx-abi.github.io/cxx-abi/abi.html#member-pointers)). MSVC uses the fully qualified inherited member in `__builtin_offsetof`. On the Microsoft ABI, clang-cl must determine the remaining size of complete storage after the compiler's base adjustments with `__builtin_object_size`. Its argument is unevaluated. Both paths allow `T` to hide the member name. Both retirement functions check the key against the actual node address while the object is alive.

Use `swap` or move the holder to transfer an existing protection without changing its slot. A scan can read the destination slot before a `reset_protection (ptr)` and read the source slot after it was cleared. When changing slots, validate against the shared source with `try_protect` or independently prevent reclamation.

## One implementation on every standard

The module uses its own types and reclamation domain in every language mode. Keep each object and all its readers in the same domain. Migrating to the C++26 API also requires adapting callers that use the trait, batch functions, callable-source overloads, `clean_up ()` or `reclaim_or_retire ()`.

## The protocol

The reader stores the node address in its slot with release ordering, calls `engine::reader_fence (slot)`, then loads the source with acquire ordering. A mismatch clears the slot with another release store. Each validator uses an acquire-release read-modify-write (RMW) on a private word in the slot's cache line. The owner still has exclusive write access to the slot value.

Unlink the object from every source through which readers can reach it. Each removing write must happen before retirement. A different thread can retire the object after a synchronized handoff. For the callable-source extension, the validation must actually load the shared word with at least acquire ordering. A cached value cannot validate a candidate.

### Why a scan cannot miss a protection

Consider a retirement and any scan deciding whether to reclaim its object, including the immediate scan. Retirement precedes the scan in the same thread or reaches it through a release push and an acquire exchange on a retired list. Every intervening head update is an RMW, so the exchange acquires the release sequence of every push it takes. Requeueing and taking a protected node repeats this ordering.

[N5050, protection epochs](https://github.com/cplusplus/draft/blob/n5050/source/threads.tex#L12394-L12456) gives two reasons to delay reclamation.

1. If an epoch begins before retirement in happens-before order, publication of the block, checkout of the slot and the announcement already happen before the scan. This case includes `reset_protection (ptr)`.
2. If validation reads a source modification earlier in modification order than some write that happens before retirement, the following RMW pairs establish the order. This works even if the thread that performed the write never called the engine. The [C++11](https://timsong-cpp.github.io/cppwp/n3337/atomics.order) and [C++17](https://github.com/cplusplus/draft/blob/n4659/source/atomics.tex#L368-L373) rule for two sequentially consistent fences needs the write sequenced before the first fence. Passing the removed pointer to another thread with release and acquire alone does not supply that sequencing.

| Before validation | After retirement |
| --- | --- |
| Publish the block and its first active bit, then add to the record count before handing out any slot | Add zero to the count before loading the block list |
| Set the bit at pool checkout. Cache hits retain the set bit | Fetch the group mask with `fetch_or (0)` before deciding to skip a slot |
| Announce the address, then exchange zero on the private word | Exchange zero on the same word before loading the slot |

Each pair uses acquire-release RMWs. An RMW reads its immediate predecessor in modification order even when the value stays unchanged. Intervening RMWs preserve release sequences. Thus the earlier operation synchronizes with the later one. Block publication and checkout reach validation via the owning thread, a release/acquire pool transfer or a synchronized transfer of the holder.

If the scanner comes first in any applicable pair, the source write happens before validation. [Write-read coherence](https://eel.is/c++draft/intro.races) rules out the earlier source modification in case 2. Otherwise the block must be visible, a clear bit must reflect a subsequent pool return, and a read of the slot must see the announcement or a later store.

The epoch ends immediately before the release store that replaces or clears the slot. Later owners obtain the slot through an ordered handoff. When a scan sees a different value, the acquire fence after the last slot load acquires that store or a later release. A return to the pool also clears the bit with release ordering after the slot is cleared. The mask RMW acquires that release even when neighboring bits change. In either case the epoch end is sequenced before the release, the release happens before the acquire, and the acquire is sequenced before invoking the deleter. This gives the required [strong happens-before ordering](https://eel.is/c++draft/intro.races). Seeing the same address again conservatively keeps the node.

### Cost

Each validation adds a call into the engine and one RMW on the reader's own record. The original sequentially consistent fences remain for compatibility. Each scan adds one RMW on the count, one per visited mask of 32 slots and one per visited slot outside the shared pool, including cached slots. Scanners can contend on these words. An immediate scan stops at the first match. Under ThreadSanitizer the slot loads themselves use acquire ordering.

For a batch of `N` nodes and `R` allocated slots, batches above eight nodes try to reserve a hash table with space proportional to `R`. The expected work is `O(R + N)`. Small batches and allocation failures use the same single traversal of the slots, matching each held address against the remaining list in at most `O(R * N + R + N)` work and constant extra space. Neither path reads a moving slot twice in one scan. Each slot can therefore retain at most one node in that batch.

## Reclamation policy and the bound

The domain uses eight retired lists and no background thread. An external `retire` reserves a pending count before pushing. It runs a pass at a count of at least `K = max(1000, 2 * R)` or when a clock sample finds an expired two-second deadline. The domain samples the clock at multiples of 64 pending reservations below the threshold. A pass takes each list once and subtracts the number taken from the count. Other threads can start their own passes while this one runs.

**Deleters can run concurrently on different threads.** Synchronize access to shared mutable state and keep both the code and its state alive through reclamation. Deleters must not throw. Avoid waiting for a cleanup or holding a resource needed by a deleter across a call that may run one.

A pass keeps one pair of private lists for all levels of reentry on its thread. It removes each ready node before invoking its deleter. A nested `retire` adds to the waiting list. A chain with one successor per deleter stays iterative because each new node fits the place just freed. A callback that retires several objects can exceed the local limit. The engine then runs one ready deleter before returning, scanning the waiting list first if necessary. If all candidates are protected, the limit grows to the observed count. Branching callbacks and explicit immediate reclamation can recurse. The application must bound such call depth. Once the ready list is empty the pass rescans any remaining nodes. It republishes a protected residue only once, at the end.

### A conservative bound, including stalled passes

Let `R` be the total number of allocated slots, `T` the number of threads participating in retirement or cleanup, and `S = 8` the number of lists. Use high-water values over the execution considered. Slots are allocated in blocks, cached, reused and never freed. Block rounding and concurrent allocations mean `R` can exceed the peak number of live holders plus cache capacity.

For one shared list, consider nodes present since its last exchange.

- At most `K` ordinary pushes can remain from reservations below threshold. At the last such reservation in counter order all earlier reservations still represented in the list were counted.
- At most `T` other ordinary pushes remain. Each such caller must take that list before returning, and nested calls use private lists.
- At most `R * T` nodes came back as protected residue. Each contributing pass took this list no later than its last exchange and returned at most `R` nodes. A second contributing pass on the same thread would have to take the list again after the first return.

Thus `Q = S * (K + T + R * T)` bounds the shared lists and also any one detached batch, even though the exchanges occur at different times. Each thread holds at most one such batch. Its local limit starts at the larger of the batch size and `K`. An increase after an all-protected scan is bounded by `R`. Allow one extra node per thread during insertion and one during transfer to a deleter. A conservative bound on nodes handed to the engine and awaiting invocation is `(T + 1) * Q + 2 * T`. It is independent of the duration of a stalled deleter. Reclamation in the sense of N5050 starts with the deleter invocation. Memory retained by user code during or after that invocation is outside this bound.

### Synchronous cleanup

Outside a pass, `clean_up ()` serializes with other cleanup calls. It installs a marker only when the automatic pass count is zero, runs a pass and accepts it only if it can remove the unchanged marker. An automatic pass increments the count before taking any list, clears an existing marker and releases its count after its final requeue. These operations share one atomic word. An overlap either prevents marker installation, invalidates the final comparison even if the count returns to zero, or starts after successful marker removal. The acquire on marker installation observes preceding pass completions through their release sequences. A failed attempt retries. Automatic passes never wait for cleanup.

A caller inside a deferred pass returns from `clean_up ()` immediately. A stalled pass or continuous new passes can delay an external cleanup indefinitely. Stop producers and join readers before a final cleanup for shutdown or leak checking. Protected nodes and calls concurrent with cleanup can require another pass. Nodes still pending when the process exits are never reclaimed by the domain.

## Reclaiming one object at once

`reclaim_or_retire` scans for a single removed object without allocating a table. If no slot protects it, the caller invokes its deleter synchronously and returns `true`. Otherwise the object is retired and the call returns `false`, including when the caller holds the protection. Independent immediate calls are outside the deferred pass count. Join their callers before unloading their code.

## Slots, caches and threads

Slots are 64-byte records (`kLine`, 128 on Apple arm64 and ppc64) in blocks of 32 to 512 that are never freed. A free slot is in the cache of a thread (8 slots, used without any atomic operation: `make_hazard_pointer` and the destruction of a holder are wait-free on a cache hit) or in the shared pool, a lock-free stack in which one bit of the head word locks pops out so that the removal of the head cannot suffer from ABA. A cache miss takes that bit: only the slow path can wait for a preempted thread. The pop lets the bit go with the compare-exchange that removes the head, and that compare-exchange is acquire-release: an attempt that lost to a concurrent push has read the link of a slot that stays in the pool, and the next pop may take that slot and write its link (in a cache handed back at thread exit, or when pushing it again), so the read must happen before the write. Before 2.0.2.0 the compare-exchange was acquire only, a data race by the C++ memory model (in effect harmless: the link read by a lost attempt is discarded, and on x86-64 every compare-exchange is a full barrier); ThreadSanitizer found it once in a run of the `atomic` suites, and `cmake.consumer_hazard_pointer_hooks_tsan` now holds such a pop at a test point and reports the race without the release.

The cache is reached through a trivially destructible `thread_local` pointer, so there is no construction or destruction order to get wrong, and handed back by a thread-exit hook the operating system calls (a pthread key destructor on POSIX, a fiber local storage callback on Windows). A thread that is already past its hook, for example a later round of thread-exit destructors that makes and releases holders, finds a sentinel and uses the shared pool directly. The domain is constant-initialized and trivially destructible: hazard pointers can be made, used and released, and objects retired, from static constructors and destructors (`cmake.consumer_hazard_pointer_static_destruction`). A pthread key destructor lives in the library: the ELF library is linked with `-z nodelete` so that it stays mapped; on Windows the module pins itself (`GetModuleHandleEx` with `GET_MODULE_HANDLE_EX_FLAG_PIN`) when the first cache is created, so the DLL cannot be unloaded afterwards. The default (general dynamic) TLS model is used, so the library can be loaded with `dlopen`.

The thread cache and scan table use `std::malloc` and `std::free`. Both need at most `alignof (std::max_align_t)`. On failure a thread bypasses the cache or the scanner matches each slot against the remaining nodes. These allocations bypass `std::new_handler` and replacements of `operator new`. This avoids a mismatch on libstdc++ before GCC 9 (PR libstdc++/68210), where the nothrow allocation can bypass a replacement even though deallocation uses the program's replacement. The blocks of slots still use the throwing `operator new`. Objects handed to the domain remain the program's responsibility to allocate and free through its deleters. See `cmake.consumer_hazard_pointer_throwing_new_only`.

After `fork` in a multithreaded process the child must not use the module before `exec` unless the forking thread was the only one that used it (a pool pop may have been in progress in another thread).

## Exported symbols and DLLs

Link every participant to the same shared engine, or link a static engine into a single binary. Separate static copies in different DLLs cannot protect each other's objects. The compiled engine exports eight free functions in `lumex::core::hazard_pointer::engine` through `LUMEX_HAZARD_POINTER_API`, keyed on `LumexCore_hazard_pointer_EXPORTS`. The seven existing signatures (`acquire_slot`, `acquire_slots`, `release_slot`, `retire_node`, `reclaim_or_retire`, `clean_up`, `statistics`) and the layouts of slots, holders and nodes are unchanged. The new `reader_fence (slot_t *)` uses storage private to the engine. Signatures are independent of the C++ standard.

**Upgrade the engine and rebuild all readers together**, including shared libraries and users of hazard-protected atomic smart pointers. New readers need the new DLL. Existing binaries can still use it with their original inline reader protocol. A mixed deployment retains the old readers' limitations, including cross-thread unlink before C++20. Do not mix header revisions in one build. All participants must account for concurrent deleters when using the new engine.

## Contract checks

`LUMEX_HAZARD_POINTER_DEBUG_ASSERT` checks that a hazard pointer used by `protect`, `try_protect` or `reset_protection` is not empty, in builds without `NDEBUG` (or with `LUMEX_HAZARD_POINTER_DEBUG_CHECKS=1`); the reader path stays free of branches otherwise. `retire` checks in every build, with `LUMEX_ASSERT`, that the object was not retired before and that a deleter is set. The deleter must not throw.

## Testing

`ctest -R '^hazard_pointer\.'` runs the unit and stress tests (one suite per standard, C++11 to C++20), `ctest -R hazard_pointer` also the CMake cases and consumer fixtures:

- unit tests of every member, the trait, the deleter kinds, copies, offsets, reentrancy;
- ABA tests over a recycling allocator that hands a freed address out again at once: a Treiber stack, a Michael-Scott queue and a Michael list set, scripted (deterministic) and stressed, protected (must pass) and unprotected (the script must damage them, which proves the tests can see ABA);
- `reclaim_or_retire`: unit tests (unprotected, protected, the caller's own protection, a node at a nonzero offset, a reentrant deleter, the counters), the scripted ABA interleaving over the immediate-reuse allocator (protected must keep the register right, unprotected must be damaged) and stress runs with readers and writers that replace the shared object and reclaim the old one, plus two hook cases (a stalled announcement is found by the scan; a reader that announces after the scan fails its validation);
- stress tests with a poisoned payload, producers and consumers, many readers and one writer and the reverse, thread churn, at 1, 2, 4, 8 and twice the cores' worth of threads, with a replayable seed (`LUMEX_HP_SEED`) printed at the start;
- long runs outside the default test run: `-DLUMEX_BUILD_SOAK_TESTS=ON` registers `ctest -L soak` (the ABA structures for `LUMEX_HP_SOAK_SECONDS` seconds, a new seed every round) and `ctest -L tsan` (the same under ThreadSanitizer, with Clang, or with GCC through `setarch x86_64 -R`, because GCC's runtime cannot map its shadow memory with ASLR on; GCC's ThreadSanitizer does not model fences, so the pass uses acquire loads there and a missing reader fence is not found by it, the hook fixture finds that);
- `cmake.consumer_hazard_pointer_hooks` exercises a cross-thread handoff of removed objects, moved holders, the pool race, single-traversal scans, a stalled deleter, overlapping cleanup and a protected burst of nested retirements. Hooks check event order and outcomes. They cannot prove the memory ordering.
- `cmake.consumer_hazard_pointer_hooks_tsan`: the same fixture built with ThreadSanitizer (Clang, or GCC through `setarch -R`), which also checks the ordering of the held interleavings: the pop that lost to the push must release the link it read before the next pop takes that slot and writes it;
- `cmake.consumer_hazard_pointer_throwing_new_only`: a program that replaces only the throwing `operator new` and `operator delete` with a block-header scheme runs threads that retire many objects and exit; it aborts at thread exit on a libstdc++ before GCC 9 if the engine's cache or hash set goes through `operator delete`;
- two shared libraries on one domain, static destruction, rejected uses (`hazard_pointer_compile_checks`);
- a deliberately wrong implementation without the fence (`LumexHazardPointerNaive`) that the stress harness is meant to catch.

`LUMEX_HP_THREADS`, `LUMEX_HP_SCALE` (percent of the work), `LUMEX_HP_MAX_THREADS` and `LUMEX_HP_SEED` steer the stress tests; a sanitizer shrinks the work to a tenth.

## Not done on purpose

The engine has no custom domains, cohorts, linked objects, executors or reserved space in the node. It uses symmetric fences.
