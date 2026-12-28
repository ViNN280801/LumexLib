// Transfer masks start at zero on every completion, even in the middle
// of a field. Compare the entire export with a capture of zero input.
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/applied/transport/LumexTransport"
#include "lumex/applied/transport/testing/LumexExchangeDiagnostics.hpp"
#include "lumex/applied/transport/testing/LumexExchangeRecorder.hpp"
#include "lumex/applied/transport/testing/LumexExchangeReplay.hpp"

namespace
{
namespace tr = lumex::applied::transport;
using namespace tr::testing;
using bytes_t = std::vector<std::uint8_t>;

void
capture_split (exchange_options_t const &options, bytes_t const &field,
               std::size_t split, bytes_t &wire, std::string &report)
{
  exchange_recorder recorder (exchange_medium::stream, options);
  exchange_bytes_t const data (field);
  ASSERT_TRUE (recorder.record (0, 1, exchange_kind::open));
  ASSERT_TRUE (
      recorder.record (1, 1, exchange_kind::read, data.first (split)));
  ASSERT_TRUE (
      recorder.record (2, 1, exchange_kind::read, data.subspan (split)));
  ASSERT_TRUE (recorder.record (3, 1, exchange_kind::close));
  auto const snapshot = recorder.snapshot ();
  ASSERT_TRUE (encode_exchange (snapshot, wire));
  exchange_trace_t decoded;
  ASSERT_TRUE (decode_exchange (wire, decoded));
  ASSERT_EQ (4u, snapshot.events.size ());
  ASSERT_EQ (4u, decoded.events.size ());
  for (std::size_t i = 1; i <= 2; ++i)
    {
      auto const &event = decoded.events[i];
      auto const n = i == 1 ? split : field.size () - split;
      EXPECT_EQ (n, event.transferred);
      EXPECT_EQ (snapshot.events[i].bytes, event.bytes);
      EXPECT_EQ (snapshot.events[i].payload, event.payload);
      EXPECT_EQ (options.copy_payload ? exchange_payload::redacted
                                      : exchange_payload::omitted,
                 event.payload);
      EXPECT_EQ (bytes_t (options.copy_payload ? n : 0, 0), event.bytes);
    }
  exchange_replay_result_t position;
  position.sequence = 2;
  position.link = 1;
  position.elapsed_us = 1;
  position.expected = exchange_kind::read;
  report = describe_exchange (decoded, position, 42);
  EXPECT_NE (std::string::npos,
             report.find (options.copy_payload ? "redacted" : "omitted"));
  EXPECT_THROW ((void)exchange_replay (decoded), std::invalid_argument);
}

TEST (LumexCaptureSafety,
      GivenUnknownFieldBoundary_WhenSplitThenExportAndReportHideBothParts)
{
  bytes_t const marker = { 'Q', 'x', '7', 'V', 'j', '5', 'Z', 'p' };
  // Unknown field position requires metadata only. A separate policy masks
  // every byte when the maximum transfer length is known.
  for (bool copy : { false, true })
    {
      exchange_options_t options;
      options.copy_payload = copy;
      if (copy)
        options.masks.push_back ({ 0, marker.size () });
      for (std::size_t split = 1; split < marker.size (); ++split)
        {
          SCOPED_TRACE (split);
          SCOPED_TRACE (copy);
          bytes_t actual, reference;
          std::string report, expected;
          ASSERT_NO_FATAL_FAILURE (
              capture_split (options, marker, split, actual, report));
          ASSERT_NO_FATAL_FAILURE (capture_split (options,
                                                  bytes_t (marker.size (), 0),
                                                  split, reference, expected));
          EXPECT_EQ (reference, actual);
          EXPECT_EQ (expected, report);
        }
    }
}

TEST (LumexCaptureSafety,
      GivenCompletePrefix_WhenNextSessionDropsThenRejectReplayAndKeepWriting)
{
  exchange_options_t options;
  options.copy_payload = true;
  options.max_events = 2;
  exchange_recorder recorder (exchange_medium::stream, options);
  ASSERT_TRUE (recorder.record (0, 1, exchange_kind::open));
  ASSERT_TRUE (recorder.record (1, 1, exchange_kind::close));
  ASSERT_NO_THROW ((void)exchange_replay (recorder.snapshot ()));

  asio::io_context context;
  auto mock = make_mock_stream (context.get_executor ());
  bytes_t const request = { 0x31, 0x32 };
  bytes_t observed;
  mock.control.on_write (
      [&] (bytes_t const &chunk)
        { observed.insert (observed.end (), chunk.begin (), chunk.end ()); });
  mock.stream.async_open (
      [&] (std::error_code status)
        {
          ASSERT_FALSE (status);
          EXPECT_FALSE (
              recorder.record (2, 2, exchange_kind::open, {}, status));
          mock.stream.async_write_all (
              tr::const_bytes_t (request),
              [&] (std::error_code error, std::size_t n)
                {
                  ASSERT_FALSE (error);
                  ASSERT_EQ (request.size (), n);
                  EXPECT_FALSE (
                      recorder.record (3, 2, exchange_kind::write, request));
                  mock.stream.close ();
                  EXPECT_FALSE (recorder.record (4, 2, exchange_kind::close));
                });
        });
  context.run ();
  EXPECT_EQ (request, observed);
  bytes_t wire;
  ASSERT_TRUE (encode_exchange (recorder.snapshot (), wire));
  exchange_trace_t decoded;
  ASSERT_TRUE (decode_exchange (wire, decoded));
  EXPECT_EQ (2u, decoded.events.size ());
  EXPECT_EQ ("Incomplete exchange: first_dropped=3 dropped=3\n",
             describe_exchange (decoded, {}, 0));
  EXPECT_EQ (3u, decoded.dropped);
  EXPECT_THROW ((void)exchange_replay (decoded), std::invalid_argument);
}
TEST (LumexCaptureSafety, GivenZeroLimit_WhenOpenDropsThenReportFirstEvent)
{
  exchange_options_t options;
  options.max_events = 0;
  exchange_recorder recorder (exchange_medium::stream, options);
  EXPECT_FALSE (recorder.record (0, 1, exchange_kind::open));
  EXPECT_EQ ("Incomplete exchange: first_dropped=1 dropped=1\n",
             describe_exchange (recorder.snapshot (), {}, 0));
}
} // namespace
