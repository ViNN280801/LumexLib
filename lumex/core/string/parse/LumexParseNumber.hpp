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
 * @file LumexParseNumber.hpp
 * @brief Strict decimal parsers and checked floating-point to integer
 * conversion.
 * @details Link lumex::string, lumex::string_view, lumex::math and
 * lumex::expected. This header performs no logging. Include
 * LumexNumberDiagnostics.hpp separately to format or report an error.
 */
#ifndef LUMEX_CORE_STRING_PARSE_PARSE_NUMBER_HPP
#define LUMEX_CORE_STRING_PARSE_PARSE_NUMBER_HPP

#include <cmath>
#include <cstddef>
#include <limits>
#include <locale>
#include <sstream>
#include <string>
#include <type_traits>

#include "lumex/core/expected/error/Unexpected.hpp"
#include "lumex/core/expected/result/Expected.hpp"
#include "lumex/core/math/integer/LumexIntegerArithmetic.hpp"
#include "lumex/core/math/integer/LumexIntegerDetail.hpp"
#include "lumex/core/optional/opt/LumexOptional.hpp"
#include "lumex/core/string_view/view/LumexBasicStringView.hpp"
#include "lumex/core/utility/attr/LumexAttributes.hpp"
#include "lumex/core/utility/compiler/LumexCheckFeatures.hpp"
#include "lumex/core/utility/macros/LumexKeywords.hpp"

namespace lumex
{
namespace core
{
namespace string
{
namespace parse
{
/// @brief Characters allowed around a number.
enum class trim
{
  none,
  space_tab
};

/// @brief The rounding step applied before checking the integer bounds.
enum class rounding
{
  toward_zero,
  nearest_away, ///< Nearest integer, ties away from zero.
  downward,     ///< Toward negative infinity.
  upward        ///< Toward positive infinity.
};

/// @brief Reasons a token or conversion was refused.
enum class number_errc
{
  empty,
  multiple_signs,
  negative_unsigned,
  expected_digit,
  trailing_character,
  out_of_range,
  underflow,
  non_finite,
  invalid_rounding,
  conversion_failed
};

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpadded"
#endif
/// @brief A self-contained diagnostic. No reference to the input survives.
struct number_error_t
{
  number_errc code;
  /// Byte position in the original input, possibly one past the token.
  /// A numeric conversion has no text position and uses string view npos.
  std::size_t offset;
  char const *target;  ///< Static spelling of the requested C++ type.
  std::string preview; ///< Escaped prefix of the input or the source value.
};
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

/// @brief Either the requested number or a diagnostic.
template <typename T>
using number_result = expected::result::expected<T, number_error_t>;

namespace detail
{
using view = string_view::view::lumex_string_view;
namespace integer = math::integer;

template <typename T, typename Constraint>
using enable_target = typename std::enable_if<
    Constraint::value
        && std::is_same<T, typename std::remove_cv<T>::type>::value,
    number_result<T>>::type;

// Fixed spellings also work with RTTI disabled and in strict language modes.
template <typename T>
inline char const *
type_name () LUMEX_NOEXCEPT
{
  if (std::is_same<T, signed char>::value)
    return "signed char";
  if (std::is_same<T, unsigned char>::value)
    return "unsigned char";
  if (std::is_same<T, short>::value)
    return "short";
  if (std::is_same<T, unsigned short>::value)
    return "unsigned short";
  if (std::is_same<T, int>::value)
    return "int";
  if (std::is_same<T, unsigned int>::value)
    return "unsigned int";
  if (std::is_same<T, long>::value)
    return "long";
  if (std::is_same<T, unsigned long>::value)
    return "unsigned long";
  if (std::is_same<T, long long>::value)
    return "long long";
  if (std::is_same<T, unsigned long long>::value)
    return "unsigned long long";
#if LUMEX_HAS_INT128
  if (std::is_same<T, integer::int128>::value)
    return "int128";
  if (std::is_same<T, integer::uint128>::value)
    return "uint128";
#endif
  if (std::is_same<T, float>::value)
    return "float";
  if (std::is_same<T, double>::value)
    return "double";
  return "long double";
}

inline std::string
preview (view text)
{
  std::size_t const limit = 48;
  view const hex ("0123456789ABCDEF");
  std::string result;
  for (std::size_t i = 0; i < text.size () && i < limit; ++i)
    {
      unsigned char const c = static_cast<unsigned char> (text[i]);
      if (c < 32 || c > 126)
        {
          result += "\\x";
          result += hex[c >> 4];
          result += hex[c & 15];
        }
      else
        {
          if (c == '"' || c == '\\')
            result += '\\';
          result += text[i];
        }
    }
  if (text.size () > limit)
    result += "...";
  return result;
}

template <typename T>
inline number_result<T>
reject (number_errc code, std::size_t offset, view input)
{
  return expected::error::unexpected<number_error_t> (
      number_error_t{ code, offset, type_name<T> (), preview (input) });
}

inline bool
is_space_tab (char c) LUMEX_NOEXCEPT
{
  return c == ' ' || c == '\t';
}

// Keep original offsets even after trimming. Every scan advances only
// forward through the token and uses constant space.
struct token_t
{
  view input;
  std::size_t pos;
  std::size_t end;

