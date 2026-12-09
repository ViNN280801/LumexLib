/**
 * @file example_math_integer.cpp
 * @brief A walkthrough of the checked and saturating integer functions of
 * `lumex::math`: checked arithmetic, mixed signedness, shifts, integer math,
 * casts, rounding and saturating arithmetic.
 */
#include <cstdint>
#include <iostream>
#include <limits>
#include <string>

#include "lumex/core/math/LumexMath"

namespace integer = lumex::core::math::integer;

namespace
{
/// Prints a checked result: the value, or `empty` for an overflow or an
/// argument outside the domain.
template <typename T>
void
show (std::string const &call, integer::optional<T> const &result)
{
  std::cout << call << " = ";
  if (result.has_value ())
    std::cout << +*result << '\n';
  else
    std::cout << "empty\n";
}
} // namespace

int
main ()
{
  int const int_max = std::numeric_limits<int>::max ();
  int const int_min = std::numeric_limits<int>::min ();

  std::cout << "--- 1. checked arithmetic ---\n";
  show ("checked_add (2, 3)", integer::checked_add (2, 3));
  show ("checked_add (INT_MAX, 1)", integer::checked_add (int_max, 1));
  show ("checked_sub (0U, 1U)", integer::checked_sub (0U, 1U));
  show ("checked_mul (65536, 65536)", integer::checked_mul (65536, 65536));
  show ("checked_div (7, 2)", integer::checked_div (7, 2));
  show ("checked_div (7, 0)", integer::checked_div (7, 0));
  show ("checked_div (INT_MIN, -1)", integer::checked_div (int_min, -1));
  show ("checked_div_euclid (-7, 2)", integer::checked_div_euclid (-7, 2));
  show ("checked_rem (-7, 2)", integer::checked_rem (-7, 2));
  show ("checked_rem_euclid (-7, 2)", integer::checked_rem_euclid (-7, 2));
  show ("checked_neg (INT_MIN)", integer::checked_neg (int_min));
  // Both operands have one type: say it when they differ.
  short const small = 30000;
  show ("checked_add<short> (30000, 3000)",
        integer::checked_add<short> (small, 3000));
  std::int8_t const byte = 100;
  show ("checked_mul<std::int8_t> (100, 2)",
        integer::checked_mul<std::int8_t> (byte, 2));

  std::cout << "\n--- 2. mixed signedness ---\n";
  show ("checked_add_unsigned (-5, 7U)",
        integer::checked_add_unsigned (-5, 7U));
  show ("checked_sub_unsigned (INT_MIN, 1U)",
        integer::checked_sub_unsigned (int_min, 1U));
  show ("checked_add_signed (5U, -3)", integer::checked_add_signed (5U, -3));
  show ("checked_add_signed (2U, -3)", integer::checked_add_signed (2U, -3));
  show ("checked_add_unsigned (-5, (unsigned char) 200)",
        integer::checked_add_unsigned (-5, static_cast<unsigned char> (200)));

  std::cout << "\n--- 3. shifts ---\n";
  show ("checked_shl (1U, 31)", integer::checked_shl (1U, 31));
  show ("checked_shl (1U, 32)", integer::checked_shl (1U, 32));
  show ("checked_shl (3, -1)", integer::checked_shl (3, -1));
  show ("checked_shr (-8, 1)", integer::checked_shr (-8, 1));
  show ("checked_shr (255U, 8)", integer::checked_shr (255U, 8));

  std::cout << "\n--- 4. integer math ---\n";
  show ("checked_abs (-9)", integer::checked_abs (-9));
  show ("checked_abs (INT_MIN)", integer::checked_abs (int_min));
  show ("checked_pow (3, 4)", integer::checked_pow (3, 4));
  show ("checked_pow (2, 31)", integer::checked_pow (2, 31));
  show ("checked_pow (-2, 31)", integer::checked_pow (-2, 31));
  show ("checked_ilog (1000, 10)", integer::checked_ilog (1000, 10));
  show ("checked_ilog2 (1000)", integer::checked_ilog2 (1000));
  show ("checked_ilog10 (999)", integer::checked_ilog10 (999));
  show ("checked_ilog10 (0)", integer::checked_ilog10 (0));
  show ("checked_isqrt (99)", integer::checked_isqrt (99));
  show ("checked_isqrt (-1)", integer::checked_isqrt (-1));
  std::cout << "isqrt (99U) = " << integer::isqrt (99U) << '\n';
  show ("checked_next_multiple_of (11U, 5U)",
        integer::checked_next_multiple_of (11U, 5U));
  show ("checked_next_multiple_of (11U, 0U)",
        integer::checked_next_multiple_of (11U, 0U));
  show ("checked_next_power_of_two (1000U)",
        integer::checked_next_power_of_two (1000U));
  show ("checked_next_power_of_two (2147483649U)",
        integer::checked_next_power_of_two (2147483649U));

  std::cout << "\n--- 5. casts ---\n";
  show ("checked_cast_unsigned (-1)", integer::checked_cast_unsigned (-1));
  show ("checked_cast_signed (4000000000U)",
        integer::checked_cast_signed (4000000000U));
  show ("checked_cast<short> (70000)", integer::checked_cast<short> (70000));
  show ("checked_cast<short> (-300)", integer::checked_cast<short> (-300));
  show ("checked_cast<int> (2.7)", integer::checked_cast<int> (2.7));
  show ("checked_cast<int> (-2.7)", integer::checked_cast<int> (-2.7));
  show ("checked_cast<int> (2147483647.5)",
        integer::checked_cast<int> (2147483647.5));
  show ("checked_cast<unsigned> (-0.9)",
        integer::checked_cast<unsigned> (-0.9));
  show ("checked_cast<unsigned> (-1.0)",
        integer::checked_cast<unsigned> (-1.0));
  show ("checked_cast<int> (1.0e10)", integer::checked_cast<int> (1.0e10));
  show (
      "checked_cast<int> (NaN)",
      integer::checked_cast<int> (std::numeric_limits<double>::quiet_NaN ()));

  std::cout << "\n--- 6. rounding ---\n";
  show ("checked_round<int> (2.5)", integer::checked_round<int> (2.5));
  show ("checked_round<int> (-2.5)", integer::checked_round<int> (-2.5));
  show ("checked_round<int> (2.4999)", integer::checked_round<int> (2.4999));
  show ("checked_round<unsigned> (-0.4)",
        integer::checked_round<unsigned> (-0.4));
  show ("checked_round<unsigned> (-0.5)",
        integer::checked_round<unsigned> (-0.5));
  show ("checked_round<short> (32767.4)",
        integer::checked_round<short> (32767.4));
  show ("checked_round<short> (32767.5)",
        integer::checked_round<short> (32767.5));
  show (
      "checked_round<int> (infinity)",
      integer::checked_round<int> (std::numeric_limits<double>::infinity ()));
  // The caller that wants an exception builds it from the empty result.
  integer::optional<int> const channel = integer::checked_round<int> (1.0e12);
  if (!channel.has_value ())
    std::cout << "the channel number 1.0e12 does not fit an int\n";

  std::cout << "\n--- 7. saturating ---\n";
  std::cout << "saturating_add (INT_MAX, 1) = "
            << integer::saturating_add (int_max, 1) << '\n';
  std::cout << "saturating_sub (0U, 1U) = " << integer::saturating_sub (0U, 1U)
            << '\n';
  std::cout << "saturating_mul (INT_MIN, -1) = "
            << integer::saturating_mul (int_min, -1) << '\n';
  std::cout << "saturating_div (INT_MIN, -1) = "
            << integer::saturating_div (int_min, -1) << '\n';
  std::cout << "saturating_neg (INT_MIN) = "
            << integer::saturating_neg (int_min) << '\n';
  std::cout << "saturating_abs (INT_MIN) = "
            << integer::saturating_abs (int_min) << '\n';
  std::cout << "saturating_pow (-2, 33) = " << integer::saturating_pow (-2, 33)
            << '\n';
  std::cout << "saturating_cast<unsigned char> (300) = "
            << +integer::saturating_cast<unsigned char> (300) << '\n';
  std::cout << "saturating_cast<signed char> (-300) = "
            << +integer::saturating_cast<signed char> (-300) << '\n';

  std::cout << "\n=== Integer example finished ===\n";
  return 0;
}
