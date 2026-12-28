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
 * @file LumexJsonDraft7Values.hpp
 * @brief Type, size and equality rules shared by draft-07 assertions.
 */
#ifndef LUMEX_APPLIED_JSON_SCHEMA_JSON_DRAFT7_VALUES_HPP
#define LUMEX_APPLIED_JSON_SCHEMA_JSON_DRAFT7_VALUES_HPP

#include <cmath>
#include <cstddef>
#include <string>

#include <nlohmann/json.hpp>

namespace lumex
{
namespace applied
{
namespace json
{
namespace schema
{
namespace detail
{
class draft7_values final
{
  using value_t = nlohmann::json;

public:
  draft7_values () = delete;
  draft7_values (draft7_values const &) = delete;
  draft7_values (draft7_values &&) = delete;
  draft7_values &operator= (draft7_values const &) = delete;
  draft7_values &operator= (draft7_values &&) = delete;
  ~draft7_values () = delete;

  static bool
  integer (value_t const &value)
  {
    if (value.is_number_integer ())
      return true;
    if (!value.is_number_float ())
      return false;
    double const number = value.get<double> ();
    return std::isfinite (number) && !(std::floor (number) < number);
  }

  static bool
  valid_type (value_t const &name)
  {
    return name == "null" || name == "boolean" || name == "string"
           || name == "number" || name == "integer" || name == "object"
           || name == "array";
  }

  static bool
  matches_type (value_t const &names, value_t const &value)
  {
    if (names.is_array ())
      {
        for (auto const &name : names)
          if (matches_type (name, value))
            return true;
        return false;
      }
    if (names == "integer")
      return integer (value);
    if (names == "number")
      return value.is_number ();
    return names == value.type_name ();
  }

  // Parsed JSON strings are UTF-8. Each code point has one leading byte.
  static std::size_t
  length (std::string const &text)
  {
    std::size_t size = 0;
    for (char byte : text)
      if ((static_cast<unsigned char> (byte) & 0xc0U) != 0x80U)
        ++size;
    return size;
  }

  // Casting both operands to double can merge distinct integer enum members
  // and bounds outside the range of consecutive representable integers.
  static int
  compare (value_t const &a, value_t const &b)
  {
    if (!a.is_number_float () && !b.is_number_float ())
      return _integers (a, b);
    if (!a.is_number_float ())
      return -_mixed (b.get<double> (), a);
    if (!b.is_number_float ())
      return _mixed (a.get<double> (), b);
    return _order (a.get<double> (), b.get<double> ());
  }

  static bool
  equal (value_t const &a, value_t const &b)
  {
    if (a.is_number () && b.is_number ())
      return compare (a, b) == 0;
    if (a.type () != b.type () || a.size () != b.size ())
      return false;
    if (!a.is_structured ())
      return a == b;
    auto other = b.cbegin ();
    for (auto it = a.cbegin (); it != a.cend (); ++it, ++other)
      if ((a.is_object () && it.key () != other.key ())
          || !equal (*it, *other))
        return false;
    return true;
  }

private:
  template <typename Number>
  static int
  _order (Number a, Number b)
  {
    return a < b ? -1 : (b < a ? 1 : 0);
  }

  static int
  _integers (value_t const &a, value_t const &b)
  {
    using signed_t = value_t::number_integer_t;
    using unsigned_t = value_t::number_unsigned_t;
    bool const negative_a = !a.is_number_unsigned () && a.get<signed_t> () < 0;
    bool const negative_b = !b.is_number_unsigned () && b.get<signed_t> () < 0;
    if (negative_a != negative_b)
      return negative_a ? -1 : 1;
    return negative_a ? _order (a.get<signed_t> (), b.get<signed_t> ())
                      : _order (a.get<unsigned_t> (), b.get<unsigned_t> ());
  }

  static int
  _mixed (double a, value_t const &b)
  {
    // nlohmann::json stores signed and unsigned 64-bit integers. Check the
    // exclusive upper bound before conversion, even where long double and
    // double have the same precision.
    if (a < -std::ldexp (1.0, 63))
      return -1;
    if (a >= std::ldexp (1.0, 64))
      return 1;
    auto const whole
        = a < 0 ? value_t (static_cast<value_t::number_integer_t> (a))
                : value_t (static_cast<value_t::number_unsigned_t> (a));
    int const result = _integers (whole, b);
    return result != 0 ? result : _order (a, std::trunc (a));
  }
};
} // namespace detail
} // namespace schema
} // namespace json
} // namespace applied
} // namespace lumex

#endif // !LUMEX_APPLIED_JSON_SCHEMA_JSON_DRAFT7_VALUES_HPP
