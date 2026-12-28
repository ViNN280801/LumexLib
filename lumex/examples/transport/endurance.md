# Endurance checks on a simulated stream

Use the [matrix](matrix.md) for a fixed set of stream and datagram cases. Use `LumexEndurance` for a time-bounded run with resource monitoring on a byte stream. No hardware, network or recorded payloads are required. The input is synthetic. The polling executor runs on one thread. See [concurrent shutdown](concurrent-shutdown.md) for the two-worker cases.

## Build and smoke test

From the source root with CMake 3.18+, Ninja, a C++11 compiler and the CMakeRoutines submodule available, run the following in a shell or Developer PowerShell.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DLUMEX_BUILD_TESTS=ON -DLUMEX_BUILD_TRANSPORT=ON -DLUMEX_TRANSPORT_WITH_TESTING=ON
cmake --build build --parallel 1 --target LumexTransportTestingCxx11Tests
cmake -E chdir build ctest -V --no-tests=error -R '^transport[.]testing[.]LumexEndurance[.]Smoke[.]cxx11$'
```

The smoke test runs for about 250 ms. The remaining enabled `LumexEndurance` tests check the latency histogram, simulated rising memory use, refusal of an over-budget report line and the watchdog with progress deliberately withheld.

## Longer run

Run the executable directly for the long case. CTest's normal timeout applies to short cases. Start a new process per measurement so earlier tests cannot affect the peak memory reading.

```sh
cmake -E env LUMEX_ENDURANCE_SECONDS=60 LUMEX_ENDURANCE_SEED=3907 LUMEX_ENDURANCE_MEMORY_MIB=1024 LUMEX_ENDURANCE_DISK_KIB=65536 ./build/bin/LumexTransportTestingCxx11Tests --gtest_also_run_disabled_tests --gtest_filter=LumexEndurance.DISABLED_Long
```

On Windows use `./build/bin/LumexTransportTestingCxx11Tests.exe`. With a different generator use the binary from the selected configuration. The four settings above show their defaults. Supply positive decimal integers only. The maximum duration is seven days, the seed fits in 32 bits, and memory and report limits each accept up to 1048576 of the stated units.

Each cycle opens a fresh mock, writes a request and reads a delayed reply with automatic capture enabled. The second reply misses the 8 ms virtual deadline. The test cancels the read, closes the connection, detaches the capture and reopens the same mock. A third poll checks that a response from the previous connection cannot replace the fresh reply. The test retains the executor and virtual clock across cycles. A successful cycle has no pending timers. The seed determines the poll values and simulated reply delays. Machine speed determines how many cycles finish.

## Read the measurements

Expect exit code 0, one cumulative report per second and a final report. Look for `pending_timers=0` and increasing `cycles`. Each cycle completes three polls including the timeout.

- `polls_s` counts completed polls per wall second. `p50_us`, `p95_us` and `p99_us` are upper bounds from power-of-two buckets of wall time from write initiation to read completion or cancellation. The simulated delay advances instantly.
- `cpu_us` is cumulative process CPU time since the baseline. `peak_KiB` is the process high-water mark. `rss_KiB` is resident memory on Linux and working set size on Windows. `rss_KiB_s` is the change per second since the first sample after warm-up (one quarter of the run, capped at five seconds). It is unavailable until two samples exist. Investigate sustained growth across repeated runs.
- Compare `handles` with `initial_handles` and previous rows. Linux counts descriptors through `/proc/self/fd`. Windows uses process handle counters. The monitor needs Linux procfs or Windows PSAPI v2.

The memory check samples after completed cycles about every 25 ms. This is a sampled protection against excessive use, not a hard OS allocation limit. The disk budget counts the bytes of the generated report rows, reserving two bytes per newline. No trace files are written. If redirecting output, allow additional space for test framework messages and one failure diagnostic.

A breached limit fails the test before the next cycle or before writing an oversized row. For example, repeat the long run with `LUMEX_ENDURANCE_DISK_KIB=1` to exercise the report limit. A stalled executor that makes no progress over a complete 10 s watchdog interval terminates the test process with exit code 2 and prints the seed and cycle. Use the same settings to reproduce the polling sequence. Record the OS, compiler and build mode when comparing resource figures.
