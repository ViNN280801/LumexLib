# LumexUnits: a catalog of units of measurement {#lumex_units}

`lumex::core::units` (target `lumex::units`, header-only, from C++11; link `lumex::units`, not a bare `-I`: `value ()` and `error ()` of `expected` call `LUMEX_ASSERT`, whose handler is in the compiled `lumex::utility`, which the target brings) is a table of units of measurement with their symbols in two scripts, the 24 SI prefixes, exact conversion factors, the lookup of a symbol and the conversion of a `double`. It is a catalog and not a library of typed quantities: there is no `quantity<unit, double>` and no compound-unit grammar (`mg/dm3`); the callers compose compound units themselves.

```cpp
// lumex/examples/units/example_units.cpp (shortened)
#include "lumex/core/units/LumexUnits"

using namespace lumex::core::units;

result_t<prefixed_unit_t, lookup_error> unit = lookup (text_view_t ("kPa"));   // pascal, prefix kilo
prefixed_unit_t const milligram = { unit_id::gram, prefix_id::milli };
prefixed_unit_t const gram = { unit_id::gram, prefix_id::none };
double const grams = convert (700.0, milligram, gram).value ();               // exactly the double 0.7
```

The module has two examples: `lumex/examples/units/example_units.cpp` (a walkthrough of the API, shortened above) and `lumex/examples/units/example_units_workflow.cpp` (values read from text and converted to the SI unit of their quantity, the catalog of one domain listed).

## What is in the catalog

105 units, each with one row in `data/LumexUnitsData.hpp` and the comment that names its source: the seven SI base units, the 22 SI units with special names, the non-SI units that GOST 8.417-2024 allows on a par with the SI (table 5), the relative and logarithmic units (table 6), the units allowed temporarily (table 7), the old units of annex G of the GOST (the CGS units, the kilogram-force, the calorie, the curie, the roentgen ...) and the standard atmosphere (10th CGPM, 1954). Information units (bit, byte) and imperial units beyond the foot and the nautical mile are not in it.

| Part | What it holds |
| --- | --- |
| `unit_id` | One enumerator per unit, spelled in English (metre, litre, tonne; BIPM spelling) |
| `unit_descriptor_t` | The domain (a part of ISO/IEC 80000), the quantity kind, where the unit stands in the standards (`standing`), the system (SI, non-SI, CGS), both canonical symbols, the dimension, the value in the coherent SI unit, the offset, the factor kind, the prefix set and whether the symbol is a named compound |
| `prefix_id`, `prefix_descriptor_t` | The prefixes quecto to quetta with both symbols; the prefix names of the 27th CGPM (2022) have the Russian symbols of the 2024 standard |
| `LUMEX_UNITS_CATALOG (X)` and the other X-macros | The rows, the aliases, the prefixes and the shadowed symbols, for a consumer that builds its own tables |

The international symbols follow the SI Brochure (9th edition, version 4.01), the Russian ones GOST 8.417-2024; where the two differ the other form is an accepted alias (`au` and `ua`, `G` and `Gs`). The units that are measured and not defined (the dalton, the X unit) have `factor_kind::measured`, the logarithmic units `factor_kind::none` (no value in an SI unit).

## The value of a unit

The value of a unit in the coherent SI unit of its dimension (the kilogram for mass) is stored as $$10^{k} \cdot \frac{p}{q} \cdot \pi^{n}$$ with the decimal exponent $$k$$ (32-bit), the numerator $$p$$ and the denominator $$q$$ (64-bit, coprime, no factor 10 left) and the power $$n$$ of the number pi. This holds every defined factor of the catalog exactly (1 eV = 801088317 / 5 * 10^-27 J, 1 mmHg = 26664477483 / 2 * 10^-8 Pa, 1 cal = 10467 / 25 * 10^-2 J); `std::ratio` cannot (it stops at 10^18 and has no pi). The degree, the minute and the second of arc, the gon, the revolution, the square degree, the oersted and the gilbert contain pi and are not rational; a conversion of them is, like every other one, the correctly rounded value of the exact product (see below).

