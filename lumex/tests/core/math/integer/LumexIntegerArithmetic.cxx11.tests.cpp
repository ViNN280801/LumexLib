// lumex/tests/core/math/integer/LumexIntegerArithmetic.cxx11.tests.cpp
//
// The boundary tables of every function of
// lumex/core/math/integer/LumexIntegerArithmetic.hpp on every type of the set
// (the 128-bit types included where the compiler has them), and the checks
// that a function is not viable (SFINAE, never a hard error) outside the set.
// The oracles are the compiler's overflow builtins, the native operators and
// properties that do not share a formula with the library (see
// LumexIntegerTestTypes.hpp); the exhaustive and sampled comparison of the
// back ends is in LumexIntegerReference.cxx11.tests.cpp.
#include <cstdint>
#include <limits>
#include <string>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/core/math/integer/LumexIntegerArithmetic.hpp"
#include "lumex/core/math/ops/LumexMath.hpp"

#include "LumexIntegerTestTypes.hpp"

using namespace lumex_math_integer_test;

template <typename T> class LumexIntegerTest : public ::testing::Test
{
};
TYPED_TEST_SUITE (LumexIntegerTest, all_types);

template <typename T> class LumexIntegerSignedTest : public ::testing::Test
{
};
TYPED_TEST_SUITE (LumexIntegerSignedTest, signed_types);

template <typename T> class LumexIntegerUnsignedTest : public ::testing::Test
{
};
TYPED_TEST_SUITE (LumexIntegerUnsignedTest, unsigned_types);

namespace
{
/// `a` of the unsigned twin of `T`, wrapped modulo 2^bits.
template <typename T>
typename unsigned_of<T>::type
as_unsigned (T a)
{
  return static_cast<typename unsigned_of<T>::type> (a);
}

/// The type the wrapping arithmetic of the unsigned `U` runs in (the small
/// types promote to a signed `int`, where a product overflows).
template <typename U>
using work_of = typename std::conditional<(sizeof (U) < sizeof (unsigned)),
                                          unsigned, U>::type;

/// `q * b + r` modulo 2^bits, as the unsigned twin.
template <typename T>
typename unsigned_of<T>::type
wrapped_multiply_add (T q, T b, T r)
{
  using U = typename unsigned_of<T>::type;
  using W = work_of<U>;
  return static_cast<U> (static_cast<W> (static_cast<W> (as_unsigned (q))
                                             * static_cast<W> (as_unsigned (b))
                                         + static_cast<W> (as_unsigned (r))));
}

/// `|b|` as the unsigned twin.
template <typename T>
typename unsigned_of<T>::type
magnitude (T b)
{
  using U = typename unsigned_of<T>::type;
  return b < static_cast<T> (0)
             ? static_cast<U> (static_cast<U> (0) - as_unsigned (b))
             : as_unsigned (b);
}

/// The division the language defines: a zero divisor and `lowest / -1` are
/// refused (Rust refuses `lowest % -1` as well).
template <typename T>
bool
division_defined (T a, T b)
{
  return b != static_cast<T> (0)
         && !(bounds<T>::is_signed () && a == bounds<T>::lo ()
              && b == static_cast<T> (-1));
}

/// `a` shifted left by `n` places as the unsigned twin does it: doubling.
template <typename T>
T
reference_shl (T a, int n)
{
  using U = typename unsigned_of<T>::type;
  using W = work_of<U>;
  W value = static_cast<W> (as_unsigned (a));
  for (int i = 0; i < n; ++i)
    value = static_cast<W> (static_cast<U> (value + value));
  return static_cast<T> (static_cast<U> (value));
}

/// `a` shifted right by `n` places: halving, rounded toward minus infinity.
template <typename T>
T
reference_shr (T a, int n)
{
  for (int i = 0; i < n; ++i)
    {
      T q = static_cast<T> (a / static_cast<T> (2));
      if (a < static_cast<T> (0)
          && static_cast<T> (a % static_cast<T> (2)) != 0)
        q = static_cast<T> (q - static_cast<T> (1));
      a = q;
    }
  return a;
}

// ---- viability detectors ---------------------------------------------------

template <typename...> struct voider
{
  using type = void;
};

#define LUMEX_TEST_DETECT(NAME, ...)                                          \
  template <typename A, typename B = A, typename = void>                      \
  struct NAME : std::false_type                                               \
  {                                                                           \
  };                                                                          \
  template <typename A, typename B>                                           \
  struct NAME<A, B, typename voider<decltype (__VA_ARGS__)>::type>            \
      : std::true_type                                                        \
  {                                                                           \
  }

#define LUMEX_TEST_DECLVAL_A std::declval<A> ()
#define LUMEX_TEST_DECLVAL_B std::declval<B> ()

LUMEX_TEST_DETECT (add_viable,
                   li::checked_add (std::declval<A> (), std::declval<B> ()));
LUMEX_TEST_DETECT (sub_viable,
                   li::checked_sub (std::declval<A> (), std::declval<B> ()));
LUMEX_TEST_DETECT (mul_viable,
                   li::checked_mul (std::declval<A> (), std::declval<B> ()));
LUMEX_TEST_DETECT (div_viable,
                   li::checked_div (std::declval<A> (), std::declval<B> ()));
LUMEX_TEST_DETECT (div_euclid_viable,
                   li::checked_div_euclid (std::declval<A> (),
                                           std::declval<B> ()));
LUMEX_TEST_DETECT (rem_viable,
                   li::checked_rem (std::declval<A> (), std::declval<B> ()));
LUMEX_TEST_DETECT (rem_euclid_viable,
                   li::checked_rem_euclid (std::declval<A> (),
                                           std::declval<B> ()));
LUMEX_TEST_DETECT (neg_viable, li::checked_neg (std::declval<A> ()));
LUMEX_TEST_DETECT (abs_viable, li::checked_abs (std::declval<A> ()));
LUMEX_TEST_DETECT (isqrt_checked_viable,
                   li::checked_isqrt (std::declval<A> ()));
LUMEX_TEST_DETECT (isqrt_viable, li::isqrt (std::declval<A> ()));
LUMEX_TEST_DETECT (ilog_viable,
                   li::checked_ilog (std::declval<A> (), std::declval<B> ()));
LUMEX_TEST_DETECT (ilog2_viable, li::checked_ilog2 (std::declval<A> ()));
LUMEX_TEST_DETECT (ilog10_viable, li::checked_ilog10 (std::declval<A> ()));
LUMEX_TEST_DETECT (multiple_viable,
                   li::checked_next_multiple_of (std::declval<A> (),
                                                 std::declval<B> ()));
LUMEX_TEST_DETECT (power_of_two_viable,
                   li::checked_next_power_of_two (std::declval<A> ()));
LUMEX_TEST_DETECT (cast_unsigned_viable,
                   li::checked_cast_unsigned (std::declval<A> ()));
LUMEX_TEST_DETECT (cast_signed_viable,
                   li::checked_cast_signed (std::declval<A> ()));
LUMEX_TEST_DETECT (shl_viable,
                   li::checked_shl (std::declval<A> (), std::declval<B> ()));
LUMEX_TEST_DETECT (shr_viable,
                   li::checked_shr (std::declval<A> (), std::declval<B> ()));
LUMEX_TEST_DETECT (pow_viable,
                   li::checked_pow (std::declval<A> (), std::declval<B> ()));
LUMEX_TEST_DETECT (add_unsigned_viable,
                   li::checked_add_unsigned (std::declval<A> (),
                                             std::declval<B> ()));
LUMEX_TEST_DETECT (sub_unsigned_viable,
                   li::checked_sub_unsigned (std::declval<A> (),
                                             std::declval<B> ()));
LUMEX_TEST_DETECT (add_signed_viable,
                   li::checked_add_signed (std::declval<A> (),
                                           std::declval<B> ()));
LUMEX_TEST_DETECT (cast_viable, li::checked_cast<A> (std::declval<B> ()));
LUMEX_TEST_DETECT (round_viable, li::checked_round<A> (std::declval<B> ()));
LUMEX_TEST_DETECT (sat_add_viable, li::saturating_add (std::declval<A> (),
                                                       std::declval<B> ()));
LUMEX_TEST_DETECT (sat_sub_viable, li::saturating_sub (std::declval<A> (),
                                                       std::declval<B> ()));
LUMEX_TEST_DETECT (sat_mul_viable, li::saturating_mul (std::declval<A> (),
                                                       std::declval<B> ()));
LUMEX_TEST_DETECT (sat_div_viable, li::saturating_div (std::declval<A> (),
                                                       std::declval<B> ()));
LUMEX_TEST_DETECT (sat_neg_viable, li::saturating_neg (std::declval<A> ()));
LUMEX_TEST_DETECT (sat_abs_viable, li::saturating_abs (std::declval<A> ()));
LUMEX_TEST_DETECT (sat_pow_viable, li::saturating_pow (std::declval<A> (),
                                                       std::declval<B> ()));
LUMEX_TEST_DETECT (sat_cast_viable,
                   li::saturating_cast<A> (std::declval<B> ()));
LUMEX_TEST_DETECT (narrow_cast_viable,
                   ::lumex::core::math::ops::checked_narrow_cast<B, A> (
                       std::declval<B> (), "value"));

#if defined(__SIZEOF_FLOAT128__)
/// A floating-point type wider than `long double` where the compiler has one
/// (`std::is_floating_point` takes it in `-std=gnu++NN`, the suite variant
/// portable is built so).
__extension__ using float128_type = __float128;
#endif

struct a_class
{
};
enum an_enum
{
  an_enum_value
};

/// The types that are not in the set.
template <template <typename, typename, typename> class Detector,
          typename Other>
struct refuses_as_first
    : std::integral_constant<bool,
                             !Detector<bool, Other, void>::value
                                 && !Detector<char, Other, void>::value
                                 && !Detector<wchar_t, Other, void>::value
                                 && !Detector<char16_t, Other, void>::value
                                 && !Detector<char32_t, Other, void>::value
                                 && !Detector<float, Other, void>::value
                                 && !Detector<double, Other, void>::value
                                 && !Detector<a_class, Other, void>::value
                                 && !Detector<an_enum, Other, void>::value>
{
};

template <template <typename, typename, typename> class Detector>
struct refuses_unary
    : std::integral_constant<bool,
                             !Detector<bool, bool, void>::value
                                 && !Detector<char, char, void>::value
                                 && !Detector<wchar_t, wchar_t, void>::value
                                 && !Detector<char16_t, char16_t, void>::value
                                 && !Detector<char32_t, char32_t, void>::value
#if LUMEX_HAS_CHAR8_T
                                 && !Detector<char8_t, char8_t, void>::value
#endif
                                 && !Detector<float, float, void>::value
                                 && !Detector<double, double, void>::value
                                 && !Detector<a_class, a_class, void>::value
                                 && !Detector<an_enum, an_enum, void>::value>
{
};
} // namespace

// --- the type set -----------------------------------------------------------

