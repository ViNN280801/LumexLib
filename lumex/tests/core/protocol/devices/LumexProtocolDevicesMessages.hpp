// The protocol below was intentionally altered (names, codes, constants,
// strings) for NDA reasons; it does not describe any real device.
//
// The checks of whole messages over every row of a device table layer
// (lumex/tests/core/protocol/devices): the sample request and reply of each
// row encode as a message (the header and the key, then the fields), the
// run-time index reads the key the header wrote and finds the same row with
// its fields right after the header, and dispatch hands the message to the
// same row with a value that encodes to the same bytes.
#ifndef LUMEX_TESTS_CORE_PROTOCOL_DEVICES_MESSAGES_HPP
#define LUMEX_TESTS_CORE_PROTOCOL_DEVICES_MESSAGES_HPP

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <system_error>
#include <type_traits>

#include <gtest/gtest.h>

#include "lumex/core/protocol/LumexProtocol"
#include "lumex/tests/core/protocol/devices/LumexProtocolDevicesSupport.hpp"

namespace lumex_tests
{
namespace devices
{
namespace field = lumex::core::protocol::field;
namespace dsl = lumex::core::protocol::dsl;

// All explicit timings in these tables are positive. Zero means that the
// row must omit the option, even if its run-time value would also be zero.
struct timing_t
{
  std::uint32_t timeout_ms;
  std::uint32_t retries;
  std::uint32_t stream_interval_ms;
};

using timings_t = std::map<std::string, timing_t>;

inline timings_t::value_type
timeout (char const *row, std::uint32_t ms, std::uint32_t retries = 0)
{
  return { row, timing_t{ ms, retries, 0 } };
}

inline timings_t::value_type
stream (char const *row, std::uint32_t ms)
{
  return { row, timing_t{ 0, 0, ms } };
}

/// Check the effective table after row replacements, including inherited
/// rows. Rows absent from the reference must have no timing options.
template <typename P>
void
expect_timings (timings_t expected)
{
  SCOPED_TRACE (P::protocol_name ());
  for (auto const &entry : dsl::command_entries<P> ())
    {
      SCOPED_TRACE (entry.identifier);
      auto const found = expected.find (entry.identifier);
      timing_t const timing
          = found == expected.end () ? timing_t{} : found->second;
      if (found != expected.end ())
        expected.erase (found);
      auto const &options = entry.options;
      EXPECT_EQ (timing.timeout_ms != 0, options.has_timeout);
      EXPECT_EQ (timing.timeout_ms, options.timeout_ms);
      EXPECT_EQ (timing.retries != 0, options.has_retries);
      EXPECT_EQ (timing.retries, options.retries);
      EXPECT_EQ (timing.stream_interval_ms != 0, options.has_stream);
      EXPECT_EQ (timing.stream_interval_ms, options.stream_interval_ms);
    }
  for (auto const &missing : expected)
    ADD_FAILURE () << "Missing timed row " << missing.first;
}

/// What a dispatch visitor saw: the row, the call and the message encoded
/// again from the value it got.
template <typename P> struct dispatch_record
{
  std::string row;
  std::string call;
  bytes_t again;
  std::size_t calls = 0;
  field::decode_context_t const *context = nullptr;

  template <typename Row>
  void
  request (typename layout::request_of<Row>::type const &record)
  {
    ++calls;
    row = Row::identifier ();
    call = "request";
    EXPECT_TRUE (
        (layout::encode_message_record<P, Row> (again, record, context)
             .has_value ()));
  }

  template <typename Row, typename Value>
  void
  reply (Value const &value)
  {
    ++calls;
    row = Row::identifier ();
    call = "reply";
    encode_again<Row> (value, layout::has_core_reply<Row> ());
  }

private:
  template <typename Row, typename Value>
  void
  encode_again (Value const &value, std::true_type)
  {
    EXPECT_TRUE ((layout::encode_reply_message<P, Row> (again, value, context)
                      .has_value ()));
  }

  // A reply kind of the dialogue: dispatch hands over the message itself.
  template <typename Row>
  void
  encode_again (layout::bytes_view_t const &message, std::false_type)
  {
    call = "reply message";
    again.assign (message.begin (), message.end ());
  }
};

/// The message is found by the index at its row with the fields at
/// `offset`, and dispatch in `direction` calls the visitor of that row once
/// with a value that encodes to the same message.
template <typename P, typename Row>
void
expect_message_of_row (bytes_t const &message, std::size_t offset,
                       index::frame_direction direction,
                       field::decode_context_t const *context)
{
  char const *const side
      = direction == index::frame_direction::tx ? "request" : "reply";
  EXPECT_TRUE (finds<Row> (index_of<P> (), message, offset))
      << P::protocol_name () << " " << side << " " << dump (message);
  dispatch_record<P> seen;
  seen.context = context;
  std::error_code const error = layout::dispatch_message<P> (
      view_of (message), direction, seen, context);
  EXPECT_FALSE (error) << P::protocol_name () << "." << Row::identifier ()
                       << " " << side << ": " << error.message () << ": "
                       << dump (message);
  EXPECT_EQ (seen.calls, error ? 0u : 1u);
  EXPECT_EQ (seen.row, error ? std::string () : Row::identifier ())
      << P::protocol_name () << " " << side;
  EXPECT_EQ (seen.again, error ? bytes_t () : message)
      << P::protocol_name () << "." << Row::identifier () << " " << side;
}

namespace detail
{
// A reply the core decodes (a field, a layout, or none): the sample reply
// message.
template <typename P, typename Row>
void
expect_reply (field::decode_context_t const *context, std::true_type)
{
  bytes_t header;
  ASSERT_TRUE ((layout::encode_header<P, Row> (header, context).has_value ()));
  bytes_t message;
  layout::encode_result_t const encoded
      = layout::sample_reply_message<P, Row> (message, context);
  ASSERT_TRUE (encoded.has_value ())
      << P::protocol_name () << "." << Row::identifier ()
      << ": the sample reply does not encode: " << encoded.error ().message ();
  expect_message_of_row<P, Row> (message, header.size (),
                                 index::frame_direction::rx, context);
}

// A reply kind of the dialogue: the message of the key alone reaches the
// visitor of the row as it is, and its fields are empty.
template <typename P, typename Row>
void
expect_reply (field::decode_context_t const *context, std::false_type)
{
  using layout_type = typename layout::layout_of<P>::type;
  bytes_t message;
  ASSERT_TRUE (
      (layout::encode_header<P, Row> (message, context).has_value ()));
  typename layout_type::writer writer (message, context);
  ASSERT_TRUE (layout_type::template write_prefix<Row> (writer));
  dispatch_record<P> seen;
  seen.context = context;
  EXPECT_FALSE ((layout::dispatch_message<P> (
      view_of (message), index::frame_direction::rx, seen, context)))
      << P::protocol_name () << "." << Row::identifier ();
  EXPECT_EQ (seen.row, Row::identifier ()) << P::protocol_name ();
  EXPECT_EQ (seen.call, "reply message");
  EXPECT_EQ (seen.again, message);
  layout::decode_result_t<layout::bytes_view_t> const fields
      = layout::message_fields<P> (view_of (message));
  ASSERT_TRUE (fields.has_value ());
  EXPECT_EQ (fields->size (), 0u);
}

template <typename P, typename Row>
void
expect_row (field::decode_context_t const *context)
{
  bytes_t header;
  ASSERT_TRUE ((layout::encode_header<P, Row> (header, context).has_value ()))
      << P::protocol_name () << "." << Row::identifier ();
  bytes_t message;
  layout::encode_result_t const encoded
      = layout::encode_message_record<P, Row> (
          message, field::sample_value<typename Row::fields_type> (), context);
  ASSERT_TRUE (encoded.has_value ())
      << P::protocol_name () << "." << Row::identifier ()
      << ": the sample request does not encode: "
      << encoded.error ().message ();
  ASSERT_GE (message.size (), header.size ());
  EXPECT_EQ (bytes_t (message.begin (),
                      message.begin ()
                          + static_cast<std::ptrdiff_t> (header.size ())),
             header);
  expect_message_of_row<P, Row> (message, header.size (),
                                 index::frame_direction::tx, context);
  expect_reply<P, Row> (context, layout::has_core_reply<Row> ());
}

template <typename P, typename List> struct each_row;

template <typename P, typename... Rows>
struct each_row<P, dsl::type_list<Rows...>>
{
  static std::size_t
  check (field::decode_context_t const *context)
  {
    int const results[] = { 0, (expect_row<P, Rows> (context), 0)... };
    (void)results;
    return sizeof...(Rows);
  }
};
} // namespace detail

/**
 * Every row of layer `P`: its sample request and reply as messages, found
 * by the index and dispatched to the same row; returns the number of rows.
 * `context` gives the session values the decoders of the layer need.
 */
template <typename P>
std::size_t
expect_every_row_message (field::decode_context_t const *context = nullptr)
{
  return detail::each_row<P, typename dsl::commands_of<P>::type>::check (
      context);
}

/// A session that knows every value as 0 (the first case of the session
/// unions of the tables).
struct zero_session
{
  static bool
  lookup (void const *, char const *, std::int64_t &value)
  {
    value = 0;
    return true;
  }

  static field::decode_context_t
  context ()
  {
    field::decode_context_t const result = { nullptr, &zero_session::lookup };
    return result;
  }
};
} // namespace devices
} // namespace lumex_tests

#endif // !LUMEX_TESTS_CORE_PROTOCOL_DEVICES_MESSAGES_HPP
