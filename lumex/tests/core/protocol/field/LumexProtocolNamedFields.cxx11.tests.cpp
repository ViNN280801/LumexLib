// The values of a layout and the requests of a row read by the names of
// their fields (lumex/core/protocol/dsl/LumexProtocolDefine.hpp,
// LumexProtocolPreprocessor.hpp, field/LumexProtocolRecord.hpp): accessors
// named by the identifiers of the names group, the escape for a name that is
// a platform macro or a keyword, the field count of a value whose field is
// named like a member of the record, and the same object under get<I>.

#include <cstddef>
#include <cstdint>
#include <ratio>
#include <string>
#include <type_traits>

#include <gtest/gtest.h>

#include "lumex/core/protocol/LumexProtocol"
#include "lumex/core/protocol/index/LumexProtocolFormat.hpp"
#include "lumex/core/reflection/reflected_enum/LumexReflectedEnum.hpp"

namespace
{
namespace field = lumex::core::protocol::field;
namespace layout = lumex::core::protocol::layout;
namespace index = lumex::core::protocol::index;

LUMEX_DEFINE_REFLECTED_ENUM (run_state, std::uint8_t, (off, 0), (warming, 1),
                             (on, 2))

struct codec
{
};

struct header
{
  using key_reader = index::key_at<0, 1>;
  static LUMEX_CONSTEXPR std::size_t key_width = 1;
};

LUMEX_PROTOCOL_LAYOUT (limits_t, (u8_<>, u8_<>), (low, high));
LUMEX_PROTOCOL_LAYOUT (status_t,
                       (enum_<u8_<>, run_state>,
                        u16_be_<scale<std::ratio<1, 10>>, unit::percent>,
                        u32_be_<>, limits_t),
                       (state, brightness, hours, limits));
// A name that is a member of the record hides it in the value.
LUMEX_PROTOCOL_LAYOUT (shadow_t, (u8_<>, u8_<>, u8_<>),
                       (size, field_at, level));
// A name that is a platform macro or a keyword takes the escape: the
// identifier names the accessor, the string is the name.
LUMEX_PROTOCOL_LAYOUT (escaped_t, (u8_<>, u8_<>, u8_<>, u8_<>),
                       ((major_, "major"), (register_, "register"), plain,
                        (IN_, "IN")));
// The parts of one word are a layout of their own: the value of the split
// reads them by name.
LUMEX_PROTOCOL_LAYOUT (gate_parts_t,
                       (bits_<u8_<>, 0, 4>, bits_<u8_<>, 4, 3, run_state>,
                        bits_<u8_<>, 7, 1, bool>),
                       (opening, state, locked));
LUMEX_PROTOCOL_LAYOUT (gate_t, (u16_be_<>, split_<u8_<>, gate_parts_t>, u8_<>),
                       (position, flags, speed));
LUMEX_PROTOCOL_LAYOUT (single_t, (u8_<>), (only));
LUMEX_PROTOCOL_LAYOUT (single_escaped_t, (u8_<>), ((delete_, "delete")));
LUMEX_PROTOCOL_LAYOUT (nothing_t, (), ());
LUMEX_PROTOCOL_LAYOUT (
    wide_t,
    (u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>,
     u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>,
     u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>,
     u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>,
     u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>,
     u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>),
    (n0, n1, n2, n3, n4, n5, n6, n7, n8, n9, n10, n11, n12, n13, n14, n15, n16,
     n17, n18, n19, n20, n21, n22, n23, n24, n25, n26, n27, n28, n29, n30, n31,
     n32, n33, n34, n35, n36, n37, n38, n39, n40, n41, n42, n43, n44, n45, n46,
     n47, n48, n49, n50, n51, n52, n53, n54, n55, n56, n57, n58, n59));

// clang-format off
#define NAMED_ROWS(X, X_AS) \
  X (STATUS, 0x10, "Read the status", (), (), (status_t), (idempotent)) \
  X (SET_LEVEL, 0x11, "Set the brightness and the channel", \
     (u16_be_<scale<std::ratio<1, 10> >, unit::percent>, u8_<>), \
     (brightness, channel), (status_t), ()) \
  X (SET_LIMITS, 0x12, "Set the limits", (limits_t, u8_<>), (limits, mode), \
     (), ()) \
  X_AS (ERASE, "DELETE", 0x13, "Erase", (u8_<>, u8_<>), \
        ((major_, "major"), size), (), (dangerous)) \
  X (PING, 0x14, "Liveness", (), (), (), ())
// clang-format on
LUMEX_PROTOCOL_DEFINE (named_protocol, codec, header, NAMED_ROWS);

// A row of the most names a group holds.
// clang-format off
#define WIDE_ROWS(X, X_AS) \
  X (WIDE, 0x20, "Sixty fields", \
     (u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, \
     u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, \
     u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, \
     u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, \
     u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, \
     u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>), \
     (n0, n1, n2, n3, n4, n5, n6, n7, n8, n9, n10, n11, n12, n13, n14, n15, \
     n16, n17, n18, n19, n20, n21, n22, n23, n24, n25, n26, n27, n28, n29, \
     n30, n31, n32, n33, n34, n35, n36, n37, n38, n39, n40, n41, n42, n43, \
     n44, n45, n46, n47, n48, n49, n50, n51, n52, n53, n54, n55, n56, n57, \
     n58, n59), (), ())
// clang-format on
LUMEX_PROTOCOL_DEFINE (wide_protocol, codec, header, WIDE_ROWS);

using status_value = field::layout_value_t<status_t>;
using binary = layout::binary_layout<>;

status_value
make_status ()
{
  status_value status;
  status.state () = run_state::on;
  status.brightness ().raw = 625;
  status.hours () = 1500;
  status.limits ().low () = 5;
  status.limits ().high () = 95;
  return status;
}

template <typename Row>
using request_type = typename layout::request_of<Row>::type;

struct field_counter
{
  std::size_t seen = 0;
  std::size_t last_index = 0;
  template <typename F, typename Value>
  void
  operator() (std::size_t index, field::field_type_tag<F>, Value const &)
  {
    ++seen;
    last_index = index;
  }
};

template <typename Value>
std::size_t
count_of ()
{
  return field::record_size<Value>::value;
}
} // namespace

