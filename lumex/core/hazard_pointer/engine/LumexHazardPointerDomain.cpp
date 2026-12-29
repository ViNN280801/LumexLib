/*
 * Copyright (c) 2026 Vladislav Semykin <vladislav.semykin@gmail.com>
 *
 *
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of
 * charge, to any person obtaining a copy
 * of this software and associated
 * documentation files (the "Software"), to deal
 * in the Software without
 * restriction, including without limitation the rights
 * to use, copy,
 * modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the
 * Software, and to permit persons to whom the Software is
 * furnished to do
 * so, subject to the following conditions:
 *
 * The above copyright notice
 * and this permission notice shall be included in
 * all copies or substantial
 * portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT
 * WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO
 * THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND
 * NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE
 * LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF
 * CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH
 * THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

// The hazard pointer domain: the pool of hazard slots, the per-thread slot
// cache, the retired lists and the reclamation pass.
//
// Everything here is written from the ideas of the hazard pointer
// implementations that are public (Michael's protocol; the record, cache and
// retired-list structure of Folly and of the libc++ proposal); no source text
// of them is copied. The state is one constant-initialized object that is
// never destroyed, so a hazard pointer can be made, used and released, and an
// object can be retired, from a static constructor or destructor.
//
// Slots (records) are 64-byte cache lines that live in blocks and are never
// freed. A free slot is either in the cache of the thread (up to
// kCacheCapacity slots, used without any atomic operation) or in the shared
// pool. Bit 0 of the head word serializes pops to prevent ABA. A stopped
// popper can stall other pops, but pushes ignore the lock. The cache of a
// thread is created on first use and handed back by a
// hook the operating system calls when the thread exits (a pthread key
// destructor, a fiber local storage callback); a thread that is already past
// its hook uses the pool directly, so a late release from another thread-exit
// hook works.
//
// Retired nodes sit in kShards lists, pushed by compare-exchange. A pass
// detaches a batch, scans the slots outside the pool, reclaims the unprotected
// nodes and puts the protected rest back. Other threads can take their own
// batches even if a deleter stops here. Nested retirements stay in the current
// pass. There are no background threads.

#include <atomic>
#include <chrono>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <new>
#include <thread>
#include <type_traits>

#if defined(_WIN32)
// Fiber local storage (FlsAlloc) is Windows Vista and later; older MinGW
// headers default to Windows XP.
#if !defined(_WIN32_WINNT) || _WIN32_WINNT < 0x0600
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#if !defined(WIN32_LEAN_AND_MEAN)
#define WIN32_LEAN_AND_MEAN
#endif
#if !defined(NOMINMAX)
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <pthread.h>
#endif

#include "lumex/core/hazard_pointer/engine/LumexHazardPointerEngine.hpp"
#include "lumex/core/utility/attr/LumexAttributes.hpp"
#include "lumex/core/utility/macros/LumexKeywords.hpp"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpadded"
#pragma clang diagnostic ignored "-Wunsafe-buffer-usage"
#if __has_warning("-Wunsafe-buffer-usage-in-libc-call")
#pragma clang diagnostic ignored "-Wunsafe-buffer-usage-in-libc-call"
#endif
#pragma clang diagnostic ignored "-Wglobal-constructors"
#pragma clang diagnostic ignored "-Wexit-time-destructors"
#pragma clang diagnostic ignored "-Wcast-align"
#pragma clang diagnostic ignored "-Wcast-qual"
#endif

#if defined(__SANITIZE_THREAD__)
#define LUMEX_HAZARD_POINTER_UNDER_TSAN 1
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define LUMEX_HAZARD_POINTER_UNDER_TSAN 1
#endif
#endif

namespace lumex
{
namespace core
{
namespace hazard_pointer
{
namespace engine
{
namespace
{
// One slot per cache line; the size of the line of the processors this
// library targets (128 on Apple arm64 and ppc64).
#if defined(__APPLE__) && defined(__aarch64__)
static LUMEX_CONSTEXPR std::size_t kLine = 128;
#elif defined(__powerpc64__)
static LUMEX_CONSTEXPR std::size_t kLine = 128;
#else
static LUMEX_CONSTEXPR std::size_t kLine = 64;
#endif

// Slots a thread keeps for itself.
static LUMEX_CONSTEXPR std::size_t kCacheCapacity = 8;

// Retired lists.
static LUMEX_CONSTEXPR std::size_t kShards = 8;

// Records per new block: as many as exist, within these bounds.
static LUMEX_CONSTEXPR std::size_t kMinBlock = 32;
static LUMEX_CONSTEXPR std::size_t kMaxBlock = 512;

// A pass starts when this many nodes are waiting, or twice the number of
// slots if that is more; or when kPassPeriodSeconds went by (checked on every
// kClockSample-th retire so the clock is not read each time).
static LUMEX_CONSTEXPR std::size_t kMinThreshold = 1000;
static LUMEX_CONSTEXPR unsigned long kPassPeriodSeconds = 2;
static LUMEX_CONSTEXPR unsigned long kSecondsMask = LONG_MAX;
static LUMEX_CONSTEXPR unsigned long kClockSample = 64;

#if defined(LUMEX_HAZARD_POINTER_UNDER_TSAN)
// ThreadSanitizer does not model fences: acquire loads show it the ordering
// the fence provides.
static LUMEX_CONSTEXPR std::memory_order kSlotRead = std::memory_order_acquire;
#else
static LUMEX_CONSTEXPR std::memory_order kSlotRead = std::memory_order_relaxed;
#endif

#if defined(_MSC_VER)
// C4324: the alignment of the per-thread slots is the point of these
// cache-line sized records, so the padding it reports is intentional.
#pragma warning(push)
#pragma warning(disable : 4324)
#endif
// A set bit means a record may be used, including from a thread's cache.
// Only transfers to and from the shared pool update these words.
static LUMEX_CONSTEXPR std::size_t kMaskWidth = 32;

struct mask_t
{
  std::atomic<std::uint32_t> bits{ 0 };
};

struct alignas (kLine) record_t : slot_t
{
  record_t *next_free;
  mask_t *group;
  std::uint32_t bit;
  std::atomic<unsigned> handshake{ 0 };
};

static_assert (sizeof (record_t) == kLine, "one slot per cache line");

struct block_t
{
  block_t *next;
  record_t *records;
  std::size_t count;
  mask_t masks[(kMaxBlock + kMaskWidth - 1) / kMaskWidth];
};

struct alignas (kLine) shard_t
{
  std::atomic<node_t *> head{ nullptr };
};

struct cache_t
{
  slot_t *items[kCacheCapacity];
  std::size_t count;
};

// The cache and the scan table are internal storage: they come from
// std::malloc and go back with std::free, never from the program's operator
// new. A libstdc++ before GCC 9 does not route the nothrow forms to a replaced
// operator new, so a program that replaces only the throwing forms with a
// scheme that is not malloc/free would pass a block of its own to the
// library's operator delete at thread exit. malloc gives alignof
// (std::max_align_t), which both types need at most. Both are trivially
// destructible.
static_assert (alignof (cache_t) <= alignof (std::max_align_t),
               "std::malloc must align the cache");
static_assert (alignof (std::uintptr_t) <= alignof (std::max_align_t),
               "std::malloc must align the scan table");
static_assert (std::is_trivially_destructible<cache_t>::value,
               "the cache is released without a destructor call");

struct domain_t
{
  // Blocks of slots, only ever pushed, newest first.
  std::atomic<block_t *> blocks{ nullptr };
  // The pool of free slots: record address, bit 0 locks pops.
  std::atomic<std::uintptr_t> avail{ 0 };
  std::atomic<std::size_t> records{ 0 };
  std::atomic<std::size_t> pooled{ 0 };
  std::atomic<std::size_t> retired{ 0 };
  std::atomic<std::size_t> reclaimed{ 0 };
  std::atomic<std::size_t> passes{ 0 };
  // Includes reservations made before publication on a retired list.
  std::atomic<std::size_t> pending{ 0 };
  // Low bits of the last accepted clock sample, or -1 before the first.
  std::atomic<long> last_seconds{ -1 };
  // Bit zero marks a cleanup attempt. The other bits count automatic passes.
  std::atomic<std::size_t> activity{ 0 };
  std::atomic<int> cleanup_lock{ 0 };
  // 0 not tried, 1 being set up, 2 ready, 3 not available.
  std::atomic<int> hook_state{ 0 };
  shard_t shards[kShards]{};
};
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

// The atomic value constructors give the domain constant initialization
// even before C++20, when a default-constructed atomic was uninitialized.
static_assert (std::is_trivially_destructible<domain_t>::value,
               "The domain must remain usable during static destruction");
domain_t g_domain{};

// Stands for the cache of a thread that has none (its hook ran, or none could
// be made).
cache_t g_no_cache;

thread_local cache_t *t_cache = nullptr;
struct pass_t;
thread_local pass_t *t_pass = nullptr;

#if defined(LUMEX_HAZARD_POINTER_TEST_HOOKS)
std::atomic<test_handler_t> g_test_handler{ nullptr };
std::atomic<bool> g_test_linear_scan{ false };
std::atomic<test_clock_t> g_test_clock{ nullptr };
#endif

// ---------------------------------------------------------------------------
// The pool of free slots
// ---------------------------------------------------------------------------

void
backoff (unsigned &spins) LUMEX_NOEXCEPT
{
  if (++spins > 16)
    {
      std::this_thread::yield ();
    }
}

// Pushes the chain first .. last (linked through next_free) of `count` slots.
void
push_chain (record_t *first, record_t *last, std::size_t count) LUMEX_NOEXCEPT
{
  // Count the whole chain before any pop can claim one of its slots.
  // Publishing the count also publishes the allocation to statistics ().
  g_domain.pooled.fetch_add (count, std::memory_order_release);
  std::uintptr_t head = g_domain.avail.load (std::memory_order_relaxed);
  do
    {
      last->next_free
          = reinterpret_cast<record_t *> (head & ~std::uintptr_t (1));
    }
  while (!g_domain.avail.compare_exchange_weak (
      head, reinterpret_cast<std::uintptr_t> (first) | (head & 1),
      std::memory_order_release, std::memory_order_relaxed));
  LUMEX_HAZARD_POINTER_TEST_POINT (pool_published);
}

// Pops one slot, or returns null when the pool is empty. A pop takes bit 0
// first, so two pops never overlap and the head cannot be removed and put
// back under a popper; concurrent pushes only add in front. The
// compare-exchange that pops also lets bit 0 go, so it releases: a failed
// attempt read the link of a slot that stays in the pool, and the next pop may
// take that slot and write its link (when a thread hands its cache back at
// exit, or when pushing it back); the read must happen before that write.
record_t *
pop_pool () LUMEX_NOEXCEPT
{
  std::uintptr_t head = g_domain.avail.load (std::memory_order_relaxed);
  unsigned spins = 0;
  for (;;)
    {
      if (head == 0)
        {
          return nullptr;
        }
      if ((head & 1) != 0)
        {
          if (spins == 0)
            LUMEX_HAZARD_POINTER_TEST_POINT (pool_waiting);
          backoff (spins);
          head = g_domain.avail.load (std::memory_order_relaxed);
          continue;
        }
      if (g_domain.avail.compare_exchange_weak (head, head | 1,
                                                std::memory_order_acquire,
                                                std::memory_order_acquire))
        {
          head |= 1;
          break;
        }
    }
  for (;;)
    {
      record_t *top
          = reinterpret_cast<record_t *> (head & ~std::uintptr_t (1));
      LUMEX_HAZARD_POINTER_TEST_POINT (pool_popping);
      record_t *next = top->next_free;
      // Unlock and pop in one step; a push that got in between changes the
      // head and the loop reads it again.
      if (g_domain.avail.compare_exchange_weak (
              head, reinterpret_cast<std::uintptr_t> (next),
              std::memory_order_acq_rel, std::memory_order_acquire))
        {
          g_domain.pooled.fetch_sub (1, std::memory_order_relaxed);
          top->group->bits.fetch_or (top->bit, std::memory_order_acq_rel);
          // Keep the checkout fence for callers using the original reader.
          std::atomic_thread_fence (std::memory_order_seq_cst);
          LUMEX_HAZARD_POINTER_TEST_POINT (checkout_fenced);
          return top;
        }
    }
}

// Makes a block of slots, publishes it, puts all but one slot in the pool and
// returns that one. The block is published before any slot of it is handed
// out, so a pass that starts after a reader's fence finds the reader's slot.
record_t *
take_from_new_block ()
{
  std::size_t const known = g_domain.records.load (std::memory_order_relaxed);
  std::size_t const count = known < kMinBlock
                                ? kMinBlock
                                : (known > kMaxBlock ? kMaxBlock : known);
  std::size_t const bytes
      = sizeof (block_t) + count * sizeof (record_t) + kLine;
  void *const raw = ::operator new (bytes);
  block_t *const block = ::new (raw) block_t ();
  std::uintptr_t const aligned
      = (reinterpret_cast<std::uintptr_t> (raw) + sizeof (block_t) + kLine - 1)
        & ~(std::uintptr_t (kLine) - 1);
  // Start the lifetime of the array before indexing its elements.
  record_t *const records
      = ::new (reinterpret_cast<void *> (aligned)) record_t[count]();
  for (std::size_t i = 0; i < count; ++i)
    {
#if __cplusplus < 202002L
      // Initialize the inherited slot before publishing its block.
      // Since C++20 the default constructor already sets it to null.
      std::atomic_init (&records[i].value,
                        static_cast<void const *> (nullptr));
#endif
      records[i].next_free = i + 1 < count ? &records[i + 1] : nullptr;
      records[i].group = &block->masks[i / kMaskWidth];
      records[i].bit = std::uint32_t (1) << (i % kMaskWidth);
    }
  // The first record goes directly to the caller. All others start pooled.
  block->masks[0].bits.store (1, std::memory_order_relaxed);
  block->records = records;
  block->count = count;
  block_t *top = g_domain.blocks.load (std::memory_order_relaxed);
  do
    {
      block->next = top;
    }
  while (!g_domain.blocks.compare_exchange_weak (
      top, block, std::memory_order_release, std::memory_order_relaxed));
  // Order both the block link and the first bit before handing out any
  // record. Another thread can pop a slot before push_chain returns.
  std::atomic_thread_fence (std::memory_order_seq_cst);
  g_domain.records.fetch_add (count, std::memory_order_acq_rel);
  LUMEX_HAZARD_POINTER_TEST_POINT (block_fenced);
  if (count > 1)
    {
      push_chain (&records[1], &records[count - 1], count - 1);
    }
  return &records[0];
}

// ---------------------------------------------------------------------------
// The per-thread cache and its exit hook
// ---------------------------------------------------------------------------

// Clear only after the last use and before publishing the record in the
// pool. A scan that skips the slot must still acquire the reader's release.
// All changes after block publication are read-modify-write operations, so
// an update of a neighboring bit preserves the release sequence.
void
mark_pooled (record_t *rec) LUMEX_NOEXCEPT
{
  rec->group->bits.fetch_and (~rec->bit, std::memory_order_release);
}

// Hands the slots of a cache back to the pool and retires the cache; the
// thread goes on without one.
void
evict_cache (cache_t *cache) LUMEX_NOEXCEPT
{
  LUMEX_HAZARD_POINTER_TEST_POINT (cache_evicting);
  if (t_cache == cache)
    {
      t_cache = &g_no_cache;
    }
  if (cache->count > 0)
    {
      record_t *first = nullptr;
      record_t *last = nullptr;
      for (std::size_t i = 0; i < cache->count; ++i)
        {
          record_t *rec = static_cast<record_t *> (cache->items[i]);
          mark_pooled (rec);
          rec->next_free = first;
          if (last == nullptr)
            {
              last = rec;
            }
          first = rec;
        }
      push_chain (first, last, cache->count);
    }
  std::free (cache);
}

#if defined(_WIN32)
// The module stays loaded: the callback below must exist whenever a thread of
// the process can still exit.
char const g_module_marker = 0;
DWORD g_fls_index = FLS_OUT_OF_INDEXES;

VOID WINAPI
fls_callback (PVOID data)
{
  if (data != nullptr)
    {
      evict_cache (static_cast<cache_t *> (data));
    }
}

bool
create_exit_hook () LUMEX_NOEXCEPT
{
  g_fls_index = FlsAlloc (&fls_callback);
  if (g_fls_index == FLS_OUT_OF_INDEXES)
    {
      return false;
    }
  HMODULE module = nullptr;
  GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS
                          | GET_MODULE_HANDLE_EX_FLAG_PIN,
                      reinterpret_cast<LPCWSTR> (&g_module_marker), &module);
  return true;
}

bool
set_exit_hook_value (cache_t *cache) LUMEX_NOEXCEPT
{
  return FlsSetValue (g_fls_index, cache) != 0;
}
#else
pthread_key_t g_key;

void
pthread_exit_hook (void *data)
{
  if (data != nullptr)
    {
      evict_cache (static_cast<cache_t *> (data));
    }
}

bool
create_exit_hook () LUMEX_NOEXCEPT
{
  return pthread_key_create (&g_key, &pthread_exit_hook) == 0;
}

bool
set_exit_hook_value (cache_t *cache) LUMEX_NOEXCEPT
{
  return pthread_setspecific (g_key, cache) == 0;
}
#endif

// Sets the exit hook up once per process; false when the platform refuses.
bool
exit_hook_ready () LUMEX_NOEXCEPT
{
  int state = g_domain.hook_state.load (std::memory_order_acquire);
  if (state == 0)
    {
      int expected = 0;
      if (g_domain.hook_state.compare_exchange_strong (
              expected, 1, std::memory_order_acquire))
        {
          state = create_exit_hook () ? 2 : 3;
          g_domain.hook_state.store (state, std::memory_order_release);
        }
      else
        {
          state = expected;
        }
    }
  while (state == 1)
    {
      std::this_thread::yield ();
      state = g_domain.hook_state.load (std::memory_order_acquire);
    }
  return state == 2;
}

cache_t *
create_cache () LUMEX_NOEXCEPT
{
  void *const raw = std::malloc (sizeof (cache_t));
  cache_t *const cache = raw != nullptr ? new (raw) cache_t () : nullptr;
  if (cache != nullptr && exit_hook_ready () && set_exit_hook_value (cache))
    {
      t_cache = cache;
      return cache;
    }
  std::free (cache);
  t_cache = &g_no_cache;
  return &g_no_cache;
}

// The cache of the calling thread, or null when it has none.
cache_t *
get_cache () LUMEX_NOEXCEPT
{
  cache_t *cache = t_cache;
  if (cache == nullptr)
    {
      cache = create_cache ();
    }
  return cache == &g_no_cache ? nullptr : cache;
}

slot_t *
take_one ()
{
  cache_t *cache = get_cache ();
  if (LUMEX_ATTRIBUTE_LIKELY_COND (cache != nullptr && cache->count > 0))
    {
      --cache->count;
      return cache->items[cache->count];
    }
  record_t *rec = pop_pool ();
  if (rec != nullptr)
    {
      return rec;
    }
  return take_from_new_block ();
}

// ---------------------------------------------------------------------------
// Retired nodes and the pass
// ---------------------------------------------------------------------------

std::size_t
shard_of (node_t const *node) LUMEX_NOEXCEPT
{
  return (reinterpret_cast<std::uintptr_t> (node) >> 6) & (kShards - 1);
}

void
push_node (node_t *node) LUMEX_NOEXCEPT
{
  std::atomic<node_t *> &head = g_domain.shards[shard_of (node)].head;
  node_t *top = head.load (std::memory_order_relaxed);
  do
    {
      node->next = top;
    }
  while (!head.compare_exchange_weak (top, node, std::memory_order_release,
                                      std::memory_order_relaxed));
}

// Takes every waiting node; returns how many.
std::size_t
take_all (node_t *&list) LUMEX_NOEXCEPT
{
  list = nullptr;
  std::size_t count = 0;
  for (std::size_t s = 0; s < kShards; ++s)
    {
      node_t *chain = g_domain.shards[s].head.exchange (
          nullptr, std::memory_order_acquire);
      while (chain != nullptr)
        {
          node_t *next = chain->next;
          chain->next = list;
          list = chain;
          ++count;
          chain = next;
        }
    }
  return count;
}

// The addresses the slots hold, for the pass. Allocation failure leaves the
// set unusable and the pass matches each slot against the list instead.
class address_set_t
{
public:
  address_set_t () LUMEX_NOEXCEPT : table_ (nullptr), mask_ (0) {}
  address_set_t (address_set_t const &) = delete;
  address_set_t &operator= (address_set_t const &) = delete;
  ~address_set_t () { std::free (table_); }

  void
  reserve (std::size_t entries) LUMEX_NOEXCEPT
  {
    std::size_t capacity = 16;
    while (capacity < entries * 2)
      {
        capacity *= 2;
      }
    void *storage = nullptr;
#if defined(LUMEX_HAZARD_POINTER_TEST_HOOKS)
    if (!g_test_linear_scan.load (std::memory_order_relaxed))
#endif
      storage = std::malloc (capacity * sizeof (std::uintptr_t));
    if (storage == nullptr)
      {
        return;
      }
    table_ = ::new (storage) std::uintptr_t[capacity]();
    mask_ = capacity - 1;
  }

  bool
  usable () const LUMEX_NOEXCEPT
  {
    return table_ != nullptr;
  }

  void
  insert (std::uintptr_t value) LUMEX_NOEXCEPT
  {
    std::size_t at = index_of (value);
    while (table_[at] != 0 && table_[at] != value)
      {
        at = (at + 1) & mask_;
      }
    table_[at] = value;
  }

  bool
  contains (std::uintptr_t value) const LUMEX_NOEXCEPT
  {
    std::size_t at = index_of (value);
    while (table_[at] != 0)
      {
        if (table_[at] == value)
          {
            return true;
          }
        at = (at + 1) & mask_;
      }
    return false;
  }

private:
  std::size_t
  index_of (std::uintptr_t value) const LUMEX_NOEXCEPT
  {
    std::uintptr_t mixed = value >> 4;
    mixed ^= mixed >> 17;
    mixed *= static_cast<std::uintptr_t> (0x9E3779B1u);
    return static_cast<std::size_t> (mixed) & mask_;
  }

  std::uintptr_t *table_;
  std::size_t mask_;
};

// Keep the SC fence for old readers. Each acquire-release RMW below
// synchronizes with the corresponding publication, checkout or announcement
// in modification order, even if another thread removed the source pointer.
// If the scanner wins any of these races, that removal happens before the
// validating load. Otherwise the scan has to see the reader or a later use.
block_t *
begin_scan () LUMEX_NOEXCEPT
{
  std::atomic_thread_fence (std::memory_order_seq_cst);
  LUMEX_HAZARD_POINTER_TEST_POINT (pass_fenced);
  g_domain.records.fetch_add (0, std::memory_order_acq_rel);
  return g_domain.blocks.load (std::memory_order_acquire);
}

// The caller issues an acquire fence after reading the masks and slots.
template <class Visitor>
bool
visit_slots (block_t *blocks, Visitor visit) LUMEX_NOEXCEPT
{
  for (block_t *block = blocks; block != nullptr; block = block->next)
    {
      for (std::size_t first = 0; first < block->count; first += kMaskWidth)
        {
          std::uint32_t bits = block->masks[first / kMaskWidth].bits.fetch_or (
              0, std::memory_order_acq_rel);
          for (std::size_t i = first; bits != 0; ++i, bits >>= 1)
            {
              if ((bits & 1u) != 0)
                {
                  record_t &record = block->records[i];
                  record.handshake.exchange (0, std::memory_order_acq_rel);
                  void const *held = record.value.load (kSlotRead);
                  LUMEX_HAZARD_POINTER_TEST_POINT (slot_read);
                  if (held != nullptr
                      && visit (reinterpret_cast<std::uintptr_t> (held)))
                    {
                      return true;
                    }
                }
            }
        }
    }
  return false;
}

bool
slots_hold (block_t *blocks, std::uintptr_t value) LUMEX_NOEXCEPT
{
  return visit_slots (blocks,
                      [value] (std::uintptr_t held) { return held == value; });
}

// The acquire fence must follow the last load on every scan path.
void
finish_scan () LUMEX_NOEXCEPT
{
  LUMEX_HAZARD_POINTER_TEST_POINT (pass_scanned);
  std::atomic_thread_fence (std::memory_order_acquire);
}

void
keep_node (node_t *&link, node_t *&held, std::size_t &kept) LUMEX_NOEXCEPT
{
  node_t *node = link;
  link = node->next;
  node->next = held;
  held = node;
  ++kept;
}

// Read each slot at most once even without a table. Reading it again for
// each node could let a single moving protection retain an entire batch.
node_t *
select_ready (node_t *&waiting, std::size_t &count) LUMEX_NOEXCEPT
{
  g_domain.passes.fetch_add (1, std::memory_order_relaxed);
  block_t *blocks = begin_scan ();
  node_t *held = nullptr;
  address_set_t set;
  std::size_t const taken = count;
  count = 0;
  if (taken > 8)
    {
      std::size_t slots = 0;
      for (block_t const *block = blocks; block != nullptr;
           block = block->next)
        {
          slots += block->count;
        }
      set.reserve (slots);
    }
  if (set.usable ())
    {
      visit_slots (blocks,
                   [&set] (std::uintptr_t key)
                     {
                       set.insert (key);
                       return false;
                     });
      node_t **link = &waiting;
      while (*link != nullptr)
        {
          if (set.contains (reinterpret_cast<std::uintptr_t> (*link)))
            keep_node (*link, held, count);
          else
            link = &(*link)->next;
        }
    }
  else
    {
      visit_slots (blocks,
                   [&waiting, &held, &count] (std::uintptr_t key)
                     {
                       for (node_t **link = &waiting; *link != nullptr;
                            link = &(*link)->next)
                         {
                           if (reinterpret_cast<std::uintptr_t> (*link) == key)
                             {
                               keep_node (*link, held, count);
                               break;
                             }
                         }
                       return waiting == nullptr;
                     });
    }
  finish_scan ();
  node_t *ready = waiting;
  waiting = held;
  return ready;
}

std::size_t
threshold () LUMEX_NOEXCEPT
{
  std::size_t const doubled
      = 2 * g_domain.records.load (std::memory_order_relaxed);
  return doubled < kMinThreshold ? kMinThreshold : doubled;
}

struct batch_t
{
  node_t *head;
  std::size_t count;

  void
  push (node_t *node) LUMEX_NOEXCEPT
  {
    node->next = head;
    head = node;
    ++count;
  }

  node_t *
  pop () LUMEX_NOEXCEPT
  {
    node_t *node = head;
    head = node->next;
    --count;
    return node;
  }
};

// Share the limit across the pass, but give each callback its own list.
// A spill inside a callback must never run a sibling or another root.
struct pass_t
{
  std::size_t limit;
  batch_t *children;

  void
  append (batch_t &to, node_t *node) LUMEX_NOEXCEPT
  {
    if (to.count == limit)
      drain (to);
    to.push (node);
  }

  void
  reclaim (node_t *node, batch_t &next) LUMEX_NOEXCEPT
  {
    batch_t local = {};
    batch_t *parent = children;
    children = &local;
    g_domain.reclaimed.fetch_add (1, std::memory_order_relaxed);
    node->reclaim (node);
    children = parent;
    // Only a completed callback contributes to the next generation.
    while (local.head != nullptr)
      append (next, local.pop ());
  }

  // Return only the protected residue, at most half the current limit.
  // With at most one successor per callback, the next generation plus
  // the residue always fits, so even a long chain needs no recursive call.
  void
  drain (batch_t &batch) LUMEX_NOEXCEPT
  {
    while (batch.head != nullptr)
      {
        node_t *ready = select_ready (batch.head, batch.count);
        // Each retained node occupied a distinct slot in this scan.
        // Slots can grow independently of the initial count estimate.
        if (2 * batch.count > limit)
          limit = 2 * batch.count;
        if (ready == nullptr)
          break;
        batch_t next = {};
        while (ready != nullptr)
          {
            node_t *node = ready;
            ready = node->next;
            reclaim (node, next);
          }
        if (batch.count + next.count > limit)
          drain (next);
        // Two protected residues fit even when their scans saw
        // different slots. Recheck both after the last callback.
        while (next.head != nullptr)
          batch.push (next.pop ());
      }
  }
};

// Detach once. Other passes can take new arrivals without waiting for this
// thread. Only the final protected residue goes back on the shared lists.
void
run_pass () LUMEX_NOEXCEPT
{
  batch_t batch = {};
  batch.count = take_all (batch.head);
  if (batch.count == 0)
    return;
  g_domain.pending.fetch_sub (batch.count, std::memory_order_relaxed);
  pass_t pass = { threshold (), nullptr };
  if (pass.limit < batch.count)
    pass.limit = batch.count;
  t_pass = &pass;
  pass.drain (batch);
  t_pass = nullptr;
  if (batch.count != 0)
    g_domain.pending.fetch_add (batch.count, std::memory_order_relaxed);
  while (batch.head != nullptr)
    push_node (batch.pop ());
}

// A cleanup succeeds only if its marker survives the entire pass. An
// automatic pass enters before detaching any nodes, cancels any overlapping
// attempt and leaves only after publishing its residue. It never waits.
void
run_automatic_pass () LUMEX_NOEXCEPT
{
  if ((g_domain.activity.fetch_add (2, std::memory_order_acq_rel) & 1) != 0)
    g_domain.activity.fetch_and (~std::size_t (1), std::memory_order_acq_rel);
  run_pass ();
  g_domain.activity.fetch_sub (2, std::memory_order_release);
}

unsigned long
clock_seconds () LUMEX_NOEXCEPT
{
#if defined(LUMEX_HAZARD_POINTER_TEST_HOOKS)
  test_clock_t const read_clock
      = g_test_clock.load (std::memory_order_acquire);
  if (read_clock != nullptr)
    return read_clock ();
#endif
  return static_cast<unsigned long> (
      std::chrono::duration_cast<std::chrono::seconds> (
          std::chrono::steady_clock::now ().time_since_epoch ())
          .count ());
}

// The first sample arms the timer. Use unsigned elapsed time modulo
// LONG_MAX + 1 so every saved value fits in long, even across rollover
// or with a negative clock epoch. A timestamp can repeat if a full cycle
// (at least 68 years) passes between the recorded time observed by this
// thread and completion of its compare-exchange.
bool
period_over () LUMEX_NOEXCEPT
{
  // Read the comparison value first. Within one cycle a delayed sample
  // then loses to a newer timestamp installed by another thread.
  long last = g_domain.last_seconds.load (std::memory_order_acquire);
  unsigned long const now = clock_seconds () & kSecondsMask;
  bool const armed = last >= 0;
  if (armed
      && ((now - static_cast<unsigned long> (last)) & kSecondsMask)
             < kPassPeriodSeconds)
    return false;
  return g_domain.last_seconds.compare_exchange_strong (
             last, static_cast<long> (now), std::memory_order_release,
             std::memory_order_relaxed)
         && armed;
}
} // namespace

void
reader_fence (slot_t *slot) LUMEX_NOEXCEPT
{
  reader_fence ();
  static_cast<record_t *> (slot)->handshake.exchange (
      0, std::memory_order_acq_rel);
  LUMEX_HAZARD_POINTER_TEST_POINT (reader_linked);
}

slot_t *
acquire_slot ()
{
  return take_one ();
}

void
acquire_slots (slot_t **out, std::size_t count)
{
  std::size_t got = 0;
#if LUMEX_COMPILER_HAS_EXCEPTIONS
  try
    {
#endif
      for (; got < count; ++got)
        {
          out[got] = take_one ();
        }
#if LUMEX_COMPILER_HAS_EXCEPTIONS
    }
  catch (...)
    {
      for (std::size_t i = 0; i < got; ++i)
        {
          release_slot (out[i]);
        }
      throw;
    }
#endif
}

void
release_slot (slot_t *slot) LUMEX_NOEXCEPT
{
  // Ends the protection; the release store orders the reader's last use of
  // the object before the reclamation that sees null.
  slot->value.store (nullptr, std::memory_order_release);
  cache_t *cache = get_cache ();
  if (LUMEX_ATTRIBUTE_LIKELY_COND (cache != nullptr
                                   && cache->count < kCacheCapacity))
    {
      cache->items[cache->count] = slot;
      ++cache->count;
      return;
    }
  record_t *rec = static_cast<record_t *> (slot);
  mark_pooled (rec);
  push_chain (rec, rec, 1);
}

void
retire_node (node_t *node) LUMEX_NOEXCEPT
{
  LUMEX_ASSERT (node != nullptr);
  LUMEX_ASSERT (node->reclaim != nullptr);
  // An object is retired at most once: a fresh node points at itself.
  LUMEX_ASSERT (node->next == node);
  // Keep the retirement fence for old readers.
  std::atomic_thread_fence (std::memory_order_seq_cst);
  g_domain.retired.fetch_add (1, std::memory_order_relaxed);
  if (t_pass != nullptr && t_pass->children != nullptr)
    {
      // Mark this retirement even while append drains a full list.
      node->next = nullptr;
      t_pass->append (*t_pass->children, node);
      LUMEX_HAZARD_POINTER_TEST_POINT (retire_pushed);
      return;
    }
  // Reserve first. Another thread can take the node as soon as it is linked.
  std::size_t const waiting
      = g_domain.pending.fetch_add (1, std::memory_order_relaxed) + 1;
  push_node (node);
  LUMEX_HAZARD_POINTER_TEST_POINT (retire_pushed);
  bool due = waiting >= threshold ();
  if (!due && (waiting % kClockSample) == 0)
    {
      due = period_over ();
    }
  if (due)
    run_automatic_pass ();
}

bool
reclaim_or_retire (node_t *node) LUMEX_NOEXCEPT
{
  LUMEX_ASSERT (node != nullptr);
  LUMEX_ASSERT (node->reclaim != nullptr);
  // An object is retired at most once: a fresh node points at itself.
  LUMEX_ASSERT (node->next == node);
  block_t *blocks = begin_scan ();
  bool const held
      = slots_hold (blocks, reinterpret_cast<std::uintptr_t> (node));
  finish_scan ();
  if (held)
    {
      // Somebody names it (or a reader announced it and has not validated
      // yet): the ordinary path, which keeps it until nobody does.
      retire_node (node);
      return false;
    }
  g_domain.retired.fetch_add (1, std::memory_order_relaxed);
  if (t_pass != nullptr && t_pass->children != nullptr)
    t_pass->reclaim (node, *t_pass->children);
  else
    {
      g_domain.reclaimed.fetch_add (1, std::memory_order_relaxed);
      node->reclaim (node);
    }
  return true;
}

void
clean_up () LUMEX_NOEXCEPT
{
  if (t_pass != nullptr)
    {
      return;
    }
  unsigned spins = 0;
  while (g_domain.cleanup_lock.exchange (1, std::memory_order_acquire) != 0)
    backoff (spins);
  for (;;)
    {
      std::size_t expected = 0;
      if (!g_domain.activity.compare_exchange_strong (
              expected, 1, std::memory_order_acq_rel))
        {
          if (spins == 0)
            LUMEX_HAZARD_POINTER_TEST_POINT (cleanup_waiting);
          backoff (spins);
          continue;
        }
      run_pass ();
      expected = 1;
      if (g_domain.activity.compare_exchange_strong (
              expected, 0, std::memory_order_acq_rel))
        break;
    }
  g_domain.cleanup_lock.store (0, std::memory_order_release);
}

statistics_t
statistics () LUMEX_NOEXCEPT
{
  statistics_t result;
  // All pool updates are read-modify-write operations. Acquiring the
  // count sees the record allocations of every push it includes.
  result.pooled_records = g_domain.pooled.load (std::memory_order_acquire);
  result.records = g_domain.records.load (std::memory_order_relaxed);
  result.retired = g_domain.retired.load (std::memory_order_relaxed);
  result.reclaimed = g_domain.reclaimed.load (std::memory_order_relaxed);
  result.passes = g_domain.passes.load (std::memory_order_relaxed);
  return result;
}

#if defined(LUMEX_HAZARD_POINTER_TEST_HOOKS)
void
test_point (int id) LUMEX_NOEXCEPT
{
  test_handler_t handler = g_test_handler.load (std::memory_order_acquire);
  if (handler != nullptr)
    {
      handler (id);
    }
}

void
set_test_handler (test_handler_t handler) LUMEX_NOEXCEPT
{
  g_test_handler.store (handler, std::memory_order_release);
}

void
set_test_linear_scan (bool enabled) LUMEX_NOEXCEPT
{
  g_test_linear_scan.store (enabled, std::memory_order_relaxed);
}

void
set_test_clock (test_clock_t read_clock) LUMEX_NOEXCEPT
{
  g_domain.last_seconds.store (-1, std::memory_order_relaxed);
  g_test_clock.store (read_clock, std::memory_order_release);
}
#endif
} // namespace engine
} // namespace hazard_pointer
} // namespace core
} // namespace lumex

#if defined(__clang__)
#pragma clang diagnostic pop
#endif
