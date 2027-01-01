# LumexTemporary for scoped files and directories {#lumex_temporary}

Use `lumex_temporary::create_temp_directory` for a group of disposable files and `create_temp_file` for a single empty file. The returned object owns cleanup by path. **Keep the owner alive until you close every stream that uses that path.**

## Preview a scratch path

Use this check before deciding whether the selected root fits your application. It requires an absolute root and generates a candidate filename with a known prefix. It creates no files or directories and reserves no name. The creation functions generate their own names.

```cpp
#include <exception>
#include <iostream>
#include <string>

#include "lumex/core/temporary/LumexTemporary"

int
main ()
{
  try
    {
      auto const root = lumex_temporary::get_temp_directory_path ();
      if (!root.is_absolute ())
        return 1;

      std::string const name = lumex_temporary::generate_temp_name ("export");
      lumex::path const candidate = root / name;
      if (name.find ("export_") != 0 || candidate.filename ().string () != name)
        return 2;
      std::cout << name << '\n';
      return 0;
    }
  catch (std::exception const &error)
    {
      std::cerr << error.what () << '\n';
      return 3;
    }
}
```

The [file and directory example](https://github.com/ViNN280801/LumexLib/blob/34d4a50676ddf2e7ed6bdc255832b564fbb107c4/lumex/examples/temporary/example_temporary.cpp) creates both kinds of owner and writes a scratch file. The [export example](https://github.com/ViNN280801/LumexLib/blob/34d4a50676ddf2e7ed6bdc255832b564fbb107c4/lumex/examples/temporary/example_temporary_workflow.cpp) writes a CSV file inside a temporary directory. Its printed path is only useful while the directory still exists. On Windows use a private temporary directory with an ASCII-only path because both examples pass narrow names directly to `std::ofstream`.

Link the compiled C++11 target on Windows or Linux with `target_link_libraries(app PRIVATE lumex::temporary)`. For an installed package call `find_package(LumexLib REQUIRED)` first. In a selective source build enable `LUMEX_BUILD_CORE`, `LUMEX_BUILD_TEMPORARY`, `LUMEX_BUILD_ENVIRONMENT` and `LUMEX_BUILD_FILESYSTEM` with their dependencies. The public header defines the global aliases `lumex_temporary`, `temporary_directory` and `temporary_file` for the classes of the same names in `lumex::core::temporary::tmp`.

## Locate the base directory

`get_temp_directory_path ()` appends `Lumex` and a trailing native separator to the selected directory. The creation functions ensure the base exists and leave it in place after cleanup.

| Platform and environment | Selected directory |
| --- | --- |
| Windows | The system temporary path from `GetTempPathW` |
| Linux with a nonempty `APPIMAGE` | `TMPDIR` if defined, otherwise `/tmp` |
| Linux with an empty or unreadable `APPIMAGE` or none set | `HOME` |

An empty, missing or unreadable `HOME` in the last case throws `std::runtime_error`. On Windows a failed system lookup supplies an empty base to the join, which can yield a relative path. On Linux an empty `TMPDIR` in the AppImage case has the same effect. Use trusted, stable environment settings. The factories resolve the root again on each call.

## Create, use and clean up

1. Call `auto result = lumex_temporary::create_temp_directory ("export")`. The argument is a prefix. Supply a simple, trusted filename component without separators or a root. Empty prefixes select `tmp_dir` or `tmp_file` in the factories.
2. Test `result` before using `result.value ()`. On success check the owner's `is_valid ()` flag. This flag records ownership and the initial type check. It does not track later changes on disk.
3. Hold the result in a local variable. `result.value ().path ()` returns a reference into the owner. Copy the path before moving or destroying the owner if you need the spelling later. A path copy does not prolong ownership.
4. Close all streams before the owner goes out of scope. Destruction attempts file removal or recursive directory removal and discards the returned status. Moving transfers ownership and disables cleanup in the source. Move assignment first attempts to remove the destination's previous resource.
5. To keep the data, call `release ()` on the owner. It clears the flag without deleting the path. For checked cleanup, keep a path copy, release ownership and call `remove_temp_file` or `remove_temp_directory` yourself. Handle any failure, since the destructor will no longer retry.

Avoid constructing an owner directly from an existing path unless you intend to delete that resource. A matching file or directory is adopted wherever it resides. Keep links to other directories out of the tree because recursive removal can follow them.

## Interpret failures

Factories return `lumex::filesystem_result<T>`. Read `error_code ()` on failure. Root selection, allocation and random generator initialization can also throw.

| Code | Creation failure |
| --- | --- |
| `-1` | Could not prepare the base directory |
| `-2` | All 100 candidate names appeared to exist |
| `-3` | File creation failed to open the stream or the subsequent existence check failed |
| Other | Directory creation returned a filesystem error |

Only an observed name collision triggers another attempt. The file factory closes its stream before returning. The removal functions treat a failed existence check as success, return `-1` for the wrong type and otherwise propagate removal failures. Success alone cannot distinguish a missing entry from an inaccessible path.

## Comparison with existing solutions

The [directory lookup benchmark](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/temporary/README.md) compares `lumex_temporary::get_temp_directory_path ()` with a caller that combines the same public Lumex operations. On Windows both call `lumex::filesystem::temp_directory_path ()`, append `Lumex` and a trailing separator, and return a fresh `lumex::path`. The program sets `TMP` and `TEMP` to the same ASCII path of 14 bytes including its trailing separator and checks both absolute results before timing.

**Windows x64, clang-cl 21.1.7, Release.** Over eight samples of 16384 calls each, the median was 181.48 ns per lookup for the convenience function and 185.62 ns for the direct composition. This covers a successful Windows lookup and path assembly. Linux directory selection, name generation, collision checks, creation and cleanup were outside the measurement.

The 32 bytes on both sides are `sizeof (lumex::path)`, including inline storage. This excludes dynamic character buffers, intermediate values and environment storage. It gives no measure of live allocations or process memory.

Compiling a consumer that returns the path took a median of 705.42 ms with `LumexTemporary` and 699.02 ms with the direct composition. The six measured object builds per version used the same compiler with `/std:c++14 /O2 /MD`, excluding linking and the library build. The sample ranges overlapped for both runtime and compilation.

The [raw samples](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/temporary/results/samples.csv) record each measurement. The [summary](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/temporary/results/summary.md) divides the reference median by the Lumex median. A ratio above 1 means Lumex took less time.

![Temporary directory lookup and consumer compile times](../../../benchmarks/temporary/results/temporary_comparison.svg)

## Strengths and weaknesses

- Choose the convenience function to reuse the module's directory policy. Use `lumex::filesystem::temp_directory_path ()` directly if you need to check the system query's status or choose your own subdirectory.
- The factories check existence before a separate create or open call. They provide no exclusive reservation. Use a directory under your control. If another process can change its contents, choose a facility that creates and opens a file exclusively, such as `mkstemp` on Linux.
- Move-only owners support cleanup on normal scope exit and exception unwinding. They store a path and a flag. A long path can allocate additional character storage. No file handle stays open in the owner.
- Name generation uses a thread-local random engine and distribution, a shared atomic counter and a formatting stream. These costs are separate from the owner's object size. Recursive cleanup can hold lists of entries for several directory levels at once.
- Consumers compile the environment and filesystem headers and the result templates. The random generator, creation loops and cleanup functions are compiled into the library.
