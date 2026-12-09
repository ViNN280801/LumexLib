// lumex/tests/core/math/integer/LumexIntegerRound.cxx11.tests.cpp
//
// checked_cast from a floating-point value (the fraction is truncated toward
// zero first, then the range is checked) and checked_round, with the cases
// that the engines' rounding helpers pin (round half away from zero whatever
// the rounding mode, the last value below the limit fits and the limit does
// not, -0.0 and -0.4 give 0 for an unsigned target, NaN and the infinities are
// empty) for float, double and long double sources, and the limits of every
// type of the set.
#include <cfenv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/core/math/integer/LumexIntegerArithmetic.hpp"

#include "LumexIntegerTestTypes.hpp"

using namespace lumex_math_integer_test;

namespace
{
/// The value of an optional that must hold one, else a failure (a named
/// object: the commas of a template argument list would split a macro).
template <typename T> struct non_deduced
{
  using type = T;
};

template <typename T>
::testing::AssertionResult
holds (li::optional<T> const &got, typename non_deduced<T>::type want)
{
  if (!got.has_value ())
    return ::testing::AssertionFailure () << "empty, want " << text (want);
  if (*got != want)
    return ::testing::AssertionFailure ()
           << text (*got) << ", want " << text (want);
  return ::testing::AssertionSuccess ();
}
} // namespace

#define EXPECT_VALUE(WANT, ...) EXPECT_TRUE (holds (__VA_ARGS__, WANT))
#define EXPECT_EMPTY(...) EXPECT_FALSE ((__VA_ARGS__).has_value ())

// --- the cases of the engines' helpers
// ------------------------------------------

TEST (LumexIntegerRoundTest, GivenHalves_WhenRound_ThenTheyGoAwayFromZero)
{
  EXPECT_VALUE (1, li::checked_round<int> (0.5));
  EXPECT_VALUE (-1, li::checked_round<int> (-0.5));
  EXPECT_VALUE (3, li::checked_round<int> (2.5));
  EXPECT_VALUE (-3, li::checked_round<int> (-2.5));
  EXPECT_VALUE (3, li::checked_round<int> (2.5F));
  EXPECT_VALUE (2, li::checked_round<int> (1.5));
  EXPECT_VALUE (-2, li::checked_round<int> (-1.5));
  EXPECT_VALUE (3, li::checked_round<int> (2.5L));
  EXPECT_VALUE (-2, li::checked_round<int> (-1.5F));
  EXPECT_VALUE (0, li::checked_round<int> (0.49999));
  EXPECT_VALUE (1, li::checked_round<int> (0.50001));
  EXPECT_VALUE (0, li::checked_round<int> (-0.49999));
  EXPECT_VALUE (-1, li::checked_round<int> (-0.50001));
  EXPECT_VALUE (0, li::checked_round<int> (std::nextafter (0.5, 0.0)));
  EXPECT_VALUE (0, li::checked_round<int> (std::nextafter (0.5F, 0.0F)));
  EXPECT_VALUE (0, li::checked_round<int> (std::nextafter (0.5L, 0.0L)));
  EXPECT_VALUE (1, li::checked_round<int> (std::nextafter (0.5, 1.0)));
}

TEST (LumexIntegerRoundTest,
      GivenAnyRoundingMode_WhenRound_ThenTheResultIsTheSame)
{
  int const saved = std::fegetround ();
  int const modes[] = { FE_TONEAREST, FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO };
  for (int mode : modes)
    {
      if (std::fesetround (mode) != 0)
        continue;
      EXPECT_VALUE (3, li::checked_round<int> (2.5));
      EXPECT_VALUE (-3, li::checked_round<int> (-2.5));
      EXPECT_VALUE (1, li::checked_round<long long> (0.5));
      EXPECT_VALUE (2, li::checked_round<short> (1.5));
    }
  std::fesetround (saved);
}

