# Successful calls across an exception boundary

[Program](bench_exceptions.cpp) | [Samples](results/samples.csv) | [Medians](results/summary.md) | [Chart](results/exceptions_comparison.svg)

## Operation and checks

`lookup-ok` passes a 32-bit unsigned index to a potentially throwing function through `Wrapper::exception_wrapper` or a [local try block](try_call.hpp). A volatile function pointer keeps the call indirect on both paths. The function returns the index plus one for indices 0 through 255. A larger index would throw. Every timed input is valid.

Before timing, both paths must return the expected nonzero result for every valid index. Each sample cycles through all 256 indices in order for 1048576 calls, consuming the complete return value from each call. The runtime unit is nanoseconds per successful lookup, including the indirect call and the measurement loop.

Both paths take the same two prepared message strings. With the default reporter, a standard exception produces the first message and its reason on standard error. Other exceptions produce the second message. Both return zero on failure. The reference uses ordinary stream insertion. It has no configurable reporter. This comparison excludes throwing, formatting diagnostics and writing output. No stack trace, crash handler or global reporter setup is needed.

## Interpret the results

Input bytes count the index. Workspace bytes are the sum of `sizeof` for the two shared `std::string` objects on each path. They describe the same objects, counted once per implementation. The count excludes any external string storage, the function pointer, stack frames and exception machinery. The successful lookup requests no result allocation. These figures do not measure live heap or process memory.

The compile probe builds one function accepting the messages, a function pointer and an index. It excludes linking and the initial build of the exceptions library. A TryCatch/Lumex median time ratio above 1 means Lumex took less time for that row. The results cannot predict the cost of throwing a typed exception or resolving symbols.

## Reproduce

Follow the [paired comparison instructions](../README.md#paired-comparisons) for `exceptions` and build `LumexExceptionsBench` in Release mode on Windows or Linux. The runtime target requests C++11. The compile probe uses C++14 with MSVC-style drivers. From the checkout root use a fresh output directory and the compiler used for the build.

```text
python benchmarks/common/run_benchmark.py exceptions --build-dir build --out-dir run/exceptions --compiler clang-cl
python benchmarks/common/plot_results.py run/exceptions/samples.csv
```

For an installed package, use `common/run_benchmark.py` from `<prefix>/share/benchmarks`, specify the standalone build directory and omit `--compiler clang-cl`. The compile probe is available only in the source checkout.
