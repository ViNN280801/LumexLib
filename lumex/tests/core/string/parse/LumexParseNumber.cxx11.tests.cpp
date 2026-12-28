#include <cmath>
#include <cstddef>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>

#include <gtest/gtest.h>

#include "lumex/core/math/integer/LumexIntegerArithmetic.hpp"
#include "lumex/core/string/parse/LumexParseNumber.hpp"
#include "lumex/core/string_view/view/LumexBasicStringView.hpp"
#include "lumex/core/utility/compiler/LumexCheckFeatures.hpp"

namespace
{
namespace parse = lumex::core::string::parse;
using parse::number_errc;
using parse::rounding;
using parse::trim;
using view = lumex::core::string_view::view::lumex_string_view;

template <typename T>
auto accepts_signed (int)
    -> decltype (parse::parse_signed<T> ("0"), std::true_type ());
template <typename> std::false_type accepts_signed (...);
template <typename T>
auto accepts_unsigned (int)
    -> decltype (parse::parse_unsigned<T> ("0"), std::true_type ());
template <typename> std::false_type accepts_unsigned (...);
template <typename T>
auto accepts_decimal (int)
    -> decltype (parse::parse_decimal<T> ("0"), std::true_type ());
template <typename> std::false_type accepts_decimal (...);
template <typename T, typename F>
auto accepts_conversion (int)
    -> decltype (parse::to_integer<T> (std::declval<F> (),
                                       rounding::toward_zero),
                 std::true_type ());
template <typename, typename> std::false_type accepts_conversion (...);
template <typename F>
auto implicit_rounding (int)
    -> decltype (parse::to_integer (std::declval<F> ()), std::true_type ());
template <typename> std::false_type implicit_rounding (...);

static_assert (std::is_same<decltype (parse::parse_signed ("")),
                            parse::number_result<int>>::value,
               "default signed target");
static_assert (std::is_same<decltype (parse::parse_unsigned ("")),
                            parse::number_result<unsigned>>::value,
               "default unsigned target");
static_assert (std::is_same<decltype (parse::parse_decimal ("")),
                            parse::number_result<double>>::value,
               "default decimal target");
static_assert (
    std::is_same<decltype (parse::to_integer (0.0, rounding::downward)),
                 parse::number_result<int>>::value,
    "default conversion target");
static_assert (!decltype (accepts_signed<unsigned> (0))::value
                   && !decltype (accepts_signed<char> (0))::value
                   && !decltype (accepts_signed<int &> (0))::value
                   && !decltype (accepts_signed<int const> (0))::value,
               "signed integers only");
static_assert (
    !decltype (accepts_unsigned<int> (0))::value
        && !decltype (accepts_unsigned<bool> (0))::value
        && !decltype (accepts_unsigned<wchar_t> (0))::value
        && !decltype (accepts_unsigned<unsigned volatile> (0))::value,
    "unsigned integers only");
static_assert (!decltype (accepts_decimal<int> (0))::value
                   && !decltype (accepts_decimal<double const> (0))::value
                   && !decltype (accepts_decimal<std::string> (0))::value,
               "standard floating types only");
static_assert (!decltype (accepts_conversion<bool, double> (0))::value
                   && !decltype (accepts_conversion<char, float> (0))::value
                   && !decltype (accepts_conversion<int, int> (0))::value
                   && !decltype (accepts_conversion<double, double> (0))::value
                   && !decltype (implicit_rounding<double> (0))::value,
               "explicitly rounded floating to integer only");

template <typename T>
void
expect_error (parse::number_result<T> const &result, number_errc code,
              std::size_t offset)
{
  ASSERT_FALSE (result);
  EXPECT_EQ (code, result.error ().code);
  EXPECT_EQ (offset, result.error ().offset);
}

template <typename T>
void
expect_value (parse::number_result<T> const &result, T value)
{
  ASSERT_TRUE (result);
  EXPECT_EQ (value, *result);
}

TEST (LumexParseNumber, FullFieldAndOptionalSpaceTabOnly)
{
  expect_error (parse::parse_decimal (view ()), number_errc::empty, 0);
  expect_error (parse::parse_signed (" \t ", trim::space_tab),
                number_errc::empty, 3);
  expect_error (parse::parse_unsigned (""), number_errc::empty, 0);
  expect_error (parse::parse_unsigned (" 42"), number_errc::expected_digit, 0);
  expect_error (parse::parse_signed ("42 "), number_errc::trailing_character,
                2);
  expect_error (parse::parse_decimal ("\t42"), number_errc::expected_digit, 0);
  expect_value (parse::parse_signed ("\t -0042 \t", trim::space_tab), -42);
  expect_value (parse::parse_unsigned (" +0042\t", trim::space_tab), 42u);
  expect_value (parse::parse_decimal ("\t+0.25E+2 ", trim::space_tab), 25.0);
  for (char const *text :
       { " 1 2 ", "1\t2", "\n1", "2\r\n", "\f1", "3\v", "0x10", "1,2" })
    {
      EXPECT_FALSE (parse::parse_signed (text, trim::space_tab));
      EXPECT_FALSE (parse::parse_unsigned (text, trim::space_tab));
      EXPECT_FALSE (parse::parse_decimal (text, trim::space_tab));
    }
  char const buffer[] = { '1', '2', '\0', '3' };
  expect_value (parse::parse_decimal (view (buffer, 2)), 12.0);
  expect_error (parse::parse_decimal (view (buffer, 4)),
                number_errc::trailing_character, 2);
  expect_error (parse::parse_unsigned (view (buffer, 4)),
                number_errc::trailing_character, 2);
  expect_error (parse::parse_signed (view (buffer, 4)),
                number_errc::trailing_character, 2);
}

TEST (LumexParseNumber, SignsAndMissingDigits)
{
  for (char const *text : { "++1", "+-1", "-+1", "--1" })
    {
      expect_error (parse::parse_signed (text), number_errc::multiple_signs,
                    1);
      expect_error (parse::parse_unsigned (text), number_errc::multiple_signs,
                    1);
      expect_error (parse::parse_decimal (text), number_errc::multiple_signs,
                    1);
    }
  expect_error (parse::parse_unsigned (" -0 ", trim::space_tab),
                number_errc::negative_unsigned, 1);
  expect_error (parse::parse_unsigned ("-42"), number_errc::negative_unsigned,
                0);
  expect_error (parse::parse_signed ("-"), number_errc::expected_digit, 1);
  expect_error (parse::parse_unsigned ("+"), number_errc::expected_digit, 1);
  expect_error (parse::parse_decimal (" \t+ ", trim::space_tab),
                number_errc::expected_digit, 3);
  expect_error (parse::parse_decimal ("1e+-1"), number_errc::multiple_signs,
                3);
  expect_error (parse::parse_decimal ("1E-+1"), number_errc::multiple_signs,
                3);
  expect_error (parse::parse_decimal ("1e-"), number_errc::expected_digit, 3);
  expect_error (parse::parse_decimal ("-.5"), number_errc::expected_digit, 1);
  expect_error (parse::parse_decimal (" 5. ", trim::space_tab),
                number_errc::expected_digit, 3);
  expect_error (parse::parse_signed<signed char> ("999x"),
                number_errc::trailing_character, 3);
  expect_error (parse::parse_decimal ("1e4000x"),
                number_errc::trailing_character, 6);
}

template <typename S, typename U>
void
check_integer_limits ()
{
  using signed_limits = std::numeric_limits<S>;
  using unsigned_limits = std::numeric_limits<U>;
  std::string const low
      = std::to_string (static_cast<long long> (signed_limits::lowest ()));
  std::string const high
      = std::to_string (static_cast<long long> ((signed_limits::max)()));
  std::string const top = std::to_string (
      static_cast<unsigned long long> ((unsigned_limits::max)()));
  expect_value (parse::parse_signed<S> (low), signed_limits::lowest ());
  expect_value (parse::parse_signed<S> (high), (signed_limits::max)());
  expect_value (parse::parse_unsigned<U> (top), (unsigned_limits::max)());
  expect_error (parse::parse_signed<S> (low + "0"), number_errc::out_of_range,
                low.size ());
  expect_error (parse::parse_signed<S> (high + "0"), number_errc::out_of_range,
                high.size ());
  expect_error (parse::parse_unsigned<U> (top + "0"),
                number_errc::out_of_range, top.size ());
}

TEST (LumexParseNumber, EveryStandardWidthAndFirstOverflowDigit)
{
  check_integer_limits<signed char, unsigned char> ();
  check_integer_limits<short, unsigned short> ();
  check_integer_limits<int, unsigned> ();
  check_integer_limits<long, unsigned long> ();
  check_integer_limits<long long, unsigned long long> ();
  expect_error (parse::parse_signed<signed char> ("128"),
                number_errc::out_of_range, 2);
  expect_error (parse::parse_signed<signed char> ("-129"),
                number_errc::out_of_range, 3);
  expect_error (parse::parse_unsigned<unsigned char> ("+256"),
                number_errc::out_of_range, 3);
  expect_value (parse::parse_signed ("-" + std::string (4096, '0') + "5"), -5);
  expect_value (parse::parse_unsigned (std::string (4096, '0')), 0u);
}

TEST (LumexParseNumber, ExtendedIntegerBoundaries)
{
#if LUMEX_HAS_INT128
  using lumex::core::math::integer::int128;
  using lumex::core::math::integer::uint128;
  auto const low = parse::parse_signed<int128> (
      "-170141183460469231731687303715884105728");
  auto const high = parse::parse_signed<int128> (
      "170141183460469231731687303715884105727");
  auto const top = parse::parse_unsigned<uint128> (
      "340282366920938463463374607431768211455");
  ASSERT_TRUE (low && high && top);
  EXPECT_TRUE (*top == ~uint128 (0));
  EXPECT_TRUE (*high == static_cast<int128> (*top >> 1));
  EXPECT_TRUE (*low == -*high - 1);
  expect_error (
      parse::parse_signed<int128> ("-170141183460469231731687303715884105729"),
      number_errc::out_of_range, 39);
  expect_error (
      parse::parse_signed<int128> ("170141183460469231731687303715884105728"),
      number_errc::out_of_range, 38);
  expect_error (parse::parse_unsigned<uint128> (
                    "340282366920938463463374607431768211456"),
                number_errc::out_of_range, 38);
#else
  GTEST_SKIP () << "No 128-bit integer types";
#endif
}

TEST (LumexParseNumber, StrictDecimalSyntax)
{
  for (char const *text :
       { ".",   ".5",     "5.",   "5.e2",      "-.1",  "1..2",  "1.2.3",
         "e1",  "1e",     "1E+",  "1e1e2",     "1e.5", "1e2.0", "0x1p2",
         "NaN", "nan(1)", "+inf", "-INFINITY", "1f",   "1'000" })
    EXPECT_FALSE (parse::parse_decimal (text)) << text;
  for (char const *text : { "1.0", "1e2", "1E+2" })
    {
      EXPECT_FALSE (parse::parse_signed (text));
      EXPECT_FALSE (parse::parse_unsigned (text));
    }
  expect_value (parse::parse_decimal ("-12.50e-1"), -1.25);
  expect_value (parse::parse_decimal ("001E3"), 1000.0);
  expect_value (parse::parse_decimal ("+000.125"), 0.125);
}

template <typename T>
void
decimal_limits ()
{
  using limits = std::numeric_limits<T>;
  for (T value : { limits::denorm_min (), (limits::min)(), (limits::max)(),
                   limits::lowest () })
    {
      std::ostringstream text;
      text.imbue (std::locale::classic ());
      text << std::scientific << std::setprecision (limits::max_digits10)
           << value;
      expect_value (parse::parse_decimal<T> (text.str ()), value);
    }
  std::string const exponent (4096, '9');
  expect_error (parse::parse_decimal<T> ("-1e+" + exponent),
                number_errc::out_of_range, 4100);
  expect_error (parse::parse_decimal<T> ("1.0e-" + exponent),
                number_errc::underflow, 4101);
  auto const zero = parse::parse_decimal<T> ("-00.000e+" + exponent);
  ASSERT_TRUE (zero);
  EXPECT_EQ (T (0), *zero);
  EXPECT_TRUE (std::signbit (*zero));
  expect_value (parse::parse_decimal<T> ("+00.00E-" + exponent), T (0));
}

TEST (LumexParseNumber, TargetPrecisionSubnormalsAndUnderflow)
{
  decimal_limits<float> ();
  decimal_limits<double> ();
  decimal_limits<long double> ();
  expect_error (parse::parse_decimal<float> ("1e-50"), number_errc::underflow,
                5);
  expect_value (parse::parse_decimal<float> ("1e-45"),
                std::numeric_limits<float>::denorm_min ());
  expect_error (parse::parse_decimal<float> ("3.5e38"),
                number_errc::out_of_range, 6);
  expect_error (parse::parse_decimal ("2e-324"), number_errc::underflow, 6);
  expect_value (parse::parse_decimal ("-5e-324"),
                -std::numeric_limits<double>::denorm_min ());
  expect_error (parse::parse_decimal ("1e309"), number_errc::out_of_range, 5);
  expect_value (
      parse::parse_decimal ("0." + std::string (4096, '0') + "1e4097"), 1.0);
}

TEST (LumexParseNumber, IntegerRoundingAndRange)
{
  expect_value (parse::to_integer (2.5F, rounding::nearest_away), 3);
  expect_value (parse::to_integer (-2.5L, rounding::nearest_away), -3);
  expect_value (parse::to_integer (-2.9, rounding::toward_zero), -2);
  expect_value (parse::to_integer (-2.1, rounding::downward), -3);
  expect_value (parse::to_integer (-2.1, rounding::upward), -2);
  expect_value (parse::to_integer (2.1, rounding::upward), 3);
  expect_value (parse::to_integer (2.9, rounding::downward), 2);
  expect_value (parse::to_integer<unsigned> (-0.49, rounding::nearest_away),
                0u);
  expect_value (parse::to_integer<unsigned> (-0.99, rounding::toward_zero),
                0u);
  expect_error (parse::to_integer<unsigned> (-0.5, rounding::nearest_away),
                number_errc::out_of_range, view::npos);
  expect_error (parse::to_integer<signed char> (127.5, rounding::nearest_away),
                number_errc::out_of_range, view::npos);
  expect_error (parse::to_integer<signed char> (-128.1, rounding::downward),
                number_errc::out_of_range, view::npos);
  expect_error (parse::to_integer<unsigned char> (255.1, rounding::upward),
                number_errc::out_of_range, view::npos);
  expect_error (parse::to_integer (0.0, static_cast<rounding> (100)),
                number_errc::invalid_rounding, view::npos);
}

TEST (LumexParseNumber, WideIntegerBoundsAndNonFiniteInput)
{
  double const limit
      = std::ldexp (1.0, std::numeric_limits<long long>::digits);
  double const unsigned_limit
      = std::ldexp (1.0, std::numeric_limits<unsigned long long>::digits);
  double const inf = std::numeric_limits<double>::infinity ();
  for (rounding mode : { rounding::toward_zero, rounding::nearest_away,
                         rounding::downward, rounding::upward })
    {
      expect_error (parse::to_integer<long long> (limit, mode),
                    number_errc::out_of_range, view::npos);
      expect_value (parse::to_integer<long long> (-limit, mode),
                    std::numeric_limits<long long>::lowest ());
      expect_error (
          parse::to_integer<unsigned long long> (unsigned_limit, mode),
          number_errc::out_of_range, view::npos);
      for (double bad :
           { inf, -inf, std::numeric_limits<double>::quiet_NaN () })
        expect_error (parse::to_integer (bad, mode), number_errc::non_finite,
                      view::npos);
    }
}

} // namespace
