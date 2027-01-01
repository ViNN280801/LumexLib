# Benchmarks of LumexLib

Each module's README describes its workloads, reference implementations and recorded results. Paired comparisons share the measurement and plotting code in `common/`. Other suites keep their scripts in the module directory.

For formatting, run `LumexFmtBenchmark --capacity format_capacity.csv` in a writable directory with a fresh output filename. This untimed check compares the sizes and capacities of strings returned by LumexFormat and `std::format`. It requires a C++20 standard library with `std::format`. The `fmt` suite keeps these measurements in `results/format_capacity.csv`, separate from its timing results.

## Paired comparisons

The build, installer and Python scripts read the same list in `common/modules.txt`. It covers Base64, contracts, CRC, environment, exceptions, filesystem, framing, generators, interprocess, math, protocol, reflection, smart pointers, string, temporary, time, Unicode, units and utility. Each comparison requires its Core module. An installation includes only the selected module directories and includes `common/` when at least one paired suite is selected.

`LumexProtocolBench` decodes a six-byte record using a binary layout and explicit byte shifts in separate runs. The summary reports the time per decode and the size of each result including error status and padding. The `protocol` suite keeps its table compilation measurements in `results/compile_time.csv`, separate from the decoder samples.

### Run from a checkout

Use a fresh Release build without sanitizers. The following example needs CMake 3.16 or later, Ninja, Python 3.8 or later and an x64 Visual Studio developer shell with clang-cl. It runs a comparison that needs no third-party reference library.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang-cl -DLUMEX_BUILD_SHARED_LIBS=ON -DLUMEX_BUILD_BENCHMARKS=ON
cmake --build build --parallel --target LumexMathBench
python benchmarks/common/run_benchmark.py math --build-dir build --out-dir run/math --compiler clang-cl
python benchmarks/common/plot_results.py run/math/samples.csv
```

To run another module, substitute its directory name and target. For example, `smart_ptr` builds `LumexSmartPtrBench` and `generators` builds `LumexGeneratorsBench`. With a multi-configuration generator, build with `--config Release`. The runner accepts Release binaries in `bin` or `bin/Release` under the build directory. For interprocess it creates a temporary working directory inside the output directory.

On Linux, set both `-DCMAKE_CXX_COMPILER` and `--compiler` to `g++` or `clang++`. For Clang, add `-DLUMEX_CLANG_STDLIB=DEFAULT` to the CMake configure command so the runtime build and compile probes both use the driver's default standard library. The top-level `AUTO` setting can select libc++ for the runtime build. The runner invokes the compiler directly with its own flags and does not inherit CMake's standard library selection.

Use a fresh build tree for each compiler. The optional probe compiler must match the one CMake configured. Give each module and environment a separate output directory. The runner writes `samples.csv`, `summary.md` and `<module>_comparison.svg`. The last command regenerates the table and chart from the CSV.

### References that require Boost or Windows

The recorded Base64, CRC and Unicode runs used LumexLib sources at `a0356e1e88` and the benchmark code stored alongside these results. Each run was pinned to one logical CPU of an Intel Core i7-12700K on Windows 10.0.19044 AMD64. The x64 toolchain used clang-cl 23.1.7 and MSVC STL 202604, with Boost 1.88.0 for Base64 and CRC. The runtime benchmarks used a shared Release build with `/O2 /Zi /MD` and LTO disabled. The separate compile probes used `/std:c++14 /O2 /MD /DNDEBUG` without `/Zi` or a link step.

Replace `<include>` with the directory containing `boost/`. For CRC use `crc` and `LumexCrcBench`. For Unicode use `unicode` and `LumexUnicodeBench` on Windows and omit both Boost arguments. A missing reference header or unsupported platform skips that comparison.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang-cl -DLUMEX_BUILD_SHARED_LIBS=ON -DLUMEX_BUILD_BENCHMARKS=ON -DLUMEX_BENCH_BOOST_INCLUDE_DIR=<include>
cmake --build build --parallel --target LumexBase64Bench
python benchmarks/common/run_benchmark.py base64 --build-dir build --out-dir run --compiler clang-cl --boost-include <include>
python benchmarks/common/plot_results.py run/samples.csv
```

### Windows build for 15 Core comparisons

The build covered contracts, environment, exceptions, filesystem, framing, generators, interprocess, math, reflection, smart pointers, string, temporary, time, units and utility. It used LumexLib at `f509a52b9c` with the comparison sources and shared scripts shipped alongside these guides. To reproduce a case, use the checkout containing its samples. The earlier Base64, CRC and Unicode results used a different compiler version and source revision.

The host ran Windows 10.0.19044 x64 on an Intel Core i7-12700K with 20 logical processors. CMake 4.2.1 and Ninja built shared libraries in Release mode with clang-cl 21.1.7, MSVC toolset 14.51.36231, MSVC STL 202604 and Windows SDK 10.0.28000.0. The programs used the compiler's default C++14 mode with `/O2 /Zi /MD /WX /DNDEBUG`. The separate compile probes used the same clang-cl with `/std:c++14 /O2 /MD /DNDEBUG` and omitted `/Zi` and `/WX`.

To match the build, add `-DLUMEX_OPTIMIZATION_LEVEL=Portable -DLUMEX_ENABLE_LTO=OFF -DLUMEX_WERROR=ON -DLUMEX_CONTRACTS_SEMANTIC=ENFORCE` to the checkout configuration above. The original build also enabled tests, examples and installation, disabled documentation and supplied Boost 1.88.0 for the separate Base64 and CRC targets. These 15 comparisons need no Boost argument. Build the chosen target, then run its guide's command with `--compiler clang-cl`.

