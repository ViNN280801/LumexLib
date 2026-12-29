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

/**
 * @file LumexHazardPointerEngine.hpp
 * @brief The engine behind `hazard_pointer`: hazard slots, retired nodes, the
 * entry points compiled into `lumex::hazard_pointer`, the reader fence and the
 * contract checks.
 * @details One process-wide domain owns every hazard slot and every retired
 * node. A slot (`slot_t`) is a single atomic word that one thread writes and
 * every thread may read; a node (`node_t`) is the two-word record that a
 * retired object carries until its deleter runs. The compiled engine owns
 * the slot pool, the per-thread slot cache, the reader fence, the retired
 * lists and the reclamation pass. Only
 * the free functions below are exported from the library, with signatures that
 * do not depend on the C++ standard.
 *
 * The protocol is the classic one of Maged M. Michael. A reader announces the
 * node it is about to use in its slot, issues a sequentially consistent
 * fence, and re-reads the source: if the source still holds the same pointer,
 * the node cannot be reclaimed. A reclamation pass takes the retired nodes,
 * issues a sequentially consistent fence, scans the active slots and reclaims
 * the nodes that no slot names. Each potential omission of a slot is
 * ordered by an acquire-release operation shared with the scanner. This
 * covers a removal handed to the retiring thread by another thread even
 * under the pre-C++20 fence rules. See the protocol in the module README.
 *
 * `LUMEX_HAZARD_POINTER_DEBUG_ASSERT` checks the preconditions of the
 * reader's operations (a hazard pointer that owns no slot is not used). It is
 * active when `NDEBUG` is not defined, or when
 * `LUMEX_HAZARD_POINTER_DEBUG_CHECKS` is defined to 1, and compiled out
 * otherwise; `retire_node` checks its precondition (an object is retired at
 * most once) in every build with `LUMEX_ASSERT`.
 * `LUMEX_HAZARD_POINTER_TEST_POINT (id)` is empty unless
 * `LUMEX_HAZARD_POINTER_TEST_HOOKS` is defined; tests that define it build the
 * engine themselves and stall threads at named points to make a race
 * deterministic.
 */
#ifndef LUMEX_CORE_HAZARD_POINTER_ENGINE_HPP
#define LUMEX_CORE_HAZARD_POINTER_ENGINE_HPP

#include "lumex/LumexExport.hpp"

#include <atomic>
#include <cstddef>

#include "lumex/core/utility/assert/LumexAssert.hpp"
#include "lumex/core/utility/macros/LumexKeywords.hpp"

#if !defined(LUMEX_HAZARD_POINTER_DEBUG_CHECKS)
#if !defined(NDEBUG)
#define LUMEX_HAZARD_POINTER_DEBUG_CHECKS 1
#else
#define LUMEX_HAZARD_POINTER_DEBUG_CHECKS 0
#endif
#endif

#if LUMEX_HAZARD_POINTER_DEBUG_CHECKS
#define LUMEX_HAZARD_POINTER_DEBUG_ASSERT(cond) LUMEX_ASSERT (cond)
#else
#define LUMEX_HAZARD_POINTER_DEBUG_ASSERT(cond) static_cast<void> (0)
#endif

#if defined(LUMEX_HAZARD_POINTER_TEST_HOOKS)
#define LUMEX_HAZARD_POINTER_TEST_POINT(id)                                   \
  ::lumex::core::hazard_pointer::engine::test_point (                         \
      ::lumex::core::hazard_pointer::engine::id)
#else
#define LUMEX_HAZARD_POINTER_TEST_POINT(id) static_cast<void> (0)
#endif

