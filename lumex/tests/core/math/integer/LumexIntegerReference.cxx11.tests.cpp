// lumex/tests/core/math/integer/LumexIntegerReference.cxx11.tests.cpp
//
// Both back ends of checked addition, subtraction and multiplication
// (detail::portable everywhere, detail::builtin where the compiler has the
// builtins) and the public functions against an exact reference in a wider
// type: every pair of the 8-bit types, every value of the 16-bit types against
// an edge list, and, where the compiler has a 128-bit type, edge pairs and
// seeded random pairs of the 32-bit and 64-bit types. The reference does its
// arithmetic in `__int128` (`long long` without it, then for the types up to
// 16 bits), so it shares no formula with the library. Each suite runs in well
// under a second in Release.
#include <cstdint>
#include <limits>
#include <random>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/core/math/integer/LumexIntegerArithmetic.hpp"
#include "lumex/core/utility/attr/LumexAttributes.hpp"

#include "LumexIntegerTestTypes.hpp"

using namespace lumex_math_integer_test;

namespace
{
using W = wide_type;

template <typename T>
bool
fits (W v)
{
  return v >= static_cast<W> (bounds<T>::lo ())
         && v <= static_cast<W> (bounds<T>::hi ());
}

/// `v` modulo 2^bits as a `T` (two's complement for a signed `T`).
template <typename T>
T
wrap (W v)
{
  W const modulus = wide_power_of_two (bounds<T>::bits ());
  W r = ((v % modulus) + modulus) % modulus;
  if (bounds<T>::is_signed () && r >= modulus / 2)
    r -= modulus;
  return static_cast<T> (r);
}

/// `floor (sqrt (a))` by bisection (`a` below 2^66).
W
ref_isqrt (W a)
{
  W low = 0;
  W high = wide_power_of_two (33);
  while (low < high)
    {
      W const mid = (low + high + 1) / 2;
      if (mid * mid <= a)
        low = mid;
      else
        high = mid - 1;
    }
  return low;
}

/// `a * 2^n` modulo `modulus`, by doubling (no shift of a negative value).
W
ref_shl (W a, int n, W modulus)
{
  W v = a;
  for (int i = 0; i < n; ++i)
    v = (v * 2) % modulus;
  return v;
}

W
floor_div (W a, W b)
{
  W q = a / b;
  if ((a % b != 0) && ((a < 0) != (b < 0)))
    --q;
  return q;
}

template <typename T>
void
expect_all (tally &t, char const *what, T a, T b, li::optional<T> const &api,
            li::optional<T> const &portable, bool ok, T value)
{
  t.opt<T> (what, a, b, api, ok, value);
  t.opt<T> (what, a, b, portable, ok, value);
}

/// One pair on the three binary operations, both back ends and the public
/// functions.
template <typename T>
void
check_basic (tally &t, T a, T b)
{
  W const A = static_cast<W> (a);
  W const B = static_cast<W> (b);
  W r = A + B;
  expect_all<T> (t, "add", a, b, li::checked_add (a, b),
                 li::detail::portable::add (a, b), fits<T> (r),
                 static_cast<T> (r));
#if LUMEX_MATH_INTEGER_HAS_BUILTIN_OVERFLOW
  t.opt<T> ("builtin add", a, b, li::detail::builtin::add (a, b), fits<T> (r),
            static_cast<T> (r));
#endif
  r = A - B;
  expect_all<T> (t, "sub", a, b, li::checked_sub (a, b),
                 li::detail::portable::sub (a, b), fits<T> (r),
                 static_cast<T> (r));
#if LUMEX_MATH_INTEGER_HAS_BUILTIN_OVERFLOW
  t.opt<T> ("builtin sub", a, b, li::detail::builtin::sub (a, b), fits<T> (r),
            static_cast<T> (r));
#endif
  bool const exact = wide_mul (A, B, r);
  bool const ok = exact && fits<T> (r);
  expect_all<T> (t, "mul", a, b, li::checked_mul (a, b),
                 li::detail::portable::mul (a, b), ok, static_cast<T> (r));
#if LUMEX_MATH_INTEGER_HAS_BUILTIN_OVERFLOW
  t.opt<T> ("builtin mul", a, b, li::detail::builtin::mul (a, b), ok,
            static_cast<T> (r));
#endif
}

/// The division family and the other binary functions of one pair.
template <typename T>
void
check_division (tally &t, T a, T b)
{
  W const A = static_cast<W> (a);
  W const B = static_cast<W> (b);
  bool const minus_one
      = bounds<T>::is_signed () && a == bounds<T>::lo () && B == -1;
  if (B == 0)
    {
      t.opt<T> ("div by zero", a, b, li::checked_div (a, b), false, a);
      t.opt<T> ("rem by zero", a, b, li::checked_rem (a, b), false, a);
      t.opt<T> ("div_euclid by zero", a, b, li::checked_div_euclid (a, b),
                false, a);
      t.opt<T> ("rem_euclid by zero", a, b, li::checked_rem_euclid (a, b),
                false, a);
      return;
    }
  W const q = A / B;
  t.opt<T> ("div", a, b, li::checked_div (a, b), fits<T> (q),
            static_cast<T> (q));
  t.opt<T> ("rem", a, b, li::checked_rem (a, b), !minus_one,
            static_cast<T> (A % B));
  W const absolute = B < 0 ? -B : B;
  W const re = ((A % absolute) + absolute) % absolute;
  W const qe = (A - re) / B;
  t.opt<T> ("div_euclid", a, b, li::checked_div_euclid (a, b),
            fits<T> (qe) && !minus_one, static_cast<T> (qe));
  t.opt<T> ("rem_euclid", a, b, li::checked_rem_euclid (a, b), !minus_one,
            static_cast<T> (re));
}

template <typename T>
void
check_log_and_multiple (tally &t, T a, T base)
{
  W const A = static_cast<W> (a);
  W const B = static_cast<W> (base);
  bool const defined = A > 0 && B >= 2;
  std::uint32_t k = 0;
  if (defined)
    for (W p = A; p >= B; p /= B)
      ++k;
  t.opt<std::uint32_t> ("ilog", a, base, li::checked_ilog (a, base), defined,
                        k);
}

// check_unary and check_signed_unary are not inlined
// (LUMEX_ATTRIBUTE_NOINLINE) to work around a compiler fault, not a fault of
// the library.
//
// What goes wrong: GCC 13 (seen on 13.2.0) at -O2 with -fsanitize=address
// returns the lowest value from checked_abs of a negative signed char or short
// (abs (-127) gives -128) when the helper is inlined into the large test body
// below; the same symptom was seen once at plain -O2 in this suite.
//
// Why the library is not at fault: a standalone loop over every value of the
// type passes, and so do GCC 8.3, Clang 23, -O1, -O3, -Os and -fno-tree-vrp
// (which points at value range propagation).
//
// noinline only works around the compiler here: GCC 14 fixed the miscompile,
// so it can be removed once GCC 13 is no longer supported.
template <typename T>
LUMEX_ATTRIBUTE_NOINLINE void
check_unary (tally &t, T a)
{
  W const A = static_cast<W> (a);
  bool const is_signed = bounds<T>::is_signed ();
  // neg, abs
  t.opt<T> ("neg", a, a, li::checked_neg (a),
            is_signed ? fits<T> (-A) : A == 0, static_cast<T> (-A));
  // ilog2, ilog10, next_power_of_two, isqrt
  std::uint32_t log2 = 0;
  std::uint32_t log10 = 0;
  for (W p = A; p >= 2; p /= 2)
    ++log2;
  for (W p = A; p >= 10; p /= 10)
    ++log10;
  t.opt<std::uint32_t> ("ilog2", a, a, li::checked_ilog2 (a), A > 0, log2);
  t.opt<std::uint32_t> ("ilog10", a, a, li::checked_ilog10 (a), A > 0, log10);
  // shifts
  int const bits = bounds<T>::bits ();
  for (int n = -1; n <= bits + 1; ++n)
    {
      bool const ok = n >= 0 && n < bits;
      t.opt<T> ("shl", a, n, li::checked_shl (a, n), ok,
                ok ? wrap<T> (ref_shl (A, n, wide_power_of_two (bits)))
                   : static_cast<T> (0));
      t.opt<T> ("shr", a, n, li::checked_shr (a, n), ok,
                ok ? static_cast<T> (floor_div (A, wide_power_of_two (n)))
                   : static_cast<T> (0));
    }
  // pow
  W power = 1;
  bool power_ok = true;
  for (int e = 0; e <= 70; ++e)
    {
      if (e > 0 && power_ok)
        {
          power_ok = wide_mul (power, A, power) && fits<T> (power);
        }
      t.opt<T> ("pow", a, e, li::checked_pow (a, e), power_ok,
                power_ok ? static_cast<T> (power) : static_cast<T> (0));
      if (!power_ok && (A > 1 || A < -1))
        break;
    }
}

template <typename T>
LUMEX_ATTRIBUTE_NOINLINE void
check_signed_unary (tally &t, T a)
{
  W const A = static_cast<W> (a);
  t.opt<T> ("abs", a, a, li::checked_abs (a), a != bounds<T>::lo (),
            static_cast<T> (A < 0 ? -A : A));
  t.opt<T> ("isqrt", a, a, li::checked_isqrt (a), A >= 0,
            static_cast<T> (A >= 0 ? ref_isqrt (A) : 0));
  t.opt<typename unsigned_of<T>::type> (
      "cast_unsigned", a, a, li::checked_cast_unsigned (a), A >= 0,
      static_cast<typename unsigned_of<T>::type> (A));
}

template <typename T>
void
check_unsigned_unary (tally &t, T a)
{
  using S = typename signed_of<T>::type;
  W const A = static_cast<W> (a);
  t.value<T> ("unsigned isqrt", a, a, li::isqrt (a),
              static_cast<T> (ref_isqrt (A)));
  W power = 1;
  while (power < A)
    power *= 2;
  t.opt<T> ("next_power_of_two", a, a, li::checked_next_power_of_two (a),
            fits<T> (power), static_cast<T> (power));
  t.opt<S> ("cast_signed", a, a, li::checked_cast_signed (a), fits<S> (A),
            static_cast<S> (A));
}

template <typename T>
void
check_unsigned_binary (tally &t, T a, T rhs)
{
  W const A = static_cast<W> (a);
  W const B = static_cast<W> (rhs);
  W const multiple = B == 0 ? 0 : ((A + B - 1) / B) * B;
  t.opt<T> ("next_multiple_of", a, rhs, li::checked_next_multiple_of (a, rhs),
            B != 0 && fits<T> (multiple), static_cast<T> (multiple));
}

/// Signed `a` with an unsigned `b`, and unsigned `a` with a signed `b`.
template <typename T>
void
check_mixed (tally &t, T a, T raw, std::true_type /* T is signed */)
{
  using U = typename unsigned_of<T>::type;
  U const b = static_cast<U> (raw);
  W const A = static_cast<W> (a);
  W const B = static_cast<W> (b);
  W r = A + B;
  t.opt<T> ("add_unsigned", a, b, li::checked_add_unsigned (a, b), fits<T> (r),
            static_cast<T> (r));
  t.opt<T> ("portable add_unsigned", a, b,
            li::detail::portable::add_unsigned (a, b), fits<T> (r),
            static_cast<T> (r));
#if LUMEX_MATH_INTEGER_HAS_BUILTIN_OVERFLOW
  t.opt<T> ("builtin add_unsigned", a, b,
            li::detail::builtin::add_unsigned (a, b), fits<T> (r),
            static_cast<T> (r));
#endif
  r = A - B;
  t.opt<T> ("sub_unsigned", a, b, li::checked_sub_unsigned (a, b), fits<T> (r),
            static_cast<T> (r));
  t.opt<T> ("portable sub_unsigned", a, b,
            li::detail::portable::sub_unsigned (a, b), fits<T> (r),
            static_cast<T> (r));
#if LUMEX_MATH_INTEGER_HAS_BUILTIN_OVERFLOW
  t.opt<T> ("builtin sub_unsigned", a, b,
            li::detail::builtin::sub_unsigned (a, b), fits<T> (r),
            static_cast<T> (r));
#endif
}

template <typename T>
void
check_mixed (tally &t, T a, T raw, std::false_type /* T is unsigned */)
{
  using S = typename signed_of<T>::type;
  S const b = static_cast<S> (raw);
  W const A = static_cast<W> (a);
  W const B = static_cast<W> (b);
  W const r = A + B;
  t.opt<T> ("add_signed", a, b, li::checked_add_signed (a, b), fits<T> (r),
            static_cast<T> (r));
  t.opt<T> ("portable add_signed", a, b,
            li::detail::portable::add_signed (a, b), fits<T> (r),
            static_cast<T> (r));
#if LUMEX_MATH_INTEGER_HAS_BUILTIN_OVERFLOW
  t.opt<T> ("builtin add_signed", a, b, li::detail::builtin::add_signed (a, b),
            fits<T> (r), static_cast<T> (r));
#endif
}

template <typename T>
void
check_signed_dispatch (tally &t, T a, std::true_type)
{
  check_signed_unary (t, a);
}
template <typename T>
void
check_signed_dispatch (tally &t, T a, std::false_type)
{
  check_unsigned_unary (t, a);
}

template <typename T>
void
check_binary_unsigned_only (tally &, T, T, std::true_type)
{
}
template <typename T>
void
check_binary_unsigned_only (tally &t, T a, T b, std::false_type)
{
  check_unsigned_binary (t, a, b);
}

/// Everything on one pair.
template <typename T>
void
check_pair (tally &t, T a, T b)
{
  check_basic (t, a, b);
  check_division (t, a, b);
  check_log_and_multiple (t, a, b);
  check_mixed (
      t, a, b,
      std::integral_constant<bool, std::numeric_limits<T>::is_signed> ());
  check_binary_unsigned_only (
      t, a, b,
      std::integral_constant<bool, std::numeric_limits<T>::is_signed> ());
}

template <typename T>
void
check_value (tally &t, T a)
{
  check_unary (t, a);
  check_signed_dispatch (
      t, a,
      std::integral_constant<bool, std::numeric_limits<T>::is_signed> ());
}
} // namespace

