# LumexReflection for enum labels and field names {#lumex_reflection}

Use [LumexReflection](LumexReflection) to keep an enum, its labels and its list of values in one declaration. The same umbrella provides expression diagnostics. Enable field reflection separately to write simple aggregates as JSON.

## Display a status code

Here a device reports 0, 5 or 6. The gap in the numbering makes an integer loop over the range unsuitable. Iterate over `StageValues` to list the supported states and use `to_string` to display a received value.

```cpp
#include <cstdint>
#include <cstring>

#include "lumex/core/reflection/LumexReflection"

LUMEX_DEFINE_REFLECTED_ENUM (Stage, std::uint8_t, (Idle), (Busy, 5), (Done))

int
main ()
{
  if (StageSize != 3 || StageValues[1] != Stage::Busy)
    return 1;
  Stage const received = static_cast<Stage> (6);
  if (std::strcmp (to_string (received), "Done") != 0)
    return 1;
  Stage const missing = static_cast<Stage> (1);
  return std::strcmp (to_string (missing), "<Unknown>") == 0 ? 0 : 1;
}
```

The program succeeds if the metadata, a valid label and the fallback all match. [The enum example](https://github.com/ViNN280801/LumexLib/blob/34d4a50676ddf2e7ed6bdc255832b564fbb107c4/lumex/examples/reflection/example_reflection.cpp) also prints the first and last values. [The valve example](https://github.com/ViNN280801/LumexLib/blob/34d4a50676ddf2e7ed6bdc255832b564fbb107c4/lumex/examples/reflection/example_reflection_workflow.cpp) shows the difference between a display label and an expression diagnostic.

## Build and use the generated names

Link the header-only target with `target_link_libraries(app PRIVATE lumex::reflection)`. For an installed package call `find_package(LumexLib REQUIRED)` first. In a selective source build enable `LUMEX_BUILD_CORE`, `LUMEX_BUILD_REFLECTION` and `LUMEX_BUILD_UTILITY` with its dependencies. Enums, diagnostics and registered fields work from C++11 on Windows and Linux.

- Supply 1 to 16 parenthesized entries. Each is a name or a name and an explicit integer value. Use distinct values because the generated switch needs a unique case for each label.
- `StageFirst` and `StageLast` follow declaration order. `StageSize` counts entries. `StageValues` is a constant `std::array`. Generic code can call `lumex_enum_values (received)` to get an array by value.
- The default `to_string` returns a pointer to a string literal. Unlisted values return `"<Unknown>"`. For a custom mapping, use `LUMEX_DEFINE_REFLECTED_ENUM_TO_STRING` with a list macro that expands to consecutive calls such as `ENTRY(Idle, "Ready") ENTRY(Busy, "Working")`. Entries omitted from that mapping also use the fallback.
- For a nested enum before C++17, put `LUMEX_DEFINE_REFLECTED_ENUM_STORAGE (Owner, Stage)` in one source file after the class definition if you take the address of a companion constant or bind it to a reference.

`LUMEX_VARINFO (expr)` evaluates the expression once and returns a diagnostic string. It can include a value, type, size, address, file name and line number. Review that information before logging it. Use the enum label for a short display name. Diagnostic formatting can allocate and its text depends on the compiler and call site.

## Write aggregate fields as JSON

The [field example](https://github.com/ViNN280801/LumexLib/blob/34d4a50676ddf2e7ed6bdc255832b564fbb107c4/lumex/examples/reflection/example_field_reflection.cpp) serializes a run with a nested point, a vector, a custom volume conversion and an optional note. To use that interface in an installed application, supply your own nlohmann/json headers. The reflection target exports neither the feature macro nor a JSON include directory.

```cmake
find_package(LumexLib REQUIRED)
find_package(nlohmann_json 3 REQUIRED)
target_link_libraries(app PRIVATE lumex::reflection nlohmann_json::nlohmann_json)
target_compile_definitions(app PRIVATE LUMEX_WITH_FIELD_REFLECTION)
```

1. Define a simple aggregate that supports empty brace initialization, with up to 32 public data members and no base classes, bit-fields, reference members or built-in array members.
2. For a type `Point` with members `x` and `y`, put `LUMEX_DEFINE_FIELD_NAMES (Point, x, y);` in its namespace after its definition and before first use. The compiler checks the names and count. The order is yours to match to the declaration. An empty aggregate needs no registration.
3. Use `lumex::core::reflection::field_reflection::to_json (point)`. The result is a `nlohmann::json` object with keys `x` and `y`. Empty optional fields are omitted. A field with its own nlohmann conversion uses that conversion before recursive aggregate handling. Allocation and conversion errors can propagate.

Registration takes precedence over compiler discovery. Without registration, field count works from C++11, indexed `get<I>` from C++14 for supported layouts and automatic names from C++20 when `LUMEX_FIELD_REFLECTION_HAS_NAMES` is true. In C++14, register an aggregate containing optional members before using indexed access. A nonempty aggregate that needs names for `names_as_array` or JSON and has no source of names fails at compile time. This also applies to nested aggregates.

## Comparison with existing solutions

The [label benchmark](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/reflection/README.md) compares the generated `to_string` for the three states above with a hand-written switch. Both return identical text for known states and `"<Unknown>"` for other codes. The program checks every label for all 256 possible input bytes before timing. It then repeats `0, 1, 5, 4, 6, 255, 0, 7`, with half the lookups hitting the fallback.

**Windows x64, clang-cl 21.1.7, Release.** Over eight samples of 1048576 lookups each, the median was 2.00 ns per generated lookup and 2.04 ns per manual lookup. The sample ranges overlapped. Both times include indexing, indirect calls and accumulation of the first character of each label. Listing values, formatting diagnostics and reflecting aggregate fields were outside the measurement.

Both versions return a borrowed `char const *` without allocating a string. The 8 bytes count only that pointer. They exclude the literals, input array and any emitted metadata such as `StageValues`. Pointer size gives no measure of heap or process memory.

Compiling a byte-to-label function took a median of 191.96 ms with `LumexReflectedEnum.hpp` and 19.54 ms with the manual enum and switch. The Lumex declaration also generates companion constants and a function to enumerate values. The six measured object builds per version used the same compiler with `/std:c++14 /O2 /MD`, excluding linking and dependency builds.

The [raw samples](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/reflection/results/samples.csv) record each measurement. The [summary](https://github.com/ViNN280801/LumexLib/blob/release/v2.1.0.0/benchmarks/reflection/results/summary.md) divides the reference median by the Lumex median. A ratio above 1 means Lumex took less time.

![Sparse enum label lookup and consumer compile times](../../../benchmarks/reflection/results/reflection_comparison.svg)

## Strengths and weaknesses

- Use the macro when the label mapping and the list of valid values must stay in sync. A hand-written switch can also label a third-party enum.
- Explicit values and gaps need no extra indexing scheme. Changing an identifier also changes its default label. Supply custom strings when labels must remain stable.
- The enum macro declares a new type and limits the number of entries. For a larger or existing enum, a separate mapping gives the caller control over aliases and storage.
- Registered aggregates work across language modes. Keeping the registration in declaration order requires care when reordering members.

See the [reflection tests](https://github.com/ViNN280801/LumexLib/tree/34d4a50676ddf2e7ed6bdc255832b564fbb107c4/lumex/tests/core/reflection) for nested enums, diagnostics and aggregate handling.
