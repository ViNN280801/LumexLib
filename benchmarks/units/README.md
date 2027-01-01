# Converting milligrams to grams

[Program](bench_units.cpp) | [Samples](results/samples.csv) | [Medians](results/summary.md) | [Chart](results/units_comparison.svg)

## Operation and checks

`mg-to-g` compares `units::convert` with division by `1000.0` for a fixed pair of units. Both paths take a `double` in milligrams. Lumex requests a conversion from gram with prefix `milli` to gram with prefix `none` and reads the successful result. Each call includes the library's converter construction and application, subject to compiler optimization. The reference knows the scale in advance.

The eight inputs are positive, finite multiples of 125 milligrams. All input and output values are exactly representable as IEEE 754 binary64. Before timing, the program requires a successful Lumex result and checks both outputs for exact equality with the expected grams for each input. Each sample cycles through the inputs for 16384 calls. Both timed paths check the range from 0.125 to 123.75 grams and pass the integer number of eighths of a gram to the checksum. This encoding distinguishes every result in the sample.

## Interpret the results

The reference has no error channel or unit catalog. This comparison excludes invalid pairs, nonfinite inputs, affine conversions, parsing, inexact results and reuse of a prebuilt converter. It cannot predict the cost of applying one converter to a series.

Input bytes count one `double`. Workspace counts the returned `result_t<double, conversion_error>` on the Lumex side and a plain `double` on the reference side. Both return by value without a dynamic result buffer. The figures exclude catalog tables, input arrays, converter temporaries, intermediate arithmetic and the measurement loop. They do not describe peak storage or process memory.

Nanoseconds per call include input selection, indirect dispatch, result extraction, the range check, encoding and checksum accumulation. These costs matter particularly for a single division. The compile probe builds one function returning grams as a `double`. Only the Lumex branch needs a header. Linking is excluded. The time ratio is the median for `Divide` divided by the Lumex median. Above 1 means Lumex took less time.

## Reproduce

Follow the [paired comparison instructions](../README.md#paired-comparisons) for `units` on Windows or Linux. Build `LumexUnitsBench` in Release mode. The target requests C++11. The compile probe uses C++14 with MSVC-style drivers. From the checkout root, use a fresh output directory and the compiler configured by CMake.

```text
python benchmarks/common/run_benchmark.py units --build-dir build --out-dir run/units --compiler clang-cl
python benchmarks/common/plot_results.py run/units/samples.csv
```

From an installation, run `common/run_benchmark.py` under `<prefix>/share/benchmarks` with the standalone build directory and omit `--compiler clang-cl`. Only a checkout includes the compile probe.
