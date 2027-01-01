# LumexFormat: std::format-style formatting from C++11 {#lumex_fmt}

Use `lumex::core::fmt` to format values into a string, an output iterator or a stream. Link the header-only target `lumex::fmt` on Windows or POSIX. It brings in `lumex::utility`. The module supports C++11 and later. From C++20 it checks literal format strings at compile time.

A replacement field accepts the format specification `[[fill]align][sign][#][0][width][.precision][L][type]`. In this example the first field pads the channel number to two digits. The second includes the hexadecimal prefix in a width of six.

```cpp
#include <iostream>
#include <string>

#include "lumex/core/fmt/LumexFormat"

namespace fmt = lumex::core::fmt;

int
main ()
{
  std::string const line = fmt::format ("channel {:02} flags {:#06x}", 7, 42u);
  std::cout << line << '\n';
  return line == "channel 07 flags 0x002a" ? 0 : 1;
}
```

The program prints `channel 07 flags 0x002a`. For a pattern read from a file, pass `fmt::runtime (pattern)` to `fmt::try_format`. Check `success` before using `text`. On failure, `error` holds the diagnostic when available.

## Headers

| Header | Contents |
| --- | --- |
| `lumex/core/fmt/LumexFormat.hpp` | Core: every built-in type, `wchar_t`, named arguments, `L`, reflected enums, `formatter<T>`, `ostream_formatter`, `streamed`, the output API |
| `lumex/core/fmt/LumexFormatRanges.hpp` | Ranges `[1, 2]`, sets `{1, 2}`, maps `{"a": 1}`, `std::pair` / `std::tuple` `(1, "a")` with the C++23 range specification |
| `lumex/core/fmt/LumexFormatChrono.hpp` | `std::chrono::duration` and `system_clock` time points with the chrono specification (`%F %T`, `%H:%M:%S`, ...) |
| `lumex/core/fmt/LumexFormat` | Umbrella: all three |

## Output API

| Function | Result |
| --- | --- |
| `format (fmt, args...)` | `std::string` (`std::wstring` for `L"..."`); an overload takes a `std::locale` first |
| `format_to (out, fmt, args...)` | writes to an output iterator, returns the iterator past the output |
| `format_to_n (out, n, fmt, args...)` | at most `n` characters, `{out, size}` with the full size |
| `formatted_size (fmt, args...)` | the length, nothing is written |
| `vformat`, `vformat_to` | type-erased arguments from `make_format_args` |
| `runtime (text)` | a format string known only at run time |
| `try_format (fmt, args...)` | `noexcept`: `{text, success, error}` |
| `print`, `println` | to a `std::ostream` / `std::wostream` or `std::cout` |

Errors throw `lumex::core::fmt::format_error` (a `std::runtime_error` with
the offset of the failing field in `position ()`). From C++20 a literal
format string that does not match its arguments does not compile.

## Behaviour

- **Standard output.** Where `std::format` defines the text, LumexFormat
  produces the same bytes: shortest round-trip floats for `{}`
  (`1e-04`, `123456792` for `123456789.0f`), `a` without `0x`, a sign on
  unsigned integers, zero padding of pointers after `0x`, width and
  precision measured in extended grapheme clusters (combining marks, emoji
  sequences and flags count as one cluster). fmt differs in some of these
  points; the standard wins.
- **No locale leaks.** Without `L` the output never depends on the C or C++
  locale. `L` groups the digits of every integer presentation and uses the
  decimal point and bool names of the locale.
- **Chrono.** Negative durations print one leading `-`, `duration::min ()`
  included; a floating-point duration too large for whole seconds throws
  instead of printing garbage; far dates use the proleptic Gregorian
  calendar (year 146138514283 and year -2937836 print correctly).
- **Customization.** Specialize `lumex::core::fmt::formatter<T>`; inherit a
  built-in formatter to reuse its specification. Types with `operator<<`
  opt in through `ostream_formatter` or `streamed (value)`.

## Differences from std::format

- **`c` with a sign, `#` or `0` on an integer.** LumexFormat rejects
  `{:+c}`, `{:#c}` and `{:05c}` for an integer argument. The current wording
  of [format.string.std] allows these options for the arithmetic types other
  than the character type and `bool`, and libstdc++ and {fmt} accept them;
  libc++ and MSVC STL reject them, and the question is open for LWG. The
  decision follows <https://github.com/llvm/llvm-project/issues/106136> and
  <https://github.com/microsoft/STL/issues/4918> and will be revisited when
  LWG decides. For a `char` argument every library rejects them.

## Examples

Six programs in `lumex/examples/fmt/` show every public function, type and
specification option (a CTest check, `examples.fmt.LumexFormatExamplesCoverage`,
keeps it that way):

