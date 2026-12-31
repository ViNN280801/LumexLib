#ifndef LUMEX_BENCHMARKS_COMMON_BYTES_HPP
#define LUMEX_BENCHMARKS_COMMON_BYTES_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

namespace bench
{
// Use one engine draw per byte so every standard library gets the same inputs.
inline std::array<std::vector<std::uint8_t>, 4>
make_inputs (std::size_t size)
{
  std::mt19937 engine (42);
  std::array<std::vector<std::uint8_t>, 4> inputs;
  for (std::size_t i = 0; i < inputs.size (); ++i)
    {
      inputs[i].resize (size);
      for (auto &byte : inputs[i])
        byte = static_cast<std::uint8_t> (engine ());
    }
  return inputs;
}
} // namespace bench

#endif
