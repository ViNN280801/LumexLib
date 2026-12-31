#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "boost_encode.hpp"
#include "common/bytes.hpp"
#include "common/measure.hpp"
#include "lumex/core/base64/LumexBase64"

namespace
{
using lumex::core::base64::encode::encoder;

void
check (std::vector<std::uint8_t> const &bytes, char const *expected)
{
  if (encoder::encode (bytes) != expected
      || bench::boost_encode (bytes) != expected)
    throw std::runtime_error ("Base64 check vector mismatch");
}

std::uint64_t
token (std::string const &text, std::size_t i)
{
  return (static_cast<std::uint64_t> (text.size ()) << 8)
         | static_cast<unsigned char> (text.at (i % text.size ()));
}

void
run (char const *name, std::size_t size)
{
  auto const inputs = bench::make_inputs (size);
  std::size_t lumex_capacity = 0;
  std::size_t boost_capacity = 0;
  for (auto const &bytes : inputs)
    {
      auto const encoded = encoder::encode (bytes);
      auto const reference = bench::boost_encode (bytes);
      if (encoded.empty () || encoded != reference)
        throw std::runtime_error ("Base64 output mismatch");
      lumex_capacity = (std::max) (lumex_capacity, encoded.capacity ());
      boost_capacity = (std::max) (boost_capacity, reference.capacity ());
    }

  auto const lumex_encode = [&inputs] (std::size_t i) {
    return token (encoder::encode (inputs.at (i % inputs.size ())), i);
  };
  auto const boost_encode = [&inputs] (std::size_t i) {
    return token (bench::boost_encode (inputs.at (i % inputs.size ())), i);
  };
  bench::compare (name, size, 2U * 1024U * 1024U / size, "Lumex",
                  lumex_capacity, lumex_encode, "Boost", boost_capacity,
                  boost_encode);
}
} // namespace

int
main ()
{
  check ({}, "");
  check ({ 'f' }, "Zg==");
  check ({ 'f', 'o' }, "Zm8=");
  check ({ 'f', 'o', 'o' }, "Zm9v");
  check ({ 0xFB, 0xFF }, "+/8=");
  run ("encode-64", 64);
  run ("encode-65536", 65536);
}
