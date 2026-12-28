#include "lumex/core/string/parse/LumexParseNumber.hpp"

int
main ()
{
  namespace parse = lumex::core::string::parse;
  auto const value = parse::parse_decimal ("-2.5");
  if (!value || *value != -2.5)
    return 1;
  auto const rounded
      = parse::to_integer (*value, parse::rounding::nearest_away);
  if (!rounded || *rounded != -3)
    return 2;
  auto const count = parse::parse_unsigned ("-1");
  if (count || count.error ().code != parse::number_errc::negative_unsigned)
    return 3;
  auto const delta = parse::parse_signed ("+42");
  if (!delta || *delta != 42)
    return 4;
#if LUMEX_EXPECTED_HAS_STD_CONVERSION
  if (delta.to_std ().value () != 42 || count.to_std ().has_value ())
    return 5;
#endif
  return 0;
}
