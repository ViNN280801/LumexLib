/*
 * Copyright (c) 2026 Vladislav Semykin <vladislav.semykin@gmail.com>
 *
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to
 * deal in the Software without restriction, including without limitation the
 * rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
 * sell copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
 * IN THE SOFTWARE.
 */

#ifndef LUMEX_TESTS_CORE_MATH_INTEGER_TEST_TYPES_HPP
#define LUMEX_TESTS_CORE_MATH_INTEGER_TEST_TYPES_HPP

// What the test files of lumex/core/math/integer share: the typed-test lists
// of the type set, the limits of every type (from the standard library, and by
// hand for the 128-bit types, whose numeric_limits some libraries leave
// unspecialized), the edge values, the exact oracles (the compiler's
// __builtin_*_overflow, which does not share a formula with the library, and
// exact_int, an exact integer of four 64-bit limbs, where there are no
// builtins), the wide type of the reference tests, and a few printing helpers.

#include <climits>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/core/math/integer/LumexIntegerArithmetic.hpp"

namespace lumex_math_integer_test
{
namespace li = ::lumex::core::math::integer;

/// Every signed type of the set, the 128-bit one included.
using signed_types = ::testing::Types<signed char, short, int, long, long long
#if LUMEX_HAS_INT128
                                      ,
                                      li::int128
#endif
                                      >;

/// Every unsigned type of the set.
using unsigned_types
    = ::testing::Types<unsigned char, unsigned short, unsigned int,
                       unsigned long, unsigned long long
#if LUMEX_HAS_INT128
                       ,
                       li::uint128
#endif
                       >;

/// The whole set.
using all_types = ::testing::Types<signed char, short, int, long, long long,
                                   unsigned char, unsigned short, unsigned int,
                                   unsigned long, unsigned long long
#if LUMEX_HAS_INT128
                                   ,
                                   li::int128, li::uint128
#endif
                                   >;

/// Calls `visitor.template operator()<T> ()` for every type of a
/// `::testing::Types<...>` list (C++11: a functor class with a template call
/// operator, not a generic lambda).
template <typename List> struct for_each_type;

template <> struct for_each_type<::testing::Types<>>
{
  template <typename Visitor>
  static void
  run (Visitor &)
  {
  }
};

template <typename Head, typename... Tail>
struct for_each_type<::testing::Types<Head, Tail...>>
{
  template <typename Visitor>
  static void
  run (Visitor &visitor)
  {
    visitor.template operator()<Head> ();
    for_each_type<::testing::Types<Tail...>>::run (visitor);
  }
};

// ---- limits
// -----------------------------------------------------------------

/// The limits of `T` (cv-free, in the set): the standard ones, by hand for the
/// 128-bit types.
template <typename T> struct bounds
{
  static T
  lo ()
  {
    return (std::numeric_limits<T>::min) ();
  }
  static T
  hi ()
  {
    return (std::numeric_limits<T>::max) ();
  }
  static bool
  is_signed ()
  {
    return std::numeric_limits<T>::is_signed;
  }
  /// The width in bits (the digits of the unsigned twin).
  static int
  bits ()
  {
    return static_cast<int> (sizeof (T) * CHAR_BIT);
  }
};

#if LUMEX_HAS_INT128
template <> struct bounds<li::uint128>
{
  static li::uint128
  lo ()
  {
    return 0;
  }
  static li::uint128
  hi ()
  {
    return ~static_cast<li::uint128> (0);
  }
  static bool
  is_signed ()
  {
    return false;
  }
  static int
  bits ()
  {
    return 128;
  }
};

template <> struct bounds<li::int128>
{
  static li::int128
  hi ()
  {
    return static_cast<li::int128> (bounds<li::uint128>::hi () >> 1);
  }
  static li::int128
  lo ()
  {
    return -hi () - 1;
  }
  static bool
  is_signed ()
  {
    return true;
  }
  static int
  bits ()
  {
    return 128;
  }
};
#endif

/// The unsigned and signed types of the width of `T` (the 128-bit ones by
/// hand: `std::make_unsigned` does not take `__int128` in strict mode).
template <typename T> struct unsigned_of : std::make_unsigned<T>
{
};
template <typename T> struct signed_of : std::make_signed<T>
{
};
#if LUMEX_HAS_INT128
template <> struct unsigned_of<li::int128>
{
  using type = li::uint128;
};
template <> struct unsigned_of<li::uint128>
{
  using type = li::uint128;
};
template <> struct signed_of<li::int128>
{
  using type = li::int128;
};
template <> struct signed_of<li::uint128>
{
  using type = li::int128;
};
#endif

// ---- printing -------------------------------------------------------------

/// A decimal text of any value of the set (gtest cannot print `__int128`).
template <typename T>
std::string
text (T value)
{
  using U = typename unsigned_of<T>::type;
  bool const negative = bounds<T>::is_signed () && value < static_cast<T> (0);
  U magnitude
      = negative ? static_cast<U> (static_cast<U> (0) - static_cast<U> (value))
                 : static_cast<U> (value);
  std::string digits;
  do
    {
      digits.insert (
          digits.begin (),
          static_cast<char> ('0' + static_cast<int> (magnitude % 10)));
      magnitude = static_cast<U> (magnitude / 10);
    }
  while (magnitude != 0);
  return negative ? "-" + digits : digits;
}

// ---- the exact reference
// ----------------------------------------------------

/// An exact signed integer for the reference: a sign and a magnitude of 256
/// bits in four 64-bit limbs, the least significant first. It holds every
/// value of the set and every sum, difference and product of two of them, and
/// needs nothing beyond the standard types: it is the reference where the
/// compiler has neither the overflow builtins nor `__int128` (cl.exe). The
/// products are schoolbook, 64 x 64 to 128 bits from 32-bit halves. Zero is
/// never negative.
class exact_int
{
public:
  static int const limbs = 4;

