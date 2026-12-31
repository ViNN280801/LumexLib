#ifndef LUMEX_BENCHMARKS_CRC_BOOST_CRC32_HPP
#define LUMEX_BENCHMARKS_CRC_BOOST_CRC32_HPP

#include <cstdint>
#include <vector>

#include <boost/crc.hpp>

namespace bench
{
inline std::uint32_t
boost_crc32 (std::vector<std::uint8_t> const &bytes)
{
  boost::crc_32_type crc;
  if (!bytes.empty ())
    crc.process_bytes (bytes.data (), bytes.size ());
  return static_cast<std::uint32_t> (crc.checksum ());
}
} // namespace bench

#endif // LUMEX_BENCHMARKS_CRC_BOOST_CRC32_HPP
