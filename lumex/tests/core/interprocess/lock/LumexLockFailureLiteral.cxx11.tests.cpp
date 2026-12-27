#include <type_traits>

#include <gtest/gtest.h>

#include "lumex/core/interprocess/lock/LumexInterprocessLockError.hpp"

TEST (LumexLockFailureLiteralTest, DefaultFailureHasNoSystemCode)
{
  namespace lock = lumex::core::interprocess::lock;
  constexpr lock::lock_failure_t failure{};
  static_assert (failure.kind == lock::lock_error::io_error,
                 "default failure");
  static_assert (std::is_trivially_destructible<decltype (failure)>::value,
                 "lock failure");
  EXPECT_EQ (failure.system_code, 0);
}
