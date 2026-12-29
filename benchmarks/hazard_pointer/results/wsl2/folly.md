# Hazard pointers in C++20

Measured 2026-12-29 on 12th Gen Intel(R) Core(TM) i7-12700K, Ubuntu 24.04.5 LTS, kernel `6.18.40.1-microsoft-standard-WSL2`, CPU affinity `2,4,6,8`. Load averages went from 0.60 0.44 0.19 to 1.70 0.80 0.33.

LumexLib `ae385e3a35dca341faf91c738a190524b17d465f`, Folly `d8fed0f8e4d1bd3cece5463c25773e70e0cbd43d`. GNU-13.3.0, Release, `-O3 -DNDEBUG -g -fsigned-char -finput-charset=UTF-8 -D_REENTRANT -D_GNU_SOURCE -fopenmp`, allocator glibc 2.39, `OMP_NUM_THREADS=1`.

Both engines reclaim inline. The Folly adapter calls `clear_executor()` on the default domain. A thread-pool configuration can shift work away from the writer.

10 paired runs. Read windows target 200 ms after 50 ms of warm-up. Each serial run used 200500 retirements after 4096 warm-up retirements. Tables give medians across runs with quartiles in brackets. Peak columns give maxima across runs.

## Reads

Times are wall time multiplied by the reader count and divided by completed reads. Throughput covers all readers. The last column compares paired read rates. Compare actual write rates too. Missed writer slots are skipped.

| Holder | Readers | Target writes/s | Engine | ns/read per reader | M reads/s | Actual k writes/s | Cleanup (us) | LumexLib / Folly |
| --- | ---: | ---: | --- | ---: | ---: | ---: | ---: | ---: |
| `protect_reset` | 1 | 0 | lumex | 8.30 [8.28, 8.43] | 120.45 [118.62, 120.81] | - | - | 0.05 [0.05, 0.05] |
| `protect_reset` | 1 | 0 | folly | 0.43 [0.43, 0.44] | 2300.33 [2255.14, 2346.07] | - | - | - |
| `protect_reset` | 2 | 0 | lumex | 8.47 [8.38, 8.73] | 236.14 [229.01, 238.67] | - | - | 0.05 [0.05, 0.06] |
| `protect_reset` | 2 | 0 | folly | 0.46 [0.43, 0.50] | 4337.93 [4037.94, 4604.08] | - | - | - |
| `protect_reset` | 3 | 0 | lumex | 8.51 [8.37, 9.16] | 352.66 [327.75, 358.47] | - | - | 0.05 [0.05, 0.05] |
| `protect_reset` | 3 | 0 | folly | 0.44 [0.43, 0.45] | 6810.33 [6720.01, 6920.39] | - | - | - |
| `protect_reset` | 1 | 50000 | lumex | 8.43 [8.36, 8.70] | 118.67 [114.98, 119.57] | 49.87 [49.82, 49.90] | 18.70 [15.74, 20.53] | 0.05 [0.05, 0.05] |
| `protect_reset` | 1 | 50000 | folly | 0.45 [0.43, 0.45] | 2244.68 [2211.58, 2304.25] | 49.80 [49.76, 49.85] | 14.02 [11.60, 17.23] | - |
| `protect_reset` | 2 | 50000 | lumex | 8.52 [8.34, 8.60] | 234.85 [232.56, 239.78] | 49.89 [49.66, 49.93] | 17.28 [16.32, 19.34] | 0.05 [0.05, 0.05] |
| `protect_reset` | 2 | 50000 | folly | 0.45 [0.44, 0.46] | 4493.09 [4352.06, 4551.83] | 49.90 [49.77, 49.92] | 21.22 [13.80, 26.45] | - |
| `protect_reset` | 3 | 50000 | lumex | 9.39 [9.18, 9.88] | 319.55 [303.66, 326.94] | 45.82 [45.45, 47.30] | 7.10 [1.86, 10.11] | 0.05 [0.05, 0.06] |
| `protect_reset` | 3 | 50000 | folly | 0.49 [0.47, 0.53] | 6073.86 [5668.21, 6402.43] | 46.60 [45.94, 47.71] | 13.89 [10.70, 17.44] | - |
| `make_protect_destroy` | 1 | 0 | lumex | 9.06 [8.90, 9.32] | 110.41 [107.35, 112.35] | - | - | 0.18 [0.17, 0.18] |
| `make_protect_destroy` | 1 | 0 | folly | 1.57 [1.56, 1.66] | 637.87 [603.18, 642.61] | - | - | - |
| `make_protect_destroy` | 2 | 0 | lumex | 9.01 [8.99, 9.21] | 221.96 [217.25, 222.49] | - | - | 0.17 [0.17, 0.18] |
| `make_protect_destroy` | 2 | 0 | folly | 1.56 [1.55, 1.62] | 1281.52 [1233.26, 1292.81] | - | - | - |
| `make_protect_destroy` | 3 | 0 | lumex | 9.09 [8.97, 9.17] | 329.91 [327.08, 334.33] | - | - | 0.17 [0.17, 0.18] |
| `make_protect_destroy` | 3 | 0 | folly | 1.55 [1.53, 1.63] | 1932.35 [1838.47, 1959.14] | - | - | - |
| `make_protect_destroy` | 1 | 50000 | lumex | 9.03 [8.93, 9.18] | 110.80 [108.92, 111.94] | 49.90 [49.79, 49.92] | 14.94 [13.77, 18.10] | 0.17 [0.17, 0.18] |
| `make_protect_destroy` | 1 | 50000 | folly | 1.56 [1.55, 1.59] | 640.04 [628.71, 646.65] | 49.92 [49.90, 49.94] | 13.11 [12.35, 13.93] | - |
| `make_protect_destroy` | 2 | 50000 | lumex | 9.21 [9.14, 9.94] | 217.17 [201.34, 218.91] | 49.79 [47.69, 49.93] | 15.49 [14.16, 18.86] | 0.17 [0.17, 0.18] |
| `make_protect_destroy` | 2 | 50000 | folly | 1.60 [1.58, 1.63] | 1249.00 [1228.89, 1265.30] | 49.85 [49.67, 49.91] | 15.35 [13.18, 22.11] | - |
| `make_protect_destroy` | 3 | 50000 | lumex | 9.98 [9.64, 10.16] | 300.51 [295.38, 311.29] | 46.95 [46.45, 47.48] | 9.21 [7.88, 12.44] | 0.17 [0.17, 0.18] |
| `make_protect_destroy` | 3 | 50000 | folly | 1.72 [1.68, 1.73] | 1748.75 [1732.91, 1788.63] | 47.26 [46.17, 47.48] | 7.61 [6.67, 9.83] | - |

