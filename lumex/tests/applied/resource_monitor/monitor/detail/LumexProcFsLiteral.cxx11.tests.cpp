#include <type_traits>

#include <gtest/gtest.h>

#include "lumex/applied/resource_monitor/monitor/LumexResourceMonitor.hpp"
#include "lumex/applied/resource_monitor/monitor/detail/LumexProcFs.hpp"

using monitor_t
    = lumex::applied::resource_monitor::monitor::LumexResourceMonitor;
static_assert (std::is_empty<monitor_t>::value
                   && std::is_trivially_destructible<monitor_t>::value,
               "sampling state belongs to the service");
static_assert (!std::is_default_constructible<monitor_t>::value,
               "only the static interface is public");

TEST (LumexProcFsLiteralTest, EmptySampleStartsAtZero)
{
  namespace detail = lumex::applied::resource_monitor::monitor::detail;
  constexpr detail::proc_stat_cpu_t cpu{};
  constexpr detail::proc_meminfo_t memory{};
  static_assert (cpu.total == 0 && cpu.idle == 0, "CPU counters");
  static_assert (memory.total_bytes == 0 && memory.available_bytes == 0,
                 "memory counters");
  static_assert (std::is_trivially_destructible<decltype (cpu)>::value,
                 "CPU sample");
  static_assert (std::is_trivially_destructible<decltype (memory)>::value,
                 "memory sample");
  EXPECT_EQ (cpu.idle, cpu.total);
  EXPECT_EQ (memory.available_bytes, memory.total_bytes);
}