namespace lumex
{
namespace core
{
namespace hazard_pointer
{
namespace engine
{
/**
 * @brief One hazard slot: the address of the node a thread protects, or null.
 * @details The owning thread stores, every thread reads. A slot lives for the
 * whole process and is reused; the library hands out `slot_t *` and takes it
 * back with `release_slot`.
 */
struct slot_t
{
  std::atomic<void const *> value;
};

/**
 * @brief The record a retired object carries: the next node of the retired
 * list and the function that reclaims the object.
 * @details `next == this` marks a node that is not retired (a fresh object).
 * `reclaim` is set before `retire_node` and runs on whichever thread finds
 * the node unprotected; it must not throw.
 */
struct node_t
{
  node_t *next;
  void (*reclaim) (node_t *);
};

/**
 * @brief Counters of the domain, for tests and diagnostics.
 * @details The counters are sampled individually. `records` is the
 * number of hazard slots ever created (they are never freed), `pooled_records`
 * the number in the shared pool (including transfers in progress, excluding
 * the per-thread caches),
 * `retired` and `reclaimed` the number of nodes ever handed to the domain
 * (`retire_node`, and `reclaim_or_retire`, also when it reclaims at
 * once) and reclaimed,
 * and `passes` the number of nonempty batch scans. The last three count
 * cumulative events modulo the range of `std::size_t`.
 */
struct statistics_t
{
  std::size_t records;
  std::size_t pooled_records;
  std::size_t retired;
  std::size_t reclaimed;
  std::size_t passes;
};

/**
 * @brief Named places where a test may stall a thread
 * (`LUMEX_HAZARD_POINTER_TEST_HOOKS` builds only).
 */
enum test_point_id_t
{
  /// A reader stored its announcement and issued the fence, before it re-reads
  /// the source.
  reader_announced = 1,
  /// A reclamation pass took its nodes and issued the fence, before it reads
  /// the slots.
  pass_fenced = 2,
  /// A scan finished reading slots, before it reclaims.
  pass_scanned = 3,
  /// A scan loaded one slot outside the shared pool.
  slot_read = 9,
  /// A new block has been published and fenced, before any pool push.
  block_fenced = 10,
  /// A pool checkout has set its bit and fenced, before returning the slot.
  checkout_fenced = 11,
  /// `retire_node` pushed a node.
  retire_pushed = 4,
  /// A thread-exit hook is about to hand the cache back.
  cache_evicting = 5,
  /// The reader's fence is about to be issued.
  reader_fenced = 6,
  /// A pop of the pool of free slots holds the pool's lock and is about to
  /// read the link of the slot on top.
  pool_popping = 7,
  /// A chain is visible to poppers, before the pusher returns.
  pool_published = 8
};

#if defined(LUMEX_HAZARD_POINTER_TEST_HOOKS)
/// Keep the original enum definition identical across engine versions.
enum additional_test_point_id_t
{
  /// The reader has synchronized on the private record before validation.
  reader_linked = 12,
  /// A cleanup attempt found an automatic pass in progress.
  cleanup_waiting = 13,
  /// A pop found another popper holding the head bit.
  pool_waiting = 14
};

/**
 * @brief The handler type of `set_test_handler`.
 */
using test_handler_t = void (*) (int);

/**
 * @brief Calls the installed handler with a test point id, if any.
 */
LUMEX_HAZARD_POINTER_API void test_point (int id) LUMEX_NOEXCEPT;

/**
 * @brief Installs (or with null removes) the handler of the test points.
 */
LUMEX_HAZARD_POINTER_API void
set_test_handler (test_handler_t handler) LUMEX_NOEXCEPT;

/**
 * @brief Simulates scan table allocation failure. The scan matches each
 * slot against the remaining nodes in the batch.
 */
LUMEX_HAZARD_POINTER_API void
set_test_linear_scan (bool enabled) LUMEX_NOEXCEPT;

/// Replaces the seconds source and resets the timer between tests.
/// Pass null to restore the steady clock.
using test_clock_t = unsigned long (*) ();
void set_test_clock (test_clock_t read_clock) LUMEX_NOEXCEPT;
#endif
/**
 * @brief Marks a node as not retired.
 */
inline void
init_node (node_t &node) LUMEX_NOEXCEPT
{
  node.next = &node;
  node.reclaim = nullptr;
}

/**
 * @brief The original fence for legacy callers of the low-level engine.
 * @note Use the overload taking a slot for cross-thread removal.
 */
inline void
reader_fence () LUMEX_NOEXCEPT
{
  LUMEX_HAZARD_POINTER_TEST_POINT (reader_fenced);
  std::atomic_thread_fence (std::memory_order_seq_cst);
}

/**
 * @brief Orders a reader's announcement against a concurrent scan before
 * the reader validates its source.
 * @param[in] slot The reader's slot acquired from this engine.
 */
LUMEX_HAZARD_POINTER_API void reader_fence (slot_t *slot) LUMEX_NOEXCEPT;

/**
 * @brief Takes a hazard slot for the calling thread.
 * @return A slot whose value is null, owned by the caller until
 * `release_slot`.
 * @throws std::bad_alloc when a new block of slots cannot be allocated.
 * @details Takes it from the per-thread cache, then from the shared pool,
 * then from a new block. A cache hit uses only local state. A pool pop
 * can wait for another thread holding the pop bit.
 */
LUMEX_HAZARD_POINTER_API slot_t *acquire_slot ();

/**
 * @brief Takes `count` hazard slots at once, all or none.
 * @param[out] out Receives `count` slots.
 * @param[in] count Number of slots.
 * @throws std::bad_alloc when a new block cannot be allocated; the slots
 * taken so far are returned to the pool and `out` is not meaningful.
 */
LUMEX_HAZARD_POINTER_API void acquire_slots (slot_t **out, std::size_t count);

/**
 * @brief Clears a slot (ending the protection) and gives it back.
 * @param[in] slot A slot from `acquire_slot`.
 * @note Safe to call from a thread-exit hook and during static destruction.
 */
LUMEX_HAZARD_POINTER_API void release_slot (slot_t *slot) LUMEX_NOEXCEPT;

/**
 * @brief Hands a retired object to the domain.
 * @param[in] node The node of an object whose `reclaim` is set and whose
 * `next` still points at itself.
 * @details A pass can reclaim the object once no slot names its node.
 * This call may run deleters. Other threads can do so concurrently.
 * Synchronize access to shared state. Inside a deferred pass, nested
 * retirements can run descendant deleters if the local list fills up.
 * Retiring a node twice aborts through `LUMEX_ASSERT`.
 */
LUMEX_HAZARD_POINTER_API void retire_node (node_t *node) LUMEX_NOEXCEPT;

/**
 * @brief Reclaims an object now when no slot names it, otherwise retires it.
 * @param[in] node The node of an object that was removed from the shared
 * structure (the removing store happened before this call), whose `reclaim`
 * is set and whose `next` still points at itself.
 * @return True when the object was reclaimed before the call returned; false
 * when a slot named it and it was handed to the domain like `retire_node`.
 * @details Scans pool membership masks and the slots outside the pool
 * for the one address of `node` (no allocation) instead of waiting for
 * a pass over all retired nodes. Immediate reclamation runs on the calling
 * thread without a lock, so the deleter may use hazard pointers and retire
 * other objects. A slot held by this thread also protects the object
 * and causes the call to retire it and return false.
 * Retiring or reclaiming a node twice aborts through `LUMEX_ASSERT`.
 */
LUMEX_HAZARD_POINTER_API bool reclaim_or_retire (node_t *node) LUMEX_NOEXCEPT;

/**
 * @brief Waits for deferred passes and reclaims unprotected retired nodes.
 * @details Returns immediately inside a deferred pass. A stalled pass or
 * continuous automatic passes can delay an external cleanup indefinitely.
 * Stop producers and readers before final cleanup.
 */
LUMEX_HAZARD_POINTER_API void clean_up () LUMEX_NOEXCEPT;

/**
 * @brief Reads the counters of the domain.
 */
LUMEX_HAZARD_POINTER_API statistics_t statistics () LUMEX_NOEXCEPT;

} // namespace engine
} // namespace hazard_pointer
} // namespace core
} // namespace lumex

#endif // !LUMEX_CORE_HAZARD_POINTER_ENGINE_HPP
