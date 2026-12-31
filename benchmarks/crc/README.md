# CRC-32/ISO-HDLC on complete buffers

[Program](bench_crc.cpp) | [Boost adapter](boost_crc32.hpp) | [Samples](results/samples.csv) | [Medians](results/summary.md) | [Chart](results/crc_comparison.svg)

## Operation and checks

One call produces a 32-bit checksum for one complete byte vector. Lumex uses `Crc32IsoHdlc::calculate`. The Boost adapter creates a fresh `boost::crc_32_type`, calls `process_bytes` once for a nonempty input and reads `checksum ()`. Both start from `0xFFFFFFFF`, reflect input and output, use polynomial `0x04C11DB7` and XOR the result with `0xFFFFFFFF`. Neither creates a copy of the input or allocates a result buffer.

Before timing, the program requires zero for empty input and `0xCBF43926` for the nine ASCII bytes of `123456789`. It compares both implementations on every generated buffer. Timed calls return the complete checksum. These checks exercise the lookup tables before the first sample, so the results exclude first-use initialization.

| Case | Bytes per input | Calls per sample |
| --- | ---: | ---: |
| `crc32-64` | 64 | 131072 |
| `crc32-65536` | 65536 | 128 |

Each sample processes 8 MiB. Calls cycle through four [generated inputs](../common/bytes.hpp) per size. The generator starts from seed 42 and takes the low byte of each `std::mt19937` draw. Generation is outside the timed region.

## Interpret the results

Runtime is the median of elapsed nanoseconds divided by calls per sample. A Boost/Lumex time ratio above 1 means Lumex took less time for that operation. The separate compile rows measure compiling one function that returns a `std::uint32_t` with either implementation. They exclude linking and building the Lumex library.

Workspace bytes describe the mutable state for one checksum. Lumex keeps the running remainder in a local `std::uint64_t`. The Boost measurement is `sizeof (boost::crc_32_type)` for the whole accumulator object. Neither figure includes the input, the returned value, the loop variables or read-only tables. On an eight-bit byte platform, the Lumex table contains 256 entries of `std::uint64_t` and the Boost.CRC table contains 256 entries of its register type. Object sizes and table contents do not measure stack usage, live heap allocations or process memory.

## Reproduce

Follow the [build and measurement instructions](../README.md#paired-comparisons) with module `crc`, target `LumexCrcBench` and the optional Boost.CRC headers. Use a fresh output directory to preserve the recorded samples. Run from the checkout root with the same compiler and Boost headers as the build.

```text
python benchmarks/common/run_benchmark.py crc --build-dir build --out-dir run-crc --compiler clang-cl --boost-include <include>
```

The compile probe `compile_time.cpp` is available only in a source checkout. For an installed package, run `common/run_benchmark.py` from `<prefix>/share/benchmarks` with the same module and directory arguments. Omit `--compiler` and `--boost-include` to measure runtime only.
