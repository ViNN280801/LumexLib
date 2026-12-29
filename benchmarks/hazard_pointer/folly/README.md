# LumexLib and Folly hazard pointers on Linux

This optional comparison uses the two engines in one C++20 executable. It compiles the LumexLib domain from source because the regular library pins that file to C++11. The [ordinary C++17 benchmark](../README.md) and LumexLib builds have no dependency on Folly.

The [WSL2 sample](../results/wsl2/README.md) includes all measured pairs, the generated tables and an explanation of the clock and CPU limits. The guest timer could not resolve the median `retire()` latency of either engine.

## Build and verify

Use a LumexLib source checkout with CMakeRoutines and a separate [Folly checkout](https://github.com/facebook/folly/tree/d8fed0f8e4d1bd3cece5463c25773e70e0cbd43d). The latter must provide the CMake target `folly_synchronization_hazptr`. Folly stays external. Supply its dependencies locally, including fmt, glog and libevent. Use `CMAKE_PREFIX_PATH` for a nonstandard prefix. The comparison disables FetchContent downloads and the fallback OpenSSL build.

The following GCC example uses Bash, CMake, Ninja and Python 3.8 or newer. Start in the LumexLib checkout, set `FOLLY_DIR` to the Folly source root and use an empty build directory. From an installed benchmark directory, configure `folly/` with `-DLUMEX_SOURCE_DIR=<LumexLib checkout>` to supply the domain source.

```sh
bench=benchmarks/hazard_pointer
build=build-hp-folly
flags='-O3 -DNDEBUG -g -fsigned-char -finput-charset=UTF-8 -D_REENTRANT -D_GNU_SOURCE -fopenmp'
export OMP_NUM_THREADS=1
cmake -S "$bench/folly" -B "$build" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++ \
    -DCMAKE_CXX_FLAGS_RELEASE="$flags" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
    -DLUMEX_HAZARD_POINTER_BENCH_FOLLY_DIR="$FOLLY_DIR"
cmake --build "$build" --parallel 2 --target LumexHazardPointerFollyBenchmark
ctest --test-dir "$build" -R '^hazard_pointer\.folly\.' --output-on-failure
exe="$build/bin/LumexHazardPointerFollyBenchmark"
python3 -B "$bench/run_folly.py" --exe "$exe" --quick --out-dir "$build/smoke"
```

The adapter check protects a node while another thread unlinks it, retires it and thousands of other nodes, then forces cleanup. It verifies survival of the protected node, destruction of the others, and eventual destruction after reset. It also checks release by holder destruction, null protection, node layout and percentile ranks. The Python test runs both engines, exercises invalid input and reproduces a smoke report from CSV. Discard smoke timings.

## Measure and replay

Check the compiler, effective optimization, language mode and architecture flags in `compile_commands.json` for the driver, `LumexHazardPointerDomain.cpp`, `Hazptr.cpp` and `HazptrDomain.cpp`. Record the flags common to the engines. Use the same allocator throughout and check the linked libraries and environment for overrides. Set `LUMEX_REVISION` and `FOLLY_REVISION` to the commit IDs of the clean sources used for the build. The example assumes the glibc allocator. Choose an idle CPU set large enough for the readers plus one writer. Linux affinity is inherited by all subprocesses.

```sh
python3 -B "$bench/run_folly.py" --exe "$exe" --out-dir "$build/results" \
    --lumex-revision "$LUMEX_REVISION" --folly-revision "$FOLLY_REVISION" \
    --flags="$flags" --allocator "$(getconf GNU_LIBC_VERSION)" \
    --threads 1,2,3 --writer-hz 50000 --window-ms 200 \
    --samples 200500 --repetitions 10
python3 -B "$bench/run_folly.py" --analyze "$build/results/folly.csv" \
    --out-dir "$build/replay"
```

The runner writes `folly.csv` with the environment and one row per process, and `folly.md` with the paired comparisons. Use `--date YYYY-MM-DD` if the guest calendar needs correction. The two revisions, allocator and flags are supplied by the operator. The executable reports the compiler and language mode. The report preserves all repetitions, including interruptions by the scheduler. Results from a virtual machine describe that guest and its host load.

## Workloads

Each process starts with a fresh domain. The runner puts the two measurements of each pair next to each other, alternates which engine goes first on successive repetitions and rotates the workload order. Numbers use `steady_clock`. The tables summarize paired rates and the spread across repetitions. They use different units and a different timing procedure from the C++17 charts.

Both engines use their default domains, intrusive nodes, thread-local holder caches and ordinary `delete`. Each allocation requests 64 bytes aligned to 64 bytes with the immutable 64-bit payload at offset 32. Folly's adapter calls `clear_executor()` to keep reclamation on the retiring thread. Enabling a Folly thread pool can move part of the measured work to other threads.

- **Read throughput.** Each reader protects the same atomic pointer and accumulates the payload. `protect_reset` reuses a holder and clears its protection after each read. `make_protect_destroy` creates and destroys a holder for every read. The same workers warm up for 50 ms. After a barrier and warm-up cleanup they start the measured window together. Readers check the deadline every 256 operations. The denominator runs until the last worker's final time check. The per-reader time is elapsed time times readers divided by total reads. Individual read latencies are outside this measurement.
- **With a writer.** One extra worker replaces the pointer with an acquire-release exchange and retires the displaced node. It polls the clock and skips missed slots. Compare the observed write rates alongside the read rates, especially in a virtual machine. The cleanup column times the writer's final sweep after all readers stop, outside the read window. The last published node is deleted separately after all workers join.
- **Retirement.** A single producer warms up with 4096 retirements and an explicit cleanup. The `retire` stream times allocation, retirement and inline reclamation in one loop. A separate `retire_latency` process allocates before timing every `retire()` call. Its CSV `elapsed_ns` is the sum of those call times. Each percentile is the nearest-rank sample within a run. Clock overhead remains in these values, with a back-to-back clock median for reference. A threshold crossing can occur only about once per thousand calls, so inspect p99.99 and maxima as well as p99.9.
- **Retention.** Separate instrumented streams use destructor counters. One keeps a holder idle and the other protects the first node throughout the stream. Both count pending node bytes at handoff, on return from `retire()` and just before cleanup. At handoff the count includes the node about to be retired. A scan can release it before return. The counters exclude hazard records, allocator overhead and memory retained by the allocator. The timing workloads omit these counters.

At the referenced Folly revision and in this LumexLib engine the count trigger is the larger of 1000 and twice the record count. Both have a time trigger around two seconds, with different clock sampling. The default sample count spans many scans and ends partway through a batch. The harness leaves both policies intact. Pending work can differ even at equal sample counts.

Every serial process measures the final explicit cleanup separately. In the pinned case the holder clears protection immediately before that timer starts. The retention passes check that all nodes were destroyed. Interpret cleanup time with the pending byte count from the same instrumented pass. It measures the residual batch and excludes the reclamation already paid for during the stream.
