# Atomic shared pointer benchmark results

- Dataset 1 covers Linux x86-64, shared desktop, two physical cores, GCC 13.2 with libstdc++ 13, median of 100 runs (release build). Each run used a 300 ms warmup and 40 ms windows, with 0.2 s between runs.

| Series | Selected implementation | Language mode | is_lock_free |
| --- | --- | ---: | ---: |
| LumexLib lock-based, C++11 | `lock_based_table_wait` | 201103 | no |
| LumexLib lock-based, C++20 | `lock_based_std_wait` | 202002 | no |
| LumexLib lock-free, C++11 | `lock_free_table_wait` | 201103 | yes |
| LumexLib lock-free, C++20 | `lock_free_std_wait` | 202002 | yes |
| LumexLib lock-free, C++20, deferred | `lock_free_deferred_std_wait` | 202002 | yes |
| LumexLib common name, C++20 (lock-free) | `common_std_wait` | 202002 | yes |
| LumexLib std-backed, C++20 (wraps std) | `std_backed_std_wait` | 202002 | no |
| std::atomic, libstdc++ 13 | `libstdc++ 13` | 202002 | no |

## Baseline

`std::atomic<uint64_t>::compare_exchange_strong` with all threads on one word, timed right before each series' block (ns per operation and thread, median). It is the same code every time, so the rows should agree; the ratio of each row to the mean of the rows shows how far the machine drifted between the blocks.

| Series | 1 | 2 |
| --- | ---: | ---: |
| LumexLib lock-based, C++11 | 6.71 | 28.99 |
| LumexLib lock-based, C++20 | 6.70 | 29.16 |
| LumexLib lock-free, C++11 | 6.70 | 28.99 |
| LumexLib lock-free, C++20 | 6.71 | 29.08 |
| LumexLib lock-free, C++20, deferred | 6.71 | 29.18 |
| LumexLib common name, C++20 (lock-free) | 6.70 | 29.16 |
| LumexLib std-backed, C++20 (wraps std) | 6.71 | 29.05 |
| std::atomic, libstdc++ 13 | 6.71 | 28.97 |
| LumexLib lock-based, C++11 / mean | 1.00 | 1.00 |
| LumexLib lock-based, C++20 / mean | 1.00 | 1.00 |
| LumexLib lock-free, C++11 / mean | 1.00 | 1.00 |
| LumexLib lock-free, C++20 / mean | 1.00 | 1.00 |
| LumexLib lock-free, C++20, deferred / mean | 1.00 | 1.00 |
| LumexLib common name, C++20 (lock-free) / mean | 1.00 | 1.00 |
| LumexLib std-backed, C++20 (wraps std) / mean | 1.00 | 1.00 |
| std::atomic, libstdc++ 13 / mean | 1.00 | 1.00 |

## `load()`, contended

Ratio to the baseline of the same block (median, with the 25th and 75th percentiles of the repetitions; lower is better).

| Series | 1 | 2 |
| --- | ---: | ---: |
| LumexLib lock-based, C++11 | 2.6 (2.6-2.6) | 4.3 (3.8-4.8) |
| LumexLib lock-based, C++20 | 2.4 (2.4-2.4) | 4.0 (3.4-4.6) |
| LumexLib lock-free, C++11 | 2.5 (2.5-2.5) | 2.1 (2.0-2.4) |
| LumexLib lock-free, C++20 | 2.5 (2.5-2.5) | 2.2 (2.0-2.5) |
| LumexLib lock-free, C++20, deferred | 2.5 (2.5-2.5) | 2.2 (2.0-2.5) |
| LumexLib common name, C++20 (lock-free) | 2.5 (2.5-2.5) | 2.2 (2.0-2.4) |
| LumexLib std-backed, C++20 (wraps std) | 2.4 (2.4-2.4) | 4.1 (3.7-4.5) |
| std::atomic, libstdc++ 13 | 2.4 (2.4-2.4) | 4.1 (3.6-4.7) |

## `store()`, contended

Ratio to the baseline of the same block (median, with the 25th and 75th percentiles of the repetitions; lower is better).

