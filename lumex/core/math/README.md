# LumexMath: constants, numeric helpers and checked integer arithmetic {#lumex_math}

`lumex::math` (header-only, from C++11) has three parts. Include `lumex/core/math/LumexMath` for all of them; the target links `lumex::optional`, which the checked integer functions return, and nothing else.

| Part | Header | Namespace | What it is |
| --- | --- | --- | --- |
| constants | `constants/LumexMathConstants.hpp` | none (macros) | the `LUMEX_MATH_CONSTANTS_*` macros, as `double` literals with the suffixes for `float` and `long double` |
| ops | `ops/LumexMath.hpp` | `lumex::core::math::ops` | `is_nan_inf`, `exactly_equal`, `checked_narrow_cast`, `distance`, `squared_difference`, `avg`, `rms`, `rmse` |
| integer | `integer/LumexIntegerArithmetic.hpp` | `lumex::core::math::integer` | checked and saturating integer arithmetic as in Rust, `checked_cast`, `checked_round` |

## Integer: checked and saturating arithmetic

Free function templates, `LUMEX_NOEXCEPT`, `LUMEX_ATTRIBUTE_NODISCARD`. A `checked_*` function returns `lumex::core::optional::opt::optional<T>`: empty on overflow, on a zero divisor and on an argument outside the domain, the value otherwise. None of them throws or terminates, so they work with `-fno-exceptions` and are the non-throwing twin of `ops::checked_narrow_cast`.

```cpp
#include "lumex/core/math/LumexMath"

namespace li = lumex::core::math::integer;

if (auto const sum = li::checked_add (a, b))
  use (*sum);
auto const level = li::checked_round<int> (3.5).value_or (0); // 4
```

Both operands of a binary function are deduced and must have the same type, as in Rust: `checked_add (short_value, 1)` does not compile, `checked_add<short> (short_value, 1)` does. The second operand of the mixed functions (`checked_add_unsigned`, `checked_sub_unsigned`, `checked_add_signed`) is deduced too, with its own type: it must be of the other signedness, with value digits that fit the twin of the first operand, so never wider than it: `checked_add_unsigned (int, unsigned char)` and `(int, unsigned)` compile, `(int, int)` and `(short, unsigned)` do not. A function is not viable (never a hard error) for a type outside the set, so overload sets and detection traits keep working.

**The type set** (`traits::is_signed_or_unsigned_integer`, concept `traits::SignedOrUnsignedInteger`): `signed char`, `short`, `int`, `long`, `long long` and the unsigned twins (so `std::int8_t` and `std::uint8_t` are in), and `integer::int128` / `integer::uint128` where `LUMEX_HAS_INT128` (GCC, Clang and MinGW on 64-bit targets; not cl.exe). Not `bool`, `char`, `wchar_t`, `char8_t`, `char16_t`, `char32_t`, floating-point types. The library has its own traits for the set, so the answer is the same in `-std=c++NN` and `-std=gnu++NN` (with the strict mode the standard traits reject `__int128`). Spell the 128-bit types through the two aliases: a bare `__int128` is a `-Wpedantic` diagnostic.

`constexpr`: every function is `constexpr` from C++14 and plain `inline` at C++11, except `checked_cast` from a floating-point type and `checked_round` (`std::round` and `std::isfinite` are not constexpr). At C++11 read a result through a named object (`constexpr auto r = checked_add (1, 2); r.has_value ()`): the `&&` observers of the library `optional` are constexpr from C++14.

Back end: on GCC, Clang and clang-cl `checked_add`, `checked_sub`, `checked_mul` and the three mixed functions use `__builtin_{add,sub,mul}_overflow` (one flag test after the operation); on cl.exe they compare against the limits (`detail::portable`; the portable signed `mul` costs up to four divisions). Both are compiled wherever they exist and the tests call each directly. `LUMEX_MATH_INTEGER_HAS_BUILTIN_OVERFLOW` names the choice; it may be predefined to 0 (only 0, and the same in every translation unit of a program) to use the portable back end on any compiler, which is how the tests check the cl.exe back end on Linux. Predefined to 1 on a compiler without the builtins, it stops the build with `#error`.

