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
 * @file LumexMath.hpp
 * @brief Numeric helpers: NaN/Inf checks, exact floating-point comparison,
 *        checked narrowing casts, distance, squared difference, and
 *        range-based avg/rms/rmse.
 * @details Works from C++11 on. A "range" is anything `begin (r)` / `end (r)`
 *          accept (found through `std::begin` / `std::end` or ADL): standard
 *          containers, C arrays, `std::initializer_list`, and from C++20 the
 *          `std::views` adaptors, including views that are not const-iterable
 *          (`std::views::filter`) and ranges whose end is a sentinel of
 *          another type. Every range is traversed once, so the range only
 *          needs input iterators. Numeric types are the integral types except
 *          `bool` and the character types (`char`, `signed char`,
 *          `unsigned char`, `wchar_t`, `char16_t`, `char32_t`, `char8_t`;
 *          see `traits::is_numeric`), and the floating-point types;
 *          overloads outside that set do not take part in overload
 *          resolution (SFINAE).
 */
#ifndef LUMEX_CORE_MATH_OPS_HPP
#define LUMEX_CORE_MATH_OPS_HPP

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iterator>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

#include "lumex/core/math/integer/LumexIntegerDetail.hpp"
#include "lumex/core/utility/attr/LumexAttributes.hpp"
#include "lumex/core/utility/compiler/LumexCheckFeatures.hpp"
#include "lumex/core/utility/macros/LumexExceptionMacros.hpp"
#include "lumex/core/utility/macros/LumexKeywords.hpp"
#include "lumex/core/utility/traits/LumexOneOf.hpp"

/**
 * @def LUMEX_MATH_HAS_EXCEPTIONS
 * @brief 1 when `checked_narrow_cast` throws `std::out_of_range` for a value
 * that is not finite or does not fit, 0 when it calls `std::terminate`.
 * @details The default is `LUMEX_HAS_EXCEPTIONS` (the shared switch of the
 * library, itself 0 with `-fno-exceptions` or MSVC without `/EHsc` and 1
 * otherwise). A program may define this macro as 0 before the first include of
 * the library to get the terminating form with exceptions on, whatever
 * `LUMEX_HAS_EXCEPTIONS` says; defined as 1 under `-fno-exceptions` it does
 * not compile. `checked_narrow_cast` is the only function of the module that
 * throws, and the non-throwing `checked_cast` and `checked_round` of
 * `integer/LumexIntegerArithmetic.hpp` are its twins for a program without
 * exceptions that must not stop.
 * @details Units of one program may differ in this value: the failing branch
 * of `checked_narrow_cast` depends on it and is always inlined
 * (`LUMEX_ATTRIBUTE_ALWAYS_INLINE`), but `checked_narrow_cast` is a template
 * and so a weak function: where the linker keeps one copy for all units, the
 * units of one program must agree on the exception mode.
 */
#ifndef LUMEX_MATH_HAS_EXCEPTIONS
#define LUMEX_MATH_HAS_EXCEPTIONS LUMEX_HAS_EXCEPTIONS
#endif
#if LUMEX_MATH_HAS_EXCEPTIONS && !LUMEX_COMPILER_HAS_EXCEPTIONS
#error                                                                        \
    "LUMEX_MATH_HAS_EXCEPTIONS is 1 but the compiler has exceptions off: a program built without exceptions cannot throw"
#endif

