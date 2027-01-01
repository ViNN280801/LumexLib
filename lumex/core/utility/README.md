# LumexUtility for byte reads and numeric checks {#lumex_utility}

Use [LumexUtility](LumexUtility) to read a value from a byte buffer and compare it with a limit of a different integer type. The same umbrella provides bit operations, diagnostics, callback slots, type traits and portability macros.

## Reject an oversized payload

The first byte in this example is a tag. The next four bytes store a length in the host's byte order. The program checks three cases. A length of 50 fits a limit of 50, exceeds a limit of 40 and cannot be read from a truncated field.

```cpp
#include <cstdint>
#include <cstring>

#include "lumex/core/utility/LumexUtility"

int
main ()
{
  using lumex::core::utility::mem::as;
  using lumex::core::utility::numeric::safe_less_equal;

  std::uint32_t const length = 50;
  unsigned char header[1 + sizeof (length)] = { 1 };
  std::memcpy (header + 1, &length, sizeof (length));

  auto const field = as<std::uint32_t> (header + 1, sizeof (header) - 1);
  if (!field.has_value () || !safe_less_equal (*field, 50)
      || safe_less_equal (*field, 40))
    return 1;
  auto const truncated = as<std::uint32_t> (header + 1, sizeof (length) - 1);
  return truncated.has_value () ? 1 : 0;
}
```

