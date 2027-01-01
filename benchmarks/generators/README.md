# Bounded uniform integer draws

[Program](bench_generators.cpp) | [Samples](results/samples.csv) | [Medians](results/summary.md) | [Chart](results/generators_comparison.svg)

## Operation and checks

Each call produces and checks a batch of 64 integers from an inclusive range. `die` uses 1 through 6 and `percent` uses 0 through 100. Lumex calls `number_generator<int>::operator()` with both endpoints and `DistributionType::UNIFORM`. The reference constructs a fresh `std::uniform_int_distribution<int>` per draw and invokes it on an existing `std::mt19937`. Lumex uses the same engine and distribution types. Both paths consume values as they arrive without allocating an output vector.

Each case constructs two separate engines before timing. Each uses its own `std::random_device` when reported entropy is positive and otherwise uses `std::time (nullptr)`. The Lumex API has no seed parameter. The streams can differ or happen to coincide. Construction requires the platform's random device to be available. If initialization throws, the program fails before collecting that case.

The program checks one complete batch on each path before warm-up. In every batch, including timed batches, it counts the results within bounds and requires all 64 to pass. Each batch writes the sum of its draws to a volatile variable specific to that stream. Only the accepted count supplies the shared measurement token. This validates bounds and count without requiring identical draws, testing a statistical distribution or proving sequence equivalence.

## Interpret the results

Each sample contains 8192 batches, or 524288 draws. Runtime is nanoseconds per **batch**, including range checks, summation and one volatile store. Divide by 64 for the average per checked draw. The engines advance across batches and samples. Timing excludes seeding, vector construction and handling invalid parameters.

Input bytes count one pair of `int` bounds per batch. Workspace bytes are `sizeof (number_generator<int>)` for Lumex and the sum of `sizeof` for the retained random device and engine for StdRandom. The Lumex object also contains its default parameters and distribution selector. The count excludes temporary distributions, batch counters, sums, external resources and any storage outside the objects. It measures neither peak stack use nor live heap or process memory.

The compile probe builds a function drawing one integer from existing state with explicit bounds. It excludes seeding, batch validation and linking. A StdRandom/Lumex median time ratio above 1 means Lumex took less time for that row.

## Reproduce

Follow the [paired comparison instructions](../README.md#paired-comparisons) for `generators` and build `LumexGeneratorsBench` in Release mode on Windows or Linux. The runtime target requests C++11. The compile probe uses C++14 with MSVC-style drivers. From the checkout root use a fresh output directory and the compiler used for the build.

```text
python benchmarks/common/run_benchmark.py generators --build-dir build --out-dir run/generators --compiler clang-cl
python benchmarks/common/plot_results.py run/generators/samples.csv
```

For an installed package, use `common/run_benchmark.py` from `<prefix>/share/benchmarks`, specify the standalone build directory and omit `--compiler clang-cl`. The compile probe is available only in the source checkout.
