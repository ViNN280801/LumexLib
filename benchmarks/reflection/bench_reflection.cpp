#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>

#include "common/measure.hpp"
#include "generated_stage.hpp"
#include "manual_stage.hpp"

int
main ()
{
  using Generated = bench::generated::Stage;
  using Manual = bench::manual::Stage;

  // Keep both lookups opaque to the code consuming the first character.
  char const *(*volatile generated) (Generated) = bench::generated::to_string;
  char const *(*volatile manual) (Manual) = bench::manual::to_string;
  for (unsigned int code = 0; code < 256U; ++code)
    {
      std::string expected = "<Unknown>";
      if (code == 0U)
        expected = "Idle";
      else if (code == 5U)
        expected = "Busy";
      else if (code == 6U)
        expected = "Done";
      auto const left = generated (static_cast<Generated> (code));
      auto const right = manual (static_cast<Manual> (code));
      if (!left || !right || expected != left || expected != right)
        throw std::runtime_error ("Enum label mismatch");
    }

  std::array<std::uint8_t, 8> const codes = { { 0, 1, 5, 4, 6, 255, 0, 7 } };
  auto const lookup = [&] (std::size_t i) -> std::uint64_t {
    auto const stage = static_cast<Generated> (codes[i % codes.size ()]);
    return static_cast<unsigned char> (generated (stage)[0]);
  };
  auto const reference = [&] (std::size_t i) -> std::uint64_t {
    auto const stage = static_cast<Manual> (codes[i % codes.size ()]);
    return static_cast<unsigned char> (manual (stage)[0]);
  };

  bench::compare ("stage-mixed", sizeof (std::uint8_t), 1048576U, "Lumex",
                  sizeof (char const *), lookup, "Switch",
                  sizeof (char const *), reference);
}
