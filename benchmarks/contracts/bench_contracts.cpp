#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>

#include "common/measure.hpp"
#include "lumex/core/contracts/LumexContracts"

namespace
{
std::uint32_t
enforce (std::uint32_t index)
{
  LUMEX_CONTRACT_ASSERT_ENFORCE (index < 4096U);
  return index;
}

std::uint32_t
guard (std::uint32_t index)
{
  if (index >= 4096U)
    std::abort ();
  return index;
}
} // namespace

int
main ()
{
  std::array<std::uint32_t, 8> const indices
      = { { 0, 4095, 12, 67, 2048, 1, 4094, 1023 } };
  for (auto const index : indices)
    if (index >= 4096U || enforce (index) != index || guard (index) != index)
      throw std::runtime_error ("Unexpected index in passing contract");

  auto const contract = [&indices] (std::size_t i) -> std::uint64_t {
    return enforce (indices[i % indices.size ()]);
  };
  auto const branch = [&indices] (std::size_t i) -> std::uint64_t {
    return guard (indices[i % indices.size ()]);
  };
  bench::compare ("enforce", sizeof (std::uint32_t), 1048576U, "Lumex",
                  sizeof (std::uint32_t), contract, "Guard",
                  sizeof (std::uint32_t), branch);
}
