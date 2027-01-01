# LumexException for handling failed calls {#lumex_exceptions}

Use [LumexException](LumexException) to report a failed call and return a default value, or throw a typed exception when the caller needs to decide how to recover. Stack capture and crash reporting have separate costs and side effects.

## Keep a failed lookup local

Suppose a callback returns a positive channel number and zero always means unavailable. The wrapper can use zero as the fallback. This example checks both paths without installing a reporter or enabling crash handling.

```cpp
#include <stdexcept>

#include "lumex/core/exceptions/LumexException"

namespace
{
int
channel (int index)
{
  if (index != 0)
    throw std::out_of_range ("no such channel");
  return 7;
}
}

int
main ()
{
  using lumex::core::exceptions::Wrapper::exception_wrapper;

  int const first = exception_wrapper ("Lookup", "Unknown failure", channel, 0);
  int const other = exception_wrapper ("Lookup", "Unknown failure", channel, 1);
  return first == 7 && other == 0 ? 0 : 1;
}
```

The program exits successfully and writes `Lookup. Reason: no such channel` to standard error. If zero is a valid channel, use a typed error or an explicit result type so that the caller can distinguish failure.

## Build and choose the error policy

Link the compiled target with `target_link_libraries(app PRIVATE lumex::exceptions)`. For an installed package call `find_package(LumexLib REQUIRED)` first. In a selective source build enable `LUMEX_BUILD_CORE` and `LUMEX_BUILD_EXCEPTIONS` with `environment`, `filesystem`, `string`, `string_view`, `time`, `utility` and their dependencies. The public API works from C++11 on Windows and Linux with C++ exceptions enabled.

`Wrapper::exception_wrapper` in `lumex::core::exceptions` takes two message strings, a callable and its arguments. It returns the callable's result on success. The result type must be `void` or default-constructible. A reference result cannot supply the fallback.

| Failure in the call | Report | Result after reporting |
| --- | --- | --- |
| A `std::exception` or derived type | First message plus `. Reason: ` and `what ()` | Value-initialized result, or return for `void` |
| Any other C++ exception | Second message alone | Same fallback |

`Wrapper::set_safe_call_reporter` installs a shared function pointer taking `char const *`. Copy the text during the callback if you need it later. Passing `nullptr` restores standard error. If the reporter throws, the wrapper falls back to standard error. Make the reporter safe for concurrent calls. The wrapper leaves any work completed before the exception in place.

`LUMEX_SAFE_CALL (expr)` builds messages with the function, file and line. Use `LUMEX_SAFE_CALL_MSG (expr, known, unknown)` to choose the text. Message creation and argument evaluation before entry, and fallback construction after the catch, are outside the protected call. The reporting helpers are `noexcept`, so an exception escaping standard error output can terminate the process.

## Keep a typed error and its trace

[The sequence example](https://github.com/ViNN280801/LumexLib/blob/34d4a50676ddf2e7ed6bdc255832b564fbb107c4/lumex/examples/exceptions/example_exceptions_workflow.cpp) uses `LUMEX_DEFINE_EXCEPTION (ExampleSequenceAbort, lumex_base_exception)`. Catch the derived type by const reference to handle that failure alone, or catch `lumex_base_exception const &` to handle the family. The base derives from `std::exception`. Its `what ()` points into its own message string. Copy the text if it must outlive the exception.

Construction captures a trace with `lumex_stacktrace::current (1)`. `get_stack_trace ()` copies the saved trace. [The stack trace example](https://github.com/ViNN280801/LumexLib/blob/34d4a50676ddf2e7ed6bdc255832b564fbb107c4/lumex/examples/exceptions/example_exceptions.cpp) also captures a fresh trace and formats it. Treat frame counts and symbol names as diagnostics. Both backends use a buffer of 128 addresses.

- On Windows, capture can initialize the process DbgHelp symbol session. If symbol initialization fails, the trace can be empty.
- On Linux, the default maximum depth wraps when the implementation adds the skipped frames to it. The saved trace can be empty even on a deep stack. For a fresh capture at the current call site, use an explicit depth such as `lumex::core::exceptions::stacktrace::lumex_stacktrace::current (0, 32)`. This cannot recover the original throw site.

## Decide which diagnostics may run

`to_stderr ()` prints the type and message. `to_crash_report ()` attempts to create and lock a `crashes` directory beside the executable and append a timestamp, message and frame descriptions to a report file. It returns no write status. Check the destination and permissions before relying on reports. The `LUMEX_EXCEPTION_HANDLE_BEGIN` and `LUMEX_EXCEPTION_HANDLE_END` macros handle exceptions locally and can write these reports.

The separate `lumex_crash_handler::instance ().initialize ()` affects the process. Leave crash policy to the application.

- On Windows, initialization prepares a directory. It does not install an unhandled exception filter. On non-MinGW Windows builds the begin macro installs an SEH translator for the calling thread. The translator calls the minidump handler, which can display a message box, then terminates the process.
- On Linux, initialization requires `HOME`, prepares a directory, attempts to enable core dumps and installs handlers for `SIGSEGV`, `SIGABRT`, `SIGFPE` and `SIGILL`. On a crash the handler can invoke `sudo` to change the system-wide core file pattern and re-raises the signal with its default action. A dump is not guaranteed.

## Comparison with existing solutions

The [lookup benchmark](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/exceptions/README.md) calls a potentially throwing function through a pointer. One path uses `Wrapper::exception_wrapper`, the other a local `try` block with two catch clauses. Both receive the same two prepared messages. Both return zero after reporting an error. Every timed call succeeds. The function takes a 32-bit index from 0 through 255 and returns that index plus one. The benchmark checks all 256 answers first.

**Windows x64, clang-cl 21.1.7, Release.** Over eight samples of 1048576 calls each, the median per successful lookup was 1.83 ns for Lumex and 2.05 ns for the local block. The sample ranges overlapped. Both times include indirect calls and result accumulation. Throwing, reporting, stack capture and crash handling were outside this measurement.

The 64 bytes on each side count the same two shared `std::string` objects by `sizeof`. This excludes external character storage, function pointers, stack frames and exception handling machinery. The count gives no measure of live allocations or process memory.

Compiling a consumer function with `LumexExceptionWrapper.hpp` and the wrapper instantiation took a median of 323.52 ms. The local version took 299.94 ms. The six measured object builds per version used the same compiler with `/std:c++14 /O2 /MD`, excluding linking and the library build.

The [raw samples](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/exceptions/results/samples.csv) record each measurement. The [summary](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/exceptions/results/summary.md) divides the reference median by the Lumex median. A ratio above 1 means Lumex took less time.

![Successful exception wrapper calls and consumer compile times](../../../benchmarks/exceptions/results/exceptions_comparison.svg)

## Strengths and weaknesses

- The wrapper centralizes reporting for callbacks where a default value has a clear meaning. Local catch clauses allow different recovery actions and preserve the option to rethrow.
- A typed exception owns a string and a vector of trace entries. `sizeof` excludes their dynamic storage. Copying the trace can allocate. Both capture and `get_stack_trace ()` are `noexcept`, so allocation failure inside them can terminate the process.
- Reports can contain source paths, messages and stack details. A process dump can also contain application data. Choose a suitable destination and access policy before enabling these facilities.

See the [exception tests](https://github.com/ViNN280801/LumexLib/tree/34d4a50676ddf2e7ed6bdc255832b564fbb107c4/lumex/tests/core/exceptions) for wrapper behavior, typed errors and trace handling.
