// lumex/tests/core/math/integer/LumexIntegerConstexpr.cxx17.tests.cpp
//
// Every constexpr function of lumex/core/math/integer on a success and on an
// empty case, in a constant expression, on both back ends. The functions are
// constexpr from C++14 (the file is also compiled at -std=c++14 in the gate,
// which has no suite of its own; the suites of C++11 are not constexpr and
// have the same tables at run time). A result is read through a named
// constexpr object: the `&&` observers of the library optional are constexpr
// from C++14 only, and a named object works at every standard.
#include <cstdint>
#include <limits>

#include <gtest/gtest.h>

#include "lumex/core/math/integer/LumexIntegerArithmetic.hpp"

namespace li = lumex::core::math::integer;

namespace
{
constexpr int kMax = std::numeric_limits<int>::max ();
constexpr int kMin = std::numeric_limits<int>::min ();

// Name a result and test it: HAS (name, expr) / EMPTY (name, expr) /
// IS (name, expr, value).
#define LUMEX_TEST_HAS(NAME, ...)                                             \
  constexpr auto NAME = __VA_ARGS__;                                          \
  static_assert (NAME.has_value (), #NAME " has a value")
#define LUMEX_TEST_EMPTY(NAME, ...)                                           \
  constexpr auto NAME = __VA_ARGS__;                                          \
  static_assert (!NAME.has_value (), #NAME " is empty")
#define LUMEX_TEST_IS(NAME, VALUE, ...)                                       \
  constexpr auto NAME = __VA_ARGS__;                                          \
  static_assert (NAME.has_value () && *NAME == (VALUE), #NAME " is " #VALUE)

// ---- basic
// -------------------------------------------------------------------
LUMEX_TEST_IS (k_add, 5, li::checked_add (2, 3));
LUMEX_TEST_EMPTY (k_add_overflow, li::checked_add (kMax, 1));
LUMEX_TEST_IS (k_sub, -1, li::checked_sub (2, 3));
LUMEX_TEST_EMPTY (k_sub_overflow, li::checked_sub (kMin, 1));
LUMEX_TEST_IS (k_sub_unsigned_ok, 0U, li::checked_sub (3U, 3U));
LUMEX_TEST_EMPTY (k_sub_unsigned_below, li::checked_sub (2U, 3U));
LUMEX_TEST_IS (k_mul, 6, li::checked_mul (2, 3));
LUMEX_TEST_EMPTY (k_mul_overflow, li::checked_mul (kMax, 2));
LUMEX_TEST_EMPTY (k_mul_min, li::checked_mul (kMin, -1));
LUMEX_TEST_IS (k_div, -2, li::checked_div (-7, 3));
LUMEX_TEST_EMPTY (k_div_zero, li::checked_div (1, 0));
LUMEX_TEST_EMPTY (k_div_min, li::checked_div (kMin, -1));
LUMEX_TEST_IS (k_div_euclid, -3, li::checked_div_euclid (-7, 3));
LUMEX_TEST_EMPTY (k_div_euclid_min, li::checked_div_euclid (kMin, -1));
LUMEX_TEST_IS (k_rem, -1, li::checked_rem (-7, 3));
LUMEX_TEST_EMPTY (k_rem_min, li::checked_rem (kMin, -1));
LUMEX_TEST_IS (k_rem_euclid, 2, li::checked_rem_euclid (-7, 3));
LUMEX_TEST_EMPTY (k_rem_euclid_zero, li::checked_rem_euclid (7, 0));
LUMEX_TEST_IS (k_neg, -5, li::checked_neg (5));
LUMEX_TEST_EMPTY (k_neg_min, li::checked_neg (kMin));
LUMEX_TEST_IS (k_neg_unsigned_zero, 0U, li::checked_neg (0U));
LUMEX_TEST_EMPTY (k_neg_unsigned, li::checked_neg (1U));

// ---- mixed signedness
// ----------------------------------------------------------
LUMEX_TEST_IS (k_add_unsigned, 7, li::checked_add_unsigned (3, 4U));
LUMEX_TEST_EMPTY (k_add_unsigned_overflow,
                  li::checked_add_unsigned (kMax, 1U));
LUMEX_TEST_IS (k_add_unsigned_narrow, 7,
               li::checked_add_unsigned (3, static_cast<unsigned char> (4)));
LUMEX_TEST_IS (k_add_signed_narrow, 2U,
               li::checked_add_signed (5U, static_cast<signed char> (-3)));
LUMEX_TEST_IS (k_sub_unsigned, -1, li::checked_sub_unsigned (3, 4U));
LUMEX_TEST_EMPTY (k_sub_unsigned_overflow,
                  li::checked_sub_unsigned (kMin, 1U));
LUMEX_TEST_IS (k_add_signed, 2U, li::checked_add_signed (5U, -3));
LUMEX_TEST_EMPTY (k_add_signed_below, li::checked_add_signed (2U, -3));

// ---- shifts and integer math
// ---------------------------------------------------
LUMEX_TEST_IS (k_shl, 12, li::checked_shl (3, 2));
LUMEX_TEST_EMPTY (k_shl_count, li::checked_shl (3, 32));
LUMEX_TEST_EMPTY (k_shl_negative, li::checked_shl (3, -1));
LUMEX_TEST_IS (k_shr, -2, li::checked_shr (-7, 2));
LUMEX_TEST_EMPTY (k_shr_count, li::checked_shr (3, 33));
LUMEX_TEST_IS (k_abs, 7, li::checked_abs (-7));
LUMEX_TEST_EMPTY (k_abs_min, li::checked_abs (kMin));
LUMEX_TEST_IS (k_pow, 1024, li::checked_pow (2, 10));
LUMEX_TEST_IS (k_pow_zero, 1, li::checked_pow (0, 0));
LUMEX_TEST_EMPTY (k_pow_overflow, li::checked_pow (2, 31));
LUMEX_TEST_EMPTY (k_pow_negative_exponent, li::checked_pow (2, -1));
LUMEX_TEST_IS (k_ilog, 3U, li::checked_ilog (1000, 10));
LUMEX_TEST_EMPTY (k_ilog_zero, li::checked_ilog (0, 10));
LUMEX_TEST_IS (k_ilog2, 9U, li::checked_ilog2 (1000));
LUMEX_TEST_EMPTY (k_ilog2_zero, li::checked_ilog2 (0));
LUMEX_TEST_IS (k_ilog10, 2U, li::checked_ilog10 (100));
LUMEX_TEST_EMPTY (k_ilog10_negative, li::checked_ilog10 (-5));
LUMEX_TEST_IS (k_checked_isqrt, 31, li::checked_isqrt (1000));
LUMEX_TEST_EMPTY (k_checked_isqrt_negative, li::checked_isqrt (-1));
static_assert (li::isqrt (1000U) == 31U, "isqrt");
static_assert (li::isqrt (0U) == 0U
                   && li::isqrt (std::numeric_limits<std::uint64_t>::max ())
                          == 4294967295U,
               "isqrt limits");
LUMEX_TEST_IS (k_multiple, 15U, li::checked_next_multiple_of (11U, 5U));
LUMEX_TEST_EMPTY (k_multiple_zero, li::checked_next_multiple_of (11U, 0U));
LUMEX_TEST_EMPTY (k_multiple_overflow,
                  li::checked_next_multiple_of (4294967295U, 2U));
LUMEX_TEST_IS (k_power_of_two, 1024U, li::checked_next_power_of_two (1000U));
LUMEX_TEST_IS (k_power_of_two_zero, 1U, li::checked_next_power_of_two (0U));
LUMEX_TEST_EMPTY (k_power_of_two_overflow,
                  li::checked_next_power_of_two (2147483649U));

// ---- casts
// ------------------------------------------------------------------------
LUMEX_TEST_IS (k_cast_unsigned, 5U, li::checked_cast_unsigned (5));
LUMEX_TEST_EMPTY (k_cast_unsigned_negative, li::checked_cast_unsigned (-1));
LUMEX_TEST_IS (k_cast_signed, 5, li::checked_cast_signed (5U));
LUMEX_TEST_EMPTY (k_cast_signed_above, li::checked_cast_signed (2147483648U));
LUMEX_TEST_IS (k_cast, static_cast<signed char> (-5),
               li::checked_cast<signed char> (-5));
LUMEX_TEST_EMPTY (k_cast_out, li::checked_cast<signed char> (200));
LUMEX_TEST_EMPTY (k_cast_negative_to_unsigned,
                  li::checked_cast<unsigned> (-1LL));
LUMEX_TEST_IS (k_cast_unsigned_to_wide, 4294967295LL,
               li::checked_cast<long long> (4294967295U));

// ---- saturating
// -----------------------------------------------------------------------
static_assert (li::saturating_add (kMax, 1) == kMax
                   && li::saturating_add (kMin, -1) == kMin
                   && li::saturating_add (2, 3) == 5,
               "saturating_add");
static_assert (li::saturating_sub (0U, 1U) == 0U
                   && li::saturating_sub (kMin, 1) == kMin
                   && li::saturating_sub (kMax, -1) == kMax
                   && li::saturating_sub (5, 3) == 2,
               "saturating_sub");
static_assert (li::saturating_mul (kMax, 2) == kMax
                   && li::saturating_mul (kMin, 2) == kMin
                   && li::saturating_mul (kMin, -1) == kMax
                   && li::saturating_mul (6, 7) == 42,
               "saturating_mul");
static_assert (li::saturating_div (kMin, -1) == kMax
                   && li::saturating_div (7, 2) == 3,
               "saturating_div");
static_assert (li::saturating_neg (kMin) == kMax
                   && li::saturating_neg (5) == -5,
               "saturating_neg");
static_assert (li::saturating_abs (kMin) == kMax
                   && li::saturating_abs (-5) == 5,
               "saturating_abs");
static_assert (li::saturating_pow (-2, 31) == kMin
                   && li::saturating_pow (-2, 33) == kMin
                   && li::saturating_pow (2, 31) == kMax
                   && li::saturating_pow (3, 3) == 27,
               "saturating_pow");
static_assert (li::saturating_cast<unsigned char> (300) == 255
                   && li::saturating_cast<unsigned char> (-1) == 0
                   && li::saturating_cast<signed char> (-300) == -128
                   && li::saturating_cast<int> (7U) == 7,
               "saturating_cast");

// ---- both back ends
// -------------------------------------------------------------------------
LUMEX_TEST_IS (k_portable_add, 5, li::detail::portable::add (2, 3));
LUMEX_TEST_EMPTY (k_portable_add_overflow,
                  li::detail::portable::add (kMax, 1));
LUMEX_TEST_IS (k_portable_sub, -1, li::detail::portable::sub (2, 3));
LUMEX_TEST_EMPTY (k_portable_sub_overflow,
                  li::detail::portable::sub (kMin, 1));
LUMEX_TEST_IS (k_portable_mul, 6, li::detail::portable::mul (2, 3));
LUMEX_TEST_EMPTY (k_portable_mul_overflow,
                  li::detail::portable::mul (kMin, -1));
LUMEX_TEST_IS (k_portable_add_unsigned, 7,
               li::detail::portable::add_unsigned (3, 4U));
LUMEX_TEST_EMPTY (k_portable_add_unsigned_overflow,
                  li::detail::portable::add_unsigned (kMax, 1U));
LUMEX_TEST_IS (k_portable_sub_unsigned, -1,
               li::detail::portable::sub_unsigned (3, 4U));
LUMEX_TEST_EMPTY (k_portable_sub_unsigned_overflow,
                  li::detail::portable::sub_unsigned (kMin, 1U));
LUMEX_TEST_IS (k_portable_add_signed, 2U,
               li::detail::portable::add_signed (5U, -3));
LUMEX_TEST_EMPTY (k_portable_add_signed_below,
                  li::detail::portable::add_signed (2U, -3));
LUMEX_TEST_IS (k_portable_mul_64, 9223372030926249001LL,
               li::detail::portable::mul (3037000499LL, 3037000499LL));
LUMEX_TEST_EMPTY (k_portable_mul_64_overflow,
                  li::detail::portable::mul (3037000500LL, 3037000500LL));
#if LUMEX_MATH_INTEGER_HAS_BUILTIN_OVERFLOW
LUMEX_TEST_IS (k_builtin_add, 5, li::detail::builtin::add (2, 3));
LUMEX_TEST_EMPTY (k_builtin_add_overflow, li::detail::builtin::add (kMax, 1));
LUMEX_TEST_IS (k_builtin_sub, -1, li::detail::builtin::sub (2, 3));
LUMEX_TEST_EMPTY (k_builtin_sub_overflow, li::detail::builtin::sub (kMin, 1));
LUMEX_TEST_IS (k_builtin_mul, 6, li::detail::builtin::mul (2, 3));
LUMEX_TEST_EMPTY (k_builtin_mul_overflow, li::detail::builtin::mul (kMin, -1));
LUMEX_TEST_IS (k_builtin_add_unsigned, 7,
               li::detail::builtin::add_unsigned (3, 4U));
LUMEX_TEST_EMPTY (k_builtin_add_unsigned_overflow,
                  li::detail::builtin::add_unsigned (kMax, 1U));
LUMEX_TEST_IS (k_builtin_sub_unsigned, -1,
               li::detail::builtin::sub_unsigned (3, 4U));
LUMEX_TEST_EMPTY (k_builtin_sub_unsigned_overflow,
                  li::detail::builtin::sub_unsigned (kMin, 1U));
LUMEX_TEST_IS (k_builtin_add_signed, 2U,
               li::detail::builtin::add_signed (5U, -3));
LUMEX_TEST_EMPTY (k_builtin_add_signed_below,
                  li::detail::builtin::add_signed (2U, -3));
LUMEX_TEST_IS (k_builtin_mul_64, 9223372030926249001LL,
               li::detail::builtin::mul (3037000499LL, 3037000499LL));
LUMEX_TEST_EMPTY (k_builtin_mul_64_overflow,
                  li::detail::builtin::mul (3037000500LL, 3037000500LL));
#endif

#if LUMEX_HAS_INT128
constexpr li::int128 k128Max
    = static_cast<li::int128> (~static_cast<li::uint128> (0) >> 1);
LUMEX_TEST_EMPTY (k_128_add_overflow,
                  li::checked_add (k128Max, static_cast<li::int128> (1)));
LUMEX_TEST_IS (k_128_mul, static_cast<li::int128> (1) << 126,
               li::checked_mul (static_cast<li::int128> (1) << 63,
                                static_cast<li::int128> (1) << 63));
LUMEX_TEST_EMPTY (k_128_mul_overflow,
                  li::checked_mul (static_cast<li::int128> (1) << 64,
                                   static_cast<li::int128> (1) << 63));
LUMEX_TEST_IS (k_128_ilog2, 126U, li::checked_ilog2 (k128Max));
static_assert (li::isqrt (~static_cast<li::uint128> (0))
                   == (static_cast<li::uint128> (1) << 64) - 1,
               "128-bit isqrt");
#endif
} // namespace

TEST (
    LumexIntegerConstexprTest,
    GivenTheStaticAssertsOfTheFile_WhenTheFileCompiles_ThenTheFunctionsAreConstexpr)
{
  EXPECT_TRUE (k_add.has_value ());
}
