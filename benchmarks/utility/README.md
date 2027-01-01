# Reversing four bytes in an unsigned integer

[Program](bench_utility.cpp) | [Samples](results/samples.csv) | [Medians](results/summary.md) | [Chart](results/utility_comparison.svg)

## Operation and checks

`swap32` reverses the byte order of one `std::uint32_t`. Lumex uses `bit::byte_swap` and the [reference](shifts.hpp) uses unsigned shifts and masks. Every 32-bit pattern is valid and there is no error result. Both paths reverse unconditionally, independent of host byte order. Neither reads an external buffer or decides whether a wire format needs conversion.

The program first checks zero, all ones, `0x12345678` and `0x80000001` against known answers. It then generates 1024 words from `std::mt19937` seeded with 42 and checks each result against an independent calculation that removes and appends base-256 digits. Setup and checks run before timing.

Each sample cycles through the generated array for 1048576 calls. The loop consumes all 32 result bits. Nanoseconds per call include indexing, indirect dispatch and result accumulation. With a small integer operation those common costs can account for much of the time.

## Interpret the results

Input bytes count one word. Workspace bytes count the scalar result using `sizeof (std::uint32_t)` for each implementation. The input array, generator and measurement loop are excluded. Neither operation allocates dynamic storage. The byte count is independent of register allocation and does not measure process memory.

The compile probe builds one function returning the reversed word from either the Lumex bit header or the reference header. It excludes linking and the initial build of the utility library. A Shifts/Lumex median time ratio above 1 means Lumex took less time for that row. Both source expressions can compile to the same instruction sequence.

## Reproduce

Follow the [paired comparison instructions](../README.md#paired-comparisons) for `utility` and build `LumexUtilityBench` in Release mode on Windows or Linux. The runtime target requests C++11. The compile probe uses C++14 with MSVC-style drivers. From the checkout root use a fresh output directory and the compiler used for the build.

```text
python benchmarks/common/run_benchmark.py utility --build-dir build --out-dir run/utility --compiler clang-cl
python benchmarks/common/plot_results.py run/utility/samples.csv
```

For an installed package, use `common/run_benchmark.py` from `<prefix>/share/benchmarks`, specify the standalone build directory and omit `--compiler clang-cl`. The compile probe is available only in the source checkout.
