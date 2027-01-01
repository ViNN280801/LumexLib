# LumexCrc for named and configurable checksums {#lumex_crc}

Choose a CRC by its full name and verify it against a known message before comparing checksums from two systems. CRC-32/ISO-HDLC and CRC-32/iSCSI both return 32 bits but use different polynomials. [LumexCrc](LumexCrc) supplies named engines, a catalogue for run-time selection and an interface for explicit parameters.

## Check a message with CRC-32/ISO-HDLC

The check message consists of the nine ASCII digits `123456789`, with no line ending or terminating zero. The following program exits successfully for the expected value `0xCBF43926`.

```cpp
#include <cstdint>

#include "lumex/core/crc/LumexCrc"

int
main ()
{
  using lumex::core::crc::parametric::Crc32IsoHdlc;
  std::uint8_t const check_ascii[]
      = { 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39 };
  std::uint32_t const crc
      = Crc32IsoHdlc::calculate (check_ascii, sizeof (check_ascii));
  return crc == 0xCBF43926U ? 0 : 1;
}
```

[The catalogue example](https://github.com/ViNN280801/LumexLib/blob/a0356e1e88f06d05f16af64411b07d0d5721b20d/lumex/examples/crc/example_crc.cpp) compares this value with the vector overload and checks CRC-82/DARC. [The file transfer example](https://github.com/ViNN280801/LumexLib/blob/a0356e1e88f06d05f16af64411b07d0d5721b20d/lumex/examples/crc/example_crc_workflow.cpp) changes one bit in a message and prints both checksums. For real transfers, agree on the covered bytes and the byte order of the transmitted checksum separately. The calculation returns a value and leaves serialization to the caller.

## Build and input types

Link the compiled target with `target_link_libraries(app PRIVATE lumex::crc)`. For an installed package, call `find_package(LumexLib REQUIRED)` first. In a selective source build, enable `LUMEX_BUILD_CORE` and `LUMEX_BUILD_CRC` with `utility`, `span` and `string_view` and their dependencies. The API works from C++11 on Windows and Linux. Linking the library supplies the catalogue functions and storage for specification constants bound to references before C++17.

Named engines accept a byte pointer and count, a vector of `std::uint8_t` or a Lumex span of constant bytes. A compatible `std::span` converts from C++20. The catalogue also accepts a Lumex text view, including conversions from `std::string` and, from C++17, `std::string_view`. A sized view includes embedded zeros.

## Select an algorithm

The following namespaces are under `lumex::core::crc`.

| Selection | Entry point | Result |
| --- | --- | --- |
| Name known at compile time | `parametric::Crc32IsoHdlc::calculate`, for example | The selected engine's value type |
| Catalogue index 0 through 111 | `catalog::compute_crc_catalog` | `std::uint64_t` for widths up to 64 bits |
| Catalogue index 0 through 112 | `catalog::compute_full_crc_catalog` | `parametric::crc_value_t` with `high` and `low` words |
| Run-time parameters, 1 through 64 bits | `catalog::compute_crc_with_rev_eng_params` | `std::uint64_t` |

The full catalogue preserves the first 112 indices. At index 112, `parametric::Crc82Darc` places the upper 18 bits in `high` and the lower 64 bits in `low`. For the first 112 indices, `high` is zero.

### Validate inputs before computing

- Check the index against `get_crc_catalog_entry_count ()` or `get_full_crc_catalog_entry_count ()` in `catalog`. Use the matching bit-width query to confirm the expected width. The shorter catalogue's width query also recognizes the transport sentinel `crc_catalog_legacy_index ()` as 8 bits, although that sentinel is outside the catalogue.
- Null data, a zero byte count or an invalid catalogue index yields zero, with both words zero for the full catalogue. A valid message can also yield zero. Handle an empty message explicitly if a protocol specifies a different value.
- For `catalog::crc_params_t`, supply `widthBits`, `poly` without the implicit high bit, `init`, `refIn`, `refOut` and `xorOut`. The function `validate_crc_rev_eng_params` checks only the width. Invalid widths yield zero.
- The run-time engine and `parametric::crc_parametric<Spec>` support all four combinations of input and output reflection for widths 1 through 64. Set `refIn` (`kRefIn`) to read each byte least significant bit first. Set `refOut` (`kRefOut`) to reverse the bits of the normal register across the specified width before applying `xorOut`.
- The separate `catalog::compute_transport_checksum` uses a process-wide 8-bit selection, initially CRC-8/MAXIM-DOW. Use named engines or explicit parameters for independent channels.

**Upgrading custom CRCs.** With `refIn=true` and `refOut=false`, earlier versions returned `0xE0` for the single byte `0x80` at width 8 with polynomial `0x07` and zero `init` and `xorOut`. The corrected result is `0x07`. With both flags set, the result remains `0xE0`. Built-in profiles are unchanged.

If you use this input-only reflection setting, recheck stored checksums and verify both ends of the protocol, including custom 8-bit transport. Update the library for run-time parameters and rebuild clients that use `crc_parametric` with a custom `Spec`.

## Comparison with existing solutions

The [CRC-32/ISO-HDLC benchmark](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/crc/README.md) compares one complete calculation per buffer with `boost::crc_32_type`. Both use polynomial `0x04C11DB7`, initial register and final XOR `0xFFFFFFFF`, and reflected input and output. Each Boost call starts with a fresh accumulator. Boost also accepts successive chunks in one accumulator. Only the benchmark needs Boost headers.

This comparison covers a named engine. It excludes catalogue dispatch, explicit parameters, the transport mode and CRC-82/DARC. The compile probe measures a consumer translation unit separately from the time to checksum a message.

**Measured on Windows AMD64.** This run used clang-cl 23.1.7, the MSVC STL and Boost 1.88.0, with Release flags `/O2 /Zi /MD`. Over eight samples, the 64-byte median was 74.63 ns per call for Lumex and 92.92 ns for Boost. The two 65536-byte medians were close at 108861.72 ns and 108922.66 ns respectively. The Boost/Lumex time ratio fell from 1.245 to 1.001. A ratio above 1 means Lumex took less time.

The byte counts cover different representations of the mutable checksum state. Lumex uses an 8-byte running remainder and the Boost accumulator object occupied 4 bytes. These figures exclude lookup tables and do not measure stack or process memory. The separate compile probe took a median of 350.97 ms for Lumex and 235.12 ms for Boost over six builds each with `/std:c++14 /O2 /MD`.

![CRC-32/ISO-HDLC and consumer compile times](../../../benchmarks/crc/results/crc_comparison.svg)

## Strengths and weaknesses

- Named engines keep the algorithm choice in the type. The catalogue lets a caller select among published sets at run time without constructing parameter records.
- For a fixed algorithm, time grows linearly with the input and working storage is independent of its length. Named engines of widths 8 through 64 use 256 entries of `std::uint64_t`, or 2048 bytes of table data per specification. C++11 builds the table on first use. From C++14 the table is a local constant expression. Narrower engines, CRC-82/DARC and explicit run-time parameters use bitwise loops.
- `calculate` operates on a complete range. Separate calls restart the calculation, so splitting a file and comparing the last chunk's result with the file checksum is incorrect. A CRC can detect accidental changes but cannot authenticate a sender.

The [parametric tests](https://github.com/ViNN280801/LumexLib/tree/a0356e1e88f06d05f16af64411b07d0d5721b20d/lumex/tests/core/crc/parametric) cover C++11, C++14, C++17 and C++20. The [catalogue tests](https://github.com/ViNN280801/LumexLib/tree/a0356e1e88f06d05f16af64411b07d0d5721b20d/lumex/tests/core/crc/catalog) cover C++11, C++17 and C++20, including published check values.
