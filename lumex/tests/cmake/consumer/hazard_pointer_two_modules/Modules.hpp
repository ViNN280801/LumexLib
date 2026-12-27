// The interface between the executable and the two libraries of the fixture.
#ifndef LUMEX_TESTS_HAZARD_POINTER_TWO_MODULES_HPP
#define LUMEX_TESTS_HAZARD_POINTER_TWO_MODULES_HPP

#include <atomic>
#include <cstddef>

#if defined(_WIN32)
#if defined(HP_FIXTURE_BUILDING_holder_module)
#define HP_HOLDER_API __declspec (dllexport)
#else
#define HP_HOLDER_API __declspec (dllimport)
#endif
#if defined(HP_FIXTURE_BUILDING_retiring_module)
#define HP_RETIRING_API __declspec (dllexport)
#else
#define HP_RETIRING_API __declspec (dllimport)
#endif
#else
#define HP_HOLDER_API __attribute__ ((visibility ("default")))
#define HP_RETIRING_API __attribute__ ((visibility ("default")))
#endif

#include "lumex/core/atomic/LumexAtomic"
#include "lumex/core/hazard_pointer/LumexHazardPointer"

namespace fixture
{
// A protectable object that counts its deletions in a counter the test owns.
struct item : lumex::core::hazard_pointer::hazard_pointer_obj_base<item>
{
  explicit item (std::atomic<int> *the_counter) : counter (the_counter) {}
  ~item () { counter->fetch_add (1); }
  std::atomic<int> *counter;
};

// holder_module: owns a hazard pointer in its own static storage.
HP_HOLDER_API void hold (std::atomic<item *> &source);
HP_HOLDER_API void let_go ();
HP_HOLDER_API std::size_t records_seen_by_holder ();

// retiring_module: retires objects and runs passes.
HP_RETIRING_API void retire_item (item *object);
HP_RETIRING_API void clean_up_here ();
HP_RETIRING_API std::size_t records_seen_by_retirer ();

#if LUMEX_ATOMIC_SMART_PTR_HAS_LOCK_FREE
namespace sp = lumex::core::atomic::smart_ptr;

struct boxes_t
{
  std::atomic<int> deleted{ 0 };
  std::atomic<int> nested_deleted{ 0 };
  bool nested_waited = false;
  sp::atomic_shared_ptr_lock_free<int> immediate;
  sp::atomic_shared_ptr_lock_free<int, sp::reclaim::deferred> deferred;
  sp::atomic_shared_ptr_lock_free<int, sp::reclaim::deferred> nested;
};

using replace_t = void (*) (boxes_t &);
HP_HOLDER_API bool read_boxes (boxes_t &boxes, replace_t replace);
HP_RETIRING_API void publish_boxes (boxes_t &boxes);
HP_RETIRING_API void replace_boxes (boxes_t &boxes);

void retire_nested (boxes_t &boxes);
#endif
} // namespace fixture

#endif