TEST (LumexProtocolNamedFieldsTest,
      GivenALayoutValue_WhenWrittenByName_ThenGetByIndexSeesTheSameObjects)
{
  status_value status = make_status ();
  EXPECT_EQ (status.state (), run_state::on);
  EXPECT_EQ (status.brightness ().raw, 625);
  EXPECT_EQ (status.hours (), 1500u);
  EXPECT_EQ (&status.state (), &field::get<0> (status));
  EXPECT_EQ (&status.brightness (), &field::get<1> (status));
  EXPECT_EQ (&status.hours (), &field::get<2> (status));
  EXPECT_EQ (&status.limits (), &field::get<3> (status));
  field::get<2> (status) = 7u;
  EXPECT_EQ (status.hours (), 7u);
}

TEST (LumexProtocolNamedFieldsTest,
      GivenANestedLayout_WhenRead_ThenTheInnerValueIsNamedToo)
{
  status_value const status = make_status ();
  EXPECT_EQ (status.limits ().low (), 5);
  EXPECT_EQ (status.limits ().high (), 95);
  EXPECT_EQ (&status.limits ().high (), &field::get<1> (status.limits ()));
  EXPECT_TRUE ((std::is_same<std::decay<decltype (status.limits ())>::type,
                             field::layout_value_t<limits_t>>::value));
}

TEST (LumexProtocolNamedFieldsTest,
      GivenAConstValue_WhenRead_ThenTheConstAccessorsAnswer)
{
  status_value const status = make_status ();
  EXPECT_TRUE ((
      std::is_same<decltype (status.hours ()), std::uint32_t const &>::value));
  status_value changing;
  EXPECT_TRUE (
      (std::is_same<decltype (changing.hours ()), std::uint32_t &>::value));
}

