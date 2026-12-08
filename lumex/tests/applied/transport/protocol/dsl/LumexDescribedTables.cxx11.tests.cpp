// The tables that lumex_protocol_generate writes from the JSON and XML
// descriptions of the stage lamp (lumex/examples/protocol): they are the
// tables of the hand-written lamp.

#include <cstdint>
#include <string>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>

#include "lamp.protocol.json.hpp"
#include "lamp.protocol.xml.hpp"
#include "lumex/core/protocol/export/LumexProtocolExportMarkdown.hpp"
#include "lumex/examples/protocol/example_protocol_lamp.hpp"

namespace
{
namespace ix = lumex::core::protocol::index;
namespace pr = lumex::applied::transport::protocol;
namespace fr = lumex::core::framing;
namespace perr = lumex::core::protocol::error;

template <typename P>
std::string
export_of ()
{
  ix::index_result_t const &built = ix::protocol_index<P> ();
  EXPECT_TRUE (built.has_value ());
  return built.has_value () ? ix::export_markdown (*built) : std::string ();
}

template <typename Hand, typename Described>
void
expect_same_export ()
{
  std::string const hand = export_of<Hand> ();
  EXPECT_FALSE (hand.empty ());
  EXPECT_EQ (export_of<Described> (), hand);
}

TEST (DescribedTables, TheJsonLampExportsLikeTheHandWrittenTextLayer)
{
  expect_same_export<lamp::lamp_text, lamp_json::lamp_text> ();
}

TEST (DescribedTables, TheJsonLampExportsLikeTheHandWrittenBinaryLayer)
{
  expect_same_export<lamp::lamp_binary, lamp_json::lamp_binary> ();
}

TEST (DescribedTables, TheXmlLampExportsLikeTheHandWrittenTextLayer)
{
  expect_same_export<lamp::lamp_text, lamp_xml::lamp_text> ();
}

TEST (DescribedTables, TheXmlLampExportsLikeTheHandWrittenBinaryLayer)
{
  expect_same_export<lamp::lamp_binary, lamp_xml::lamp_binary> ();
}

TEST (DescribedTables, TheExportNamesTheRowsAndTheSpecificationName)
{
  std::string const text = export_of<lamp_json::lamp_binary> ();
  EXPECT_NE (text.find ("ERASE_LOG"), std::string::npos);
  EXPECT_NE (text.find ("DELETE"), std::string::npos);
  EXPECT_NE (text.find ("brightness"), std::string::npos);
}

TEST (DescribedTables, TheNamedFieldsAreTheOnesOfTheDescription)
{
  lumex::core::protocol::field::layout_value_t<lamp_json::status_t> status;
  status.state () = lamp_json::run_state::on;
  status.brightness ().raw = 625;
  status.hours () = 7;
  EXPECT_EQ (status.brightness ().raw, 625);
  EXPECT_EQ (status.hours (), 7u);
  lumex::core::protocol::dsl::names_t const names
      = lamp_json::status_t::field_names ();
  ASSERT_EQ (names.size (), 3u);
  EXPECT_STREQ (names[0], "state");
  EXPECT_STREQ (names[1], "brightness");
  EXPECT_STREQ (names[2], "hours");
}

template <typename Hand, typename Described>
void
expect_same_wire ()
{
  std::vector<std::uint8_t> const payload = { 0x10, 0x00, 0x2A, 0x7F, 0x01 };
  typename Hand::codec_type hand = Hand::make_codec ();
  typename Described::codec_type made = Described::make_codec ();
  fr::codec::bytes_t a;
  fr::codec::bytes_t b;
  fr::codec::bytes_view_t const view (payload.data (), payload.size ());
  EXPECT_TRUE (hand.encode (view, a).has_value ());
  EXPECT_TRUE (made.encode (view, b).has_value ());
  EXPECT_FALSE (a.empty ());
  EXPECT_EQ (a, b);
}

TEST (DescribedTables, TheTextWireMakesTheBytesOfTheHandWrittenOne)
{
  expect_same_wire<lamp::text_wire_t, lamp_json::lamp_text_wire_t> ();
  expect_same_wire<lamp::text_wire_t, lamp_xml::lamp_text_wire_t> ();
}

TEST (DescribedTables, TheBinaryWireMakesTheBytesOfTheHandWrittenOne)
{
  expect_same_wire<lamp::binary_wire_t, lamp_json::lamp_binary_wire_t> ();
  expect_same_wire<lamp::binary_wire_t, lamp_xml::lamp_binary_wire_t> ();
}

TEST (DescribedTables, TheBinaryWireHasTheReportOfTheHandWrittenOne)
{
  EXPECT_EQ (lamp_json::lamp_binary_wire_t::report_id (),
             lamp::binary_wire_t::report_id ());
  EXPECT_EQ (lamp_xml::lamp_binary_wire_t::report_id (), 1);
}

TEST (DescribedTables, TheIdentityReaderReadsTheDeviceOfTheHandWrittenOne)
{
  pr::reply_of<lamp_json::lamp_text::WHO_t> who;
  who.model () = 3;
  who.firmware () = 12;
  who.serial () = 4711;
  pr::identity_t identity;
  EXPECT_FALSE (lamp_json::identity_reader_t::read (who, identity));
  EXPECT_EQ (identity.model, "StageLamp-3");
  EXPECT_EQ (identity.firmware, 12u);
  EXPECT_EQ (identity.serial_number, "4711");
  pr::identity_t expected;
  EXPECT_FALSE (lamp::lamp_identity_t::read (
      lamp::who_reply<lamp::lamp_text> (3, 12, 4711), expected));
  EXPECT_EQ (identity.model, expected.model);
  EXPECT_EQ (identity.serial_number, expected.serial_number);
}

TEST (DescribedTables, TheIdentityReaderRefusesModelZero)
{
  pr::reply_of<lamp_xml::lamp_text::WHO_t> nobody;
  pr::identity_t identity;
  EXPECT_EQ (lamp_xml::identity_reader_t::read (nobody, identity),
             perr::protocol_errc::invalid_value);
}
} // namespace
