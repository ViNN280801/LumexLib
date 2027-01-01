#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <system_error>

#include "common/bytes.hpp"
#include "common/measure.hpp"
#include "lumex/core/framing/LumexFraming"
#include "slip_loop.hpp"

namespace
{
using lumex::core::framing::codec::bytes_t;
using lumex::core::framing::codec::bytes_view_t;
using lumex::core::framing::codec::framing_errc;
using lumex::core::framing::slip::slip_codec;

void
check (bytes_t const &input, bytes_t const &expected)
{
  slip_codec const codec;
  bytes_t frame;
  bytes_t reference;
  if (!codec.encode (bytes_view_t (input), frame)
      || !bench::slip_loop (input, reference) || frame != expected
      || reference != expected)
    throw std::runtime_error ("SLIP check vector mismatch");
}

void
check_limit ()
{
  slip_codec const codec;
  bytes_t const input (65537U);
  bytes_t frame;
  bytes_t reference;
  auto const result = codec.encode (bytes_view_t (input), frame);
  if (result || result.error () != framing_errc::payload_too_large
      || bench::slip_loop (input, reference) || !frame.empty ()
      || !reference.empty ())
    throw std::runtime_error ("SLIP payload limit mismatch");
}

std::uint64_t
token (bytes_t const &frame, std::size_t i)
{
  if (frame.empty ())
    throw std::runtime_error ("Missing SLIP frame");
  return (static_cast<std::uint64_t> (frame.size ()) << 8)
         | frame.at (i % frame.size ());
}

void
run (char const *name, std::size_t size)
{
  auto inputs = bench::make_inputs (size);
  slip_codec const codec;
  bytes_t frame;
  bytes_t reference;
  frame.reserve (2 * size + 2);
  reference.reserve (2 * size + 2);

  for (auto &input : inputs)
    {
      input.at (0) = 0xC0;
      input.at (1) = 0xDB;
      frame.clear ();
      reference.clear ();
      if (!codec.encode (bytes_view_t (input), frame)
          || !bench::slip_loop (input, reference) || frame != reference)
        throw std::runtime_error ("SLIP frame mismatch");
    }

  auto const encode = [&] (std::size_t i) -> std::uint64_t {
    frame.clear ();
    auto const &bytes = inputs.at (i % inputs.size ());
    if (!codec.encode (bytes_view_t (bytes), frame))
      throw std::runtime_error ("SLIP encoding failed");
    return token (frame, i);
  };
  auto const loop = [&] (std::size_t i) -> std::uint64_t {
    reference.clear ();
    auto const &bytes = inputs.at (i % inputs.size ());
    if (!bench::slip_loop (bytes, reference))
      throw std::runtime_error ("SLIP loop failed");
    return token (reference, i);
  };
  bench::compare (name, size, 2U * 1024U * 1024U / size, "Lumex",
                  frame.capacity (), encode, "SLIP loop", reference.capacity (),
                  loop);
}
} // namespace

int
main ()
{
  check ({}, { 0xC0, 0xC0 });
  check ({ 0xC0, 0, 0xDB }, { 0xC0, 0xDB, 0xDC, 0, 0xDB, 0xDD, 0xC0 });
  check_limit ();
  run ("slip-64", 64);
  run ("slip-65536", 65536);
}