| Series | 1 | 2 |
| --- | ---: | ---: |
| LumexLib lock-based, C++11 | 2.8 (2.8-2.9) | 3.1 (2.8-3.6) |
| LumexLib lock-based, C++20 | 2.7 (2.7-2.7) | 3.1 (2.7-3.5) |
| LumexLib lock-free, C++11 | 5.3 (5.2-5.3) | 6.1 (5.8-6.9) |
| LumexLib lock-free, C++20 | 5.2 (5.1-5.2) | 6.2 (5.6-6.9) |
| LumexLib lock-free, C++20, deferred | 8.5 (8.5-8.6) | 8.5 (8.0-9.6) |
| LumexLib common name, C++20 (lock-free) | 5.2 (5.1-5.2) | 6.3 (5.7-6.8) |
| LumexLib std-backed, C++20 (wraps std) | 2.6 (2.6-2.6) | 2.7 (2.3-3.3) |
| std::atomic, libstdc++ 13 | 2.7 (2.6-2.7) | 2.7 (2.3-3.4) |

## `exchange()`, contended

Ratio to the baseline of the same block (median, with the 25th and 75th percentiles of the repetitions; lower is better).

| Series | 1 | 2 |
| --- | ---: | ---: |
| LumexLib lock-based, C++11 | 2.9 (2.9-2.9) | 3.2 (2.8-3.7) |
| LumexLib lock-based, C++20 | 2.7 (2.7-2.7) | 3.1 (2.8-3.6) |
| LumexLib lock-free, C++11 | 6.5 (6.5-6.5) | 8.1 (7.4-8.9) |
| LumexLib lock-free, C++20 | 6.5 (6.5-6.5) | 8.1 (7.3-8.9) |
| LumexLib lock-free, C++20, deferred | 9.8 (9.7-9.8) | 9.9 (9.1-11.1) |
| LumexLib common name, C++20 (lock-free) | 6.5 (6.4-6.5) | 8.1 (7.3-8.9) |
| LumexLib std-backed, C++20 (wraps std) | 2.7 (2.6-2.7) | 3.2 (2.8-3.6) |
| std::atomic, libstdc++ 13 | 2.6 (2.6-2.7) | 3.1 (2.7-3.6) |

## `compare_exchange_strong()`, contended

Ratio to the baseline of the same block (median, with the 25th and 75th percentiles of the repetitions; lower is better).

| Series | 1 | 2 |
| --- | ---: | ---: |
| LumexLib lock-based, C++11 | 6.5 (6.5-6.6) | 11.5 (10.0-12.6) |
| LumexLib lock-based, C++20 | 6.1 (6.1-6.1) | 11.7 (10.3-13.2) |
| LumexLib lock-free, C++11 | 9.3 (9.2-9.3) | 14.9 (13.5-16.3) |
| LumexLib lock-free, C++20 | 9.3 (9.3-9.4) | 14.5 (13.1-15.9) |
| LumexLib lock-free, C++20, deferred | 12.9 (12.8-12.9) | 11.6 (10.7-13.0) |
| LumexLib common name, C++20 (lock-free) | 9.3 (9.3-9.4) | 14.5 (13.0-16.0) |
| LumexLib std-backed, C++20 (wraps std) | 7.7 (7.7-7.8) | 11.3 (10.5-13.3) |
| std::atomic, libstdc++ 13 | 7.7 (7.7-7.8) | 11.5 (10.3-13.3) |

Share of successful compare-exchanges:

| Series | 1 | 2 |
| --- | ---: | ---: |
| LumexLib lock-based, C++11 | 1.00 | 0.65 |
| LumexLib lock-based, C++20 | 1.00 | 0.64 |
| LumexLib lock-free, C++11 | 1.00 | 0.59 |
| LumexLib lock-free, C++20 | 1.00 | 0.59 |
| LumexLib lock-free, C++20, deferred | 1.00 | 0.64 |
| LumexLib common name, C++20 (lock-free) | 1.00 | 0.63 |
| LumexLib std-backed, C++20 (wraps std) | 1.00 | 0.65 |
| std::atomic, libstdc++ 13 | 1.00 | 0.66 |

## `load_one_writer()`, contended

Ratio to the baseline of the same block (median, with the 25th and 75th percentiles of the repetitions; lower is better).

| Series | 1 | 2 |
| --- | ---: | ---: |
| LumexLib lock-based, C++11 | 2.6 (2.5-2.6) | 3.2 (2.8-3.5) |
| LumexLib lock-based, C++20 | 2.4 (2.4-2.4) | 2.8 (2.6-3.3) |
| LumexLib lock-free, C++11 | 2.5 (2.5-2.5) | 5.6 (5.0-6.4) |
| LumexLib lock-free, C++20 | 2.5 (2.5-2.5) | 6.0 (5.1-6.6) |
| LumexLib lock-free, C++20, deferred | 2.5 (2.5-2.5) | 2.0 (1.7-2.2) |
| LumexLib common name, C++20 (lock-free) | 2.5 (2.5-2.5) | 5.9 (5.0-6.4) |
| LumexLib std-backed, C++20 (wraps std) | 2.4 (2.4-2.4) | 3.6 (3.1-4.3) |
| std::atomic, libstdc++ 13 | 2.4 (2.4-2.4) | 3.6 (2.9-4.3) |

