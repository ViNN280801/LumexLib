#if defined(LUMEX_BENCH_LIBRARY)
#include "lumex/core/smart_ptr/LumexSmartPtr"
using observer = lumex::core::smart_ptr::weak_ptr<int>;
#else
#include <memory>
using observer = std::weak_ptr<int>;
#endif

int
observe (observer const &weak)
{
  auto const owner = weak.lock ();
  return owner ? *owner : 0;
}
