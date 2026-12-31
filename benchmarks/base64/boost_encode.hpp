#ifndef LUMEX_BENCHMARKS_BASE64_BOOST_ENCODE_HPP
#define LUMEX_BENCHMARKS_BASE64_BOOST_ENCODE_HPP

#include <cstdint>
#include <string>
#include <vector>

#include <boost/archive/iterators/base64_from_binary.hpp>
#include <boost/archive/iterators/transform_width.hpp>

namespace bench
{
inline std::string
boost_encode (std::vector<std::uint8_t> const &bytes)
{
  using bits = boost::archive::iterators::transform_width<
      std::vector<std::uint8_t>::const_iterator, 6, 8>;
  using iterator = boost::archive::iterators::base64_from_binary<bits, char>;

  std::string result;
  result.reserve (4 * ((bytes.size () + 2) / 3));
  // Comparing with the end before dereferencing lets transform_width
  // supply the zero bits for the last partial group.
  for (iterator it (bytes.begin ()), end (bytes.end ()); it != end; ++it)
    result += *it;
  result.append ((3 - bytes.size () % 3) % 3, '=');
  return result;
}
} // namespace bench

#endif // LUMEX_BENCHMARKS_BASE64_BOOST_ENCODE_HPP
