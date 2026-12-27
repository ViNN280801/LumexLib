#include <memory>
#include <thread>

#include "Modules.hpp"

namespace
{
std::unique_ptr<lumex::core::hazard_pointer::hazard_pointer> g_holder;
}

namespace fixture
{
void
hold (std::atomic<item *> &source)
{
  g_holder.reset (new lumex::core::hazard_pointer::hazard_pointer (
      lumex::core::hazard_pointer::make_hazard_pointer ()));
  item *const held = g_holder->protect (source);
  static_cast<void> (held);
}

void
let_go ()
{
  g_holder.reset ();
}

std::size_t
records_seen_by_holder ()
{
  return lumex::core::hazard_pointer::engine::statistics ().records;
}

#if LUMEX_ATOMIC_SMART_PTR_HAS_LOCK_FREE
bool
read_boxes (boxes_t &boxes, replace_t replace)
{
  return boxes.immediate.snapshot (
      [&] (std::shared_ptr<int> const &first) -> bool
        {
          return boxes.deferred.snapshot (
              [&] (std::shared_ptr<int> const &second) -> bool
                {
                  std::thread writer ([&] { replace (boxes); });
                  writer.join ();
                  return boxes.deleted.load () == 0 && first && second
                         && first.use_count () == 1 && second.use_count () == 1
                         && *first == 17 && *second == 23;
                });
        });
}
#endif
} // namespace fixture
