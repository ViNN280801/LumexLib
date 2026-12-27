#include <gtest/gtest.h>

#include "lumex/applied/transport/protocol/client/LumexProtocolClient.hpp"
#include "lumex/tests/applied/transport/protocol/client/LumexClientTestTables.hpp"

// Keep an address even when optimization would fold a reference to a constant.
TEST (LumexClientTraitLinkage, CanReadFlagsByAddress)
{
  using lumex::applied::transport::protocol::detail::client_row_name_t;
  using lumex::applied::transport::protocol::detail::identify_check_t;
  using lumex::applied::transport::protocol::detail::layer_row_name_t;
  using lumex_tests::client_tables::mixer_t;
  struct owner_t
  {
  };
  bool const *volatile flag = &identify_check_t<mixer_t>::value;
  EXPECT_TRUE (*flag);
  flag = &client_row_name_t<mixer_t::INFO_t, owner_t>::value;
  EXPECT_TRUE (*flag);
  flag = &layer_row_name_t<mixer_t::INFO_t, owner_t>::value;
  EXPECT_TRUE (*flag);
}