  exact_int () : negative_ (false), limb_ () {}

  /// The value of any type of the set (implicit, so that `w == 0` reads as in
  /// the wide type).
  template <typename T,
            typename = typename std::enable_if<
                li::traits::is_signed_or_unsigned_integer<T>::value>::type>
  exact_int (T value) : negative_ (false), limb_ ()
  {
    using U = typename unsigned_of<T>::type;
    negative_ = bounds<T>::is_signed () && value < static_cast<T> (0);
    U magnitude
        = negative_
              ? static_cast<U> (static_cast<U> (0) - static_cast<U> (value))
              : static_cast<U> (value);
    for (int i = 0; i < limbs && magnitude != 0; ++i)
      {
        limb_[i] = static_cast<std::uint64_t> (magnitude);
        magnitude = down_64 (magnitude, wider_than_64<U> ());
      }
  }

  /// 2^n, `n` below 256.
  static exact_int
  power_of_two (int n)
  {
    exact_int r;
    r.limb_[n / 64] = static_cast<std::uint64_t> (1) << (n % 64);
    return r;
  }

  /// Whether the value is representable as `R`: the sign and the magnitude are
  /// compared with the limits of `R`, nothing is cast.
  template <typename R>
  bool
  fits () const
  {
    return !(*this < exact_int (bounds<R>::lo ()))
           && !(exact_int (bounds<R>::hi ()) < *this);
  }

  /// The value modulo 2^bits of `R` as an `R` (two's complement for a signed
  /// `R`), what an overflowing builtin stores.
  template <typename R>
  R
  wrap () const
  {
    using U = typename unsigned_of<R>::type;
    U m = 0;
    for (int i = limbs - 1; i >= 0; --i)
      m = static_cast<U> (up_64 (m, wider_than_64<U> ())
                          | static_cast<U> (limb_[i]));
    if (negative_)
      m = static_cast<U> (static_cast<U> (0) - m);
    return static_cast<R> (m);
  }

  template <typename R,
            typename = typename std::enable_if<
                li::traits::is_signed_or_unsigned_integer<R>::value>::type>
  explicit
  operator R () const
  {
    return wrap<R> ();
  }

  friend exact_int
  operator- (exact_int a)
  {
    if (!a.is_zero ())
      a.negative_ = !a.negative_;
    return a;
  }

  friend exact_int
  operator+ (exact_int const &a, exact_int const &b)
  {
    exact_int r;
    if (a.negative_ == b.negative_)
      {
        add_magnitude (a.limb_, b.limb_, r.limb_);
        r.negative_ = a.negative_;
      }
    else if (compare_magnitude (a.limb_, b.limb_) >= 0)
      {
        sub_magnitude (a.limb_, b.limb_, r.limb_);
        r.negative_ = a.negative_;
      }
    else
      {
        sub_magnitude (b.limb_, a.limb_, r.limb_);
        r.negative_ = b.negative_;
      }
    r.normalize ();
    return r;
  }

