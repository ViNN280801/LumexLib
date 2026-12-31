#include <cstdint>
#include <string>
#include <vector>

#if defined(LUMEX_BENCH_LIBRARY)
#include "lumex/core/base64/LumexBase64"
#else
#include "boost_encode.hpp"
#endif

std::string
encode (std::vector<std::uint8_t> const &bytes)
{
#if defined(LUMEX_BENCH_LIBRARY)
  return lumex::core::base64::encode::encoder::encode (bytes);
#else
  return bench::boost_encode (bytes);
#endif
}
