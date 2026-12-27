#include <type_traits>

#include <gtest/gtest.h>

#include "lumex/applied/logging/log/LumexLogging.hpp"

TEST (LumexLoggingLiteralTest, LoggingStateIsShared)
{
  constexpr lumex::applied::logging::log::LumexLogging logger{};
  static_assert (std::is_trivially_destructible<decltype (logger)>::value,
                 "logging facade");
  EXPECT_TRUE (std::is_empty<decltype (logger)>::value);
}