The gram, not the kilogram, is the catalog unit of mass, so that the prefixes attach to `g`; the kilogram is the pair (`prefix_id::kilo`, `unit_id::gram`) and has the scale 1.

## Lookup, formatting, ratio and conversion

| Function | What it does |
| --- | --- |
| `lookup (text, script)`, `lookup (text)` | A bare symbol, an alias, or a prefix and a symbol, in one script or in either; `expected<prefixed_unit_t, lookup_error>`. Under `LUMEX_HAS_CHAR8_T` the same with a `char8_t` view, and `canonical_symbol_u8`, `symbol_buffer_t::view_u8` |
| `format_symbol (pair, script)` | The canonical symbol of a prefix and a unit in a fixed buffer (`symbol_buffer_t`); a pair that another unit's bare symbol shadows is refused with `format_error::shadowed`, so what is written is always read back as the same pair |
| `canonical_symbol`, `descriptor`, `scale_of`, `takes_prefix`, `is_affine` | Access to the data |
| `ratio (from, to)` | The exact factor as a canonical scale (checked 64-bit arithmetic, reduced by the common divisors before multiplying; `overflow` instead of wrapping) |
| `convert (x, from, to)` | `x` times the double-double factor of `ratio` (`make_converter` and `apply`), correctly rounded, for linear units of one quantity kind |
| `make_converter (from, to)`, `converter_t::apply (x)` | The checks (kinds, affine units, arguments) and the exact factor, done once; `apply` converts a value in a few nanoseconds. `make_converter (scale)` makes one from a scale |
| `scale_factor (scale)`, `apply_scale (scale, x)` | The factor of a scale as the nearest double (the `high` part), and `x` times the double-double factor |
| `convert_point (x, from, to)` | A temperature (the degree Celsius, the kelvin, with prefixes) as a point on a scale: the value times the factor, plus the exact offset 273.15 K converted to the unit of the result. It returns `first + offset`, two roundings, so the single-rounding guarantee below does not cover it |
| `convert_difference (x, from, to)` | A difference between two values of one quantity kind: the same product as `convert` and no offset. It does not refuse affine units, so it also serves the degree Celsius, and any other linear difference |

When linking objects compiled against different catalog editions, each object uses the spellings and alias count of its own headers. The tables and their readers use an inline namespace so that the linker keeps both editions. Unit IDs and descriptor types are shared.

Rules of the lookup, each pinned by a test:

