# LumexEnvironment for process settings {#lumex_environment}

Use `lumex_environment::get` when an empty setting means something different from a missing one. The returned `EnvResult` owns the value, so a later change to the environment leaves the snapshot intact.

## Read a feature flag

This program sets a flag to `"0"` in its own process. The variable exists and contains text, but the flag evaluates to false. The program checks all three answers and requests removal before exit.

```cpp
#include <string>

#include "lumex/core/environment/LumexEnvironment"

namespace env = lumex::core::environment::env;

int
main ()
{
  char const *const key = "LUMEX_EXAMPLE_TRACE";
  if (!lumex_environment::set (key, "0"))
    return 1;

  auto const saved = lumex_environment::get (key);
  bool const has_text = env::is_env_set (key);
  bool const enabled = lumex_environment::is_truthy (key);
  if (!lumex_environment::set (key, nullptr))
    return 2;
  return saved && saved.value == "0" && has_text && !enabled ? 0 : 3;
}
```

Run the example as a separate program. It overwrites any inherited value of `LUMEX_EXAMPLE_TRACE` in that process. The [API example](https://github.com/ViNN280801/LumexLib/blob/34d4a50676ddf2e7ed6bdc255832b564fbb107c4/lumex/examples/environment/example_environment.cpp) also shows the singleton, defaults and conditional writes. The [session example](https://github.com/ViNN280801/LumexLib/blob/34d4a50676ddf2e7ed6bdc255832b564fbb107c4/lumex/examples/environment/example_environment_workflow.cpp) checks for nonempty text to enable verbose output.

## Build and choose a read operation

The compiled target supports C++11 on Windows and POSIX systems including Linux and macOS. For an installed package, call `find_package(LumexLib REQUIRED)` and `target_link_libraries(app PRIVATE lumex::environment)`. In a selective build enable `LUMEX_BUILD_CORE`, `LUMEX_BUILD_ENVIRONMENT` and `LUMEX_BUILD_UTILITY` with its dependencies. The public header exposes `lumex_environment` as an alias for `lumex::core::environment::env::lumex_environment`.

| Value at the time of the call | `has` | `env::is_env_set` | `is_truthy` or `env::is_env_truthy` |
| --- | --- | --- | --- |
| Missing or read failed | false | false | false |
| Empty string | true | false | false |
| `"0"`, `"false"`, `"FALSE"` | true | true | false |
| `"no"`, `"off"`, `" false "` | true | true | true |

The truth test uses bytewise `std::tolower` and leaves whitespace in place. For a setting that accepts only a fixed list of values, read once and validate `result.value` yourself. Each predicate performs its own lookup. `get_or (key, fallback)` and `result.get_value_or (fallback)` use the fallback on any failed read and preserve a successfully read empty string.

## Handle errors and updates

Test the result directly or inspect `success` before using `value`. A successful read sets `error_code` to zero. A null name gives `-1` on both platforms. Names and values use zero-terminated strings.

- **Windows.** Supply UTF-8 names and values. The wide API reports a missing variable as `ERROR_ENVVAR_NOT_FOUND`. An empty name gives `ERROR_INVALID_PARAMETER`, an invalid UTF-8 name gives `ERROR_INVALID_NAME` and a failed conversion of the returned text gives `ERROR_NO_UNICODE_TRANSLATION`. The buffer limit is 32767 wide units including the terminator. Exceeding it or outgrowing all four read buffers gives `ERROR_BUFFER_OVERFLOW`. Buffer allocation failure gives `ERROR_NOT_ENOUGH_MEMORY`.
- **POSIX.** The value is copied as bytes. The codes are `-1` for an empty name, `-2` for a missing value, `-3` for more than 32767 bytes excluding the terminator and `-4` for a failed copy.

`set (key, value)` replaces the current value by default. With `overwrite` set to `false`, a successful lookup leaves the value untouched and returns `true`. **Any** failed lookup allows the write attempt. A null value requests removal regardless of `overwrite`. Check the boolean result for failure. POSIX builds with `_POSIX_C_SOURCE >= 200112L` use `setenv` and `unsetenv`. The `putenv` fallback sets an empty value on removal and retains the allocated assignment strings.

## Comparison with existing solutions

The [lookup benchmark](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/environment/README.md) compares `lumex_environment::get_or` with a native Windows adapter. Both take a mutex, convert the same 16-byte UTF-8 key, call `GetEnvironmentVariableW` and return an owned UTF-8 string. On a miss both return `"fallback"`. Lumex copies the value from an `EnvResult`. The adapter builds the result directly and skips retries if the value grows. The program checks both results before timing and holds each setting stable throughout the single-threaded run.

**Windows x64, clang-cl 21.1.7, Release.** Each time is the median over eight samples of 16384 reads. Both implementations returned the same text and capacity for each case.

| Setting | Lumex (ns/read) | Native (ns/read) | Capacity (bytes) |
| --- | ---: | ---: | ---: |
| 8 ASCII bytes | 1457.66 | 1417.91 | 15 |
| 128 ASCII bytes | 1747.11 | 1530.56 | 143 |
| Missing | 3418.73 | 3390.36 | 15 |

The native adapter took less time for the 128-byte value. The sample ranges overlapped for short and missing values. Capacity comes from the returned string checked before timing. It can include inline storage and excludes the terminator, string object, intermediate copies, wide buffers and environment storage. It gives no measure of live allocations or process memory.

Compiling a consumer that returns the setting or fallback took a median of 686.25 ms with Lumex and 491.79 ms with the adapter. The six measured object builds per version used the same compiler with `/std:c++14 /O2 /MD`, excluding linking and the library build.

The [raw samples](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/environment/results/samples.csv) record each measurement. The [summary](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/environment/results/summary.md) divides the reference median by the Lumex median. A ratio above 1 means Lumex took less time.

![Environment lookup and consumer compile times](../../../benchmarks/environment/results/environment_comparison.svg)

## Strengths and weaknesses

- Choose `get` if a read error needs attention. Choose `get_or` when a default is appropriate for every failed lookup. On Windows read and write through the same API family. The C runtime can keep a separate environment copy, and `std::getenv` returns a borrowed pointer.
- The singleton serializes individual operations through the same instance, including the conditional lookup and write. Separate calls can observe different values. Coordinate other users of the process environment, especially direct POSIX writes.
- `EnvResult` stores a string, a success flag and an integer. Its object size excludes any separately allocated characters. A Windows read can hold the wide name, a temporary wide buffer and the UTF-8 result at once. `is_truthy` also makes a lowercase copy. Singleton initialization and string operations can throw.
- A consumer compiles the public declarations, inline result helpers, utility headers and, on Windows, `windows.h`. The platform lookup and conversion code is compiled into the library separately.
