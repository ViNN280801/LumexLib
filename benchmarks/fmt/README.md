# LumexFormat benchmarks

The [program](bench_format.cpp) measures the time to return a `std::string` and separately records how much text the returned string can hold. An independent script measures compile time. Each measurement has its own CSV.

[Timing summaries](results/format_benchmark.csv) | [String sizes and capacities](results/format_capacity.csv) | [Compile times](results/compile_time.csv) | [Timing tables](results/format_benchmark.md)

![Time per call](results/format_benchmark.svg)

![Time relative to LumexFormat](results/format_benchmark_relative.svg)

![Compile time](results/format_compile_time.svg)

## Method

The timing cases cover decimal and padded hexadecimal integers, fixed and shortest floating-point output, a padded string, a log line, ten fields and appending into a reused string. Before timing, the program compares each method's output with LumexFormat for input indices 0 through 49. It skips `std::to_string` in `double_shortest` because C++20 prints six fractional digits there. That row provides context only.

For each method and case, the program warms up with 20001 calls and measures 15 repetitions of 200000 calls. The CSV retains the median, minimum and maximum time per call. Each call includes the function wrapper, returning an owned string and adding its length to a volatile counter. In `append_to_buffer`, both `format_to` methods clear and reuse a string and return a copy. Use `--quick` for a smoke check with three repetitions of 20000 calls.

The recorded MSVC timing run used function-local static strings and a static stream in `append_to_buffer`. The current program creates one string per enabled `format_to` method and one stream before building the scenarios. Each of these methods reuses its own object through the output checks, warm-up and timed calls. The recorded times include any cost of accessing the original static objects.

The current `snprintf` cases also check the return value of `vsnprintf` on every call before copying the text. A negative result or a length of 256 bytes or more stops the run. The recorded MSVC timings predate this check.

### Returned string capacity

`--capacity` runs without a timer. It requires both LumexFormat and `std::format` and checks every pair of strings for equality before writing any rows. Each method returns a fresh string. For indices 0, 1, 9, 10, 99, 100, 9999 and 199999, the program uses the same two cases as the timing suite.

| Case | Text |
| --- | --- |
| `int` | Decimal representation of the index multiplied by 7919 |
| `ten_args` | Five consecutive integers starting at the index, alternating with `a`, `bb`, `ccc`, `dddd`, `eeeee`, with a space between fields |

Each row records the input index, method, string size and capacity in bytes, along with the compiler, standard library, architecture, C++ language mode and build. For each case and method, take the largest `capacity_bytes` over the eight rows. Inline storage counts. The terminator, string object, allocator overhead and temporary storage are excluded. Capacity alone cannot establish the number of allocations or process memory use.

The capacity run used Windows 10.0.19044 x64 (MSVC ABI) on a 12th Gen Intel Core i7-12700K. It ran on one logical processor (CPU 0, affinity mask 1). The library sources came from LumexLib `ec0dff72d8`. For the capacity mode, use the benchmark sources shipped with these results.

CMake 4.2.1 and Ninja built the shared Release configuration with clang-cl 21.1.7, MSVC toolset 14.51.36231, MSVC STL 202604 and Windows SDK 10.0.28000.0. The build used the Portable profile, enforced contracts and disabled LTO. The executable used C++20 with `/O2 /Zi /MD /WX /DNDEBUG` and linked `lumex::fmt`, which brings in `lumex::utility`.

Both methods produced the same text at each index. All sizes and capacities below are in bytes.

| Case | Output size | Maximum LumexFormat capacity | Maximum `std::format` capacity |
| --- | ---: | ---: | ---: |
| `int` | 1 to 10 | 15 | 15 |
| `ten_args` | 29 to 54 | 70 | 239 |

For `ten_args`, LumexFormat returned strings with capacities of 31, 47 or 70 bytes. Every `std::format` result had capacity 239. At index 199999 the same 54 bytes of text left room for 16 more bytes with LumexFormat and 185 with `std::format`. This difference matters if you keep the strings or append to them. The separate MSVC timing series used a different compiler.

## Running

Build the C++20 executable in Release mode. Run timing on an otherwise idle machine without sanitizers. The following commands use a single-configuration generator from the root of a checkout.