TEST (LumexIntegerRoundTest,
      GivenTheLimitsOfInt_WhenRound_ThenFortyPercentFitsAndHalfDoesNot)
{
  double const max = static_cast<double> (std::numeric_limits<int>::max ());
  double const min = static_cast<double> (std::numeric_limits<int>::min ());
  EXPECT_VALUE (std::numeric_limits<int>::max (),
                li::checked_round<int> (max + 0.4));
  EXPECT_VALUE (std::numeric_limits<int>::min (),
                li::checked_round<int> (min - 0.4));
  EXPECT_EMPTY (li::checked_round<int> (max + 0.5));
  EXPECT_EMPTY (li::checked_round<int> (min - 0.5));
  EXPECT_VALUE (std::numeric_limits<int>::max (),
                li::checked_round<int> (max));
  EXPECT_VALUE (std::numeric_limits<int>::min (),
                li::checked_round<int> (min));
  EXPECT_EMPTY (li::checked_round<int> (max + 1.0));
  EXPECT_EMPTY (li::checked_round<int> (min - 1.0));
}

TEST (LumexIntegerRoundTest,
      GivenTheLimitsOfShort_WhenRound_ThenFortyPercentFitsAndHalfDoesNot)
{
  EXPECT_VALUE (static_cast<short> (32767),
                li::checked_round<short> (32767.4));
  EXPECT_EMPTY (li::checked_round<short> (32767.5));
  EXPECT_VALUE (static_cast<short> (-32768),
                li::checked_round<short> (-32768.4));
  EXPECT_EMPTY (li::checked_round<short> (-32768.5));
  EXPECT_VALUE (static_cast<short> (32767),
                li::checked_round<short> (32767.4F));
  EXPECT_EMPTY (li::checked_round<short> (32768.0F));
  EXPECT_VALUE (static_cast<short> (-32768),
                li::checked_round<short> (-32768.0F));
}

TEST (
    LumexIntegerRoundTest,
    GivenAnUnsignedTarget_WhenRoundBelowZero_ThenMinusZeroAndMinusFortyPercentGiveZero)
{
  EXPECT_VALUE (std::size_t (0), li::checked_round<std::size_t> (-0.4));
  EXPECT_VALUE (std::size_t (0), li::checked_round<std::size_t> (-0.0));
  EXPECT_VALUE (std::size_t (0), li::checked_round<std::size_t> (0.0));
  EXPECT_VALUE (std::size_t (0), li::checked_round<std::size_t> (-0.4F));
  EXPECT_VALUE (std::size_t (0), li::checked_round<std::size_t> (-0.4L));
  EXPECT_EMPTY (li::checked_round<std::size_t> (-0.5));
  EXPECT_EMPTY (li::checked_round<std::size_t> (-1.0));
  EXPECT_VALUE (static_cast<unsigned char> (0),
                li::checked_round<unsigned char> (-0.4));
  EXPECT_EMPTY (li::checked_round<unsigned char> (-0.5));
  EXPECT_VALUE (static_cast<unsigned char> (255),
                li::checked_round<unsigned char> (255.4));
  EXPECT_EMPTY (li::checked_round<unsigned char> (255.5));
  EXPECT_VALUE (static_cast<unsigned short> (65535),
                li::checked_round<unsigned short> (65535.4));
  EXPECT_EMPTY (li::checked_round<unsigned short> (65535.5));
  EXPECT_VALUE (0U, li::checked_round<unsigned> (-0.4));
  EXPECT_VALUE (4294967295U, li::checked_round<unsigned> (4294967295.4));
  EXPECT_EMPTY (li::checked_round<unsigned> (4294967295.5));
}

TEST (LumexIntegerRoundTest,
      GivenTheEightBitTypes_WhenRound_ThenTheyAreTargetsToo)
{
  EXPECT_VALUE (static_cast<signed char> (127),
                li::checked_round<signed char> (127.4));
  EXPECT_EMPTY (li::checked_round<signed char> (127.5));
  EXPECT_VALUE (static_cast<signed char> (-128),
                li::checked_round<signed char> (-128.4));
  EXPECT_EMPTY (li::checked_round<signed char> (-128.5));
  EXPECT_VALUE (static_cast<std::int8_t> (-3),
                li::checked_round<std::int8_t> (-2.5));
  EXPECT_VALUE (static_cast<std::uint8_t> (3),
                li::checked_round<std::uint8_t> (2.5));
}

TEST (LumexIntegerRoundTest,
      GivenLongTargets_WhenRound_ThenTheyHold64BitsExactly)
{
  EXPECT_VALUE (3L, li::checked_round<long> (2.5));
  EXPECT_VALUE (-3L, li::checked_round<long> (-2.5));
  EXPECT_VALUE (3LL, li::checked_round<long long> (2.5));
  EXPECT_VALUE (1234567890123LL,
                li::checked_round<long long> (1234567890123.4));
  EXPECT_VALUE (-1234567890123LL,
                li::checked_round<long long> (-1234567890123.4));
}