TEST (LumexIntegerTraitsTest,
      GivenTheStandardIntegerTypes_WhenTested_ThenAllAreInTheSet)
{
  namespace tr = li::traits;
  static_assert (tr::is_signed_or_unsigned_integer<signed char>::value, "");
  static_assert (tr::is_signed_or_unsigned_integer<unsigned char>::value, "");
  static_assert (tr::is_signed_or_unsigned_integer<short>::value, "");
  static_assert (tr::is_signed_or_unsigned_integer<unsigned short>::value, "");
  static_assert (tr::is_signed_or_unsigned_integer<int>::value, "");
  static_assert (tr::is_signed_or_unsigned_integer<unsigned>::value, "");
  static_assert (tr::is_signed_or_unsigned_integer<long>::value, "");
  static_assert (tr::is_signed_or_unsigned_integer<unsigned long>::value, "");
  static_assert (tr::is_signed_or_unsigned_integer<long long>::value, "");
  static_assert (tr::is_signed_or_unsigned_integer<unsigned long long>::value,
                 "");
  static_assert (tr::is_signed_or_unsigned_integer<std::int8_t>::value, "");
  static_assert (tr::is_signed_or_unsigned_integer<std::uint8_t>::value, "");
  static_assert (tr::is_signed_or_unsigned_integer<std::int64_t>::value, "");
  static_assert (tr::is_signed_or_unsigned_integer<std::size_t>::value, "");
  static_assert (tr::is_signed_or_unsigned_integer<int const>::value,
                 "cv ignored");
  static_assert (tr::is_signed_or_unsigned_integer<unsigned volatile>::value,
                 "cv ignored");
#if LUMEX_HAS_INT128
  static_assert (tr::is_signed_or_unsigned_integer<li::int128>::value, "");
  static_assert (tr::is_signed_or_unsigned_integer<li::uint128>::value, "");
#endif
  SUCCEED ();
}

TEST (LumexIntegerTraitsTest, GivenOtherTypes_WhenTested_ThenNoneIsInTheSet)
{
  namespace tr = li::traits;
  static_assert (!tr::is_signed_or_unsigned_integer<bool>::value, "");
  static_assert (!tr::is_signed_or_unsigned_integer<char>::value, "");
  static_assert (!tr::is_signed_or_unsigned_integer<wchar_t>::value, "");
  static_assert (!tr::is_signed_or_unsigned_integer<char16_t>::value, "");
  static_assert (!tr::is_signed_or_unsigned_integer<char32_t>::value, "");
#if LUMEX_HAS_CHAR8_T
  static_assert (!tr::is_signed_or_unsigned_integer<char8_t>::value, "");
#endif
  static_assert (!tr::is_signed_or_unsigned_integer<float>::value, "");
  static_assert (!tr::is_signed_or_unsigned_integer<double>::value, "");
  static_assert (!tr::is_signed_or_unsigned_integer<long double>::value, "");
  static_assert (!tr::is_signed_or_unsigned_integer<a_class>::value, "");
  static_assert (!tr::is_signed_or_unsigned_integer<an_enum>::value, "");
  static_assert (!tr::is_signed_or_unsigned_integer<int *>::value, "");
  static_assert (!tr::is_signed_or_unsigned_integer<int &>::value, "");
  SUCCEED ();
}

TEST (LumexIntegerTraitsTest,
      GivenTheLimits_WhenRead_ThenTheyAreTheStandardOnes)
{
  using lumex::core::math::integer::detail::limits;
  EXPECT_EQ (limits<signed char>::lowest (),
             std::numeric_limits<signed char>::min ());
  EXPECT_EQ (limits<signed char>::highest (),
             std::numeric_limits<signed char>::max ());
  EXPECT_EQ (limits<unsigned char>::highest (),
             std::numeric_limits<unsigned char>::max ());
  EXPECT_EQ (limits<short>::lowest (), std::numeric_limits<short>::min ());
  EXPECT_EQ (limits<unsigned short>::highest (),
             std::numeric_limits<unsigned short>::max ());
  EXPECT_EQ (limits<int>::lowest (), std::numeric_limits<int>::min ());
  EXPECT_EQ (limits<int>::highest (), std::numeric_limits<int>::max ());
  EXPECT_EQ (limits<unsigned>::highest (),
             std::numeric_limits<unsigned>::max ());
  EXPECT_EQ (limits<long>::lowest (), std::numeric_limits<long>::min ());
  EXPECT_EQ (limits<long long>::lowest (),
             std::numeric_limits<long long>::min ());
  EXPECT_EQ (limits<long long>::highest (),
             std::numeric_limits<long long>::max ());
  EXPECT_EQ (limits<unsigned long long>::highest (),
             std::numeric_limits<unsigned long long>::max ());
  EXPECT_EQ (limits<int>::bits (), 32);
  EXPECT_EQ (limits<int>::digits (), 31);
  EXPECT_EQ (limits<unsigned>::digits (), 32);
#if LUMEX_HAS_INT128
  EXPECT_TRUE (limits<li::int128>::lowest () == bounds<li::int128>::lo ());
  EXPECT_TRUE (limits<li::int128>::highest () == bounds<li::int128>::hi ());
  EXPECT_TRUE (limits<li::uint128>::highest () == bounds<li::uint128>::hi ());
  EXPECT_EQ (limits<li::int128>::bits (), 128);
  EXPECT_EQ (limits<li::int128>::digits (), 127);
#endif
}

TYPED_TEST (LumexIntegerTest,
            GivenAnyTypeOfTheSet_WhenTheTwinsAreAsked_ThenTheyHaveTheSameWidth)
{
  using T = TypeParam;
  using U = li::detail::make_unsigned_t<T>;
  using S = li::detail::make_signed_t<T>;
  static_assert (sizeof (U) == sizeof (T) && sizeof (S) == sizeof (T), "");
  static_assert (std::is_same<li::detail::make_unsigned_t<U>, U>::value, "");
  static_assert (std::is_same<li::detail::make_signed_t<S>, S>::value, "");
  static_assert (std::is_same<li::detail::make_signed_t<U>, S>::value, "");
  EXPECT_EQ (li::detail::is_signed_integer<T>::value, bounds<T>::is_signed ());
  EXPECT_EQ (li::detail::is_unsigned_integer<T>::value,
             !bounds<T>::is_signed ());
  EXPECT_TRUE (li::detail::limits<T>::lowest () == bounds<T>::lo ());
  EXPECT_TRUE (li::detail::limits<T>::highest () == bounds<T>::hi ());
  EXPECT_EQ (li::detail::limits<T>::bits (), bounds<T>::bits ());
}

// --- viability (SFINAE)
// -------------------------------------------------------

TYPED_TEST (LumexIntegerTest,
            GivenATypeOfTheSet_WhenAFunctionOfAnyTypeIsLooked_ThenItIsViable)
{
  using T = TypeParam;
  static_assert (add_viable<T>::value && sub_viable<T>::value
                     && mul_viable<T>::value,
                 "");
  static_assert (div_viable<T>::value && div_euclid_viable<T>::value, "");
  static_assert (rem_viable<T>::value && rem_euclid_viable<T>::value, "");
  static_assert (neg_viable<T>::value, "");
  static_assert (ilog_viable<T>::value && ilog2_viable<T>::value
                     && ilog10_viable<T>::value,
                 "");
  static_assert (
      shl_viable<T, int>::value && shr_viable<T, unsigned char>::value, "");
  static_assert (
      pow_viable<T, unsigned>::value && pow_viable<T, signed char>::value, "");
  static_assert (cast_viable<T, int>::value && cast_viable<T, double>::value
                     && cast_viable<int, T>::value,
                 "");
  static_assert (round_viable<T, double>::value
                     && round_viable<T, float>::value
                     && round_viable<T, long double>::value,
                 "");
  static_assert (sat_add_viable<T>::value && sat_sub_viable<T>::value
                     && sat_mul_viable<T>::value && sat_div_viable<T>::value,
                 "");
  static_assert (
      sat_pow_viable<T, int>::value && sat_cast_viable<T, int>::value, "");
  SUCCEED ();
}

TYPED_TEST (
    LumexIntegerTest,
    GivenASignedOrUnsignedType_WhenAHalfOnlyFunctionIsLooked_ThenOnlyItsHalfIsViable)
{
  using T = TypeParam;
  bool const is_signed = bounds<T>::is_signed ();
  EXPECT_EQ (abs_viable<T>::value, is_signed);
  EXPECT_EQ (isqrt_checked_viable<T>::value, is_signed);
  EXPECT_EQ (cast_unsigned_viable<T>::value, is_signed);
  EXPECT_EQ (sat_neg_viable<T>::value, is_signed);
  EXPECT_EQ (sat_abs_viable<T>::value, is_signed);
  EXPECT_EQ (isqrt_viable<T>::value, !is_signed);
  EXPECT_EQ (multiple_viable<T>::value, !is_signed);
  EXPECT_EQ (power_of_two_viable<T>::value, !is_signed);
  EXPECT_EQ (cast_signed_viable<T>::value, !is_signed);
}

namespace
{
/// For a first operand `T` and every second operand type `O` of the set: the
/// mixed functions are viable exactly for a signed `T` with an unsigned `O`
/// (add_unsigned, sub_unsigned) or an unsigned `T` with a signed `O`
/// (add_signed) that is not wider than `T`.
template <typename T> struct mixed_viability_visitor
{
  template <typename O>
  void
  operator() ()
  {
    bool const narrow = sizeof (O) <= sizeof (T);
    bool const t_signed = bounds<T>::is_signed ();
    bool const o_signed = bounds<O>::is_signed ();
    bool const add_unsigned = add_unsigned_viable<T, O>::value;
    bool const sub_unsigned = sub_unsigned_viable<T, O>::value;
    bool const add_signed = add_signed_viable<T, O>::value;
    EXPECT_EQ (add_unsigned, t_signed && !o_signed && narrow)
        << sizeof (T) << " " << sizeof (O);
    EXPECT_EQ (sub_unsigned, t_signed && !o_signed && narrow)
        << sizeof (T) << " " << sizeof (O);
    EXPECT_EQ (add_signed, !t_signed && o_signed && narrow)
        << sizeof (T) << " " << sizeof (O);
  }
};

/// A signed `T` with every unsigned `O` narrower than `T`: add_unsigned and
/// sub_unsigned agree with the wide reference over the edges of both.
template <typename T> struct narrow_unsigned_visitor
{
  tally &t;

  template <typename O>
  void
  operator() ()
  {
    run<O> (std::integral_constant<bool, (sizeof (O) < sizeof (T))> ());
  }

  template <typename O>
  void
  run (std::false_type)
  {
  }

  template <typename O>
  void
  run (std::true_type)
  {
    for (T a : edge_values<T> ())
      for (O b : edge_values<O> ())
        {
          oracle_result<T> const sum = ref_add<T> (a, b);
          oracle_result<T> const difference = ref_sub<T> (a, b);
          t.opt<T> ("add_unsigned narrow", a, b,
                    li::checked_add_unsigned (a, b), sum.ok, sum.value);
          t.opt<T> ("sub_unsigned narrow", a, b,
                    li::checked_sub_unsigned (a, b), difference.ok,
                    difference.value);
        }
  }
};

/// An unsigned `T` with every signed `O` narrower than `T`: add_signed.
template <typename T> struct narrow_signed_visitor
{
  tally &t;

  template <typename O>
  void
  operator() ()
  {
    run<O> (std::integral_constant<bool, (sizeof (O) < sizeof (T))> ());
  }

  template <typename O>
  void
  run (std::false_type)
  {
  }

  template <typename O>
  void
  run (std::true_type)
  {
    for (T a : edge_values<T> ())
      for (O b : edge_values<O> ())
        {
          oracle_result<T> const sum = ref_add<T> (a, b);
          t.opt<T> ("add_signed narrow", a, b, li::checked_add_signed (a, b),
                    sum.ok, sum.value);
        }
  }
};
} // namespace