| Example | Shows |
| --- | --- |
| `example_format.cpp` | Replacement fields, the whole specification mini-language, every built-in type, grapheme width, `L` |
| `example_format_api.cpp` | Every output function in its `char` and `wchar_t` form, type-erased arguments, locales, run-time strings, `format_error`, `try_format`, `print` / `println`, user functions taking `FormatString<Args...>` |
| `example_format_ranges.cpp` | Sequences, sets, maps, nesting, `n` / `m` / `s` / `?s`, element specifications, `pair` / `tuple`, customizing a range formatter (`set_brackets`, `set_separator`, `underlying ()`) |
| `example_format_chrono.cpp` | Durations and time points, every conversion and modifier, `L` |
| `example_format_custom.cpp` | `formatter<T>` reusing a built-in specification or parsing its own, a formatter for every character type, `ostream_formatter`, `streamed`, reflected enums |
| `example_format_workflow.cpp` | A measurement report and safe log lines |

## How it is verified

- One suite per standard, C++11, C++14, C++17 and C++20
  (`LumexFormatCxx11Tests` to `LumexFormatCxx20Tests`); each runs the test
  files of its standard (`LumexFormatParse.cxx17.tests.cpp` belongs to
  C++17) and of every lower one. Their CTest names start with `fmt.` and
  end with `.cxx11` to `.cxx20`, so `ctest -R "^fmt"` selects them all.
  The input / output cases of fmt's `format-test.cc` are ported, and the
  expectations are checked against `std::format`.
- Differential fuzzing (`LumexFormatDifferential.cxx20.tests.cpp`): about
  120 000 random specifications, valid and invalid, applied to edge-case
  integers, floating-point values, strings, characters, `bool` and pointers;
  LumexFormat must produce exactly `std::format`'s text or fail exactly when
  it fails.
- Compile-fail checks (`cmake.format_compile_checks`): invalid literal
  format strings must not compile at C++20.

## Comparison with existing solutions

### Benchmarks

The [timing results](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/fmt/results/format_benchmark.csv) cover owned strings on Windows x64 with MSVC 19.51, C++20, Release. Each median comes from 15 repetitions of 200000 calls. The following three cases illustrate how the choice of format affects the comparison.

| Operation | LumexFormat, ns/call | `std::format`, ns/call |
| --- | ---: | ---: |
| Decimal integer | 84.84 | 62.65 |
| Padded hexadecimal integer | 83.03 | 116.15 |
| Ten fields | 525.29 | 357.53 |

In this series `std::format` took less time for decimal output and ten fields. LumexFormat took less time for padded hexadecimal output.

The program compares the text for input indices 0 through 49 before timing. It skips that check for `std::to_string` in `double_shortest` because the C++20 function prints six fractional digits. In `append_to_buffer`, both `format_to` methods clear and reuse a string, then return a copy. The copy contributes to the measured time.

The first chart shows the range from minimum to maximum. The second divides each median by the LumexFormat median for that case. A value above 1 means LumexFormat took less time.

![Time per call, log scale](../../../benchmarks/fmt/results/format_benchmark.svg)

![Time relative to LumexFormat](../../../benchmarks/fmt/results/format_benchmark_relative.svg)

### Returned string capacity

The untimed [capacity check](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/fmt/results/format_capacity.csv) compares every returned string for eight input indices in each of `int` and `ten_args`. It records `size ()` and `capacity ()` in bytes, including any inline capacity. The maximum capacity for each method and case applies only to those inputs and the recorded standard library. It excludes the terminator, the string object, allocator overhead and temporary storage. It cannot tell you how many allocations took place.

The capacity run used clang-cl 21.1.7 and MSVC STL 202604 on Windows x64 (MSVC ABI, C++20, Release). The two methods returned identical text for each input.

| Case | Text, bytes | Maximum capacity, bytes (LumexFormat) | Maximum capacity, bytes (`std::format`) |
| --- | ---: | ---: | ---: |
| Decimal integer | 1 to 10 | 15 | 15 |
| Ten fields | 29 to 54 | 70 | 239 |

The longest ten-field string left 16 bytes of spare capacity with LumexFormat and 185 with `std::format`. Smaller capacity leaves less unused space when you keep the result. More spare capacity lets you append more text before the string has to grow. These observations cannot explain the separate MSVC timings.

### Compile time

In a separate [Linux series](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/fmt/results/compile_time.csv), each compiler parsed one translation unit seven times with `-fsyntax-only -O0`. For the C++20 `use` case, GCC 13.2 took a median of 560.5 ms with LumexFormat and 438.1 ms with `std::format`. Clang 23.1 with libc++ took 617.6 and 538.7 ms respectively. The LumexFormat probe includes `LumexFormat.hpp`. Both probes exclude code generation and linking. The medians describe one translation unit. Measure a full build separately if many files include the header.

![Compile time of one translation unit](../../../benchmarks/fmt/results/format_compile_time.svg)

See the [benchmark guide](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/fmt/README.md) for the inputs, commands and build requirements.

## Strengths and weaknesses

- Use LumexFormat when the same code must support C++11 and newer builds, or when a message needs named fields. With C++20 and a library providing `std::format`, the standard function can cover the positional fields in the example without a separate formatting dependency.
- For simple decimal conversion, `std::to_string` avoids a format string. For a message with padding, prefixes and multiple fields, the pattern expresses those choices together.
- For a fixed output limit, `format_to_n` reports the full length even if the output was cut short. Check that length before treating the result as complete. The owned-string timings do not predict the cost of writing directly into a fixed buffer.