TEST (LumexIntegerRoundTest,
      GivenNanAndInfinities_WhenRoundAndCast_ThenEveryPairIsEmpty)
{
  double const nan = std::numeric_limits<double>::quiet_NaN ();
  double const inf = std::numeric_limits<double>::infinity ();
  EXPECT_EMPTY (li::checked_round<int> (nan));
  EXPECT_EMPTY (li::checked_round<int> (inf));
  EXPECT_EMPTY (li::checked_round<int> (-inf));
  EXPECT_EMPTY (li::checked_round<std::size_t> (nan));
  EXPECT_EMPTY (li::checked_round<long long> (inf));
  EXPECT_EMPTY (li::checked_round<short> (-inf));
  EXPECT_EMPTY (li::checked_round<signed char> (nan));
  EXPECT_EMPTY (li::checked_round<unsigned long long> (-inf));
  EXPECT_EMPTY (
      li::checked_round<int> (std::numeric_limits<float>::quiet_NaN ()));
  EXPECT_EMPTY (
      li::checked_round<int> (std::numeric_limits<float>::infinity ()));
  EXPECT_EMPTY (
      li::checked_round<int> (std::numeric_limits<long double>::quiet_NaN ()));
  EXPECT_EMPTY (
      li::checked_round<int> (-std::numeric_limits<long double>::infinity ()));
  EXPECT_EMPTY (li::checked_cast<int> (nan));
  EXPECT_EMPTY (li::checked_cast<int> (inf));
  EXPECT_EMPTY (li::checked_cast<unsigned long long> (-inf));
  EXPECT_EMPTY (
      li::checked_cast<long long> (std::numeric_limits<float>::infinity ()));
  EXPECT_EMPTY (li::checked_cast<short> (
      std::numeric_limits<long double>::quiet_NaN ()));
}

TEST (LumexIntegerRoundTest,
      GivenSubnormalsAndTinyValues_WhenRound_ThenTheResultIsZero)
{
  EXPECT_VALUE (
      0, li::checked_round<int> (std::numeric_limits<double>::denorm_min ()));
  EXPECT_VALUE (
      0, li::checked_round<int> (-std::numeric_limits<double>::denorm_min ()));
  EXPECT_VALUE (
      0, li::checked_round<int> (std::numeric_limits<float>::denorm_min ()));
  EXPECT_VALUE (0,
                li::checked_round<int> (std::numeric_limits<double>::min ()));
  EXPECT_VALUE (0U, li::checked_round<unsigned> (
                        -std::numeric_limits<double>::denorm_min ()));
  EXPECT_VALUE (0ULL, li::checked_round<unsigned long long> (
                          -std::numeric_limits<float>::min ()));
  EXPECT_VALUE (0, li::checked_round<int> (
                       std::numeric_limits<long double>::denorm_min ()));
}

// --- the 2^digits bound
// -----------------------------------------------------------

TEST (
    LumexIntegerRoundTest,
    GivenThePowersOfTwoOfTheSixtyFourBitTypes_WhenCastAndRound_ThenTheBoundIsExact)
{
  double const two_63 = 9223372036854775808.0;
  double const two_64 = 18446744073709551616.0;
  // The largest double below 2^63 is 2^63 - 1024 and fits; 2^63 does not.
  EXPECT_VALUE (9223372036854774784LL,
                li::checked_cast<long long> (std::nextafter (two_63, 0.0)));
  EXPECT_VALUE (9223372036854774784LL,
                li::checked_round<long long> (std::nextafter (two_63, 0.0)));
  EXPECT_EMPTY (li::checked_cast<long long> (two_63));
  EXPECT_EMPTY (li::checked_round<long long> (two_63));
  EXPECT_VALUE (std::numeric_limits<long long>::min (),
                li::checked_cast<long long> (-two_63));
  EXPECT_EMPTY (
      li::checked_cast<long long> (std::nextafter (-two_63, -1.0e30)));
  // 2^64 does not fit an unsigned 64-bit type, the largest double below does.
  EXPECT_EMPTY (li::checked_cast<unsigned long long> (two_64));
  EXPECT_EMPTY (li::checked_round<unsigned long long> (two_64));
  EXPECT_VALUE (18446744073709549568ULL, li::checked_cast<unsigned long long> (
                                             std::nextafter (two_64, 0.0)));
  EXPECT_VALUE (9223372036854775808ULL,
                li::checked_cast<unsigned long long> (two_63));
  EXPECT_EMPTY (li::checked_cast<unsigned long> (two_64));
  EXPECT_EMPTY (li::checked_cast<long> (two_63));
  // The same bounds through long double, whatever its width.
  EXPECT_EMPTY (
      li::checked_cast<unsigned long long> (18446744073709551616.0L));
  EXPECT_EMPTY (li::checked_cast<long long> (9223372036854775808.0L));
}

