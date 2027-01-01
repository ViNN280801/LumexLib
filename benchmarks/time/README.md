# Format a fixed local timestamp

[Program](bench_time.cpp) | [Reference](strftime.hpp) | [Samples](results/samples.csv) | [Medians](results/summary.md) | [Chart](results/time_comparison.svg)

## Operation and checks

Each C++11 implementation takes the same `std::time_t` and prebuilt format string, converts the instant to local time and returns a fresh `std::string`. `lumex_time::timestamp` uses `std::put_time` in a fresh `std::ostringstream`. The reference calls `std::strftime` into a 64-byte local buffer and constructs a string of the reported length. Both destroy their output after sampling.

The process selects the classic C++ locale, the C locale and `TZ=UTC0` before checking any timestamps. The reference uses `localtime_s` on Windows and `localtime_r` on Linux. Both paths can fall back to UTC and then decimal seconds if calendar conversion fails. The precheck requires successful local conversion and exact matches to the following fixed strings. A zero-length `strftime` result fails the run.

| Seconds since the Unix epoch | `date` with `%Y%m%d` | `date-time` with `%Y-%m-%d %H:%M:%S` |
| ---: | --- | --- |
| 946684800 | `20000101` | `2000-01-01 00:00:00` |
| 951827696 | `20000229` | `2000-02-29 12:34:56` |
| 978307200 | `20010101` | `2001-01-01 00:00:00` |
| 1704153599 | `20240101` | `2024-01-01 23:59:59` |

Each sample cycles through the four instants for 8192 calls. The token uses the result length and a rotating byte. Inputs count `sizeof (std::time_t)` plus the format length in bytes without the terminator. These cases exclude the current clock reading, fallback behavior, changing time zones, long or invalid formats, numeric counters and logging.

Workspace is the maximum returned string capacity in bytes across the four checks, excluding the terminator. It may include inline storage. It excludes the string object, stream, calendar snapshot, formatting buffers and locale state. It measures neither live allocations nor process memory.

## Interpret the results

The [paired method](../README.md#paired-comparisons) discards one warm-up pair and records eight pairs in alternating order. Both times include indirect dispatch, sampling the result and accumulating a checksum. The Strftime/Lumex ratio divides the reference median by the Lumex median for the same case. Above 1 means Lumex took less time.

The consumer probe formats a supplied instant and format string with the same two implementations. The separate compile median covers six object builds after a warm-up pair. It includes compiler startup and excludes linking and building the libraries.

## Reproduce

Use a Release build with `LUMEX_BUILD_BENCHMARKS=ON` and the time module enabled. From the checkout root with a clang-cl build and Python 3.8 or later, run the following commands. Use a fresh output directory for each run.

```text
cmake --build build --config Release --target LumexTimeBench --parallel 4
python benchmarks/common/run_benchmark.py time --build-dir build --out-dir run/time --compiler clang-cl
python benchmarks/common/plot_results.py run/time/samples.csv
```

The last command regenerates the table and chart from the samples. For an installed package configure the standalone project under `<prefix>/share/benchmarks/time` and run `common/run_benchmark.py` from `<prefix>/share/benchmarks`. Omit `--compiler` for runtime only. The compile probe requires a checkout.
