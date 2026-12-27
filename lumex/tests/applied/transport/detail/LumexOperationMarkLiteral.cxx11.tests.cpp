#include <type_traits>

#include <gtest/gtest.h>

#include "lumex/applied/transport/detail/LumexCountingHandler.hpp"

TEST (LumexOperationMarkLiteralTest, InitialMarkHasNeitherFlag)
{
  constexpr lumex::applied::transport::detail::operation_mark mark;
  static_assert (std::is_trivially_destructible<decltype (mark)>::value,
                 "operation mark");
  EXPECT_EQ (mark.bits.load (), 0);
}
