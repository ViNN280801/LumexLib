#include <type_traits>

#include <gtest/gtest.h>

#include "lumex/applied/transport/testing/simulator/LumexDeviceSimulator.hpp"

TEST (LumexSimulatorLiteralTest, NoNakIsAnExplicitEmptyTag)
{
  using tag = lumex::applied::transport::testing::simulator_detail::no_nak_t;
  constexpr tag empty{};
  constexpr tag explicit_tag (0);
  static_assert (std::is_trivially_destructible<decltype (empty)>::value,
                 "no NAK");
  static_assert (!std::is_convertible<int, tag>::value,
                 "explicit construction");
  EXPECT_TRUE (std::is_empty<decltype (explicit_tag)>::value);
}
