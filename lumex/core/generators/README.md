# LumexGenerators for random samples {#lumex_generators}

Use [LumexGenerators](LumexGenerators) to draw individual values or fill a vector with samples. A generator keeps its engine between calls. Use `operator()` to reuse its configured parameters and pass the parameters explicitly for a batch.

## Pick five positions in a row

The positions run from 1 through 12. A position can occur more than once. The program checks the range of one draw and the size and contents of a batch. It succeeds regardless of which positions were picked.

```cpp
#include <vector>

#include "lumex/core/generators/LumexGenerators"

int
main ()
{
  using lumex::core::generators::number_generator::number_generator;

  number_generator<int> position (1, 12);
  int const first = position ();
  if (first < 1 || first > 12)
    return 1;

  std::vector<int> const picks = position.get_sequence (5, 1, 12);
  if (picks.size () != 5)
    return 1;
  for (int value : picks)
    if (value < 1 || value > 12)
      return 1;
  return 0;
}
```

[The plate example](https://github.com/ViNN280801/LumexLib/blob/34d4a50676ddf2e7ed6bdc255832b564fbb107c4/lumex/examples/generators/example_generators_workflow.cpp) combines row and column samples. [The distribution example](https://github.com/ViNN280801/LumexLib/blob/34d4a50676ddf2e7ed6bdc255832b564fbb107c4/lumex/examples/generators/example_generators.cpp) changes bounds and draws normal noise. In its first pair of draws, `d6 ()` uses 1 through 6 and `d6.get_number ()` uses the integer defaults of 0 through 100. To roll the same die twice, call `d6 ()` twice.

## Build and choose the call

Link the header-only target with `target_link_libraries(app PRIVATE lumex::number_generator)`. For an installed package, call `find_package(LumexLib REQUIRED)` first. In a selective source build enable `LUMEX_BUILD_CORE` and `LUMEX_BUILD_GENERATORS`. The API works from C++11 on Windows and Linux.

| Call on `g` | Parameters | Distribution |
| --- | --- | --- |
| `g ()` | Stored pair | Stored |
| `g (a, b)` | Supplied pair | Stored |
| `g (a, b, kind)` | Supplied pair | Supplied |
| `g.get_number (a, b, kind)` or `g.get_sequence (count, a, b, kind)` | Supplied pair, defaulting to 0 and 100 for integers or 0 and 1 for floating point | Defaults to `UNIFORM` |

One-off arguments leave the stored settings unchanged. The constructor swaps reversed endpoints only for `UNIFORM`. The `set_bounds` setter always sorts its two arguments, even for a mean and standard deviation. Use the three-argument call for ordered parameters with distinct roles. The single-bound setters and explicit draw arguments do no sorting. Changing the distribution with `set_distribution` keeps both stored numbers.

## Check distribution parameters

`DistributionType` lives in `lumex::core::generators::number_generator`. Choose `int` or `long long` for uniform integer draws and `double` for fractional parameters. Both inputs have type `T`, so an integer generator loses a fractional probability before sampling.

| Kind | Meaning of `a` and `b` |
| --- | --- |
| `UNIFORM` | Lower and upper endpoints, in order. Integers include both endpoints. The real distribution targets `[a, b)`. |
| `NORMAL` | Mean and positive standard deviation for floating point. |
| `EXPONENTIAL` | Rate for floating point. The implementation substitutes 1 when the rate fails `a > 0` and ignores `b`. |
| `GAMMA` | Positive shape and positive scale for floating point. |
| `BERNOULLI` | Probability in `[0, 1]`. The result is zero or one. |
| `BINOMIAL` | Probability in `[0, 1]` and a nonnegative trial count representable as `int`. |
| `GEOMETRIC` | Probability strictly between zero and one. |
| `POISSON` | Positive mean. |

With integral `T`, `NORMAL` and `GAMMA` fall back to uniform integers from `a` to `b`, and `EXPONENTIAL` to uniform integers from 0 to `a`. These ranges must also be ordered. Binomial, geometric and Poisson draws use `int` internally and convert the result to `T`. Validate parameters before drawing. Invalid distribution parameters can violate the underlying standard library's preconditions.

`get_sequence (0)` returns an empty vector. For a positive count, an exception while reserving space or generating values discards any partial result, writes a diagnostic to `std::cerr` and returns an empty vector. Check the returned size. The engine may already have advanced. Construction and single draws have no such catch, and a stream configured to throw can also interrupt error reporting.

## Comparison with existing solutions

The [uniform draw benchmark](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/generators/README.md) calls `g (low, high, DistributionType::UNIFORM)` on a `number_generator<int>` or uses `<random>` directly. Each path creates a fresh `std::uniform_int_distribution<int>` for each draw and advances its own `std::mt19937`. Engines are seeded before timing. The benchmark checks the count and bounds for each stream independently. It permits different sequences and makes no statistical quality comparison.

**Windows x64, clang-cl 21.1.7, Release.** Each time is the median over eight samples of 8192 batches. One batch includes 64 draws, range checks, summation and a volatile store. The sample ranges overlapped for both cases.

| Inclusive range | Lumex (ns per 64 draws) | StdRandom (ns per 64 draws) |
| --- | ---: | ---: |
| 1 through 6 | 154.30 | 158.25 |
| 0 through 100 | 154.01 | 157.94 |

The two `int` bounds occupy 8 input bytes per batch. The Lumex object occupies 5012 bytes including default parameters and the distribution selector. The separate `std::random_device` and engine total 5001 bytes by `sizeof`. These counts exclude temporary distributions, counters, sums and external resources. They give no measure of peak stack use, live allocations or process memory. Neither path creates a vector.

Compiling a consumer that draws one integer from existing state took a median of 339.48 ms with `LumexGenerators` and 313.69 ms with `<random>`. The six measured object builds per version used the same compiler with `/std:c++14 /O2 /MD`, excluding linking.

The [raw samples](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/generators/results/samples.csv) record each measurement. The [summary](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/generators/results/summary.md) divides the reference median by the Lumex median. A ratio above 1 means Lumex took less time.

![Checked batches of 64 uniform draws and consumer compile times](../../../benchmarks/generators/results/generators_comparison.svg)

## Strengths and weaknesses

- Use a retained standard distribution when you want to reuse its state. Lumex constructs a distribution per draw, so a normal distribution cannot reuse a cached second sample across calls.
- One object holds the parameters, a `std::random_device` and the engine. Reuse it across draws. `get_sequence` additionally reserves room for `count` elements. Drawing one value at a time avoids that output buffer.
- Construction seeds from `std::random_device` when it reports positive entropy and otherwise from `std::time (nullptr)`. Generators initialized at the same time can repeat a sequence. Use an explicitly seeded engine for reproducible tests.
- The generator is neither copyable nor movable. Even a `const` draw changes engine state. Give each worker its own generator or serialize access.

See the [generator tests](https://github.com/ViNN280801/LumexLib/tree/34d4a50676ddf2e7ed6bdc255832b564fbb107c4/lumex/tests/core/generators) for distribution and bounds cases.
