#include <type_traits>

#include <gtest/gtest.h>

#include "lumex/applied/resource_monitor/process/detail/LumexProcessDetail.hpp"

TEST (LumexProcessLiteralTest, EmptyLinkHasNoProcess)
{
  namespace detail = lumex::applied::resource_monitor::process::detail;
  constexpr detail::process_link_t link{};
  constexpr detail::proc_pid_status_t status{};
  static_assert (link.pid == 0 && link.parent_pid == 0, "process identifiers");
  static_assert (std::is_trivially_destructible<decltype (link)>::value,
                 "process link");
  static_assert (std::is_trivially_destructible<decltype (status)>::value,
                 "process status");
  EXPECT_EQ (link.start_time, 0u);
  EXPECT_FALSE (status.resident_bytes.has_value ());
  EXPECT_FALSE (status.anonymous_bytes.has_value ());
}
