# LumexHardware for CPU features and rendering choices {#lumex_hardware}

Use `CPUVectorizationDetector` to report SIMD features and `HardwareCapabilities` to estimate whether a machine needs software rendering. If you already have the feature flags, you can format them without querying the machine again.

## Format a CPU feature list

This program checks the text for a machine with two features. The braces initialize every flag to false before the program sets the two it needs.

```cpp
#include <iostream>
#include <string>

#include "lumex/applied/hardware/LumexHardware"

namespace caps = lumex::applied::hardware::caps;

int
main ()
{
  caps::cpu_vectorization_info_t features{};
  features.supports_sse = true;
  features.supports_sse2 = true;

  std::string const text
      = caps::CPUVectorizationDetector::get_summary (features);
  std::cout << text << '\n';
  return text == "SSE, SSE2" ? 0 : 1;
}
```

The program prints `SSE, SSE2` and exits with code 0. The output is independent of the host CPU. `get_summary` reads the flags in a fixed order and returns an empty string if none are set. It leaves the input unchanged.

## Build and read live capabilities

The compiled target supports C++11 on Windows and Linux. For an installed package, call `find_package(LumexLib REQUIRED)` and `target_link_libraries(app PRIVATE lumex::hardware)`. For a selective source build, enable `LUMEX_BUILD_CORE`, `LUMEX_BUILD_APPLIED` and `LUMEX_BUILD_HARDWARE`. Keep logging, utility, unicode and their dependencies enabled.

Both detectors in `lumex::applied::hardware::caps` collect fresh data and log their findings. Allow for file logging and keep the returned snapshot if several parts of your application need it. The [hardware workflow](https://github.com/ViNN280801/LumexLib/blob/f509a52b9c77f0b01f2ea57857d157f318224619/lumex/examples/hardware/example_hardware_workflow.cpp) uses both detectors.

- `CPUVectorizationDetector::detect ()` fills the flags and the `supported_technologies` string. On x86 and x64 it reads CPUID. The AVX check includes XSAVE and OSXSAVE, but the detector does not read XCR0. Before dispatching to specialized code, check that the OS enables all the register state that code needs. Keep a baseline implementation for unknown capabilities.
- `HardwareCapabilities::detect_hardware ()` returns a `hardware_info_t` with CPU, RAM and adapter information. The `cpu_core_count` field uses `std::thread::hardware_concurrency ()` and falls back to 1 if that returns zero. Treat it as a concurrency hint. The CPU generation is an estimate based on the model name.

## Decide whether to change Qt settings

`HardwareCapabilities::should_use_software_rendering ()` collects its own hardware snapshot and logs its decision. Low memory, few CPU cores or an old CPU can each trigger a software recommendation. If you need to distinguish missing data from low resources, inspect the fields from `detect_hardware ()` and apply your own thresholds.

| Platform | How the detector looks for a discrete GPU | What can affect the result |
| --- | --- | --- |
| Windows | It checks DXGI adapters, their names, dedicated memory and unified memory support. | A failed adapter query can leave the discrete GPU flag clear. |
| Linux | It runs a shell pipeline that selects display adapters from `lspci` and excludes lines containing `Intel`. | A missing command, a restricted environment or the vendor filter can hide a GPU. The CPU and memory queries also need readable files under `/proc`. |

Call `HardwareCapabilities::apply_optimal_rendering_settings ()` only if the application owns the process environment, before Qt reads it. This function runs the decision again. A software recommendation requests `QT_QUICK_BACKEND=software` and `QSG_RENDER_LOOP=basic`, overwriting existing values. The other branch leaves existing settings intact. The function returns no status and ignores errors from the environment setters.

## Comparison with existing solutions

Use `std::thread::hardware_concurrency ()` alone to size a worker pool from a thread count hint. Use LumexHardware when a diagnostic also needs CPU feature names or a rendering recommendation. Query DXGI directly when the user needs to choose among individual Windows adapters.

## Strengths and weaknesses

The feature list and the flags come from the same snapshot. A diagnostic can show the exact flags it received, even on another machine. The rendering estimate is less precise. An empty GPU name or a zero memory reading can reflect a failed query, and the profile has no separate error code for each field.