TEST (LumexIntegerRoundTest,
      GivenTheLargestFloatBelowTwoToThe31_WhenCast_ThenItFitsInt)
{
  float const two_31 = 2147483648.0F;
  float const below = std::nextafter (two_31, 0.0F);
  EXPECT_VALUE (static_cast<int> (below), li::checked_cast<int> (below));
  EXPECT_VALUE (2147483520, li::checked_cast<int> (below));
  EXPECT_VALUE (2147483520, li::checked_round<int> (below));
  EXPECT_EMPTY (li::checked_cast<int> (two_31));
  EXPECT_EMPTY (li::checked_round<int> (two_31));
  EXPECT_VALUE (std::numeric_limits<int>::min (),
                li::checked_cast<int> (-two_31));
  EXPECT_EMPTY (li::checked_cast<int> (std::nextafter (-two_31, -1.0e30F)));
  EXPECT_EMPTY (li::checked_cast<unsigned> (4294967296.0F));
  EXPECT_VALUE (4294967040U, li::checked_cast<unsigned> (
                                 std::nextafter (4294967296.0F, 0.0F)));
}

TEST (LumexIntegerRoundTest,
      GivenFractions_WhenCast_ThenTheyAreTruncatedTowardZero)
{
  EXPECT_VALUE (2, li::checked_cast<int> (2.7));
  EXPECT_VALUE (-2, li::checked_cast<int> (-2.7));
  EXPECT_VALUE (0, li::checked_cast<int> (0.999));
  EXPECT_VALUE (0, li::checked_cast<int> (-0.999));
  EXPECT_VALUE (2LL, li::checked_cast<long long> (2.7F));
  EXPECT_VALUE (-2L, li::checked_cast<long> (-2.7L));
  EXPECT_VALUE (static_cast<unsigned char> (200),
                li::checked_cast<unsigned char> (200.9));
  EXPECT_VALUE (std::size_t (0), li::checked_cast<std::size_t> (-0.0));
  EXPECT_VALUE (0U, li::checked_cast<unsigned> (0.5));
  // A fraction past the highest or below the lowest of the target is
  // truncated first, as static_cast does, and then range-checked.
  EXPECT_VALUE (0U, li::checked_cast<unsigned> (-0.4));
  EXPECT_VALUE (0U, li::checked_cast<unsigned> (-0.5));
  EXPECT_VALUE (0U, li::checked_cast<unsigned> (-0.9));
  EXPECT_VALUE (0U, li::checked_cast<unsigned> (-0.9F));
  EXPECT_VALUE (0U, li::checked_cast<unsigned> (-0.9L));
  EXPECT_EMPTY (li::checked_cast<unsigned> (-1.0));
  EXPECT_EMPTY (li::checked_cast<unsigned> (-1.5));
  EXPECT_EMPTY (li::checked_cast<std::size_t> (-1.0));
  EXPECT_VALUE (std::size_t (0), li::checked_cast<std::size_t> (-0.9));
  EXPECT_VALUE (2147483647, li::checked_cast<int> (2147483647.5));
  EXPECT_VALUE (2147483647, li::checked_cast<int> (2147483647.9));
  EXPECT_VALUE (std::numeric_limits<int>::min (),
                li::checked_cast<int> (-2147483648.5));
  EXPECT_VALUE (std::numeric_limits<int>::min (),
                li::checked_cast<int> (-2147483648.9));
  EXPECT_EMPTY (li::checked_cast<int> (2147483648.0));
  EXPECT_EMPTY (li::checked_cast<int> (-2147483649.0));
  EXPECT_VALUE (-2, li::checked_cast<int> (-2.9));
  EXPECT_VALUE (static_cast<unsigned char> (255),
                li::checked_cast<unsigned char> (255.9));
  EXPECT_EMPTY (li::checked_cast<unsigned char> (256.0));
  EXPECT_VALUE (static_cast<unsigned char> (0),
                li::checked_cast<unsigned char> (-0.9));
  EXPECT_EMPTY (li::checked_cast<unsigned char> (-1.0));
  EXPECT_VALUE (static_cast<short> (32767), li::checked_cast<short> (32767.9));
  EXPECT_VALUE (static_cast<short> (-32768),
                li::checked_cast<short> (-32768.9));
  EXPECT_EMPTY (li::checked_cast<short> (32768.0));
  EXPECT_EMPTY (li::checked_cast<short> (-32769.0));
  EXPECT_VALUE (static_cast<signed char> (127),
                li::checked_cast<signed char> (127.9F));
  EXPECT_VALUE (static_cast<signed char> (-128),
                li::checked_cast<signed char> (-128.9F));
  // The same result as static_cast wherever static_cast is defined.
  EXPECT_VALUE (static_cast<int> (-7.99), li::checked_cast<int> (-7.99));
  EXPECT_VALUE (static_cast<unsigned> (-0.99),
                li::checked_cast<unsigned> (-0.99));
}

