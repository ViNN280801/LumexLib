# Iterator sums with MSVC on x64

MSVC vectorized the iterator loop for `boost::span` and emitted a scalar loop for both `lumex::core::span::view::span` and `std::span`. The difference appears in [the benchmark itself](../../bench_span.cpp), including the linked executables. Both Lumex and Boost use pointer iterators. The scalar loop has no call to `end()` and no bounds check on each dereference.

## What the earlier results show

In the [original Windows run](span_benchmark.csv) on a Core i9-12900H, `sum_iterators` at C++20 took 246.0 ns for Lumex and 145.4 ns for Boost over 1 024 integers (1.69x). Over 1 000 000 integers the ratio was 1.81x. These are ratios of the best pass medians. Even the best Lumex median divided by the worst Boost median gives 1.58x and 1.74x respectively. At eight integers Lumex took 2.29 ns against 2.52 ns for Boost.

The machine was busy and those numbers alone cannot identify a cause. The disassembly below is from a fresh build on a Core i7-12700K, Windows 10 build 19044, MSVC x64 19.51.36260 and Boost 1.88. The original CSV identifies MSVC 19.51 without a patch number. The `cxx11` label is the CMake target name. MSVC uses its C++14 default there (`__cplusplus=201402` in both runs) and C++20 for `cxx20` (`202002`).

## Where the loops differ

