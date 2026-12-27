#include <array>
#include <string>
#include <utility>

#include <gtest/gtest.h>

#include "lumex/core/fmt/LumexFormat"

namespace fmt = lumex::core::fmt;

TEST (LumexFormatLiteralTest, VirtualBufferDestruction)
{
#if __cplusplus >= 202002L
  static_assert (
      []
        {
          char out[4]{};
          fmt::Detail::iterator_buffer<char, char *> iterator (out);
          fmt::Detail::truncating_buffer<char, char *> truncated (out, 2);
          fmt::Detail::counting_buffer<char> count;
          return true;
        }(),
      "buffer construction and destruction");
  EXPECT_EQ (fmt::formatted_size ("{}", 123), 3u);
#else
  GTEST_SKIP () << "C++20 virtual destructors unavailable";
#endif
}

TEST (LumexFormatLiteralTest, StringBackedFormatters)
{
#if defined(__cpp_lib_constexpr_string)                                       \
    && __cpp_lib_constexpr_string >= 201907L                                  \
    && !(defined(__clang__) && defined(__GLIBCXX__))
  static_assert (
      []
        {
          std::string storage ("abc");
          fmt::Detail::string_buffer<char> target (storage);
          fmt::Detail::basic_string_ref<char> text (storage);
          fmt::Detail::chrono_formatter<char> chrono;
          fmt::formatter<std::pair<int, int>> pair;
          fmt::formatter<std::array<int, 2>> range;
          return text.size () == 3 && text.data () == storage.data ();
        }(),
      "string-backed formatters");
  EXPECT_EQ (fmt::format ("{}", std::make_pair (1, 2)), "(1, 2)");
#else
  GTEST_SKIP () << "Constant evaluation of std::string unavailable";
#endif
}
