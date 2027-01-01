#include <cstdint>

#if defined(LUMEX_BENCH_LIBRARY)
#include "lumex/core/math/LumexMath"
using sum_t = lumex::core::math::integer::optional<std::int32_t>;
#else
#include "wide_add.hpp"
using sum_t = bench::sum_t;
#endif

sum_t
add (std::int32_t a, std::int32_t b)
{
#if defined(LUMEX_BENCH_LIBRARY)
  return lumex::core::math::integer::checked_add (a, b);
#else
  return bench::wide_add (a, b);
#endif
}