TEST (
    LumexIntegerRoundTest,
    GivenAWideTypeOfDoublePrecision_WhenTheMaximumRoundsUp_ThenThePowerOfTwoBoundStillRefuses)
{
  // Where long double is only double (MSVC) the maximum of a 64-bit target is
  // 2^63 or 2^64 once converted: only the exclusive bound tells it apart.
  using lumex::core::math::integer::detail::fits_floating_in;
  double const two_63 = 9223372036854775808.0;
  double const two_64 = 18446744073709551616.0;
  EXPECT_FALSE ((fits_floating_in<double, long long> (two_63)));
  EXPECT_FALSE ((fits_floating_in<double, unsigned long long> (two_64)));
  EXPECT_TRUE (
      (fits_floating_in<double, long long> (std::nextafter (two_63, 0.0))));
  EXPECT_TRUE ((fits_floating_in<double, unsigned long long> (
      std::nextafter (two_64, 0.0))));
  EXPECT_TRUE ((fits_floating_in<double, long long> (-two_63)));
  EXPECT_FALSE ((fits_floating_in<double, long long> (
      std::nextafter (-two_63, -1.0e30))));
  EXPECT_FALSE ((fits_floating_in<double, unsigned long long> (-1.0)));
  EXPECT_TRUE ((fits_floating_in<double, unsigned long long> (-0.0)));
  EXPECT_FALSE ((fits_floating_in<double, int> (2147483648.0)));
  EXPECT_TRUE ((fits_floating_in<double, int> (2147483647.0)));
  EXPECT_FALSE ((fits_floating_in<float, int> (2147483648.0F)));
  EXPECT_FALSE ((fits_floating_in<float, unsigned> (4294967296.0F)));
}

// --- the limits of every type
// ---------------------------------------------------

