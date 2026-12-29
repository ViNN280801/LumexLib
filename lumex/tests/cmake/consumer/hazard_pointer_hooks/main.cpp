// Deterministic tests of the hazard pointer protocol. The engine in this
// executable is built with test hooks, so a thread can be stalled at a named
// point: right after a reader announced and fenced, or inside a reclamation
// pass after it read the slots. With the two threads held there, the outcome
// of the race between "the reader announced" and "the object was removed" is
// not a matter of timing. A pop of the pool of free slots can be held the same
// way, inside its lock. Exit code 0 means every check passed. The fixture is
// also built with ThreadSanitizer (-DSANITIZE=thread), which then checks the
// ordering of the held interleavings as well.

#include <atomic>
#include <chrono>
#include <climits>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <new>
#include <thread>
#include <utility>
#include <vector>

#include "lumex/core/hazard_pointer/LumexHazardPointer"

namespace hp = lumex::core::hazard_pointer;
namespace engine = lumex::core::hazard_pointer::engine;

static int g_failures = 0;

#define CHECK(condition)                                                      \
  do                                                                          \
    {                                                                         \
      if (!(condition))                                                       \
        {                                                                     \
          std::fprintf (stderr, "%s:%d: CHECK failed: %s\n", __FILE__,        \
                        __LINE__, #condition);                                \
          ++g_failures;                                                       \
        }                                                                     \
    }                                                                         \
  while (false)

// ThreadSanitizer brings its own operator new and delete, so the injected
// allocation failure (a replaced operator new) and the check that needs it are
// left out of a ThreadSanitizer build.
#if defined(__SANITIZE_THREAD__)
#define HOOKS_UNDER_TSAN 1
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define HOOKS_UNDER_TSAN 1
#endif
#endif

// --- injected allocation failure
// -----------------------------------------------

#if !defined(HOOKS_UNDER_TSAN)
namespace
{
// -1: off; n >= 0: the allocation that finds the counter at 0 throws.
std::atomic<int> g_fail_after (-1);
}

void *
operator new (std::size_t size)
{
  int const left = g_fail_after.load ();
  if (left >= 0 && g_fail_after.fetch_sub (1) == 0)
    {
      throw std::bad_alloc ();
    }
  void *memory = std::malloc (size != 0 ? size : 1);
  if (memory == nullptr)
    {
      throw std::bad_alloc ();
    }
  return memory;
}

void
operator delete (void *memory) noexcept
{
  std::free (memory);
}

void
operator delete (void *memory, std::size_t) noexcept
{
  std::free (memory);
}
#endif

namespace
{
struct node : hp::hazard_pointer_obj_base<node>
{
  explicit node (std::atomic<int> &the_deleted)
      : deleted (the_deleted), alive_marker (0x600D)
  {
  }
  ~node ()
  {
    alive_marker = 0xDEAD;
    deleted.fetch_add (1);
  }

  std::atomic<int> &deleted;
  int alive_marker;
};

// --- stalling threads at test points ------------------------------------

std::atomic<int> g_stall_point (0);
std::atomic<bool> g_arrived (false);
std::atomic<bool> g_release (false);
thread_local bool t_stalls = false;
thread_local std::vector<int> t_events;
thread_local bool t_records = false;

void
handler (int id)
{
  if (t_records)
    {
      t_events.push_back (id);
    }
  if (t_stalls && id == g_stall_point.load ())
    {
      g_arrived.store (true);
      while (!g_release.load ())
        {
          std::this_thread::yield ();
        }
    }
}

void
arm (int point)
{
  g_stall_point.store (point);
  g_arrived.store (false);
  g_release.store (false);
}

void
wait_until_arrived ()
{
  while (!g_arrived.load ())
    {
      std::this_thread::yield ();
    }
}

void
release ()
{
  g_release.store (true);
}

// --- the checks
// --------------------------------------------------------------

// A try_protect issues the reader's fence before it re-reads the source, and
// the announcement is complete when the test point after the fence is hit.
void
check_fence_comes_before_the_reload ()
{
  std::atomic<int> deleted (0);
  std::atomic<node *> source (new node (deleted));
  hp::hazard_pointer holder = hp::make_hazard_pointer ();
  t_records = true;
  t_events.clear ();
  node *ptr = source.load ();
  bool const ok = holder.try_protect (ptr, source);
  t_records = false;
  CHECK (ok);
  CHECK (t_events.size () == 3);
  if (t_events.size () == 3)
    {
      CHECK (t_events[0] == engine::reader_fenced);
      CHECK (t_events[1] == engine::reader_linked);
      CHECK (t_events[2] == engine::reader_announced);
    }
  holder.reset_protection ();
  node *old = source.exchange (nullptr);
  old->retire ();
  hp::clean_up ();
  CHECK (deleted.load () == 1);
}

// A reader announced and waits before it re-reads. The object is removed and
// retired meanwhile and a pass runs: it must see the announcement and keep the
// object. When the reader goes on, its validation fails.
void
check_pass_sees_a_stalled_announcement ()
{
  std::atomic<int> deleted (0);
  node *const a = new node (deleted);
  node *const b = new node (deleted);
  std::atomic<node *> source (a);
  std::atomic<bool> reader_result (true);
  std::atomic<node *> reader_ptr (nullptr);
  arm (engine::reader_announced);
  std::thread reader (
      [&]
        {
          t_stalls = true;
          hp::hazard_pointer holder = hp::make_hazard_pointer ();
          node *ptr = source.load ();
          reader_result.store (holder.try_protect (ptr, source));
          reader_ptr.store (ptr);
          // The holder is destroyed here and ends whatever protection is left.
        });
  wait_until_arrived ();
  source.store (b);
  a->retire ();
  hp::clean_up ();
  CHECK (deleted.load ()
         == 0); // the announcement of the stalled reader holds a
  release ();
  reader.join ();
  CHECK (!reader_result.load ());  // validation saw the removal
  CHECK (reader_ptr.load () == b); // and delivered the new value
  hp::clean_up ();
  CHECK (deleted.load () == 1); // a is free now
  source.store (nullptr);
  b->retire ();
  hp::clean_up ();
  CHECK (deleted.load () == 2);
}

// A pass is stalled after it read the (empty) slots. A reader that still
// holds a stale pointer to the removed object then announces it: its
// validation must fail, so it never touches the object the pass is about to
// delete.
void
check_a_reader_after_the_scan_fails_validation ()
{
  std::atomic<int> deleted (0);
  node *const a = new node (deleted);
  node *const b = new node (deleted);
  std::atomic<node *> source (a);
  node *stale = source.load ();
  source.store (b);
  a->retire ();
  arm (engine::pass_scanned);
  std::thread scanner (
      [&]
        {
          t_stalls = true;
          hp::clean_up ();
        });
  wait_until_arrived ();
  CHECK (deleted.load () == 0); // not yet deleted: the pass waits
  hp::hazard_pointer holder = hp::make_hazard_pointer ();
  bool const ok = holder.try_protect (stale, source);
  CHECK (!ok);
  CHECK (stale == b);
  release ();
  scanner.join ();
  CHECK (deleted.load () == 1); // the pass deleted a, and nobody used it
  holder.reset_protection ();
  source.store (nullptr);
  b->retire ();
  hp::clean_up ();
  CHECK (deleted.load () == 2);
}

// A reader announced and waits before it re-reads. The object is removed and
// handed to reclaim_or_retire from another thread: the scan of that one
// address must see the announcement, keep the object and report false. When
// the reader goes on, its validation fails; a pass then reclaims the object.
void
check_reclaim_or_retire_sees_a_stalled_announcement ()
{
  std::atomic<int> deleted (0);
  node *const a = new node (deleted);
  node *const b = new node (deleted);
  std::atomic<node *> source (a);
  std::atomic<bool> reader_result (true);
  arm (engine::reader_announced);
  std::thread reader (
      [&]
        {
          t_stalls = true;
          hp::hazard_pointer holder = hp::make_hazard_pointer ();
          node *ptr = source.load ();
          reader_result.store (holder.try_protect (ptr, source));
        });
  wait_until_arrived ();
  source.store (b);
  bool const now = a->reclaim_or_retire ();
  CHECK (!now); // the announcement is in a slot
  CHECK (deleted.load () == 0);
  CHECK (a->alive_marker == 0x600D);
  release ();
  reader.join ();
  CHECK (!reader_result.load ()); // validation saw the removal
  hp::clean_up ();
  CHECK (deleted.load () == 1); // retired, now free
  source.store (nullptr);
  CHECK (b->reclaim_or_retire ());
  CHECK (deleted.load () == 2);
}

// reclaim_or_retire is stalled after it read the slots and found nothing. A
// reader that still holds a stale pointer to the removed object announces it
// now: its validation must fail, so it never touches the object that the
// stalled call reclaims.
void
check_a_reader_after_the_targeted_scan_fails_validation ()
{
  std::atomic<int> deleted (0);
  node *const a = new node (deleted);
  node *const b = new node (deleted);
  std::atomic<node *> source (a);
  node *stale = source.load ();
  source.store (b);
  std::atomic<bool> reclaimed_now (false);
  arm (engine::pass_scanned);
  std::thread writer (
      [&]
        {
          t_stalls = true;
          reclaimed_now.store (a->reclaim_or_retire ());
        });
  wait_until_arrived ();
  CHECK (deleted.load () == 0); // the call waits after its scan
  hp::hazard_pointer holder = hp::make_hazard_pointer ();
  bool const ok = holder.try_protect (stale, source);
  CHECK (!ok);
  CHECK (stale == b);
  release ();
  writer.join ();
  CHECK (reclaimed_now.load ()); // nobody named it at the scan
  CHECK (deleted.load () == 1);
  holder.reset_protection ();
  source.store (nullptr);
  CHECK (b->reclaim_or_retire ());
  CHECK (deleted.load () == 2);
}

// A pass is stalled after its fence; the slot it will read was released and
// taken again by another thread in the meantime. The new owner announces the
// still-linked object: the pass must read that announcement.
void
check_a_recycled_slot_is_read_by_the_pass ()
{
  std::atomic<int> deleted (0);
  node *const a = new node (deleted);
  std::atomic<node *> source (a);
  // A holder takes a slot and gives it back at once; the next make gets it.
  {
    hp::hazard_pointer first = hp::make_hazard_pointer ();
  }
  node *const spare = new node (deleted);
  spare->retire (); // something for the pass to take
  arm (engine::pass_fenced);
  std::thread scanner (
      [&]
        {
          t_stalls = true;
          hp::clean_up ();
        });
  wait_until_arrived ();
  // The pass fenced and has not read the slots. Another thread announces a,
  // which is still linked.
  std::thread announcer (
      [&]
        {
          hp::hazard_pointer reused = hp::make_hazard_pointer ();
          node *ptr = source.load ();
          CHECK (reused.try_protect (ptr, source));
          // Wait for the pass to finish while holding a.
          release ();
          scanner.join ();
          CHECK (deleted.load () == 1); // spare only
          CHECK (a->alive_marker == 0x600D);
        });
  announcer.join ();
  source.store (nullptr);
  a->retire ();
  hp::clean_up ();
  CHECK (deleted.load () == 2);
}

// clean_up () waits for a pass that is running: when it returns, every
// unprotected object retired before the call is reclaimed, also the ones the
// running pass has taken out of the lists.
void
check_clean_up_waits_for_a_running_pass ()
{
  std::atomic<int> deleted (0);
  node *const a = new node (deleted);
  a->retire ();
  arm (engine::pass_scanned);
  std::thread scanner (
      [&]
        {
          t_stalls = true;
          hp::clean_up (); // takes a, reads the slots, stalls
        });
  wait_until_arrived ();
  std::atomic<bool> returned (false);
  std::thread waiter (
      [&]
        {
          hp::clean_up ();
          returned.store (true);
        });
  std::this_thread::sleep_for (std::chrono::milliseconds (300));
  CHECK (!returned.load ()); // it waits for the pass of the scanner
  CHECK (deleted.load () == 0);
  release ();
  scanner.join ();
  waiter.join ();
  CHECK (returned.load ());
  CHECK (deleted.load () == 1);
}

std::size_t
pass_threshold ()
{
  std::size_t const doubled = 2 * engine::statistics ().records;
  return doubled < 1000 ? 1000 : doubled;
}

// Each group of 64 advances the periodic check once, far below the
// threshold. Point zero stalls only the test clock, after sampling.
void
check_period_across_rollover ()
{
  hp::clean_up ();
  static std::atomic<unsigned long> seconds{ 0 };
  engine::set_test_clock (
      []
        {
          auto const now = seconds.load ();
          handler (0);
          return now;
        });
  std::atomic<int> deleted (0);
  auto const retire_group = [&]
    {
      for (int i = 0; i < 64; ++i)
        (new node (deleted))->retire ();
    };
  auto const sample = [&] (unsigned long now, bool due)
    {
      seconds.store (now);
      auto const before = engine::statistics ().passes;
      retire_group ();
      CHECK (engine::statistics ().passes - before == (due ? 1u : 0u));
    };
  sample (LONG_MAX - 1UL, false);
  sample (LONG_MAX, false);
  sample (LONG_MAX + 1UL, true);
  sample (LONG_MAX + 1UL, false);
  sample (LONG_MAX + 2UL, false);
  sample (LONG_MAX + 3UL, true);
  // One second across the epoch must not trigger an early pass.
  sample (static_cast<unsigned long> (-1), true);
  sample (0, false);
  sample (1, true);
  sample (2, false);
  // A whole cycle after the last accepted sample is indistinguishable
  // from the same second. The next full period still triggers a pass.
  unsigned long const cycle = LONG_MAX + 1UL;
  sample (cycle + 1UL, false);
  sample (cycle + 2UL, false);
  sample (cycle + 3UL, true);
  sample (123456, true);

  arm (0);
  seconds.store (123458);
  std::thread delayed (
      [&]
        {
          t_stalls = true;
          retire_group ();
        });
  auto const deadline
      = std::chrono::steady_clock::now () + std::chrono::seconds (30);
  while (!g_arrived.load () && std::chrono::steady_clock::now () < deadline)
    std::this_thread::yield ();
  CHECK (g_arrived.load ());
  sample (123459, true);
  release ();
  delayed.join ();
  // Both samples were due. The late one must lose the compare-exchange.
  sample (123460, false);
  sample (123461, true);
  engine::set_test_clock (nullptr);
  hp::clean_up ();
  CHECK (deleted.load () == 18 * 64);
}

struct parked_node_t : hp::hazard_pointer_obj_base<parked_node_t>
{
  std::atomic<bool> &entered;
  std::atomic<bool> &resume;
  std::atomic<bool> &completed;

  parked_node_t (std::atomic<bool> &start, std::atomic<bool> &go,
                 std::atomic<bool> &finish)
      : entered (start), resume (go), completed (finish)
  {
  }

  ~parked_node_t ()
  {
    entered.store (true);
    // Rescue a broken engine that waits for us in another retire call.
    auto const deadline
        = std::chrono::steady_clock::now () + std::chrono::seconds (30);
    while (!resume.load () && std::chrono::steady_clock::now () < deadline)
      std::this_thread::yield ();
    completed.store (true);
  }
};

struct parked_parent_t : hp::hazard_pointer_obj_base<parked_parent_t>
{
  parked_node_t *child;
  std::size_t count;
  std::atomic<bool> &inside;
  std::atomic<int> &deleted;

  parked_parent_t (parked_node_t *first, std::size_t size,
                   std::atomic<bool> &active, std::atomic<int> &children)
      : child (first), count (size), inside (active), deleted (children)
  {
  }

  ~parked_parent_t ()
  {
    inside.store (true);
    child->retire ();
    for (std::size_t i = 0; i < count; ++i)
      (new ::node (deleted))->retire ();
    hp::clean_up ();
    inside.store (false);
  }
};

// Suspend a threshold-triggered deleter. A concurrent cleanup must wait
// for it, but a stream of retire calls must keep reclaiming independently.
void
check_a_parked_deleter_bounds_the_backlog (bool nested)
{
  hp::clean_up ();
  auto const limit = pass_threshold ();
  std::atomic<bool> entered (false);
  std::atomic<bool> resume (false);
  std::atomic<bool> completed (false);
  std::atomic<bool> returned (false);
  std::atomic<bool> inside (false);
  std::atomic<int> children (0);
  std::atomic<int> fillers (0);
  std::atomic<int> deleted (0);
  std::thread producer (
      [&]
        {
          auto *child = new parked_node_t (entered, resume, completed);
          if (nested)
            (new parked_parent_t (child, limit, inside, children))->retire ();
          else
            child->retire ();
          for (std::size_t i = 1; i < limit; ++i)
            (new node (fillers))->retire ();
        });
  auto const deadline
      = std::chrono::steady_clock::now () + std::chrono::seconds (30);
  while (!entered.load () && std::chrono::steady_clock::now () < deadline)
    std::this_thread::yield ();
  CHECK (entered.load ());
  CHECK (inside.load () == nested);
  arm (engine::cleanup_waiting);
  bool finished_before_return = false;
  std::thread cleaner (
      [&]
        {
          t_stalls = true;
          hp::clean_up ();
          finished_before_return = completed.load ();
          returned.store (true);
        });
  while (!g_arrived.load () && !returned.load ()
         && std::chrono::steady_clock::now () < deadline)
    std::this_thread::yield ();
  CHECK (g_arrived.load ());
  release ();
  for (std::size_t i = 1; i <= 4 * limit; ++i)
    {
      (new node (deleted))->retire ();
      if (i % limit == 0)
        CHECK (i - static_cast<std::size_t> (deleted.load ()) < limit);
    }
  CHECK (!completed.load ());
  CHECK (!returned.load ());
  resume.store (true);
  producer.join ();
  cleaner.join ();
  CHECK (finished_before_return);
  hp::clean_up ();
  CHECK (!inside.load ());
  CHECK (static_cast<std::size_t> (children.load ()) == (nested ? limit : 0));
  CHECK (static_cast<std::size_t> (deleted.load ()) == 4 * limit);
  CHECK (static_cast<std::size_t> (fillers.load ()) == limit - 1);
}

// An automatic pass starts and finishes inside a cleanup attempt. The
// attempt has already observed a protection. Releasing it before the
// overlapping pass forces the retry to produce a different result.
void
check_cleanup_retries_after_an_overlapping_pass ()
{
  hp::clean_up ();
  std::atomic<int> deleted (0);
  std::atomic<int> fillers (0);
  hp::hazard_pointer holder = hp::make_hazard_pointer ();
  node *const held = new node (deleted);
  holder.reset_protection (held);
  held->retire ();
  arm (engine::pass_scanned);
  std::thread cleaner (
      []
        {
          t_stalls = true;
          hp::clean_up ();
        });
  wait_until_arrived ();
  holder.reset_protection ();
  auto const limit = pass_threshold ();
  for (std::size_t i = 0; i < limit; ++i)
    (new node (fillers))->retire ();
  CHECK (fillers.load () > 0);
  CHECK (deleted.load () == 0);
  release ();
  cleaner.join ();
  CHECK (deleted.load () == 1);
  CHECK (static_cast<std::size_t> (fillers.load ()) == limit);
  hp::clean_up ();
}

// A full generation of parents. Keep one root and two leaves across
// separate scans, then move one protection to a later child.
struct forest_t : hp::hazard_pointer_obj_base<forest_t>
{
  struct state_t
  {
    hp::hazard_pointer root = hp::make_hazard_pointer ();
    hp::hazard_pointer first = hp::make_hazard_pointer ();
    hp::hazard_pointer second = hp::make_hazard_pointer ();
    std::size_t const width = pass_threshold ();
    std::size_t parents = 0;
    bool inside = false;
    bool nested = false;
    std::atomic<int> roots{ 0 };
    std::atomic<int> leaves{ 0 };
  };

  struct parent_t : hp::hazard_pointer_obj_base<parent_t>
  {
    state_t &state;

    explicit parent_t (state_t &shared) : state (shared) {}

    ~parent_t ()
    {
      if (state.inside)
        {
          state.nested = true;
          return;
        }
      state.inside = true;
      ++state.parents;
      auto *a = new ::node (state.leaves);
      auto *b = new ::node (state.leaves);
      if (state.parents == 1)
        {
          state.first.reset_protection (a);
          state.second.reset_protection (b);
        }
      if (state.parents == state.width / 2 + 2)
        {
          CHECK (static_cast<std::size_t> (state.leaves.load ())
                 == state.width - 2);
          state.first.reset_protection (a);
        }
      a->retire ();
      b->retire ();
      state.inside = false;
    }
  };

  state_t &state;

  explicit forest_t (state_t &shared) : state (shared) {}

  ~forest_t ()
  {
    // A single callback fills the pass without sampling the timer.
    auto *held = new ::node (state.roots);
    state.root.reset_protection (held);
    held->retire ();
    for (std::size_t i = 1; i < state.width; ++i)
      (new parent_t (state))->retire ();
  }
};

void
check_branching_with_changing_protection ()
{
  hp::clean_up ();
  for (int linear = 0; linear < 2; ++linear)
    {
      engine::set_test_linear_scan (linear != 0);
      forest_t::state_t state;
      auto const before = engine::statistics ();
      (new forest_t (state))->retire ();
      hp::clean_up ();
      CHECK (!state.nested);
      CHECK (state.parents == state.width - 1);
      CHECK (state.roots.load () == 0);
      CHECK (static_cast<std::size_t> (state.leaves.load ())
             == 2 * state.parents - 2);
      // Seed, parents, two child batches each with a second scan of
      // its protected residue, and the final scan after merging.
      CHECK (engine::statistics ().passes - before.passes == 7);
      state.root.reset_protection ();
      state.first.reset_protection ();
      hp::clean_up ();
      CHECK (state.roots.load () == 1);
      CHECK (static_cast<std::size_t> (state.leaves.load ())
             == 2 * state.parents - 1);
      state.second.reset_protection ();
      hp::clean_up ();
      CHECK (static_cast<std::size_t> (state.leaves.load ())
             == 2 * state.parents);
    }
  engine::set_test_linear_scan (false);
}

// An immediate child runs synchronously but may itself retire objects.
// Its retirements cannot run the siblings buffered by the outer callback.
struct immediate_child_t : hp::hazard_pointer_obj_base<immediate_child_t>
{
  std::atomic<int> &deleted;
  bool parent;

  immediate_child_t (std::atomic<int> &count, bool outer)
      : deleted (count), parent (outer)
  {
  }

  ~immediate_child_t ()
  {
    auto const width = pass_threshold ();
    for (std::size_t i = 0; i < width; ++i)
      (new ::node (deleted))->retire ();
    hp::clean_up ();
    CHECK (deleted.load () == 0);
    if (parent)
      {
        CHECK ((new immediate_child_t (deleted, false))->reclaim_or_retire ());
        CHECK (static_cast<std::size_t> (deleted.load ()) == width);
        (new ::node (deleted))->retire ();
      }
  }
};

void
check_immediate_child_has_its_own_list ()
{
  hp::clean_up ();
  std::atomic<int> deleted (0);
  (new immediate_child_t (deleted, true))->retire ();
  hp::clean_up ();
  CHECK (static_cast<std::size_t> (deleted.load ())
         == 2 * pass_threshold () + 1);
}

// Grow the slot pool after the pass chose its initial limit and fill the
// local list with protected candidates. The callback releases them before
// it returns, so the enclosing cleanup must finish reclaiming them.
struct protected_burst_t : hp::hazard_pointer_obj_base<protected_burst_t>
{
  std::atomic<int> &deleted;
  std::size_t const count;

  protected_burst_t (std::atomic<int> &counter, std::size_t size)
      : deleted (counter), count (size)
  {
  }

  ~protected_burst_t ()
  {
    std::vector<hp::hazard_pointer> holders;
    for (std::size_t i = 0; i < count; ++i)
      {
        holders.push_back (hp::make_hazard_pointer ());
        auto *child = new ::node (deleted);
        holders.back ().reset_protection (child);
        child->retire ();
      }
    hp::clean_up ();
    CHECK (deleted.load () == 0);
  }
};

void
check_protected_burst_can_grow_past_initial_limit ()
{
  hp::clean_up ();
  std::atomic<int> deleted (0);
  auto const count = pass_threshold () + 1;
  engine::set_test_linear_scan (true);
  (new protected_burst_t (deleted, count))->retire ();
  hp::clean_up ();
  engine::set_test_linear_scan (false);
  CHECK (static_cast<std::size_t> (deleted.load ()) == count);
}

// A thread that used the engine gives its cache back when it exits: one
// eviction per thread.
void
check_thread_exit_evicts_the_cache ()
{
  std::atomic<int> evictions (0);
  static std::atomic<int> *counter = nullptr;
  counter = &evictions;
  engine::set_test_handler (
      [] (int id)
        {
          if (id == engine::cache_evicting)
            {
              counter->fetch_add (1);
            }
        });
  std::vector<std::thread> threads;
  for (int i = 0; i < 5; ++i)
    {
      threads.emplace_back (
          []
            {
              hp::hazard_pointer holder = hp::make_hazard_pointer ();
              (void)holder;
            });
    }
  for (std::thread &thread : threads)
    {
      thread.join ();
    }
  engine::set_test_handler (&handler);
  CHECK (evictions.load () == 5);
}

// Run first, while the pool and this thread's cache are empty. The first
// block supplies one slot to the producer and publishes all the rest at
// once. A pop before the producer returns must have a credit to consume.
void
check_publication_accounts_for_the_whole_chain ()
{
  CHECK (engine::statistics ().records == 0);
  arm (engine::pool_published);
  std::thread producer (
      []
        {
          t_stalls = true;
          hp::hazard_pointer const held = hp::make_hazard_pointer ();
          t_stalls = false;
        });
  wait_until_arrived ();
  auto const before = engine::statistics ();
  CHECK (before.records > 1);
  CHECK (before.pooled_records + 1 == before.records);
  {
    hp::hazard_pointer const popped = hp::make_hazard_pointer ();
    auto const during = engine::statistics ();
    CHECK (during.records == before.records);
    CHECK (during.pooled_records <= during.records);
    CHECK (during.pooled_records + 2 == during.records);
  }
  release ();
  producer.join ();
  auto const after = engine::statistics ();
  CHECK (after.pooled_records <= after.records);
}

// A pop holds the lock of the pool and is about to read the link of the slot
// on top; a push gets in meanwhile, so the pop's compare-exchange fails and
// the pop takes the pushed slot instead. The slot it read stays in the pool,
// and the next pop takes it and writes its link when its thread exits. The
// first pop must release what it read when it lets the lock go, or that read
// and the later write are a data race (ThreadSanitizer reports it; without the
// sanitizer this check only proves the interleaving: the pop hit its test
// point twice). No other synchronization may join the two threads: the first
// popper reports its progress with relaxed atomics only.
void
check_a_pop_that_lost_to_a_push_releases_what_it_read ()
{
  // This thread's cache is emptied by taking more slots than it holds, then
  // filled again (eight releases); the ninth release goes to the pool and is
  // its top, and the tenth, made while the pop waits, is the push.
  std::vector<hp::hazard_pointer> held;
  for (int i = 0; i < 18; ++i)
    {
      held.push_back (hp::make_hazard_pointer ());
    }
  for (int i = 0; i < 9; ++i)
    {
      held.pop_back ();
    }
  std::atomic<bool> popped (false);
  std::atomic<bool> may_finish (false);
  std::atomic<int> visits (0);
  arm (engine::pool_popping);
  std::thread first (
      [&]
        {
          t_stalls = true;
          t_records = true;
          t_events.clear ();
          // A fresh thread has an empty cache: this pops from the pool.
          hp::hazard_pointer holder = hp::make_hazard_pointer ();
          t_records = false;
          int seen = 0;
          for (int const id : t_events)
            {
              seen += id == engine::pool_popping ? 1 : 0;
            }
          visits.store (seen, std::memory_order_relaxed);
          popped.store (true, std::memory_order_relaxed);
          while (!may_finish.load (std::memory_order_relaxed))
            {
              std::this_thread::yield ();
            }
        });
  wait_until_arrived ();
  // Disarmed before the release: the second visit of the point must neither
  // stall nor signal (a signal read here would order the first pop's read
  // before the work below).
  g_stall_point.store (0);
  held.pop_back (); // the push: this thread's cache is full
  release ();
  while (!popped.load (std::memory_order_relaxed))
    {
      std::this_thread::yield ();
    }
  // The next pop takes the slot the first pop read and writes its link when
  // the thread exits and hands its cache back.
  std::thread second (
      [] { hp::hazard_pointer const holder = hp::make_hazard_pointer (); });
  second.join ();
  may_finish.store (true, std::memory_order_relaxed);
  first.join ();
  CHECK (visits.load (std::memory_order_relaxed) >= 2);
  held.clear ();
}

// Take every existing record, then obtain the first two slots of a fresh
// block. The first bypasses the pool and the other is popped. Transfer both
// holders before announcing anything. In the direct case the relaxed
// accesses to ready synchronize through the surrounding SC fences. In the
// handoff case a third thread removes both pointers and passes them to the
// scanner by release/acquire alone. This checks results and hook order.
// The memory-order argument still needs a proof.
void
check_moved_holders_protect_in_all_scans (bool handoff)
{
  std::vector<hp::hazard_pointer> busy;
  std::size_t const existing = engine::statistics ().records;
  for (std::size_t i = 0; i < existing; ++i)
    {
      busy.push_back (hp::make_hazard_pointer ());
    }
  std::atomic<int> deleted (0);
  std::atomic<int> extras (0);
  std::atomic<node *> a (new node (deleted));
  std::atomic<node *> b (new node (deleted));
  std::atomic<bool> ready (false);
  std::atomic<bool> done (false);
  std::atomic<bool> removed (false);
  node *first_removed = nullptr;
  node *second_removed = nullptr;
  auto const unlink_both = [&]
    {
      while (!ready.load (std::memory_order_relaxed))
        std::this_thread::yield ();
      first_removed = a.exchange (nullptr, std::memory_order_release);
      second_removed = b.exchange (nullptr, std::memory_order_release);
    };
  bool validated = false;
  bool protected_all = false;
  std::thread remover;
  if (handoff)
    {
      remover = std::thread (
          [&]
            {
              unlink_both ();
              removed.store (true, std::memory_order_release);
            });
    }
  std::thread scanner (
      [&]
        {
          if (handoff)
            {
              while (!removed.load (std::memory_order_acquire))
                std::this_thread::yield ();
            }
          else
            unlink_both ();
          bool const freed_first = first_removed->reclaim_or_retire ();
          bool const freed_second = second_removed->reclaim_or_retire ();
          hp::clean_up (); // small batch
          for (int i = 0; i < 16; ++i)
            (new node (extras))->retire ();
          hp::clean_up (); // hash set including the two protected nodes
          protected_all = !freed_first && !freed_second && deleted.load () == 0
                          && extras.load () == 16;
          done.store (true, std::memory_order_relaxed);
        });
  t_events.clear ();
  t_records = true;
  auto direct = hp::make_hazard_pointer ();
  auto popped = hp::make_hazard_pointer ();
  t_records = false;
  bool published = false;
  bool popped_after_publication = false;
  bool fenced = false;
  for (int event : t_events)
    {
      if (event == engine::block_fenced)
        published = true;
      if (event == engine::pool_popping)
        popped_after_publication = published;
      if (event == engine::checkout_fenced)
        fenced = popped_after_publication;
    }
  std::thread reader (
      [&] (hp::hazard_pointer first, hp::hazard_pointer second)
        {
          node *one = a.load (std::memory_order_relaxed);
          node *two = b.load (std::memory_order_relaxed);
          validated = one && two && first.try_protect (one, a)
                      && second.try_protect (two, b);
          ready.store (true, std::memory_order_relaxed);
          while (!done.load (std::memory_order_relaxed))
            std::this_thread::yield ();
        },
      std::move (direct), std::move (popped));
  if (remover.joinable ())
    remover.join ();
  reader.join ();
  scanner.join ();
  CHECK (fenced);
  CHECK (validated);
  CHECK (protected_all);
  hp::clean_up ();
  CHECK (deleted.load () == 2);
}

// Check the first and last elements of multiple arrays, including the
// boundary between two mask words. All records occupy separate cache lines.
void
check_record_alignment ()
{
  std::vector<engine::slot_t *> records (1050);
  engine::acquire_slots (records.data (), records.size ());
  for (engine::slot_t *slot : records)
    {
      CHECK (reinterpret_cast<std::uintptr_t> (slot) % 64 == 0);
      CHECK (slot->value.load () == nullptr);
      slot->value.store (slot);
    }
  for (engine::slot_t *slot : records)
    {
      CHECK (slot->value.load () == slot);
      engine::release_slot (slot);
    }
}

// Leave several blocks mostly idle, including a mix of cached and pooled
// records. A negative lookup must visit every non-pooled record once. The
// small-batch path finishes the scan only after reading the last slot.
void
check_sparse_scans ()
{
  hp::clean_up ();
  std::vector<hp::hazard_pointer> records;
  for (int i = 0; i < 600; ++i)
    {
      records.push_back (hp::make_hazard_pointer ());
    }
  records.clear ();
  hp::hazard_pointer held = hp::make_hazard_pointer ();
  auto const stats = engine::statistics ();
  CHECK (stats.pooled_records > 512);
  auto const active = stats.records - stats.pooled_records;
  CHECK (active != 0);
  std::atomic<int> deleted (0);
  for (int mode = 0; mode < 5; ++mode)
    {
      int const batch = mode < 2 ? 1 : (mode == 4 ? 8 : 16);
      engine::set_test_linear_scan (mode == 3);
      for (int i = 0; i < batch; ++i)
        {
          (new node (deleted))->retire ();
        }
      t_events.clear ();
      t_records = true;
      if (mode == 0)
        {
          CHECK ((new node (deleted))->reclaim_or_retire ());
        }
      else
        {
          hp::clean_up ();
        }
      t_records = false;
      std::size_t reads = 0;
      std::size_t scans = 0;
      for (int const event : t_events)
        {
          if (event == engine::slot_read)
            {
              ++reads;
            }
          else if (event == engine::pass_scanned)
            {
              CHECK (reads == active);
              ++scans;
            }
        }
      CHECK (scans == 1);
      CHECK (reads == active);
      hp::clean_up ();
    }
  CHECK (deleted.load () == 43);
}

// The pass that matches node by node gives the same answers as the set.
void
check_linear_scan_agrees ()
{
  for (int linear = 0; linear < 2; ++linear)
    {
      engine::set_test_linear_scan (linear != 0);
      std::atomic<int> deleted (0);
      std::vector<node *> nodes;
      std::vector<hp::hazard_pointer> holders;
      for (int i = 0; i < 40; ++i)
        {
          nodes.push_back (new node (deleted));
          holders.push_back (hp::make_hazard_pointer ());
        }
      for (int i = 0; i < 40; ++i)
        {
          if (i % 2 == 0)
            {
              holders[static_cast<std::size_t> (i)].reset_protection (
                  nodes[static_cast<std::size_t> (i)]);
            }
        }
      for (int i = 0; i < 40; ++i)
        {
          nodes[static_cast<std::size_t> (i)]->retire ();
        }
      hp::clean_up ();
      CHECK (deleted.load () == 20);
      holders.clear ();
      hp::clean_up ();
      CHECK (deleted.load () == 40);
    }
  engine::set_test_linear_scan (false);
}

#if !defined(HOOKS_UNDER_TSAN)
// On failure the batch keeps the original protection, leaves empty
// holders empty and gives back any slots already taken.
void
check_a_failed_batch_has_no_effect ()
{
  // Make sure the pool holds some slots and then ask for far more than there
  // are, so that the batch needs a new block.
  engine::statistics_t const start = engine::statistics ();
  std::size_t const wanted = start.records + 3000;
  bool failed_once = false;
  for (int fail_at = 0; fail_at < 6; ++fail_at)
    {
      std::vector<hp::hazard_pointer> holders (wanted);
      std::atomic<int> deleted (0);
      holders.front () = hp::make_hazard_pointer ();
      auto *held = new node (deleted);
      holders.front ().reset_protection (held);
      held->retire ();
      engine::statistics_t const before = engine::statistics ();
      bool thrown = false;
      g_fail_after.store (fail_at);
      try
        {
          hp::make_hazard_pointer_batch (
              lumex::core::span::view::span<hp::hazard_pointer> (
                  holders.data (), holders.size ()));
        }
      catch (std::bad_alloc const &)
        {
          thrown = true;
        }
      g_fail_after.store (-1);
      // First the temporary vector, then a new block of slots.
      if (fail_at < 2)
        CHECK (thrown);
      hp::clean_up ();
      CHECK (deleted.load () == 0);
      CHECK (!holders.front ().empty ());
      if (thrown)
        {
          failed_once = true;
          for (std::size_t i = 1; i < wanted; ++i)
            {
              CHECK (holders[i].empty ());
            }
          engine::statistics_t const after = engine::statistics ();
          // Slots taken before the failure came back (up to one cache of them
          // may sit in the thread's cache instead of the pool).
          std::size_t const free_before = before.pooled_records;
          std::size_t const free_after = after.pooled_records;
          CHECK (free_after + 8 >= free_before);
          CHECK (free_after
                 <= free_before + 8 + (after.records - before.records));
        }
      else
        {
          for (hp::hazard_pointer const &holder : holders)
            {
              CHECK (!holder.empty ());
            }
        }
      hp::clear_hazard_pointer_batch (
          lumex::core::span::view::span<hp::hazard_pointer> (holders.data (),
                                                             holders.size ()));
      hp::clean_up ();
      CHECK (deleted.load () == 1);
    }
  CHECK (failed_once);
}
#endif
} // namespace

int
main ()
{
  engine::set_test_handler (&handler);
  t_records = false;
  check_publication_accounts_for_the_whole_chain ();
  check_fence_comes_before_the_reload ();
  check_pass_sees_a_stalled_announcement ();
  check_a_reader_after_the_scan_fails_validation ();
  check_reclaim_or_retire_sees_a_stalled_announcement ();
  check_a_reader_after_the_targeted_scan_fails_validation ();
  check_a_recycled_slot_is_read_by_the_pass ();
  check_clean_up_waits_for_a_running_pass ();
  check_period_across_rollover ();
  check_a_parked_deleter_bounds_the_backlog (false);
  check_a_parked_deleter_bounds_the_backlog (true);
  CHECK (pass_threshold () == 1000);
  check_branching_with_changing_protection ();
  check_immediate_child_has_its_own_list ();
  check_cleanup_retries_after_an_overlapping_pass ();
  check_thread_exit_evicts_the_cache ();
  check_a_pop_that_lost_to_a_push_releases_what_it_read ();
  check_moved_holders_protect_in_all_scans (false);
  check_moved_holders_protect_in_all_scans (true);
  check_protected_burst_can_grow_past_initial_limit ();
  check_record_alignment ();
  CHECK (pass_threshold () > 1000);
  check_branching_with_changing_protection ();
  check_linear_scan_agrees ();
#if !defined(HOOKS_UNDER_TSAN)
  check_a_failed_batch_has_no_effect ();
#endif
  check_sparse_scans ();
  if (g_failures != 0)
    {
      std::fprintf (stderr, "%d check(s) failed\n", g_failures);
      return 1;
    }
  std::printf ("hazard_pointer_hooks: all checks passed\n");
  return 0;
}
