#include <cstddef>
#include <cstdint>
#include <locale>
#include <random>
#include <string>

#include <gtest/gtest.h>

#include "lumex/core/string/parse/LumexParseNumber.hpp"

namespace
{
namespace parse = lumex::core::string::parse;

class comma_punctuation final : public std::numpunct<char>
{
public:
  comma_punctuation () = default;
  comma_punctuation (comma_punctuation const &) = delete;
  comma_punctuation (comma_punctuation &&) = delete;
  comma_punctuation &operator= (comma_punctuation const &) = delete;
  comma_punctuation &operator= (comma_punctuation &&) = delete;
  ~comma_punctuation () override = default;

private:
  char
  do_decimal_point () const override
  {
    return ',';
  }
};

TEST (LumexNumberProperties, GlobalDecimalCommaDoesNotChangeTheGrammar)
{
  std::locale const saved = std::locale::global (
      std::locale (std::locale::classic (), new comma_punctuation));
  auto const dot = parse::parse_decimal ("2.5");
  auto const comma = parse::parse_decimal ("2,5");
  std::locale::global (saved);
  ASSERT_TRUE (dot);
  EXPECT_EQ (2.5, *dot);
  EXPECT_FALSE (comma);
}

// A reference recognizer by splitting the field at its separators.
// Inputs have at most five characters from the alphabet below. All legal
// exponents fit the range of double, all integers fit a 32-bit int.
bool
digits (std::string const &part)
{
  return !part.empty ()
         && part.find_first_not_of ("0123456789") == std::string::npos;
}

std::string
magnitude (std::string const &text)
{
  return text.find_first_of ("+-") == 0 ? text.substr (1) : text;
}

bool
decimal (std::string const &text)
{
  std::size_t const exponent = text.find ('e');
  if (exponent != std::string::npos
      && !digits (magnitude (text.substr (exponent + 1))))
    return false;
  std::string const mantissa = magnitude (text.substr (0, exponent));
  std::size_t const point = mantissa.find ('.');
  return digits (mantissa.substr (0, point))
         && (point == std::string::npos
             || digits (mantissa.substr (point + 1)));
}

TEST (LumexNumberProperties, ExhaustiveShortFieldsMatchIndependentGrammar)
{
  std::string const alphabet = "02+-.e ";
  std::size_t combinations = 1;
  for (std::size_t length = 0; length <= 5; ++length)
    {
      for (std::size_t index = 0; index < combinations; ++index)
        {
          std::string field;
          std::size_t remaining = index;
          for (std::size_t pos = 0; pos < length; ++pos)
            {
              field += alphabet[remaining % alphabet.size ()];
              remaining /= alphabet.size ();
            }
          bool const integer = digits (magnitude (field));
          ASSERT_EQ (integer, parse::parse_signed (field).has_value ())
              << field;
          ASSERT_EQ (integer && field[0] != '-',
                     parse::parse_unsigned (field).has_value ())
              << field;
          ASSERT_EQ (decimal (field),
                     parse::parse_decimal (field).has_value ())
              << field;
        }
      combinations *= alphabet.size ();
    }
}

TEST (LumexNumberProperties, EveryByteAfterADigit)
{
  for (unsigned i = 0; i <= 255; ++i)
    {
      std::string const field = std::string ("1") + static_cast<char> (i);
      bool const digit = i >= '0' && i <= '9';
      bool const space = i == ' ' || i == '\t';
      ASSERT_EQ (digit, parse::parse_signed (field).has_value ()) << i;
      ASSERT_EQ (digit, parse::parse_unsigned (field).has_value ()) << i;
      ASSERT_EQ (digit, parse::parse_decimal (field).has_value ()) << i;
      ASSERT_EQ (
          digit || space,
          parse::parse_decimal (field, parse::trim::space_tab).has_value ())
          << i;
    }
}

TEST (LumexNumberProperties, SeededRoundTripsAndByteMutations)
{
  std::mt19937 engine (0xA0751u);
  for (unsigned sample = 0; sample < 4096; ++sample)
    {
      std::uint32_t const n = engine ();
      std::string const field = std::to_string (n);
      auto const positive = parse::parse_unsigned<std::uint32_t> (field);
      auto const negative = parse::parse_signed<long long> ("-" + field);
      ASSERT_TRUE (positive && negative);
      ASSERT_EQ (n, *positive);
      ASSERT_EQ (-static_cast<long long> (n), *negative);
      std::string text = "-" + field + ".25e+0";
      auto const parsed = parse::parse_decimal (text);
      ASSERT_TRUE (parsed);
      ASSERT_EQ (-static_cast<double> (n) - 0.25, *parsed);

      // Inject a byte outside the grammar at arbitrary positions, including
      // the start, the end and all digit runs.
      char const invalid[]
          = { '\0', '\n', '\r', '\t', ' ', ',', '@', '\x7f', '\xff' };
      std::size_t const position = engine () % (text.size () + 1);
      text.insert (position, 1, invalid[engine () % sizeof (invalid)]);
      auto const rejected = parse::parse_decimal (text);
      ASSERT_FALSE (rejected) << sample;
      ASSERT_EQ (position, rejected.error ().offset) << sample;
    }
}

} // namespace