TEST (
    LumexProtocolNamedFieldsTest,
    GivenAValue_WhenAskedItsLayout_ThenItNamesTheLayoutAndDerivesFromTheRecord)
{
  EXPECT_TRUE ((std::is_same<status_value::lumex_layout, status_t>::value));
  EXPECT_TRUE ((std::is_base_of<field::record_of<status_t::fields_type>::type,
                                status_value>::value));
  EXPECT_TRUE (
      (std::is_same<field::value_of<status_t>::type, status_value>::value));
  EXPECT_TRUE (
      (std::is_same<layout::reply_value_of<named_protocol::STATUS_t>::type,
                    status_value>::value));
  EXPECT_EQ (count_of<status_value> (), 4u);
}

TEST (LumexProtocolNamedFieldsTest,
      GivenAPlainRecord_WhenConverted_ThenTheNamedValueHoldsItsFields)
{
  field::record_of<status_t::fields_type>::type record
      = field::record_of<status_t::fields_type>::type ();
  field::get<2> (record) = 99u;
  field::get<0> (record) = run_state::warming;
  status_value const named = record;
  EXPECT_EQ (named.hours (), 99u);
  EXPECT_EQ (named.state (), run_state::warming);
  status_value assigned;
  assigned = record;
  EXPECT_EQ (assigned.hours (), 99u);
  EXPECT_TRUE (assigned == named);
  EXPECT_TRUE (named == record);
  EXPECT_FALSE (named != assigned);
  status_value other = assigned;
  other.limits ().high () = 1;
  EXPECT_TRUE (other != assigned);
}

TEST (LumexProtocolNamedFieldsTest,
      GivenAValue_WhenEncodedAndDecoded_ThenTheBytesAndTheNamesAgree)
{
  status_value const status = make_status ();
  layout::bytes_t out;
  ASSERT_TRUE ((layout::encode<binary, status_t> (out, status).has_value ()));
  EXPECT_EQ (out, (layout::bytes_t{ 0x02, 0x02, 0x71, 0x00, 0x00, 0x05, 0xDC,
                                    0x05, 0x5F }));
  layout::decode_result_t<status_value> const decoded
      = layout::decode<binary, status_t> (
          layout::bytes_view_t (out.data (), out.size ()));
  ASSERT_TRUE (decoded.has_value ());
  EXPECT_EQ (decoded->state (), run_state::on);
  EXPECT_EQ (decoded->brightness ().raw, 625);
  EXPECT_DOUBLE_EQ (decoded->brightness ().value (), 62.5);
  EXPECT_EQ (decoded->hours (), 1500u);
  EXPECT_EQ (decoded->limits ().high (), 95);
  EXPECT_TRUE (*decoded == status);
}

TEST (LumexProtocolNamedFieldsTest,
      GivenASplitOfALayoutOfParts_WhenDecoded_ThenThePartsAreReadByName)
{
  // opening 9, state on (2), locked: 0x80 | 2 << 4 | 9.
  layout::bytes_t const wire{ 0x01, 0x2C, 0xA9, 0x07 };
  layout::decode_result_t<field::layout_value_t<gate_t>> const gate
      = layout::decode<binary, gate_t> (
          layout::bytes_view_t (wire.data (), wire.size ()));
  ASSERT_TRUE (gate.has_value ());
  EXPECT_EQ (gate->position (), 300u);
  EXPECT_EQ (gate->flags ().raw, 0xA9u);
  EXPECT_EQ (gate->flags ().parts.opening (), 9u);
  EXPECT_EQ (gate->flags ().parts.state (), run_state::on);
  EXPECT_TRUE (gate->flags ().parts.locked ());
  EXPECT_EQ (gate->speed (), 7u);
  EXPECT_EQ (&gate->flags ().parts.state (),
             &field::get<1> (gate->flags ().parts));
  field::layout_value_t<gate_t> changed = *gate;
  changed.flags ().parts.opening () = 3;
  changed.flags ().parts.locked () = false;
  layout::bytes_t out;
  ASSERT_TRUE ((layout::encode<binary, gate_t> (out, changed).has_value ()));
  EXPECT_EQ (out, (layout::bytes_t{ 0x01, 0x2C, 0x23, 0x07 }));
  EXPECT_FALSE (changed == *gate);
}