## Single producer

The stream includes allocation and inline deletion. The separate latency pass times only `retire()`, including any inline reclamation. Call percentiles are in ns. Clock costs remain in the samples. Final cleanup is timed separately in every pass.

| Engine | Stream ns/op | M ops/s | Stream cleanup (us) | Mean call (ns) | Clock p50 (ns) | p50 | p99 | p99.9 | p99.99 | Median of maxima | Worst (ns) | Call pass cleanup (us) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| lumex | 56.83 [55.77, 57.62] | 17.60 [17.36, 17.93] | 5.04 [4.95, 5.29] | 40.88 [40.56, 41.60] | 0 | 0 | 92 | 9120.5 | 9762.5 | 17874.5 | 52984 | 5.00 [4.79, 5.34] |
| folly | 73.35 [72.58, 78.00] | 13.63 [12.83, 13.78] | 3.30 [3.21, 3.39] | 51.52 [50.28, 54.41] | 0 | 0 | 92 | 5958.5 | 7058 | 31213 | 371525 | 3.35 [3.23, 3.67] |

## Retained nodes

Separate instrumented streams count retired node bytes up to destruction. The pinned stream releases its first node immediately before the final cleanup. Both instrumented streams finished with zero pending nodes. Counts exclude allocator overhead and domain storage.

| Workload | Engine | Peak at handoff (B) | Peak after return (B) | Before cleanup (B) | Cleanup (us) |
| --- | --- | ---: | ---: | ---: | ---: |
| `retention` | lumex | 64000 | 63936 | 32000 | 6.78 [6.62, 6.99] |
| `retention` | folly | 64000 | 63936 | 32000 | 4.03 [3.94, 4.03] |
| `retention_pinned` | lumex | 64000 | 63936 | 44800 | 9.30 [9.19, 9.49] |
| `retention_pinned` | folly | 64000 | 63936 | 44800 | 5.55 [5.41, 6.16] |