| Function | Empty when | Rust |
| --- | --- | --- |
| `checked_add`, `checked_sub`, `checked_mul` (a, b) | the result does not fit `T` | `checked_add`, `checked_sub`, `checked_mul` |
| `checked_div`, `checked_div_euclid` | `b == 0`, `MIN / -1` | `checked_div`, `checked_div_euclid` |
| `checked_rem`, `checked_rem_euclid` | `b == 0`, `MIN % -1` (as Rust, although 0 fits); the Euclidean remainder is in `[0, abs (b))` | `checked_rem`, `checked_rem_euclid` |
| `checked_neg` | signed: `MIN`; unsigned: anything but 0 | `checked_neg` |
| `checked_add_unsigned`, `checked_sub_unsigned` (signed `T`, any unsigned type of the set whose digits fit those of `T`'s unsigned twin) | the result does not fit `T` | the same names (Rust takes the one unsigned twin) |
| `checked_add_signed` (unsigned `T`, any signed type of the set whose digits fit those of `T`'s signed twin) | the result is negative or does not fit | the same name (Rust takes the one signed twin) |
| `checked_shl`, `checked_shr` (a, n) | `n < 0` or `n >=` the width of `T` (32 for `int`); bits shifted out are lost; `shr` is arithmetic for a negative signed `a` | `checked_shl`, `checked_shr` |
| `checked_abs` (signed) | `MIN` | `checked_abs` |
| `checked_pow` (base, exponent) | an intermediate or the final power does not fit, or the exponent is negative; `pow (x, 0)` is 1, also `pow (0, 0)` | `checked_pow` |
| `checked_ilog (a, base)` | `a <= 0` or `base < 2` | `checked_ilog` |
| `checked_ilog2`, `checked_ilog10` | `a <= 0` | `checked_ilog2`, `checked_ilog10` |
| `checked_isqrt` (signed) | `a < 0` | `checked_isqrt` |
| `isqrt` (unsigned) | never (returns `T`) | `u*::isqrt` |
| `checked_next_multiple_of` (unsigned) | `rhs == 0` or the multiple does not fit | `checked_next_multiple_of` |
| `checked_next_power_of_two` (unsigned) | the power does not fit (`0` gives 1) | `checked_next_power_of_two` |
| `checked_cast_unsigned` (signed) | `a < 0` | `checked_cast_unsigned` |
| `checked_cast_signed` (unsigned) | `a` above the signed maximum | `checked_cast_signed` |
| `checked_cast<Target> (v)`, `v` an integer | `v` does not fit `Target` | |
| `checked_cast<Target> (v)`, `v` floating point | NaN, an infinity, a value outside `Target`; the fraction is truncated toward zero first, then the range is checked (`2147483647.5` to `int` is 2147483647, `-0.9` to an unsigned type is 0, `-1.0` is empty) | |
| `checked_round<Target> (v)` | NaN, an infinity, or the rounded value outside `Target` | |

A floating-point source of `checked_cast` and `checked_round` is `float`, `double` or `long double`; any other floating-point type (`__float128`, `std::float128_t`) is not viable, because the range test is done in `long double`.

`checked_shl` and `checked_shr` take the count, `checked_pow` the exponent, of any type of the set; a negative one is empty, never a hard error.

`checked_cast<Target> (v)` names the target and deduces the source; `ops::checked_narrow_cast<Source, Target> (v, name)` keeps its template order and throws `std::out_of_range`. The range test is the same function (exact for 64-bit and 128-bit targets whatever `long double` is: the exclusive bound `2^digits` is checked too), but `checked_cast` truncates toward zero first, as `static_cast` does where it is defined, and checks the range of the truncated value: `checked_cast<int> (2147483647.5)` is 2147483647, `checked_cast<unsigned> (-0.4)` and `(-0.9)` are 0, `(-1.0)` is empty. `checked_narrow_cast` does not truncate first: a value above the highest of the target throws even where truncation would fit. `checked_round<Target> (v)` is `std::round` (half away from zero, the current rounding mode is ignored) followed by `checked_cast`: `0.5` gives 1, `-2.5` gives -3, `nextafter (0.5, 0)` gives 0, `-0.4` gives 0 for an unsigned target, `-0.5` is empty for one.

**Saturating** (own implementation on the checked core, the names of Rust and of C++26; never delegated to `std`): `saturating_add`, `saturating_sub`, `saturating_mul`, `saturating_div` (`MIN / -1` gives the maximum; a zero divisor is a precondition, checked by `assert` in a debug build, as Rust panics), `saturating_neg`, `saturating_abs` (signed, `MIN` gives the maximum), `saturating_pow` (the minimum for a negative base and an odd exponent; a negative exponent is a precondition) and `saturating_cast<Target> (v)` (integers of the set; a value outside the range gives the nearest bound).

Not in the module: `NonZero<T>`, `wrapping_*` and `overflowing_*`.

## checked_narrow_cast and exceptions

`LUMEX_MATH_HAS_EXCEPTIONS` (default `LUMEX_HAS_EXCEPTIONS`) decides what `ops::checked_narrow_cast` does for a value that is not finite or does not fit: with 1 it throws `std::out_of_range`, with 0 (`-fno-exceptions`, or the macro defined as 0 before the first include) it calls `std::terminate`. The checked integer functions never depend on it. Units of one program must agree on the macro where the linker keeps one copy of the template.

## Comparison with existing solutions

The [checked addition benchmark](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/math/README.md) compares `integer::checked_add` on two `std::int32_t` operands with addition in `std::int64_t` followed by a range check. Four of the eight input pairs overflow. The other sums include both signed 32-bit limits.

On Windows x64 with clang-cl 21.1.7 in Release mode, the medians over eight samples were 0.82 ns per call for Lumex and 1.23 ns for widened addition. The loop repeats the pairs in a fixed order and includes indirect calls, result encoding and checksum updates. Different overflow frequencies can change the comparison.

The Lumex optional and the reference structure containing a sum and a status each occupied 8 bytes on this ABI, including padding. This counts only the returned object. Compiling one checked addition function with the same compiler and `/std:c++14 /O2 /MD` took a median of 301.65 ms with `LumexMath` and 168.38 ms with the widened implementation across six builds each, excluding linking.

[Raw samples](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/math/results/samples.csv) and [median table](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/math/results/summary.md).

![Checked addition and consumer compile times](../../../benchmarks/math/results/math_comparison.svg)

## Strengths and weaknesses

- Choose `checked_add` when the caller needs to detect overflow. Check the optional before using the sum. Use `saturating_add` when clipping to the nearest bound is part of the required behavior.
- Widening gives a short implementation for this specific pair of types. Applying the same approach to wider operands requires an intermediate type that can represent every possible sum.
