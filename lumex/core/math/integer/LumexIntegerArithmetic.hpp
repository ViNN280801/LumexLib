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
/**
 * @file LumexIntegerArithmetic.hpp
 * @brief Checked and saturating integer arithmetic as in Rust: `checked_add`
 * and its family, mixed-signedness additions, shifts, integer logarithms,
 * roots and powers, casts between integer types and from floating point,
 * `checked_round`, and `saturating_*`.
 * @details Free function templates in `lumex::core::math::integer`, working
 * from C++11. Every `checked_*` function returns the library `optional`:
 * empty on overflow, on a zero divisor and on an argument outside the domain
 * (a negative count, a negative root, a logarithm of zero), the value
 * otherwise; none of them throws, so they work without exceptions and are the
 * non-throwing twin of `ops::checked_narrow_cast`. Both operands of a binary
 * function are deduced and must have the same type, as in Rust:
 * `checked_add (short_value, 1)` does not compile, `checked_add<short>
 * (short_value, 1)` does. The second operand of `checked_add_unsigned`,
 * `checked_sub_unsigned` and `checked_add_signed` is deduced with its own
 * type: of the other signedness, with value digits that fit the twin of the
 * first operand (never wider than it).
 *
 * The type set (see `traits::is_signed_or_unsigned_integer`) is the standard
 * signed and unsigned integer types, `std::int8_t` and `std::uint8_t`
 * included, and `int128` and `uint128` where `LUMEX_HAS_INT128`; a function
 * is not viable (no hard error) for any other type: `bool`, the character
 * types, the floating-point types and classes. Signed-only and unsigned-only
 * functions are not viable for the other half of the set.
 *
 * `constexpr`: every function is `constexpr` from C++14 (and `inline` before),
 * except `checked_cast` from a floating-point type and `checked_round`
 * (`std::trunc`, `std::round` and `std::isfinite` are not). On GCC, Clang and
 * clang-cl the addition, subtraction and multiplication use
 * `__builtin_*_overflow`; on cl.exe plain comparisons against the limits (see
 * `LumexIntegerDetail.hpp`).
 * @details The Rust names are kept (`checked_add_unsigned`, `isqrt`, ...); the
 * integer logarithm and the saturating functions carry the names of the final
 * C++26 library where it has them.
 */
#ifndef LUMEX_CORE_MATH_INTEGER_INTEGER_ARITHMETIC_HPP
#define LUMEX_CORE_MATH_INTEGER_INTEGER_ARITHMETIC_HPP

#include <cassert>
#include <cmath>
#include <cstdint>
#include <type_traits>

#include "lumex/core/math/integer/LumexIntegerDetail.hpp"
#include "lumex/core/optional/opt/LumexOptional.hpp"
#include "lumex/core/utility/attr/LumexAttributes.hpp"
#include "lumex/core/utility/macros/LumexKeywords.hpp"

