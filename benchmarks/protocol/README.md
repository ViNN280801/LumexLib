# Protocol decoding and table compile time

This suite measures two workloads separately. The paired comparison decodes a fixed six-byte reading and compiles a function that reads its fields. The original syntax-only series measures the cost of protocol tables of different sizes.

## Decoding two fields

[Samples](results/samples.csv) | [Medians](results/summary.md) | [Chart](results/protocol_comparison.svg)

The [program](bench_protocol.cpp) compares a [named binary layout](decode_reading.hpp) with [explicit shifts](shifts.hpp). Both decoders read a little-endian 32-bit tick count followed by a big-endian 16-bit level. The reference widens every byte before shifting. Both take the same input by reference and return their result by value. Neither requires an output buffer.

Before warm-up, the program checks both fields against four known readings, including high bits in both fields and asymmetric byte patterns. It requires `truncated` for lengths zero through five and `trailing_bytes` for length seven. It then compares both fields for all four timed inputs. The [input generator](../common/bytes.hpp) takes the low byte of each successive `std::mt19937` draw starting at seed 42.

Each `decode-6` sample cycles through these four valid inputs for 1000000 calls. The [timer](../common/measure.hpp) runs one warm-up pair followed by eight measured pairs in alternating order. Each call selects a buffer, decodes both fields, checks success and combines the ticks and level into one 48-bit value. The times include indirect dispatch and checksum accumulation. They exclude framing, command lookup, transport and invalid inputs.

`workspace_bytes` is `sizeof` the complete returned object, including status and any padding. Lumex uses an `expected` holding a named record or `std::error_code`. The reference stores both numbers and a 16-bit status with three possible values. These sizes depend on the ABI. They exclude input buffers, temporary storage and process memory. An optimizer can keep fields in registers.

The optional object-file probes compile one function that reports success or failure and writes both fields on success. The Lumex version includes the protocol umbrella through the layout header. The reference includes the shift decoder. These builds include code generation and exclude linking. The [runner](../common/run_benchmark.py) discards one warm-up pair, then times six pairs of compiler invocations, alternating the order.

### Results for the six-byte reading

The recorded run used Windows 10.0.19044 x64 (MSVC ABI) on a 12th Gen Intel Core i7-12700K. Both the benchmark and the compiler probes ran on one logical processor (CPU 0, affinity mask 1). The library sources came from LumexLib `ec0dff72d8`. For the paired decoder comparison, use the benchmark sources and shared scripts shipped with these results.

CMake 4.2.1 and Ninja built the shared Release configuration with clang-cl 21.1.7, MSVC toolset 14.51.36231, MSVC STL 202604 and Windows SDK 10.0.28000.0. The build used the Portable profile, enforced contracts and disabled LTO.

CMake requested C++11 for the executable. The compiler used its default C++14 mode with `/O2 /Zi /MD /WX /DNDEBUG`. The separate object-file probes used `/std:c++14 /O2 /MD /DNDEBUG`.

| Median | Lumex | Shifts | Shifts / Lumex |
| --- | ---: | ---: | ---: |
| Decode, ns/call | 1.43255 | 1.2629 | 0.882 |
| Compile, ms/build | 491.16795 | 211.58085 | 0.431 |

The last column divides the Shifts median by the Lumex median before rounding. A ratio above 1 favors Lumex. Shifts took less time in both comparisons. The decode samples ranged from 1.4324 to 1.4744 ns/call for Lumex and from 1.2622 to 1.2844 for Shifts. These times describe repeated reads of just four valid messages.

On this ABI the Lumex result occupied 24 bytes and the Shifts result 8 bytes. Shifts handles this fixed layout with a three-way status. Lumex exposes fields by name and returns a library error code on failure. The object sizes say nothing about allocation counts.

![Median decode and compile times on separate scales](results/protocol_comparison.svg)

### Reproduce the paired comparison

Follow the [paired comparison instructions](../README.md#paired-comparisons) to configure a Release checkout. With clang-cl, run the following commands.

```sh
cmake --build build --parallel --config Release --target LumexProtocolBench
python benchmarks/common/run_benchmark.py protocol --build-dir build --out-dir run/protocol --compiler clang-cl
python benchmarks/common/plot_results.py run/protocol/samples.csv
```

The program requires C++11 or later on Windows and POSIX. It links `lumex::protocol` and needs no external reference library, JSON support, framing or transport. The probes use C++14 with cl and clang-cl and C++11 with GCC and Clang. Use the same compiler as CMake.

For an [installed pair](../README.md#run-an-installed-pair), select `protocol`, build `LumexProtocolBench` and omit `--compiler`. The optional `LumexProtocolBenchmarkRun` target runs the runtime comparison only. The compiler probes and table fixtures require a checkout.

## Method

For the separate syntax-only table series, `compile_time.py` defines `BENCH_PROTOCOL_TABLE` for each syntax-only build of `compile_time.cpp`. This selects the table workload even when the macro value is zero. The compiler uses `/Zs` for cl and clang-cl or `-fsyntax-only -O0` for GCC and Clang.

| Variant | Contents |
| ---: | --- |
| 0 | Module headers |
| 1 | Headers and 40 scaled 16-bit fields |
| 2 | Variant 1 and a 100-row command table |
| 3 | Variant 2 with runtime entries for all rows and three client methods |
| 4 | Headers and a 40-field layout with mixed field types, including arrays, counts, unions and an optional tail |
| 5 | Variant 4 with encoding and decoding in binary, fixed-width text and tokenized text layouts |
| 6 | A synthetic device table with 36 row definitions in ten protocol layers and five registries |
| 7 | Variant 6 with runtime indexes for six layers and their registries |

For the recorded series the script took five samples per variant and saved the median and minimum in [compile_time.csv](results/compile_time.csv). The CSV standard field `11` selects C++11 for GCC and Clang and C++14 for cl and clang-cl. The second pass uses C++20. To repeat the Windows series without replacing the recorded file, run from the root of a checkout.

```sh
python benchmarks/protocol/compile_time.py --compiler "cl=cl" --compiler "clang-cl=clang-cl" --repeats 5 --out-dir run/tables
```

## Results

The table gives the total median wall time per variant in milliseconds on Windows 10 with MSVC 19.51 and clang-cl 21.1.7 on 26 October 2026. Subtract the headers column to estimate the additional cost of each workload.

| Toolchain | Standard | Headers | + 40-field layout | + 100 rows | + entries, methods | 40 fields of every kind | + encode and decode, 3 layouts | device table | + its index |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| cl.exe | C++14 | 465 | 475 | 606 | 701 | 510 | 670 | 702 | 1281 |
| cl.exe | C++20 | 838 | 874 | 958 | 1073 | 855 | 1044 | 1031 | 1616 |
| clang-cl | C++14 | 412 | 414 | 460 | 493 | 423 | 501 | 485 | 723 |
| clang-cl | C++20 | 646 | 653 | 706 | 735 | 666 | 737 | 727 | 980 |

In C++14, the 40-field layout and 100-row table together added 141 ms with cl and 48 ms with clang-cl over the headers. The device table added 237 ms and 73 ms respectively. Building its indexes added a further 579 ms and 238 ms. The syntax-only series cannot establish the cost of generating object code or decoding a message at runtime.
