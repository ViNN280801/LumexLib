#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <system_error>
#include <vector>

#include "common/bytes.hpp"
#include "common/measure.hpp"
#include "decode_reading.hpp"
#include "lumex/core/protocol/LumexProtocol"
#include "shifts.hpp"

namespace
{
using bytes_t = std::vector<std::uint8_t>;
using lumex::core::protocol::error::protocol_errc;

void
check (bytes_t const &input, std::uint32_t ticks, std::uint16_t level)
{
  auto const result = bench::decode_reading (input);
  auto const reference = bench::decode_shifts (input);
  if (!result || result->ticks () != ticks || result->level () != level
      || reference.state != bench::status::success || reference.ticks != ticks
      || reference.level != level)
    throw std::runtime_error ("Decoded fields differ from the check vector");
}

void
check_error (bytes_t const &input, protocol_errc error, bench::status state)
{
  auto const result = bench::decode_reading (input);
  if (result || result.error () != error
      || bench::decode_shifts (input).state != state)
    throw std::runtime_error ("Unexpected result for a malformed reading");
}

std::uint64_t
token (std::uint32_t ticks, std::uint16_t level)
{
  return (static_cast<std::uint64_t> (ticks) << 16) | level;
}
} // namespace

int
main ()
{
  check ({ 0, 0, 0, 0, 0, 0 }, 0, 0);
  check ({ 0x78, 0x56, 0x34, 0x12, 0xAB, 0xCD }, 0x12345678U, 0xABCDU);
  check ({ 0x01, 0x23, 0x45, 0xFE, 0x67, 0x89 }, 0xFE452301U, 0x6789U);
  check ({ 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF }, 0xFFFFFFFFU, 0xFFFFU);
  for (std::size_t size = 0; size < 6; ++size)
    check_error (bytes_t (size, 0xFF), protocol_errc::truncated,
                 bench::status::truncated);
  check_error (bytes_t (7, 0xFF), protocol_errc::trailing_bytes,
               bench::status::trailing_bytes);

  auto const inputs = bench::make_inputs (6);
  for (auto const &input : inputs)
    {
      auto const reference = bench::decode_shifts (input);
      check (input, reference.ticks, reference.level);
    }

  auto const decode = [&] (std::size_t i) -> std::uint64_t {
    auto const result = bench::decode_reading (inputs.at (i % inputs.size ()));
    if (!result)
      throw std::runtime_error ("Protocol decode failed");
    return token (result->ticks (), result->level ());
  };
  auto const shifts = [&] (std::size_t i) -> std::uint64_t {
    auto const result = bench::decode_shifts (inputs.at (i % inputs.size ()));
    if (result.state != bench::status::success)
      throw std::runtime_error ("Shift decode failed");
    return token (result.ticks, result.level);
  };
  bench::compare ("decode-6", 6, 1000000, "Lumex",
                  sizeof (bench::decode_reading (inputs.front ())), decode,
                  "Shifts", sizeof (bench::decode_shifts (inputs.front ())),
                  shifts);
}