TYPED_TEST (
    LumexIntegerTest,
    GivenAnyTwoTypesOfTheSet_WhenMixedFunctionsAreLooked_ThenOnlyAnOtherSignNoWiderThanTheFirstIsViable)
{
  mixed_viability_visitor<TypeParam> visitor;
  for_each_type<all_types>::run (visitor);
}

TYPED_TEST (
    LumexIntegerSignedTest,
    GivenASignedType_WhenAnUnsignedNarrowerTypeIsAdded_ThenItAgreesWithTheWideReference)
{
  tally t;
  narrow_unsigned_visitor<TypeParam> visitor{ t };
  for_each_type<unsigned_types>::run (visitor);
  // The 8-bit type has no narrower type: nothing to check.
  if (sizeof (TypeParam) > 1)
    t.expect_clean ();
  else
    EXPECT_EQ (t.checks (), 0);
}

TYPED_TEST (
    LumexIntegerUnsignedTest,
    GivenAnUnsignedType_WhenASignedNarrowerTypeIsAdded_ThenItAgreesWithTheWideReference)
{
  tally t;
  narrow_signed_visitor<TypeParam> visitor{ t };
  for_each_type<signed_types>::run (visitor);
  if (sizeof (TypeParam) > 1)
    t.expect_clean ();
  else
    EXPECT_EQ (t.checks (), 0);
}

TEST (LumexIntegerMixedTest,
      GivenNarrowSecondOperands_WhenCalled_ThenTheFirstTypeIsTheResult)
{
  li::optional<int> const a = li::checked_add_unsigned (
      2147483000, static_cast<unsigned char> (200));
  EXPECT_TRUE (a.has_value ());
  EXPECT_EQ (*a, 2147483200);
  EXPECT_FALSE (
      li::checked_add_unsigned (2147483600, static_cast<unsigned short> (1000))
          .has_value ());
  EXPECT_FALSE (li::checked_sub_unsigned (std::numeric_limits<short>::min (),
                                          static_cast<unsigned char> (1))
                    .has_value ());
  li::optional<short> const b = li::checked_sub_unsigned (
      static_cast<short> (-32000), static_cast<unsigned char> (255));
  EXPECT_TRUE (b.has_value ());
  EXPECT_EQ (*b, -32255);
  li::optional<unsigned> const c
      = li::checked_add_signed (10U, static_cast<signed char> (-10));
  EXPECT_TRUE (c.has_value ());
  EXPECT_EQ (*c, 0U);
  EXPECT_FALSE (
      li::checked_add_signed (10U, static_cast<short> (-11)).has_value ());
}

TEST (LumexIntegerViabilityTest,
      GivenTypesOutsideTheSet_WhenAnyFunctionIsCalled_ThenNoneIsViable)
{
  static_assert (refuses_unary<add_viable>::value, "add");
  static_assert (refuses_unary<sub_viable>::value, "sub");
  static_assert (refuses_unary<mul_viable>::value, "mul");
  static_assert (refuses_unary<div_viable>::value, "div");
  static_assert (refuses_unary<div_euclid_viable>::value, "div_euclid");
  static_assert (refuses_unary<rem_viable>::value, "rem");
  static_assert (refuses_unary<rem_euclid_viable>::value, "rem_euclid");
  static_assert (refuses_unary<neg_viable>::value, "neg");
  static_assert (refuses_unary<abs_viable>::value, "abs");
  static_assert (refuses_unary<isqrt_checked_viable>::value, "isqrt");
  static_assert (refuses_unary<isqrt_viable>::value, "unsigned isqrt");
  static_assert (refuses_unary<ilog_viable>::value, "ilog");
  static_assert (refuses_unary<ilog2_viable>::value, "ilog2");
  static_assert (refuses_unary<ilog10_viable>::value, "ilog10");
  static_assert (refuses_unary<multiple_viable>::value, "next_multiple_of");
  static_assert (refuses_unary<power_of_two_viable>::value,
                 "next_power_of_two");
  static_assert (refuses_unary<cast_unsigned_viable>::value, "cast_unsigned");
  static_assert (refuses_unary<cast_signed_viable>::value, "cast_signed");
  static_assert (refuses_unary<sat_add_viable>::value, "saturating_add");
  static_assert (refuses_unary<sat_sub_viable>::value, "saturating_sub");
  static_assert (refuses_unary<sat_mul_viable>::value, "saturating_mul");
  static_assert (refuses_unary<sat_div_viable>::value, "saturating_div");
  static_assert (refuses_unary<sat_neg_viable>::value, "saturating_neg");
  static_assert (refuses_unary<sat_abs_viable>::value, "saturating_abs");
  // The count of a shift and the exponent of a power are in the set too, and
  // so is the first operand.
  static_assert (refuses_as_first<shl_viable, int>::value, "shl");
  static_assert (refuses_as_first<shr_viable, int>::value, "shr");
  static_assert (refuses_as_first<pow_viable, int>::value, "pow");
  static_assert (refuses_as_first<sat_pow_viable, int>::value,
                 "saturating_pow");
  static_assert (!shl_viable<int, bool>::value && !shl_viable<int, char>::value
                     && !shl_viable<int, double>::value
                     && !shl_viable<int, a_class>::value,
                 "shl count");
  static_assert (!shr_viable<int, wchar_t>::value
                     && !shr_viable<int, float>::value,
                 "shr count");
  static_assert (!pow_viable<int, bool>::value
                     && !pow_viable<int, double>::value
                     && !pow_viable<int, char32_t>::value,
                 "pow exponent");
  static_assert (!sat_pow_viable<int, bool>::value
                     && !sat_pow_viable<int, char16_t>::value,
                 "saturating_pow exponent");
  SUCCEED ();
}

TEST (LumexIntegerViabilityTest,
      GivenCastsWithTypesOutsideTheSet_WhenCalled_ThenNoneIsViable)
{
  static_assert (!cast_viable<bool, int>::value
                     && !cast_viable<char, int>::value
                     && !cast_viable<wchar_t, int>::value
                     && !cast_viable<double, int>::value
                     && !cast_viable<a_class, int>::value,
                 "checked_cast target");
  static_assert (!cast_viable<int, bool>::value
                     && !cast_viable<int, char>::value
                     && !cast_viable<int, a_class>::value
                     && !cast_viable<int, an_enum>::value,
                 "checked_cast source");
  static_assert (cast_viable<int, double>::value
                     && cast_viable<int, float>::value
                     && cast_viable<int, long double>::value,
                 "a floating-point source is accepted");
  static_assert (narrow_cast_viable<int, double>::value
                     && narrow_cast_viable<int, long double>::value,
                 "checked_narrow_cast takes the standard floating types");
#if defined(__SIZEOF_FLOAT128__)
  // The range test is done in long double: a wider floating-point source is
  // refused rather than rounded onto a bound.
  static_assert (!cast_viable<int, float128_type>::value
                     && !round_viable<int, float128_type>::value
                     && !narrow_cast_viable<int, float128_type>::value,
                 "a floating-point type wider than long double is refused");
#endif
  static_assert (!round_viable<char, double>::value
                     && !round_viable<bool, double>::value
                     && !round_viable<double, double>::value
                     && !round_viable<a_class, double>::value,
                 "checked_round target");
  static_assert (!round_viable<int, int>::value
                     && !round_viable<int, bool>::value
                     && !round_viable<int, a_class>::value,
                 "checked_round source");
  static_assert (!sat_cast_viable<bool, int>::value
                     && !sat_cast_viable<int, double>::value
                     && !sat_cast_viable<int, char>::value
                     && !sat_cast_viable<char, int>::value,
                 "saturating_cast takes integers of the set only");
  SUCCEED ();
}

TEST (LumexIntegerViabilityTest,
      GivenACvQualifiedType_WhenCalled_ThenItBehavesAsTheUnqualifiedOne)
{
  li::optional<int const> const narrowed = li::checked_cast<int const> (-5L);
  ASSERT_TRUE (narrowed.has_value ());
  EXPECT_EQ (*narrowed, -5);
  EXPECT_FALSE (li::checked_cast<unsigned const> (-5L).has_value ());
  li::optional<short volatile> const wide
      = li::checked_cast<short volatile> (static_cast<long long> (-32768));
  ASSERT_TRUE (wide.has_value ());
  EXPECT_EQ (*wide, -32768);
  li::optional<int const> const truncated = li::checked_cast<int const> (-5.5);
  ASSERT_TRUE (truncated.has_value ());
  EXPECT_EQ (*truncated, -5);
  li::optional<int const> const rounded = li::checked_round<int const> (-2.5);
  ASSERT_TRUE (rounded.has_value ());
  EXPECT_EQ (*rounded, -3);
  EXPECT_EQ (li::saturating_cast<int const> (-5000000000LL),
             (std::numeric_limits<int>::min) ());
  EXPECT_EQ (li::saturating_cast<unsigned const> (-1), 0U);
  li::optional<int const> const sum = li::checked_add<int const> (-2, -3);
  ASSERT_TRUE (sum.has_value ());
  EXPECT_EQ (*sum, -5);
  EXPECT_FALSE (
      li::checked_add<int const> ((std::numeric_limits<int>::min) (), -1)
          .has_value ());
  li::optional<int const> const negated = li::checked_neg<int const> (5);
  ASSERT_TRUE (negated.has_value ());
  EXPECT_EQ (*negated, -5);
  static_assert (abs_viable<int const>::value
                     && !abs_viable<unsigned const>::value,
                 "checked_abs: the signedness of a cv-qualified type");
}

