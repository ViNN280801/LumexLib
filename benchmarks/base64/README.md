# Padded Base64 encoding

[Program](bench_base64.cpp) | [Boost adapter](boost_encode.hpp) | [Samples](results/samples.csv) | [Medians](results/summary.md) | [Chart](results/base64_comparison.svg)

## Operation and checks

Each call takes a constant byte vector and returns a new `std::string` with the standard alphabet, padding and no line breaks. Lumex uses `encoder::encode`. The Boost adapter composes `transform_width` and `base64_from_binary`, then appends the required `=` characters. Both reserve the final character count before writing. The time includes string construction, sampling the result and destruction.

Before timing, the program checks empty input, `f`, `fo`, `foo` and the two bytes `FB FF` against known outputs. These cover both padding lengths and both nonalphanumeric symbols. It also compares the complete encoded strings for every timed input. Timed calls return a token containing the output length and one character at an index that varies with the iteration.

| Case | Bytes per input | Characters per result | Calls per sample |
| --- | ---: | ---: | ---: |
| `encode-64` | 64 | 88 | 32768 |
| `encode-65536` | 65536 | 87384 | 32 |

Each sample processes 2 MiB. Both sizes leave a single byte in the last group. Calls cycle through four [generated inputs](../common/bytes.hpp) per size. The generator starts from seed 42 and takes the low byte of each `std::mt19937` draw. Generation is outside the timed region.

## Interpret the results

Runtime is the median of elapsed nanoseconds divided by calls per sample. A Boost/Lumex time ratio above 1 means Lumex took less time for that operation. The separate compile rows measure compiling one function that returns the same string type with either implementation. They exclude linking and building the Lumex library.

Workspace bytes are the maximum `std::string::capacity ()` observed across the four outputs per implementation before timing. Each character occupies one byte. This excludes the terminator, the string object itself, the input and allocator overhead. Capacity does not measure allocation count, peak live heap bytes or process memory.

## Reproduce

Follow the [build and measurement instructions](../README.md#paired-comparisons) with module `base64`, target `LumexBase64Bench` and the optional Boost.Archive iterator headers. Use a fresh output directory to preserve the recorded samples. Run from the checkout root with the same compiler and Boost headers as the build.

```text
python benchmarks/common/run_benchmark.py base64 --build-dir build --out-dir run-base64 --compiler clang-cl --boost-include <include>
```

The compile probe `compile_time.cpp` is available only in a source checkout. For an installed package, run `common/run_benchmark.py` from `<prefix>/share/benchmarks` with the same module and directory arguments. Omit `--compiler` and `--boost-include` to measure runtime only.