  friend exact_int
  operator- (exact_int const &a, exact_int const &b)
  {
    return a + (-b);
  }

  friend exact_int
  operator* (exact_int const &a, exact_int const &b)
  {
    exact_int r;
    for (int i = 0; i < limbs; ++i)
      {
        std::uint64_t carry = 0;
        for (int j = 0; i + j < limbs; ++j)
          {
            std::uint64_t high = 0;
            std::uint64_t low = 0;
            mul_64 (a.limb_[i], b.limb_[j], high, low);
            std::uint64_t const sum = r.limb_[i + j] + low;
            std::uint64_t const total = sum + carry;
            carry = high + static_cast<std::uint64_t> (sum < low)
                    + static_cast<std::uint64_t> (total < carry);
            r.limb_[i + j] = total;
          }
      }
    r.negative_ = a.negative_ != b.negative_;
    r.normalize ();
    return r;
  }

  /// The quotient truncated toward zero, as `/` of the built-in types.
  friend exact_int
  operator/ (exact_int const &a, exact_int const &b)
  {
    exact_int q;
    exact_int r;
    divide (a.limb_, b.limb_, q.limb_, r.limb_);
    q.negative_ = a.negative_ != b.negative_;
    q.normalize ();
    return q;
  }

  /// The remainder with the sign of `a`, as `%` of the built-in types.
  friend exact_int
  operator% (exact_int const &a, exact_int const &b)
  {
    exact_int q;
    exact_int r;
    divide (a.limb_, b.limb_, q.limb_, r.limb_);
    r.negative_ = a.negative_;
    r.normalize ();
    return r;
  }

  friend bool
  operator< (exact_int const &a, exact_int const &b)
  {
    if (a.negative_ != b.negative_)
      return a.negative_;
    int const m = compare_magnitude (a.limb_, b.limb_);
    return a.negative_ ? m > 0 : m < 0;
  }
  friend bool
  operator> (exact_int const &a, exact_int const &b)
  {
    return b < a;
  }
  friend bool
  operator<= (exact_int const &a, exact_int const &b)
  {
    return !(b < a);
  }
  friend bool
  operator>= (exact_int const &a, exact_int const &b)
  {
    return !(a < b);
  }
  friend bool
  operator== (exact_int const &a, exact_int const &b)
  {
    return a.negative_ == b.negative_
           && compare_magnitude (a.limb_, b.limb_) == 0;
  }
  friend bool
  operator!= (exact_int const &a, exact_int const &b)
  {
    return !(a == b);
  }

  exact_int &
  operator+= (exact_int const &b)
  {
    return *this = *this + b;
  }
  exact_int &
  operator-= (exact_int const &b)
  {
    return *this = *this - b;
  }
  exact_int &
  operator*= (exact_int const &b)
  {
    return *this = *this * b;
  }
  exact_int &
  operator/= (exact_int const &b)
  {
    return *this = *this / b;
  }
  exact_int &
  operator-- ()
  {
    return *this = *this - exact_int (1);
  }

private:
  using magnitude = std::uint64_t[limbs];

  template <typename U>
  using wider_than_64 = std::integral_constant<bool, (sizeof (U) > 8)>;

  template <typename U>
  static U
  down_64 (U, std::false_type)
  {
    return 0;
  }
  template <typename U>
  static U
  down_64 (U m, std::true_type)
  {
    return static_cast<U> (m >> 64);
  }
  template <typename U>
  static U
  up_64 (U, std::false_type)
  {
    return 0;
  }
  template <typename U>
  static U
  up_64 (U m, std::true_type)
  {
    return static_cast<U> (m << 64);
  }

  bool
  is_zero () const
  {
    for (int i = 0; i < limbs; ++i)
      if (limb_[i] != 0)
        return false;
    return true;
  }

  void
  normalize ()
  {
    if (is_zero ())
      negative_ = false;
  }

  /// `a * b` as 128 bits in two 64-bit halves, from four 32 x 32 products.
  static void
  mul_64 (std::uint64_t a, std::uint64_t b, std::uint64_t &high,
          std::uint64_t &low)
  {
    std::uint64_t const half = 0xFFFFFFFFULL;
    std::uint64_t const p00 = (a & half) * (b & half);
    std::uint64_t const p01 = (a & half) * (b >> 32);
    std::uint64_t const p10 = (a >> 32) * (b & half);
    std::uint64_t const p11 = (a >> 32) * (b >> 32);
    std::uint64_t const middle = (p00 >> 32) + (p01 & half) + (p10 & half);
    low = (p00 & half) | (middle << 32);
    high = p11 + (p01 >> 32) + (p10 >> 32) + (middle >> 32);
  }