TEST (LumexIntegerViabilityTest,
      GivenOperandsOfTwoTypes_WhenCalled_ThenTheyMustAgree)
{
  static_assert (!add_viable<short, int>::value, "checked_add (short, int)");
  static_assert (
      !add_viable<int, long>::value && !mul_viable<unsigned, int>::value, "");
  static_assert (!ilog_viable<int, long>::value
                     && !multiple_viable<unsigned, unsigned long>::value,
                 "");
  // The second operand of the mixed functions is deduced and refused when it
  // has the wrong sign or is wider than the first operand.
  static_assert (!add_unsigned_viable<int, int>::value, "a signed addend");
  static_assert (!sub_unsigned_viable<int, long long>::value,
                 "a signed addend");
  static_assert (!add_unsigned_viable<short, unsigned>::value, "wider");
  static_assert (!add_unsigned_viable<int, unsigned long long>::value,
                 "wider");
  static_assert (add_unsigned_viable<int, unsigned char>::value, "narrower");
  static_assert (add_unsigned_viable<int, unsigned short>::value, "narrower");
  static_assert (add_unsigned_viable<int, unsigned>::value, "the twin");
  static_assert (sub_unsigned_viable<long long, unsigned>::value, "narrower");
  static_assert (!add_unsigned_viable<int, bool>::value
                     && !add_unsigned_viable<int, char>::value
                     && !add_unsigned_viable<int, char16_t>::value
                     && !add_unsigned_viable<int, double>::value,
                 "outside the set");
  static_assert (add_signed_viable<unsigned, int>::value, "the signed twin");
  static_assert (add_signed_viable<unsigned, short>::value, "narrower");
  static_assert (add_signed_viable<unsigned long long, signed char>::value,
                 "narrower");
  static_assert (!add_signed_viable<unsigned, long long>::value, "wider");
  static_assert (!add_signed_viable<unsigned, unsigned>::value,
                 "an unsigned addend");
  static_assert (!add_signed_viable<unsigned short, int>::value, "wider");
  static_assert (!add_signed_viable<unsigned, bool>::value
                     && !add_signed_viable<unsigned, char>::value
                     && !add_signed_viable<unsigned, float>::value,
                 "outside the set");
  static_assert (!add_unsigned_viable<unsigned, unsigned>::value,
                 "the first operand is signed");
  static_assert (!add_signed_viable<int, int>::value,
                 "the first operand is unsigned");
  short const s = 7;
  li::optional<short> const sum = li::checked_add<short> (s, 1);
  EXPECT_TRUE (sum.has_value ());
  EXPECT_EQ (*sum, 8);
}

#if LUMEX_HAS_CHAR8_T
TEST (LumexIntegerViabilityTest, GivenChar8_WhenCalled_ThenNothingIsViable)
{
  static_assert (!add_viable<char8_t>::value && !neg_viable<char8_t>::value
                     && !cast_viable<char8_t, int>::value
                     && !cast_viable<int, char8_t>::value,
                 "");
  SUCCEED ();
}
#endif

// --- add, sub, mul
// ------------------------------------------------------------

TYPED_TEST (LumexIntegerTest,
            GivenEdgePairs_WhenAddSubMul_ThenTheOverflowBuiltinsAgree)
{
  using T = TypeParam;
  tally t;
  std::vector<T> const edges = edge_values<T> ();
  for (T a : edges)
    for (T b : edges)
      {
        oracle_result<T> const sum = ref_add<T> (a, b);
        oracle_result<T> const difference = ref_sub<T> (a, b);
        t.opt<T> ("add", a, b, li::checked_add (a, b), sum.ok, sum.value);
        t.opt<T> ("sub", a, b, li::checked_sub (a, b), difference.ok,
                  difference.value);
        oracle_result<T> const product = ref_mul<T> (a, b);
        t.opt<T> ("mul", a, b, li::checked_mul (a, b), product.ok,
                  product.value);
      }
  t.expect_clean ();
}

TYPED_TEST (LumexIntegerTest,
            GivenTheBoundaryTable_WhenAddSubMul_ThenTheKnownAnswersHold)
{
  using T = TypeParam;
  T const lo = bounds<T>::lo ();
  T const hi = bounds<T>::hi ();
  T const one = static_cast<T> (1);
  T const zero = static_cast<T> (0);
  EXPECT_FALSE (li::checked_add (hi, one).has_value ());
  EXPECT_EQ (li::checked_add (static_cast<T> (hi - one), one).value_or (zero),
             hi);
  EXPECT_EQ (li::checked_add (hi, zero).value_or (one), hi);
  EXPECT_EQ (li::checked_add (lo, zero).value_or (one), lo);
  EXPECT_FALSE (li::checked_sub (lo, one).has_value ());
  EXPECT_EQ (li::checked_sub (static_cast<T> (lo + one), one).value_or (one),
             lo);
  EXPECT_EQ (li::checked_sub (hi, hi).value_or (one), zero);
  EXPECT_FALSE (li::checked_mul (hi, static_cast<T> (2)).has_value ());
  EXPECT_EQ (li::checked_mul (hi, one).value_or (zero), hi);
  EXPECT_EQ (li::checked_mul (lo, one).value_or (one), lo);
  EXPECT_EQ (li::checked_mul (hi, zero).value_or (one), zero);
  EXPECT_EQ (li::checked_mul (zero, lo).value_or (one), zero);
  // The largest half of the width squared fits, the next one does not.
  T const half
      = static_cast<T> (static_cast<T> (1) << (bounds<T>::bits () / 2 - 1));
  EXPECT_TRUE (li::checked_mul (half, half).has_value ());
  T const full = static_cast<T> (half * 2 - 1);
  // (2^(bits/2) - 1) squared is below 2^bits but above the signed maximum.
  EXPECT_EQ (li::checked_mul (full, full).has_value (),
             !bounds<T>::is_signed ());
}

TYPED_TEST (LumexIntegerSignedTest,
            GivenTheSignedTable_WhenAddSubMul_ThenTheNegativeLimitsAreRefused)
{
  using T = TypeParam;
  T const lo = bounds<T>::lo ();
  T const hi = bounds<T>::hi ();
  T const minus_one = static_cast<T> (-1);
  EXPECT_FALSE (li::checked_add (lo, minus_one).has_value ());
  EXPECT_FALSE (li::checked_sub (lo, static_cast<T> (1)).has_value ());
  EXPECT_FALSE (li::checked_sub (static_cast<T> (0), lo).has_value ());
  EXPECT_TRUE (li::checked_sub (minus_one, hi).has_value ());
  EXPECT_FALSE (li::checked_sub (static_cast<T> (-2), hi).has_value ());
  EXPECT_FALSE (li::checked_mul (lo, minus_one).has_value ());
  EXPECT_FALSE (li::checked_mul (minus_one, lo).has_value ());
  EXPECT_TRUE (li::checked_mul (hi, minus_one).has_value ());
  EXPECT_EQ (
      li::checked_mul (lo, static_cast<T> (1)).value_or (static_cast<T> (0)),
      lo);
  EXPECT_FALSE (li::checked_mul (lo, lo).has_value ());
  EXPECT_FALSE (li::checked_mul (hi, lo).has_value ());
}

TYPED_TEST (LumexIntegerUnsignedTest,
            GivenTheUnsignedTable_WhenSub_ThenAnythingBelowZeroIsRefused)
{
  using T = TypeParam;
  EXPECT_FALSE (
      li::checked_sub (static_cast<T> (0), static_cast<T> (1)).has_value ());
  EXPECT_FALSE (
      li::checked_sub (static_cast<T> (1), static_cast<T> (2)).has_value ());
  EXPECT_FALSE (
      li::checked_sub (static_cast<T> (5), bounds<T>::hi ()).has_value ());
  EXPECT_EQ (li::checked_sub (static_cast<T> (1), static_cast<T> (1))
                 .value_or (static_cast<T> (7)),
             static_cast<T> (0));
  EXPECT_EQ (li::checked_sub (bounds<T>::hi (), static_cast<T> (0))
                 .value_or (static_cast<T> (7)),
             bounds<T>::hi ());
}

// --- div, rem and the Euclidean forms
// -----------------------------------------

TYPED_TEST (LumexIntegerTest,
            GivenEdgePairs_WhenDivRem_ThenTheNativeOperatorsAgree)
{
  using T = TypeParam;
  tally t;
  std::vector<T> const edges = edge_values<T> ();
  for (T a : edges)
    for (T b : edges)
      {
        bool const defined = division_defined (a, b);
        T const quotient
            = defined ? static_cast<T> (a / b) : static_cast<T> (0);
        T const remainder
            = defined ? static_cast<T> (a % b) : static_cast<T> (0);
        t.opt<T> ("div", a, b, li::checked_div (a, b), defined, quotient);
        t.opt<T> ("rem", a, b, li::checked_rem (a, b), defined, remainder);
      }
  t.expect_clean ();
}

TYPED_TEST (LumexIntegerTest,
            GivenEdgePairs_WhenEuclid_ThenTheDivisionIdentityHolds)
{
  using T = TypeParam;
  using U = typename unsigned_of<T>::type;
  tally t;
  std::vector<T> const edges = edge_values<T> ();
  for (T a : edges)
    for (T b : edges)
      {
        li::optional<T> const q = li::checked_div_euclid (a, b);
        li::optional<T> const r = li::checked_rem_euclid (a, b);
        bool const defined = division_defined (a, b);
        t.cond ("div_euclid defined", a, b, q.has_value () == defined);
        t.cond ("rem_euclid defined", a, b, r.has_value () == defined);
        if (!defined || !q.has_value () || !r.has_value ())
          continue;
        // a = b * q + r with 0 <= r < |b|, modulo 2^bits (the quotient itself
        // fits whenever the division is defined).
        t.cond ("rem_euclid range", a, b,
                !(*r < static_cast<T> (0))
                    && static_cast<U> (as_unsigned (*r)) < magnitude (b));
        t.cond ("euclid identity", a, b,
                wrapped_multiply_add (*q, b, *r) == as_unsigned (a));
      }
  t.expect_clean ();
}

TYPED_TEST (LumexIntegerTest,
            GivenAZeroDivisor_WhenAnyDivision_ThenTheResultIsEmpty)
{
  using T = TypeParam;
  for (T a : edge_values<T> ())
    {
      T const zero = static_cast<T> (0);
      EXPECT_FALSE (li::checked_div (a, zero).has_value ());
      EXPECT_FALSE (li::checked_rem (a, zero).has_value ());
      EXPECT_FALSE (li::checked_div_euclid (a, zero).has_value ());
      EXPECT_FALSE (li::checked_rem_euclid (a, zero).has_value ());
    }
}

TYPED_TEST (LumexIntegerSignedTest,
            GivenLowestAndMinusOne_WhenDivRem_ThenAllFourAreEmpty)
{
  using T = TypeParam;
  T const lo = bounds<T>::lo ();
  T const minus_one = static_cast<T> (-1);
  EXPECT_FALSE (li::checked_div (lo, minus_one).has_value ());
  EXPECT_FALSE (li::checked_rem (lo, minus_one).has_value ());
  EXPECT_FALSE (li::checked_div_euclid (lo, minus_one).has_value ());
  EXPECT_FALSE (li::checked_rem_euclid (lo, minus_one).has_value ());
  EXPECT_EQ (li::checked_div (static_cast<T> (lo + 1), minus_one)
                 .value_or (static_cast<T> (0)),
             bounds<T>::hi ());
  EXPECT_EQ (li::checked_rem (static_cast<T> (lo + 1), minus_one)
                 .value_or (static_cast<T> (1)),
             static_cast<T> (0));
}