The three [sums](../../bench_span.cpp#L303-L343) use the same data and optimizer barriers. Each converts the loaded `int` to `unsigned` and adds it to a 64-bit accumulator. The iterator form tests `it != view.end()` on every iteration. A range-for evaluates its end iterator once.

| Variant | Iterator sum | Range-for | Index sum |
| --- | --- | --- | --- |
| Lumex, both targets, checks off and on | Scalar (506) | SIMD | Scalar (506) |
| MSVC STL `std::span`, C++20 | Scalar (507) | SIMD | Scalar (506) |
| Boost, both targets | SIMD | SIMD | Scalar (506) |

The numbers in parentheses are the reasons reported by `/Qvec-report:2` with C5002. [Microsoft's description](https://learn.microsoft.com/en-us/cpp/error-messages/tool-errors/vectorizer-and-parallelizer-messages?view=msvc-170) places 506 in loop structure recognition and 507 in validation of bounds or loop control. The vectorized loops report C5001. These diagnostics do not identify which detail of the inlined span implementation led to the decision.

- In `run_sum_iterators` for Lumex, MSVC computes the end pointer once. At function offset `0x60`, `mov edx, [rcx]` zero-extends one integer, `add rcx, 4` advances the pointer, `add r8, rdx` accumulates it and `cmp rcx, r9` / `jne` repeats the loop. The MSVC STL loop uses different registers for the same work.
- For Boost, the main loop at `0x90` loads two pairs with `movq`, widens them with `punpckldq` against zero and uses two `paddq` instructions. It advances 16 bytes per branch, then combines the partial sums and handles any remainder in a scalar loop. All three measured sizes are multiples of four. At eight elements there are only two vector iterations to cover the setup and final reduction.

Before relocation the Lumex iterator function occupies 124 bytes with checks on or off, the MSVC STL function 121 bytes and the Boost function 256 bytes. All seven range-for functions have the same instruction bytes as the Boost iterator function. Within each Boost executable the linker gave the two functions the same address.

Of 33 `run_*` and `consume_*` function bodies per C++20 object, three are conversions specific to Lumex. Among the remaining 30, only the iterator sum differs in instruction bytes between unchecked Lumex and either alternative. For `cxx11`, excluding those three stubs and the missing Boost byte sum gives 28 matches out of 29. This comparison covers the function bodies before relocation. It does not compare the targets of calls or the cost of code at different addresses.

## Repeat with background load

The repeat on 30 December 2026 used the i7-12700K build above. **No idle result was obtained.** Across three attempts, none of 923 samples of 0.65 s met the 4% host CPU limit. A separate series allowed up to 10% background load. The original Windows tables are unchanged.

Each time below is the median of ten process medians, in ns per sum with Lumex checks off. For each pass, divide the Lumex process median by the Boost median from the same pass. The last two columns give the median and full range of those ten ratios. Lumex ran first in odd passes and Boost first in even passes.

| Target | Integers | Lumex (ns) | Boost (ns) | Median ratio | Range |
| --- | ---: | ---: | ---: | ---: | ---: |
| `cxx20` | 8 | 1.877 | 2.061 | 0.909 | 0.902-0.920 |
| `cxx20` | 1 024 | 212.43 | 114.24 | 1.853 | 1.831-1.877 |
| `cxx20` | 1 000 000 | 207 522.5 | 104 610 | 1.982 | 1.956-1.996 |
| `cxx11` | 8 | 2.404 | 2.065 | 1.165 | 1.108-1.220 |
| `cxx11` | 1 024 | 212.24 | 116.08 | 1.828 | 1.762-1.874 |
| `cxx11` | 1 000 000 | 208 563 | 104 489 | 1.998 | 1.934-2.034 |

For both large sizes on both targets, Boost finished sooner in all ten pairs. Using the original best-pass statistic gives C++20 ratios of 1.861 and 1.981. The direction of the gap repeated on a different processor. Its size changed, and the eight-element result depends on the target.

The C++20 controls below use six passes each. The cells give the median Lumex / other ratio and the range over those passes. The comparison with `std::span` uses the first six Lumex passes. The scalar control disables vectorization only for the inner iterator loop in separate builds of both variants.

| Comparison | 8 integers | 1 024 integers | 1 000 000 integers |
| --- | ---: | ---: | ---: |
| Scalar control vs Boost | 0.982 (0.972-1.008) | 0.998 (0.987-1.017) | 1.002 (0.991-1.005) |
| Iterators vs `std::span` | 1.000 (0.990-1.021) | 0.997 (0.993-1.001) | 1.000 (0.981-1.008) |
| Range-for vs Boost | 1.002 (0.983-1.009) | 1.000 (0.996-1.009) | 0.995 (0.976-1.002) |
| Index vs Boost | 1.000 (0.982-1.013) | 0.996 (0.987-0.999) | 1.005 (1.001-1.035) |

Disabling vectorization moved Boost's median over 1 024 integers from 114.24 to 212.53 ns. Lumex moved from 212.43 to 212.66 ns. The resulting iterator functions matched byte for byte before relocation. This control links the large-input gap to MSVC's vectorization decision in this build. The timing ranges describe variation within one series. They do not establish what other compilers or CPUs will do.

### Timing procedure

- Pin the single-threaded process to one logical processor (14 here, sharing a core with 15). Before each launch, sample CPU use for 0.65 s. Require a host mean of at most 10% and at most 5% on each member of the pair. During the run, require at most 10% averaged over the 19 other logical processors and at most 5% on the sibling. For timed processes also require at least 95% utilization on processor 14 and at least 95% process CPU time relative to elapsed time.
- Warm each binary once with `--quick --filter sum_` and discard the output. For measurements run, for example, `bin\LumexSpanBench_lumex_cxx20.exe pass1.csv --filter sum_iterators` from the build tree. Use a fresh process and CSV for each pass and variant. Repeat for `sum_range_for` and `sum_index` as indicated above. Each process calibrates to at least 20 ms, warms up and takes 15 samples per size. The raw-pointer checksum checks passed, with 6984, 1023848 and 999998840 for the three sizes.
- Retry the same variant whenever a load check fails. Of 155 timed processes, 82 met all criteria and 73 were retried. In accepted runs the mean load on the other processors ranged from 7.16% to 9.96% (median 8.485%). Processor 15 was at most 1% busy. These are averages over each process, so they can hide shorter interruptions.

## Reproducing the code comparison

Use the [Windows build commands](../../README.md#windows-msvc-and-clang-cl) with Ninja and the x64 developer environment. Set `-DCMAKE_EXE_LINKER_FLAGS=/MAP` at configure time to locate the functions in the linked binaries. The run used the portable Release profile (`/O2 /Oi /Ot /Oy /Gy /GF /DNDEBUG`, no `/arch:AVX2` or `/GL`).

```bat
cd build-bench-msvc
ninja -j 2 LumexSpanBench_lumex_cxx20 LumexSpanBench_boost_cxx20 LumexSpanBench_std_cxx20
llvm-objdump -d --x86-asm-syntax=intel benchmarks\span\CMakeFiles\LumexSpanBench_lumex_cxx20.dir\bench_span.cpp.obj
llvm-objdump -d --x86-asm-syntax=intel bin\LumexSpanBench_lumex_cxx20.exe
```

Repeat for the other targets. Match each object's `run_sum_iterators`, `run_sum_range_for` and `run_sum_index` to the addresses in its link map. Allow for linker fixups to global data and calls. For the compiler diagnostics, repeat the compile command from `compile_commands.json` with `/Qvec-report:2` and a separate output file. The three sums had the same instruction bytes with and without this reporting flag.

For a control, in a separate copy insert `#pragma loop(no_vector)` immediately before the inner `for` in `run_sum_iterators` and rebuild the Lumex and Boost C++20 variants. Boost then reports C5002 (1400). The two iterator functions now have identical instruction bytes before relocation, matching the original Lumex function. The range-for and index loops retain their original code.
