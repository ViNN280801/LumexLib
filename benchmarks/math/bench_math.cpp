#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>

#include "common/measure.hpp"
#include "lumex/core/math/LumexMath"
#include "wide_add.hpp"

namespace
{
namespace integer = lumex::core::math::integer;

struct addition_t
{
  std::int32_t a;
  std::int32_t b;
  bench::sum_t expected;
};

// A successful zero must have a different token from overflow.
std::uint64_t
success_token (std::int32_t sum)
{
  return std::uint64_t (1) + static_cast<std::uint32_t> (sum);
}
} // namespace

int
main ()
{
  using bench::add_status;
  using limits = std::numeric_limits<std::int32_t>;
  auto const low = (limits::min) ();
  auto const high = (limits::max) ();
  std::array<addition_t, 8> const inputs = { {
      { high - 1, 1, { high, add_status::success } },
      { high, 1, { 0, add_status::overflow } },
      { low, -1, { 0, add_status::overflow } },
      { low + 1, -1, { low, add_status::success } },
      { 42, -42, { 0, add_status::success } },
      { high, high, { 0, add_status::overflow } },
      { low, high, { -1, add_status::success } },
      { low, low, { 0, add_status::overflow } },
  } };

  for (auto const &input : inputs)
    {
      auto const sum = integer::checked_add (input.a, input.b);
      auto const wide = bench::wide_add (input.a, input.b);
      auto const expected = input.expected;
      bool const success = expected.status == add_status::success;
      if (sum.has_value () != success || wide.status != expected.status
          || (success
              && (*sum != expected.value || wide.value != expected.value)))
        throw std::runtime_error ("Checked sum mismatch");
    }

  auto const checked = [&inputs] (std::size_t i) -> std::uint64_t {
    auto const &input = inputs[i % inputs.size ()];
    auto const sum = integer::checked_add (input.a, input.b);
    return sum.has_value () ? success_token (*sum) : 0;
  };
  auto const widened = [&inputs] (std::size_t i) -> std::uint64_t {
    auto const &input = inputs[i % inputs.size ()];
    auto const sum = bench::wide_add (input.a, input.b);
    return sum.status == add_status::success ? success_token (sum.value) : 0;
  };
  bench::compare ("add-mixed", 2 * sizeof (std::int32_t), 1048576U, "Lumex",
                  sizeof (integer::optional<std::int32_t>), checked, "int64_t",
                  sizeof (bench::sum_t), widened);
}