TYPED_TEST (LumexIntegerSignedTest,
            GivenNegativeOperands_WhenEuclid_ThenTheRemainderIsNeverNegative)
{
  using T = TypeParam;
  // -7 = 2 * (-4) + 1, -7 = (-2) * 4 + 1, 7 = (-2) * (-3) + 1, -7 = 3 * (-3)
  // + 2.
  EXPECT_EQ (li::checked_div_euclid (static_cast<T> (-7), static_cast<T> (2))
                 .value_or (0),
             -4);
  EXPECT_EQ (li::checked_rem_euclid (static_cast<T> (-7), static_cast<T> (2))
                 .value_or (0),
             1);
  EXPECT_EQ (li::checked_div_euclid (static_cast<T> (-7), static_cast<T> (-2))
                 .value_or (0),
             4);
  EXPECT_EQ (li::checked_rem_euclid (static_cast<T> (-7), static_cast<T> (-2))
                 .value_or (0),
             1);
  EXPECT_EQ (li::checked_div_euclid (static_cast<T> (7), static_cast<T> (-2))
                 .value_or (0),
             -3);
  EXPECT_EQ (li::checked_rem_euclid (static_cast<T> (7), static_cast<T> (-2))
                 .value_or (0),
             1);
  EXPECT_EQ (li::checked_div_euclid (static_cast<T> (7), static_cast<T> (2))
                 .value_or (0),
             3);
  EXPECT_EQ (
      li::checked_div (static_cast<T> (-7), static_cast<T> (2)).value_or (0),
      -3);
  EXPECT_EQ (
      li::checked_rem (static_cast<T> (-7), static_cast<T> (2)).value_or (0),
      -1);
  EXPECT_EQ (
      li::checked_rem (static_cast<T> (7), static_cast<T> (-2)).value_or (0),
      1);
}

// --- neg, abs
// -----------------------------------------------------------------

TYPED_TEST (LumexIntegerTest,
            GivenEdgeValues_WhenNeg_ThenOnlyTheUnrepresentableIsRefused)
{
  using T = TypeParam;
  using U = typename unsigned_of<T>::type;
  tally t;
  for (T a : edge_values<T> ())
    {
      bool const ok = bounds<T>::is_signed () ? a != bounds<T>::lo ()
                                              : a == static_cast<T> (0);
      T const want = static_cast<T> (
          static_cast<U> (static_cast<U> (0) - as_unsigned (a)));
      t.opt<T> ("neg", a, a, li::checked_neg (a), ok, want);
    }
  t.expect_clean ();
}

TYPED_TEST (LumexIntegerSignedTest,
            GivenEdgeValues_WhenAbs_ThenOnlyLowestIsRefused)
{
  using T = TypeParam;
  tally t;
  for (T a : edge_values<T> ())
    {
      bool const ok = a != bounds<T>::lo ();
      T const want = a < static_cast<T> (0) ? static_cast<T> (-a) : a;
      t.opt<T> ("abs", a, a, li::checked_abs (a), ok,
                ok ? want : static_cast<T> (0));
    }
  t.expect_clean ();
  EXPECT_EQ (li::checked_abs (static_cast<T> (-5)).value_or (0), 5);
  EXPECT_EQ (li::checked_abs (static_cast<T> (5)).value_or (0), 5);
  EXPECT_EQ (li::checked_abs (static_cast<T> (0)).value_or (1), 0);
  EXPECT_EQ (li::checked_abs (static_cast<T> (bounds<T>::lo () + 1))
                 .value_or (static_cast<T> (0)),
             bounds<T>::hi ());
}

// --- mixed signedness
// ---------------------------------------------------------

TYPED_TEST (LumexIntegerSignedTest,
            GivenEdgePairs_WhenAddUnsignedSubUnsigned_ThenTheBuiltinsAgree)
{
  using T = TypeParam;
  using U = typename unsigned_of<T>::type;
  tally t;
  std::vector<T> const edges = edge_values<T> ();
  for (T a : edges)
    for (T bs : edges)
      {
        U const b = as_unsigned (bs);
        oracle_result<T> const sum = ref_add<T> (a, b);
        oracle_result<T> const difference = ref_sub<T> (a, b);
        t.opt<T> ("add_unsigned", a, b, li::checked_add_unsigned (a, b),
                  sum.ok, sum.value);
        t.opt<T> ("sub_unsigned", a, b, li::checked_sub_unsigned (a, b),
                  difference.ok, difference.value);
      }
  t.expect_clean ();
}

TYPED_TEST (
    LumexIntegerSignedTest,
    GivenTheLimits_WhenAddUnsignedSubUnsigned_ThenTheFullUnsignedRangeIsUsed)
{
  using T = TypeParam;
  using U = typename unsigned_of<T>::type;
  T const lo = bounds<T>::lo ();
  T const hi = bounds<T>::hi ();
  U const full = bounds<U>::hi ();
  // lowest + (2^bits - 1) = highest - 0 ... lowest + full is exactly highest.
  EXPECT_EQ (li::checked_add_unsigned (lo, full).value_or (static_cast<T> (0)),
             hi);
  EXPECT_FALSE (
      li::checked_add_unsigned (static_cast<T> (lo + 1), full).has_value ());
  EXPECT_EQ (li::checked_sub_unsigned (hi, full).value_or (static_cast<T> (0)),
             lo);
  EXPECT_FALSE (
      li::checked_sub_unsigned (static_cast<T> (hi - 1), full).has_value ());
  EXPECT_FALSE (
      li::checked_add_unsigned (hi, static_cast<U> (1)).has_value ());
  EXPECT_FALSE (
      li::checked_sub_unsigned (lo, static_cast<U> (1)).has_value ());
  EXPECT_EQ (li::checked_add_unsigned (static_cast<T> (-1), static_cast<U> (1))
                 .value_or (7),
             static_cast<T> (0));
}

TYPED_TEST (LumexIntegerUnsignedTest,
            GivenEdgePairs_WhenAddSigned_ThenTheBuiltinsAgree)
{
  using T = TypeParam;
  using S = typename signed_of<T>::type;
  tally t;
  std::vector<T> const edges = edge_values<T> ();
  for (T a : edges)
    for (T bu : edges)
      {
        S const b = static_cast<S> (bu);
        oracle_result<T> const sum = ref_add<T> (a, b);
        t.opt<T> ("add_signed", a, b, li::checked_add_signed (a, b), sum.ok,
                  sum.value);
      }
  t.expect_clean ();
}

TYPED_TEST (LumexIntegerUnsignedTest,
            GivenANegativeAddend_WhenAddSigned_ThenBelowZeroIsRefused)
{
  using T = TypeParam;
  using S = typename signed_of<T>::type;
  EXPECT_EQ (li::checked_add_signed (static_cast<T> (5), static_cast<S> (-5))
                 .value_or (9),
             static_cast<T> (0));
  EXPECT_FALSE (
      li::checked_add_signed (static_cast<T> (5), static_cast<S> (-6))
          .has_value ());
  EXPECT_FALSE (
      li::checked_add_signed (static_cast<T> (0), static_cast<S> (-1))
          .has_value ());
  EXPECT_FALSE (li::checked_add_signed (static_cast<T> (0), bounds<S>::lo ())
                    .has_value ());
  EXPECT_EQ (
      li::checked_add_signed (bounds<T>::hi (), bounds<S>::lo ()).value_or (0),
      static_cast<T> (bounds<S>::hi ()));
  EXPECT_FALSE (li::checked_add_signed (bounds<T>::hi (), static_cast<S> (1))
                    .has_value ());
}

// --- shifts
// -------------------------------------------------------------------

TYPED_TEST (
    LumexIntegerTest,
    GivenEdgeValuesAndCounts_WhenShifts_ThenTheCountDecidesAndBitsAreLost)
{
  using T = TypeParam;
  tally t;
  int const bits = bounds<T>::bits ();
  for (T a : edge_values<T> ())
    for (int n = -1; n <= bits + 2; ++n)
      {
        bool const ok = n >= 0 && n < bits;
        T const left = ok ? reference_shl (a, n) : static_cast<T> (0);
        T const right = ok ? reference_shr (a, n) : static_cast<T> (0);
        t.opt<T> ("shl", a, n, li::checked_shl (a, n), ok, left);
        t.opt<T> ("shr", a, n, li::checked_shr (a, n), ok, right);
      }
  t.expect_clean ();
}

namespace
{
/// Counts of every type of the set: the valid ones decide by their value,
/// including the largest and the lowest value of the count type.
template <typename T> struct shift_count_visitor
{
  tally &t;

  template <typename S>
  void
  operator() ()
  {
    int const bits = bounds<T>::bits ();
    T const probe = static_cast<T> (3);
    std::vector<S> counts;
    counts.push_back (static_cast<S> (0));
    counts.push_back (static_cast<S> (1));
    counts.push_back (static_cast<S> (bits - 1));
    if (fits_in<S> (bits))
      counts.push_back (static_cast<S> (bits));
    if (fits_in<S> (bits + 1))
      counts.push_back (static_cast<S> (bits + 1));
    counts.push_back (bounds<S>::hi ());
    if (bounds<S>::is_signed ())
      {
        counts.push_back (static_cast<S> (-1));
        counts.push_back (bounds<S>::lo ());
      }
    for (S n : counts)
      {
        bool const non_negative = !(n < static_cast<S> (0));
        bool ok = false;
        int count = 0;
        if (non_negative)
          for (int i = 0; i < bits; ++i)
            if (static_cast<S> (i) == n)
              {
                ok = true;
                count = i;
              }
        t.opt<T> ("shl count", probe, n, li::checked_shl (probe, n), ok,
                  ok ? reference_shl (probe, count) : static_cast<T> (0));
        t.opt<T> ("shr count", probe, n, li::checked_shr (probe, n), ok,
                  ok ? reference_shr (probe, count) : static_cast<T> (0));
      }
  }
};
} // namespace

TYPED_TEST (
    LumexIntegerTest,
    GivenCountsOfEveryType_WhenShifts_ThenNegativeAndTooLargeAreRefused)
{
  using T = TypeParam;
  tally t;
  shift_count_visitor<T> visitor{ t };
  for_each_type<all_types>::run (visitor);
  t.expect_clean ();
}

TYPED_TEST (LumexIntegerTest,
            GivenTheWidth_WhenShifts_ThenBitsMinusOneIsTheLastValidCount)
{
  using T = TypeParam;
  int const bits = bounds<T>::bits ();
  EXPECT_TRUE (li::checked_shl (static_cast<T> (1), bits - 1).has_value ());
  EXPECT_FALSE (li::checked_shl (static_cast<T> (1), bits).has_value ());
  EXPECT_FALSE (li::checked_shl (static_cast<T> (1), bits + 1).has_value ());
  EXPECT_TRUE (li::checked_shr (bounds<T>::hi (), bits - 1).has_value ());
  // The top bit of the highest value is the only one a signed type lacks.
  EXPECT_EQ (li::checked_shr (bounds<T>::hi (), bits - 1)
                 .value_or (static_cast<T> (7)),
             static_cast<T> (bounds<T>::is_signed () ? 0 : 1));
  EXPECT_FALSE (li::checked_shr (bounds<T>::hi (), bits).has_value ());
  EXPECT_EQ (
      li::checked_shl (static_cast<T> (1), 0).value_or (static_cast<T> (0)),
      static_cast<T> (1));
  EXPECT_EQ (li::checked_shl (static_cast<T> (3), bits - 1)
                 .value_or (static_cast<T> (0)),
             reference_shl (static_cast<T> (3), bits - 1));
}

