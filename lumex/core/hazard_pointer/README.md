# LumexHazardPointer: hazard pointers from C++11 {#lumex_hazard_pointer}

`lumex::core::hazard_pointer` (target `lumex::hazard_pointer`, a compiled library whose reader side is header-only) provides `hazard_pointer`, `hazard_pointer_obj_base<T, D>`, `make_hazard_pointer`, `swap` and the batch functions `make_hazard_pointer_batch` and `clear_hazard_pointer_batch`: the interface of `<hazard_pointer>` of the C++26 draft ([saferecl.hp], P2530R3, with the batch functions of P3428R4) from C++11 on, on every platform. The classes are the module's own on every standard and toolchain (no aliases of the `std` ones).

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

Hazard pointers are Maged M. Michael's technique (2004): a thread announces the object it is about to use in a single-writer slot, issues a fence and checks that the shared pointer still names the object; a thread that removed an object hands it to the domain, which deletes it only when no slot holds its address. The interface is the C++26 one; the engine was written from the ideas of the public implementations (Folly, the libc++ proposal, libcds), no source text of them is copied, and `THIRD-PARTY-NOTICES.md` credits the designs.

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
| `clean_up ()` (extension) | A pass now: every unprotected retired object is reclaimed before the call returns |
| `reclaim_or_retire (D d = D ())` (extension, member of `hazard_pointer_obj_base`) | Scans the hazard slots for this one object: reclaims it now when no slot names it (returns `true`, the deleter has run), else retires it like `retire` (returns `false`); `noexcept` |

Extension overloads of the module's own `hazard_pointer` (not in the standard):

| Member | Notes |
| --- | --- |
| `try_protect (ptr, source, filter)` | `source ()` loads the shared word (any ordering the structure needs, for example `seq_cst`) and `filter (word)` returns the `T *` it stands for, so tagged or packed words work |
| `protect (source, filter)` | the same, looped |

A type is hazard-protectable when it has exactly one public non-virtual `hazard_pointer_obj_base<T, D>` base; `try_protect`, `reset_protection (ptr)` and `retire` reject anything else at compile time (`static_assert`). The slot holds the address of the base's node, not the `T *`, so objects with the base at a nonzero offset (multiple inheritance) work.

The candidate can expire between the initial load and the announcement. Until validation the reader treats it only as an address. It adds the retire node's byte offset to form the slot key. Only the pointer from the validating load is returned, including when another object has reused the same address. The caller's source and filter must also avoid accessing an unprotected candidate.

