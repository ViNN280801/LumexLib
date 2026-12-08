// The kiln, a second described device (lumex/tests/scripts/protocol_gen/data):
// what the stage lamp does not use. Text keys and tokens, a layer with rows of
// its own, every kind of reply, a nested layout, text, array and decimal
// fields, escaped field names, options of every kind, a pipeline and a COBS
// wire, an identity from plain integer fields.

#include <cstdint>
#include <string>
#include <system_error>
#include <type_traits>

#include <gtest/gtest.h>

#include "kiln.protocol.json.hpp"
#include "lumex/core/protocol/export/LumexProtocolExportMarkdown.hpp"

namespace
{
namespace ix = lumex::core::protocol::index;
namespace pr = lumex::applied::transport::protocol;
namespace fr = lumex::core::framing;
namespace field = lumex::core::protocol::field;
namespace perr = lumex::core::protocol::error;

template <typename P>
std::string
export_of ()
{
  ix::index_result_t const &built = ix::protocol_index<P> ();
  EXPECT_TRUE (built.has_value ());
  return built.has_value () ? ix::export_markdown (*built) : std::string ();
}

TEST (DescribedKiln, BothLayersBuildAnIndexAndExport)
{
  std::string const text = export_of<kiln::kiln_text> ();
  EXPECT_NE (text.find ("FIRE"), std::string::npos);
  EXPECT_NE (text.find ("DELETE"), std::string::npos);
  std::string const cobs = export_of<kiln::kiln_cobs> ();
  EXPECT_NE (cobs.find ("BEEP"), std::string::npos);
  EXPECT_EQ (text.find ("BEEP"), std::string::npos);
}

TEST (DescribedKiln, ALayerKeepsTheRowsOfItsBaseAndAddsItsOwn)
{
  EXPECT_TRUE ((std::is_same<kiln::kiln_text::STATUS_t,
                             kiln::kiln_cobs::STATUS_t>::value));
  EXPECT_STREQ (kiln::kiln_cobs::BEEP_t::identifier (), "BEEP");
}

TEST (DescribedKiln, EscapedNamesAreReadByTheirIdentifier)
{
  field::layout_value_t<kiln::status_t> status;
  status.delete_ () = 3;
  status.ERROR_ () = 4;
  EXPECT_EQ (field::get<2> (status), 3);
  EXPECT_EQ (field::get<3> (status), 4);
  lumex::core::protocol::dsl::names_t const names
      = kiln::status_t::field_names ();
  ASSERT_EQ (names.size (), 4u);
  EXPECT_STREQ (names[2], "delete");
  EXPECT_STREQ (names[3], "ERROR");
}

TEST (DescribedKiln, TheRowOfAPlatformMacroNameKeepsItAsItsSpecificationName)
{
  EXPECT_STREQ (kiln::kiln_text::WIPE_t::identifier (), "WIPE");
  EXPECT_STREQ (kiln::kiln_text::WIPE_t::specification_name (), "DELETE");
}

TEST (DescribedKiln, TheIdentityIsReadFromPlainIntegerFields)
{
  pr::reply_of<kiln::kiln_text::ABOUT_t> about;
  about.low () = 5;
  pr::identity_t identity;
  EXPECT_FALSE (kiln::identity_reader_t::read (about, identity));
  EXPECT_EQ (identity.model, "Kiln-5");
  EXPECT_EQ (identity.serial_number, "5");
  EXPECT_EQ (identity.firmware, 3u);
  pr::reply_of<kiln::kiln_text::ABOUT_t> nobody;
  EXPECT_EQ (kiln::identity_reader_t::read (nobody, identity),
             perr::protocol_errc::invalid_value);
}

TEST (DescribedKiln, ThePipelineWritesTheLineOfTheDescription)
{
  fr::codec::bytes_t frame;
  std::uint8_t const payload[] = { 'S', 'T' };
  kiln::kiln_text_wire_t::codec_type codec
      = kiln::kiln_text_wire_t::make_codec ();
  ASSERT_TRUE (
      codec.encode (fr::codec::bytes_view_t (payload, sizeof payload), frame)
          .has_value ());
  ASSERT_GE (frame.size (), 4u);
  EXPECT_EQ (frame.front (), '$');
  EXPECT_EQ (frame[frame.size () - 2], '\r');
  EXPECT_EQ (frame[frame.size () - 1], '\n');
}

TEST (DescribedKiln, TheCobsWireStartsWithItsDelimiterAndHasItsReport)
{
  fr::codec::bytes_t frame;
  std::uint8_t const payload[] = { 1, 2, 3 };
  kiln::kiln_cobs_wire_t::codec_type codec
      = kiln::kiln_cobs_wire_t::make_codec ();
  ASSERT_TRUE (
      codec.encode (fr::codec::bytes_view_t (payload, sizeof payload), frame)
          .has_value ());
  ASSERT_FALSE (frame.empty ());
  EXPECT_EQ (frame.front (), 0);
  EXPECT_EQ (kiln::kiln_cobs_wire_t::report_id (), 2);
}
} // namespace