namespace
{
template <typename T> struct limit_visitor
{
  tally &t;

  template <typename S>
  void
  operator() ()
  {
    int const digits = li::detail::limits<T>::digits ();
    S const bound = std::ldexp (static_cast<S> (1), digits);
    // The last value below the bound: 2^digits - 1 where S holds it, else the
    // predecessor of 2^digits (an integer, already below the highest value).
    S const below = digits <= std::numeric_limits<S>::digits
                        ? bound - static_cast<S> (1)
                        : std::nextafter (bound, static_cast<S> (0));
    // 2^digits is the first value above the range, its predecessor fits.
    t.cond ("bound is empty", digits, 0,
            !li::checked_cast<T> (bound).has_value ());
    t.cond ("bound rounds to empty", digits, 0,
            !li::checked_round<T> (bound).has_value ());
    li::optional<T> const last = li::checked_cast<T> (below);
    t.cond ("below the bound fits", digits, 0, last.has_value ());
    if (last.has_value ())
      {
        t.cond ("below the bound is exact", digits, 0,
                static_cast<S> (*last) == below);
        t.cond ("below the bound is the integer part", digits, 0,
                li::checked_round<T> (below).has_value ()
                    && *li::checked_round<T> (below) == *last);
      }
    // A fraction above the highest value is truncated to it, where S has the
    // digit for the half (the last value below the bound plus 0.5).
    if (digits < std::numeric_limits<S>::digits)
      {
        S const half = below + static_cast<S> (0.5);
        t.cond ("highest plus a half is a fraction", digits, 0,
                half > below && half < bound);
        li::optional<T> const cut = li::checked_cast<T> (half);
        t.cond ("highest plus a half is the highest", digits, 0,
                cut.has_value () && *cut == bounds<T>::hi ());
        t.cond (
            "highest plus one is empty", digits, 0,
            !li::checked_cast<T> (below + static_cast<S> (1)).has_value ());
      }
    if (bounds<T>::is_signed ())
      {
        if (digits < std::numeric_limits<S>::digits)
          {
            li::optional<T> const cut
                = li::checked_cast<T> (-bound - static_cast<S> (0.5));
            t.cond ("lowest minus a half is the lowest", digits, 0,
                    cut.has_value () && *cut == bounds<T>::lo ());
            t.cond ("lowest minus one is empty", digits, 0,
                    !li::checked_cast<T> (-bound - static_cast<S> (1))
                         .has_value ());
          }
        li::optional<T> const lowest = li::checked_cast<T> (-bound);
        t.cond ("-bound is the lowest", digits, 0,
                lowest.has_value () && *lowest == bounds<T>::lo ());
        S const under
            = std::nextafter (-bound, -std::numeric_limits<S>::infinity ());
        // The next value below -2^digits truncates to the lowest where S has
        // a fraction there (double and int), else it is a whole number below.
        t.cond ("next below the lowest follows truncation", digits, 0,
                li::checked_cast<T> (under).has_value ()
                    == !(std::trunc (under) < -bound));
      }
    else
      {
        t.cond ("-0.0 is zero", digits, 0,
                li::checked_cast<T> (-static_cast<S> (0)).has_value ()
                    && *li::checked_cast<T> (-static_cast<S> (0))
                           == static_cast<T> (0));
        t.cond ("-1 is empty", digits, 0,
                !li::checked_cast<T> (static_cast<S> (-1)).has_value ());
        t.cond ("-1.5 is empty", digits, 0,
                !li::checked_cast<T> (static_cast<S> (-1.5)).has_value ());
        t.cond ("-0.4 is zero", digits, 0,
                li::checked_cast<T> (static_cast<S> (-0.4)).has_value ()
                    && *li::checked_cast<T> (static_cast<S> (-0.4))
                           == static_cast<T> (0));
        t.cond ("-0.9 is zero", digits, 0,
                li::checked_cast<T> (static_cast<S> (-0.9)).has_value ()
                    && *li::checked_cast<T> (static_cast<S> (-0.9))
                           == static_cast<T> (0));
        t.cond ("-0.4 rounds to zero", digits, 0,
                li::checked_round<T> (static_cast<S> (-0.4)).has_value ());
        t.cond ("-0.5 rounds to empty", digits, 0,
                !li::checked_round<T> (static_cast<S> (-0.5)).has_value ());
      }
    t.cond ("zero", digits, 0,
            li::checked_cast<T> (static_cast<S> (0)).has_value ());
    t.cond ("nan", digits, 0,
            !li::checked_cast<T> (std::numeric_limits<S>::quiet_NaN ())
                 .has_value ());
    t.cond ("inf", digits, 0,
            !li::checked_cast<T> (std::numeric_limits<S>::infinity ())
                 .has_value ());
    t.cond ("-inf", digits, 0,
            !li::checked_round<T> (-std::numeric_limits<S>::infinity ())
                 .has_value ());
  }
};
} // namespace

template <typename T>
class LumexIntegerRoundLimitsTest : public ::testing::Test
{
};
TYPED_TEST_SUITE (LumexIntegerRoundLimitsTest, all_types);

TYPED_TEST (
    LumexIntegerRoundLimitsTest,
    GivenEveryTypeAndSource_WhenCastAndRound_ThenThePowerOfTwoBoundsAreExact)
{
  using T = TypeParam;
  tally t;
  limit_visitor<T> visitor{ t };
  for_each_type<::testing::Types<float, double, long double>>::run (visitor);
  t.expect_clean ();
}