TEST (LumexProtocolNamedFieldsTest,
      GivenASplitOfALayoutOfParts_WhenDescribed_ThenThePartNamesAreWritten)
{
  layout::bytes_t const wire{ 0x01, 0x2C, 0xA9, 0x07 };
  layout::decode_result_t<field::layout_value_t<gate_t>> const gate
      = layout::decode<binary, gate_t> (
          layout::bytes_view_t (wire.data (), wire.size ()));
  ASSERT_TRUE (gate.has_value ());
  std::string text;
  index::append_value<gate_t> (text, *gate, index::describe_options_t ());
  EXPECT_EQ (text,
             "position=300 flags={opening=9 state=on locked=true} speed=7");
}

TEST (LumexProtocolNamedFieldsTest,
      GivenARecordBuiltByIndex_WhenEncoded_ThenTheBytesAreThoseOfTheNamedValue)
{
  field::record_of<status_t::fields_type>::type record
      = field::record_of<status_t::fields_type>::type ();
  field::get<0> (record) = run_state::on;
  field::get<1> (record).raw = 625;
  field::get<2> (record) = 1500u;
  field::get<3> (record).low () = 5;
  field::get<3> (record).high () = 95;
  layout::bytes_t named;
  layout::bytes_t plain;
  ASSERT_TRUE (
      (layout::encode<binary, status_t> (named, make_status ()).has_value ()));
  ASSERT_TRUE (
      (layout::encode<binary, status_t> (plain, record).has_value ()));
  EXPECT_EQ (named, plain);
}

TEST (LumexProtocolNamedFieldsTest,
      GivenAnIdentifierNamesGroup_WhenAsked_ThenFieldNamesAreTheSameStrings)
{
  field::record_of<status_t::fields_type>::type const unused
      = field::record_of<status_t::fields_type>::type ();
  static_cast<void> (unused);
  lumex::core::protocol::dsl::names_t const names = status_t::field_names ();
  ASSERT_EQ (names.size (), 4u);
  EXPECT_STREQ (names[0], "state");
  EXPECT_STREQ (names[1], "brightness");
  EXPECT_STREQ (names[2], "hours");
  EXPECT_STREQ (names[3], "limits");
  EXPECT_STREQ (status_t::layout_name (), "status_t");
  lumex::core::protocol::dsl::names_t const row_names
      = named_protocol::SET_LEVEL_t::field_names ();
  ASSERT_EQ (row_names.size (), 2u);
  EXPECT_STREQ (row_names[0], "brightness");
  EXPECT_STREQ (row_names[1], "channel");
}

TEST (
    LumexProtocolNamedFieldsTest,
    GivenAFieldNamedSizeOrFieldAt_WhenTheValueIsUsed_ThenTheAccessorHidesTheMember)
{
  field::layout_value_t<shadow_t> value;
  value.size () = 4;
  value.field_at () = 5;
  value.level () = 6;
  EXPECT_EQ (field::get<0> (value), 4);
  EXPECT_EQ (field::get<1> (value), 5);
  EXPECT_EQ (field::get<2> (value), 6);
  EXPECT_EQ (count_of<field::layout_value_t<shadow_t>> (), 3u);
  EXPECT_TRUE (
      (std::is_same<
          field::record_field_at<1, field::layout_value_t<shadow_t>>::type,
          field::u8_<>>::value));
  layout::bytes_t out;
  ASSERT_TRUE ((layout::encode<binary, shadow_t> (out, value).has_value ()));
  EXPECT_EQ (out, (layout::bytes_t{ 4, 5, 6 }));
  layout::decode_result_t<field::layout_value_t<shadow_t>> const decoded
      = layout::decode<binary, shadow_t> (
          layout::bytes_view_t (out.data (), out.size ()));
  ASSERT_TRUE (decoded.has_value ());
  EXPECT_EQ (decoded->size (), 4);
}

