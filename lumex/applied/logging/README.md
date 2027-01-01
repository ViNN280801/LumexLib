# LumexLogging for console and file diagnostics {#lumex_logging}

Use `LumexLogging` when a message should appear on the console and in a log file. Every level, including `Debug`, attempts both writes. If a message should stay out of the log, filter it before calling the logger.

## Preview a warning without writing a log

An importer reports skipped rows. This program keeps messages at or above `Warning` and builds the message body with the same `stringify` function the logger uses. The threshold belongs to the application.

```cpp
#include <iostream>
#include <string>

#include "lumex/applied/logging/LumexLogging"
#include "lumex/core/string/LumexString"

using level = lumex::applied::logging::log::LumexLogLevel;

static std::string
preview (level severity, int row)
{
  if (severity < level::Warning)
    return {};
  return lumex::core::string::utility::stringify ("Skipped row ", row);
}

int
main ()
{
  if (!preview (level::Success, 3).empty ())
    return 1;
  auto const message = preview (level::Warning, 7);
  if (message != "Skipped row 7")
    return 2;
  std::cout << message << '\n';
}
```

The program prints `Skipped row 7`. To record that warning in an application, call `LumexLogging::warning ("import", "Skipped row ", 7)`. The first argument names the module. The remaining arguments are streamed in order, so include any spaces or punctuation you need.

## Build and route messages

The compiled library supports C++11 on Windows and Unix systems including Linux. For an installed package, use `find_package(LumexLib REQUIRED)` and `target_link_libraries(app PRIVATE lumex::logging)`. The target links `lumex::environment`, `lumex::filesystem`, `lumex::string` and `lumex::time` publicly. For a selective source build enable `LUMEX_BUILD_APPLIED`, `LUMEX_BUILD_LOGGING`, `LUMEX_BUILD_CORE` and the required Core modules.

| Calls in order of increasing severity | Console stream | File |
| --- | --- | --- |
| `debug`, `info`, `success`, `warning` | `std::clog` | Append to the default log |
| `error`, `critical` | `std::cerr` | Append to the default log |

Console records include ANSI color codes even when redirected. The file receives a timestamp, level, module and message without the logger's color codes. The `lumWarning` macro forwards to `warning`. Its `lumWarningFL` variant adds the source file and line to the message, which can expose a build path in both destinations.

## Locate the file and check a write

To group logs by application, call `LumexLogging::set_app_name ("Importer")` once before starting worker threads. The setter modifies shared state without locking. Even a call to `LumexLogging::get_logs_directory ()` attempts to create the directory.

| Platform | Default directory | With the name `Importer` |
| --- | --- | --- |
| Windows | `logs` beside the executable | `logs/Importer` beside the executable |
| Unix with `HOME` set | `$HOME/.local/share/logs` | `$HOME/.local/share/Importer/logs` |

On Unix, when `HOME`, `APPIMAGE` and `XDG_DATA_HOME` are all nonempty, `XDG_DATA_HOME` replaces `$HOME/.local/share`. A missing or empty `HOME` triggers a diagnostic and a fallback to the current or temporary directory.

The first timestamped write initializes a suffix that later writes reuse. The default filename is `log_<timestamp>.log`. The level helpers return `void`, so a console message alone cannot confirm that the file was writable.

For a separate file record, check the boolean result of `LumexLogging::to_file ("import", level::Warning, "import", "Skipped row 7", false)`. Passing `false` appends to `import.log` without a timestamp in its name. A failed open reports an error to `std::cerr`. The return value checks the stream after flushing, before close. The [logging workflow](https://github.com/ViNN280801/LumexLib/blob/f509a52b9c77f0b01f2ea57857d157f318224619/lumex/examples/logging/example_logging_workflow.cpp) changes the application name and writes actual logs.

## Comparison with existing solutions

Use `std::clog` directly for a console-only diagnostic. Choose `lumex::logging` for fixed console routing and automatic file output. The separate `lumex::logger` target provides `LumexLogger` for applications that change logging levels through a trigger file.

## Strengths and weaknesses

- One call adds a timestamp, severity and module to both destinations. The six levels include `Success` between `Info` and `Warning`.
- Each record opens, appends, flushes and closes the file on the calling thread. Filter frequent events before constructing expensive arguments.
- The console and file writes take the mutex separately. Concurrent messages can appear in different orders in the two destinations.
