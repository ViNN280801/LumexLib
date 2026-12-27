// Compile twice, once against v2.0.4.1 and once against the current headers.
// Link both ways so that either object can supply a shared inline definition.

#include "lumex/core/units/LumexUnits"

namespace u = lumex::core::units;

namespace
{
bool
check_pressure (u::unit_id id, char const *previous, char const *corrected)
{
  auto const in = u::script::russian;
  auto const legacy = u::lookup (previous, in);
  if (!legacy.has_value () || legacy.value ().unit != id)
    return false;
  auto const updated = u::lookup (corrected, in);
#if defined(LUMEX_TEST_PREVIOUS_CATALOG)
  if (updated.has_value ())
    return false;
  char const *expected = previous;
#else
  if (!updated.has_value () || updated.value ().unit != id)
    return false;
  char const *expected = corrected;
#endif
  auto const text = u::format_symbol (legacy.value (), in);
  auto const symbol = u::canonical_symbol (id, in);
  return text.has_value () && text.value ().view () == expected
         && symbol == expected;
}

bool
check_catalog ()
{
  u::route_detail::big_t value = {};
  for (auto &limb : value.limb)
    limb = 1;
  u::route_detail::big_set (value, 7);
  if (value.size != 1 || value.limb[0] != 7)
    return false;
#if !defined(LUMEX_TEST_PREVIOUS_CATALOG)
  if (value.limb[1] != 0)
    return false;
#endif
  return check_pressure (u::unit_id::millimetre_of_mercury, "мм рт. ст.",
                         "мм рт.ст.")
         && check_pressure (u::unit_id::millimetre_of_water, "мм вод. ст.",
                            "мм вод.ст.")
         && !u::lookup ("unknown unit").has_value ();
}
} // namespace

bool check_previous_catalog ();

#if defined(LUMEX_TEST_PREVIOUS_CATALOG)
bool
check_previous_catalog ()
{
  return check_catalog ();
}
#else
int
main ()
{
  return check_catalog () && check_previous_catalog () ? 0 : 1;
}
#endif