## `one_writer_stores()`, contended

Ratio to the baseline of the same block (median, with the 25th and 75th percentiles of the repetitions; lower is better).

| Series | 1 | 2 |
| --- | ---: | ---: |
| LumexLib lock-based, C++11 | 2.8 (2.8-2.9) | 6.3 (5.7-7.9) |
| LumexLib lock-based, C++20 | 2.7 (2.7-2.7) | 6.1 (5.4-7.0) |
| LumexLib lock-free, C++11 | 5.3 (5.2-5.3) | 5.3 (4.6-6.0) |
| LumexLib lock-free, C++20 | 5.2 (5.1-5.2) | 5.4 (4.8-6.1) |
| LumexLib lock-free, C++20, deferred | 8.5 (8.5-8.6) | 6.5 (5.8-7.0) |
| LumexLib common name, C++20 (lock-free) | 5.2 (5.1-5.2) | 5.5 (4.8-6.1) |
| LumexLib std-backed, C++20 (wraps std) | 2.6 (2.6-2.7) | 5.2 (4.6-5.7) |
| std::atomic, libstdc++ 13 | 2.7 (2.6-2.7) | 5.3 (4.6-6.0) |

## Uncontended

One thread on a private object: median ns per operation, the 25th-75th percentile, and the ratio to the uncontended baseline of the same block.
The last two columns are the median cycles and instructions per operation of the thread in user mode (`perf_event_open`; 0 where the counter was not available).