  bool
  take (char c) LUMEX_NOEXCEPT
  {
    if (pos == end || input[pos] != c)
      return false;
    ++pos;
    return true;
  }

  bool
  sign_at_cursor () const LUMEX_NOEXCEPT
  {
    return pos != end && (input[pos] == '+' || input[pos] == '-');
  }

  bool
  digits () LUMEX_NOEXCEPT
  {
    std::size_t const start = pos;
    while (pos != end && input[pos] >= '0' && input[pos] <= '9')
      ++pos;
    return start != pos;
  }
};

inline token_t
token (view input, trim policy) LUMEX_NOEXCEPT
{
  token_t t{ input, 0, input.size () };
  if (policy == trim::space_tab)
    {
      while (t.pos != t.end && is_space_tab (input[t.pos]))
        ++t.pos;
      while (t.pos != t.end && is_space_tab (input[t.end - 1]))
        --t.end;
    }
  return t;
}

template <typename T>
inline number_result<T>
parse_integer (view input, trim policy)
{
  token_t t = token (input, policy);
  if (t.pos == t.end)
    return reject<T> (number_errc::empty, t.pos, input);

  bool const negative = t.take ('-');
  if (!negative)
    t.take ('+');
  if (t.sign_at_cursor ())
    return reject<T> (number_errc::multiple_signs, t.pos, input);
  if (negative && integer::detail::is_unsigned_integer<T>::value)
    return reject<T> (number_errc::negative_unsigned, t.pos - 1, input);

  std::size_t const start = t.pos;
  if (!t.digits ())
    return reject<T> (number_errc::expected_digit, t.pos, input);
  if (t.pos != t.end)
    return reject<T> (number_errc::trailing_character, t.pos, input);

  // Build a negative number by subtraction. Its magnitude need never fit
  // in the positive half of the type, even at the signed minimum.
  T value = 0;
  for (std::size_t i = start; i != t.end; ++i)
    {
      auto const product = integer::checked_mul<T> (value, 10);
      if (!product)
        return reject<T> (number_errc::out_of_range, i, input);
      T const digit = static_cast<T> (input[i] - '0');
      auto const next = negative ? integer::checked_sub (*product, digit)
                                 : integer::checked_add (*product, digit);
      if (!next)
        return reject<T> (number_errc::out_of_range, i, input);
      value = *next;
    }
  return value;
}

template <typename T, typename Floating>
inline number_result<T>
reject_conversion (number_errc code, Floating value)
{
  std::ostringstream text;
  text.imbue (std::locale::classic ());
  text.precision (std::numeric_limits<Floating>::max_digits10);
  text << value;
  return reject<T> (code, view::npos, text.str ());
}

} // namespace detail

/**
 * @brief Parse a signed decimal integer with an optional plus or minus.
 * @tparam T Unqualified signed integer from the math module.
 * @param input The entire field, including any whitespace.
 * @param policy Optional trimming at both ends.
 * @return The integer or a syntax or range error. Linear time, constant space.
 */
template <typename T = int>
LUMEX_ATTRIBUTE_NODISCARD (
    "Discarding the result loses the integer or its parse error")
inline detail::enable_target<
    T, math::integer::detail::is_signed_integer<
           T>> parse_signed (string_view::view::lumex_string_view input,
                             trim policy = trim::none)
{
  return detail::parse_integer<T> (input, policy);
}

/**
 * @brief Parse an unsigned decimal integer with an optional plus.
 * @tparam T Unqualified unsigned integer from the math module.
 * @param input The entire field. A minus is invalid even before zero.
 * @param policy Optional trimming at both ends.
 * @return The integer or a syntax or range error. Linear time, constant space.
 */
template <typename T = unsigned>
LUMEX_ATTRIBUTE_NODISCARD (
    "Discarding the result loses the integer or its parse error")
inline detail::enable_target<
    T, math::integer::detail::is_unsigned_integer<
           T>> parse_unsigned (string_view::view::lumex_string_view input,
                               trim policy = trim::none)
{
  return detail::parse_integer<T> (input, policy);
}

/**
 * @brief Parse a finite decimal with an optional sign and exponent.
 * @details A point requires digits on both sides. An exponent requires
 * digits after its optional sign. Only ASCII digits are accepted. Scanning
 * takes linear time and constant space. The conversion stream copies the
 * token and uses the classic locale regardless of the global locale.
 * @tparam T Unqualified float, double or long double.
 * @param input The entire field, including any whitespace.
 * @param policy Optional trimming at both ends.
 * @return The value or a diagnostic. A nonzero significand rounded to zero
 * is underflow. Representable subnormals and signed zero are valid.
 */
template <typename T = double>
LUMEX_ATTRIBUTE_NODISCARD (
    "Discarding the result loses the decimal or its parse error")
inline detail::enable_target<
    T, math::integer::detail::is_standard_floating<
           T>> parse_decimal (string_view::view::lumex_string_view input,
                              trim policy = trim::none)
{
  using detail::reject;
  auto t = detail::token (input, policy);
  std::size_t const start = t.pos;
  if (t.pos == t.end)
    return reject<T> (number_errc::empty, t.pos, input);
  bool const negative = t.take ('-');
  if (!negative)
    t.take ('+');
  if (t.sign_at_cursor ())
    return reject<T> (number_errc::multiple_signs, t.pos, input);

  std::size_t const first_digit = t.pos;
  if (!t.digits () || (t.take ('.') && !t.digits ()))
    return reject<T> (number_errc::expected_digit, t.pos, input);
  std::size_t const significand_end = t.pos;
  if (t.take ('e') || t.take ('E'))
    {
      if (t.sign_at_cursor ())
        ++t.pos;
      if (t.sign_at_cursor ())
        return reject<T> (number_errc::multiple_signs, t.pos, input);
      if (!t.digits ())
        return reject<T> (number_errc::expected_digit, t.pos, input);
    }
  if (t.pos != t.end)
    return reject<T> (number_errc::trailing_character, t.pos, input);

  // Exponent digits cannot make a zero significand nonzero.
  std::size_t i = first_digit;
  while (i != significand_end && (input[i] == '0' || input[i] == '.'))
    ++i;
  if (i == significand_end)
    return negative ? -T (0) : T (0);

  std::istringstream stream (input.substr (start, t.end - start).to_string ());
  stream.imbue (std::locale::classic ());
  T value = 0;
  stream >> value;
  if (stream.bad () || !stream.eof ())
    return reject<T> (number_errc::conversion_failed, t.end, input);
  if (std::fpclassify (value) == FP_ZERO)
    return reject<T> (number_errc::underflow, t.end, input);
  // Some standard libraries also set failbit for a retained subnormal
  // or when the rounded result reaches the smallest normal from below.
  if (!std::isfinite (value)
      || (stream.fail ()
          && std::abs (value) > (std::numeric_limits<T>::min) ()))
    return reject<T> (number_errc::out_of_range, t.end, input);
  return value;
}

/**
 * @brief Round a finite floating-point value and check the integer bounds.
 * @tparam T Unqualified signed or unsigned integer from the math module.
 * @tparam Floating Float, double or long double.
 * @param value Source value.
 * @param mode Required rounding rule, applied before testing the range.
 * @return The integer or a diagnostic for a non-finite value, unknown mode
 * or out-of-range rounded result.
 */
template <typename T = int, typename Floating>
LUMEX_ATTRIBUTE_NODISCARD (
    "Discarding the result loses the integer or its conversion error")
inline typename std::enable_if<
    math::integer::detail::is_standard_floating<Floating>::value,
    detail::enable_target<
        T, math::integer::traits::is_signed_or_unsigned_integer<T>>>::type
    to_integer (Floating value, rounding mode)
{
  using detail::reject_conversion;
  if (!std::isfinite (value))
    return reject_conversion<T> (number_errc::non_finite, value);
  optional::opt::optional<T> result;
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wcovered-switch-default"
#endif
  switch (mode)
    {
    case rounding::toward_zero:
      result = math::integer::checked_cast<T> (value);
      break;
    case rounding::nearest_away:
      result = math::integer::checked_round<T> (value);
      break;
    case rounding::downward:
      result = math::integer::checked_cast<T> (std::floor (value));
      break;
    case rounding::upward:
      result = math::integer::checked_cast<T> (std::ceil (value));
      break;
    default:
      return reject_conversion<T> (number_errc::invalid_rounding, value);
    }
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
  if (!result)
    return reject_conversion<T> (number_errc::out_of_range, value);
  return *result;
}

} // namespace parse
} // namespace string
} // namespace core
} // namespace lumex

#endif // !LUMEX_CORE_STRING_PARSE_PARSE_NUMBER_HPP