  static int
  compare_magnitude (magnitude const &a, magnitude const &b)
  {
    for (int i = limbs - 1; i >= 0; --i)
      if (a[i] != b[i])
        return a[i] < b[i] ? -1 : 1;
    return 0;
  }

  static void
  add_magnitude (magnitude const &a, magnitude const &b, magnitude &r)
  {
    std::uint64_t carry = 0;
    for (int i = 0; i < limbs; ++i)
      {
        std::uint64_t const sum = a[i] + b[i];
        std::uint64_t const total = sum + carry;
        carry = static_cast<std::uint64_t> (sum < a[i])
                + static_cast<std::uint64_t> (total < sum);
        r[i] = total;
      }
  }

  /// `a - b` for `a >= b`.
  static void
  sub_magnitude (magnitude const &a, magnitude const &b, magnitude &r)
  {
    std::uint64_t borrow = 0;
    for (int i = 0; i < limbs; ++i)
      {
        std::uint64_t const difference = a[i] - b[i];
        std::uint64_t const total = difference - borrow;
        borrow = static_cast<std::uint64_t> (a[i] < b[i])
                 + static_cast<std::uint64_t> (difference < borrow);
        r[i] = total;
      }
  }

  /// `a / b` and `a % b` of the magnitudes (`b` not zero): the built-in
  /// division when both fit 64 bits, else bit by bit.
  static void
  divide (magnitude const &a, magnitude const &b, magnitude &q, magnitude &r)
  {
    for (int i = 0; i < limbs; ++i)
      q[i] = r[i] = 0;
    bool narrow = true;
    for (int i = 1; i < limbs; ++i)
      narrow = narrow && a[i] == 0 && b[i] == 0;
    if (narrow)
      {
        q[0] = a[0] / b[0];
        r[0] = a[0] % b[0];
        return;
      }
    int top = limbs - 1;
    while (top > 0 && a[top] == 0)
      --top;
    for (int bit = top * 64 + 63; bit >= 0; --bit)
      {
        for (int i = limbs - 1; i > 0; --i)
          r[i] = (r[i] << 1) | (r[i - 1] >> 63);
        r[0] = (r[0] << 1) | ((a[bit / 64] >> (bit % 64)) & 1U);
        if (compare_magnitude (r, b) >= 0)
          {
            magnitude rest;
            sub_magnitude (r, b, rest);
            for (int i = 0; i < limbs; ++i)
              r[i] = rest[i];
            q[bit / 64] |= static_cast<std::uint64_t> (1) << (bit % 64);
          }
      }
  }

