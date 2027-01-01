# LumexFilesystem for paths and file operations {#lumex_filesystem}

Use `lumex::path` to build and inspect names in memory. Use `lumex::filesystem` to query or change the filesystem. An operation returning `lumex::filesystem_result<T>` has two separate outcomes to check, the success of the call and the value it produced.

## Derive a report name without writing a file

This program reads the working directory once, builds a path to `data/run.01.csv` and replaces only the final extension. Neither file needs to exist. The program leaves the working directory and its contents unchanged.

```cpp
#include <iostream>
#include <string>

#include "lumex/core/filesystem/LumexFilesystem"

int
main ()
{
  auto const base = lumex::filesystem::current_path ();
  if (!base)
    {
      std::cerr << "Cannot read working directory, code "
                << base.error_code () << '\n';
      return 1;
    }

  lumex::path const input = base.value () / "data" / "run.01.csv";
  lumex::path report = input;
  report.replace_extension (".html");
  if (input.extension ().string () != ".csv")
    return 2;
  return report.filename ().string () == "run.01.html" ? 0 : 3;
}
```

The [API example](https://github.com/ViNN280801/LumexLib/blob/34d4a50676ddf2e7ed6bdc255832b564fbb107c4/lumex/examples/filesystem/example_filesystem.cpp) writes, copies, renames and lists files. The [staging example](https://github.com/ViNN280801/LumexLib/blob/34d4a50676ddf2e7ed6bdc255832b564fbb107c4/lumex/examples/filesystem/example_filesystem_workflow.cpp) copies a configuration file into a data directory. Run them with a private, empty temporary directory. On Windows choose an ASCII-only path because both examples pass narrow names directly to `std::ofstream`. They use the fixed subdirectories `lumex_fs_example` and `lumex_fs_workflow` respectively and recursively remove their contents.

## Build and pass paths

Link the compiled C++11 target on Windows or Linux with `target_link_libraries(app PRIVATE lumex::filesystem)`. For an installed package call `find_package(LumexLib REQUIRED)` first. In a selective build enable `LUMEX_BUILD_CORE`, `LUMEX_BUILD_FILESYSTEM`, `LUMEX_BUILD_UTILITY` and `LUMEX_BUILD_UNICODE` with their dependencies. The public aliases refer to `path` and `lumex_filesystem` under `lumex::core::filesystem::fs`.

- A path stores a `std::string` on both platforms. `native ()` returns a reference to it. `string ()` and `u8string ()` return copies. Avoid embedded zeros because system calls take zero-terminated names.
- Use `/` to join components and `+=` to append text literally. An absolute right operand can replace the base. An empty right operand or `"."` leaves it unchanged. Joining components does not constrain the result to a directory.
- Supply UTF-8 on Windows. Operations such as `file_size` validate the name before calling wide Windows APIs. Invalid UTF-8 gives `ERROR_INVALID_NAME` there. On Linux the same query passes the stored bytes to `stat`. Standalone wide-string conversion skips malformed input. Validate names before conversion if a change in spelling would matter.
- From C++17, when `LUMEX_HAS_STD_PATH_CONVERSION` is 1, `lumex::path` converts implicitly to and from `std::filesystem::path`. The conversion goes through wide strings on Windows and narrow strings on Linux.

## Check results before using them

`if (result)` tests `result.success ()`. On failure inspect `result.error_code ()`. Calling `value ()` still returns the stored object, which can be a default value. A zero file size alone cannot tell you whether the query succeeded. Error codes depend on the operation and may come from Win32, `errno` or the library.

| Operation | What to check |
| --- | --- |
| `exists (p)` | A false result can mean a missing name, a failed lookup or an invalid Windows name. |
| `create_directory (p)` | A successful `true` value means it created the directory. A successful `false` value means the directory already existed. |
| `create_directories (p)` | An empty path or any path for which `exists` is true gives success with `false`, even for an existing regular file. Check `is_directory (p)` if the type matters. |
| `directory_paths (p)` | A failed existence check gives `ENOENT` and a failed directory check gives `ENOTDIR`. Later enumeration errors can leave an empty or partial list with success. |
| `remove (p)` | A failed existence check normally gives success with `false`. Windows validates the name first and can clear the read-only attribute before trying deletion. |

For file streams, pass a closed `std::ifstream`, `std::ofstream` or `std::fstream` to `open_stream`. On Windows the function checks the name before checking whether the stream is open. It rejects malformed UTF-8. When `LUMEX_UTF8_FILE_NAME_WIDE_OPEN` is zero and `GetACP ()` differs from 65001, it also rejects valid names containing non-ASCII characters. Both cases set `failbit` and return `ERROR_INVALID_NAME`. With an accepted name, trying to open an already open stream sets `failbit` and returns `EBUSY`. Enabling stream exceptions can make `setstate` throw. Check subsequent reads, writes and close separately.

`copy_file` can overwrite its destination. `current_path (p)` changes the working directory for the process. Restrict `remove_all` to trees you own and keep directory links out of them. The recursive walk tests `is_directory`, which can follow a link into another tree. A failure can leave a partially removed tree.

## Comparison with existing solutions

The [filename benchmark](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/filesystem/README.md) starts with a prebuilt `lumex::path` or `std::string`. Lumex calls `filename ().string ()`, creating an intermediate path. The string version calls `find_last_of ('/')` and `substr`. Both return a fresh string. Each case cycles through four relative ASCII paths beginning with `data/` and ending in a CSV filename. The program checks all four names before timing each size. Construction of the inputs, encoding conversion and disk access are outside the measurement.

**Windows x64, clang-cl 21.1.7, Release.** Each time is the median over eight samples of 32768 extractions.

| Path bytes | Filename bytes | Lumex (ns/call) | String (ns/call) | Capacity on both sides (bytes) |
| ---: | ---: | ---: | ---: | ---: |
| 13 | 8 | 14.88 | 10.57 | 15 |
| 133 | 128 | 84.71 | 35.68 | 143 |

The last column shows the largest string capacity observed in the four checks per size. It can include inline storage and excludes the terminator, string object, input and temporary path. It gives no measure of live allocations or process memory.

The string version took less time at both sizes. It suits a format that guarantees a nonempty last component and uses only forward slashes. Lumex also recognizes backslashes during filename extraction, even on Linux. For `"data/"` Lumex returns `"data"`, and for `"."` it returns an empty path.

Compiling the same extraction in a consumer took a median of 699.81 ms with `LumexFilesystem` and 238.11 ms with the string helper. The six measured object builds per version used the same compiler with `/std:c++14 /O2 /MD`, excluding linking and the library build.

The [raw samples](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/filesystem/results/samples.csv) record each measurement. The [summary](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/filesystem/results/summary.md) divides the reference median by the Lumex median. A ratio above 1 means Lumex took less time.

![Filename extraction and consumer compile times](../../../benchmarks/filesystem/results/filesystem_comparison.svg)

## Strengths and weaknesses

- C++17 `std::filesystem` offers error-code overloads for many queries. Lumex packages the value and status together. Check the semantics before switching APIs. For example, `lumex::filesystem::equivalent` compares type and size, so different files can pass. Use a file identity check when deciding whether two paths refer to the same file.
- A C++11 caller can use the same UTF-8 spelling for streams on Linux and on Windows with wide stream support or the UTF-8 code page. Converting to wide text or copying a long component can allocate. The path object's size excludes any separately allocated character buffer.
- `directory_paths` collects a vector of owned paths. For one pass, use `lumex::directory_iterator` with a default-constructed end iterator. Copies share traversal state. Save the entry you need before advancing.
- Consumers compile path and result declarations, inline helpers and any enabled standard path conversions. The platform calls and directory traversal are compiled into the library. A consumer build with standard conversions enabled also includes `<filesystem>`.
