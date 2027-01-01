# Looking up sparse enum labels

[Program](bench_reflection.cpp) | [Samples](results/samples.csv) | [Medians](results/summary.md) | [Chart](results/reflection_comparison.svg)

## Operation and checks

`stage-mixed` converts one byte to a scoped enum with a fixed `std::uint8_t` underlying type and obtains a pointer to a string literal. The [generated declaration](generated_stage.hpp) uses `LUMEX_DEFINE_REFLECTED_ENUM`. The [manual declaration](manual_stage.hpp) uses a switch. Both map 0 to `Idle`, 5 to `Busy` and 6 to `Done`. All other codes map to `<Unknown>`.

Before timing, the program checks all 256 codes for a non-null result and compares each complete string with its expected contents. Each sample repeats the sequence 0, 1, 5, 4, 6, 255, 0, 7 over 1048576 lookups, half known and half unknown. The first character distinguishes all four labels and supplies the timed token. A volatile function pointer on each path keeps label lookup separate from that character read.

Runtime is nanoseconds per lookup including the common indexing, indirect calls and token accumulation. Results depend on the repeated input order. The workload excludes iterating over the generated list of values, formatting diagnostics, aggregate reflection and JSON.

## Interpret the results

Input bytes count the one-byte code. Workspace bytes count the returned `char const *`. Both versions borrow static strings without allocating output. The labels, any emitted constant metadata such as `StageValues`, the input array and call machinery are excluded. Pointer size does not measure static data, live heap or process memory.

The compile probe builds a function taking a byte and returning the label pointer. The Lumex declaration also generates companion constants and a function for enumerating the values. The manual version declares only the enum and switch. This difference matters when interpreting compile time. Linking and building dependencies are excluded. A Switch/Lumex median time ratio above 1 means Lumex took less time for that row.

## Reproduce

Follow the [paired comparison instructions](../README.md#paired-comparisons) for `reflection` and build `LumexReflectionBench` in Release mode on Windows or Linux. The runtime target requests C++11. The compile probe uses C++14 with MSVC-style drivers. From the checkout root use a fresh output directory and the compiler used for the build.

```text
python benchmarks/common/run_benchmark.py reflection --build-dir build --out-dir run/reflection --compiler clang-cl
python benchmarks/common/plot_results.py run/reflection/samples.csv
```

For an installed package, use `common/run_benchmark.py` from `<prefix>/share/benchmarks`, specify the standalone build directory and omit `--compiler clang-cl`. The compile probe is available only in the source checkout.
