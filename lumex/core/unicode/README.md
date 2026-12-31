# LumexUnicode for UTF-8 validation and text conversion {#lumex_unicode}

Use `lumex::core::unicode::utf` to check UTF-8 or locate the first malformed sequence. Use `lumex::core::unicode::convert` to convert between UTF-8 and native wide strings. **Validate first if losing bytes would change the meaning of the input.** Conversion silently skips malformed input.

The public header is `"lumex/core/unicode/LumexUnicode"`. Link `lumex::unicode` from C++11 onward. The module is header-only and its CMake target brings in `lumex::utility` for assertions and byte swapping. In a source build keep `LUMEX_BUILD_UNICODE` and `LUMEX_BUILD_UTILITY` enabled.

## Read a length-delimited field

A field can contain a zero byte. Pass its length through validation and conversion so the text following that byte survives. Here the field contains the letter A, a zero and U+1F600. The round trip preserves all six bytes.

```cpp
#include <cstddef>
#include <iostream>
#include <string>

#include "lumex/core/unicode/LumexUnicode"

namespace utf = lumex::core::unicode::utf;
namespace convert = lumex::core::unicode::convert;

int
main ()
{
  std::string const field ("A\0\xF0\x9F\x98\x80", 6);
  std::size_t const offset
      = utf::utf8_valid_prefix_length (field.data (), field.size ());
  if (offset != field.size ())
    {
      std::cerr << "Invalid UTF-8 at byte " << offset << '\n';
      return 1;
    }

  std::wstring const wide = convert::to_wide (field);
  return convert::to_utf8 (wide) == field ? 0 : 2;
}
```

The wide string contains four units with a 2-byte `wchar_t` (UTF-16 on Windows) and three with a 4-byte `wchar_t` (UTF-32 on Linux and macOS). U+1F600 takes a surrogate pair in UTF-16. These are the two widths supported by the wide-string policies. The conversion uses neither a system code page nor the current locale.

## Choose how to handle malformed input

| Operation | Result |
| --- | --- |
| `utf::is_valid_utf8 (data, size)` | Returns whether every byte belongs to a well-formed sequence. An empty buffer is valid. |
| `utf::utf8_valid_prefix_length (data, size)` | Returns a byte count ending on a sequence boundary. A truncated sequence leaves its lead byte outside the prefix. |
| `convert::to_wide (bytes)` | Returns a `std::wstring`. At a byte that starts no well-formed sequence, skips that byte and resumes at the next one. |
| `convert::to_utf8 (wide)` | Returns a `std::string`. Skips unpaired UTF-16 surrogates, or surrogate values and values above U+10FFFF in UTF-32. |

For example, the bytes `41 E2 82 42` have a valid prefix of one byte. The three-byte sequence starting at `E2` lacks its last continuation byte. Validation fails, while `to_wide` yields `L"AB"`. The decoder also skips overlong encodings and encoded surrogates. It preserves an actual U+FFFD in the input. For chunked input, keep a potentially incomplete sequence until the next chunk arrives. The decoder carries no state across calls.

Both validators are nonthrowing and take a pointer to `char` or `std::uint8_t` plus a size in bytes. With C++20 `char8_t` support they also accept `char8_t` buffers. The string conversion functions accept a string, a pointer with a length in source units, or a zero-terminated pointer. The last form stops at the first zero. A null pointer is valid only with an explicit zero length. Producing a string can throw on allocation failure.

## Convert buffers in other encodings

Choose a decoder in `utf` for the input and a counter or writer for the destination. For example, call `utf::utf16_decoder<false>::process (units, count, 0, utf::utf8_counter ())` on a native-order array of `std::uint16_t`. Allocate that many bytes. For a nonempty result, repeat the call with the first output pointer of type `std::uint8_t *` in place of `0` and `utf::utf8_writer ()` in place of the counter. It returns the pointer past the last byte written. Keep the input unchanged between passes. The writer takes no capacity argument.

Use `utf16_decoder<true>` or `utf32_decoder<true>` to swap each input unit before decoding. The caller identifies the encoding and handles any byte order mark. `latin1_decoder` maps each byte to the corresponding code point. `latin1_writer` writes `?` for a code point outside Latin-1.

