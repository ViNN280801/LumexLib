#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

#include <boost/crc.hpp>

#include "boost_crc32.hpp"
#include "common/bytes.hpp"
#include "common/measure.hpp"
#include "lumex/core/crc/LumexCrc"

namespace
{
using lumex::core::crc::parametric::Crc32IsoHdlc;

void
check (std::vector<std::uint8_t> const &bytes, std::uint32_t expected)
{
  if (Crc32IsoHdlc::calculate (bytes) != expected
      || bench::boost_crc32 (bytes) != expected)
    throw std::runtime_error ("CRC-32/ISO-HDLC check vector mismatch");
}

void
run (char const *name, std::size_t size)
{
  auto const inputs = bench::make_inputs (size);
  for (auto const &bytes : inputs)
    if (Crc32IsoHdlc::calculate (bytes) != bench::boost_crc32 (bytes))
      throw std::runtime_error ("CRC-32/ISO-HDLC output mismatch");

  auto const lumex_crc = [&inputs] (std::size_t i) -> std::uint64_t {
    return Crc32IsoHdlc::calculate (inputs.at (i % inputs.size ()));
  };
  auto const boost_crc = [&inputs] (std::size_t i) -> std::uint64_t {
    return bench::boost_crc32 (inputs.at (i % inputs.size ()));
  };
  // Count the running remainder, excluding the read-only lookup tables.
  bench::compare (name, size, 8U * 1024U * 1024U / size, "Lumex",
                  sizeof (std::uint64_t), lumex_crc, "Boost",
                  sizeof (boost::crc_32_type), boost_crc);
}
} // namespace

int
main ()
{
  check ({}, 0);
  check ({ '1', '2', '3', '4', '5', '6', '7', '8', '9' }, 0xCBF43926U);
  run ("crc32-64", 64);
  run ("crc32-65536", 65536);
}
