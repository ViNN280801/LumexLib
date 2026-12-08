// The table that lumex_protocol_generate wrote from gauge.protocol.json: it
// indexes, exports, and its values are read by the names of the description
// (see CMakeLists.txt). Exit code 0 when every check holds.
#include <iostream>
#include <string>

#include "gauge.protocol.json.hpp"
#include "lumex/core/protocol/LumexProtocol"
#include "lumex/core/protocol/export/LumexProtocolExportMarkdown.hpp"

int
main ()
{
  namespace index = lumex::core::protocol::index;
  namespace field = lumex::core::protocol::field;
  index::index_result_t const &built
      = index::protocol_index<gauge::gauge_v1> ();
  if (!built.has_value ())
    {
      std::cout << "the table does not index\n";
      return 1;
    }
  std::string const text = index::export_markdown (*built);
  if (text.find ("LEVEL") == std::string::npos
      || text.find ("Set the zero of the scale") == std::string::npos)
    {
      std::cout << "the export lacks a row:\n" << text;
      return 2;
    }
  field::layout_value_t<gauge::reading_t> reading;
  reading.level ().raw = 1234;
  reading.tide () = 2;
  reading.delete_ () = 3;
  if (reading.level ().raw != 1234 || field::get<2> (reading) != 3)
    return 3;
  lumex::core::protocol::dsl::names_t const names
      = gauge::reading_t::field_names ();
  if (names.size () != 3u || std::string (names[2]) != "delete")
    return 4;
  std::cout << "protocol_generate: the table of gauge.protocol.json works\n";
  return 0;
}
