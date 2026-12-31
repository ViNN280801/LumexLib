# LumexBase64 for binary data in text fields {#lumex_base64}

Use [LumexBase64](LumexBase64) to write a byte sequence to a text field and recover the bytes on the receiving side. The encoder uses the standard Base64 alphabet with `+` and `/`, adds `=` padding when needed and emits one line. The decoder also accepts unpadded input.

## Round-trip a binary field

The first byte here is zero. Passing a byte vector preserves it and the six bytes that follow. The program exits successfully only if the wire text and the recovered bytes both match.

```cpp
#include <string>
#include <vector>

#include "lumex/core/base64/LumexBase64"

int
main ()
{
  using lumex::core::base64::codec::Types::byte_type;
  using lumex::core::base64::decode::decoder;
  using lumex::core::base64::encode::encoder;

  std::vector<byte_type> const raw = { 0x00, 0x01, 0xFE, 0xFF, 'A', 'B', 'C' };
  std::string const wire = encoder::encode (raw);
  std::vector<byte_type> recovered;
  if (wire != "AAH+/0FCQw==" || !decoder::decode (wire, recovered))
    return 1;
  return recovered == raw ? 0 : 1;
}
```

[The API example](https://github.com/ViNN280801/LumexLib/blob/a0356e1e88f06d05f16af64411b07d0d5721b20d/lumex/examples/base64/example_base64.cpp) prints this payload in hex, encodes a subspan and checks malformed text. [The configuration example](https://github.com/ViNN280801/LumexLib/blob/a0356e1e88f06d05f16af64411b07d0d5721b20d/lumex/examples/base64/example_base64_workflow.cpp) sends several lines as one field and prints `roundtrip_ok=yes` on success.

## Build and input types

Link the compiled target with `target_link_libraries(app PRIVATE lumex::base64)`. For an installed package, call `find_package(LumexLib REQUIRED)` first. In a selective source build, enable `LUMEX_BUILD_CORE` and `LUMEX_BUILD_BASE64` with `utility`, `span` and `string_view` and their dependencies. The same API works from C++11 on Windows and Linux.

- `encode::encoder::encode` accepts a pointer and byte count, a vector of `byte_type` (unsigned char), a Lumex span of constant bytes or a text view. A null pointer in the two-argument form or an empty input returns an empty string.
- `decode::decoder::decode` and `validate::validator::is_valid_base64` take a text view or a character pointer and count. All three classes live under `lumex::core::base64`.
- A string literal, a C string or a `std::string` converts to the Lumex text view. From C++17 a `std::string_view` also converts. Use a sized input for embedded zeros. A bare C string stops at the first zero. From C++20 a compatible `std::span` converts to the Lumex span.

## Handle malformed input

Call `decode (wire, recovered)` directly when you need the bytes. It clears the vector first, checks the syntax and returns `false` with an empty vector on invalid input. The overload that returns a vector gives the same empty result for an error and for valid empty input. Use the validator alone when you only need to check syntax.

| Input | Result |
| --- | --- |
| `"Zg=="` or `"Zg"` | One byte, `0x66` |
| `""` or an empty text view | Valid, zero bytes |
| `nullptr` with a count of zero | Both validation and decoding fail |
| `"Z"`, `"Zg="`, `"Z=g="` | Invalid final length or padding |
| Whitespace, a zero inside the specified range, `-` or `_` | Invalid character |

A final unpadded group may contain two or three characters. With padding the total length must be a multiple of four. The validator does not check the unused low bits of the last data character. For example, `"Zh=="` and `"Zg=="` both decode to `0x66`. If a field requires canonical padded text, decode it and compare its re-encoding with the original.

## Comparison with existing solutions

The [encoding benchmark](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/base64/README.md) compares the vector overload with Boost.Archive's `base64_from_binary` and `transform_width` iterators. Both paths reserve the padded length, build a fresh `std::string` and return the same text. The Boost adapter supplies the padding. Boost is optional for the benchmark. The library itself needs no Boost headers.

The benchmark covers valid binary inputs only. It excludes validation and decoding because the iterator pipeline used here has no matching contract for malformed text or the cleared output vector. The compile probe measures a consumer translation unit for each path, excluding construction of the compiled library.

**Measured on Windows AMD64.** This run used clang-cl 23.1.7, the MSVC STL and Boost 1.88.0, with Release flags `/O2 /Zi /MD`. The medians over eight samples were 108.85 ns per 64-byte input for Lumex and 226.29 ns for Boost. For 65536 bytes they were 61014.06 ns and 181545.31 ns respectively. The Boost/Lumex time ratio grew from 2.079 to 2.975. A ratio above 1 means Lumex took less time.

The maximum result capacity matched for both implementations at each size, 95 and 87391 bytes respectively. This excludes the terminator and measures neither live heap use nor process memory. The separate compile probe favored Boost. Over six builds per implementation with `/std:c++14 /O2 /MD`, the median was 321.96 ms for Lumex and 304.21 ms for Boost.

![Base64 encoding and consumer compile times](../../../benchmarks/base64/results/base64_comparison.svg)

## Strengths and weaknesses

- The sized interfaces handle binary data without a preliminary copy. The boolean decoder distinguishes invalid input from an empty field and can reuse the output vector's capacity.
- Encoding and decoding take linear time. Encoding `n` bytes writes `4 * ceil(n / 3)` characters. Decoding `m` alphabet characters, excluding padding, writes `floor(3 * m / 4)` bytes. The owning outputs require space proportional to the payload. Allocation failure can throw even when the syntax is valid.
- The functions operate on whole fields. A streaming sink can consume Boost iterators incrementally. Lumex always returns the complete encoded string. For a URL-safe alphabet or folded lines, convert the format before decoding.

The [Base64 tests](https://github.com/ViNN280801/LumexLib/tree/a0356e1e88f06d05f16af64411b07d0d5721b20d/lumex/tests/core/base64) cover encoding, decoding and validation in C++11, C++17 and C++20.
