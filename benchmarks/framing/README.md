# SLIP encoding into a reusable buffer

[Samples](results/samples.csv) | [Medians](results/summary.md) | [Chart](results/framing_comparison.svg)

The [program](bench_framing.cpp) compares `slip_codec::encode` with a [direct byte loop](slip_loop.hpp) on Windows and POSIX. Each call clears its destination, appends an initial `C0`, escapes the payload and appends a final `C0`. Inside the frame, `C0` becomes `DB DC` and `DB` becomes `DB DD`. All bytes here are hexadecimal.

## Inputs and checks

| Case | Payload bytes | Calls per sample |
| --- | ---: | ---: |
| `slip-64` | 64 | 32768 |
| `slip-65536` | 65536 | 32 |

Each case cycles through four [buffers](../common/bytes.hpp) generated from the low byte of successive `std::mt19937` draws, starting at seed 42 for each size. The program sets the first two bytes of each buffer to `C0 DB` to exercise both escapes. The larger case reaches the default payload limit. A separate untimed check passes 65537 bytes and requires `payload_too_large` from Lumex, false from the loop and empty output from both.

Before timing, the program checks both encoders against complete known frames for an empty payload and for `C0 00 DB`. It compares every generated frame byte for byte before each case. A failed encode stops the run. Each timed call contributes the frame length and one byte selected by the iteration index to the checksum.

## Interpretation

Both destinations reserve room for twice the input size plus two bytes before the checks. The timed work includes input selection, clearing the vector and encoding with the existing capacity. Workspace is each output vector's actual capacity in bytes after the checks. It excludes the vector object, inputs, codec state and allocator overhead. The measurement covers only encoding with enough output storage. It excludes decoding, stream transport and allocating the initial buffers.

The time ratio divides the SLIP loop median by the Lumex median. Above 1 means Lumex took less time. Runtime uses nanoseconds per call. The separate compile probe measures milliseconds to compile a function that appends one frame and returns a success flag. It uses the framing umbrella and a local codec or the reference loop header. It excludes linking.

## Reproduce

Follow the [paired comparison instructions](../README.md#paired-comparisons) to configure a fresh Release build. From a checkout configured with clang-cl, run the following commands.

```sh
cmake --build build --parallel --config Release --target LumexFramingBench
python benchmarks/common/run_benchmark.py framing --build-dir build --out-dir run/framing --compiler clang-cl
python benchmarks/common/plot_results.py run/framing/samples.csv
```

The program requires C++11. Compile probes use C++14 with cl or clang-cl and C++11 with GCC or Clang. Use the compiler configured by CMake. From an installed package, follow the [standalone instructions](../README.md#run-an-installed-pair) for `framing` and omit `--compiler`. The optional `LumexFramingBenchmarkRun` target also measures runtime only.
