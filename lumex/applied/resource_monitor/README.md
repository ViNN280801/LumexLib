# LumexResourceMonitor for process and system usage {#lumex_resource_monitor}

Use `total` to combine samples you already have, `LumexProcessMonitor` to query processes on demand and `LumexResourceMonitor` to log CPU and memory usage in the background.

## Add two samples with missing data

Suppose a report has resident memory for two processes and private memory for only the first. Neither process has a CPU percentage yet. This program builds both records in memory without inspecting a process or starting a worker.

```cpp
#include <cstdint>
#include <iostream>
#include <vector>

#include "lumex/applied/resource_monitor/LumexResourceMonitor"

namespace samples = lumex::applied::resource_monitor::process;

int
main ()
{
  std::vector<samples::process_usage_t> rows (2);
  rows[0].resident_bytes = 1024;
  rows[0].private_bytes = std::uint64_t{ 512 };
  rows[1].resident_bytes = 2048;

  auto const sum = samples::total (rows);
  std::cout << sum.process_count << " processes, " << sum.resident_bytes
            << " resident bytes\n";
  if (sum.cpu_percent || sum.private_bytes)
    return 1;
  return sum.process_count == 2U && sum.resident_bytes == 3072U ? 0 : 2;
}
```

The program prints `2 processes, 3072 resident bytes` and exits with code 0. Each record starts with `process_count` equal to 1. The sum has PID 0 and an empty `members` list.

| Field | How `total` combines records |
| --- | --- |
| `resident_bytes`, `cpu_time`, `process_count` | Adds the values. An empty input gives zero for each. |
| `cpu_percent` | Adds the known shares and caps the result at 100. The field stays empty if all shares are missing. |
| `private_bytes` | Adds the values only for a nonempty input where every record has a value. |

Use records from disjoint groups over the same interval. Adding a child separately to a tree that already includes it counts the child twice. Even with disjoint groups, resident memory can count shared pages more than once.

## Build and sample a process

The compiled target supports C++11 on Windows and Linux. For an installed package, call `find_package(LumexLib REQUIRED)` and `target_link_libraries(app PRIVATE lumex::resource_monitor)`. For a selective source build, enable `LUMEX_BUILD_CORE`, `LUMEX_BUILD_APPLIED` and `LUMEX_BUILD_RESOURCE_MONITOR`. Keep expected, filesystem, logging, optional, string_view, time, unicode and their dependencies enabled.

1. Keep one `samples::LumexProcessMonitor` for the sampling interval. Call `sample (pid, false)` for the process alone. The default `sample (pid)` includes descendants. To list the members of a multi-process sum, use `sample (pid, true, true)`.
2. Check `has_value ()` on the result. On failure, `error ()` describes the top process query. Handle `not_found` if it exited, `access_denied` if the caller lacks permission, `read_failed` for other read errors and `unsupported` where no process backend exists. A successful tree sample can omit unreadable or exited children.
3. Sample again after the work of interest. For each process the first reading establishes a baseline. A later reading can report `cpu_percent` as a share of all logical processors. Check the optional before using it. A changed start time for the same PID starts a new baseline. In a tree, only members with known shares contribute to the percentage.

Use `sample_by_name` for an executable name. By default, a matching descendant already included in a matching tree contributes once. The result can be empty if no matching process could be sampled. For a long-lived monitor, `forget_exited ()` removes saved baselines for processes that are gone.

## Log usage in the background

The [monitoring workflow](https://github.com/ViNN280801/LumexLib/blob/f509a52b9c77f0b01f2ea57857d157f318224619/lumex/examples/resource_monitor/example_resource_monitor_workflow.cpp) starts a worker, samples the calling process and can write logs. Decide in the application whether to enable logging. Calling `LumexResourceMonitor::start_if_enabled` starts the system sampler without consulting an application setting. Use `start_with_watch_list` to include process IDs or executable names in the log.

Choose a writable directory. The sampler attempts to create it. After a two-second startup delay the worker opens a dated log for append and takes a CPU baseline. The start call returns no success flag. If the log cannot be opened, the worker reports the error through logging and exits. A failed baseline also ends the worker.

The worker waits one polling interval before each sample. The default is ten seconds, also used for nonpositive intervals. A failed CPU reading skips that entry. Stopping the worker during startup or the first interval can leave you with no samples.

Only one sampler can run per process. A second start is ignored until `LumexResourceMonitor::stop ()` wakes and joins the worker. Call `stop ()` before shutdown, before changing settings and before retrying a failed start.

## Comparison with existing solutions

Use native Windows process counters or Linux `/proc` files when you need a specific operating system metric. LumexResourceMonitor handles the interval calculation and tree aggregation on both systems. The underlying counters still differ. Windows uses `WorkingSetSize` and `PrivateUsage` for resident and private bytes. Linux uses `VmRSS` and `RssAnon` when available.

## Strengths and weaknesses

The same record represents a process or a group, and a missing CPU share can be distinguished from zero. A group percentage can cover only part of the group. Use the breakdown to check which processes contributed before reporting it as a complete measurement.
