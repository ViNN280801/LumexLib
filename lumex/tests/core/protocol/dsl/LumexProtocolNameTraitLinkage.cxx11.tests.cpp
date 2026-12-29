#include <type_traits>

#include <gtest/gtest.h>

#include "lumex/core/protocol/LumexProtocol"
#include "lumex/core/utility/assert/LumexAssert.hpp"
#include "lumex/tests/core/protocol/LumexProtocolTestTables.hpp"

namespace lumex_tests
{
bool const *ping_flag_in_other_translation_unit ();
lumex::core::protocol::dsl::confirm_t const *confirm_in_peer ();
}

namespace
{
namespace tables = lumex_tests::protocol_tables;

#define TEST_NAME_ROWS(X, X_AS) X (PING, 1, "Ping", (), (), (), ())
template <typename Codec> struct table_owner_t
{
  LUMEX_PROTOCOL_DEFINE (protocol_t, Codec, tables::widget_header,
                         TEST_NAME_ROWS);
};
#undef TEST_NAME_ROWS
} // namespace

// Keep an address even when optimization would fold a reference to a constant.
TEST (LumexProtocolNameTraitLinkage, CanReadFlagsByAddress)
{
  using row_t = lumex_tests::protocol_tables::widget_v1::PING_t;
  struct free_t
  {
  };
  struct taken_t
  {
    int PING;
  };
  bool const *volatile flag = &row_t::lumex_name_free_in_t<free_t>::value;
  EXPECT_TRUE (*flag);
  flag = &row_t::lumex_name_free_in_t<taken_t>::value;
  EXPECT_FALSE (*flag);
}

TEST (LumexProtocolNameTraitLinkage, EachRowAndOwnerHasItsOwnAddress)
{
  using row_t = tables::widget_v1::PING_t;
  using other_row_t = tables::widget_v3::PING_t;
  using flag_t = row_t::lumex_name_free_in_t<tables::widget_codec>;
  using other_owner_t = row_t::lumex_name_free_in_t<tables::other_codec>;
  using other_flag_t = other_row_t::lumex_name_free_in_t<tables::widget_codec>;
  LUMEX_STATIC_ASSERT_MSG (flag_t::value && other_owner_t::value
                               && other_flag_t::value,
                           "All three flags must have the same value");
  bool const *volatile address = &flag_t::value;
  EXPECT_NE (address, &other_owner_t::value);
  EXPECT_NE (address, &other_flag_t::value);
  EXPECT_EQ (address, lumex_tests::ping_flag_in_other_translation_unit ());
}

TEST (LumexProtocolScenarioLinkage, ConfirmationHasOneAddress)
{
  using words_t
      = lumex::core::protocol::dsl::scenario_words_t<tables::widget_v1>;
  auto const *volatile address = &words_t::confirm;
  EXPECT_EQ (address, lumex_tests::confirm_in_peer ());
}

TEST (LumexProtocolNameTraitLinkage, PreservesTheProbeInsideATemplate)
{
  using row_t = table_owner_t<tables::widget_codec>::protocol_t::PING_t;
  using flag_t = row_t::lumex_name_free_in_t<tables::other_codec>;
  EXPECT_FALSE ((std::is_convertible<flag_t, bool>::value));
  EXPECT_EQ (1u, sizeof (flag_t::test<flag_t::both_t> (nullptr)));
  bool const *volatile address = &flag_t::value;
  EXPECT_TRUE (*address);
}
