# Reading a lock file payload

[Samples](results/samples.csv) | [Medians](results/summary.md) | [Chart](results/interprocess_comparison.svg)

The [program](bench_interprocess.cpp) compares `interprocess_lock::read_payload` with a binary [ifstream reader](read_stream.hpp) on Windows and POSIX. Each timed call opens the same local file, reads up to 64 KiB into a new string, closes the file, samples the result and destroys it. The file remains unchanged throughout the case. Neither reader acquires a lock.

## Inputs and checks

| Case | File bytes | Expected string bytes | Calls per sample |
| --- | ---: | ---: | ---: |
| `read-64` | 64 | 64 | 1024 |
| `read-capped` | 65537 | 65536 | 256 |

The byte at each zero-based offset is the remainder of that offset divided by 127. The payload includes embedded zero bytes. The reference reads in 4096-byte blocks and stops on EOF or after 16 full blocks. Both paths must return exactly the first 65536 bytes or the entire file when shorter. The program compares each complete result with this prefix before timing. An unsuccessful Lumex result or stream error fails the run. Error codes and exception behavior are outside the comparison.

The timer includes opening by a prebuilt path, any internal path conversion, buffering, string growth and release. Each call contributes the returned length and a byte selected by the iteration index to the checksum. File creation, initial reads and warm-up are outside the samples. Use a local filesystem and expect cached reads. Storage, filesystem and background activity can still influence timings. These results do not measure cold reads, lock acquisition, contention, concurrent writes or communication between processes.

## Interpretation

Workspace is the returned string capacity in bytes for the single input checked per case. It excludes the terminator, string and result objects, scratch blocks, stream buffers, paths, file handles, allocator overhead and operating system cache. The time ratio divides the ifstream median by the Lumex median. Above 1 means Lumex took less time. Runtime uses nanoseconds per call. The separate compile probe measures milliseconds to compile a function that takes the implementation's path type and returns a string. It includes the interprocess umbrella or the stream reader and excludes linking.

## Working directory

The Python runner supplies a fresh temporary directory under the output directory. For direct execution use a private writable working directory on a local filesystem with no concurrent changes. Each case requires exclusive creation of the relative directory `lumex-payload` and then `owner.bin` inside it. A name collision stops the run. The program removes only its own file and empty directory, checks cleanup on success and attempts cleanup on exceptions. An interrupted direct run can leave the directory behind.

## Reproduce

Follow the [paired comparison instructions](../README.md#paired-comparisons) to configure a fresh Release build. From a checkout configured with clang-cl, run the following commands.

```sh
cmake --build build --parallel --config Release --target LumexInterprocessBench
python benchmarks/common/run_benchmark.py interprocess --build-dir build --out-dir run/interprocess --compiler clang-cl
python benchmarks/common/plot_results.py run/interprocess/samples.csv
```

The program requires C++11. Compile probes use C++14 with cl or clang-cl and C++11 with GCC or Clang. Use the compiler configured by CMake. From an installed package, follow the [standalone instructions](../README.md#run-an-installed-pair) for `interprocess` and omit `--compiler`. The optional `LumexInterprocessBenchmarkRun` target also measures runtime only.
