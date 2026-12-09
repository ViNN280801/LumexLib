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
 * @file LumexIntegerDetail.hpp
 * @brief The machinery of `LumexIntegerArithmetic.hpp`: the type set, the
 * unsigned and signed twins, the limits, and the two back ends of checked
 * addition, subtraction and multiplication.
 * @details Not a public interface: include `LumexIntegerArithmetic.hpp`. The
 * trait `traits::is_signed_or_unsigned_integer` and the aliases `int128` and
 * `uint128` declared here are public through that header.
 *
 * The type set is the standard signed and unsigned integer types
 * ([basic.fundamental]/1-2, so `std::int8_t` and `std::uint8_t` are in) and
 * `__int128` where `LUMEX_HAS_INT128`; `bool` and the character types are not.
 * The standard traits are not used for it: with `-std=c++NN` `__int128` is
 * neither integral nor accepted by `std::make_unsigned`, and its limits are
 * specialized by some libraries only, so the set, the twins and the limits are
 * the library's own and the same in `-std=c++NN` and `-std=gnu++NN`.
 *
 * The back ends are `detail::portable` (plain comparisons against the limits,
 * every compiler) and `detail::builtin` (`__builtin_{add,sub,mul}_overflow`,
 * where `LUMEX_MATH_INTEGER_HAS_BUILTIN_OVERFLOW`). Both are always compiled
 * where they exist and the tests call each directly; `detail::backend` names
 * the one the public functions use.
 */
#ifndef LUMEX_CORE_MATH_INTEGER_INTEGER_DETAIL_HPP
#define LUMEX_CORE_MATH_INTEGER_INTEGER_DETAIL_HPP

#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "lumex/core/optional/opt/LumexOptional.hpp"
#include "lumex/core/utility/attr/LumexAttributes.hpp"
#include "lumex/core/utility/compiler/LumexCheckFeatures.hpp"
#include "lumex/core/utility/macros/LumexKeywords.hpp"
#include "lumex/core/utility/traits/LumexOneOf.hpp"

/**
 * @def LUMEX_MATH_INTEGER_HAS_BUILTIN_OVERFLOW
 * @brief 1 when the compiler has `__builtin_add_overflow` and its two
 * siblings: GCC, Clang and clang-cl (which defines `_MSC_VER` as well, so the
 * test is never `!defined(_MSC_VER)`), 0 for cl.exe.
 * @details It may be predefined to 0
 * (`-DLUMEX_MATH_INTEGER_HAS_BUILTIN_OVERFLOW=0`) so that the public functions
 * use `detail::portable` on any compiler; the tests build their suite that way
 * once more, which checks the cl.exe back end on Linux. Only 0 may be
 * predefined: 1 on a compiler without the builtins is an error. Every
 * translation unit of a program must see the same value.
 */
#ifndef LUMEX_MATH_INTEGER_HAS_BUILTIN_OVERFLOW
#if defined(__GNUC__) || defined(__clang__)
#define LUMEX_MATH_INTEGER_HAS_BUILTIN_OVERFLOW 1
#else
#define LUMEX_MATH_INTEGER_HAS_BUILTIN_OVERFLOW 0
#endif
#elif LUMEX_MATH_INTEGER_HAS_BUILTIN_OVERFLOW                                 \
    && !(defined(__GNUC__) || defined(__clang__))
#error "LUMEX_MATH_INTEGER_HAS_BUILTIN_OVERFLOW may only be predefined to 0"
#endif