- A bare symbol wins over a generated pair: the Russian `Тл` is the tesla, not the teralitre. The twelve shadowed pairs (the symbols of the gauss `Гс`, `Gs`, the gram-force, the gilbert, the arcsecond `as`, the foot, the nit, the gon) are in `LUMEX_UNITS_SHADOWED`, which a test recomputes from the catalog; they are reached by their `unit_id` and `prefix_id`.
- There are no compound prefixes, and the prefix goes on one symbol of a unit that takes it: `µkg` is unknown. The units of time other than the second, the units of plane angle (but the arcsecond `as`: milli, micro and pico), the astronomical unit, the diopter, the atomic mass unit in Russian and `u` take no prefixes.
- The international canonical symbols follow the order of the sources: `mm Hg` (GOST table 7) and `Gs` for the gauss; `mmHg` and `G` are accepted. The metric horsepower is exactly 735.49875 W and the parsec exactly 648000 / pi au (IAU 2015 B2); the degree Celsius and the gon take prefixes. The micro sign U+00B5 is the output; U+03BC and the letter `u` are accepted. The ohm is U+03A9; U+2126 and `ohm` are accepted. The angstrom U+00C5 and the kelvin K accept their compatibility signs (U+212B, U+212A), the degree Celsius U+2103. The Cyrillic letter in `°С` is refused, also after a prefix.
- A text that mixes the scripts (`мкg`) is unknown, with one exception: a Cyrillic prefix with the Latin degree Celsius (`м°C`, the milli in Cyrillic) is accepted in the Russian script, because the Russian column of the standard writes the Latin C. A Cyrillic C after the degree sign stays unknown (`°С`, `м°С`).
- Some spellings are input aliases that are never written: the Russian words `атм` (standard atmosphere) and `торр` (torr), for which no standard read (GOST 8.417-2024 table 7 and annex G, GOST 8.417-2002 annex B) gives a Russian symbol, the form `мм. рт. ст` of the online text of table 7, and two ASCII characters that take no prefixes. The apostrophe (U+0027) stands for the arcminute and the quotation mark (U+0022) for the arcsecond. `format_symbol` writes a unit only from its canonical symbol (or, with a prefix, from an alias that takes prefixes when the canonical symbol does not); a unit that has no canonical symbol in a script has none to write there. The kilopond and the pond have no Russian symbol and no alias: a bare letter would make the lookup of that letter surprising. The dose rad has `rd` and no Russian symbol, its Russian name is the symbol of the radian.
- The oersted and the gilbert take all 24 prefixes (`kOe`, `mGb`); the alias `Gi` of the gilbert takes none, because `Gi` is also the binary prefix gibi.
- The headers and the umbrella are ASCII (symbols are `\x` escapes, comments name a character as U+XXXX), so a unit compiles the same with and without `/utf-8` on any code page; the CTest `lint.units_ascii` keeps it so.
- Only units of one quantity kind convert: the hertz does not convert to the becquerel, the gray to the sievert, the revolution per second to the hertz. A unit without a value (bel, decibel, neper, phon, octave, decade) never converts.

A conversion is a double-double product. The factor of a pair of units is the exact $$10^{k} \cdot \frac{p}{q} \cdot \pi^{n}$$, computed in integers of up to 3584 bits (pi with 126 bits after the point) and kept as two doubles `high + low`: `high` is the nearest double, `low` the nearest double of the exact difference, so the pair holds about 106 bits. The value is converted by one of three routes (`LUMEX_UNITS_ROUTE`, chosen by the compiler flags, see the table):

| Route | The product | Taken when |
| --- | --- | --- |
| fused (`LUMEX_UNITS_ROUTE_FUSED`) | `fma (x, high, x * low)`, the product exact inside the hardware instruction | `FP_FAST_FMA`, `__FP_FAST_FMA` or `__FMA__` is defined (`-mfma`, `-march=x86-64-v3`), MSVC with `/arch:AVX2`, ARM64 |
| two-product (`LUMEX_UNITS_ROUTE_TWO_PRODUCT`) | Dekker's two-product: `x * high` as an exact sum of two doubles, then `RN (product + RN (error + RN (x * low)))` | exact binary64 arithmetic and no hardware fused operation: the default build of x86-64 with GCC, Clang, cl and clang-cl, MinGW-w64 x86-64 without `-mfma` (its `std::fma` is not fused and is not called); also with `-funsafe-math-optimizations` on GCC 9 to 13 and on clang 14, 16 and later, where the cores protect themselves (below) |
| exact (`LUMEX_UNITS_ROUTE_EXACT`) | the product of the integer mantissas, rounded once; hundreds of nanoseconds | `FLT_EVAL_METHOD` is not 0 or not defined (x87, i686 builds), `__FAST_MATH__` (`-ffast-math`), finite-math-only (`__FINITE_MATH_ONLY__` is 1: `-ffinite-math-only`, `-ffast-math`), MSVC and clang-cl `/fp:fast` (`_M_FP_FAST`), clang 15 under `-funsafe-math-optimizations` (its `FLT_EVAL_METHOD` is -1), a clang before 14: the compiler may rewrite the two-product, and excess precision breaks it |