[The utility example](https://github.com/ViNN280801/LumexLib/blob/34d4a50676ddf2e7ed6bdc255832b564fbb107c4/lumex/examples/utility/example_utility.cpp) also reads from a span and swaps bytes. [The comparison example](https://github.com/ViNN280801/LumexLib/blob/34d4a50676ddf2e7ed6bdc255832b564fbb107c4/lumex/examples/utility/example_utility_workflow.cpp) shows a three-way result for 50 against 40. Its first branch prints `accept length` because `safe_compare` tests `>=`. Use `safe_less_equal` for an inclusive upper limit.

## Build and select headers

Link the compiled target with `target_link_libraries(app PRIVATE lumex::utility)`. For an installed package call `find_package(LumexLib REQUIRED)` first. In a selective source build enable `LUMEX_BUILD_CORE` and `LUMEX_BUILD_UTILITY` with `math`, `optional` and `span`. The example works from C++11 on Windows and Linux.

For a translation unit that only reads and compares fields, include `"lumex/core/utility/mem/LumexMemRead.hpp"` and `"lumex/core/utility/numeric/LumexSafeNumericComparator.hpp"`. The names below are relative to `lumex::core::utility`.

## Read a field

- `mem::as<T> (data, size)` returns an empty Lumex optional for a null pointer or fewer than `sizeof (T)` available bytes. It copies exactly that many bytes on success. The source may be unaligned. Supply an accurate byte count and check the result before dereferencing it.
- Choose a type accepted by `traits::meta::is_extractible<T>`, such as `std::uint32_t`. The read copies a native representation with `std::memcpy`. It does not check whether an arbitrary bit pattern is a valid value of the chosen type. For a fixed wire byte order, convert explicitly when it differs from the host. `bit::byte_swap` reverses the bytes of an integer.
- The span overload accepts a Lumex span of constant byte elements and, from C++20, a compatible `std::span`. For an object exposing `get_data ()` and an `int` count from `get_data_size ()`, a negative count gives an empty result.
- A decoded length still needs a check against the payload bytes actually present. Check the header size before subtracting it from the available byte count.

## Compare values

| Task | Operation |
| --- | --- |
| Check an unsigned length against a signed maximum | `numeric::safe_less_equal (length, maximum)` returns false for a negative maximum |
| Require a minimum length | `numeric::safe_greater_equal (length, minimum)` or `numeric::safe_compare (length, minimum)` |
| Compare one stored value with several limits | Construct `numeric::safe_comparator<unsigned int>` and call its named comparison members |
| Distinguish less, equal and greater | `numeric::safe_three_way_compare (a, b)` returns `strong_ordering_t` for integers |
| Handle an unordered floating-point result | Compare the three-way result with `numeric::partial_ordering_t::unordered` when either operand can be NaN |

A mixed integer and floating-point comparison can convert the integer to a floating-point type that rounds it. Keep counts and byte limits integral. For bit positions, `bit::count_leading_zeros` counts within the input width. Passing a zero `std::uint32_t` returns 32.

## Report errors and choose diagnostics

For an optional reporting hook, `callback::lumex_callback_slot<Tag, void (int)>` stores an atomic function pointer. Use a distinct tag for each hook. Its `invoke_or (fallback, code)` calls the fallback if the slot is empty or the callback throws. A throwing callback produces a standard error diagnostic. Exceptions from the fallback propagate. Clearing the slot does not wait for a call already in progress.

Use `process::get_current_pid ()` to identify the process and `demangle::demangle_type_name` for a readable type name. The type spelling depends on the toolchain.

`LUMEX_ASSERT (condition)` remains active with `NDEBUG`. Failure prints the condition, file and line to standard error and calls `std::abort`. Use an ordinary branch for an invalid packet that the caller can reject.

`dump::core_dump_generator` is a separate process-wide facility. Its `initialize` call can create directories and install platform handlers even with `handleExceptions` set to `false`. Windows uses DbgHelp for minidumps. On Linux initialization can change signal handling and core limits and invoke `sudo` to change the system-wide core file pattern. Initialization errors can throw. The byte and comparison operations require no dump initialization.

## Comparison with existing solutions

The [byte swap benchmark](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/utility/README.md) compares `bit::byte_swap` with unsigned shifts and masks for one `std::uint32_t`. Both reverse all four bytes unconditionally. For example, `0x12345678` becomes `0x78563412`. The program checks four known answers and all 1024 generated words before cycling through those words. The measurement excludes buffer reads with `mem::as`, length checks and the decision to swap.

**Windows x64, clang-cl 21.1.7, Release.** Over eight samples of 1048576 calls each, the median was 1.00 ns per word with Lumex and 1.02 ns with shifts and masks. The sample ranges overlapped. Both times include array indexing, indirect dispatch and result accumulation.

The input is one 4-byte word. The 4 workspace bytes on each side count the scalar result by `sizeof`, excluding the input array, generator and measurement loop. Neither operation allocates dynamic storage. Result size gives no measure of register use, stack space or process memory.

Compiling a consumer that swaps one word took a median of 225.52 ms with `LumexBit.hpp` and 19.91 ms with the 32-bit shift helper. The six measured object builds per version used the same compiler with `/std:c++14 /O2 /MD`, excluding linking and the library build.

The [raw samples](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/utility/results/samples.csv) record each measurement. The [summary](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/utility/results/summary.md) divides the reference median by the Lumex median. A ratio above 1 means Lumex took less time.

![32-bit byte reversal and consumer compile times](../../../benchmarks/utility/results/utility_comparison.svg)

## Strengths and weaknesses

- Choose `bit::byte_swap` for code that handles several integer widths. The measured shift masks apply only to 32-bit words. When decoding a little-endian field on a little-endian host, keep the original word.
- The read returns an independent value. For the integer in the example, the optional stores the value and its engagement state in the object. Neither the read nor the integer comparison needs a heap buffer.
- The caller still owns the buffer, its size and the wire format. An empty result does not distinguish a null source from a short field.
- Include `"lumex/core/utility/bit/LumexBit.hpp"` for byte operations alone. The full umbrella also brings in platform diagnostics and dump support. For mixed integer comparisons, C++20 offers `std::cmp_less_equal`. The Lumex comparison works from C++11.

See the [utility tests](https://github.com/ViNN280801/LumexLib/tree/34d4a50676ddf2e7ed6bdc255832b564fbb107c4/lumex/tests/core/utility) for memory reads, mixed numeric comparisons and bit operations.
