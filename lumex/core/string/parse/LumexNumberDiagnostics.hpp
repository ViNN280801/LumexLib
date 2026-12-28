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
 * @file LumexNumberDiagnostics.hpp
 * @brief Optional LumexFormat messages and a logging adapter for number
 * errors.
 * @details Link lumex::fmt in addition to the parser dependencies.
 * These helpers require a compiler with exceptions enabled.
 */
#ifndef LUMEX_CORE_STRING_PARSE_NUMBER_DIAGNOSTICS_HPP
#define LUMEX_CORE_STRING_PARSE_NUMBER_DIAGNOSTICS_HPP

#include <string>
#include <utility>

#include "lumex/core/string/parse/LumexParseNumber.hpp"
#include "lumex/core/utility/attr/LumexAttributes.hpp"
#include "lumex/core/utility/macros/LumexKeywords.hpp"

#if LUMEX_COMPILER_HAS_EXCEPTIONS
#include "lumex/core/fmt/LumexFormat.hpp"

namespace lumex
{
namespace core
{
namespace string
{
namespace parse
{
namespace detail
{
inline char const *
reason (number_errc code) LUMEX_NOEXCEPT
{
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wcovered-switch-default"
#endif
  switch (code)
    {
    case number_errc::empty:
      return "empty input";
    case number_errc::multiple_signs:
      return "multiple signs";
    case number_errc::negative_unsigned:
      return "minus on an unsigned integer";
    case number_errc::expected_digit:
      return "expected a decimal digit";
    case number_errc::trailing_character:
      return "unexpected trailing character";
    case number_errc::out_of_range:
      return "out of range";
    case number_errc::underflow:
      return "nonzero decimal rounded to zero";
    case number_errc::non_finite:
      return "non-finite value";
    case number_errc::invalid_rounding:
      return "invalid rounding mode";
    case number_errc::conversion_failed:
      return "decimal conversion failed";
    default:
      return "unknown number error";
    }
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
}
} // namespace detail

/**
 * @brief Format an error as a single line, including its escaped input.
 * @param error Diagnostic returned by a parser or to_integer.
 * @return A LumexFormat message with the target type and reason.
 */
LUMEX_ATTRIBUTE_NODISCARD (
    "Discarding the message loses the formatted diagnostic")
inline std::string
format_number_error (number_error_t const &error)
{
  char const *const reason = detail::reason (error.code);
  if (error.offset == detail::view::npos)
    return fmt::format ("Cannot convert \"{}\" to {}: {}", error.preview,
                        error.target, reason);
  return fmt::format ("Cannot parse \"{}\" as {} at byte {}: {}",
                      error.preview, error.target, error.offset, reason);
}

/**
 * @brief Report a number error without letting a logging exception escape.
 * @param error Diagnostic returned by a parser or to_integer.
 * @param logger Callable accepting a string by const reference. The string
 * is valid only during the call. Copy it for asynchronous delivery.
 * @return True when formatting and the call completed without an exception.
 */
template <typename Logger>
LUMEX_ATTRIBUTE_NODISCARD (
    "A false result reports a formatting or logging failure")
inline bool log_number_error (number_error_t const &error,
                              Logger &&logger) LUMEX_NOEXCEPT
{
  try
    {
      std::string const message = format_number_error (error);
      std::forward<Logger> (logger) (message);
      return true;
    }
  catch (...)
    {
      return false;
    }
}
} // namespace parse
} // namespace string
} // namespace core
} // namespace lumex
#endif // LUMEX_COMPILER_HAS_EXCEPTIONS

#endif // !LUMEX_CORE_STRING_PARSE_NUMBER_DIAGNOSTICS_HPP
