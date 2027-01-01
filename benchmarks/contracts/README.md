# Checking an index with a passing contract

[Program](bench_contracts.cpp) | [Samples](results/samples.csv) | [Medians](results/summary.md) | [Chart](results/contracts_comparison.svg)

## Operation and checks

`enforce` checks that an unsigned 32-bit index is below 4096 and returns the index unchanged. Lumex uses `LUMEX_CONTRACT_ASSERT_ENFORCE`, which evaluates the predicate even with `NDEBUG` or a different default contract semantic. The reference calls `std::abort ()` if the index is at least 4096.

Before timing, the program checks the range of all eight inputs, including 0 and 4095, and verifies both returned values against each input. Each sample cycles through the same indices for 1048576 calls. The loop consumes the full index. Every predicate passes. On a violation Lumex invokes its handler before aborting, while the guard aborts directly. The comparison excludes violations, throwing predicates, diagnostics and changes to the handler.

## Interpret the results

Input and workspace each describe one `std::uint32_t`. Workspace counts the checked value once on each side. Neither passing check allocates storage dynamically. The figures exclude the input array, source information, shared handler state and measurement loop. They do not describe stack usage or process memory.

Nanoseconds per call include input selection, indirect dispatch and checksum accumulation. These costs can dominate a predictable range check. The compile probe builds a function that checks and returns one index. It excludes linking and building the handler library. The ratio divides the Guard median by the Lumex median. Above 1 means Lumex took less time.

## Reproduce

Follow the [paired comparison instructions](../README.md#paired-comparisons) for `contracts` on Windows or Linux. Build `LumexContractsBench` in Release mode. The target requests C++11. The compile probe uses C++14 with MSVC-style drivers. From the checkout root, use a fresh output directory and the compiler configured by CMake.

```text
python benchmarks/common/run_benchmark.py contracts --build-dir build --out-dir run/contracts --compiler clang-cl
python benchmarks/common/plot_results.py run/contracts/samples.csv
```

From an installation, run `common/run_benchmark.py` under `<prefix>/share/benchmarks` with the standalone build directory and omit `--compiler clang-cl`. Only a checkout includes the compile probe.