namespace lumex
{
namespace core
{
namespace math
{
namespace ops
{
/// @brief Thrown by the two-range `rms` / `rmse` when the ranges have
/// different lengths, one of them empty included. Derives from
/// `std::invalid_argument`, so handlers of that type still catch it.
LUMEX_DEFINE_EXCEPTION (lumex_math_size_mismatch_exception,
                        std::invalid_argument)

namespace traits
{
/// @brief A "real" numeric type: an integral type that is not a character
/// type or `bool`, or any floating-point type (cv-qualifiers ignored).
/// @details Rejected: `bool`, `char`, `signed char`, `unsigned char`,
/// `wchar_t`, `char16_t`, `char32_t`, and `char8_t` where the compiler has it
/// (`LUMEX_HAS_CHAR8_T`, that is `__cpp_char8_t`; `-fno-char8_t` and
/// `/Zc:char8_t-` remove it). So `std::int8_t` and `std::uint8_t` are rejected
/// too: they are `signed char` and `unsigned char` on every supported
/// platform. Use `short` or wider, or cast the byte to `int` first. Under MSVC
/// `/Zc:wchar_t-` `wchar_t` is `unsigned short`, which then stays numeric.
template <typename T>
struct is_numeric
    : std::integral_constant<
          bool, (std::is_integral<T>::value
                 && !::lumex::core::utility::traits::meta::is_one_of<
                     T, bool, char, signed char, unsigned char,
#if !defined(_MSC_VER) || defined(_NATIVE_WCHAR_T_DEFINED)
                     wchar_t,
#endif
#if LUMEX_HAS_CHAR8_T
                     char8_t,
#endif
                     char16_t, char32_t>::value)
                    || std::is_floating_point<T>::value>
{
};

#if LUMEX_HAS_CONCEPTS
/// @brief C++20 spelling of @ref is_numeric.
template <typename T>
concept NumericConcept = is_numeric<T>::value;
#endif
} // namespace traits

namespace Detail
{
template <typename...> struct voider
{
  using type = void;
};

using std::begin;
using std::end;

/// @brief `begin (range)` with `std::begin` and ADL, as a range-for does.
template <typename Range>
auto
adl_begin (Range &range) -> decltype (begin (range))
{
  return begin (range);
}

/// @brief `end (range)` with `std::end` and ADL, as a range-for does.
template <typename Range>
auto
adl_end (Range &range) -> decltype (end (range))
{
  return end (range);
}

/// @brief `Range` without reference, as the lvalue the functions iterate.
template <typename Range> struct range_object
{
  using type = typename std::remove_reference<Range>::type;
};

/// @brief True when `Range` can be iterated as an lvalue and its elements
/// decay to a numeric type.
template <typename Range, typename = void>
struct is_numeric_range : std::false_type
{
};

template <typename Range>
struct is_numeric_range<
    Range,
    typename voider<
        decltype (adl_begin (
                      std::declval<typename range_object<Range>::type &> ())
                  != adl_end (
                      std::declval<typename range_object<Range>::type &> ())),
        decltype (++std::declval<decltype (adl_begin (
                      std::declval<typename range_object<Range>::type &> ()))
                                     &> ()),
        decltype (*adl_begin (
            std::declval<typename range_object<Range>::type &> ()))>::type>
    : traits::is_numeric<typename std::decay<decltype (*adl_begin (
          std::declval<typename range_object<Range>::type &> ()))>::type>
{
};

/// @brief The element type of a numeric range; no `type` otherwise, so it
/// can sit in a return type for SFINAE.
template <typename Range, bool = is_numeric_range<Range>::value>
struct numeric_range_value
{
};

template <typename Range> struct numeric_range_value<Range, true>
{
  using type = typename std::decay<decltype (*adl_begin (
      std::declval<typename range_object<Range>::type &> ()))>::type;
};

/// @brief `std::sqrt`'s result type for `T` (double for an integral `T`).
template <typename T> struct sqrt_result
{
  using type = decltype (std::sqrt (std::declval<T> ()));
};

/// @brief `std::common_type` of two numeric types; no `type` otherwise.
template <typename T, typename U,
          bool = traits::is_numeric<T>::value && traits::is_numeric<U>::value>
struct numeric_common
{
};

template <typename T, typename U> struct numeric_common<T, U, true>
{
  using type = typename std::common_type<T, U>::type;
};

/// @brief The type `a - b` has in the common type of T and U (promoted, so
/// `short - short` is `int`); no `type` unless both are numeric.
template <typename T, typename U,
          bool = traits::is_numeric<T>::value && traits::is_numeric<U>::value>
struct difference_type
{
};

template <typename T, typename U> struct difference_type<T, U, true>
{
  using common = typename std::common_type<T, U>::type;
  using type = decltype (std::declval<common> () - std::declval<common> ());
};

/// @brief Result type of `distance` for two integers; no `type` otherwise.
/// Every trait here stays SFINAE-friendly for any argument type, so an
/// unqualified `distance (it1, it2)` next to `using namespace ops` still
/// finds `std::distance`.
template <typename T, typename U,
          bool = traits::is_numeric<T>::value && traits::is_numeric<U>::value
                 && !std::is_floating_point<T>::value
                 && !std::is_floating_point<U>::value>
struct integral_distance
{
};

template <typename T, typename U> struct integral_distance<T, U, true>
{
  using type = typename difference_type<T, U>::type;
};

/// @brief Result type of `distance` with a floating-point operand; no `type`
/// otherwise.
template <typename T, typename U,
          bool = traits::is_numeric<T>::value && traits::is_numeric<U>::value
                 && (std::is_floating_point<T>::value
                     || std::is_floating_point<U>::value)>
struct floating_distance
{
};

template <typename T, typename U> struct floating_distance<T, U, true>
{
  using type = typename std::common_type<T, U>::type;
};

/// @brief `sqrt` result type of the common element type of two numeric
/// ranges; no `type` otherwise.
template <typename Range1, typename Range2,
          bool
          = is_numeric_range<Range1>::value && is_numeric_range<Range2>::value>
struct range_pair_result
{
};

template <typename Range1, typename Range2>
struct range_pair_result<Range1, Range2, true>
{
  using common = typename std::common_type<
      typename numeric_range_value<Range1>::type,
      typename numeric_range_value<Range2>::type>::type;
  using type = typename sqrt_result<common>::type;
};

/// @brief `sqrt` result type of a numeric range's elements combined with a
/// numeric scalar; no `type` otherwise.
template <typename Range, typename Scalar,
          bool = is_numeric_range<Range>::value
                 && traits::is_numeric<Scalar>::value>
struct range_scalar_result
{
};

template <typename Range, typename Scalar>
struct range_scalar_result<Range, Scalar, true>
{
  using common =
      typename std::common_type<typename numeric_range_value<Range>::type,
                                Scalar>::type;
  using type = typename sqrt_result<common>::type;
};

// --- checked_narrow_cast helpers ------------------------------------------

/// @brief Prints a value as a number. Only numeric types get here (character
/// types are not numeric); the unary plus is harmless for them.
template <typename T>
void
print_number (std::ostream &os, T value)
{
  os << +value;
}

/// @brief `a < b` for two integers of any signedness, without the usual
/// arithmetic conversions turning a negative value into a huge unsigned one
/// (C++20 `std::cmp_less`).
template <typename A, typename B>
bool
cmp_less (A a, B b, std::integral_constant<int, 0>) // unsigned, unsigned
{
  return static_cast<std::uintmax_t> (a) < static_cast<std::uintmax_t> (b);
}

template <typename A, typename B>
bool
cmp_less (A a, B b, std::integral_constant<int, 1>) // unsigned, signed
{
  return b > 0
         && static_cast<std::uintmax_t> (a) < static_cast<std::uintmax_t> (b);
}

template <typename A, typename B>
bool
cmp_less (A a, B b, std::integral_constant<int, 2>) // signed, unsigned
{
  return a < 0
         || static_cast<std::uintmax_t> (a) < static_cast<std::uintmax_t> (b);
}

template <typename A, typename B>
bool
cmp_less (A a, B b, std::integral_constant<int, 3>) // signed, signed
{
  return static_cast<std::intmax_t> (a) < static_cast<std::intmax_t> (b);
}

template <typename A, typename B>
bool
cmp_less (A a, B b)
{
  return cmp_less (
      a, b,
      std::integral_constant<int,
                             (std::is_signed<A>::value ? 2 : 0)
                                 + (std::is_signed<B>::value ? 1 : 0)> ());
}

/// @brief Integral source, integral target: exact comparison.
template <typename Target, typename Source>
bool
fits (Source value, std::true_type, std::true_type)
{
  return !cmp_less (value, std::numeric_limits<Target>::lowest ())
         && !cmp_less ((std::numeric_limits<Target>::max) (), value);
}

/// @brief Floating-point source, integral target. The comparison, and the
/// exclusive power-of-two bound that makes a 64-bit target exact where
/// `long double` is only `double` (MSVC), live in `integer::detail`, where
/// `integer::checked_cast` uses them too.
template <typename Target, typename Source>
bool
fits (Source value, std::false_type, std::true_type)
{
  return integer::detail::fits_floating<Target> (value);
}

/// @brief Floating-point target: compare against its finite range.
template <typename Target, typename Source, typename SourceIsIntegral>
bool
fits (Source value, SourceIsIntegral, std::false_type)
{
  long double const v = static_cast<long double> (value);
  return !(v
           < static_cast<long double> (std::numeric_limits<Target>::lowest ()))
         && !(v > static_cast<long double> (
                  (std::numeric_limits<Target>::max) ()));
}

/// @brief Reports a value of `checked_narrow_cast` that is not finite:
/// throws `std::out_of_range`, or calls `std::terminate` when
/// `LUMEX_MATH_HAS_EXCEPTIONS` is 0. Always inlined: the body depends on the
/// exception mode of the translation unit.
template <typename Source, typename Name>
LUMEX_ATTRIBUTE_NORETURN LUMEX_ATTRIBUTE_ALWAYS_INLINE void
fail_not_finite (LUMEX_ATTRIBUTE_MAYBE_UNUSED Source value,
                 LUMEX_ATTRIBUTE_MAYBE_UNUSED Name const &fieldName)
{
#if LUMEX_MATH_HAS_EXCEPTIONS
  std::ostringstream oss;
  oss << "Field '" << fieldName << "' contains non-finite value " << value;
  throw std::out_of_range (oss.str ());
#else
  std::terminate ();
#endif
}

template <typename Source, typename Name>
void
throw_if_not_finite (Source value, Name const &fieldName, std::true_type)
{
  if (!std::isfinite (value))
    Detail::fail_not_finite (value, fieldName);
}

template <typename Source, typename Name>
void
throw_if_not_finite (Source, Name const &, std::false_type)
{
}

/// @brief Reports a value that does not fit `Target`: throws
/// `std::out_of_range` with the name and the range, or calls
/// `std::terminate` when `LUMEX_MATH_HAS_EXCEPTIONS` is 0. Always inlined, as
/// `fail_not_finite`.
template <typename Target, typename Source, typename Name>
LUMEX_ATTRIBUTE_NORETURN LUMEX_ATTRIBUTE_ALWAYS_INLINE void
fail_out_of_range (LUMEX_ATTRIBUTE_MAYBE_UNUSED Source value,
                   LUMEX_ATTRIBUTE_MAYBE_UNUSED Name const &fieldName)
{
#if LUMEX_MATH_HAS_EXCEPTIONS
  std::ostringstream oss;
  oss << "Field '" << fieldName << "' value ";
  Detail::print_number (oss, value);
  oss << " is out of range [";
  Detail::print_number (oss, std::numeric_limits<Target>::lowest ());
  oss << "; ";
  Detail::print_number (oss, (std::numeric_limits<Target>::max) ());
  oss << "]";
  throw std::out_of_range (oss.str ());
#else
  std::terminate ();
#endif
}

/// @brief Called after a lockstep pass over two ranges that consumed `count`
/// elements of each: throws lumex_math_size_mismatch_exception unless both
/// ranges are exhausted. Counts what is left, so the message carries both
/// lengths.
template <typename It1, typename End1, typename It2, typename End2>
void
require_same_size (char const *function, It1 &it1, End1 const &last1, It2 &it2,
                   End2 const &last2, std::size_t count)
{
  if (!(it1 != last1) && !(it2 != last2))
    return;

  std::size_t size1 = count;
  std::size_t size2 = count;
  for (; it1 != last1; ++it1)
    ++size1;
  for (; it2 != last2; ++it2)
    ++size2;
  throw lumex_math_size_mismatch_exception (
      std::string (function) + ": size of both ranges must be equal ("
      + std::to_string (size1) + " vs " + std::to_string (size2) + ")");
}
} // namespace Detail

/**
 * @brief Checks whether a floating-point value is NaN or +-Infinity.
 * @param value The value to check.
 * @return true if `value` is NaN or infinite, false otherwise.
 */
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("return value must be used")
LUMEX_CONSTEXPR
    typename std::enable_if<std::is_floating_point<T>::value, bool>::type
    is_nan_inf (T value) LUMEX_NOEXCEPT_IF (noexcept (std::isnan (value))
                                            && noexcept (std::isinf (value)))
{
  return std::isnan (value) || std::isinf (value);
}

/**
 * @brief Exact comparison of two floating-point numbers, as `==` defines it.
 * @details For code whose rules are IEEE equality, not a tolerance: a test
 * for zero, the XPath number comparisons, a check against a value that was
 * stored and read back unchanged. `0.0` and `-0.0` are equal, two infinities
 * of the same sign are equal, and a NaN is equal to nothing, itself included.
 * This is the one place that tells the compiler's `-Wfloat-equal` the
 * comparison is intended, so a caller does not need a pragma of its own.
 * Both arguments have the same type and are taken by value, so a `volatile`
 * operand is read once. Mixed types and integers do not take part in overload
 * resolution; for approximate comparison use a tolerance of your own.
 * @tparam T A floating-point type.
 * @param[in] lhs The first number.
 * @param[in] rhs The second number.
 * @return `true` if `lhs == rhs`.
 */
template <typename T>
LUMEX_ATTRIBUTE_NODISCARD ("return value must be used")
LUMEX_CONSTEXPR
    typename std::enable_if<std::is_floating_point<T>::value, bool>::type
    exactly_equal (T lhs, T rhs) LUMEX_NOEXCEPT
{
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wfloat-equal"
#endif
  return lhs == rhs;
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif
}

/**
 * @brief Casts `sourceValue` to `TargetType`, throwing if the value is
 *        non-finite (for a floating-point source) or does not fit in
 *        `TargetType`'s range.
 * @param sourceValue The value to cast.
 * @param fieldName A human-readable name for `sourceValue`, used only to
 *        build the exception message: anything `std::ostream` prints
 *        (a string literal, `std::string`, `std::string_view`, ...).
 * @throws std::out_of_range if `sourceValue` is non-finite, or does not fit
 *         into `TargetType`'s representable range. The check is exact for
 *         every pair of types, 64-bit integers included.
 * @details A floating-point source is `float`, `double` or `long double`: a
 *          wider one (`__float128`, `std::float128_t`) is not viable, because
 *          the range is tested in `long double`.
 */
template <typename SourceType, typename TargetType, typename Name>
LUMEX_ATTRIBUTE_NODISCARD ("return value must be used")
typename std::enable_if<
    traits::is_numeric<SourceType>::value
        && traits::is_numeric<TargetType>::value
        && (!std::is_floating_point<SourceType>::value
            || integer::detail::is_standard_floating<SourceType>::value),
    TargetType>::type
    checked_narrow_cast (SourceType sourceValue, Name const &fieldName)
{
  Detail::throw_if_not_finite (
      sourceValue, fieldName,
      std::integral_constant<bool,
                             std::is_floating_point<SourceType>::value> ());

  bool const inRange = Detail::fits<TargetType> (
      sourceValue,
      std::integral_constant<bool, std::is_integral<SourceType>::value> (),
      std::integral_constant<bool, std::is_integral<TargetType>::value> ());
  if (!inRange)
    Detail::fail_out_of_range<TargetType> (sourceValue, fieldName);

  return static_cast<TargetType> (sourceValue);
}

/// @brief Absolute difference |a - b| of two integers, computed without an
/// intermediate signed underflow for unsigned types.
template <typename T, typename U>
LUMEX_CONSTEXPR typename Detail::integral_distance<T, U>::type
distance (T a, U b)
{
  using CommonType = typename Detail::numeric_common<T, U>::type;
  return (static_cast<CommonType> (a) > static_cast<CommonType> (b))
             ? (static_cast<CommonType> (a) - static_cast<CommonType> (b))
             : (static_cast<CommonType> (b) - static_cast<CommonType> (a));
}

/// @brief Overload for at least one floating-point operand: `std::abs` of the
/// difference in the common type.
template <typename T, typename U>
typename Detail::floating_distance<T, U>::type
distance (T a, U b)
{
  using CommonType = typename Detail::numeric_common<T, U>::type;
  return std::abs (static_cast<CommonType> (a) - static_cast<CommonType> (b));
}

/// @brief (a - b)^2, computed in the common type of a and b (promoted, so two
/// `short` operands give an `int`).
template <typename T, typename U>
LUMEX_CONSTEXPR typename Detail::difference_type<T, U>::type
squared_difference (T a, U b)
{
  using CommonType = typename Detail::numeric_common<T, U>::type;
  return (static_cast<CommonType> (a) - static_cast<CommonType> (b))
         * (static_cast<CommonType> (a) - static_cast<CommonType> (b));
}

/**
 * @brief Arithmetic mean of a range's elements, or `ValueType{0}` for an
 *        empty range.
 * @details The mean has the element type: for integers it is truncated
 *          (`avg ({1, 2})` is 1). `range` keeps the caller's constness, so
 *          views that can only be iterated when not const
 *          (`std::views::filter`) work as lvalues and as temporaries.
 */
template <typename Range>
typename Detail::numeric_range_value<Range>::type
avg (Range &&range)
{
  using ValueType = typename Detail::numeric_range_value<Range>::type;

  ValueType sum = ValueType (0);
  std::size_t count = 0;
  auto it = Detail::adl_begin (range);
  auto const last = Detail::adl_end (range);
  for (; it != last; ++it)
    {
      sum += *it;
      ++count;
    }

  return (count == 0)
             ? ValueType (0)
             : static_cast<ValueType> (sum / static_cast<ValueType> (count));
}

/// @brief Arithmetic mean of only the elements matching `predicate`, or
/// `ValueType{0}` if none match (or the range is empty).
template <typename Range, typename Predicate>
typename Detail::numeric_range_value<Range>::type
avg (Range &&range, Predicate predicate)
{
  using ValueType = typename Detail::numeric_range_value<Range>::type;

  ValueType sum = ValueType (0);
  std::size_t count = 0;
  auto it = Detail::adl_begin (range);
  auto const last = Detail::adl_end (range);
  for (; it != last; ++it)
    {
      ValueType const value = *it;
      if (predicate (value))
        {
          sum += value;
          ++count;
        }
    }

  return (count == 0)
             ? ValueType (0)
             : static_cast<ValueType> (sum / static_cast<ValueType> (count));
}

/// @brief Root Mean Square of a range's elements, or `ResultType{0}` for an
/// empty range.
/// @note Returns `decltype(std::sqrt(ValueType{}))` (always a floating-point
///       type, even for an integral `ValueType`), not `ValueType` itself:
///       `std::sqrt` has no integral result, and truncating it back to an
///       integer would lose the answer.
template <typename Range>
typename Detail::sqrt_result<
    typename Detail::numeric_range_value<Range>::type>::type
rms (Range &&range)
{
  using ValueType = typename Detail::numeric_range_value<Range>::type;
  using ResultType = typename Detail::sqrt_result<ValueType>::type;

  ValueType sumOfSquares = ValueType (0);
  std::size_t count = 0;
  auto it = Detail::adl_begin (range);
  auto const last = Detail::adl_end (range);
  for (; it != last; ++it)
    {
      ValueType const value = *it;
      sumOfSquares += value * value;
      ++count;
    }

  if (count == 0)
    return ResultType (0);
  return static_cast<ResultType> (
      std::sqrt (sumOfSquares / static_cast<ResultType> (count)));
}

/// @brief Root Mean Square of the element-wise product of two equally-sized
/// ranges: sqrt( 1/N * sum (x_i * y_i) ). `ResultType{0}` if both ranges are
/// empty.
/// @throws lumex_math_size_mismatch_exception if `first` and `second` have
///         different lengths (one of them empty included).
/// @note The sum is divided by N in `ResultType`, so integer ranges are not
///       truncated before the square root.
template <typename Range1, typename Range2>
typename Detail::range_pair_result<Range1, Range2>::type
rms (Range1 &&first, Range2 &&second)
{
  using CommonType =
      typename Detail::range_pair_result<Range1, Range2>::common;
  using ResultType = typename Detail::range_pair_result<Range1, Range2>::type;

  auto it1 = Detail::adl_begin (first);
  auto const last1 = Detail::adl_end (first);
  auto it2 = Detail::adl_begin (second);
  auto const last2 = Detail::adl_end (second);
  CommonType sumOfProducts = CommonType (0);
  std::size_t count = 0;
  for (; it1 != last1 && it2 != last2; ++it1, ++it2)
    {
      sumOfProducts
          += static_cast<CommonType> (*it1) * static_cast<CommonType> (*it2);
      ++count;
    }
  Detail::require_same_size ("rms", it1, last1, it2, last2, count);

  if (count == 0)
    return ResultType (0);
  return static_cast<ResultType> (
      std::sqrt (sumOfProducts / static_cast<ResultType> (count)));
}

/// @brief Root Mean Squared Error of a range against a fixed scalar:
/// sqrt( 1/N * sum (x_i - scalar)^2 ). `ResultType{0}` for an empty range.
/// @note Returns `decltype(std::sqrt(CommonType{}))` for the same reason
///       @ref rms does; the sum is divided by N in that type.
template <typename Range, typename Scalar>
typename Detail::range_scalar_result<Range, Scalar>::type
rmse (Range &&range, Scalar const &scalar)
{
  using CommonType =
      typename Detail::range_scalar_result<Range, Scalar>::common;
  using ResultType = typename Detail::range_scalar_result<Range, Scalar>::type;

  CommonType sumOfSquaredDifferences = CommonType (0);
  std::size_t count = 0;
  auto it = Detail::adl_begin (range);
  auto const last = Detail::adl_end (range);
  for (; it != last; ++it)
    {
      sumOfSquaredDifferences
          += static_cast<CommonType> (squared_difference (*it, scalar));
      ++count;
    }

  if (count == 0)
    return ResultType (0);
  return static_cast<ResultType> (
      std::sqrt (sumOfSquaredDifferences / static_cast<ResultType> (count)));
}

/// @brief Root Mean Squared Error between two equally-sized ranges:
/// sqrt( 1/N * sum (x_i - y_i)^2 ). `ResultType{0}` if both ranges are empty.
/// @throws lumex_math_size_mismatch_exception if `first` and `second` have
///         different lengths (one of them empty included).
/// @note Returns `decltype(std::sqrt(CommonType{}))` for the same reason
///       @ref rms does; the sum is divided by N in that type.
template <typename Range1, typename Range2>
typename Detail::range_pair_result<Range1, Range2>::type
rmse (Range1 &&first, Range2 &&second)
{
  using CommonType =
      typename Detail::range_pair_result<Range1, Range2>::common;
  using ResultType = typename Detail::range_pair_result<Range1, Range2>::type;

  auto it1 = Detail::adl_begin (first);
  auto const last1 = Detail::adl_end (first);
  auto it2 = Detail::adl_begin (second);
  auto const last2 = Detail::adl_end (second);
  CommonType sumOfSquaredDifferences = CommonType (0);
  std::size_t count = 0;
  for (; it1 != last1 && it2 != last2; ++it1, ++it2)
    {
      sumOfSquaredDifferences += static_cast<CommonType> (squared_difference (
          static_cast<CommonType> (*it1), static_cast<CommonType> (*it2)));
      ++count;
    }
  Detail::require_same_size ("rmse", it1, last1, it2, last2, count);

  if (count == 0)
    return ResultType (0);
  return static_cast<ResultType> (
      std::sqrt (sumOfSquaredDifferences / static_cast<ResultType> (count)));
}
} // namespace ops
} // namespace math
} // namespace core
} // namespace lumex

#endif // !LUMEX_CORE_MATH_OPS_HPP