TEST (
    LumexProtocolNamedFieldsTest,
    GivenAnEscapedName_WhenUsed_ThenTheIdentifierIsTheAccessorAndTheStringTheName)
{
  field::layout_value_t<escaped_t> value;
  value.major_ () = 1;
  value.register_ () = 2;
  value.plain () = 3;
  value.IN_ () = 4;
  EXPECT_EQ (field::get<0> (value), 1);
  EXPECT_EQ (field::get<1> (value), 2);
  EXPECT_EQ (field::get<2> (value), 3);
  EXPECT_EQ (field::get<3> (value), 4);
  lumex::core::protocol::dsl::names_t const names = escaped_t::field_names ();
  ASSERT_EQ (names.size (), 4u);
  EXPECT_STREQ (names[0], "major");
  EXPECT_STREQ (names[1], "register");
  EXPECT_STREQ (names[2], "plain");
  EXPECT_STREQ (names[3], "IN");
  field::layout_value_t<single_escaped_t> one;
  one.delete_ () = 9;
  EXPECT_EQ (field::get<0> (one), 9);
  EXPECT_STREQ (single_escaped_t::field_names ()[0], "delete");
}

TEST (LumexProtocolNamedFieldsTest,
      GivenAGroupOfOneOrNoName_WhenDeclared_ThenTheCountsAreRight)
{
  EXPECT_EQ (count_of<field::layout_value_t<single_t>> (), 1u);
  EXPECT_EQ (single_t::field_names ().size (), 1u);
  EXPECT_STREQ (single_t::field_names ()[0], "only");
  EXPECT_EQ (count_of<field::layout_value_t<nothing_t>> (), 0u);
  EXPECT_EQ (nothing_t::field_names ().size (), 0u);
  field::layout_value_t<nothing_t> nothing;
  layout::bytes_t out;
  ASSERT_TRUE (
      (layout::encode<binary, nothing_t> (out, nothing).has_value ()));
  EXPECT_TRUE (out.empty ());
}

TEST (LumexProtocolNamedFieldsTest,
      GivenAGroupOfSixtyNames_WhenRead_ThenEveryAccessorIsItsOwnField)
{
  field::layout_value_t<wide_t> value;
  EXPECT_EQ (count_of<field::layout_value_t<wide_t>> (), 60u);
  value.n0 () = 10;
  value.n1 () = 11;
  value.n30 () = 40;
  value.n58 () = 68;
  value.n59 () = 69;
  EXPECT_EQ (field::get<0> (value), 10);
  EXPECT_EQ (field::get<1> (value), 11);
  EXPECT_EQ (field::get<30> (value), 40);
  EXPECT_EQ (field::get<58> (value), 68);
  EXPECT_EQ (field::get<59> (value), 69);
  EXPECT_EQ (wide_t::field_names ().size (), 60u);
  EXPECT_STREQ (wide_t::field_names ()[0], "n0");
  EXPECT_STREQ (wide_t::field_names ()[59], "n59");
}

TEST (LumexProtocolNamedFieldsTest,
      GivenARowOfSixtyNames_WhenItsRequestIsMade_ThenTheLastNameIsTheLastField)
{
  request_type<wide_protocol::WIDE_t> request;
  request.n0 () = 1;
  request.n59 () = 7;
  EXPECT_EQ (field::get<0> (request), 1);
  EXPECT_EQ (field::get<59> (request), 7);
  EXPECT_EQ (count_of<request_type<wide_protocol::WIDE_t>> (), 60u);
  EXPECT_EQ (wide_protocol::WIDE_t::field_names ().size (), 60u);
  EXPECT_STREQ (wide_protocol::WIDE_t::field_names ()[59], "n59");
}

TEST (LumexProtocolNamedFieldsTest,
      GivenARowWithFieldNames_WhenItsRequestIsMade_ThenItIsReadByName)
{
  using request = request_type<named_protocol::SET_LEVEL_t>;
  layout::decode_result_t<request> const made
      = layout::make_request<named_protocol::SET_LEVEL_t> (62.5, 3);
  ASSERT_TRUE (made.has_value ());
  EXPECT_EQ (made->brightness ().raw, 625);
  EXPECT_EQ (made->channel (), 3);
  EXPECT_EQ (&made->channel (), &field::get<1> (*made));
  EXPECT_EQ (count_of<request> (), 2u);
  EXPECT_TRUE (
      (std::is_base_of<
          field::record_of<named_protocol::SET_LEVEL_t::fields_type>::type,
          request>::value));
}

