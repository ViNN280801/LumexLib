#include <chrono>
#include <string>

#include <gtest/gtest.h>

#include "lumex/applied/logger/logger/LumexLogger.hpp"

TEST (LumexLoggerLiteralTest, EntryWithExplicitTime)
{
#if defined(__cpp_lib_constexpr_string)                                       \
    && __cpp_lib_constexpr_string >= 201907L                                  \
    && !(defined(__clang__) && defined(__GLIBCXX__))
  namespace log = lumex::applied::logger::logger;
  using clock_type = std::chrono::system_clock;
  static_assert (
      []
        {
          log::log_entry_t entry (log::LogLevel::LEVEL_INFO,
                                  std::string (64, 'x'),
                                  clock_type::time_point{});
          log::log_entry_t brief (log::LogLevel::LEVEL_INFO, "ok",
                                  clock_type::time_point{});
          return brief.message == "ok" && entry.message.size () == 64
                 && entry.message.back () == 'x'
                 && entry.timestamp == clock_type::time_point{}
                 && entry.level == log::LogLevel::LEVEL_INFO;
        }(),
      "explicit time avoids a clock read");
  log::log_entry_t entry (log::LogLevel::LEVEL_INFO, "ready",
                          clock_type::time_point{});
  EXPECT_EQ (entry.message, "ready");
#else
  GTEST_SKIP () << "Constant evaluation of std::string unavailable";
#endif
}
