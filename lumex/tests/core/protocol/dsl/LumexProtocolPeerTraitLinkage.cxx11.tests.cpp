#include "lumex/core/protocol/dsl/LumexProtocolScenario.hpp"
#include "lumex/tests/core/protocol/LumexProtocolTestTables.hpp"

namespace lumex_tests
{
// Read the same specialization from an independently compiled row definition.
bool const *ping_flag_in_other_translation_unit ();
lumex::core::protocol::dsl::confirm_t const *confirm_in_peer ();

bool const *
ping_flag_in_other_translation_unit ()
{
  using row_t = protocol_tables::widget_v1::PING_t;
  using flag_t = row_t::lumex_name_free_in_t<protocol_tables::widget_codec>;
  bool const *volatile address = &flag_t::value;
  return address;
}

lumex::core::protocol::dsl::confirm_t const *
confirm_in_peer ()
{
  using protocol_t = protocol_tables::widget_v1;
  using words_t = lumex::core::protocol::dsl::scenario_words_t<protocol_t>;
  auto const *volatile address = &words_t::confirm;
  return address;
}
} // namespace lumex_tests