TYPED_TEST (LumexIntegerSignedTest,
            GivenANegativeValue_WhenShr_ThenTheShiftIsArithmetic)
{
  using T = TypeParam;
  EXPECT_EQ (li::checked_shr (static_cast<T> (-8), 1).value_or (0), -4);
  EXPECT_EQ (li::checked_shr (static_cast<T> (-1), 5).value_or (0), -1);
  EXPECT_EQ (li::checked_shr (static_cast<T> (-7), 1).value_or (0), -4);
  EXPECT_EQ (
      li::checked_shr (bounds<T>::lo (), bounds<T>::bits () - 1).value_or (0),
      -1);
  EXPECT_EQ (li::checked_shl (static_cast<T> (-1), 1).value_or (0), -2);
  EXPECT_EQ (li::checked_shl (static_cast<T> (1), bounds<T>::bits () - 1)
                 .value_or (0),
             bounds<T>::lo ());
}

// --- pow
// ----------------------------------------------------------------------

TYPED_TEST (
    LumexIntegerTest,
    GivenEdgeBasesAndExponents_WhenPow_ThenTheChainOfMultiplicationsAgrees)
{
  using T = TypeParam;
  tally t;
  int const bits = bounds<T>::bits ();
  for (T base : edge_values<T> ())
    {
      oracle_result<T> expected = { true, static_cast<T> (1) };
      for (int e = 0; e <= bits + 3; ++e)
        {
          if (e > 0 && expected.ok)
            expected = ref_mul<T> (expected.value, base);
          t.opt<T> ("pow", base, e, li::checked_pow (base, e), expected.ok,
                    expected.ok ? expected.value : static_cast<T> (0));
          t.opt<T> ("pow unsigned exponent", base, e,
                    li::checked_pow (base, static_cast<unsigned> (e)),
                    expected.ok,
                    expected.ok ? expected.value : static_cast<T> (0));
        }
    }
  t.expect_clean ();
}

TYPED_TEST (LumexIntegerTest,
            GivenTheLargestExponentThatFits_WhenPow_ThenTheNextOverflows)
{
  using T = TypeParam;
  int const digits = li::detail::limits<T>::digits ();
  // 2 ** digits is the first power of two that does not fit.
  EXPECT_TRUE (li::checked_pow (static_cast<T> (2), digits - 1).has_value ());
  EXPECT_FALSE (li::checked_pow (static_cast<T> (2), digits).has_value ());
  EXPECT_EQ (li::checked_pow (static_cast<T> (2), 1).value_or (0), 2);
  EXPECT_EQ (li::checked_pow (static_cast<T> (0), 0).value_or (7), 1)
      << "0 ** 0 is 1";
  EXPECT_EQ (li::checked_pow (static_cast<T> (5), 0).value_or (7), 1);
  EXPECT_EQ (li::checked_pow (bounds<T>::hi (), 0).value_or (7), 1);
  EXPECT_EQ (
      li::checked_pow (bounds<T>::hi (), 1).value_or (static_cast<T> (7)),
      bounds<T>::hi ());
  EXPECT_EQ (li::checked_pow (static_cast<T> (0), 9).value_or (7), 0);
  EXPECT_EQ (li::checked_pow (static_cast<T> (1), 1000).value_or (7), 1);
}

TYPED_TEST (LumexIntegerSignedTest,
            GivenANegativeBase_WhenPow_ThenTheSignFollowsTheExponent)
{
  using T = TypeParam;
  int const digits = li::detail::limits<T>::digits ();
  EXPECT_EQ (li::checked_pow (static_cast<T> (-2), digits)
                 .value_or (static_cast<T> (0)),
             bounds<T>::lo ())
      << "(-2) ** digits is the lowest value";
  EXPECT_FALSE (
      li::checked_pow (static_cast<T> (-2), digits + 1).has_value ());
  EXPECT_EQ (li::checked_pow (static_cast<T> (-1), 1001).value_or (0), -1);
  EXPECT_EQ (li::checked_pow (static_cast<T> (-1), 1000).value_or (0), 1);
  EXPECT_EQ (li::checked_pow (static_cast<T> (-3), 3).value_or (0), -27);
}

TYPED_TEST (LumexIntegerTest,
            GivenANegativeExponent_WhenPow_ThenTheResultIsEmpty)
{
  using T = TypeParam;
  EXPECT_FALSE (li::checked_pow (static_cast<T> (2), -1).has_value ());
  EXPECT_FALSE (
      li::checked_pow (static_cast<T> (1), static_cast<signed char> (-1))
          .has_value ());
  EXPECT_FALSE (
      li::checked_pow (static_cast<T> (0), static_cast<long long> (-5))
          .has_value ());
  EXPECT_TRUE (
      li::checked_pow (static_cast<T> (1), static_cast<unsigned char> (255))
          .has_value ());
  EXPECT_TRUE (
      li::checked_pow (static_cast<T> (1),
                       std::numeric_limits<unsigned long long>::max ())
          .has_value ());
}

// --- ilog
// ---------------------------------------------------------------------

TYPED_TEST (LumexIntegerTest,
            GivenAPowerOfTheBase_WhenIlog_ThenTheExponentIsFoundOffByNone)
{
  using T = TypeParam;
  tally t;
  std::vector<T> bases;
  int const base_values[] = { 2, 3, 5, 7, 10, 16, 100 };
  for (int b : base_values)
    if (fits_in<T> (b))
      bases.push_back (static_cast<T> (b));
  bases.push_back (static_cast<T> (bounds<T>::hi () / 2 + 1));
  bases.push_back (bounds<T>::hi ());
  for (T base : bases)
    {
      // A power of a base of at least 2 passes the highest value within
      // `bits` steps: the bound turns a wrong reference into a failure, not
      // an endless loop.
      T power = static_cast<T> (1);
      bool ended = false;
      for (std::uint32_t k = 0;
           k <= static_cast<std::uint32_t> (bounds<T>::bits ()); ++k)
        {
          t.opt<std::uint32_t> ("ilog power", power, base,
                                li::checked_ilog (power, base), true, k);
          if (k > 0)
            t.opt<std::uint32_t> (
                "ilog below the power", static_cast<T> (power - 1), base,
                li::checked_ilog (static_cast<T> (power - 1), base), true,
                k - 1);
          if (k > 0 && power < bounds<T>::hi ())
            t.opt<std::uint32_t> (
                "ilog above the power", static_cast<T> (power + 1), base,
                li::checked_ilog (static_cast<T> (power + 1), base), true, k);
          oracle_result<T> const next = ref_mul<T> (power, base);
          if (!next.ok)
            {
              t.opt<std::uint32_t> ("ilog highest", bounds<T>::hi (), base,
                                    li::checked_ilog (bounds<T>::hi (), base),
                                    true, k);
              ended = true;
              break;
            }
          power = next.value;
        }
      t.cond ("ilog powers pass the highest value", base, base, ended);
    }
  t.expect_clean ();
}

TYPED_TEST (LumexIntegerTest,
            GivenEdgeValues_WhenIlog2AndIlog10_ThenTheyAgreeWithIlogOfThatBase)
{
  using T = TypeParam;
  tally t;
  for (T a : edge_values<T> ())
    {
      li::optional<std::uint32_t> const two
          = li::checked_ilog (a, static_cast<T> (2));
      li::optional<std::uint32_t> const ten
          = li::checked_ilog (a, static_cast<T> (10));
      bool const positive = a > static_cast<T> (0);
      t.cond ("ilog2 emptiness", a, a,
              li::checked_ilog2 (a).has_value () == positive);
      t.cond ("ilog10 emptiness", a, a,
              li::checked_ilog10 (a).has_value () == positive);
      if (positive)
        {
          t.value<std::uint32_t> ("ilog2", a, a, *li::checked_ilog2 (a), *two);
          t.value<std::uint32_t> ("ilog10", a, a, *li::checked_ilog10 (a),
                                  *ten);
          // The highest set bit: shifting it out leaves 1 and no less.
          t.cond ("ilog2 is the highest bit", a, a,
                  static_cast<T> (a >> *li::checked_ilog2 (a))
                      == static_cast<T> (1));
        }
    }
  t.expect_clean ();
}

TYPED_TEST (LumexIntegerTest,
            GivenTheDecimalPowers_WhenIlog10_ThenEveryDigitCountIsRight)
{
  using T = TypeParam;
  EXPECT_EQ (li::checked_ilog10 (static_cast<T> (1)).value_or (99), 0u);
  EXPECT_EQ (li::checked_ilog10 (static_cast<T> (9)).value_or (99), 0u);
  EXPECT_EQ (li::checked_ilog10 (static_cast<T> (10)).value_or (99), 1u);
  EXPECT_EQ (li::checked_ilog10 (static_cast<T> (99)).value_or (99), 1u);
  EXPECT_EQ (li::checked_ilog10 (static_cast<T> (100)).value_or (99), 2u);
  EXPECT_EQ (li::checked_ilog10 (static_cast<T> (101)).value_or (99), 2u);
  EXPECT_EQ (li::checked_ilog2 (static_cast<T> (1)).value_or (99), 0u);
  EXPECT_EQ (li::checked_ilog2 (static_cast<T> (2)).value_or (99), 1u);
  EXPECT_EQ (li::checked_ilog2 (static_cast<T> (3)).value_or (99), 1u);
  EXPECT_EQ (li::checked_ilog2 (static_cast<T> (4)).value_or (99), 2u);
  EXPECT_EQ (
      li::checked_ilog2 (bounds<T>::hi ()).value_or (99),
      static_cast<std::uint32_t> (li::detail::limits<T>::digits () - 1));
}

TYPED_TEST (
    LumexIntegerTest,
    GivenANonPositiveArgumentOrASmallBase_WhenIlog_ThenTheResultIsEmpty)
{
  using T = TypeParam;
  EXPECT_FALSE (
      li::checked_ilog (static_cast<T> (0), static_cast<T> (2)).has_value ());
  EXPECT_FALSE (
      li::checked_ilog (static_cast<T> (5), static_cast<T> (0)).has_value ());
  EXPECT_FALSE (
      li::checked_ilog (static_cast<T> (5), static_cast<T> (1)).has_value ());
  EXPECT_FALSE (li::checked_ilog2 (static_cast<T> (0)).has_value ());
  EXPECT_FALSE (li::checked_ilog10 (static_cast<T> (0)).has_value ());
  EXPECT_TRUE (
      li::checked_ilog (static_cast<T> (5), static_cast<T> (2)).has_value ());
}

