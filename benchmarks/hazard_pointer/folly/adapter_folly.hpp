// Only the standalone comparison needs a local checkout of Folly.
#ifndef LUMEX_BENCHMARKS_HAZARD_POINTER_ADAPTER_FOLLY_HPP
#define LUMEX_BENCHMARKS_HAZARD_POINTER_ADAPTER_FOLLY_HPP

#include <folly/synchronization/Hazptr.h>

struct folly_adapter_t
{
  template <class Node> using base = folly::hazptr_obj_base<Node>;

  // Both engines run reclamation on the retiring thread. Keep Folly's
  // default domain and its thread-local holder cache.
  static void
  initialize ()
  {
    folly::default_hazptr_domain ().clear_executor ();
  }
  static auto
  make ()
  {
    return folly::make_hazard_pointer ();
  }
  static void
  cleanup ()
  {
    folly::hazptr_cleanup ();
  }
};

#endif
