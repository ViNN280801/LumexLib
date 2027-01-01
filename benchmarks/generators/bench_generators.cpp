#include <cstddef>
#include <cstdint>
#include <ctime>
#include <random>
#include <stdexcept>

#include "common/measure.hpp"
#include "lumex/core/generators/LumexGenerators"

namespace
{
using lumex::core::generators::number_generator::DistributionType;
using lumex::core::generators::number_generator::number_generator;

template <typename Draw>
std::uint64_t
checked_batch (Draw const &draw, int low, int high,
               volatile std::uint64_t &observed)
{
  std::uint64_t sum = 0;
  std::uint64_t accepted = 0;
  for (unsigned int n = 0; n < 64U; ++n)
    {
      int const value = draw (low, high);
      if (value >= low && value <= high)
        ++accepted;
      sum += static_cast<std::uint64_t> (value);
    }
  // Each stream has its own observable output. Only counts are comparable.
  observed = sum;
  if (accepted != 64U)
    throw std::runtime_error ("Uniform draw outside the requested range");
  return accepted;
}

void
run (char const *name, int low, int high)
{
  number_generator<int> generator;
  std::random_device device;
  std::mt19937 engine (
      device.entropy () > 0.0
          ? device ()
          : static_cast<std::mt19937::result_type> (std::time (nullptr)));

  auto const lumex_draw = [&generator] (int a, int b) {
    return generator (a, b, DistributionType::UNIFORM);
  };
  auto const standard_draw = [&engine] (int a, int b) {
    return std::uniform_int_distribution<int> (a, b) (engine);
  };

  volatile std::uint64_t left_sum = 0;
  volatile std::uint64_t right_sum = 0;
  auto const left = [&] (std::size_t) -> std::uint64_t {
    return checked_batch (lumex_draw, low, high, left_sum);
  };
  auto const right = [&] (std::size_t) -> std::uint64_t {
    return checked_batch (standard_draw, low, high, right_sum);
  };

  if (left (0) != 64U || right (0) != 64U)
    throw std::runtime_error ("Uniform batch count mismatch");

  bench::compare (name, 2U * sizeof (int), 8192U, "Lumex", sizeof (generator),
                  left, "StdRandom", sizeof (device) + sizeof (engine), right);
}
} // namespace

int
main ()
{
  run ("die", 1, 6);
  run ("percent", 0, 100);
}