The route is selected by those macros, not by the flag `-ffast-math` as such: `-ffast-math -fno-finite-math-only` defines neither `__FAST_MATH__` nor `__FINITE_MATH_ONLY__` of 1, takes the two-product route (the fused one with `-march=x86-64-v3`) and is correct, because the cores protect themselves (0 differences of about 197 thousand random results on GCC 9, 11 and 13 and clang 14, 16 and 18).

### Protection against reassociation

GCC 12 and later expose `__ASSOCIATIVE_MATH__`. When it is defined, the conversion cores, split and scaling functions use `__attribute__ ((optimize ("no-associative-math")))`. Older GCC versions always protect the two conversion cores and the split. Clang 14 and later use `#pragma clang fp reassociate(off)`. An older Clang selects the exact route. Clang 15 also selects that route under `-funsafe-math-optimizations` because its `FLT_EVAL_METHOD` is -1.

GCC 11 can inline `multiply_add_scaled` when the attribute is confined to the arithmetic helpers. The wrapper checks magnitudes and scales by powers of two. All compensated sums stay in the protected cores. The command-line setting [`__GCC_IEC_559`](https://gcc.gnu.org/onlinedocs/gcc-11.1.0/cpp/Common-Predefined-Macros.html) cannot establish that those sums are safe to reassociate. A local `#pragma GCC optimize ("unsafe-math-optimizations")` can enable reassociation while the macro stays positive. This loses the correction term for some inputs. The mixed-route test exercises this pragma in the GCC 11 translation unit that uses the two-product route.

A forced route must suit the target and flags. In particular, Clang may reassociate a call of `std::fma` without a hardware fused operation. `LUMEX_UNITS_ROUTE` may be defined before the first include to force a route (the test suites do: the variants `two_product` and `exact` run every suite with it). `LUMEX_UNITS_EXCESS_PRECISION` (1 where `FLT_EVAL_METHOD` is not 0 or not defined, otherwise 0) is a public read-only macro like `LUMEX_UNITS_ROUTE`: it is not to be defined by the user, and the tests read it.

The route is part of the name of an inline namespace (`route_fused`, `route_two_product`, `route_exact`) that holds `converter_t`, everything that calls `apply` and the helpers that the products use (the integers of the factor, the split of the two-product, the three products: `route_detail` inside it). What that gives: units built with different routes (`LUMEX_UNITS_ROUTE` forced differently, or flags of the floating-point model that select different routes) keep their own copies of every function that depends on the route, so they never meet in the ODR, and `LumexUnitsRouteMix` links units of three routes into one executable. What it does not give: all units of a program that include LumexLib must be built for one instruction set, as with any inline C++ code. The other inline functions of the header (`ratio`, `format_symbol`, `lookup`, the `expected` constructors) are the same in every route and the linker keeps one copy of each; a copy that was compiled with VEX instructions (for example `-mfma` or `-mavx2`) can be the one kept for a unit that is built without them, and then stops it with SIGILL on a CPU that has no such instructions.

The two-product does not depend on how the compiler contracts `a * b + c`. A compiler that fuses the Veltkamp split and the last sum of the two-product with the multiplication that gave `product` (GCC with FMA instructions enabled does by default, clang with `-ffp-contract=fast`) counts the error of that product twice: GCC 13 at `-O2 -march=x86-64-v3 -DLUMEX_UNITS_ROUTE=2` misrounded 1715 of 395712 random results of exponents up to +-600 (the exponents of +-100 passed, and so did a build with `-ffp-contract=off`). The route has two defences, and each of them removed the misrounding alone in the builds that were measured: the halves of the split are chosen in the bits of the number (no arithmetic, nothing to contract or to evaluate in excess precision), and the rounded product is stored through a `volatile` object, so no multiplication is fused across the store. Every product of two halves is exact, and fusing `x * low` with the sum rounds it once instead of twice, inside the bound. The sweep of the tests (exponents up to +-600, against the exact route) finds a contracted two-product.

- The result is the correctly rounded value of the exact product, except when that product lies within a bound of a tie between two doubles: 2^-105 = 2.5e-32 (relative) for the fused and the two-product routes, and 2^-106 = 1.2e-32 for the exact route. The exact route rounds `x * (high + low)` once, not `x` times the true factor, and `high + low` differs from the true factor by up to 2^-106 (relative; a search of near ties found 404 failures, all within 5.3e-33), so it has a limit too; the number pi, taken with 126 bits, adds below 1e-37 per power on every route. The fused route has one rounding of the exact `x * high` plus a rounded correction, the two-product route has three roundings of which the first two are of quantities far below the last bit. The tests compare 119960 results of 5998 (unit, prefix) pairs with the correctly rounded values of the oracle bit for bit through five routes (`convert`, `apply`, fused, two-product, exact), with no difference. 700 of a milli unit is exactly the double 0.7.
- The two non-exact routes scale the arguments by exact powers of two so that the magnitude of the product is in [2^-900.24, 2^995.98]. The limits are the literals 1.0e-271 and 6.6e299. The upper limit leaves room for the 27 bits of the split factor below 2^1024. Without scaling, the products of the split halves can overflow for a result within 2^-26 of the largest double. For a result below 2^-969, the error term and `x * low` can fall into the subnormal range. The tests step through both bands, 4096 values below the largest double and 12001 values from 2^-1022 up, and compare every route bit for bit.
- The guarantee holds for a factor above 2^-960 (so that `low` is not subnormal) and a result in the normal range, not below 2^-1022; below it the result is rounded twice. It also needs the denormals and the sign of a zero: `-ffast-math` and `-funsafe-math-optimizations` link the start-up code that clears the denormals (a value below 2^-968 is scaled up by 2^120 before the split, because the lower half of its split is subnormal and DAZ and FTZ flush it: with the scaling, 0 of the random results with a value in [2^-1021, 2^-969) differ on the two-product and the fused routes under DAZ and FTZ, and a test sets both bits in MXCSR and runs that band; a subnormal operand or result stays outside the guarantee, as does a `high` below 2^-960) and `-fno-signed-zeros` lets the compiler drop the sign of a zero result. A value is never taken through an intermediate overflow or underflow, a zero keeps its sign (without those flags), an infinity and a NaN pass like in a multiplication, and a product that overflows is the infinity of its sign, but only when the correctly rounded result does: `x * high` that overflows in a double while the exact product rounds to the largest double gives the largest double (the arguments are run scaled down by 2^-64). On a machine with excess precision (`FLT_EVAL_METHOD` not 0, x87) the exact route forms no product of two doubles (a plain product with `low == 0` is taken in integers too), so a product is rounded once there as well, not to 64 bits and then to 53.
- Each call of `convert` computes the factor once. For a series of values with the same unit pair, `make_converter` lets you reuse the factor.
- The integers have a fixed size: the value of a scale is estimated first from its binary logarithm, a value above 2^1100 is infinity and below 2^-1100 is zero whatever its exponents, and nothing larger than the buffer is ever formed. A `|pi_power|` above 16 (`scale_pi_power_limit`; the catalog needs 2) of a value that is in the range gives a NaN factor, and `make_converter (from, to)` then reports `conversion_error::overflow`.

## Millimetre of mercury and the torr

The conventional millimetre of mercury is 133.322387415 Pa, calculated using a mercury density of 13595.1 kg/m³ and standard gravity of 9.80665 m/s². GOST 8.417-2024, table 7, lists the rounded value 133.3224 Pa. The torr is 1/760 of the standard atmosphere. At 760 units the difference is visible in pascals.

| Input | Catalog entry | Result in Pa |
| --- | --- | ---: |
| 760 mm Hg | `unit_id::millimetre_of_mercury` | 101325.0144354 |
| 760 Torr | `unit_id::torr` | 101325 |

`format_symbol` writes the Russian symbols `мм рт.ст.` and `мм вод.ст.` from the 2025 correction to tables 7 and G.1. `lookup` accepts both these spellings and the earlier forms `мм рт. ст.` and `мм вод. ст.`. The torr has a separate input alias, `торр`.

## Comparison with existing solutions

The [mass conversion benchmark](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/units/README.md) converts milligrams to grams with `units::convert` or divides by `1000.0` directly. All eight inputs and expected results have exact binary representations. Each Lumex call builds and applies the converter. Division assumes the scale is already known.

On Windows x64 with clang-cl 21.1.7 in Release mode, the medians over eight samples were 377.51 ns per call for Lumex and 1.27 ns for division. Both timings include checking the result range and updating a checksum. This run excludes reuse of an existing converter and conversions with an offset.

The returned `result_t<double, conversion_error>` occupied 16 bytes on this ABI and the plain `double` occupied 8 bytes. The figures exclude the catalog, converter and intermediate arithmetic. Compiling one function that returns grams took a median of 433.41 ms with `LumexUnits` and 15.62 ms for division without any headers. Both probes used the same compiler and `/std:c++14 /O2 /MD` for six builds each, excluding linking.

[Raw samples](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/units/results/samples.csv) and [median table](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/units/results/summary.md).

![Mass conversion and consumer compile times](../../../benchmarks/units/results/units_comparison.svg)

## Strengths and weaknesses

- Direct division is inexpensive for a fixed, validated pair. It cannot detect incompatible units. When callers choose the units, check the result of `convert` before reading the value.
- For a series with the same multiplicative conversion, check `make_converter (from, to)` once and call `apply` on the resulting converter for each value. This avoids repeated setup. Measure that loop separately for your data.

## Sources

- [SI Brochure, 9th edition, version 4.01 (June 2026)](https://www.bipm.org/documents/20126/41483022/SI-Brochure-9-EN.pdf).
- [GOST 8.417-2024, Units of quantities](https://protect.gost.ru/gost/details/fa1165d5-0547-429a-9c3e-f16f4bdb101f), including the corrections in [IUS 5-2025](https://protect.gost.ru/gost/changesdetails/01e82bc6-7933-4b9a-a414-9027996e61a9) and [IUS 9-2025](https://protect.gost.ru/gost/changesdetails/cbec806e-e19c-4915-9a18-d406583cd66c).
- [NIST SP 811 (2008), Appendix B.8](https://www.nist.gov/pml/special-publication-811/nist-guide-si-appendix-b-conversion-factors/nist-guide-si-appendix-b8).
- [10th CGPM (1954), Resolution 4](https://www.bipm.org/en/committees/cg/cgpm/10-1954/resolution-4), and [27th CGPM (2022), Resolution 3](https://www.bipm.org/en/cgpm-2022/resolution-3).

## Testing

`ctest -R '^units\.'` runs the suites at C++11, 14, 17 and 20 (`units.data.*`: the catalog in constant expressions and every row against the oracle; `units.api.*`: the lookup, the shadowed symbols, the rules of the prefixes, the encodings, the ratio, the conversions of the oracle, the sweep of the double-double factor, the converter, the size of the integers, the refusals and the temperatures); every suite of the module also runs as the variants `two_product` (C++11 and C++20) and `exact` (C++11) with `LUMEX_UNITS_ROUTE` forced, and as `unsafe_math` (C++11), compiled with `-funsafe-math-optimizations` (cl.exe and clang-cl: `/fp:fast`) where the compiler may reassociate; `LumexUnitsRouteMix` links units of different routes into one program. The oracle is `lumex/tests/core/units/oracle/oracle_units.py`, a second transcription of the standards, which also writes the C++ data of the tests; `units.oracle_up_to_date` regenerates it and fails on a difference.
