#include <memory>

#include "Modules.hpp"

namespace fixture
{
void
retire_item (item *object)
{
  object->retire ();
}

void
clean_up_here ()
{
  lumex::core::hazard_pointer::clean_up ();
}

std::size_t
records_seen_by_retirer ()
{
  return lumex::core::hazard_pointer::engine::statistics ().records;
}

#if LUMEX_ATOMIC_SMART_PTR_HAS_LOCK_FREE
void
publish_boxes (boxes_t &boxes)
{
  boxes.nested.store (std::shared_ptr<int> (new int (31),
                                            [&boxes] (int *value)
                                              {
                                                ++boxes.nested_deleted;
                                                delete value;
                                              }));
  boxes.immediate.store (std::shared_ptr<int> (new int (17),
                                               [&boxes] (int *value)
                                                 {
                                                   ++boxes.deleted;
                                                   delete value;
                                                 }));
  boxes.deferred.store (std::shared_ptr<int> (new int (23),
                                              [&boxes] (int *value)
                                                {
                                                  ++boxes.deleted;
                                                  retire_nested (boxes);
                                                  delete value;
                                                }));
}

void
replace_boxes (boxes_t &boxes)
{
  boxes.immediate.store (nullptr);
  boxes.deferred.store (nullptr);
  clean_up_here ();
}
#endif
} // namespace fixture
