# Benchmarks of LumexLib

Each module has its own sources, instructions and recorded results. Base64, CRC and Unicode share the measurement and plotting code in `common/`. Other suites keep their scripts in the module directory.

## Paired comparisons

The recorded Base64, CRC and Unicode runs used LumexLib sources at `a0356e1e88` and the benchmark code stored alongside these results. Each run was pinned to one logical CPU of an Intel Core i7-12700K on Windows 10.0.19044 AMD64. The x64 toolchain used clang-cl 23.1.7 and MSVC STL 202604, with Boost 1.88.0 for Base64 and CRC. The runtime benchmarks used a shared Release build with `/O2 /Zi /MD` and LTO disabled. The separate compile probes used `/std:c++14 /O2 /MD /DNDEBUG` without `/Zi` or a link step.

Use a Release build without sanitizers. The following commands run the Base64 comparison from a checkout in an x64 Visual Studio developer shell. Replace `<include>` with the directory containing `boost/`. For CRC use `crc` and `LumexCrcBench`. For Unicode use `unicode` and `LumexUnicodeBench` on Windows and omit both Boost arguments. A missing reference header or unsupported platform skips that comparison. To switch compilers, use a fresh build directory and change both compiler arguments.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang-cl -DLUMEX_BUILD_SHARED_LIBS=ON -DLUMEX_BUILD_BENCHMARKS=ON -DLUMEX_BENCH_BOOST_INCLUDE_DIR=<include>
cmake --build build --target LumexBase64Bench
python benchmarks/common/run_benchmark.py base64 --build-dir build --out-dir run --compiler clang-cl --boost-include <include>
python benchmarks/common/plot_results.py run/samples.csv
```

Use Python 3.8 or later. The runner writes `samples.csv`, `summary.md` and `<module>_comparison.svg` in the output directory. The last command regenerates the table and chart without running the comparison. Use a separate directory for each environment. Record the CPU, toolchain, standard library, dependency versions, revision and commands alongside any published results.

Each program checks complete outputs before timing. It warms up both implementations once per case, then runs eight pairs, alternating which implementation goes first. Each sample measures one batch with a steady clock. An indirect call through a volatile function pointer and a rolling checksum of the returned tokens are included in both times. The runner reports the median elapsed nanoseconds per call. The ratio divides the reference median by the Lumex median. Above 1 means Lumex took less time. Each pair in the chart uses its own scale.

Workspace is a separate byte count with a definition specific to each operation. Base64 reports the largest returned string capacity across the inputs, excluding the terminator. Unicode counts the capacity plus a terminator in the output encoding. CRC reports the mutable state described in its guide. These counts do not measure live heap allocations or process memory. Compare only the two implementations of the same case.

With `--compiler`, the runner also times separate builds of `compile_time.cpp` from a checkout. One variant defines `LUMEX_BENCH_LIBRARY` and the other uses the reference implementation. Each invocation compiles to an object file with no link step. The MSVC-style command uses `/std:c++14 /O2 /MD` and the GCC-style command uses `-std=c++11 -O3`. Both define `NDEBUG`. One warm-up pair precedes six measured pairs in alternating order. The median includes compiler startup, header processing, code generation and writing the object file, in milliseconds per build. Omit `--compiler` to measure runtime only.

For an installed comparison, configure its directory as shown below, then run the script under `<prefix>/share/benchmarks/common/` without `--compiler`. The CMake targets `LumexBase64BenchmarkRun`, `LumexCrcBenchmarkRun` and `LumexUnicodeBenchmarkRun` also run the runtime comparison when Python is available.

## In the installed package

The package carries the **sources** of the benchmarks, not their binaries:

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
- A compiler with C++20 or C++23: the variants of those standards are skipped,
  with a message, on a compiler that lacks them (GCC 8.3 has no C++23).
- `hazard_pointer`: `-DLUMEX_HAZARD_POINTER_BENCH_LIBCDS_DIR` and
  `-DLUMEX_HAZARD_POINTER_BENCH_LLVM_DIR` add the series of two other
  implementations. The [C++20 comparison with Folly](hazard_pointer/folly/README.md) builds separately from the two source checkouts.

The compile time scripts (`compile_time.cpp`, `compile_time.py`) compile with
`-I<checkout>` and, for the protocol, read the tests of the checkout, so they
are not installed; `run_benchmark.py --compile-time` needs a checkout of the
sources, and `protocol` (which has no program, only that script) is installed as
its README and its recorded results.

On Windows the programs load the shared libraries of the package: put its `bin`
directory on `PATH` when running them.
