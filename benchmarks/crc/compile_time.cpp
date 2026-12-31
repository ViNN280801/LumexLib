#include <cstdint>
#include <vector>

#if defined(LUMEX_BENCH_LIBRARY)
#include "lumex/core/crc/LumexCrc"
#else
#include "boost_crc32.hpp"
#endif

std::uint32_t
checksum (std::vector<std::uint8_t> const &bytes)
{
#if defined(LUMEX_BENCH_LIBRARY)
  return lumex::core::crc::parametric::Crc32IsoHdlc::calculate (bytes);
#else
  return bench::boost_crc32 (bytes);
#endif
}
