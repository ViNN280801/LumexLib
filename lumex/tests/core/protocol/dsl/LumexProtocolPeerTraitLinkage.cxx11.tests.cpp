#include "lumex/tests/core/protocol/LumexProtocolTestTables.hpp"

namespace lumex_tests
{
// Read the same specialization from an independently compiled row definition.
bool const *ping_flag_in_other_translation_unit ();

bool const *
ping_flag_in_other_translation_unit ()
{
  using row_t = protocol_tables::widget_v1::PING_t;
  return &row_t::lumex_name_free_in_t<protocol_tables::widget_codec>::value;
}
} // namespace lumex_tests