TEST (LumexProtocolNamedFieldsTest,
      GivenARowWithALayoutField_WhenItsRequestIsMade_ThenTheLayoutIsAValueToo)
{
  using request = request_type<named_protocol::SET_LIMITS_t>;
  field::layout_value_t<limits_t> limits;
  limits.low () = 1;
  limits.high () = 9;
  layout::decode_result_t<request> const made
      = layout::make_request<named_protocol::SET_LIMITS_t> (limits, 2);
  ASSERT_TRUE (made.has_value ());
  EXPECT_EQ (made->limits ().high (), 9);
  EXPECT_EQ (made->mode (), 2);
  field::record_of<limits_t::fields_type>::type plain
      = field::record_of<limits_t::fields_type>::type ();
  field::get<0> (plain) = 4;
  layout::decode_result_t<request> const from_record
      = layout::make_request<named_protocol::SET_LIMITS_t> (plain, 1);
  ASSERT_TRUE (from_record.has_value ());
  EXPECT_EQ (from_record->limits ().low (), 4);
}

TEST (LumexProtocolNamedFieldsTest,
      GivenARowWithEscapedAndShadowingNames_WhenItsRequestIsMade_ThenTheyWork)
{
  using request = request_type<named_protocol::ERASE_t>;
  layout::decode_result_t<request> const made
      = layout::make_request<named_protocol::ERASE_t> (7, 8);
  ASSERT_TRUE (made.has_value ());
  EXPECT_EQ (made->major_ (), 7);
  EXPECT_EQ (made->size (), 8);
  EXPECT_EQ (count_of<request> (), 2u);
  lumex::core::protocol::dsl::names_t const names
      = named_protocol::ERASE_t::field_names ();
  EXPECT_STREQ (names[0], "major");
  EXPECT_STREQ (names[1], "size");
  EXPECT_STREQ (named_protocol::ERASE_t::specification_name (), "DELETE");
}

TEST (LumexProtocolNamedFieldsTest,
      GivenARowWithNoFields_WhenItsRequestIsAsked_ThenItIsThePlainEmptyRecord)
{
  EXPECT_TRUE ((std::is_same<request_type<named_protocol::PING_t>,
                             field::record<>>::value));
  EXPECT_TRUE ((std::is_same<request_type<named_protocol::STATUS_t>,
                             field::record<>>::value));
  EXPECT_EQ (count_of<request_type<named_protocol::PING_t>> (), 0u);
}

TEST (LumexProtocolNamedFieldsTest,
      GivenARequestAndAReply_WhenEncodedAfterTheKey_ThenTheBytesFollowTheTable)
{
  layout::bytes_t out;
  ASSERT_TRUE (
      (layout::encode_request<named_protocol, named_protocol::SET_LEVEL_t> (
           out, 62.5, 3)
           .has_value ()));
  EXPECT_EQ (out, (layout::bytes_t{ 0x02, 0x71, 0x03 }));
  layout::bytes_t reply;
  ASSERT_TRUE (
      (layout::encode_reply<named_protocol, named_protocol::STATUS_t> (
           reply, make_status ())
           .has_value ()));
  layout::decode_result_t<status_value> const back
      = layout::decode_reply<named_protocol, named_protocol::STATUS_t> (
          layout::bytes_view_t (reply.data (), reply.size ()));
  ASSERT_TRUE (back.has_value ());
  EXPECT_EQ (back->limits ().low (), 5);
}

TEST (LumexProtocolNamedFieldsTest,
      GivenARecordAndANamedValue_WhenVisited_ThenTheSameFieldsAreSeen)
{
  field_counter visitor;
  status_value const status = make_status ();
  field::visit_fields (status, visitor);
  EXPECT_EQ (visitor.seen, 4u);
  EXPECT_EQ (visitor.last_index, 3u);
}