This calculation requires flat addresses and a target where copying and comparing a stale address preserves its bits. On targets using the Itanium C++ ABI the compiler converts a pointer to the node member to a pointer to a member of `T`. Its representation is the byte offset ([Itanium C++ ABI, section 2.3.1](https://itanium-cxx-abi.github.io/cxx-abi/abi.html#member-pointers)). On Microsoft ABI targets the compiler must support `offsetof` on the inherited field even for non-standard-layout types. Avoid hiding `lumex_hazard_pointer_retire_node_` on these targets. Both retirement paths check the key against the actual node address while the object is alive. The layout and slot key are unchanged. Rebuild all readers with matching headers to get the fix, including readers in shared libraries.

Use `swap` or move the holder to transfer an existing protection without changing its slot. A scan can read the destination slot before a `reset_protection (ptr)` and read the source slot after it was cleared. When changing slots, validate against the shared source with `try_protect` or independently prevent reclamation.

## One implementation on every standard

The classes are the module's own on every C++ standard and toolchain: they are not aliases of the `std` ones, which no library ships yet, and they do not switch to them when one does. The API shape is the standard's, so moving to `std::hazard_pointer` later is a change of the namespace and, for the extension `clean_up ()` and the callable-source overloads, of the callers.

## The protocol

One process-wide domain owns every hazard slot and every retired object. A slot is one atomic word; a retired object carries a two-word node (a link and the function that reclaims it).

Reader (`try_protect`, header-inline): `slot.store (node, release)`; `reader_fence ()` (a `seq_cst` thread fence, the single place that chooses the fence); `src.load (acquire)`; compare; on a mismatch `slot.store (nullptr, release)`. The release stores matter: a store that replaces a protection must order the reader's last use of the old object before the reclamation that sees the new value.

Remover: the removing store to the source happens before `retire`; `retire_node` issues a fence, pushes the node on one of 8 lists (lock-free, release) and counts it.

A pass takes the lists and issues a `seq_cst` fence. It scans one mask per group of 32 records and reads the slots whose bits are set, including cached slots. The domain publishes a new block and its first bit, then issues a `seq_cst` fence before putting any of its slots into the pool. Checkout from the pool sets a bit and issues its own `seq_cst` fence before handing out the slot. These fences precede the reader's fence even if ownership of the holder moves to another thread through a synchronized handoff. Cached slots keep their bits set. Returning a record to the pool clears it with release ordering after its last use. Atomic read-modify-write operations preserve that release when neighboring bits change. If a reader validated before removal, the scan must see its checkout or a later change. Skipping its slot therefore requires observing a subsequent return. The scanner acquires after reading both masks and slots, before reclaiming anything.

Large batches use a hash set sized for the allocated blocks. Small batches and allocation failures use one scan per node with an acquire fence after each scan. Under ThreadSanitizer the loads themselves use acquire ordering. Blocks remain allocated for reuse. Mask traversal and hash capacity still depend on the number of records ever allocated.

## Reclamation policy and the bound

There is no background thread. A `retire` that finds the number of waiting nodes at `max (1000, 2 * R)`, where `R` is the number of slots ever created, runs the pass on its own thread, and so does a `retire` that finds two seconds gone since the last pass (the clock is read on every 64th retire only). Deleters therefore run on the thread that retires, never on a thread that only reads. Only one pass runs at a time; a thread that finds one running goes on. A pass runs until the lists are empty, so a deleter may retire more objects and use hazard pointers (a deleter that calls `clean_up ()` returns at once).

The number of retired objects that are not yet reclaimed is bounded by `max (1000, 2 * R) - 1 + R + n`, where `R` is the number of hazard slots ever created, `R` bounds the objects a pass must keep (each slot protects at most one object), and `n` is the number of objects that other threads retire while a pass runs. `R` is the high-water mark of hazard pointers alive at the same time plus the slots parked in thread caches, so it is bounded by the number of threads times the cache size (8) plus the largest number of simultaneously live `hazard_pointer` objects. Nothing is reclaimed by a program that stops retiring: the last objects wait for the next `retire`, for the two-second period of a later `retire`, or for `clean_up ()`. Nodes still pending when the process exits are not reclaimed (the domain is never destroyed); call `clean_up ()` first when a leak checker must see them gone.

## Reclaiming one object at once

`reclaim_or_retire` uses the same scan for a single removed object without allocating a hash set. If no slot protects it, the caller invokes its deleter and returns `true`. Otherwise the object is retired and the call returns `false`, including when the caller holds the protection. Explicit reentrant calls remain synchronous. Deleters may retire additional nodes. A call to `clean_up ()` from a deleter inside a pass returns immediately, leaving the outer pass to process those nodes.

## Slots, caches and threads

Slots are 64-byte records (`kLine`, 128 on Apple arm64 and ppc64) in blocks of 32 to 512 that are never freed. A free slot is in the cache of a thread (8 slots, used without any atomic operation: `make_hazard_pointer` and the destruction of a holder are wait-free on a cache hit) or in the shared pool, a lock-free stack in which one bit of the head word locks pops out so that the removal of the head cannot suffer from ABA. A cache miss takes that bit: only the slow path can wait for a preempted thread. The pop lets the bit go with the compare-exchange that removes the head, and that compare-exchange is acquire-release: an attempt that lost to a concurrent push has read the link of a slot that stays in the pool, and the next pop may take that slot and write its link (in a cache handed back at thread exit, or when pushing it again), so the read must happen before the write. Before 2.0.2.0 the compare-exchange was acquire only, a data race by the C++ memory model (in effect harmless: the link read by a lost attempt is discarded, and on x86-64 every compare-exchange is a full barrier); ThreadSanitizer found it once in a run of the `atomic` suites, and `cmake.consumer_hazard_pointer_hooks_tsan` now holds such a pop at a test point and reports the race without the release.

The cache is reached through a trivially destructible `thread_local` pointer, so there is no construction or destruction order to get wrong, and handed back by a thread-exit hook the operating system calls (a pthread key destructor on POSIX, a fiber local storage callback on Windows). A thread that is already past its hook, for example a later round of thread-exit destructors that makes and releases holders, finds a sentinel and uses the shared pool directly. The domain is constant-initialized and trivially destructible: hazard pointers can be made, used and released, and objects retired, from static constructors and destructors (`cmake.consumer_hazard_pointer_static_destruction`). A pthread key destructor lives in the library: the ELF library is linked with `-z nodelete` so that it stays mapped; on Windows the module pins itself (`GetModuleHandleEx` with `GET_MODULE_HANDLE_EX_FLAG_PIN`) when the first cache is created, so the DLL cannot be unloaded afterwards. The default (general dynamic) TLS model is used, so the library can be loaded with `dlopen`.

The engine's internal storage does not come from the program's `operator new`: the cache of a thread and the hash set of a pass are taken with `std::malloc` and given back with `std::free` (both are trivial types that need no more than `alignof (std::max_align_t)`; a null result is handled by the engine as before, no cache for the thread or a node-by-node pass; `std::malloc` never calls the `std::new_handler`, which the nothrow `operator new` consulted in a loop, so the handler is no longer consulted for these two allocations). The blocks of slots, which live for the whole process, are the only engine allocations that still go through the throwing `operator new`. The reason is a libstdc++ before GCC 9 (PR libstdc++/68210), which does not route `new (std::nothrow)` to a replaced `operator new` while `delete` always reaches the replaced `operator delete`: a program that replaces only the throwing forms with a scheme that is not plain malloc/free (block headers, free lists, an arena) would receive a foreign pointer at thread exit. For a program that replaces `operator new` this means that the thread cache and the scan table are neither counted nor failed by its allocator, and that its allocator sees one allocation fewer per thread and one fewer per sweep of more than 8 retired nodes (the scan table is allocated once per sweep); the objects a program retires are still allocated and freed by the program (`cmake.consumer_hazard_pointer_throwing_new_only`).

After `fork` in a multithreaded process the child must not use the module before `exec` unless the forking thread was the only one that used it (a pool pop may have been in progress in another thread).

## Exported symbols and DLLs

One domain per process is a safety property, so the engine is compiled into the library and every DLL shares it. The library exports seven free functions (`acquire_slot`, `acquire_slots`, `release_slot`, `retire_node`, `reclaim_or_retire`, `clean_up`, `statistics` in `lumex::core::hazard_pointer::engine`) through `LUMEX_HAZARD_POINTER_API`, keyed on `LumexCore_hazard_pointer_EXPORTS`; no class carries an export macro. Their signatures do not depend on the C++ standard (the library is compiled as C++11 and consumers at any standard link, `cmake.consumer_standard_mismatch_*` pattern). A static library linked into several shared libraries on Windows would give each its own domain: build the library shared (the default) or link it into one binary.

## Contract checks

`LUMEX_HAZARD_POINTER_DEBUG_ASSERT` checks that a hazard pointer used by `protect`, `try_protect` or `reset_protection` is not empty, in builds without `NDEBUG` (or with `LUMEX_HAZARD_POINTER_DEBUG_CHECKS=1`); the reader path stays free of branches otherwise. `retire` checks in every build, with `LUMEX_ASSERT`, that the object was not retired before and that a deleter is set. The deleter must not throw.

## Testing

`ctest -R '^hazard_pointer\.'` runs the unit and stress tests (one suite per standard, C++11 to C++20), `ctest -R hazard_pointer` also the CMake cases and consumer fixtures:

- unit tests of every member, the trait, the deleter kinds, copies, offsets, reentrancy;
- ABA tests over a recycling allocator that hands a freed address out again at once: a Treiber stack, a Michael-Scott queue and a Michael list set, scripted (deterministic) and stressed, protected (must pass) and unprotected (the script must damage them, which proves the tests can see ABA);
- `reclaim_or_retire`: unit tests (unprotected, protected, the caller's own protection, a node at a nonzero offset, a reentrant deleter, the counters), the scripted ABA interleaving over the immediate-reuse allocator (protected must keep the register right, unprotected must be damaged) and stress runs with readers and writers that replace the shared object and reclaim the old one, plus two hook cases (a stalled announcement is found by the scan; a reader that announces after the scan fails its validation);
- stress tests with a poisoned payload, producers and consumers, many readers and one writer and the reverse, thread churn, at 1, 2, 4, 8 and twice the cores' worth of threads, with a replayable seed (`LUMEX_HP_SEED`) printed at the start;
- long runs outside the default test run: `-DLUMEX_BUILD_SOAK_TESTS=ON` registers `ctest -L soak` (the ABA structures for `LUMEX_HP_SOAK_SECONDS` seconds, a new seed every round) and `ctest -L tsan` (the same under ThreadSanitizer, with Clang, or with GCC through `setarch x86_64 -R`, because GCC's runtime cannot map its shadow memory with ASLR on; GCC's ThreadSanitizer does not model fences, so the pass uses acquire loads there and a missing reader fence is not found by it, the hook fixture finds that);
- `cmake.consumer_hazard_pointer_hooks`: the engine built with test hooks, threads stalled at named points make the Dekker race deterministic, and a pop of the slot pool is held inside its lock until a push makes it lose;
- `cmake.consumer_hazard_pointer_hooks_tsan`: the same fixture built with ThreadSanitizer (Clang, or GCC through `setarch -R`), which also checks the ordering of the held interleavings: the pop that lost to the push must release the link it read before the next pop takes that slot and writes it;
- `cmake.consumer_hazard_pointer_throwing_new_only`: a program that replaces only the throwing `operator new` and `operator delete` with a block-header scheme runs threads that retire many objects and exit; it aborts at thread exit on a libstdc++ before GCC 9 if the engine's cache or hash set goes through `operator delete`;
- two shared libraries on one domain, static destruction, rejected uses (`hazard_pointer_compile_checks`);
- a deliberately wrong implementation without the fence (`LumexHazardPointerNaive`) that the stress harness is meant to catch.

`LUMEX_HP_THREADS`, `LUMEX_HP_SCALE` (percent of the work), `LUMEX_HP_MAX_THREADS` and `LUMEX_HP_SEED` steer the stress tests; a sanitizer shrinks the work to a tenth.

## Not done on purpose

No custom domains, cohorts, linked objects or executors (the standard has none either), no reserved space in the node. The asymmetric barrier (a compiler barrier for the reader and `membarrier` or `FlushProcessWriteBuffers` in the pass) is a later phase; the fence is chosen in `engine::reader_fence ()` and in the pass, and the entry points do not change when it comes.
