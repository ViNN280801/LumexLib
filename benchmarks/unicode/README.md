# UTF-8 and UTF-16 string conversions on Windows

[Program](bench_unicode.cpp) | [Win32 adapter](win32.hpp) | [Samples](results/samples.csv) | [Medians](results/summary.md) | [Chart](results/unicode_comparison.svg)

## Operation and checks

Each call converts a complete string with an explicit length. Lumex uses `convert::to_wide` or `convert::to_utf8`. The Win32 adapter uses `MultiByteToWideChar` or `WideCharToMultiByte` with `CP_UTF8` and zero flags. Both implementations count the output units, resize a fresh result string and fill it. The time includes construction, sampling one output unit and destruction.

The program compares each complete result with a separately specified expected string before timing. Timed calls return a token containing the length and one unit selected by the iteration number. All inputs are well formed because the converters handle malformed input differently. These timings exclude standalone validation.

| Input | UTF-8 bytes | UTF-16 bytes | Calls per sample in each direction |
| --- | ---: | ---: | ---: |
| Short mixed | 16 | 22 | 100000 |
| ASCII | 4096 | 8192 | 1024 |
| Mixed | 4096 | 5632 | 1024 |

The short string contains A, an embedded zero, U+00E9, U+20AC, U+1F600 and `/1234`. Its UTF-16 spelling uses a surrogate pair for U+1F600. The larger strings repeat either `log/42/item=1024` or the short mixed string 256 times. In each direction, `input_bytes` counts the source bytes and excludes the terminator.

## Interpret the results

The Win32/Lumex ratio divides the two medians for the same conversion. A ratio above 1 means Lumex took less time. In this run Lumex had lower medians in both directions for mixed text. For the long ASCII input, Lumex had a lower median converting to UTF-16 and Win32 had a lower median converting to UTF-8.

Workspace is the returned string's capacity plus one terminator, multiplied by the size of an output unit. The count includes inline storage when used and excludes allocator overhead. It describes neither live allocations nor process memory. The separate compile probe builds two functions with the same signatures using either the Lumex umbrella or the Win32 adapter.

## Reproduce

Follow the [build and measurement instructions](../README.md#paired-comparisons) on Windows with module `unicode` and target `LumexUnicodeBench`. Omit the Boost options. Run from the checkout root with the compiler used to configure the build and a fresh output directory.

```text
python benchmarks/common/run_benchmark.py unicode --build-dir build --out-dir run-unicode --compiler clang-cl
```

The compile probe `compile_time.cpp` is available only in a source checkout. For an installed package, run `common/run_benchmark.py` from `<prefix>/share/benchmarks` with the same module and directory arguments. Omit `--compiler` to measure runtime only.