template <typename T>
class LumexIntegerReferenceEightBitTest : public ::testing::Test
{
};
using eight_bit_types = ::testing::Types<signed char, unsigned char>;
TYPED_TEST_SUITE (LumexIntegerReferenceEightBitTest, eight_bit_types);

TYPED_TEST (
    LumexIntegerReferenceEightBitTest,
    GivenEveryPair_WhenAnyFunction_ThenBothBackEndsAndTheApiAgreeWithTheWideReference)
{
  using T = TypeParam;
  tally t;
  int const lo = static_cast<int> (bounds<T>::lo ());
  int const hi = static_cast<int> (bounds<T>::hi ());
  for (int x = lo; x <= hi; ++x)
    {
      check_value (t, static_cast<T> (x));
      for (int y = lo; y <= hi; ++y)
        check_pair (t, static_cast<T> (x), static_cast<T> (y));
    }
  t.expect_clean ();
}

template <typename T>
class LumexIntegerReferenceSixteenBitTest : public ::testing::Test
{
};
using sixteen_bit_types = ::testing::Types<short, unsigned short>;
TYPED_TEST_SUITE (LumexIntegerReferenceSixteenBitTest, sixteen_bit_types);

TYPED_TEST (
    LumexIntegerReferenceSixteenBitTest,
    GivenEveryValueAndTheEdges_WhenAnyFunction_ThenTheBackEndsAndTheApiAgree)
{
  using T = TypeParam;
  tally t;
  std::vector<T> const edges = edge_values<T> ();
  int const lo = static_cast<int> (bounds<T>::lo ());
  int const hi = static_cast<int> (bounds<T>::hi ());
  for (int x = lo; x <= hi; ++x)
    {
      T const a = static_cast<T> (x);
      check_value (t, a);
      for (T e : edges)
        {
          check_pair (t, a, e);
          check_pair (t, e, a);
        }
    }
  t.expect_clean ();
}