| Operation | Series | Median, ns | p25-p75, ns | x uint64 CAS | cycles | instructions |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| `uint64_cas` | LumexLib lock-based, C++11 | 6.7 | 6.7-6.8 | 1.00 | 33.1 | 13.0 |
| `uint64_cas` | LumexLib lock-based, C++20 | 6.7 | 6.7-6.7 | 1.00 | 33.1 | 13.0 |
| `uint64_cas` | LumexLib lock-free, C++11 | 6.7 | 6.7-6.8 | 1.00 | 33.1 | 13.0 |
| `uint64_cas` | LumexLib lock-free, C++20 | 6.7 | 6.7-6.7 | 1.00 | 33.1 | 13.0 |
| `uint64_cas` | LumexLib lock-free, C++20, deferred | 6.7 | 6.7-6.8 | 1.00 | 33.1 | 13.0 |
| `uint64_cas` | LumexLib common name, C++20 (lock-free) | 6.7 | 6.7-6.8 | 1.00 | 33.1 | 13.0 |
| `uint64_cas` | LumexLib std-backed, C++20 (wraps std) | 6.7 | 6.7-6.8 | 1.00 | 33.1 | 13.0 |
| `uint64_cas` | std::atomic, libstdc++ 13 | 6.7 | 6.7-6.7 | 1.00 | 33.1 | 13.0 |
| `load` | LumexLib lock-based, C++11 | 17.2 | 17.2-17.4 | 2.57 | 85.1 | 63.0 |
| `load` | LumexLib lock-based, C++20 | 15.9 | 15.8-16.0 | 2.37 | 78.5 | 40.0 |
| `load` | LumexLib lock-free, C++11 | 16.6 | 16.6-16.7 | 2.48 | 82.0 | 112.0 |
| `load` | LumexLib lock-free, C++20 | 16.6 | 16.5-16.7 | 2.48 | 82.0 | 112.0 |
| `load` | LumexLib lock-free, C++20, deferred | 16.6 | 16.6-16.8 | 2.48 | 82.0 | 112.0 |
| `load` | LumexLib common name, C++20 (lock-free) | 16.6 | 16.6-16.7 | 2.47 | 82.0 | 112.0 |
| `load` | LumexLib std-backed, C++20 (wraps std) | 16.0 | 15.9-16.1 | 2.39 | 79.0 | 32.0 |
| `load` | std::atomic, libstdc++ 13 | 16.0 | 15.9-16.1 | 2.39 | 79.0 | 32.0 |
| `store` | LumexLib lock-based, C++11 | 19.1 | 19.0-19.3 | 2.85 | 94.3 | 65.0 |
| `store` | LumexLib lock-based, C++20 | 18.1 | 18.0-18.2 | 2.69 | 89.2 | 43.0 |
| `store` | LumexLib lock-free, C++11 | 35.2 | 35.1-35.4 | 5.25 | 174.0 | 254.5 |
| `store` | LumexLib lock-free, C++20 | 34.9 | 34.7-35.1 | 5.20 | 172.2 | 257.5 |
| `store` | LumexLib lock-free, C++20, deferred | 57.4 | 57.1-58.0 | 8.56 | 283.4 | 340.6 |
| `store` | LumexLib common name, C++20 (lock-free) | 34.8 | 34.5-35.0 | 5.18 | 171.2 | 259.0 |
| `store` | LumexLib std-backed, C++20 (wraps std) | 17.7 | 17.7-17.9 | 2.64 | 87.6 | 37.0 |
| `store` | std::atomic, libstdc++ 13 | 17.8 | 17.8-18.0 | 2.66 | 88.2 | 37.0 |
| `exchange` | LumexLib lock-based, C++11 | 19.5 | 19.4-19.6 | 2.90 | 96.2 | 70.0 |
| `exchange` | LumexLib lock-based, C++20 | 18.2 | 18.2-18.4 | 2.72 | 90.2 | 46.0 |
| `exchange` | LumexLib lock-free, C++11 | 43.3 | 43.2-43.8 | 6.47 | 214.5 | 285.0 |
| `exchange` | LumexLib lock-free, C++20 | 43.5 | 43.3-44.0 | 6.49 | 215.2 | 289.0 |
| `exchange` | LumexLib lock-free, C++20, deferred | 65.4 | 65.1-65.9 | 9.75 | 323.1 | 369.3 |
| `exchange` | LumexLib common name, C++20 (lock-free) | 43.5 | 43.3-43.8 | 6.48 | 215.0 | 289.0 |
| `exchange` | LumexLib std-backed, C++20 (wraps std) | 17.9 | 17.8-18.1 | 2.66 | 88.2 | 40.0 |
| `exchange` | std::atomic, libstdc++ 13 | 17.7 | 17.7-17.9 | 2.64 | 87.6 | 40.0 |
| `compare_exchange_strong` | LumexLib lock-based, C++11 | 44.0 | 43.8-44.2 | 6.55 | 217.4 | 150.5 |
| `compare_exchange_strong` | LumexLib lock-based, C++20 | 40.9 | 40.8-41.3 | 6.10 | 202.4 | 109.5 |
| `compare_exchange_strong` | LumexLib lock-free, C++11 | 62.0 | 61.8-62.5 | 9.26 | 307.1 | 555.5 |
| `compare_exchange_strong` | LumexLib lock-free, C++20 | 62.6 | 62.3-63.2 | 9.33 | 309.3 | 559.5 |
| `compare_exchange_strong` | LumexLib lock-free, C++20, deferred | 86.2 | 85.9-86.9 | 12.85 | 426.1 | 633.9 |
| `compare_exchange_strong` | LumexLib common name, C++20 (lock-free) | 62.6 | 62.3-63.2 | 9.33 | 309.3 | 559.5 |
| `compare_exchange_strong` | LumexLib std-backed, C++20 (wraps std) | 52.0 | 51.8-52.5 | 7.75 | 256.5 | 106.5 |
| `compare_exchange_strong` | std::atomic, libstdc++ 13 | 51.9 | 51.7-52.3 | 7.74 | 256.3 | 107.5 |
| `load_one_writer` | LumexLib lock-based, C++11 | 17.2 | 17.2-17.4 | 2.57 | 85.1 | 63.0 |
| `load_one_writer` | LumexLib lock-based, C++20 | 15.9 | 15.8-16.0 | 2.37 | 78.4 | 40.0 |
| `load_one_writer` | LumexLib lock-free, C++11 | 16.6 | 16.5-16.7 | 2.48 | 82.0 | 112.0 |
| `load_one_writer` | LumexLib lock-free, C++20 | 16.6 | 16.5-16.7 | 2.48 | 82.0 | 112.0 |
| `load_one_writer` | LumexLib lock-free, C++20, deferred | 16.6 | 16.5-16.8 | 2.47 | 82.0 | 112.0 |
| `load_one_writer` | LumexLib common name, C++20 (lock-free) | 16.6 | 16.5-16.8 | 2.48 | 82.0 | 112.0 |
| `load_one_writer` | LumexLib std-backed, C++20 (wraps std) | 16.0 | 16.0-16.1 | 2.38 | 79.0 | 32.0 |
| `load_one_writer` | std::atomic, libstdc++ 13 | 16.0 | 15.9-16.1 | 2.39 | 79.0 | 32.0 |
| `one_writer_stores` | LumexLib lock-based, C++11 | 19.1 | 19.0-19.3 | 2.85 | 0.0 | 0.0 |
| `one_writer_stores` | LumexLib lock-based, C++20 | 18.0 | 18.0-18.2 | 2.69 | 0.0 | 0.0 |
| `one_writer_stores` | LumexLib lock-free, C++11 | 35.3 | 35.2-35.6 | 5.26 | 0.0 | 0.0 |
| `one_writer_stores` | LumexLib lock-free, C++20 | 34.6 | 34.4-34.8 | 5.15 | 0.0 | 0.0 |
| `one_writer_stores` | LumexLib lock-free, C++20, deferred | 57.4 | 57.1-57.8 | 8.55 | 0.0 | 0.0 |
| `one_writer_stores` | LumexLib common name, C++20 (lock-free) | 34.8 | 34.5-35.1 | 5.18 | 0.0 | 0.0 |
| `one_writer_stores` | LumexLib std-backed, C++20 (wraps std) | 17.7 | 17.7-17.9 | 2.64 | 0.0 | 0.0 |
| `one_writer_stores` | std::atomic, libstdc++ 13 | 17.9 | 17.8-18.0 | 2.67 | 0.0 | 0.0 |
| `load_store` | LumexLib lock-based, C++11 | 38.1 | 37.9-38.4 | 5.67 | 188.3 | 124.0 |
| `load_store` | LumexLib lock-based, C++20 | 35.3 | 35.2-35.6 | 5.27 | 175.0 | 84.0 |
| `load_store` | LumexLib lock-free, C++11 | 49.3 | 49.1-49.7 | 7.36 | 243.9 | 379.0 |
| `load_store` | LumexLib lock-free, C++20 | 49.2 | 49.1-49.9 | 7.35 | 243.8 | 383.0 |
| `load_store` | LumexLib lock-free, C++20, deferred | 72.3 | 72.0-72.9 | 10.77 | 357.4 | 452.5 |
| `load_store` | LumexLib common name, C++20 (lock-free) | 49.5 | 49.2-50.0 | 7.36 | 244.1 | 383.0 |
| `load_store` | LumexLib std-backed, C++20 (wraps std) | 36.4 | 36.2-36.6 | 5.42 | 179.3 | 69.0 |
| `load_store` | std::atomic, libstdc++ 13 | 36.3 | 36.2-36.5 | 5.41 | 179.3 | 69.0 |

