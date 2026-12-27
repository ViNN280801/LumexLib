#include <gtest/gtest.h>

#include "lumex/applied/transport/protocol/dialogue/LumexReplyReader.hpp"

// Keep an address even when optimization would fold a reference to a constant.
TEST (LumexEchoTraitLinkage, CanReadFlagsByAddress)
{
  using lumex::applied::transport::protocol::dialogue::detail::
      echo_comparable_t;
  struct opaque_t
  {
  };
  bool const *volatile flag = &echo_comparable_t<int, int>::value;
  EXPECT_TRUE (*flag);
  flag = &echo_comparable_t<int, opaque_t>::value;
  EXPECT_FALSE (*flag);
}
