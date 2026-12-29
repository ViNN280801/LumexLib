# Hazard pointer comparison on WSL2, 2026-12-29

Folly completed more reads per second in every reader configuration. LumexLib completed more allocations and retirements per second in the single-producer stream. Folly had lower medians for p99.9 and p99.99 retirement times across ten runs, while its longest observed call took more time. Both engines reached the same peak number of retained nodes.

The [raw CSV](folly.csv) contains 320 measurements, ten pairs for each of 16 workloads. The [generated tables](folly.md) give medians across runs and quartiles in brackets. See the [workloads and build instructions](../../folly/README.md). **The zero p50 values in the latency table reflect the guest clock's limited precision.**

## Reading a shared pointer

With one reader and no writer, reusing a holder gave a median of 120.45 million reads/s for LumexLib and 2300.33 million for Folly. Creating and destroying a holder on every read gave 110.41 and 637.87 million reads/s respectively. These are tight loops over one shared pointer and a small immutable payload.

The 8.30 ns and 0.43 ns figures for a reused holder are amortized times derived from read counts over windows of about 200 ms. They do not measure the latency of an isolated call. Inspection of the optimized executable confirmed that both loops publish the candidate, reload and compare the source, read the payload at offset 32, clear protection and accumulate the checksum. Both retry on a mismatch.

The LumexLib loop calls `reader_fence` between publication and validation. In this executable the fence uses `lock orq $0,(%rsp)` and `xchg %eax,0x1c(%rdi)`. Folly uses an inline compiler barrier on the Linux reader path and a heavier fence during reclamation. The per-read holder loops also retain acquisition and release, including Folly's thread-local cache access.

### One writer

The writer targeted 50000 replacements/s. The following medians show the load actually delivered. Rates are in thousands of replacements per second.

| Holder | Readers | LumexLib | Folly |
| --- | ---: | ---: | ---: |
| Reused | 1 | 49.87 | 49.80 |
| Reused | 2 | 49.89 | 49.90 |
| Reused | 3 | 45.82 | 46.60 |
| New per read | 1 | 49.90 | 49.92 |
| New per read | 2 | 49.79 | 49.85 |
| New per read | 3 | 46.95 | 47.26 |

The guest exposed 20 logical CPUs. All processes shared affinity `2,4,6,8` and a four-CPU quota of 400000 us per 100000 us period. Across the run, the control group reported throttling in 87 of 625 periods and 2252315 us of aggregate throttled time. That counter cannot identify a specific affected sample. With three readers and a writer, four workers shared the four available logical CPUs and the writer missed more slots. For that case the two engines saw different write loads, both below target.

## Retirement and cleanup

The single-producer stream included allocation and any inline reclamation during `retire()`. Median costs were 56.83 ns per node for LumexLib and 73.35 ns for Folly. The final cleanup was timed separately and took 5.04 and 3.30 us respectively. The Folly adapter cleared the default domain's executor so both engines ran reclamation inline. A Folly configuration with a reclamation thread pool would distribute that work differently.

The separate latency pass timed each call after allocation. Each row below summarizes ten runs of 200500 calls. The mean and percentiles are medians of the respective per-run statistics. The last column is the largest single observation.

| Engine | Mean (ns) | p99.9 (ns) | p99.99 (ns) | Median of maxima (ns) | Largest (ns) |
| --- | ---: | ---: | ---: | ---: | ---: |
| LumexLib | 40.88 | 9120.5 | 9762.5 | 17874.5 | 52984 |
| Folly | 51.52 | 5958.5 | 7058 | 31213 | 371525 |

The p50 was 0 ns in all ten LumexLib runs, eight Folly runs and every back-to-back clock check. Both engines had a p99 of 92 ns in all ten runs. A separate probe in the same guest found 844833 zero intervals in one million consecutive `steady_clock` intervals. The smallest positive step was 91 ns despite the nominal 1 ns resolution. This puts p99 near one clock step and leaves p50 unresolved. The per-call measurements include clock overhead. The stream gives a better estimate of sustained cost. The longest calls can include scheduling delays and the data do not distinguish those delays from inline reclamation.

During the sweep the guest's real-time clock advanced relative to its monotonic clock twice, by about 2.94 s each time. The two clocks recorded 68.136 s and 62.275 s respectively. All benchmark rates and durations use the guest's monotonic `steady_clock`. Their absolute values apply only on that time scale.

## Retained node bytes

Both engines peaked at 64000 bytes at handoff and 63936 bytes after return, corresponding to 1000 and 999 nodes of 64 bytes. The instrumented stream without a protected node ended with 32000 bytes pending. Protecting the first node throughout the run left 44800 bytes pending. Repeated scans carry the protected node forward, changing how many new retirements it takes to reach the next threshold.

For those residual batches, median final cleanup took 6.78 and 9.30 us for LumexLib, and 4.03 and 5.55 us for Folly. The pinned stream released protection just before timing cleanup. Both instrumented streams verified that no nodes remained afterwards. These counts exclude allocator and domain storage. The cleanup measurements include the destructor counters.

## Reproducing the sample

| Component | Configuration |
| --- | --- |
| LumexLib and [driver](../../folly/bench_folly.cpp) | `ae385e3a35dca341faf91c738a190524b17d465f` |
| CMakeRoutines | `aecbe573772a979d9a8ade57d57162e4dca95655` |
| Folly | `d8fed0f8e4d1bd3cece5463c25773e70e0cbd43d` |
| Host CPU and guest | Intel Core i7-12700K, Ubuntu 24.04.5 LTS x86-64, kernel `6.18.40.1-microsoft-standard-WSL2` |
| Toolchain | GCC 13.3.0, C++20, Release, CMake 3.28.3, Ninja 1.11.1 |
| Runtime | glibc 2.39 allocator, libstdc++6 14.2.0, `OMP_NUM_THREADS=1` |
| Dependencies | fmt 9.1.0, glog 0.6.0, gflags 2.2.2, libevent 2.1.12 |

The compiler commands for the driver and both engines used `-std=c++20` and the common Release flags in the CSV header. Folly also supplied its own diagnostic options, logging definitions and `-fcoroutines`. The [runner](../../run_folly.py) used its standard measurement settings. To regenerate the tables from the repository root without building either library, run

```sh
python3 -B benchmarks/hazard_pointer/run_folly.py \
    --analyze benchmarks/hazard_pointer/results/wsl2/folly.csv \
    --out-dir build-hp-folly/replay
```
