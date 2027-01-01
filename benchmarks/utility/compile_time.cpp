#include <cstdint>

#if defined(LUMEX_BENCH_LIBRARY)
#include "lumex/core/utility/bit/LumexBit.hpp"
#else
#include "shifts.hpp"
#endif

std::uint32_t
swap_word (std::uint32_t value)
{
#if defined(LUMEX_BENCH_LIBRARY)
  return lumex::core::utility::bit::byte_swap (value);
#else
  return bench::reverse_bytes (value);
#endif
}