TYPED_TEST (LumexIntegerSignedTest,
            GivenNegativeArguments_WhenIlog_ThenTheResultIsEmpty)
{
  using T = TypeParam;
  EXPECT_FALSE (
      li::checked_ilog (static_cast<T> (-1), static_cast<T> (2)).has_value ());
  EXPECT_FALSE (
      li::checked_ilog (bounds<T>::lo (), static_cast<T> (2)).has_value ());
  EXPECT_FALSE (
      li::checked_ilog (static_cast<T> (8), static_cast<T> (-2)).has_value ());
  EXPECT_FALSE (
      li::checked_ilog (static_cast<T> (8), bounds<T>::lo ()).has_value ());
  EXPECT_FALSE (li::checked_ilog2 (static_cast<T> (-1)).has_value ());
  EXPECT_FALSE (li::checked_ilog2 (bounds<T>::lo ()).has_value ());
  EXPECT_FALSE (li::checked_ilog10 (static_cast<T> (-10)).has_value ());
}

// --- isqrt
// --------------------------------------------------------------------

namespace
{
/// `r` is `floor (sqrt (a))`: `r * r <= a < (r + 1) * (r + 1)`, written with
/// divisions so that nothing overflows.
template <typename T>
bool
is_floor_sqrt (T a, T r)
{
  if (r == static_cast<T> (0))
    return a == static_cast<T> (0);
  return r <= static_cast<T> (a / r)
         && static_cast<T> (a / static_cast<T> (r + 1))
                < static_cast<T> (r + 1);
}

/// The squares of the checked roots: every `k` up to 200, the powers of two
/// and their neighbours, up to the largest root of the type.
template <typename T>
std::vector<T>
roots ()
{
  std::vector<T> ks;
  for (int k = 0; k <= 200; ++k)
    if (fits_in<T> (k))
      ks.push_back (static_cast<T> (k));
  for (int s = 8; s < bounds<T>::bits () / 2; ++s)
    {
      T const p = static_cast<T> (static_cast<T> (1) << s);
      ks.push_back (static_cast<T> (p - 1));
      ks.push_back (p);
      ks.push_back (static_cast<T> (p + 1));
    }
  return ks;
}
} // namespace

TYPED_TEST (LumexIntegerSignedTest,
            GivenSquaresAndTheirNeighbours_WhenIsqrt_ThenTheRootIsExact)
{
  using T = TypeParam;
  tally t;
  for (T k : roots<T> ())
    {
      if (k > bounds<T>::hi ()
                  / (k == static_cast<T> (0) ? static_cast<T> (1) : k))
        continue;
      T const square = static_cast<T> (k * k);
      auto check = [&] (T a, T want)
        {
          t.opt<T> ("checked_isqrt", a, a, li::checked_isqrt (a), true, want);
        };
      check (square, k);
      if (k > static_cast<T> (0))
        {
          check (static_cast<T> (square - 1), static_cast<T> (k - 1));
          if (square < bounds<T>::hi ())
            check (static_cast<T> (square + 1), k);
        }
    }
  t.expect_clean ();
}

TYPED_TEST (LumexIntegerSignedTest,
            GivenEdgeValues_WhenIsqrt_ThenTheRootSatisfiesTheDefinition)
{
  using T = TypeParam;
  tally t;
  for (T a : edge_values<T> ())
    {
      if (a < static_cast<T> (0))
        {
          t.cond ("isqrt of a negative value", a, a,
                  !li::checked_isqrt (a).has_value ());
          continue;
        }
      li::optional<T> const root = li::checked_isqrt (a);
      t.cond ("isqrt of a non-negative value", a, a, root.has_value ());
      if (root.has_value ())
        t.cond ("isqrt definition", a, *root, is_floor_sqrt (a, *root));
    }
  t.expect_clean ();
}

TYPED_TEST (LumexIntegerSignedTest,
            GivenANegativeValue_WhenCheckedIsqrt_ThenTheResultIsEmpty)
{
  using T = TypeParam;
  EXPECT_FALSE (li::checked_isqrt (static_cast<T> (-1)).has_value ());
  EXPECT_FALSE (li::checked_isqrt (bounds<T>::lo ()).has_value ());
  EXPECT_EQ (li::checked_isqrt (static_cast<T> (0)).value_or (7), 0);
  EXPECT_EQ (li::checked_isqrt (static_cast<T> (1)).value_or (7), 1);
  EXPECT_EQ (li::checked_isqrt (static_cast<T> (24)).value_or (7), 4);
  EXPECT_EQ (li::checked_isqrt (static_cast<T> (25)).value_or (7), 5);
  EXPECT_EQ (li::checked_isqrt (static_cast<T> (26)).value_or (7), 5);
}

TYPED_TEST (LumexIntegerUnsignedTest,
            GivenEveryValueOfTheEdges_WhenIsqrt_ThenTheRootIsTheFloor)
{
  using T = TypeParam;
  tally t;
  for (T a : edge_values<T> ())
    t.cond ("isqrt", a, li::isqrt (a), is_floor_sqrt (a, li::isqrt (a)));
  for (T k : roots<T> ())
    {
      if (k == static_cast<T> (0) || k > bounds<T>::hi () / k)
        continue;
      T const square = static_cast<T> (k * k);
      t.value<T> ("isqrt square", square, k, li::isqrt (square), k);
      t.value<T> ("isqrt square - 1", static_cast<T> (square - 1), k,
                  li::isqrt (static_cast<T> (square - 1)),
                  static_cast<T> (k - 1));
      if (square < bounds<T>::hi ())
        t.value<T> ("isqrt square + 1", static_cast<T> (square + 1), k,
                    li::isqrt (static_cast<T> (square + 1)), k);
    }
  t.value<T> ("isqrt 0", static_cast<T> (0), static_cast<T> (0),
              li::isqrt (static_cast<T> (0)), static_cast<T> (0));
  t.value<T> ("isqrt 1", static_cast<T> (1), static_cast<T> (1),
              li::isqrt (static_cast<T> (1)), static_cast<T> (1));
  t.expect_clean ();
}

// --- next_multiple_of, next_power_of_two
// --------------------------------------

TYPED_TEST (
    LumexIntegerUnsignedTest,
    GivenMultiplesAndNeighbours_WhenNextMultipleOf_ThenTheLeastMultipleAtLeastAIsFound)
{
  using T = TypeParam;
  tally t;
  std::vector<T> const edges = edge_values<T> ();
  for (T a : edges)
    for (T rhs : edges)
      {
        if (rhs == static_cast<T> (0))
          {
            t.cond ("zero rhs", a, rhs,
                    !li::checked_next_multiple_of (a, rhs).has_value ());
            continue;
          }
        T const remainder = static_cast<T> (a % rhs);
        oracle_result<T> const want
            = remainder == static_cast<T> (0)
                  ? oracle_result<T>{ true, a }
                  : ref_add<T> (a, static_cast<T> (rhs - remainder));
        li::optional<T> const got = li::checked_next_multiple_of (a, rhs);
        t.opt<T> ("next_multiple_of", a, rhs, got, want.ok, want.value);
        if (got.has_value ())
          {
            t.cond ("multiple", a, rhs,
                    static_cast<T> (*got % rhs) == static_cast<T> (0));
            t.cond ("not below a", a, rhs, *got >= a);
            t.cond ("least", a, rhs, static_cast<T> (*got - a) < rhs);
          }
      }
  t.expect_clean ();
}

TYPED_TEST (LumexIntegerUnsignedTest,
            GivenValuesNearTheTop_WhenNextMultipleOf_ThenOverflowIsRefused)
{
  using T = TypeParam;
  T const hi = bounds<T>::hi ();
  EXPECT_EQ (li::checked_next_multiple_of (hi, static_cast<T> (1))
                 .value_or (static_cast<T> (0)),
             hi);
  EXPECT_EQ (
      li::checked_next_multiple_of (hi, hi).value_or (static_cast<T> (0)), hi);
  EXPECT_EQ (li::checked_next_multiple_of (static_cast<T> (hi - 1), hi)
                 .value_or (static_cast<T> (0)),
             hi);
  EXPECT_FALSE (
      li::checked_next_multiple_of (hi, static_cast<T> (2)).has_value ());
  EXPECT_EQ (li::checked_next_multiple_of (static_cast<T> (hi - 1),
                                           static_cast<T> (2))
                 .value_or (static_cast<T> (0)),
             static_cast<T> (hi - 1));
  EXPECT_EQ (
      li::checked_next_multiple_of (static_cast<T> (0), static_cast<T> (5))
          .value_or (static_cast<T> (7)),
      static_cast<T> (0));
  EXPECT_EQ (
      li::checked_next_multiple_of (static_cast<T> (6), static_cast<T> (5))
          .value_or (static_cast<T> (7)),
      static_cast<T> (10));
  EXPECT_EQ (
      li::checked_next_multiple_of (static_cast<T> (5), static_cast<T> (5))
          .value_or (static_cast<T> (7)),
      static_cast<T> (5));
  EXPECT_EQ (
      li::checked_next_multiple_of (static_cast<T> (4), static_cast<T> (5))
          .value_or (static_cast<T> (7)),
      static_cast<T> (5));
  EXPECT_FALSE (
      li::checked_next_multiple_of (static_cast<T> (4), static_cast<T> (0))
          .has_value ());
  EXPECT_FALSE (
      li::checked_next_multiple_of (static_cast<T> (0), static_cast<T> (0))
          .has_value ());
}

TYPED_TEST (LumexIntegerUnsignedTest,
            GivenEveryPowerOfTwo_WhenNextPowerOfTwo_ThenTheNextOneIsFound)
{
  using T = TypeParam;
  int const bits = bounds<T>::bits ();
  EXPECT_EQ (li::checked_next_power_of_two (static_cast<T> (0))
                 .value_or (static_cast<T> (7)),
             static_cast<T> (1));
  EXPECT_EQ (li::checked_next_power_of_two (static_cast<T> (1))
                 .value_or (static_cast<T> (7)),
             static_cast<T> (1));
  for (int k = 1; k < bits; ++k)
    {
      T const power = static_cast<T> (static_cast<T> (1) << k);
      EXPECT_EQ (
          li::checked_next_power_of_two (power).value_or (static_cast<T> (0)),
          power)
          << k;
      if (k >= 2)
        EXPECT_EQ (li::checked_next_power_of_two (static_cast<T> (power - 1))
                       .value_or (static_cast<T> (0)),
                   power)
            << k;
      if (k < bits - 1)
        EXPECT_EQ (li::checked_next_power_of_two (static_cast<T> (power + 1))
                       .value_or (static_cast<T> (0)),
                   static_cast<T> (power * 2))
            << k;
      else
        EXPECT_FALSE (
            li::checked_next_power_of_two (static_cast<T> (power + 1))
                .has_value ())
            << "the largest power of two plus one";
    }
  EXPECT_FALSE (li::checked_next_power_of_two (bounds<T>::hi ()).has_value ());
  EXPECT_EQ (li::checked_next_power_of_two (static_cast<T> (3))
                 .value_or (static_cast<T> (0)),
             static_cast<T> (4));
  EXPECT_EQ (li::checked_next_power_of_two (static_cast<T> (5))
                 .value_or (static_cast<T> (0)),
             static_cast<T> (8));
}

