# LumexTime for timestamps and elapsed time {#lumex_time}

Use `lumex_time::timestamp` to label an event and `lumex_timer` to measure an interval. The `get_timestamp_*` functions serve a different purpose. They can advance the returned number even when the system clock has not advanced by a whole unit.

## Time one operation and capture its report

The following program formats a local timestamp once. Passing `false` as the fourth argument to `measure_time` enables reporting regardless of the environment. The program checks that the operation ran once and the report reached the supplied stream. A short operation can take zero whole milliseconds.

```cpp
#include <sstream>
#include <string>

#include "lumex/core/time/LumexTime"

int
main ()
{
  using lumex::core::time::timer::measure_time;

  std::ostringstream report;
  std::string stamp;
  int calls = 0;
  bool const reported = measure_time (
      [&] ()
        {
          ++calls;
          stamp = lumex_time::timestamp ();
        },
      "format", report, false);
  if (!reported || calls != 1 || stamp.empty () || !report)
    return 1;
  return report.str ().find ("format: execution time: ") == 0 ? 0 : 2;
}
```

The [API example](https://github.com/ViNN280801/LumexLib/blob/34d4a50676ddf2e7ed6bdc255832b564fbb107c4/lumex/examples/time/example_time.cpp) shows formatting, numeric stamps and both reporting modes. The [workflow example](https://github.com/ViNN280801/LumexLib/blob/34d4a50676ddf2e7ed6bdc255832b564fbb107c4/lumex/examples/time/example_time_workflow.cpp) records a run label and times a loop.

Link the compiled target with `target_link_libraries(app PRIVATE lumex::time)` after `find_package(LumexLib REQUIRED)` for an installed package. In a selective source build enable `LUMEX_BUILD_CORE`, `LUMEX_BUILD_TIME`, `LUMEX_BUILD_ENVIRONMENT` and its dependencies. The API works from C++11. Windows uses `localtime_s` and Unix builds including Linux and macOS use `localtime_r`. The header exposes `lumex_time` and `lumex_timer` from the `clock` and `timer` namespaces under `lumex::core::time`.

## Choose a timestamp

| Call | Result |
| --- | --- |
| `get_current_datetime ()` | Local time formatted as `%d.%m.%Y_%H:%M:%S` |
| `timestamp (t, fmt)` | A `std::time_t` formatted with `std::put_time`. Defaults to now and `%Y%m%d-%H%M%S`. |
| `timestamp_ms (tp, fmt)` | A `std::chrono::system_clock::time_point`. Defaults to now and `%Y-%m-%d %H:%M:%S` with a decimal point and milliseconds appended. |
| `get_timestamp_ms ()` | A decimal string initially based on whole milliseconds since the system clock epoch, adjusted to increase on successive calls |

For `get_current_datetime (format)`, pass a non-null, zero-terminated format with complete directives. The accepted specifiers after `%` are `a A b B c d H I j m M p S U w W x X y Y Z %`. Use `%Y-%m-%d` in place of `%F`. Unsupported specifiers, zero output and text too long for the 128-byte buffer including the terminator produce an empty string. A failed local time conversion writes a diagnostic to `std::cerr` and continues with a zero-initialized `std::tm`. Caught exceptions also produce a diagnostic and an empty string.

`timestamp` and `timestamp_ms` try UTC if local time conversion fails. If both conversions fail, they return the decimal `time_t` value alone. The formatted text has no automatic zone marker. For times before the epoch, `timestamp_ms` can append a negative remainder.

The numeric suffixes are `ns`, `mcs` (microseconds), `ms`, `s`, `min`, `h`, `d`, `w`, `m` (30 days) and `y` (365 days). Each divisor has its own last value, initially zero, in a shared map protected by a mutex. If the new count is at most the last value, the function stores and returns the last value plus one. For example, two calls to `get_timestamp_y ()` in the same second can be one year apart numerically. Use the system clock directly for an actual epoch count. These strings provide no uniqueness across processes or restarts. A caught `std::exception` writes a diagnostic and returns an empty string.

## Control timing and output

- Call `start_timer ()`, then `stop_timer ()`, then `elapsed_time_ms ()`. The last call subtracts the stored endpoints. It does not read a running clock. Starting again replaces the start point.
- `measure_execution_time (callable, args...)` invokes the callable once, discards its return value and returns whole milliseconds as `long long`. Exceptions from the callable propagate.
- `measure_time (callable, message)` runs a callable with no arguments. By default it reports to `std::clog` only if `LUMEX_ENABLE_MEASURE_TIME_LOG` has a nonempty value. **Both `0` and `false` enable reporting.** The fifth argument selects a different variable. With the check enabled, a null name, an empty value or a failed read runs the callable without timing and returns `false`.
- When reporting, the function stops the timer before writing and flushing the stream. A `true` return means the reporting branch ran. Check the stream state separately. A throwing callable prevents the report, and stream exceptions can propagate. `LUMEX_MEASURE_TIME (expr)` supplies a label derived from the expression. Its two-argument form takes a custom label. Both use the default environment check.

## Comparison with existing solutions

The [formatting benchmark](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/time/README.md) supplies a fixed `std::time_t` and a prebuilt format string to each implementation. Both convert to local time and return a fresh `std::string`. `lumex_time::timestamp (t, fmt)` uses `std::put_time` in a new `std::ostringstream`. The reference uses `std::strftime` with a 64-byte local buffer and copies the result into a string.

The program sets the classic C++ locale, the C locale and `TZ=UTC0`. It checks both complete outputs for four instants, including leap day in 2000. Each sample cycles through those instants. The comparison excludes clock reads, conversion failures, numeric counters and logging.

**Windows x64, clang-cl 21.1.7, Release.** Each time is the median over eight samples of 8192 calls.

| Case | Format | Input bytes | Lumex (ns/call) | Strftime (ns/call) | Capacity on both sides (bytes) |
| --- | --- | ---: | ---: | ---: | ---: |
| `date` | `%Y%m%d` | 14 | 2406.66 | 172.60 | 15 |
| `date-time` | `%Y-%m-%d %H:%M:%S` | 25 | 1399.67 | 251.17 | 31 |

Input bytes include the 8-byte `std::time_t` and the format text. Capacity is the maximum returned string capacity across the four checks per format. Both counts exclude terminators. Capacity can include inline storage and excludes the string object, stream, calendar snapshot, formatting buffers and locale state. It gives no measure of live allocations or process memory.

The `std::strftime` version took less time for both formats. Lumex took longer for the shorter output in this run. Measure the format you intend to use before estimating cost from the output length.

Compiling a consumer that formats a supplied instant took a median of 685.62 ms with `LumexTime` and 246.39 ms with the reference header. The six measured object builds per version used the same compiler with `/std:c++14 /O2 /MD`, excluding linking and the library build.

The [raw samples](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/time/results/samples.csv) record each measurement. The [summary](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/time/results/summary.md) divides the reference median by the Lumex median. A ratio above 1 means Lumex took less time.

![Local timestamp formatting and consumer compile times](../../../benchmarks/time/results/time_comparison.svg)

## Strengths and weaknesses

- Use `timestamp` for an owned label without choosing a buffer size. For a frequently repeated format with a known size limit, consider `std::strftime`. Reserve room for the terminator and check the return value. The benchmark treats a zero return as a failure.
- The stopwatch stores two `std::chrono::high_resolution_clock` time points and a flag. It measures elapsed clock time, including any wait inside the callable. The clock can vary by implementation. Choose `std::chrono::steady_clock` directly when monotonicity is required or a finer duration type when submillisecond measurements matter.
- String formatting can allocate for both the stream buffer and the returned text. The numeric functions retain map storage between calls and share a lock across units. Neither cost appears in `sizeof (lumex_timer)`.
- A consumer compiles the environment and utility headers and instantiates the measurement templates for the callable types it uses. The clock conversions, stopwatch methods and report writer are compiled separately into the library.