namespace lumex
{
namespace core
{
namespace math
{
namespace integer
{
using ::lumex::core::optional::opt::optional;

#if LUMEX_HAS_INT128
/// @brief `__int128`, spelled so that `-Wpedantic` stays quiet.
__extension__ using int128 = __int128;
/// @brief `unsigned __int128`, spelled so that `-Wpedantic` stays quiet.
__extension__ using uint128 = unsigned __int128;
#endif

namespace traits
{
/// @brief `T` is one of the standard signed and unsigned integer types
/// (`signed char`, `short`, `int`, `long`, `long long` and the unsigned
/// twins) or, where `LUMEX_HAS_INT128`, `int128` or `uint128`; cv-qualifiers
/// are ignored.
/// @details Not `bool`, `char`, `wchar_t`, `char8_t`, `char16_t`, `char32_t`.
/// The value is the same in `-std=c++NN` and `-std=gnu++NN`.
template <typename T>
struct is_signed_or_unsigned_integer
    : ::lumex::core::utility::traits::meta::is_one_of<
          T, signed char, short, int, long, long long, unsigned char,
          unsigned short, unsigned int, unsigned long, unsigned long long
#if LUMEX_HAS_INT128
          ,
          int128, uint128
#endif
          >
{
};

#if LUMEX_HAS_CONCEPTS
/// @brief C++20 spelling of @ref is_signed_or_unsigned_integer.
template <typename T>
concept SignedOrUnsignedInteger = is_signed_or_unsigned_integer<T>::value;
#endif
} // namespace traits

namespace detail
{
// ====================== The twins ====================== //

/// @brief The signed and the unsigned type of one width.
template <typename Signed, typename Unsigned> struct twin_pair
{
  using signed_type = Signed;
  using unsigned_type = Unsigned;
};

/// @brief The twins of `T`; empty (no members) for a type outside the set, so
/// that a function using them is not viable for it.
template <typename T> struct twin
{
};

template <> struct twin<signed char> : twin_pair<signed char, unsigned char>
{
};
template <> struct twin<unsigned char> : twin_pair<signed char, unsigned char>
{
};
template <> struct twin<short> : twin_pair<short, unsigned short>
{
};
template <> struct twin<unsigned short> : twin_pair<short, unsigned short>
{
};
template <> struct twin<int> : twin_pair<int, unsigned int>
{
};
template <> struct twin<unsigned int> : twin_pair<int, unsigned int>
{
};
template <> struct twin<long> : twin_pair<long, unsigned long>
{
};
template <> struct twin<unsigned long> : twin_pair<long, unsigned long>
{
};
template <> struct twin<long long> : twin_pair<long long, unsigned long long>
{
};
template <>
struct twin<unsigned long long> : twin_pair<long long, unsigned long long>
{
};
#if LUMEX_HAS_INT128
template <> struct twin<int128> : twin_pair<int128, uint128>
{
};
template <> struct twin<uint128> : twin_pair<int128, uint128>
{
};
#endif

/// @brief The unsigned type of the width of `T`, as `std::make_unsigned_t`
/// but for the whole set (128 bits included).
template <typename T>
using make_unsigned_t =
    typename twin<typename std::remove_cv<T>::type>::unsigned_type;

/// @brief The signed type of the width of `T`.
template <typename T>
using make_signed_t =
    typename twin<typename std::remove_cv<T>::type>::signed_type;

/// @brief `T` is a signed type of the set (false outside it).
template <typename T, bool = traits::is_signed_or_unsigned_integer<T>::value>
struct is_signed_integer : std::false_type
{
};

template <typename T>
struct is_signed_integer<T, true>
    : std::is_same<typename std::remove_cv<T>::type, make_signed_t<T>>
{
};

/// @brief `T` is an unsigned type of the set (false outside it).
template <typename T>
struct is_unsigned_integer
    : std::integral_constant<bool,
                             traits::is_signed_or_unsigned_integer<T>::value
                                 && !is_signed_integer<T>::value>
{
};

/// @brief The tag `std::true_type` for a signed `T`, `std::false_type` for an
/// unsigned one.
template <typename T>
using sign_tag = std::integral_constant<bool, is_signed_integer<T>::value>;

// The return types of the public functions: the result when the condition
// holds, no viable function otherwise.

/// @brief `R` when `T` is in the set.
template <typename T, typename R>
using if_integer =
    typename std::enable_if<traits::is_signed_or_unsigned_integer<T>::value,
                            R>::type;

/// @brief `R` when `T` and `U` are both in the set.
template <typename T, typename U, typename R>
using if_integer2 = typename std::enable_if<
    traits::is_signed_or_unsigned_integer<T>::value
        && traits::is_signed_or_unsigned_integer<U>::value,
    R>::type;

/// @brief `R` when `T` is a signed type of the set.
template <typename T, typename R>
using if_signed =
    typename std::enable_if<is_signed_integer<T>::value, R>::type;

/// @brief `R` when `T` is an unsigned type of the set.
template <typename T, typename R>
using if_unsigned =
    typename std::enable_if<is_unsigned_integer<T>::value, R>::type;

/// @brief `R` when `T` is signed and `U` is in the set (shift counts and
/// exponents of signed functions need no more than this).
template <typename T, typename U, typename R>
using if_signed_and_integer = typename std::enable_if<
    is_signed_integer<T>::value
        && traits::is_signed_or_unsigned_integer<U>::value,
    R>::type;

// ====================== The limits ====================== //

template <typename T, bool = is_signed_integer<T>::value> struct limits_impl;

template <typename T> struct limits_impl<T, false>
{
  static LUMEX_CONSTEXPR T
  lowest () LUMEX_NOEXCEPT
  {
    return static_cast<T> (0);
  }
  static LUMEX_CONSTEXPR T
  highest () LUMEX_NOEXCEPT
  {
    return static_cast<T> (~static_cast<T> (0));
  }
  /// The number of value bits.
  static LUMEX_CONSTEXPR int
  digits () LUMEX_NOEXCEPT
  {
    return static_cast<int> (sizeof (T) * CHAR_BIT);
  }
};

template <typename T> struct limits_impl<T, true>
{
  static LUMEX_CONSTEXPR T
  highest () LUMEX_NOEXCEPT
  {
    return static_cast<T> (
        static_cast<make_unsigned_t<T>> (~static_cast<make_unsigned_t<T>> (0))
        >> 1);
  }
  static LUMEX_CONSTEXPR T
  lowest () LUMEX_NOEXCEPT
  {
    return static_cast<T> (-limits_impl::highest () - 1);
  }
  static LUMEX_CONSTEXPR int
  digits () LUMEX_NOEXCEPT
  {
    return static_cast<int> (sizeof (T) * CHAR_BIT) - 1;
  }
};

/// @brief `lowest ()`, `highest ()` and `digits ()` of a type of the set, as
/// `std::numeric_limits` but for all of it, and without the strict-mode gap
/// of `__int128`. `bits ()` is the width, the digits of the unsigned twin.
template <typename T>
struct limits : limits_impl<typename std::remove_cv<T>::type>
{
  static LUMEX_CONSTEXPR int
  bits () LUMEX_NOEXCEPT
  {
    return static_cast<int> (sizeof (T) * CHAR_BIT);
  }
};

/// @brief Whether `T` is signed and `U` is an unsigned type of the set whose
/// value digits fit the digits of `make_unsigned_t<T>` (no wider than `T`).
/// The digits are compared through the library's own limits, so the answer
/// does not depend on the standard traits.
template <typename T, typename U,
          bool = is_signed_integer<T>::value && is_unsigned_integer<U>::value>
struct narrow_unsigned : std::false_type
{
};

template <typename T, typename U>
struct narrow_unsigned<T, U, true>
    : std::integral_constant<bool, (limits<U>::digits ()
                                    <= limits<make_unsigned_t<T>>::digits ())>
{
};

/// @brief Whether `T` is unsigned and `U` is a signed type of the set whose
/// value digits fit the digits of `make_signed_t<T>`.
template <typename T, typename U,
          bool = is_unsigned_integer<T>::value && is_signed_integer<U>::value>
struct narrow_signed : std::false_type
{
};

template <typename T, typename U>
struct narrow_signed<T, U, true>
    : std::integral_constant<bool, (limits<U>::digits ()
                                    <= limits<make_signed_t<T>>::digits ())>
{
};

/// @brief `R` when `T` is a signed type of the set and `U` an unsigned type
/// of the set that fits `make_unsigned_t<T>` (digits no more than `T`'s).
template <typename T, typename U, typename R>
using if_signed_and_narrow_unsigned =
    typename std::enable_if<narrow_unsigned<T, U>::value, R>::type;

/// @brief `R` when `T` is an unsigned type of the set and `U` a signed type
/// of the set that fits `make_signed_t<T>` (digits no more than `T`'s).
template <typename T, typename U, typename R>
using if_unsigned_and_narrow_signed =
    typename std::enable_if<narrow_signed<T, U>::value, R>::type;

// ====================== Results ====================== //

template <typename T>
LUMEX_CONSTEXPR optional<T>
some (T value) LUMEX_NOEXCEPT
{
  return optional<T> (value);
}

template <typename T>
LUMEX_CONSTEXPR optional<T>
none () LUMEX_NOEXCEPT
{
  return optional<T> ();
}

// ====================== Wrapping helpers ====================== //

/// @brief The type in which the operations of the unsigned `U` are done: the
/// operands of `unsigned char` and `unsigned short` promote to `int`, where
/// `unsigned short * unsigned short` overflows (undefined), so they go through
/// `unsigned int`.
template <typename U>
using work_t = typename std::conditional<(sizeof (U) < sizeof (unsigned int)),
                                         unsigned int, U>::type;

template <typename U>
LUMEX_CONSTEXPR U
wrap_add (U a, U b) LUMEX_NOEXCEPT
{
  return static_cast<U> (static_cast<work_t<U>> (a)
                         + static_cast<work_t<U>> (b));
}

template <typename U>
LUMEX_CONSTEXPR U
wrap_sub (U a, U b) LUMEX_NOEXCEPT
{
  return static_cast<U> (static_cast<work_t<U>> (a)
                         - static_cast<work_t<U>> (b));
}

template <typename U>
LUMEX_CONSTEXPR U
wrap_mul (U a, U b) LUMEX_NOEXCEPT
{
  return static_cast<U> (static_cast<work_t<U>> (a)
                         * static_cast<work_t<U>> (b));
}

/// @brief `a` as the unsigned twin (modulo 2^bits, defined).
template <typename T>
LUMEX_CONSTEXPR make_unsigned_t<T>
to_unsigned (T a) LUMEX_NOEXCEPT
{
  return static_cast<make_unsigned_t<T>> (a);
}

/// @brief The signed `T` that is `u` modulo 2^bits (implementation-defined
/// before C++20, modulo on GCC, Clang and MSVC).
template <typename T>
LUMEX_CONSTEXPR T
from_unsigned (make_unsigned_t<T> u) LUMEX_NOEXCEPT
{
  return static_cast<T> (u);
}

/// @brief `-a` modulo 2^bits (the negation of the unsigned twin), defined for
/// every `a`; callers refuse `lowest` first where the result must be exact.
template <typename T>
LUMEX_CONSTEXPR T
wrapping_neg (T a) LUMEX_NOEXCEPT
{
  return detail::from_unsigned<T> (detail::wrap_sub (
      static_cast<make_unsigned_t<T>> (0), detail::to_unsigned (a)));
}

/// @brief `a < 0`; false for an unsigned type without comparing.
template <typename T>
LUMEX_CONSTEXPR bool
is_negative (T a, std::true_type) LUMEX_NOEXCEPT
{
  return a < static_cast<T> (0);
}

template <typename T>
LUMEX_CONSTEXPR bool
is_negative (T, std::false_type) LUMEX_NOEXCEPT
{
  return false;
}

template <typename T>
LUMEX_CONSTEXPR bool
is_negative (T a) LUMEX_NOEXCEPT
{
  return detail::is_negative (a, sign_tag<T> ());
}

/// @brief `0 <= n < limit`, for a count `n` of any type of the set and a
/// positive `limit` of at most 128.
template <typename Count>
LUMEX_CONSTEXPR bool
count_below (Count n, int limit) LUMEX_NOEXCEPT
{
  return !detail::is_negative (n)
         && static_cast<make_unsigned_t<Count>> (n)
                < static_cast<make_unsigned_t<Count>> (limit);
}

// ====================== The portable back end ====================== //

/// @brief Comparisons against the limits: no wider type, no builtin, defined
/// for every operand (the unsigned twin does the arithmetic that may wrap).
namespace portable
{
template <typename T>
LUMEX_CONSTEXPR_CXX14 bool
add_overflows (T a, T b, std::true_type) LUMEX_NOEXCEPT
{
  return b > static_cast<T> (0) ? a > limits<T>::highest () - b
                                : a < limits<T>::lowest () - b;
}

template <typename T>
LUMEX_CONSTEXPR_CXX14 bool
add_overflows (T a, T b, std::false_type) LUMEX_NOEXCEPT
{
  return a > static_cast<T> (limits<T>::highest () - b);
}

template <typename T>
LUMEX_CONSTEXPR_CXX14 bool
sub_overflows (T a, T b, std::true_type) LUMEX_NOEXCEPT
{
  return b < static_cast<T> (0) ? a > limits<T>::highest () + b
                                : a < limits<T>::lowest () + b;
}

template <typename T>
LUMEX_CONSTEXPR_CXX14 bool
sub_overflows (T a, T b, std::false_type) LUMEX_NOEXCEPT
{
  return a < b;
}

template <typename T>
LUMEX_CONSTEXPR_CXX14 bool
mul_overflows (T a, T b, std::true_type) LUMEX_NOEXCEPT
{
  if (a > static_cast<T> (0))
    {
      if (b > static_cast<T> (0))
        return a > limits<T>::highest () / b;
      return b < limits<T>::lowest () / a;
    }
  if (b > static_cast<T> (0))
    return a < limits<T>::lowest () / b;
  return a != static_cast<T> (0) && b < limits<T>::highest () / a;
}

template <typename T>
LUMEX_CONSTEXPR_CXX14 bool
mul_overflows (T a, T b, std::false_type) LUMEX_NOEXCEPT
{
  return a != static_cast<T> (0) && b > limits<T>::highest () / a;
}

template <typename T>
LUMEX_CONSTEXPR_CXX14 optional<T>
add (T a, T b) LUMEX_NOEXCEPT
{
  return portable::add_overflows (a, b, sign_tag<T> ())
             ? detail::none<T> ()
             : detail::some<T> (detail::from_unsigned<T> (detail::wrap_add (
                   detail::to_unsigned (a), detail::to_unsigned (b))));
}

template <typename T>
LUMEX_CONSTEXPR_CXX14 optional<T>
sub (T a, T b) LUMEX_NOEXCEPT
{
  return portable::sub_overflows (a, b, sign_tag<T> ())
             ? detail::none<T> ()
             : detail::some<T> (detail::from_unsigned<T> (detail::wrap_sub (
                   detail::to_unsigned (a), detail::to_unsigned (b))));
}

template <typename T>
LUMEX_CONSTEXPR_CXX14 optional<T>
mul (T a, T b) LUMEX_NOEXCEPT
{
  return portable::mul_overflows (a, b, sign_tag<T> ())
             ? detail::none<T> ()
             : detail::some<T> (detail::from_unsigned<T> (detail::wrap_mul (
                   detail::to_unsigned (a), detail::to_unsigned (b))));
}

/// @brief Signed `a + b` with `b` of the unsigned twin. `b <= MAX - a` holds
/// exactly when the sum fits, and `MAX - a` is below 2^bits.
template <typename T>
LUMEX_CONSTEXPR_CXX14 optional<T>
add_unsigned (T a, make_unsigned_t<T> b) LUMEX_NOEXCEPT
{
  return b > detail::wrap_sub (detail::to_unsigned (limits<T>::highest ()),
                               detail::to_unsigned (a))
             ? detail::none<T> ()
             : detail::some<T> (detail::from_unsigned<T> (
                   detail::wrap_add (detail::to_unsigned (a), b)));
}

/// @brief Signed `a - b` with `b` of the unsigned twin. `b <= a - MIN` holds
/// exactly when the difference fits, and `a - MIN` is below 2^bits.
template <typename T>
LUMEX_CONSTEXPR_CXX14 optional<T>
sub_unsigned (T a, make_unsigned_t<T> b) LUMEX_NOEXCEPT
{
  return b > detail::wrap_sub (detail::to_unsigned (a),
                               detail::to_unsigned (limits<T>::lowest ()))
             ? detail::none<T> ()
             : detail::some<T> (detail::from_unsigned<T> (
                   detail::wrap_sub (detail::to_unsigned (a), b)));
}

/// @brief Unsigned `a + b` with `b` of the signed twin.
template <typename T>
LUMEX_CONSTEXPR_CXX14 optional<T>
add_signed (T a, make_signed_t<T> b) LUMEX_NOEXCEPT
{
  return b >= static_cast<make_signed_t<T>> (0)
             ? (static_cast<T> (b)
                        > detail::wrap_sub (limits<T>::highest (), a)
                    ? detail::none<T> ()
                    : detail::some<T> (
                          detail::wrap_add (a, static_cast<T> (b))))
             : (detail::wrap_sub (static_cast<T> (0), static_cast<T> (b)) > a
                    ? detail::none<T> ()
                    : detail::some<T> (detail::wrap_sub (
                          a, detail::wrap_sub (static_cast<T> (0),
                                               static_cast<T> (b)))));
}
} // namespace portable

// ====================== The builtin back end ====================== //

#if LUMEX_MATH_INTEGER_HAS_BUILTIN_OVERFLOW
/// @brief `__builtin_{add,sub,mul}_overflow`: one flag test after the
/// operation, `constexpr` from C++14 (a local holds the result).
namespace builtin
{
template <typename T>
LUMEX_CONSTEXPR_CXX14 optional<T>
add (T a, T b) LUMEX_NOEXCEPT
{
  T result = static_cast<T> (0);
  if (__builtin_add_overflow (a, b, &result))
    return detail::none<T> ();
  return detail::some<T> (result);
}

template <typename T>
LUMEX_CONSTEXPR_CXX14 optional<T>
sub (T a, T b) LUMEX_NOEXCEPT
{
  T result = static_cast<T> (0);
  if (__builtin_sub_overflow (a, b, &result))
    return detail::none<T> ();
  return detail::some<T> (result);
}

template <typename T>
LUMEX_CONSTEXPR_CXX14 optional<T>
mul (T a, T b) LUMEX_NOEXCEPT
{
  T result = static_cast<T> (0);
  if (__builtin_mul_overflow (a, b, &result))
    return detail::none<T> ();
  return detail::some<T> (result);
}

template <typename T>
LUMEX_CONSTEXPR_CXX14 optional<T>
add_unsigned (T a, make_unsigned_t<T> b) LUMEX_NOEXCEPT
{
  T result = static_cast<T> (0);
  if (__builtin_add_overflow (a, b, &result))
    return detail::none<T> ();
  return detail::some<T> (result);
}

template <typename T>
LUMEX_CONSTEXPR_CXX14 optional<T>
sub_unsigned (T a, make_unsigned_t<T> b) LUMEX_NOEXCEPT
{
  T result = static_cast<T> (0);
  if (__builtin_sub_overflow (a, b, &result))
    return detail::none<T> ();
  return detail::some<T> (result);
}

template <typename T>
LUMEX_CONSTEXPR_CXX14 optional<T>
add_signed (T a, make_signed_t<T> b) LUMEX_NOEXCEPT
{
  T result = static_cast<T> (0);
  if (__builtin_add_overflow (a, b, &result))
    return detail::none<T> ();
  return detail::some<T> (result);
}
} // namespace builtin

namespace backend = builtin;
#else
namespace backend = portable;
#endif

// ====================== Range of a conversion ====================== //

/// @brief Whether `value` of the integer type `Source` is representable as
/// the integer type `Target`.
/// @details Four cases of signedness, each decided by the widths so that no
/// comparison is trivially true.
template <typename Target, typename Source,
          bool SourceSigned = is_signed_integer<Source>::value,
          bool TargetSigned = is_signed_integer<Target>::value>
struct integer_fit;

// Both signed, or both unsigned.
template <typename Target, typename Source, bool Signed>
struct integer_fit<Target, Source, Signed, Signed>
{
  static LUMEX_CONSTEXPR bool
  check (Source value) LUMEX_NOEXCEPT
  {
    return integer_fit::check (
        value,
        std::integral_constant<bool, (sizeof (Target) >= sizeof (Source))> ());
  }

private:
  static LUMEX_CONSTEXPR bool
  check (Source, std::true_type) LUMEX_NOEXCEPT
  {
    return true;
  }
  static LUMEX_CONSTEXPR bool
  check (Source value, std::false_type) LUMEX_NOEXCEPT
  {
    return value >= static_cast<Source> (limits<Target>::lowest ())
           && value <= static_cast<Source> (limits<Target>::highest ());
  }
};

// Signed source, unsigned target: negative never fits.
template <typename Target, typename Source>
struct integer_fit<Target, Source, true, false>
{
  static LUMEX_CONSTEXPR bool
  check (Source value) LUMEX_NOEXCEPT
  {
    return !(value < static_cast<Source> (0))
           && integer_fit::above (
               value, std::integral_constant<bool, (sizeof (Target)
                                                    >= sizeof (Source))> ());
  }

private:
  static LUMEX_CONSTEXPR bool
  above (Source, std::true_type) LUMEX_NOEXCEPT
  {
    return true;
  }
  static LUMEX_CONSTEXPR bool
  above (Source value, std::false_type) LUMEX_NOEXCEPT
  {
    return value <= static_cast<Source> (limits<Target>::highest ());
  }
};

// Unsigned source, signed target.
template <typename Target, typename Source>
struct integer_fit<Target, Source, false, true>
{
  static LUMEX_CONSTEXPR bool
  check (Source value) LUMEX_NOEXCEPT
  {
    return integer_fit::check (
        value,
        std::integral_constant<bool, (sizeof (Target) > sizeof (Source))> ());
  }

private:
  static LUMEX_CONSTEXPR bool
  check (Source, std::true_type) LUMEX_NOEXCEPT
  {
    return true;
  }
  static LUMEX_CONSTEXPR bool
  check (Source value, std::false_type) LUMEX_NOEXCEPT
  {
    return value <= static_cast<Source> (limits<Target>::highest ());
  }
};

/// @brief `T` is `float`, `double` or `long double` (cv ignored): the
/// floating-point types whose range `fits_floating` can test in `long double`.
/// A wider one (`__float128`, `std::float128_t`) would be rounded onto a bound
/// there, so the functions with a floating-point source take these three only.
template <typename T>
struct is_standard_floating
    : ::lumex::core::utility::traits::meta::is_one_of<
          typename std::remove_cv<T>::type, float, double, long double>
{
};

/// @brief Whether the floating-point `value` lies in the range of the integer
/// `Target`, compared in the floating-point type `Wide` (a fraction inside the
/// range counts as inside; NaN and the infinities do not fit).
/// @details With `Wide` = `long double`, which is only `double` on MSVC, the
/// maximum of a 64-bit target rounds up to 2^63 or 2^64, so the exclusive
/// power-of-two bound `2^digits` (exact in any binary floating-point type) is
/// checked as well. The lowest value (0 or -2^digits) is always exact. The
/// tests call it with `double` to reach that case on every platform.
template <typename Wide, typename Target, typename Floating>
bool
fits_floating_in (Floating value)
{
  Wide const v = static_cast<Wide> (value);
  Wide const lowest = static_cast<Wide> (limits<Target>::lowest ());
  Wide const highest = static_cast<Wide> (limits<Target>::highest ());
  Wide const bound
      = std::ldexp (static_cast<Wide> (1), limits<Target>::digits ());
  return !(v < lowest) && !(v > highest) && v < bound;
}

/// @brief `fits_floating_in` in `long double`. Shared with
/// `ops::checked_narrow_cast`.
template <typename Target, typename Floating>
bool
fits_floating (Floating value)
{
  return detail::fits_floating_in<long double, Target> (value);
}
} // namespace detail
} // namespace integer
} // namespace math
} // namespace core
} // namespace lumex

#endif // !LUMEX_CORE_MATH_INTEGER_INTEGER_DETAIL_HPP