template <typename T>
class LumexIntegerReferenceWideTest : public ::testing::Test
{
};
using wide_reference_types
    = ::testing::Types<int, unsigned int, long long, unsigned long long>;
TYPED_TEST_SUITE (LumexIntegerReferenceWideTest, wide_reference_types);

TYPED_TEST (
    LumexIntegerReferenceWideTest,
    GivenEdgePairsAndSeededRandomPairs_WhenAnyFunction_ThenTheBackEndsAndTheApiAgreeWith128BitReference)
{
  using T = TypeParam;
  tally t;
  std::vector<T> const edges = edge_values<T> ();
  for (T a : edges)
    {
      check_value (t, a);
      for (T b : edges)
        check_pair (t, a, b);
    }
  // Random pairs of every magnitude: the raw bits shifted down by a random
  // amount, so that small, middle and huge values all appear.
  std::mt19937_64 generator (20261207U);
  int const bits = bounds<T>::bits ();
  for (int i = 0; i < 60000; ++i)
    {
      unsigned long long const ra = generator ();
      unsigned long long const rb = generator ();
      int const sa
          = static_cast<int> (generator () % static_cast<unsigned> (bits));
      int const sb
          = static_cast<int> (generator () % static_cast<unsigned> (bits));
      T const a = static_cast<T> (ra >> (64 - bits + sa));
      T const b = static_cast<T> (rb >> (64 - bits + sb));
      check_pair (t, a, b);
    }
  t.expect_clean ();
}

