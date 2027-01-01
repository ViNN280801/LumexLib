# Formatting a run label

[Program](bench_string.cpp) | [Samples](results/samples.csv) | [Medians](results/summary.md) | [Chart](results/string_comparison.svg)

## Operation and checks

`run-label` builds a fresh `std::string` such as `batch=B-104 vial=12 operator=lab`. Lumex uses `utility::stringify`. The reference inserts the same three literals, batch string and vial number into a fresh `std::ostringstream` and returns `str ()`. Lumex also uses a fresh `std::ostringstream` internally. Both use the classic C++ locale set before validation. Neither path reserves a buffer or reuses a stream.

Before timing, the program checks both complete outputs against literal answers for four ASCII batches and one-, two- and three-digit positive vial numbers. Any mismatch fails the comparison. Each sample cycles through those runs for 32768 calls. The timed loop consumes the length and every byte of each label. The comparison covers successful formatting only. It excludes allocation failures, stream errors, custom insertion operators, number parsing and output to a log.

## Interpret the results

Input bytes count five batch characters and `sizeof (int)` for the vial, excluding the fixed literals and string object. Workspace is the largest returned string capacity observed for each implementation during validation, in bytes excluding the terminator. This can include inline storage. No separate object size, stream buffers, input fixtures or measurement state are added. The figure does not measure allocation counts, peak live bytes or process memory.

Nanoseconds per call include input selection, indirect dispatch, stream and result lifetimes, byte consumption and checksum accumulation. The compile probe builds a function returning one label with either the string umbrella or the standard stream header. It excludes linking. The ratio divides the Stream median by the Lumex median. Above 1 means Lumex took less time.

## Reproduce

Follow the [paired comparison instructions](../README.md#paired-comparisons) for `string` on Windows or Linux. Build `LumexStringBench` in Release mode. The target requests C++11. The compile probe uses C++14 with MSVC-style drivers. From the checkout root, use a fresh output directory and the compiler configured by CMake.

```text
python benchmarks/common/run_benchmark.py string --build-dir build --out-dir run/string --compiler clang-cl
python benchmarks/common/plot_results.py run/string/samples.csv
```

From an installation, run `common/run_benchmark.py` under `<prefix>/share/benchmarks` with the standalone build directory and omit `--compiler clang-cl`. Only a checkout includes the compile probe.