The complete examples in `lumex/examples/unicode/` are [example_unicode.cpp](https://github.com/ViNN280801/LumexLib/blob/a0356e1e88f06d05f16af64411b07d0d5721b20d/lumex/examples/unicode/example_unicode.cpp) (round trips, byte order, counters and writers) and [example_unicode_workflow.cpp](https://github.com/ViNN280801/LumexLib/blob/a0356e1e88f06d05f16af64411b07d0d5721b20d/lumex/examples/unicode/example_unicode_workflow.cpp) (read files with different byte order marks, convert Latin-1 and write UTF-16 big endian). Build targets `LumexUnicodeExample` and `LumexUnicodeExampleWorkflow` run as CTest examples when tests are enabled.

## Comparison with existing solutions

On Windows, `MultiByteToWideChar` and `WideCharToMultiByte` with `CP_UTF8` convert between UTF-8 and UTF-16. They accept explicit input lengths and caller-owned output buffers. A zero return on a nonempty conversion signals failure. The benchmark adapters use flags of zero and check both calls. Since the handling of malformed text differs from LumexUnicode, the comparison covers only well-formed input. The Windows conversions also compute an output length or write output, so the suite makes no speed comparison for a UTF-8 prefix check alone.

The [Windows benchmark](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/unicode/README.md) measures both directions. Each implementation counts output units, resizes a fresh string and fills it. The full output must match an independently specified string before timing. The short mixed input contains ASCII, a zero, U+00E9, U+20AC and U+1F600. The longer mixed case repeats it 256 times. The ASCII case repeats a 16-byte record 256 times. Input sizes count source bytes, including both bytes of each Windows wide unit.

**Measured on Windows AMD64.** This run used clang-cl 23.1.7 and the MSVC STL with Release flags `/O2 /Zi /MD`. Lumex took less time in both directions on the two mixed strings. For the longer mixed input, the median UTF-16 to UTF-8 conversion took 3119.09 ns with Lumex and 3774.51 ns with Win32. The same direction on the ASCII input favored Win32 at 839.21 ns against 3776.56 ns for Lumex. In the reverse direction on ASCII, Lumex took 865.62 ns and Win32 took 960.11 ns. Both implementations reported the same result capacity for each case.

![Windows UTF-8 and UTF-16 string conversions and compile times](../../../benchmarks/unicode/results/unicode_comparison.svg)

One operation includes result construction, sampling one output unit and destroying the string. After one warm-up pair, the runner records eight pairs, alternating which implementation runs first. The time ratio divides the Win32 median by the Lumex median for the same case. Above 1 means Lumex took less time. Workspace counts the returned string's capacity plus the terminator in bytes, including any inline storage. It excludes the rest of the string object, allocator overhead and other working storage. This figure measures neither live heap allocations nor process memory.

The separate compile probe, `benchmarks/unicode/compile_time.cpp`, is available in the source checkout only. It exposes the same two conversions using either the Lumex umbrella or the Win32 adapter. For clang-cl the runner uses `/std:c++14 /O2 /MD` and compiles without linking. It discards one warm-up pair and records six pairs including compiler startup. The median build time was 315.15 ms for Lumex and 464.45 ms for the Win32 adapter.

To repeat the comparison, start an x64 Windows developer shell with Ninja, clang-cl and Python 3.8 or later. Run these commands at the source root on an idle machine with a fresh build directory. The compiler passed to the runner must resolve to the one in the CMake cache.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang-cl -DLUMEX_BUILD_SHARED_LIBS=ON -DLUMEX_BUILD_BENCHMARKS=ON
cmake --build build --target LumexUnicodeBench --parallel 4
python benchmarks/common/run_benchmark.py unicode --build-dir build --out-dir run --compiler clang-cl
```

The runner writes `samples.csv`, `summary.md` and `unicode_comparison.svg` in `run/`. The data for the chart above are in `benchmarks/unicode/results/`. To regenerate the chart and summary from the new samples, run `python benchmarks/common/plot_results.py run/samples.csv`.

## Strengths and weaknesses

- Validation can report the exact byte offset without constructing a string. Supported x86 builds select scalar, SSSE3 or AVX2 code at run time. AArch64 builds with NEON under GCC or Clang can use NEON. Other targets have a scalar path. Define `LUMEX_UNICODE_UTF8_VALIDATE_NO_SIMD` before including the header to request scalar validation.
- The same conversion API handles both common widths of `wchar_t`. The convenience functions make two passes and own their result. Use the lower-level writers when the caller already has a sufficiently large buffer.
- Skipping malformed units can join previously separate text. Use a validator before accepting UTF-8 identifiers. The converters give no error offset for malformed wide input.
- Transcoding preserves code points in valid Unicode input. It performs no normalization, case folding or grapheme segmentation.
