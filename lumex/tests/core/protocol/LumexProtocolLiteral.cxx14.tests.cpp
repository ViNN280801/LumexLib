#include <cstdint>
#include <limits>
#include <string>
#include <type_traits>

#include <gtest/gtest.h>

#include "lumex/core/protocol/LumexProtocol"

TEST (LumexProtocolLiteralTest, MostNegativeKeyAndEnumerator)
{
  namespace protocol = lumex::core::protocol;
  enum class code : std::int64_t
  {
    minimum = (std::numeric_limits<std::int64_t>::min) ()
  };
  static constexpr protocol::layout::detail::key_text key (code::minimum);
  constexpr protocol::field::detail::enum_distance<code> distance (
      code::minimum);
  static_assert (distance.negative
                     && distance.magnitude == (std::uint64_t (1) << 63),
                 "absolute magnitude");
  static_assert (std::is_trivially_destructible<decltype (distance)>::value,
                 "enum distance");
  static_assert (key.size == 20 && key.data[0] == '-', "signed key");
  EXPECT_EQ (std::string (key.data, key.size), "-9223372036854775808");
}
