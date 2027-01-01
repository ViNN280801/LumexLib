#include <cstdint>

#if defined(LUMEX_BENCH_LIBRARY)
#include "lumex/core/contracts/LumexContracts"
#else
#include <cstdlib>
#endif

std::uint32_t
checked_index (std::uint32_t index)
{
#if defined(LUMEX_BENCH_LIBRARY)
  LUMEX_CONTRACT_ASSERT_ENFORCE (index < 4096U);
#else
  if (index >= 4096U)
    std::abort ();
#endif
  return index;
}
