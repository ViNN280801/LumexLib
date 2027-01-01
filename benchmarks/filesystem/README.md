# Extract a filename as an owned string

[Program](bench_filesystem.cpp) | [Reference](filename.hpp) | [Samples](results/samples.csv) | [Medians](results/summary.md) | [Chart](results/filesystem_comparison.svg)

## Operation and checks

One call extracts the final component from a relative ASCII path. Lumex starts with a `lumex::path` and calls `filename ().string ()`. The reference starts with a `std::string`, finds the last `/` and returns `substr` after it. Both produce and destroy a fresh `std::string` on each call. The Lumex expression also constructs an intermediate path. Neither operation consults the filesystem.

| Case | Input bytes | Result bytes | Calls per sample |
| --- | ---: | ---: | ---: |
| `filename-8` | 13 | 8 | 32768 |
| `filename-128` | 133 | 128 | 32768 |

Each path starts with `data/` and ends with a run of one letter followed by `.csv`. The program constructs four inputs per size, using `a`, `b`, `c` and `d`, and checks both full results against the expected filename before timing. Calls cycle through the inputs, sampling the result length and a rotating byte. Byte counts exclude terminators.

The shared domain excludes empty names, dot components, roots, backslashes and trailing separators. The string operation does not reproduce general path semantics. The comparison also excludes path construction from external text, encoding conversion and file queries. Both implementations use C++11 on Windows or Linux.

Workspace is the maximum returned string capacity in bytes over the four checks, excluding the terminator. It can include inline storage. It excludes the string object, temporary path storage and inputs, and measures neither live allocations nor process memory.

## Interpret the results

The [paired method](../README.md#paired-comparisons) discards one warm-up pair and records eight pairs in alternating order. Both times include indirect dispatch, sampling the result and accumulating a checksum. The String/Lumex ratio divides the reference median by the Lumex median for the same case. Above 1 means Lumex took less time.

The consumer probe extracts a filename from a prebuilt path or string with the same operation as the timed calls. Its source requires C++11 or later. The runner uses `-std=c++11` with GCC-style drivers and `/std:c++14` with cl and clang-cl. The separate compile median covers six object builds after a warm-up pair. It includes compiler startup and excludes linking and building the libraries.

## Reproduce

Use a Release build with `LUMEX_BUILD_BENCHMARKS=ON` and the filesystem module enabled. From the checkout root with a clang-cl build and Python 3.8 or later, run the following commands. Use a fresh output directory for each run.

```text
cmake --build build --config Release --target LumexFilesystemBench --parallel 4
python benchmarks/common/run_benchmark.py filesystem --build-dir build --out-dir run/filesystem --compiler clang-cl
python benchmarks/common/plot_results.py run/filesystem/samples.csv
```

The last command regenerates the table and chart from the samples. For an installed package configure the standalone project under `<prefix>/share/benchmarks/filesystem` and run `common/run_benchmark.py` from `<prefix>/share/benchmarks`. Omit `--compiler` for runtime only. The compile probe requires a checkout.