Each recorded run used logical processor 0 for the benchmark and the compiler probes. The host had at least 95% idle CPU capacity for four consecutive one-second readings before launch. A load spike above 10% during a sampled interval, including the benchmark, invalidated the entire run. Each module's CSV comes from one complete run. The Python runner leaves affinity and background load control to the caller.

Use the samples to check the spread of timings within each case. Small median differences can fall within that variation. Platform-specific cases can use different inputs or system calls, and the byte count can describe a handle, a result object or buffer capacity. Check the module guide before applying a result to another workload.

### Read the results

Record the CPU, operating system, affinity, compiler, standard library, build flags, dependencies, source revision and commands alongside any published samples. Keep runs from different environments separate.

Each program checks complete outputs before timing. It warms up both implementations once per case, then runs eight pairs, alternating which implementation goes first. Each sample measures one batch with a steady clock. An indirect call through a volatile function pointer and a rolling checksum of the returned tokens are included in both times. The runner reports the median elapsed nanoseconds per call. The ratio divides the reference median by the Lumex median. Above 1 means Lumex took less time. Each pair in the chart uses its own scale.

Workspace is a separate byte count with a definition specific to each operation. Base64 reports the largest returned string capacity across the inputs, excluding the terminator. Unicode counts the capacity plus a terminator in the output encoding. CRC reports the mutable state described in its guide. These counts do not measure live heap allocations or process memory. Compare only the two implementations of the same case.

With `--compiler`, the runner also times separate builds of `compile_time.cpp` from a checkout. It reuses the two implementation names reported by the program. The `Lumex` build defines `LUMEX_BENCH_LIBRARY`. The build with the reference label leaves it undefined. Each invocation compiles to an object file with no link step. The MSVC-style command uses `/std:c++14 /O2 /MD` and the GCC-style command uses `-std=c++11 -O3`. Both define `NDEBUG`. One warm-up pair precedes six measured pairs in alternating order. The median includes compiler startup, header processing, code generation and writing the object file, in milliseconds per build. Omit `--compiler` to measure runtime only.

### Run an installed pair

Use CMake 3.18 or later for standalone builds against the installed package. Its configuration creates aliases such as `lumex::math` for non-global imported targets, a feature added in CMake 3.18.

From `<prefix>/share/benchmarks`, use the module's own CMake project. On Windows, add `<prefix>/bin` to `PATH` for shared libraries. Replace `<prefix>` with your installation directory and use a writable build and output directory outside the package.

```sh
cmake -S math -B <build> -DLumexLib_DIR=<prefix>/lib/cmake/LumexLib -DCMAKE_BUILD_TYPE=Release
cmake --build <build> --parallel --config Release --target LumexMathBench
python common/run_benchmark.py math --build-dir <build> --out-dir <output>
```

If CMake finds Python 3.8 or later, building `LumexMathBenchmarkRun` also runs the runtime comparison and writes to `<build>/math_benchmark`. The same naming convention applies to the other pairs.

## In the installed package

The package carries benchmark sources. The following layout shows a suite with its own scripts.

```text
<prefix>/share/benchmarks/
    <module>/CMakeLists.txt   a project of its own
    <module>/bench_*.cpp      the programs (and the headers they share)
    <module>/README.md        the method and the recorded results
    <module>/plot_results.py  the Markdown tables and charts from a CSV
    <module>/run_benchmark.py the runs of one or more build trees (standard library only)
    <module>/results/         what the maintainers recorded
```

A directory is there when its module was built (`transport` also needs the
dialogue engine and the testing doubles). Each one builds against the installed
package:

```sh
cmake -S <prefix>/share/benchmarks/span -B build -DLumexLib_DIR=<prefix>/lib/cmake/LumexLib
cmake --build build
python3 <prefix>/share/benchmarks/span/run_benchmark.py --build-dir this=build
```

`LumexLib_DIR` is the directory with `LumexLibConfig.cmake`. A directory
configures as a Release build unless `CMAKE_BUILD_TYPE` says otherwise. The
programs are in `build/bin`, which is where `run_benchmark.py` looks for them;
the targets named `Lumex<Module>BenchmarkRun` run a directory's own sweep and
write the results into the build tree, never into the installed sources.

What a consumer brings, and what the benchmarks leave out when it is missing:

- Boost headers (`-DLUMEX_BENCH_BOOST_INCLUDE_DIR=<dir>` or `find_package
  (Boost)`): the comparison with the Boost class of the module. The variants
  that need it are skipped, with a message, without it.
- The `fmt` benchmark requires C++20. Other suites can skip individual C++20
  or C++23 variants when the compiler lacks support.
- `hazard_pointer`: `-DLUMEX_HAZARD_POINTER_BENCH_LIBCDS_DIR` and
  `-DLUMEX_HAZARD_POINTER_BENCH_LLVM_DIR` add the series of two other
  implementations. The C++20 comparison with Folly builds separately from the
  two source checkouts. When this module is present, see
  `hazard_pointer/folly/README.md`.

The installed `fmt` and `protocol` suites include the recorded compile times.
To collect new compile measurements, use a checkout. It contains the
`compile_time.cpp` probes, `compile_time.py` scripts and protocol table
headers. Omit `--compiler` from installed paired runs and `--compile-time`
from suites that offer that option.

On Windows the programs load the shared libraries of the package: put its `bin`
directory on `PATH` when running them.