// --- signedness casts
// ---------------------------------------------------------

TYPED_TEST (LumexIntegerSignedTest,
            GivenEdgeValues_WhenCastUnsigned_ThenOnlyTheNegativeIsRefused)
{
  using T = TypeParam;
  using U = typename unsigned_of<T>::type;
  tally t;
  for (T a : edge_values<T> ())
    {
      bool const ok = !(a < static_cast<T> (0));
      t.opt<U> ("cast_unsigned", a, a, li::checked_cast_unsigned (a), ok,
                as_unsigned (a));
    }
  t.expect_clean ();
  EXPECT_FALSE (li::checked_cast_unsigned (static_cast<T> (-1)).has_value ());
  EXPECT_FALSE (li::checked_cast_unsigned (bounds<T>::lo ()).has_value ());
  EXPECT_TRUE (li::checked_cast_unsigned (static_cast<T> (0)).has_value ());
}

TYPED_TEST (
    LumexIntegerUnsignedTest,
    GivenEdgeValues_WhenCastSigned_ThenOnlyAboveTheSignedMaximumIsRefused)
{
  using T = TypeParam;
  using S = typename signed_of<T>::type;
  tally t;
  for (T a : edge_values<T> ())
    {
      bool const ok = fits_in<S> (a);
      t.opt<S> ("cast_signed", a, a, li::checked_cast_signed (a), ok,
                static_cast<S> (a));
    }
  t.expect_clean ();
  T const signed_max = static_cast<T> (bounds<S>::hi ());
  EXPECT_TRUE (li::checked_cast_signed (signed_max).has_value ());
  EXPECT_FALSE (
      li::checked_cast_signed (static_cast<T> (signed_max + 1)).has_value ());
  EXPECT_FALSE (li::checked_cast_signed (bounds<T>::hi ()).has_value ());
}

namespace
{
template <typename Target> struct cast_source_visitor
{
  tally &t;

  template <typename Source>
  void
  operator() ()
  {
    for (Source v : edge_values<Source> ())
      {
        bool const ok = fits_in<Target> (v);
        t.opt<Target> ("checked_cast", v, v, li::checked_cast<Target> (v), ok,
                       static_cast<Target> (v));
        Target const saturated
            = ok ? static_cast<Target> (v)
                 : (v < static_cast<Source> (0) ? bounds<Target>::lo ()
                                                : bounds<Target>::hi ());
        t.value<Target> ("saturating_cast", v, v,
                         li::saturating_cast<Target> (v), saturated);
      }
  }
};
} // namespace

TYPED_TEST (
    LumexIntegerTest,
    GivenEveryPairOfTypes_WhenCastAndSaturatingCast_ThenTheRangeDecides)
{
  using Target = TypeParam;
  tally t;
  cast_source_visitor<Target> visitor{ t };
  for_each_type<all_types>::run (visitor);
  t.expect_clean ();
}

TEST (LumexIntegerCastTest, GivenKnownValues_WhenCast_ThenTheNarrowingIsExact)
{
  EXPECT_EQ (li::checked_cast<signed char> (127).value_or (0), 127);
  EXPECT_FALSE (li::checked_cast<signed char> (128).has_value ());
  EXPECT_FALSE (li::checked_cast<signed char> (-129).has_value ());
  EXPECT_EQ (li::checked_cast<signed char> (-128).value_or (0), -128);
  EXPECT_FALSE (li::checked_cast<unsigned> (-1).has_value ());
  EXPECT_FALSE (li::checked_cast<unsigned> (-1LL).has_value ());
  EXPECT_EQ (li::checked_cast<unsigned> (4294967295LL).value_or (0),
             4294967295U);
  EXPECT_FALSE (li::checked_cast<unsigned> (4294967296LL).has_value ());
  EXPECT_FALSE (li::checked_cast<int> (2147483648U).has_value ());
  EXPECT_EQ (li::checked_cast<int> (2147483647U).value_or (0), 2147483647);
  EXPECT_FALSE (
      li::checked_cast<long long> (18446744073709551615ULL).has_value ());
  EXPECT_EQ (li::checked_cast<unsigned long long> (9223372036854775807LL)
                 .value_or (0),
             9223372036854775807ULL);
  EXPECT_EQ (li::saturating_cast<unsigned char> (-5), 0);
  EXPECT_EQ (li::saturating_cast<unsigned char> (300), 255);
  EXPECT_EQ (li::saturating_cast<signed char> (300), 127);
  EXPECT_EQ (li::saturating_cast<signed char> (-300), -128);
  EXPECT_EQ (li::saturating_cast<int> (18446744073709551615ULL), 2147483647);
  EXPECT_EQ (li::saturating_cast<std::int64_t> (7U), 7);
}

// --- saturating
// ---------------------------------------------------------------

TYPED_TEST (
    LumexIntegerTest,
    GivenEdgePairs_WhenSaturatingAddSubMul_ThenTheBoundOnTheSideOfTheOverflowIsReturned)
{
  using T = TypeParam;
  tally t;
  bool const is_signed = bounds<T>::is_signed ();
  T const zero = static_cast<T> (0);
  std::vector<T> const edges = edge_values<T> ();
  for (T a : edges)
    for (T b : edges)
      {
        oracle_result<T> const sum = ref_add<T> (a, b);
        // The sum is above the maximum when both are positive, below the
        // minimum when both are negative (an unsigned sum only above).
        T const sum_bound = (is_signed && a < zero && b < zero)
                                ? bounds<T>::lo ()
                                : bounds<T>::hi ();
        t.value<T> ("saturating_add", a, b, li::saturating_add (a, b),
                    sum.ok ? sum.value : sum_bound);
        oracle_result<T> const difference = ref_sub<T> (a, b);
        T difference_bound = bounds<T>::lo ();
        if (is_signed && !(a < zero) && b < zero)
          difference_bound = bounds<T>::hi ();
        t.value<T> ("saturating_sub", a, b, li::saturating_sub (a, b),
                    difference.ok ? difference.value : difference_bound);
        oracle_result<T> const product = ref_mul<T> (a, b);
        bool const negative_product
            = is_signed && ((a < zero && b > zero) || (a > zero && b < zero));
        t.value<T> ("saturating_mul", a, b, li::saturating_mul (a, b),
                    product.ok ? product.value
                               : (negative_product ? bounds<T>::lo ()
                                                   : bounds<T>::hi ()));
      }
  t.expect_clean ();
}

TYPED_TEST (
    LumexIntegerTest,
    GivenEdgePairs_WhenSaturatingDiv_ThenOnlyLowestOverMinusOneSaturates)
{
  using T = TypeParam;
  tally t;
  for (T a : edge_values<T> ())
    for (T b : edge_values<T> ())
      {
        if (b == static_cast<T> (0))
          continue;
        bool const overflow = bounds<T>::is_signed () && a == bounds<T>::lo ()
                              && b == static_cast<T> (-1);
        t.value<T> ("saturating_div", a, b, li::saturating_div (a, b),
                    overflow ? bounds<T>::hi () : static_cast<T> (a / b));
      }
  t.expect_clean ();
}

TYPED_TEST (LumexIntegerSignedTest,
            GivenEdgeValues_WhenSaturatingNegAndAbs_ThenLowestGivesHighest)
{
  using T = TypeParam;
  tally t;
  for (T a : edge_values<T> ())
    {
      bool const edge = a == bounds<T>::lo ();
      t.value<T> ("saturating_neg", a, a, li::saturating_neg (a),
                  edge ? bounds<T>::hi () : static_cast<T> (-a));
      t.value<T> ("saturating_abs", a, a, li::saturating_abs (a),
                  edge ? bounds<T>::hi ()
                       : (a < static_cast<T> (0) ? static_cast<T> (-a) : a));
    }
  t.expect_clean ();
}

TYPED_TEST (
    LumexIntegerTest,
    GivenEdgeBasesAndExponents_WhenSaturatingPow_ThenTheBoundOfTheOverflowSideIsReturned)
{
  using T = TypeParam;
  tally t;
  int const bits = bounds<T>::bits ();
  for (T base : edge_values<T> ())
    {
      oracle_result<T> expected = { true, static_cast<T> (1) };
      for (int e = 0; e <= bits + 3; ++e)
        {
          if (e > 0 && expected.ok)
            expected = ref_mul<T> (expected.value, base);
          bool const lower = bounds<T>::is_signed ()
                             && base < static_cast<T> (0) && e % 2 == 1;
          t.value<T> ("saturating_pow", base, e, li::saturating_pow (base, e),
                      expected.ok
                          ? expected.value
                          : (lower ? bounds<T>::lo () : bounds<T>::hi ()));
        }
    }
  t.expect_clean ();
}

TEST (LumexIntegerSaturatingTest,
      GivenKnownValues_WhenSaturating_ThenTheBoundsAreReached)
{
  EXPECT_EQ (li::saturating_add (std::numeric_limits<int>::max (), 1),
             std::numeric_limits<int>::max ());
  EXPECT_EQ (li::saturating_add (std::numeric_limits<int>::min (), -1),
             std::numeric_limits<int>::min ());
  EXPECT_EQ (li::saturating_sub (0U, 1U), 0U);
  EXPECT_EQ (li::saturating_sub (std::numeric_limits<int>::min (), 1),
             std::numeric_limits<int>::min ());
  EXPECT_EQ (li::saturating_sub (std::numeric_limits<int>::max (), -1),
             std::numeric_limits<int>::max ());
  EXPECT_EQ (li::saturating_mul (std::numeric_limits<int>::min (), -1),
             std::numeric_limits<int>::max ());
  EXPECT_EQ (li::saturating_mul (std::numeric_limits<int>::min (), 2),
             std::numeric_limits<int>::min ());
  EXPECT_EQ (li::saturating_mul (static_cast<unsigned char> (16),
                                 static_cast<unsigned char> (16)),
             static_cast<unsigned char> (255));
  EXPECT_EQ (li::saturating_div (std::numeric_limits<int>::min (), -1),
             std::numeric_limits<int>::max ());
  EXPECT_EQ (li::saturating_neg (std::numeric_limits<int>::min ()),
             std::numeric_limits<int>::max ());
  EXPECT_EQ (li::saturating_abs (std::numeric_limits<short>::min ()),
             std::numeric_limits<short>::max ());
  EXPECT_EQ (li::saturating_pow (-2, 31), std::numeric_limits<int>::min ());
  EXPECT_EQ (li::saturating_pow (-2, 33), std::numeric_limits<int>::min ());
  EXPECT_EQ (li::saturating_pow (-2, 34), std::numeric_limits<int>::max ());
  EXPECT_EQ (li::saturating_pow (3U, 40),
             std::numeric_limits<unsigned>::max ());
}