```sh
cmake -S . -B build-bench -DCMAKE_BUILD_TYPE=Release -DLUMEX_BUILD_BENCHMARKS=ON
cmake --build build-bench --parallel --config Release --target LumexFmtBenchmark
build-bench/bin/LumexFmtBenchmark --capacity build-bench/format_capacity.csv
build-bench/bin/LumexFmtBenchmark build-bench/format_benchmark.csv
python benchmarks/fmt/plot_results.py build-bench/format_benchmark.csv
```

With a multi-configuration generator, use `bin/Release`. Without `std::format`, the timing suite still runs and skips that method.

`--capacity` requires `std::format` and a C runtime (CRT) that supports exclusive file creation with the `x` flag in `wbx` mode. Pass a new output path in a writable directory. If you omit the path, the program uses `format_capacity.csv` in the working directory. It rejects an existing file and the `--quick` option.

The plotter uses the Python standard library and reads the timing CSV. If `compile_time.csv` is alongside it, the plotter also generates the compile chart. The optional `LumexFmtBenchmarkRun` target runs timing and plotting only. In a checkout that target replaces the timing results under `benchmarks/fmt/results`. A standalone build writes to its build directory.

For an installed package, use CMake 3.18 or later. Replace `<prefix>` with your installation directory and build outside the package. On Windows, add `<prefix>/bin` to `PATH` for shared libraries.

```sh
cmake -S <prefix>/share/benchmarks/fmt -B fmt-build -DLumexLib_DIR=<prefix>/lib/cmake/LumexLib -DCMAKE_BUILD_TYPE=Release
cmake --build fmt-build --parallel --config Release --target LumexFmtBenchmark
fmt-build/bin/LumexFmtBenchmark --capacity fmt-build/format_capacity.csv
```

## Reading the results (MSVC 19.51, x64, Release)

In the recorded C++20 series, the decimal integer took a median of 84.84 ns per call with LumexFormat and 62.65 ns with `std::format`. Padded hexadecimal took 83.03 and 116.15 ns respectively. The relative chart divides each method's median by the LumexFormat median for the same case. Above 1 means LumexFormat took less time. For ten fields the medians were 525.29 and 357.53 ns per call respectively. The timing summaries contain no capacity readings.

## Compile time (GCC 13.2 and Clang 23.1, Linux)

From a checkout, run the syntax-only probes separately. The recorded Linux series used CPU 3, seven repetitions and `-fsyntax-only -O0`.

```sh
python benchmarks/fmt/compile_time.py --cpu 3 --compile-repeats 7 --out-dir build-bench \
       --compiler "gcc=g++" --compiler "clang=clang++ -stdlib=libc++"
```

The script writes `compile_time.csv` and updates the charts when `format_benchmark.csv` is in the same directory. The `include` unit formats one integer. The `use` unit builds text from several values. The LumexFormat and `std::format` variants also call `format_to` with `std::back_inserter`. The stub includes `<string>` and `<iterator>`. The LumexFormat probe includes `LumexFormat.hpp`. All variants use C++20 except the separate C++11 LumexFormat probe. The table shows median wall time in milliseconds.

| | stub | LumexFormat C++11 | LumexFormat C++20 | `std::format` | `std::ostringstream` | `std::snprintf` |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| GCC 13.2, `include` | 192.0 | 292.7 | 550.0 | 425.7 | 257.9 | 194.2 |
| GCC 13.2, `use` | 193.3 | 299.7 | 560.5 | 438.1 | 264.4 | 194.6 |
| Clang 23.1 (libc++), `include` | 215.2 | 404.6 | 606.7 | 512.2 | 351.8 | 215.0 |
| Clang 23.1 (libc++), `use` | 221.5 | 412.3 | 617.6 | 538.7 | 359.3 | 220.6 |

For the C++20 `use` unit, the LumexFormat median exceeded the `std::format` median by 122.4 ms with GCC and 78.9 ms with Clang. The syntax-only measurements exclude code generation and linking. The Linux compiler series and the Windows timing suite used different toolchains. Interpret each series separately.

