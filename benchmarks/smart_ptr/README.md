# Promoting a weak pointer

[Samples](results/samples.csv) | [Medians](results/summary.md) | [Chart](results/smart_ptr_comparison.svg)

The [program](bench_smart_ptr.cpp) compares `lumex::core::smart_ptr::weak_ptr<int>::lock` with `std::weak_ptr<int>::lock` in one thread on Windows or POSIX. Each implementation starts with its own `make_shared<int> (42)` and a weak pointer to that owner. Allocation and creation of the weak pointers happen before timing.

## Cases and checks

| Case | State at entry | Timed operation | Calls per sample |
| --- | --- | --- | ---: |
| `lock-live` | One original owner | Acquire a second owner, read 42 and release the temporary owner | 1048576 |
| `lock-expired` | Last owner reset, weak pointer retained | Try to acquire an owner and check for an empty result | 1048576 |

Before the live case, the program verifies that promotion returns the original address and value, shares ownership and raises the strong count to two. It checks that the count returns to one after temporary owners leave scope. After resetting both original owners, it requires expired observers, zero strong counts and empty results. An expired observer retains the control block, unlike a default-constructed weak pointer.

The timed function returns the integer value on success and zero on failure. The fixed nonzero value distinguishes the two outcomes. Both medians include the indirect call and checksum overhead, which can be a substantial part of a short failed promotion. No other thread competes for ownership. The results exclude atomic handle loads, object construction, final destruction and ownership transfer between threads.

## Interpretation

The input byte field is zero because each call uses an existing handle without a separate byte buffer. Workspace is `sizeof` one weak pointer on the selected ABI. It excludes the original and temporary shared pointers, the control block, the managed integer and allocator overhead. The handle size alone cannot determine the cost of retaining an expired control block.

The time ratio divides the standard library median by the Lumex median. Above 1 means Lumex took less time. Runtime uses nanoseconds per call. The separate compile probe measures milliseconds to compile one function that locks a weak pointer and returns the observed integer or zero. It includes the smart pointer umbrella or `<memory>` and excludes linking.

## Reproduce

Follow the [paired comparison instructions](../README.md#paired-comparisons) to configure a fresh Release build. From a checkout configured with clang-cl, run the following commands.

```sh
cmake --build build --parallel --config Release --target LumexSmartPtrBench
python benchmarks/common/run_benchmark.py smart_ptr --build-dir build --out-dir run/smart_ptr --compiler clang-cl
python benchmarks/common/plot_results.py run/smart_ptr/samples.csv
```

The program requires C++11. Compile probes use C++14 with cl or clang-cl and C++11 with GCC or Clang. Use the compiler configured by CMake. From an installed package, follow the [standalone instructions](../README.md#run-an-installed-pair) for `smart_ptr` and omit `--compiler`. The optional `LumexSmartPtrBenchmarkRun` target also measures runtime only.
