# Checked addition of two signed 32-bit integers

[Program](bench_math.cpp) | [Samples](results/samples.csv) | [Medians](results/summary.md) | [Chart](results/math_comparison.svg)

## Operation and checks

`add-mixed` compares `integer::checked_add` on two `std::int32_t` values with [widened addition](wide_add.hpp). The reference converts the first operand to `std::int64_t` before adding, checks both 32-bit limits and narrows only a representable sum. An empty Lumex optional and the reference status `add_status::overflow` both indicate overflow. The value has meaning only on success.

Each sample makes 1048576 calls, cycling through eight pairs in fixed order. Four give the minimum, maximum, zero and minus one. The other four overflow in either direction, by one or by adding a limit to itself. Before timing, both implementations must match the expected status for every pair and the full sum for every success. The timed loop encodes overflow as zero and a valid sum as its unsigned 32-bit representation plus one in 64 bits.

## Interpret the results

Input bytes count two operands. Workspace counts the size of the returned object, including any padding. Lumex returns an optional holding a 32-bit integer. The reference returns a structure with a 32-bit integer and a 32-bit status enum. Neither allocates a result buffer. The figures exclude the fixture, temporaries and measurement loop and do not estimate process memory.

Nanoseconds per call include input selection, indirect dispatch, result encoding and checksum accumulation. These common costs can dominate a single addition. The fixed overflow frequency and order limit what this says about other workloads. The compile probe returns each implementation's native result for one checked addition. It includes the respective header and excludes linking. The ratio divides the `int64_t` median by the Lumex median. Above 1 means Lumex took less time.

## Reproduce

Follow the [paired comparison instructions](../README.md#paired-comparisons) for `math` on Windows or Linux. Build `LumexMathBench` in Release mode. The target requests C++11. The compile probe uses C++14 with MSVC-style drivers. From the checkout root, use a fresh output directory and the compiler configured by CMake.

```text
python benchmarks/common/run_benchmark.py math --build-dir build --out-dir run/math --compiler clang-cl
python benchmarks/common/plot_results.py run/math/samples.csv
```

From an installation, run `common/run_benchmark.py` under `<prefix>/share/benchmarks` with the standalone build directory and omit `--compiler clang-cl`. Only a checkout includes the compile probe.