namespace lumex
{
namespace core
{
namespace math
{
namespace integer
{
// ====================== 1. Basic arithmetic ====================== //

/**
 * @brief `a + b`, empty when the sum does not fit `T`.
 * @tparam T A type of the set.
 */
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("The sum is lost; an empty result reports an "
                           "overflow")
inline LUMEX_CONSTEXPR_CXX14 detail::if_integer<T, optional<T>> checked_add (
    T a, T b) LUMEX_NOEXCEPT
{
  return detail::backend::add (a, b);
}

/// @brief `a - b`, empty when the difference does not fit `T`.
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("The difference is lost; an empty result reports "
                           "an overflow")
inline LUMEX_CONSTEXPR_CXX14 detail::if_integer<T, optional<T>> checked_sub (
    T a, T b) LUMEX_NOEXCEPT
{
  return detail::backend::sub (a, b);
}

/// @brief `a * b`, empty when the product does not fit `T`.
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("The product is lost; an empty result reports an "
                           "overflow")
inline LUMEX_CONSTEXPR_CXX14 detail::if_integer<T, optional<T>> checked_mul (
    T a, T b) LUMEX_NOEXCEPT
{
  return detail::backend::mul (a, b);
}

namespace detail
{
/// @brief The cases in which `a / b` and `a % b` are refused: a zero divisor
/// and, for a signed type, `lowest / -1` (undefined in C++, and Rust refuses
/// `lowest % -1` as well although 0 fits).
template <typename T>
LUMEX_CONSTEXPR bool
division_fails (T a, T b, std::true_type) LUMEX_NOEXCEPT
{
  return b == static_cast<T> (0)
         || (a == limits<T>::lowest () && b == static_cast<T> (-1));
}

template <typename T>
LUMEX_CONSTEXPR bool
division_fails (T, T b, std::false_type) LUMEX_NOEXCEPT
{
  return b == static_cast<T> (0);
}

template <typename T>
LUMEX_CONSTEXPR bool
division_fails (T a, T b) LUMEX_NOEXCEPT
{
  return detail::division_fails (a, b, sign_tag<T> ());
}

/// @brief Euclidean quotient of a signed pair that passed `division_fails`:
/// the quotient of the truncating division, one less (`b > 0`) or one more
/// (`b < 0`) when the remainder is negative.
template <typename T>
LUMEX_CONSTEXPR_CXX14 T
euclid_quotient (T a, T b, std::true_type) LUMEX_NOEXCEPT
{
  T const quotient = static_cast<T> (a / b);
  if (static_cast<T> (a % b) < static_cast<T> (0))
    return b > static_cast<T> (0) ? static_cast<T> (quotient - 1)
                                  : static_cast<T> (quotient + 1);
  return quotient;
}

template <typename T>
LUMEX_CONSTEXPR T
euclid_quotient (T a, T b, std::false_type) LUMEX_NOEXCEPT
{
  return static_cast<T> (a / b);
}

/// @brief Euclidean remainder, in `[0, |b|)`.
template <typename T>
LUMEX_CONSTEXPR_CXX14 T
euclid_remainder (T a, T b, std::true_type) LUMEX_NOEXCEPT
{
  T const remainder = static_cast<T> (a % b);
  if (remainder < static_cast<T> (0))
    return b < static_cast<T> (0) ? static_cast<T> (remainder - b)
                                  : static_cast<T> (remainder + b);
  return remainder;
}

template <typename T>
LUMEX_CONSTEXPR T
euclid_remainder (T a, T b, std::false_type) LUMEX_NOEXCEPT
{
  return static_cast<T> (a % b);
}

template <typename T>
LUMEX_CONSTEXPR_CXX14 optional<T>
negate (T a, std::true_type) LUMEX_NOEXCEPT
{
  return a == limits<T>::lowest ()
             ? detail::none<T> ()
             : detail::some<T> (detail::wrapping_neg (a));
}

template <typename T>
LUMEX_CONSTEXPR_CXX14 optional<T>
negate (T a, std::false_type) LUMEX_NOEXCEPT
{
  return a == static_cast<T> (0) ? detail::some<T> (a) : detail::none<T> ();
}
} // namespace detail

/**
 * @brief The integer quotient `a / b` (truncated toward zero).
 * @details Empty for a zero divisor and for `lowest / -1`.
 */
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("The quotient is lost; an empty result reports a "
                           "zero divisor or lowest / -1")
inline LUMEX_CONSTEXPR_CXX14 detail::if_integer<T, optional<T>> checked_div (
    T a, T b) LUMEX_NOEXCEPT
{
  return detail::division_fails (a, b)
             ? detail::none<T> ()
             : detail::some<T> (static_cast<T> (a / b));
}

/**
 * @brief The Euclidean quotient: `a = b * q + r` with `0 <= r < |b|`.
 * @details Empty for a zero divisor and for `lowest / -1`.
 */
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("The quotient is lost; an empty result reports a "
                           "zero divisor or lowest / -1")
inline LUMEX_CONSTEXPR_CXX14
    detail::if_integer<T, optional<T>> checked_div_euclid (T a,
                                                           T b) LUMEX_NOEXCEPT
{
  return detail::division_fails (a, b)
             ? detail::none<T> ()
             : detail::some<T> (
                   detail::euclid_quotient (a, b, detail::sign_tag<T> ()));
}

/**
 * @brief The remainder `a % b` (the sign of `a`).
 * @details Empty for a zero divisor and for `lowest % -1`, as in Rust,
 * although 0 fits.
 */
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("The remainder is lost; an empty result reports a "
                           "zero divisor or lowest % -1")
inline LUMEX_CONSTEXPR_CXX14 detail::if_integer<T, optional<T>> checked_rem (
    T a, T b) LUMEX_NOEXCEPT
{
  return detail::division_fails (a, b)
             ? detail::none<T> ()
             : detail::some<T> (static_cast<T> (a % b));
}

/**
 * @brief The Euclidean remainder, in `[0, |b|)`.
 * @details Empty for a zero divisor and for `lowest % -1`.
 */
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("The remainder is lost; an empty result reports a "
                           "zero divisor or lowest % -1")
inline LUMEX_CONSTEXPR_CXX14
    detail::if_integer<T, optional<T>> checked_rem_euclid (T a,
                                                           T b) LUMEX_NOEXCEPT
{
  return detail::division_fails (a, b)
             ? detail::none<T> ()
             : detail::some<T> (
                   detail::euclid_remainder (a, b, detail::sign_tag<T> ()));
}

/**
 * @brief `-a`. For a signed type empty for `lowest`; for an unsigned type
 * `0` only for `0`, empty otherwise.
 */
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("The negation is lost; an empty result reports an "
                           "overflow")
inline LUMEX_CONSTEXPR_CXX14 detail::if_integer<T, optional<T>> checked_neg (
    T a) LUMEX_NOEXCEPT
{
  return detail::negate (a, detail::sign_tag<T> ());
}

// ====================== 2. Mixed signedness ====================== //

/**
 * @brief Signed `a + b` with an unsigned `b`, empty when the sum does not fit
 * `T`.
 * @details `U` is any unsigned type of the set whose value digits fit the
 * digits of the unsigned twin of `T` (Rust takes the one unsigned twin); it
 * widens to that twin without loss.
 * `(int, int)` and `(short, unsigned)` are not viable.
 */
template <typename T, typename U>
LUMEX_ATTRIBUTE_NODISCARD ("The sum is lost; an empty result reports an "
                           "overflow")
inline LUMEX_CONSTEXPR_CXX14 detail::if_signed_and_narrow_unsigned<
    T, U, optional<T>> checked_add_unsigned (T a, U b) LUMEX_NOEXCEPT
{
  return detail::backend::add_unsigned (
      a, static_cast<detail::make_unsigned_t<T>> (b));
}

/**
 * @brief Signed `a - b` with an unsigned `b`, empty when the difference does
 * not fit `T`. `U` as for `checked_add_unsigned`.
 */
template <typename T, typename U>
LUMEX_ATTRIBUTE_NODISCARD ("The difference is lost; an empty result reports "
                           "an overflow")
inline LUMEX_CONSTEXPR_CXX14 detail::if_signed_and_narrow_unsigned<
    T, U, optional<T>> checked_sub_unsigned (T a, U b) LUMEX_NOEXCEPT
{
  return detail::backend::sub_unsigned (
      a, static_cast<detail::make_unsigned_t<T>> (b));
}

/**
 * @brief Unsigned `a + b` with a signed `b`, empty when the sum is negative or
 * does not fit `T`.
 * @details `U` is any signed type of the set whose digits fit the digits of
 * the signed twin of `T`; it widens to that twin without loss.
 */
template <typename T, typename U>
LUMEX_ATTRIBUTE_NODISCARD ("The sum is lost; an empty result reports an "
                           "overflow")
inline LUMEX_CONSTEXPR_CXX14 detail::if_unsigned_and_narrow_signed<
    T, U, optional<T>> checked_add_signed (T a, U b) LUMEX_NOEXCEPT
{
  return detail::backend::add_signed (
      a, static_cast<detail::make_signed_t<T>> (b));
}

// ====================== 3. Shifts and integer math ====================== //

/**
 * @brief `a << n`, empty when `n` is negative or `n >= bits` (the width of
 * `T`, 32 for `int`).
 * @details As in Rust only the count is checked: bits shifted out are lost,
 * and the result is the value modulo 2^bits (the shift runs on the unsigned
 * twin, so a negative `a` is defined).
 * @tparam Shift Any type of the set.
 */
template <typename T, typename Shift>
LUMEX_ATTRIBUTE_NODISCARD ("The shifted value is lost; an empty result "
                           "reports a count that is negative or not below "
                           "the width")
inline LUMEX_CONSTEXPR_CXX14
    detail::if_integer2<T, Shift, optional<T>> checked_shl (T a, Shift n)
        LUMEX_NOEXCEPT
{
  using unsigned_type = detail::make_unsigned_t<T>;
  return detail::count_below (n, detail::limits<T>::bits ())
             ? detail::some<T> (
                   detail::from_unsigned<T> (static_cast<unsigned_type> (
                       static_cast<detail::work_t<unsigned_type>> (
                           detail::to_unsigned (a))
                       << static_cast<unsigned> (n))))
             : detail::none<T> ();
}

/**
 * @brief `a >> n`, empty when `n` is negative or `n >= bits`. Arithmetic for
 * a negative signed `a`.
 * @tparam Shift Any type of the set.
 */
template <typename T, typename Shift>
LUMEX_ATTRIBUTE_NODISCARD ("The shifted value is lost; an empty result "
                           "reports a count that is negative or not below "
                           "the width")
inline LUMEX_CONSTEXPR_CXX14
    detail::if_integer2<T, Shift, optional<T>> checked_shr (T a, Shift n)
        LUMEX_NOEXCEPT
{
  return detail::count_below (n, detail::limits<T>::bits ())
             ? detail::some<T> (
                   static_cast<T> (a >> static_cast<unsigned> (n)))
             : detail::none<T> ();
}

/// @brief `|a|` of a signed type, empty for `lowest`.
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("The absolute value is lost; an empty result "
                           "reports lowest, which has no positive twin")
inline LUMEX_CONSTEXPR_CXX14 detail::if_signed<T, optional<T>> checked_abs (
    T a) LUMEX_NOEXCEPT
{
  return a == detail::limits<T>::lowest ()
             ? detail::none<T> ()
             : detail::some<T> (
                   a < static_cast<T> (0) ? detail::wrapping_neg (a) : a);
}

/**
 * @brief `base` to the power `exponent`, empty when an intermediate or the
 * final power does not fit `T` or the exponent is negative.
 * @details `pow (x, 0)` is 1, also `pow (0, 0)`.
 * @tparam Exponent Any type of the set.
 */
template <typename T, typename Exponent>
LUMEX_ATTRIBUTE_NODISCARD ("The power is lost; an empty result reports an "
                           "overflow or a negative exponent")
inline LUMEX_CONSTEXPR_CXX14
    detail::if_integer2<T, Exponent, optional<T>> checked_pow (
        T base, Exponent exponent) LUMEX_NOEXCEPT
{
  using exponent_type = detail::make_unsigned_t<Exponent>;
  if (detail::is_negative (exponent))
    return detail::none<T> ();
  exponent_type remaining = static_cast<exponent_type> (exponent);
  T result = static_cast<T> (1);
  while (remaining != static_cast<exponent_type> (0))
    {
      if ((remaining & static_cast<exponent_type> (1))
          != static_cast<exponent_type> (0))
        {
          optional<T> const next = detail::backend::mul (result, base);
          if (!next.has_value ())
            return next;
          result = *next;
        }
      remaining = static_cast<exponent_type> (remaining >> 1);
      if (remaining != static_cast<exponent_type> (0))
        {
          optional<T> const square = detail::backend::mul (base, base);
          if (!square.has_value ())
            return square;
          base = *square;
        }
    }
  return detail::some<T> (result);
}

/// @brief The integer logarithm `floor (log_base (a))`; empty for
/// `a <= 0` and for `base < 2`.
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("The logarithm is lost; an empty result reports "
                           "a non-positive argument or a base below 2")
inline LUMEX_CONSTEXPR_CXX14
    detail::if_integer<T, optional<std::uint32_t>> checked_ilog (T a, T base)
        LUMEX_NOEXCEPT
{
  if (!(a > static_cast<T> (0)) || base < static_cast<T> (2))
    return detail::none<std::uint32_t> ();
  std::uint32_t count = 0;
  while (a >= base)
    {
      a = static_cast<T> (a / base);
      ++count;
    }
  return detail::some<std::uint32_t> (count);
}

/// @brief The integer logarithm base 2, the index of the highest set bit;
/// empty for `a <= 0`.
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("The logarithm is lost; an empty result reports "
                           "a non-positive argument")
inline LUMEX_CONSTEXPR_CXX14
    detail::if_integer<T, optional<std::uint32_t>> checked_ilog2 (T a)
        LUMEX_NOEXCEPT
{
  using unsigned_type = detail::make_unsigned_t<T>;
  if (!(a > static_cast<T> (0)))
    return detail::none<std::uint32_t> ();
  unsigned_type rest = static_cast<unsigned_type> (a);
  std::uint32_t count = 0;
  while (rest > static_cast<unsigned_type> (1))
    {
      rest = static_cast<unsigned_type> (rest >> 1);
      ++count;
    }
  return detail::some<std::uint32_t> (count);
}

/// @brief The integer logarithm base 10, one less than the number of decimal
/// digits; empty for `a <= 0`.
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("The logarithm is lost; an empty result reports "
                           "a non-positive argument")
inline LUMEX_CONSTEXPR_CXX14
    detail::if_integer<T, optional<std::uint32_t>> checked_ilog10 (T a)
        LUMEX_NOEXCEPT
{
  return integer::checked_ilog (a, static_cast<T> (10));
}

namespace detail
{
/// @brief `floor (sqrt (n))` of an unsigned `n`, digit by digit: no
/// multiplication, so nothing overflows, and no floating point.
template <typename U>
LUMEX_CONSTEXPR_CXX14 U
isqrt_unsigned (U n) LUMEX_NOEXCEPT
{
  using work_type = work_t<U>;
  work_type rest = static_cast<work_type> (n);
  work_type root = static_cast<work_type> (0);
  work_type bit = static_cast<work_type> (1)
                  << (limits<work_type>::bits () - 2);
  while (bit > rest)
    bit = static_cast<work_type> (bit >> 2);
  while (bit != static_cast<work_type> (0))
    {
      if (rest >= static_cast<work_type> (root + bit))
        {
          rest = static_cast<work_type> (rest - (root + bit));
          root = static_cast<work_type> ((root >> 1) + bit);
        }
      else
        root = static_cast<work_type> (root >> 1);
      bit = static_cast<work_type> (bit >> 2);
    }
  return static_cast<U> (root);
}
} // namespace detail

/// @brief `floor (sqrt (a))` of a signed type, empty for `a < 0`.
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("The root is lost; an empty result reports a "
                           "negative argument")
inline LUMEX_CONSTEXPR_CXX14 detail::if_signed<T, optional<T>> checked_isqrt (
    T a) LUMEX_NOEXCEPT
{
  using unsigned_type = detail::make_unsigned_t<T>;
  return a < static_cast<T> (0)
             ? detail::none<T> ()
             : detail::some<T> (static_cast<T> (
                   detail::isqrt_unsigned (static_cast<unsigned_type> (a))));
}

/// @brief `floor (sqrt (a))` of an unsigned type: defined for every value
/// (Rust `u*::isqrt`), so no `optional`.
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("The root is lost")
inline LUMEX_CONSTEXPR_CXX14 detail::if_unsigned<T, T> isqrt (T a)
    LUMEX_NOEXCEPT
{
  return detail::isqrt_unsigned (a);
}

/// @brief The least multiple of `rhs` that is `>= a`; empty for `rhs == 0`
/// and when it does not fit `T`. Unsigned types only (the signed form is
/// unstable in Rust).
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("The multiple is lost; an empty result reports a "
                           "zero rhs or an overflow")
inline LUMEX_CONSTEXPR_CXX14
    detail::if_unsigned<T, optional<T>> checked_next_multiple_of (T a, T rhs)
        LUMEX_NOEXCEPT
{
  if (rhs == static_cast<T> (0))
    return detail::none<T> ();
  T const remainder = static_cast<T> (a % rhs);
  if (remainder == static_cast<T> (0))
    return detail::some<T> (a);
  T const step = static_cast<T> (rhs - remainder);
  if (step > static_cast<T> (detail::limits<T>::highest () - a))
    return detail::none<T> ();
  return detail::some<T> (static_cast<T> (a + step));
}

/// @brief The least power of two that is `>= a` (0 gives 1); empty when it
/// does not fit `T`. Unsigned types only.
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("The power of two is lost; an empty result "
                           "reports an overflow")
inline LUMEX_CONSTEXPR_CXX14
    detail::if_unsigned<T, optional<T>> checked_next_power_of_two (T a)
        LUMEX_NOEXCEPT
{
  T power = static_cast<T> (1);
  while (power < a)
    {
      if (power > static_cast<T> (detail::limits<T>::highest () / 2))
        return detail::none<T> ();
      power = static_cast<T> (power << 1);
    }
  return detail::some<T> (power);
}

// ====================== 4. Casts ====================== //

/// @brief A signed `a` as the unsigned type of the same width; empty for a
/// negative `a`.
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("The converted value is lost; an empty result "
                           "reports a negative argument")
inline LUMEX_CONSTEXPR_CXX14 detail::if_signed<
    T, optional<detail::make_unsigned_t<T>>> checked_cast_unsigned (T a)
    LUMEX_NOEXCEPT
{
  return a < static_cast<T> (0)
             ? detail::none<detail::make_unsigned_t<T>> ()
             : detail::some<detail::make_unsigned_t<T>> (
                   static_cast<detail::make_unsigned_t<T>> (a));
}

/// @brief An unsigned `a` as the signed type of the same width; empty above
/// the signed maximum.
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("The converted value is lost; an empty result "
                           "reports a value above the signed maximum")
inline LUMEX_CONSTEXPR_CXX14 detail::if_unsigned<
    T, optional<detail::make_signed_t<T>>> checked_cast_signed (T a)
    LUMEX_NOEXCEPT
{
  return a > static_cast<T> (
             detail::limits<detail::make_signed_t<T>>::highest ())
             ? detail::none<detail::make_signed_t<T>> ()
             : detail::some<detail::make_signed_t<T>> (
                   static_cast<detail::make_signed_t<T>> (a));
}

/**
 * @brief Converts an integer to another integer type, empty when the value
 * does not fit.
 * @details `Target` is named, the source is deduced (the order of
 * `ops::checked_narrow_cast` is `<Source, Target>`).
 * @tparam Target A type of the set.
 */
template <typename Target, typename Source>
LUMEX_ATTRIBUTE_NODISCARD ("The converted value is lost; an empty result "
                           "reports a value outside the range of the target")
inline LUMEX_CONSTEXPR_CXX14 typename std::enable_if<
    traits::is_signed_or_unsigned_integer<Target>::value
        && traits::is_signed_or_unsigned_integer<Source>::value,
    optional<Target>>::type checked_cast (Source value) LUMEX_NOEXCEPT
{
  return detail::integer_fit<Target, Source>::check (value)
             ? detail::some<Target> (static_cast<Target> (value))
             : detail::none<Target> ();
}

/**
 * @brief Converts a floating-point value to an integer type: the fraction
 * is truncated toward zero first, as `static_cast` does where it is defined,
 * and the truncated value must fit `Target`. Empty for NaN, an infinity and a
 * truncated value outside the range.
 * @details `checked_cast<int> (2147483647.5)` is 2147483647,
 * `checked_cast<unsigned> (-0.9)` is 0, `-1.0` is empty. This differs from
 * `ops::checked_narrow_cast`, which refuses a value above the highest of the
 * target even where truncation would fit. Exact for 64-bit and 128-bit
 * targets whatever `long double` is (the exclusive bound `2^digits` is
 * checked). See also `checked_round`.
 * @tparam Target A type of the set.
 * @tparam Source `float`, `double` or `long double`; a wider floating-point
 * type (`__float128`, `std::float128_t`) is not viable.
 */
template <typename Target, typename Source>
LUMEX_ATTRIBUTE_NODISCARD ("The converted value is lost; an empty result "
                           "reports NaN, an infinity or a value outside the "
                           "range of the target")
inline typename std::enable_if<
    traits::is_signed_or_unsigned_integer<Target>::value
        && detail::is_standard_floating<Source>::value,
    optional<Target>>::type checked_cast (Source value) LUMEX_NOEXCEPT
{
  Source const whole = std::trunc (value);
  return std::isfinite (value) && detail::fits_floating<Target> (whole)
             ? detail::some<Target> (static_cast<Target> (whole))
             : detail::none<Target> ();
}

/**
 * @brief Rounds to the nearest integer, half away from zero, and converts:
 * what `checked_narrow_cast (std::round (value))` does without the exception.
 * @details Uses `std::round`, so the current rounding mode does not matter.
 * Empty for NaN, an infinity and a rounded value outside `Target`;
 * `nextafter (0.5, 0)` gives 0, `0.5` gives 1, `-0.4` and `-0.0` give 0 for
 * an unsigned target.
 * @tparam Target A type of the set.
 * @tparam Floating `float`, `double` or `long double`; a wider floating-point
 * type is not viable.
 */
template <typename Target, typename Floating>
LUMEX_ATTRIBUTE_NODISCARD ("The rounded value is lost; an empty result "
                           "reports NaN, an infinity or a value outside the "
                           "range of the target")
inline typename std::enable_if<
    traits::is_signed_or_unsigned_integer<Target>::value
        && detail::is_standard_floating<Floating>::value,
    optional<Target>>::type checked_round (Floating value) LUMEX_NOEXCEPT
{
  return std::isfinite (value)
             ? integer::checked_cast<Target> (std::round (value))
             : detail::none<Target> ();
}

// ====================== 5. Saturating ====================== //

namespace detail
{
/// @brief The bound that an overflowing signed sum has reached: above `b > 0`
/// is the maximum.
template <typename T>
LUMEX_CONSTEXPR T
saturated_add (T, T b, std::true_type) LUMEX_NOEXCEPT
{
  return b > static_cast<T> (0) ? limits<T>::highest () : limits<T>::lowest ();
}

template <typename T>
LUMEX_CONSTEXPR T
saturated_add (T, T, std::false_type) LUMEX_NOEXCEPT
{
  return limits<T>::highest ();
}

template <typename T>
LUMEX_CONSTEXPR T
saturated_sub (T, T b, std::true_type) LUMEX_NOEXCEPT
{
  return b < static_cast<T> (0) ? limits<T>::highest () : limits<T>::lowest ();
}

template <typename T>
LUMEX_CONSTEXPR T
saturated_sub (T, T, std::false_type) LUMEX_NOEXCEPT
{
  return limits<T>::lowest ();
}

template <typename T>
LUMEX_CONSTEXPR T
saturated_mul (T a, T b, std::true_type) LUMEX_NOEXCEPT
{
  return (a < static_cast<T> (0)) == (b < static_cast<T> (0))
             ? limits<T>::highest ()
             : limits<T>::lowest ();
}

template <typename T>
LUMEX_CONSTEXPR T
saturated_mul (T, T, std::false_type) LUMEX_NOEXCEPT
{
  return limits<T>::highest ();
}

/// @brief `lowest / -1` saturates; the division is otherwise exact.
template <typename T>
LUMEX_CONSTEXPR T
saturated_div (T a, T b, std::true_type) LUMEX_NOEXCEPT
{
  return a == limits<T>::lowest () && b == static_cast<T> (-1)
             ? limits<T>::highest ()
             : static_cast<T> (a / b);
}

template <typename T>
LUMEX_CONSTEXPR T
saturated_div (T a, T b, std::false_type) LUMEX_NOEXCEPT
{
  return static_cast<T> (a / b);
}

/// @brief A value of the type `Source` outside the range of `Target`: the
/// bound on the side where it lies.
template <typename Target, typename Source>
LUMEX_CONSTEXPR Target
saturated_cast (Source value) LUMEX_NOEXCEPT
{
  return detail::is_negative (value) ? limits<Target>::lowest ()
                                     : limits<Target>::highest ();
}
} // namespace detail

/// @brief `a + b`, the nearest bound of `T` on overflow.
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("The sum is lost")
inline LUMEX_CONSTEXPR_CXX14 detail::if_integer<T, T> saturating_add (T a, T b)
    LUMEX_NOEXCEPT
{
  optional<T> const sum = detail::backend::add (a, b);
  return sum.has_value ()
             ? *sum
             : detail::saturated_add (a, b, detail::sign_tag<T> ());
}

/// @brief `a - b`, the nearest bound of `T` on overflow (0 for an unsigned
/// `a < b`).
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("The difference is lost")
inline LUMEX_CONSTEXPR_CXX14 detail::if_integer<T, T> saturating_sub (T a, T b)
    LUMEX_NOEXCEPT
{
  optional<T> const difference = detail::backend::sub (a, b);
  return difference.has_value ()
             ? *difference
             : detail::saturated_sub (a, b, detail::sign_tag<T> ());
}

/// @brief `a * b`, the nearest bound of `T` on overflow.
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("The product is lost")
inline LUMEX_CONSTEXPR_CXX14 detail::if_integer<T, T> saturating_mul (T a, T b)
    LUMEX_NOEXCEPT
{
  optional<T> const product = detail::backend::mul (a, b);
  return product.has_value ()
             ? *product
             : detail::saturated_mul (a, b, detail::sign_tag<T> ());
}

/**
 * @brief `a / b`; `lowest / -1` gives the maximum.
 * @details A zero divisor is a precondition, as Rust panics for it: it is
 * checked by `assert` in a debug build and undefined otherwise.
 */
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("The quotient is lost")
inline LUMEX_CONSTEXPR_CXX14 detail::if_integer<T, T> saturating_div (T a, T b)
    LUMEX_NOEXCEPT
{
  assert (b != static_cast<T> (0));
  return detail::saturated_div (a, b, detail::sign_tag<T> ());
}

/// @brief `-a` of a signed type; `lowest` gives the maximum.
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("The negation is lost")
inline LUMEX_CONSTEXPR_CXX14 detail::if_signed<T, T> saturating_neg (T a)
    LUMEX_NOEXCEPT
{
  return a == detail::limits<T>::lowest () ? detail::limits<T>::highest ()
                                           : detail::wrapping_neg (a);
}

/// @brief `|a|` of a signed type; `lowest` gives the maximum.
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("The absolute value is lost")
inline LUMEX_CONSTEXPR_CXX14 detail::if_signed<T, T> saturating_abs (T a)
    LUMEX_NOEXCEPT
{
  return a == detail::limits<T>::lowest ()
             ? detail::limits<T>::highest ()
             : (a < static_cast<T> (0) ? detail::wrapping_neg (a) : a);
}

/**
 * @brief `base` to the power `exponent`, the nearest bound of `T` on
 * overflow (the minimum for a negative base and an odd exponent).
 * @details A negative exponent is a precondition (`assert` in a debug
 * build).
 * @tparam Exponent Any type of the set.
 */
template <typename T, typename Exponent>
LUMEX_ATTRIBUTE_NODISCARD ("The power is lost")
inline LUMEX_CONSTEXPR_CXX14
    detail::if_integer2<T, Exponent, T> saturating_pow (
        T base, Exponent exponent) LUMEX_NOEXCEPT
{
  assert (!detail::is_negative (exponent));
  optional<T> const power = integer::checked_pow (base, exponent);
  if (power.has_value ())
    return *power;
  using exponent_type = detail::make_unsigned_t<Exponent>;
  bool const odd = (static_cast<exponent_type> (exponent)
                    & static_cast<exponent_type> (1))
                   != static_cast<exponent_type> (0);
  return detail::is_negative (base) && odd ? detail::limits<T>::lowest ()
                                           : detail::limits<T>::highest ();
}

/**
 * @brief Converts an integer to another integer type; a value outside the
 * range of `Target` gives the nearest bound.
 * @tparam Target A type of the set.
 */
template <typename Target, typename Source>
LUMEX_ATTRIBUTE_NODISCARD ("The converted value is lost")
inline LUMEX_CONSTEXPR_CXX14 typename std::enable_if<
    traits::is_signed_or_unsigned_integer<Target>::value
        && traits::is_signed_or_unsigned_integer<Source>::value,
    Target>::type saturating_cast (Source value) LUMEX_NOEXCEPT
{
  return detail::integer_fit<Target, Source>::check (value)
             ? static_cast<Target> (value)
             : detail::saturated_cast<Target> (value);
}
} // namespace integer
} // namespace math
} // namespace core
} // namespace lumex

#endif // !LUMEX_CORE_MATH_INTEGER_INTEGER_ARITHMETIC_HPP
