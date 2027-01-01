# Read a process setting with a fallback

[Program](bench_environment.cpp) | [Reference](native_environment.hpp) | [Samples](results/samples.csv) | [Medians](results/summary.md) | [Chart](results/environment_comparison.svg)

## Operation and checks

One call reads `LUMEX_BENCH_READ` and returns a fresh `std::string`. `lumex_environment::get_or` and the native adapter both take a mutex, look up the same name and return the caller's `fallback` text on a missing value. The process is single-threaded and the value is stable throughout each sample.

| Case | Stored ASCII text | Expected result | Calls per sample |
| --- | --- | --- | ---: |
| `hit-8` | `run-0123` | The stored text | 16384 |
| `hit-128` | 128 copies of `a` | The stored text | 16384 |
| `absent` | Variable removed | `fallback` | 16384 |

The program changes only its own process environment. Before timing it checks the write, the full stored value or the specific missing-variable error, and both complete results against independent expectations. Timed calls sample the returned length and a rotating byte, then destroy the result. Input bytes count the 16-byte key without the terminator. The case names give the size of the stored value on hits.

- On Windows the adapter converts the UTF-8 name to wide text, queries the size with `GetEnvironmentVariableW`, allocates a fresh wide buffer for a hit, reads the value and converts it back to UTF-8. It clears the last error before each lookup to distinguish empty and missing values. Lumex also uses the wide API, avoiding a separate C runtime environment copy.
- On Linux the adapter calls `std::getenv`, measures the returned text and copies the bytes. The missing case requires real removal with `unsetenv`. A build where Lumex can only assign empty text on removal fails the precheck.

Both implementations use C++11. The adapter maps lookup and conversion errors to the fallback and enforces the same 32767-unit read limit, counting the terminator on Windows only. The cases exclude concurrent growth, malformed input, allocation failure, writes and lock contention. The adapter makes no growth retries. Lumex passes a successful result through `EnvResult` before returning a copy. The adapter builds the final string directly.

Workspace is the returned string capacity in bytes from the full check of the single input in each case, excluding the terminator. This may include inline storage. It excludes the string object, intermediate copies, wide buffers and environment storage. It measures neither live allocations nor process memory.

## Interpret the results

The [paired method](../README.md#paired-comparisons) discards one warm-up pair and records eight pairs in alternating order. Both times include indirect dispatch, sampling the result and accumulating a checksum. The Native/Lumex ratio divides the reference median by the Lumex median for the same case. Above 1 means Lumex took less time.

The consumer probe returns an owned setting or its fallback using the same API or native adapter. The separate compile median covers six object builds after a warm-up pair. It includes compiler startup and excludes linking and building the libraries.

## Reproduce

Use a Release build with `LUMEX_BUILD_BENCHMARKS=ON` and the environment module enabled. From the checkout root with a clang-cl build and Python 3.8 or later, run the following commands. Use a fresh output directory for each run.

```text
cmake --build build --config Release --target LumexEnvironmentBench --parallel 4
python benchmarks/common/run_benchmark.py environment --build-dir build --out-dir run/environment --compiler clang-cl
python benchmarks/common/plot_results.py run/environment/samples.csv
```

The last command regenerates the table and chart from the samples. For an installed package configure the standalone project under `<prefix>/share/benchmarks/environment` and run `common/run_benchmark.py` from `<prefix>/share/benchmarks`. Omit `--compiler` for runtime only. The compile probe requires a checkout.
