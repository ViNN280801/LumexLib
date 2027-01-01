#if defined(LUMEX_BENCH_LIBRARY)
#include "lumex/core/generators/LumexGenerators"
#else
#include <random>
#endif

#if defined(LUMEX_BENCH_LIBRARY)
int
draw_uniform (
    lumex::core::generators::number_generator::number_generator<int> const &g,
    int low, int high)
{
  using lumex::core::generators::number_generator::DistributionType;
  return g (low, high, DistributionType::UNIFORM);
}
#else
int
draw_uniform (std::mt19937 &engine, int low, int high)
{
  return std::uniform_int_distribution<int> (low, high) (engine);
}
#endif