## Read-heavy: one writer, the others load

One thread stores alternating values in a loop, the other threads `load ()`. Millions of operations per second, from the median time per operation (all readers together for loads; the writer for stores). At 1 thread there is no contention: the thread alone loads (first table) or stores (second table). Higher is better.

Loads per second of the readers, millions

| Series | 1 | 2 |
| --- | ---: | ---: |
| LumexLib lock-based, C++11 | 58.07 | 10.72 |
| LumexLib lock-based, C++20 | 63.04 | 11.71 |
| LumexLib lock-free, C++11 | 60.13 | 6.16 |
| LumexLib lock-free, C++20 | 60.26 | 6.02 |
| LumexLib lock-free, C++20, deferred | 60.27 | 17.57 |
| LumexLib common name, C++20 (lock-free) | 60.36 | 6.15 |
| LumexLib std-backed, C++20 (wraps std) | 62.48 | 9.43 |
| std::atomic, libstdc++ 13 | 62.48 | 9.68 |

Stores per second of the writer, millions

| Series | 1 | 2 |
| --- | ---: | ---: |
| LumexLib lock-based, C++11 | 52.29 | 5.26 |
| LumexLib lock-based, C++20 | 55.41 | 5.35 |
| LumexLib lock-free, C++11 | 28.30 | 6.73 |
| LumexLib lock-free, C++20 | 28.76 | 6.52 |
| LumexLib lock-free, C++20, deferred | 17.45 | 5.34 |
| LumexLib common name, C++20 (lock-free) | 28.85 | 6.57 |
| LumexLib std-backed, C++20 (wraps std) | 56.30 | 6.71 |
| std::atomic, libstdc++ 13 | 55.86 | 6.55 |