// ---- the back end the build chose ------------------------------------------

/// The back end the build must have chosen: the builtins on GCC and Clang,
/// unless the suite variant predefined LUMEX_MATH_INTEGER_HAS_BUILTIN_OVERFLOW
/// to 0 (it then sets this to 0 as well).
#ifndef LUMEX_TEST_INTEGER_EXPECT_BUILTIN_BACKEND
#if defined(__GNUC__) || defined(__clang__)
#define LUMEX_TEST_INTEGER_EXPECT_BUILTIN_BACKEND 1
#else
#define LUMEX_TEST_INTEGER_EXPECT_BUILTIN_BACKEND 0
#endif
#endif

TEST (LumexIntegerDispatchTest,
      GivenTheBuild_WhenTheBackEndIsChosen_ThenItIsTheOneTheBuildAskedFor)
{
  static_assert (LUMEX_MATH_INTEGER_HAS_BUILTIN_OVERFLOW
                     == LUMEX_TEST_INTEGER_EXPECT_BUILTIN_BACKEND,
                 "LUMEX_MATH_INTEGER_HAS_BUILTIN_OVERFLOW predefined to 0 "
                 "must be kept");
  SUCCEED ();
}

// ---- the exact reference against the builtins
// -------------------------------

#if defined(__GNUC__) || defined(__clang__)
namespace
{
/// The values of `T` where a reference can go wrong: the limits and their
/// halves, 0, +-1, +-2, 3, and 2^k - 1, 2^k, 2^k + 1 at the widths of the set
/// and next to them.
template <typename T>
std::vector<T>
probe_values ()
{
  using U = typename unsigned_of<T>::type;
  T const lo = bounds<T>::lo ();
  T const hi = bounds<T>::hi ();
  std::vector<T> values;
  values.push_back (lo);
  values.push_back (static_cast<T> (lo + 1));
  values.push_back (static_cast<T> (lo / 2));
  values.push_back (static_cast<T> (0));
  values.push_back (static_cast<T> (1));
  values.push_back (static_cast<T> (2));
  values.push_back (static_cast<T> (3));
  values.push_back (static_cast<T> (hi / 2));
  values.push_back (static_cast<T> (hi / 2 + 1));
  values.push_back (static_cast<T> (hi - 1));
  values.push_back (hi);
  if (bounds<T>::is_signed ())
    {
      values.push_back (static_cast<T> (-1));
      values.push_back (static_cast<T> (-2));
    }
  int const widths[] = { 7, 8, 15, 16, 31, 32, 33, 63, 64, 65, 100, 127 };
  for (int k : widths)
    if (k < bounds<T>::bits ())
      {
        U const power = static_cast<U> (static_cast<U> (1) << k);
        values.push_back (static_cast<T> (power));
        values.push_back (static_cast<T> (static_cast<U> (power - 1)));
        values.push_back (static_cast<T> (static_cast<U> (power + 1)));
      }
  return values;
}

/// GCC 8 (seen on 8.3, -O0 and -O2) reports no overflow from
/// `__builtin_mul_overflow` of two signed operands whose product is negative
/// into a wider unsigned result (`-128 * 1` into `unsigned`); GCC 13 and
/// Clang are right, GCC 9 was not tried. The library never multiplies into
/// another type, so only this cross-check skips those products there.
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ < 10
#define LUMEX_TEST_INTEGER_MIXED_MUL_BUILTIN_IS_EXACT 0
#else
#define LUMEX_TEST_INTEGER_MIXED_MUL_BUILTIN_IS_EXACT 1
#endif

/// One pair `a`, `b` into every result type `R` of the set: the exact sum,
/// difference and product, and whether `a` fits, against the builtins.
template <typename A, typename B> struct exact_into_every_type
{
  tally &t;
  A a;
  B b;

  template <typename R>
  void
  operator() ()
  {
    R r = 0;
    bool overflow = __builtin_add_overflow (a, b, &r);
    oracle_result<R> e = exact_add<R> (a, b);
    t.cond ("exact add", a, b, e.ok == !overflow && e.value == r);
    overflow = __builtin_sub_overflow (a, b, &r);
    e = exact_sub<R> (a, b);
    t.cond ("exact sub", a, b, e.ok == !overflow && e.value == r);
    bool const builtin_is_exact
        = LUMEX_TEST_INTEGER_MIXED_MUL_BUILTIN_IS_EXACT
          || !(bounds<A>::is_signed () && bounds<B>::is_signed ()
               && !bounds<R>::is_signed ());
    if (builtin_is_exact)
      {
        overflow = __builtin_mul_overflow (a, b, &r);
        e = exact_mul<R> (a, b);
        t.cond ("exact mul", a, b, e.ok == !overflow && e.value == r);
      }
    overflow = __builtin_add_overflow (a, static_cast<A> (0), &r);
    t.cond ("exact fits_in", a, b, exact_fits_in<R> (a) == !overflow);
  }
};

template <typename A> struct exact_second_operand
{
  tally &t;

  template <typename B>
  void
  operator() ()
  {
    std::vector<A> const as = probe_values<A> ();
    std::vector<B> const bs = probe_values<B> ();
    for (A a : as)
      for (B b : bs)
        {
          exact_into_every_type<A, B> visitor = { t, a, b };
          for_each_type<all_types>::run (visitor);
        }
  }
};

struct exact_first_operand
{
  tally &t;

