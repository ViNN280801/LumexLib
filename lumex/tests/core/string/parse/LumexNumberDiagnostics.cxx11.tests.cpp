#include <cstddef>
#include <stdexcept>
#include <string>

#include <gtest/gtest.h>

#include "lumex/core/string/parse/LumexNumberDiagnostics.hpp"
#include "lumex/core/string/parse/LumexParseNumber.hpp"

namespace
{
namespace parse = lumex::core::string::parse;

TEST (LumexNumberDiagnostics, OwnedPreviewAndOriginalByteOffset)
{
  auto const result = parse::parse_decimal<long double> (
      std::string (" \t12\0\r\n\"\\\x7f\xff{}", 13), parse::trim::space_tab);
  ASSERT_FALSE (result);
  auto const &error = result.error ();
  EXPECT_EQ (4u, error.offset);
  EXPECT_STREQ ("long double", error.target);
  EXPECT_EQ (" \\x0912\\x00\\x0D\\x0A\\\"\\\\\\x7F\\xFF{}", error.preview);
  std::string const message = parse::format_number_error (error);
  EXPECT_NE (std::string::npos, message.find (error.preview));
  EXPECT_NE (std::string::npos, message.find ("long double at byte 4"));
  EXPECT_NE (std::string::npos,
             message.find ("unexpected trailing character"));
  for (unsigned char c : message)
    EXPECT_TRUE (c >= 32 && c <= 126);
}

TEST (LumexNumberDiagnostics, BoundedSpaceForLongInput)
{
  auto const result
      = parse::parse_unsigned<unsigned long long> (std::string (20000, '\n'));
  ASSERT_FALSE (result);
  EXPECT_STREQ ("unsigned long long", result.error ().target);
  auto const &preview = result.error ().preview;
  ASSERT_EQ (48u * 4u + 3u, preview.size ());
  EXPECT_EQ ("...", preview.substr (preview.size () - 3));
}

TEST (LumexNumberDiagnostics, ConversionHasNoByteOffset)
{
  auto const result
      = parse::to_integer<unsigned> (-2.0, parse::rounding::toward_zero);
  ASSERT_FALSE (result);
  EXPECT_EQ ("Cannot convert \"-2\" to unsigned int: out of range",
             parse::format_number_error (result.error ()));
}

TEST (LumexNumberDiagnostics, LoggingIsExplicitAndExceptionsStayInAdapter)
{
  auto const result = parse::parse_signed ("-+2");
  ASSERT_FALSE (result);
  unsigned calls = 0;
  std::string logged;
  EXPECT_TRUE (parse::log_number_error (result.error (),
                                        [&] (std::string const &message)
                                          {
                                            ++calls;
                                            logged = message;
                                          }));
  EXPECT_EQ (1u, calls);
  EXPECT_EQ ("Cannot parse \"-+2\" as int at byte 1: multiple signs", logged);
  EXPECT_FALSE (parse::log_number_error (
      result.error (),
      [] (std::string const &) { throw std::runtime_error ("unavailable"); }));
  EXPECT_EQ (parse::number_errc::multiple_signs, result.error ().code);
}

} // namespace
