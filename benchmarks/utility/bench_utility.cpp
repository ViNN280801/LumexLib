#include <array>
#include <cstddef>
#include <cstdint>
#include <random>
#include <stdexcept>

#include "common/measure.hpp"
#include "lumex/core/utility/bit/LumexBit.hpp"
#include "shifts.hpp"

namespace
{
using lumex::core::utility::bit::byte_swap;

void
check (std::uint32_t word, std::uint32_t expected)
{
  if (byte_swap (word) != expected || bench::reverse_bytes (word) != expected)
    throw std::runtime_error ("32-bit byte swap mismatch");
}
} // namespace

int
main ()
{
  check (0, 0);
  check (0xFFFFFFFFU, 0xFFFFFFFFU);
  check (0x12345678U, 0x78563412U);
  check (0x80000001U, 0x01000080U);

  std::mt19937 engine (42);
  std::array<std::uint32_t, 1024> words;
  for (auto &word : words)
    {
      word = static_cast<std::uint32_t> (engine ());
      std::uint32_t expected = 0;
      for (std::uint32_t rest = word, n = 0; n < 4; ++n)
        {
          expected = expected * 256U + rest % 256U;
          rest /= 256U;
        }
      check (word, expected);
    }

  auto const lumex_swap = [&words] (std::size_t i) -> std::uint64_t {
    return byte_swap (words[i % words.size ()]);
  };
  auto const shifts = [&words] (std::size_t i) -> std::uint64_t {
    return bench::reverse_bytes (words[i % words.size ()]);
  };
  bench::compare ("swap32", sizeof (std::uint32_t), 1048576U, "Lumex",
                  sizeof (std::uint32_t), lumex_swap, "Shifts",
                  sizeof (std::uint32_t), shifts);
}
