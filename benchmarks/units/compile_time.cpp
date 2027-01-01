#if defined(LUMEX_BENCH_LIBRARY)
#include "lumex/core/units/LumexUnits"
#endif

double
grams (double milligrams)
{
#if defined(LUMEX_BENCH_LIBRARY)
  namespace units = lumex::core::units;
  return units::convert (milligrams,
                         { units::unit_id::gram, units::prefix_id::milli },
                         { units::unit_id::gram, units::prefix_id::none })
      .value ();
#else
  return milligrams / 1000.0;
#endif
}
