# Strict number parsing

The string module provides four checked conversions from C++11. Include the parser explicitly. Existing code including `LumexString` keeps its original dependencies.

```cmake
find_package(LumexLib REQUIRED)
target_link_libraries(reader PRIVATE
    lumex::string lumex::string_view lumex::math lumex::expected)
```

```cpp
#include "lumex/core/string/parse/LumexParseNumber.hpp"

namespace numbers = lumex::core::string::parse;

auto const count = numbers::parse_unsigned ("+012");
auto const delta = numbers::parse_signed<short> ("-3");
auto const scale = numbers::parse_decimal (" 2.5e-1\t", numbers::trim::space_tab);
auto const rounded = numbers::to_integer (-2.5, numbers::rounding::nearest_away);
```

These calls produce 12, -3, 0.25 and -3 respectively. Each result is a `number_result<T>`, the library's `expected<T, number_error_t>`. Check it before dereferencing or reading `error ()`. Where the standard library supports C++23 `std::expected`, `result.to_std ()` converts either state.

## Accepted input

| Function | Default result value type | Grammar or policy |
| --- | --- | --- |
| `parse_signed<T>` | `int` | `[+-]?[0-9]+` |
| `parse_unsigned<T>` | `unsigned int` | `[+]?[0-9]+`, even `-0` is rejected |
| `parse_decimal<T>` | `double` | `[+-]?[0-9]+([.][0-9]+)?([eE][+-]?[0-9]+)?` |
| `to_integer<T>` | `int` | Finite floating-point input and an explicit rounding mode |

The parsers accept a `lumex_string_view` and consume every byte. Use a view with an explicit length or an owning string when checking a buffer that might contain embedded zeros. A C string ends at its first zero. The default `trim::none` preserves whitespace, so any whitespace fails. Pass `trim::space_tab` to ignore only ASCII spaces and tabs at both ends.

Decimal parsing requires digits on both sides of a point. Examples of rejected fields include `.5`, `5.`, `1e+`, `1,2`, `NaN`, `inf`, hexadecimal numbers, repeated signs and unit suffixes. Syntax is checked before range. Integer accumulation uses checked arithmetic so that both limits are representable. The target must be an unqualified signed or unsigned integer supported by the math module, including `signed char`, `unsigned char` and the 128-bit types where available. Plain character types, `bool` and enumerations are excluded.

Floating-point inputs and targets use `float`, `double` or `long double`. Decimal conversion reads directly into the target with the classic locale and follows the standard library's floating-point conversion under normal IEEE settings. A zero significand retains its sign even with a large exponent. If a nonzero significand rounds to zero, the error is `number_errc::underflow`. Representable subnormals are valid. Overflow is `number_errc::out_of_range`. The scanner uses linear time and constant space. The conversion stream copies the decimal field. Allocation failures follow the standard library's behavior.

## Rounding

`to_integer` applies the selected rule before checking the destination range. Converting -0.25 to unsigned with `toward_zero` succeeds with zero. Choosing `downward` gives an out-of-range error. The conversion uses the checked casts and rounding operations from `math::integer`.

| Mode | -2.5 | 2.5 |
| --- | --- | --- |
| `rounding::toward_zero` | -2 | 2 |
| `rounding::nearest_away` | -3 | 3 |
| `rounding::downward` | -3 | 2 |
| `rounding::upward` | -2 | 3 |

## Diagnostics

A failure contains a `number_errc` code, the target type name and an owned preview. The preview escapes quotes, backslashes, controls and bytes outside printable ASCII. It retains at most 48 input bytes before escaping and appends three dots when truncated. The zero-based byte offset counts from the original field. Missing digits and decimal range errors may point just past the token. Integer overflow points at the first digit that cannot be incorporated. Numeric conversions have no text offset and use the string view's `npos`.

Parsing works with compiler exceptions disabled. For optional single-line messages and logging, enable compiler exceptions, link `lumex::fmt` as well and include the diagnostic adapter. The adapter calls the supplied function once after formatting succeeds. A formatting or callback exception makes `log_number_error` return false. The parser never logs automatically. Omit the adapter when the original input must remain confidential.

```cpp
#include <iostream>
#include <string>

#include "lumex/core/string/parse/LumexNumberDiagnostics.hpp"

bool report_invalid_count ()
{
  namespace numbers = lumex::core::string::parse;
  auto const result = numbers::parse_unsigned ("12\n");
  if (result)
    return true;
  return numbers::log_number_error (result.error (), [] (std::string const &message) {
    std::cerr << message << '\n';
  });
}
```

Use `format_number_error (result.error ())` to obtain the string directly. A callback retaining the message beyond its call must copy it.

## Comparison with existing solutions

The [label benchmark](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/string/README.md) measures formatting with `lumex::core::string::utility::stringify` from `lumex/core/string/LumexString`. The timings apply only to output formatting. Both `stringify` and the direct stream implementation create a fresh `std::ostringstream` in the classic locale and return a string such as `batch=B-104 vial=12 operator=lab`.

On Windows x64 with clang-cl 21.1.7 in Release mode, the medians over eight samples were 419.37 ns per label for `stringify` and 423.36 ns for direct stream insertion. The sample ranges overlap. The timing includes a checksum over every byte of the label.

The largest returned string capacity observed across the four labels was 47 bytes for both paths. This excludes the terminator and the stream buffer. Capacity alone gives no allocation count. Compiling a function that returns one label took a median of 352.67 ms with `LumexString` and 330.29 ms with `<sstream>` over six builds each using the same compiler and `/std:c++14 /O2 /MD`, excluding linking.

[Raw samples](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/string/results/samples.csv) and [median table](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/string/results/summary.md).

![Label formatting and consumer compile times](../../../benchmarks/string/results/string_comparison.svg)

## Strengths and weaknesses

- Use `stringify` to combine literals and streamable values in one call. Use a stream directly to set a specific locale or reuse formatting state across labels.
- For input fields, the checked parsers report the reason for failure and consume the complete field. Include the parser header explicitly and select a trimming policy if the input allows surrounding spaces.

## Verification

The `string.parse.` suites include compile-time constraints, target boundaries, rounding, locale isolation, signed zero and underflow. The property tests enumerate short fields against an independent grammar, exercise all possible trailing bytes and use a fixed seed for reproducible round trips and byte mutations. The `cmake.install_string_parse` fixture builds an installed consumer without the formatting module.
