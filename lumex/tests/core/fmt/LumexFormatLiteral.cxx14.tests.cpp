#include <gtest/gtest.h>

#include "lumex/core/fmt/LumexFormat.hpp"

TEST (LumexFormatLiteralTest, NullTerminatedTextUsesTheFirstTerminator)
{
  namespace fmt = lumex::core::fmt;
  constexpr fmt::Detail::basic_string_ref<char> empty (nullptr);
  constexpr fmt::FormatString<int> text ("{}\0ignored");
  constexpr fmt::WFormatString<int> wide (L"{}");
  static_assert (empty.size () == 0, "null string");
  static_assert (text.get ().size () == 2, "embedded null");
  static_assert (wide.get ().size () == 2, "wide view");
  EXPECT_EQ (fmt::format (text, 42), "42");
  EXPECT_EQ (fmt::format (wide, 42), L"42");
}

// The default member initializer on named_count permits aggregate
// initialization of the store starting in C++14.
TEST (LumexFormatLiteralTest, ArgumentViewReadsTheStoreSize)
{
  namespace fmt = lumex::core::fmt;
  static constexpr fmt::Detail::format_arg_store_t<char, 1, 0> store{};
  constexpr fmt::FormatArgs args (store);
  static_assert (args.size () == 1, "argument count");
  EXPECT_EQ (args.get (0).kind, fmt::Detail::ArgKind::none);
}
