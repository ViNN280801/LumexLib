#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <stdexcept>

#include "common/measure.hpp"
#include "lumex/core/units/LumexUnits"

namespace
{
namespace units = lumex::core::units;
using conversion_t = units::result_t<double, units::conversion_error>;

conversion_t
to_grams (double milligrams)
{
  return units::convert (milligrams,
                         { units::unit_id::gram, units::prefix_id::milli },
                         { units::unit_id::gram, units::prefix_id::none });
}

double
divide (double milligrams)
{
  return milligrams / 1000.0;
}

std::uint64_t
eighths (double grams)
{
  // Each input represents a whole number of eighths of a gram.
  if (!(grams >= 0.125 && grams <= 123.75))
    throw std::runtime_error ("Gram result outside the sample range");
  return static_cast<std::uint32_t> (grams * 8.0);
}
} // namespace

int
main ()
{
  std::array<double, 8> const inputs
      = { { 1000, 250, 500, 125, 1500, 2500, 8000, 123750 } };
  std::array<double, 8> const grams
      = { { 1, 0.25, 0.5, 0.125, 1.5, 2.5, 8, 123.75 } };
  std::equal_to<double> const equal = {};
  for (std::size_t i = 0; i < inputs.size (); ++i)
    {
      auto const result = to_grams (inputs[i]);
      if (!result.has_value () || !equal (result.value (), grams[i])
          || !equal (divide (inputs[i]), grams[i]))
        throw std::runtime_error ("Milligram to gram conversion mismatch");
    }

  auto const convert = [&inputs] (std::size_t i) -> std::uint64_t {
    return eighths (to_grams (inputs[i % inputs.size ()]).value ());
  };
  auto const scale = [&inputs] (std::size_t i) -> std::uint64_t {
    return eighths (divide (inputs[i % inputs.size ()]));
  };
  bench::compare ("mg-to-g", sizeof (double), 16384U, "Lumex",
                  sizeof (conversion_t), convert, "Divide", sizeof (double),
                  scale);
}