  bool negative_;
  magnitude limb_;
};

template <typename T> struct oracle_result
{
  bool ok;
  T value;
};

/// The exact `a + b`, `a - b` and `a * b` into `R` for operands of any types
/// of the set: whether the result fits, and the result modulo 2^bits of `R`
/// (what the builtins store on overflow).
template <typename R>
oracle_result<R>
exact_result (exact_int const &value)
{
  return oracle_result<R>{ value.fits<R> (), value.wrap<R> () };
}
template <typename R, typename A, typename B>
oracle_result<R>
exact_add (A a, B b)
{
  return exact_result<R> (exact_int (a) + exact_int (b));
}
template <typename R, typename A, typename B>
oracle_result<R>
exact_sub (A a, B b)
{
  return exact_result<R> (exact_int (a) - exact_int (b));
}
template <typename R, typename A, typename B>
oracle_result<R>
exact_mul (A a, B b)
{
  return exact_result<R> (exact_int (a) * exact_int (b));
}

/// Whether `value` (any type of the set) is representable as `R`, by sign and
/// magnitude.
template <typename R, typename S>
bool
exact_fits_in (S value)
{
  return exact_int (value).fits<R> ();
}

// ---- the oracle -----------------------------------------------------------

/// @def LUMEX_TEST_INTEGER_BUILTIN_ORACLE
/// 1 when the reference of the tests is the compiler's
/// `__builtin_*_overflow`, exact for every pair of types of the set and
/// sharing no formula with the library; 0 when it is `exact_int`. Chosen by
/// the compiler, never by the library's own dispatch macro, so the portable
/// back end is checked against the builtins as well. A build may predefine it
/// to 0 to run every test on the exact reference (the suite variant
/// portable_no_int128 does).
#ifndef LUMEX_TEST_INTEGER_BUILTIN_ORACLE
#if defined(__GNUC__) || defined(__clang__)
#define LUMEX_TEST_INTEGER_BUILTIN_ORACLE 1
#else
#define LUMEX_TEST_INTEGER_BUILTIN_ORACLE 0
#endif
#elif LUMEX_TEST_INTEGER_BUILTIN_ORACLE                                       \
    && !(defined(__GNUC__) || defined(__clang__))
#error "LUMEX_TEST_INTEGER_BUILTIN_ORACLE needs __builtin_add_overflow"
#endif

/// Exact `a + b`, `a - b`, `a * b` into `R` for operands of any types of the
/// set, and whether a value of the set fits `R`.
#if LUMEX_TEST_INTEGER_BUILTIN_ORACLE
template <typename R, typename A, typename B>
oracle_result<R>
ref_add (A a, B b)
{
  R r = 0;
  bool const overflow = __builtin_add_overflow (a, b, &r);
  return oracle_result<R>{ !overflow, r };
}
template <typename R, typename A, typename B>
oracle_result<R>
ref_sub (A a, B b)
{
  R r = 0;
  bool const overflow = __builtin_sub_overflow (a, b, &r);
  return oracle_result<R>{ !overflow, r };
}
template <typename R, typename A, typename B>
oracle_result<R>
ref_mul (A a, B b)
{
  R r = 0;
  bool const overflow = __builtin_mul_overflow (a, b, &r);
  return oracle_result<R>{ !overflow, r };
}
template <typename R, typename S>
bool
fits_in (S value)
{
  return ref_add<R> (value, static_cast<S> (0)).ok;
}
#else
template <typename R, typename A, typename B>
oracle_result<R>
ref_add (A a, B b)
{
  return exact_add<R> (a, b);
}
template <typename R, typename A, typename B>
oracle_result<R>
ref_sub (A a, B b)
{
  return exact_sub<R> (a, b);
}
template <typename R, typename A, typename B>
oracle_result<R>
ref_mul (A a, B b)
{
  return exact_mul<R> (a, b);
}
template <typename R, typename S>
bool
fits_in (S value)
{
  return exact_fits_in<R> (value);
}
#endif

// ---- the wide type of the reference tests
// -----------------------------------

/// A signed type that holds every value of the 8-bit to 64-bit types and
/// every sum, difference and product of two of them: `__int128` with the
/// builtin oracle (a product that does not fit it is caught by
/// `__builtin_mul_overflow`, see `wide_mul`), `exact_int` otherwise.
#if LUMEX_TEST_INTEGER_BUILTIN_ORACLE && LUMEX_HAS_INT128
using wide_type = li::int128;

/// `a * b`; false when it does not fit the wide type (then it is far outside
/// every type up to 64 bits).
inline bool
wide_mul (li::int128 a, li::int128 b, li::int128 &r)
{
  return !__builtin_mul_overflow (a, b, &r);
}

/// 2^n, `n` below 127.
inline li::int128
wide_power_of_two (int n)
{
  return static_cast<li::int128> (1) << n;
}
#else
using wide_type = exact_int;

/// `a * b`, always exact.
inline bool
wide_mul (exact_int const &a, exact_int const &b, exact_int &r)
{
  r = a * b;
  return true;
}

/// 2^n, `n` below 256.
inline exact_int
wide_power_of_two (int n)
{
  return exact_int::power_of_two (n);
}
#endif

// ---- edge values
// ------------------------------------------------------------

/// The values around which the functions change their answer: the limits and
/// their neighbours, `-1`, `0`, `1`, `2`, the powers of two and their
/// neighbours, a few round numbers and the middle of the range. Sorted, no
/// duplicates.
template <typename T>
std::vector<T>
edge_values ()
{
  using U = typename unsigned_of<T>::type;
  std::vector<T> values;
  T const lo = bounds<T>::lo ();
  T const hi = bounds<T>::hi ();
  for (int d = 0; d < 4; ++d)
    {
      values.push_back (static_cast<T> (
          static_cast<U> (static_cast<U> (lo) + static_cast<U> (d))));
      values.push_back (static_cast<T> (
          static_cast<U> (static_cast<U> (hi) - static_cast<U> (d))));
    }
  for (int d = 0; d <= 12; ++d)
    values.push_back (static_cast<T> (d));
  if (bounds<T>::is_signed ())
    for (int d = 1; d <= 12; ++d)
      values.push_back (static_cast<T> (-d));
  values.push_back (static_cast<T> (hi / 2));
  values.push_back (static_cast<T> (hi / 2 + 1));
  values.push_back (static_cast<T> (hi / 2 - 1));
  values.push_back (static_cast<T> (lo / 2));
  values.push_back (static_cast<T> (lo / 2 + 1));
  values.push_back (static_cast<T> (lo / 2 - 1));
  for (int k = 0; k < bounds<T>::bits (); ++k)
    {
      U const power = static_cast<U> (static_cast<U> (1) << k);
      values.push_back (static_cast<T> (power));
      values.push_back (static_cast<T> (static_cast<U> (power - 1)));
      values.push_back (static_cast<T> (static_cast<U> (power + 1)));
      values.push_back (
          static_cast<T> (static_cast<U> (static_cast<U> (0) - power)));
    }
  int const round_numbers[]
      = { 99, 100, 101, 999, 1000, 1001, 10000, 46340, 46341, 65535, 65536 };
  for (int d : round_numbers)
    if (fits_in<T> (d))
      {
        values.push_back (static_cast<T> (d));
        if (bounds<T>::is_signed ())
          values.push_back (static_cast<T> (-d));
      }
  for (std::size_t i = 1; i < values.size (); ++i)
    for (std::size_t j = i; j > 0 && values[j] < values[j - 1]; --j)
      std::swap (values[j], values[j - 1]);
  std::vector<T> unique;
  for (T v : values)
    if (unique.empty () || unique.back () != v)
      unique.push_back (v);
  return unique;
}

/// The values of the boundary table: `MIN`, `MIN + 1`, `-1` (signed only),
/// `0`, `1`, `MAX - 1`, `MAX`.
template <typename T>
std::vector<T>
table_values ()
{
  std::vector<T> values;
  T const lo = bounds<T>::lo ();
  T const hi = bounds<T>::hi ();
  values.push_back (lo);
  values.push_back (static_cast<T> (lo + 1));
  if (bounds<T>::is_signed ())
    values.push_back (static_cast<T> (-1));
  values.push_back (static_cast<T> (0));
  values.push_back (static_cast<T> (1));
  values.push_back (static_cast<T> (hi - 1));
  values.push_back (hi);
  return values;
}

// ---- counting checks
// --------------------------------------------------------

/// Counts the failed checks of a test and reports the first few: a table of
/// millions of pairs must not print millions of lines when a function is
/// wrong. `expect_clean ()` ends the test.
class tally
{
public:
  /// A check of a result of the type `T`: `got` against `want`, empty when
  /// `want_ok` is false.
  template <typename T, typename A, typename B>
  void
  opt (char const *what, A a, B b, li::optional<T> const &got, bool want_ok,
       T want)
  {
    ++checks_;
    bool const good
        = got.has_value () == want_ok && (!want_ok || *got == want);
    if (!good)
      fail (what, text (a), text (b),
            got.has_value () ? text (*got) : std::string ("empty"),
            want_ok ? text (want) : std::string ("empty"));
  }

  /// A check of a value of the type `T`.
  template <typename T, typename A, typename B>
  void
  value (char const *what, A a, B b, T got, T want)
  {
    ++checks_;
    if (got != want)
      fail (what, text (a), text (b), text (got), text (want));
  }

  /// A check of a condition.
  template <typename A, typename B>
  void
  cond (char const *what, A a, B b, bool good)
  {
    ++checks_;
    if (!good)
      fail (what, text (a), text (b), "false", "true");
  }

  void
  expect_clean () const
  {
    EXPECT_EQ (failures_, 0)
        << failures_ << " of " << checks_ << " checks failed";
    EXPECT_GT (checks_, 0);
  }

  long
  checks () const
  {
    return checks_;
  }

private:
  void
  fail (char const *what, std::string const &a, std::string const &b,
        std::string const &got, std::string const &want)
  {
    if (++failures_ <= 10)
      ADD_FAILURE () << what << " (" << a << ", " << b << "): got " << got
                     << ", want " << want;
  }

  long checks_ = 0;
  long failures_ = 0;
};
} // namespace lumex_math_integer_test

#endif // !LUMEX_TESTS_CORE_MATH_INTEGER_TEST_TYPES_HPP
