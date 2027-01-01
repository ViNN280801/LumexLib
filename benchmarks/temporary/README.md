# Select and assemble the temporary directory path

[Program](bench_temporary.cpp) | [Reference](compose.hpp) | [Samples](results/samples.csv) | [Medians](results/summary.md) | [Chart](results/temporary_comparison.svg)

## Operation and checks

The benchmark compares `lumex_temporary::get_temp_directory_path ()` with composing the underlying public Lumex operations in the caller. Both select the base on every invocation, append `Lumex` and a trailing native separator, and return an owned `lumex::path`. They share the filesystem implementation and, on Linux, the environment implementation. The comparison covers a convenience function and its direct equivalent within the same library.

The C++11 program sets synthetic process-local variables before each applicable case. It neither creates the named directories nor requires them to exist.

| Platform and case | Settings | Expected path |
| --- | --- | --- |
| Windows, `system` | `TMP` and `TEMP` both set to `C:\LumexBench\` | `C:\LumexBench\Lumex\` |
| Linux, `home` | `HOME=/lumex-home`, `TMPDIR=/lumex-tmp`, `APPIMAGE` unset | `/lumex-home/Lumex/` |
| Linux, `appimage` | Same settings with `APPIMAGE=1` | `/lumex-tmp/Lumex/` |

On Windows both calls use the system temporary directory query. On Linux a nonempty `APPIMAGE` selects the system query and an empty or missing value selects `HOME`. Missing home text on the latter path causes an exception. Both implementations take the system query's stored path directly, so a failed query can give a relative result. The precheck rejects failed setup and requires both complete results to be absolute and match the expected spelling. Error paths, random name generation, file creation and cleanup are outside the comparison.

Each sample makes 16384 calls. The token uses the length and a rotating byte of the native path before destruction. Input bytes count the selected ASCII base, including a trailing separator if supplied, excluding the terminator. Workspace is `sizeof (lumex::path)` on each side. It includes inline storage and excludes any dynamic character buffers, environment state and intermediate values. It measures neither live allocations nor process memory.

## Interpret the results

The [paired method](../README.md#paired-comparisons) discards one warm-up pair and records eight pairs in alternating order. Both times include indirect dispatch, sampling the result and accumulating a checksum. The Composed/Lumex ratio divides the reference median by the Lumex median for the same case. Above 1 means Lumex took less time.

The consumer probe returns a path through either the temporary module or the direct composition. The separate compile median covers six object builds after a warm-up pair. It includes compiler startup and excludes linking and building the libraries.

## Reproduce

Use a Release build with `LUMEX_BUILD_BENCHMARKS=ON` and the temporary module enabled. From the checkout root with a clang-cl build and Python 3.8 or later, run the following commands. Use a fresh output directory for each run.

```text
cmake --build build --config Release --target LumexTemporaryBench --parallel 4
python benchmarks/common/run_benchmark.py temporary --build-dir build --out-dir run/temporary --compiler clang-cl
python benchmarks/common/plot_results.py run/temporary/samples.csv
```

The last command regenerates the table and chart from the samples. For an installed package configure the standalone project under `<prefix>/share/benchmarks/temporary` and run `common/run_benchmark.py` from `<prefix>/share/benchmarks`. Omit `--compiler` for runtime only. The compile probe requires a checkout.