  template <typename A>
  void
  operator() ()
  {
    exact_second_operand<A> visitor = { t };
    for_each_type<all_types>::run (visitor);
  }
};
} // namespace

TEST (
    LumexIntegerExactReferenceTest,
    GivenProbePairsOfEveryTwoTypes_WhenAddSubMulIntoEveryType_ThenTheExactReferenceAgreesWithTheBuiltins)
{
  tally t;
  exact_first_operand visitor = { t };
  for_each_type<all_types>::run (visitor);
  t.expect_clean ();
}

#if LUMEX_HAS_INT128
TEST (
    LumexIntegerExactReferenceTest,
    GivenValuesOfUpTo127Bits_WhenDivideAndCompare_ThenTheExactReferenceAgreesWithInt128)
{
  tally t;
  std::vector<li::int128> values;
  unsigned long long const factors[]
      = { 1ULL, 3ULL, 1000003ULL, (1ULL << 40) + 1, 1ULL << 63 };
  for (long long x : probe_values<long long> ())
    for (unsigned long long f : factors)
      values.push_back (static_cast<li::int128> (x)
                        * static_cast<li::int128> (f));
  for (li::int128 x : probe_values<li::int128> ())
    values.push_back (x);
  li::int128 const lowest = bounds<li::int128>::lo ();
  for (li::int128 a : values)
    for (li::int128 b : values)
      {
        exact_int const A (a);
        exact_int const B (b);
        t.cond ("exact <", a, b, (A < B) == (a < b));
        t.cond ("exact ==", a, b, (A == B) == (a == b));
        t.cond ("exact <=", a, b, (A <= B) == (a <= b));
        if (b == 0 || (a == lowest && b == -1))
          continue;
        t.cond ("exact /", a, b, static_cast<li::int128> (A / B) == a / b);
        t.cond ("exact %", a, b, static_cast<li::int128> (A % B) == a % b);
      }
  for (int n = 0; n < 127; ++n)
    t.cond ("exact power_of_two", n, n,
            static_cast<li::int128> (exact_int::power_of_two (n))
                == (static_cast<li::int128> (1) << n));
  t.expect_clean ();
}

TEST (
    LumexIntegerExactReferenceTest,
    GivenProductsOfTwo128BitValues_WhenDividedByAFactor_ThenTheOtherFactorAndNoRemainderComeBack)
{
  tally t;
  std::vector<li::uint128> const values = probe_values<li::uint128> ();
  for (li::uint128 x : values)
    for (li::uint128 y : values)
      {
        if (x == 0 || y == 0)
          continue;
        exact_int const product = exact_int (x) * exact_int (y);
        exact_int const negative = exact_int (x) * -exact_int (y);
        t.cond ("exact product / y", x, y, product / exact_int (y) == x);
        t.cond ("exact product % y", x, y, product % exact_int (y) == 0);
        t.cond ("exact negative product", x, y,
                negative == -product && negative < 0
                    && -(negative / exact_int (x)) == y);
      }
  t.expect_clean ();
}
#endif
#endif
