// Completion recording, v1 wire compatibility and incomplete captures.

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/applied/transport/LumexTransport"
#include "lumex/applied/transport/error/LumexTransportErrc.hpp"
#include "lumex/applied/transport/log/LumexTransportLog.hpp"
#include "lumex/applied/transport/testing/LumexExchangeInspection.hpp"
#include "lumex/applied/transport/testing/LumexExchangeRecorder.hpp"

namespace
{
namespace tr = lumex::applied::transport;
using namespace tr::testing;
using tr::error::transport_errc;
using bytes_t = std::vector<std::uint8_t>;

exchange_options_t
with_bytes ()
{
  exchange_options_t options;
  options.copy_payload = true;
  return options;
}

// Literal v1 fixtures with an independently computed Adler-32 trailer.
bytes_t
datagram ()
{
  return { 76, 77,  69, 88, 1, 2, 1, 0, 0,  0,   0,   0, 0,   0, 0, 0, 0,
           0,  1,   0,  0,  0, 0, 0, 0, 0,  8,   7,   6, 5,   4, 3, 2, 1,
           1,  2,   0,  0,  0, 0, 0, 0, 3,  0,   0,   0, 0,   0, 0, 0, 3,
           5,  254, 0,  0,  0, 0, 0, 0, 17, 255, 124, 3, 201, 88 };
}

bytes_t
partial_timeout ()
{
  return { 76, 77, 69, 88, 1, 1, 1, 0, 0, 0, 8,   7, 6,  5, 4, 3,
           2,  1,  1,  0,  0, 0, 0, 0, 0, 0, 0,   0, 0,  0, 0, 0,
           0,  0,  1,  0,  0, 0, 0, 0, 0, 0, 2,   0, 0,  0, 0, 0,
           0,  0,  4,  8,  0, 1, 1, 0, 0, 0, 112, 1, 99, 76 };
}

// Weight each byte by its distance from the trailer. Mutated fields then
// reach the structural checks even when the checksum is checked first.
void
repair_trailer (bytes_t &buffer)
{
  std::size_t const n = buffer.size () - 4;
  std::size_t sum = 1, weighted = n;
  for (std::size_t i = 0; i < n; ++i)
    {
      sum += buffer[i];
      weighted += (n - i) * buffer[i];
    }
  auto const check = (weighted % 65521) * 65536 + sum % 65521;
  for (unsigned i = 0; i < 4; ++i)
    buffer[n + i] = static_cast<std::uint8_t> (check >> (8 * i));
}

TEST (LumexExchangeRecorder,
      GivenVersionOne_WhenInspectingThenKeepDecodeContract)
{
  exchange_recorder recorder (exchange_medium::stream, with_bytes ());
  ASSERT_TRUE (recorder.record (0, 1, exchange_kind::open));
  ASSERT_TRUE (
      recorder.record (3, 1, exchange_kind::read, bytes_t{ 0x40, 0x41 }));
  ASSERT_TRUE (recorder.record (5, 1, exchange_kind::close));
  bytes_t wire;
  ASSERT_TRUE (encode_exchange (recorder.snapshot (), wire));
  ASSERT_EQ (144u, wire.size ());
  EXPECT_TRUE (inspect_exchange (wire).empty ());
  exchange_trace_t previous;
  ASSERT_TRUE (decode_exchange (wire, previous));
  for (std::size_t size = 0; size < wire.size (); ++size)
    {
      auto const truncated = exchange_bytes_t (wire).first (size);
      EXPECT_FALSE (inspect_exchange (truncated).empty ());
      EXPECT_FALSE (decode_exchange (truncated, previous));
    }
  // Second record starts after the 18-byte header and one 40-byte open.
  wire[58 + 35] = 255;
  wire[58 + 36] = 1;
  EXPECT_EQ ("checksum mismatch", inspect_exchange (wire));
  repair_trailer (wire);
  EXPECT_EQ ("event=2 offset=58 link=1 t_us=3 read bytes=2: unsupported error "
             "domain or value",
             inspect_exchange (wire));
  EXPECT_FALSE (decode_exchange (wire, previous));
  wire[58 + 33] = 0x80;
  repair_trailer (wire);
  EXPECT_EQ ("event=2 offset=58 link=1 t_us=3 read bytes=2: invalid flags",
             inspect_exchange (wire));
  EXPECT_FALSE (decode_exchange (wire, previous));
  ASSERT_EQ (3u, previous.events.size ());
  EXPECT_EQ (bytes_t ({ 0x40, 0x41 }), previous.events[1].bytes);
}

TEST (LumexExchangeRecorder,
      GivenOmittedData_WhenDecodedThenInspectReplaySeparately)
{
  exchange_recorder recorder (exchange_medium::stream);
  ASSERT_TRUE (recorder.record (0, 1, exchange_kind::open));
  ASSERT_TRUE (
      recorder.record (3, 1, exchange_kind::read, bytes_t{ 0x40, 0x41 }));
  ASSERT_TRUE (recorder.record (5, 1, exchange_kind::close));
  bytes_t wire;
  ASSERT_TRUE (encode_exchange (recorder.snapshot (), wire));
  exchange_trace_t previous;
  ASSERT_TRUE (decode_exchange (wire, previous));
  EXPECT_EQ ("event=2 link=1 t_us=3 read bytes=2: payload omitted",
             inspect_exchange (wire));
}

void
unexpected_log (tr::log::log_record_t const &)
{
  ADD_FAILURE () << "Recorder invoked the transport log sink";
}

TEST (LumexExchangeRecorder,
      GivenOptInPayload_WhenSourceChangesThenSnapshotOwnsBytes)
{
  auto options = with_bytes ();
  exchange_recorder recorder (exchange_medium::datagram, options);
  options.copy_payload = false;
  bytes_t data = { 0, 17, 255 };
  ASSERT_TRUE (recorder.record (0x0102030405060708ULL, 513,
                                exchange_kind::read, data, {}, false, 254));
  data.assign (3, 0);
  auto trace = recorder.snapshot ();
  ASSERT_EQ (trace.events.size (), 1u);
  bytes_t encoded;
  ASSERT_TRUE (encode_exchange (trace, encoded));
  EXPECT_EQ (encoded, datagram ());
  trace.events.front ().bytes.clear ();
  EXPECT_EQ (recorder.snapshot ().events.front ().bytes.size (), 3u);

  ASSERT_TRUE (decode_exchange (datagram (), trace));
  ASSERT_EQ (trace.events.size (), 1u);
  auto const &event = trace.events.front ();
  EXPECT_EQ (trace.medium, exchange_medium::datagram);
  EXPECT_EQ (event.kind, exchange_kind::read);
  EXPECT_EQ (event.sequence, 1u);
  EXPECT_EQ (event.elapsed_us, 0x0102030405060708ULL);
  EXPECT_EQ (event.link, 513u);
  EXPECT_TRUE (event.has_report_id);
  EXPECT_EQ (event.report_id, 254);
  EXPECT_EQ (event.payload, exchange_payload::copied);
  EXPECT_EQ (event.bytes, bytes_t ({ 0, 17, 255 }));
}

TEST (LumexExchangeRecorder,
      GivenDefaults_WhenWriteTimesOutThenOnlyMetadataSurvives)
{
  exchange_recorder recorder (exchange_medium::stream);
  bytes_t data = { 33, 44 };
  ASSERT_TRUE (recorder.record (0, 1, exchange_kind::write, data,
                                transport_errc::timeout, true));
  auto trace = recorder.snapshot ();
  trace.dropped = 0x0102030405060708ULL;
  bytes_t encoded;
  ASSERT_TRUE (encode_exchange (trace, encoded));
  EXPECT_EQ (encoded, partial_timeout ());
  exchange_trace_t decoded;
  ASSERT_TRUE (decode_exchange (partial_timeout (), decoded));
  ASSERT_EQ (decoded.events.size (), 1u);
  auto const &event = decoded.events.front ();
  EXPECT_EQ (decoded.dropped, 0x0102030405060708ULL);
  EXPECT_EQ (event.transferred, 2u);
  EXPECT_EQ (event.error, transport_errc::timeout);
  EXPECT_TRUE (event.partial);
  EXPECT_EQ (event.payload, exchange_payload::omitted);
  EXPECT_TRUE (event.bytes.empty ());
  EXPECT_FALSE (event.has_report_id);
}

TEST (LumexExchangeRecorder,
      GivenEmptyMessage_WhenCapturedThenPreservePresenceAndReportZero)
{
  exchange_recorder recorder (exchange_medium::datagram, with_bytes ());
  ASSERT_TRUE (recorder.record (0, 1, exchange_kind::open));
  ASSERT_TRUE (recorder.record (2, 1, exchange_kind::read, {}, {}, false, 0));
  ASSERT_TRUE (recorder.record (2, 1, exchange_kind::write));
  ASSERT_TRUE (recorder.record (2, 1, exchange_kind::close));
  exchange_trace_t trace;
  bytes_t encoded;
  ASSERT_TRUE (encode_exchange (recorder.snapshot (), encoded));
  ASSERT_TRUE (decode_exchange (encoded, trace));
  ASSERT_EQ (trace.events.size (), 4u);
  EXPECT_EQ (trace.events[0].payload, exchange_payload::omitted);
  EXPECT_EQ (trace.events[1].payload, exchange_payload::copied);
  EXPECT_EQ (trace.events[1].transferred, 0u);
  EXPECT_TRUE (trace.events[1].has_report_id);
  EXPECT_EQ (trace.events[1].report_id, 0);
  EXPECT_EQ (trace.events[2].kind, exchange_kind::write);
  EXPECT_FALSE (trace.events[2].has_report_id);
  EXPECT_EQ (trace.events[3].payload, exchange_payload::omitted);
}

TEST (LumexExchangeRecorder,
      GivenMasks_WhenOverlappingThenPersistOnlyUnmaskedRanges)
{
  auto options = with_bytes ();
  auto const last = (std::numeric_limits<std::size_t>::max) ();
  options.masks
      = { { 5, last }, { 2, 2 }, { 1, 2 }, { 0, 0 }, { last, last } };
  exchange_recorder recorder (exchange_medium::stream, options);
  options.masks.clear ();
  bytes_t const data = { 12, 91, 92, 93, 34, 94, 95 };
  ASSERT_TRUE (recorder.record (0, 1, exchange_kind::read, data));
  ASSERT_TRUE (recorder.record (0, 1, exchange_kind::write, data));
  ASSERT_TRUE (recorder.record (0, 1, exchange_kind::read, bytes_t{ 3 }));
  auto trace = recorder.snapshot ();
  ASSERT_EQ (trace.events.size (), 3u);
  bytes_t const masked = { 12, 0, 0, 0, 34, 0, 0 };
  EXPECT_EQ (trace.events[0].bytes, masked);
  EXPECT_EQ (trace.events[1].bytes, masked);
  EXPECT_EQ (trace.events[2].payload, exchange_payload::copied);
  EXPECT_EQ (trace.events[2].bytes, bytes_t{ 3 });

  bytes_t encoded;
  ASSERT_TRUE (encode_exchange (trace, encoded));
  ASSERT_TRUE (decode_exchange (encoded, trace));
  ASSERT_EQ (trace.events.size (), 3u);
  EXPECT_EQ (trace.events[0].payload, exchange_payload::redacted);
  EXPECT_EQ (trace.events[0].bytes, masked);
  EXPECT_EQ (trace.events[1].payload, exchange_payload::redacted);
  EXPECT_EQ (trace.events[1].bytes, masked);
}

TEST (LumexExchangeRecorder,
      GivenLimits_WhenFullThenFreezePrefixAndCountEveryDrop)
{
  auto options = with_bytes ();
  options.max_payload_bytes = 2;
  options.max_events = 3;
  exchange_recorder recorder (exchange_medium::stream, options);
  bytes_t const two = { 1, 2 };
  ASSERT_TRUE (recorder.record (0, 1, exchange_kind::read, two));
  EXPECT_FALSE (recorder.record (1, 1, exchange_kind::write, two));
  EXPECT_FALSE (recorder.record (2, 1, exchange_kind::close));
  auto trace = recorder.snapshot ();
  ASSERT_EQ (trace.events.size (), 1u);
  EXPECT_EQ (trace.events[0].bytes, two);
  EXPECT_EQ (trace.dropped, 2u);

  options.copy_payload = false;
  options.max_events = 1;
  options.max_payload_bytes = 0;
  exchange_recorder metadata (exchange_medium::stream, options);
  EXPECT_TRUE (metadata.record (0, 1, exchange_kind::read, two));
  EXPECT_FALSE (metadata.record (0, 1, exchange_kind::close));
  EXPECT_EQ (metadata.snapshot ().dropped, 1u);

  options.max_events = 0;
  exchange_recorder none (exchange_medium::stream, options);
  EXPECT_FALSE (none.record (0, 1, exchange_kind::open));
  EXPECT_TRUE (none.snapshot ().events.empty ());
  EXPECT_EQ (none.snapshot ().dropped, 1u);
}

TEST (LumexExchangeRecorder,
      GivenInstalledSink_WhenRecordingThenLeaveLoggingAlone)
{
  auto options = with_bytes ();
  options.enabled = false;
  exchange_recorder disabled (exchange_medium::stream, options);
  exchange_recorder enabled (exchange_medium::stream);
  auto const saved = tr::log::get_log_sink ();
  tr::log::set_log_sink (&unexpected_log);
  EXPECT_FALSE (disabled.record (0, 1, exchange_kind::read, bytes_t{ 12 }));
  EXPECT_EQ (tr::log::get_log_sink (), &unexpected_log);
  EXPECT_TRUE (enabled.record (0, 1, exchange_kind::open));
  EXPECT_EQ (tr::log::get_log_sink (), &unexpected_log);
  tr::log::set_log_sink (saved);
  EXPECT_TRUE (disabled.snapshot ().events.empty ());
  EXPECT_EQ (disabled.snapshot ().dropped, 0u);
}

TEST (LumexExchangeRecorder,
      GivenReopen_WhenOldRequestCancelsThenRetainOriginalGeneration)
{
  exchange_recorder recorder (exchange_medium::stream, with_bytes ());
  ASSERT_TRUE (recorder.record (0, 1, exchange_kind::open));
  ASSERT_TRUE (recorder.record (1, 1, exchange_kind::read, {},
                                transport_errc::disconnected));
  ASSERT_TRUE (recorder.record (1, 2, exchange_kind::open));
  ASSERT_TRUE (recorder.record (1, 1, exchange_kind::write, {},
                                transport_errc::cancelled));
  ASSERT_TRUE (recorder.record (2, 2, exchange_kind::close));
  bytes_t encoded;
  exchange_trace_t trace;
  ASSERT_TRUE (encode_exchange (recorder.snapshot (), encoded));
  ASSERT_TRUE (decode_exchange (encoded, trace));
  ASSERT_EQ (trace.events.size (), 5u);
  EXPECT_EQ (trace.events[1].error, transport_errc::disconnected);
  EXPECT_EQ (trace.events[2].link, 2u);
  EXPECT_EQ (trace.events[3].sequence, 4u);
  EXPECT_EQ (trace.events[3].link, 1u);
  EXPECT_EQ (trace.events[3].error, transport_errc::cancelled);
}

TEST (LumexExchangeRecorder,
      GivenNativeCodes_WhenDecodedLocallyThenKeepValueAndCategory)
{
  exchange_recorder recorder (exchange_medium::stream);
  std::error_code const system (-123, std::system_category ());
  std::error_code const generic (123, std::generic_category ());
  ASSERT_TRUE (recorder.record (0, 1, exchange_kind::open, {}, system));
  ASSERT_TRUE (recorder.record (1, 2, exchange_kind::open, {}, generic));
  bytes_t encoded;
  exchange_trace_t trace;
  ASSERT_TRUE (encode_exchange (recorder.snapshot (), encoded));
  ASSERT_TRUE (decode_exchange (encoded, trace));
  ASSERT_EQ (trace.events.size (), 2u);
  EXPECT_EQ (trace.events[0].error, system);
  EXPECT_EQ (trace.events[1].error, generic);
  encoded[53] = encoded[53] == 2 ? 4 : 2;
  repair_trailer (encoded);
  EXPECT_FALSE (decode_exchange (encoded, trace));
}

TEST (LumexExchangeRecorder,
      GivenMockFailureMidWrite_WhenRecordingThenCopyOnlyAcceptedPrefix)
{
  asio::io_context context;
  exchange_recorder recorder (exchange_medium::stream, with_bytes ());
  auto mock = make_mock_stream (context.get_executor ());
  bytes_t request = { 1, 2, 3, 4 };
  bytes_t observed;
  mock.control.on_write (
      [&observed] (bytes_t const &chunk)
        { observed.insert (observed.end (), chunk.begin (), chunk.end ()); });
  mock.control.set_write_chunk (2);
  mock.control.fail_write_after (1, transport_errc::timeout);
  mock.stream.async_open (
      [&] (std::error_code status)
        {
          ASSERT_FALSE (status);
          ASSERT_TRUE (
              recorder.record (0, 1, exchange_kind::open, {}, status));
          mock.stream.async_write_all (
              tr::const_bytes_t (request),
              [&] (std::error_code error, std::size_t n)
                {
                  ASSERT_LE (n, request.size ());
                  EXPECT_TRUE (
                      recorder.record (10, 1, exchange_kind::write,
                                       exchange_bytes_t (request).first (n),
                                       error, n < request.size ()));
                  request.assign (4, 0);
                });
        });
  context.run ();
  mock.control.on_write ({});
  auto const trace = recorder.snapshot ();
  ASSERT_EQ (trace.events.size (), 2u);
  EXPECT_EQ (observed, bytes_t ({ 1, 2 }));
  EXPECT_EQ (trace.events[1].bytes, observed);
  EXPECT_EQ (trace.events[1].error, transport_errc::timeout);
  EXPECT_TRUE (trace.events[1].partial);
  EXPECT_EQ (trace.events[1].transferred, 2u);
}

TEST (LumexExchangeRecorder,
      GivenConcurrentDevices_WhenTimestampsTieThenSequencesRemainLocal)
{
  exchange_recorder first (exchange_medium::stream, with_bytes ());
  exchange_recorder second (exchange_medium::stream, with_bytes ());
  auto produce = [&first, &second] (std::uint8_t producer)
    {
      for (std::size_t i = 0; i < 128; ++i)
        {
          EXPECT_TRUE (first.record (
              0, 1, exchange_kind::read,
              bytes_t{ 1, producer, static_cast<std::uint8_t> (i) }));
          EXPECT_TRUE (second.record (
              0, 2, exchange_kind::write,
              bytes_t{ 2, producer, static_cast<std::uint8_t> (i) }));
        }
    };
  std::thread worker (produce, 0);
  produce (1);
  worker.join ();
  for (auto const *device : { &first, &second })
    {
      auto const trace = device->snapshot ();
      ASSERT_EQ (trace.events.size (), 256u);
      EXPECT_EQ (trace.dropped, 0u);
      std::size_t counts[2] = {};
      for (std::size_t i = 0; i < trace.events.size (); ++i)
        {
          auto const &event = trace.events[i];
          EXPECT_EQ (event.sequence, i + 1);
          auto const id = device == &first ? 1u : 2u;
          EXPECT_EQ (event.link, id);
          ASSERT_EQ (event.bytes.size (), 3u);
          EXPECT_EQ (event.bytes[0], id);
          ASSERT_LT (event.bytes[1], 2u);
          EXPECT_EQ (event.bytes[2], counts[event.bytes[1]]);
          ++counts[event.bytes[1]];
        }
      EXPECT_EQ (counts[0], 128u);
      EXPECT_EQ (counts[1], 128u);
    }
}

TEST (LumexExchangeRecorder,
      GivenInvalidMetadata_WhenRejectedThenDoNotHideTheGap)
{
  auto options = with_bytes ();
  options.masks.resize (65);
  EXPECT_THROW (exchange_recorder (exchange_medium::stream, options),
                std::invalid_argument);
  EXPECT_THROW (exchange_recorder (static_cast<exchange_medium> (0)),
                std::invalid_argument);

  exchange_recorder recorder (exchange_medium::stream);
  ASSERT_TRUE (recorder.record (5, 1, exchange_kind::open));
  EXPECT_FALSE (recorder.record (4, 1, exchange_kind::read));
  EXPECT_FALSE (recorder.record (6, 1, exchange_kind::close));
  EXPECT_EQ (recorder.snapshot ().dropped, 2u);

  EXPECT_FALSE (exchange_recorder (exchange_medium::stream)
                    .record (0, 0, exchange_kind::open));
  EXPECT_FALSE (exchange_recorder (exchange_medium::stream)
                    .record (0, 1, exchange_kind::open, bytes_t{ 1 }));
  EXPECT_FALSE (exchange_recorder (exchange_medium::stream)
                    .record (0, 1, exchange_kind::write, {}, {}, false, 0));
  EXPECT_FALSE (exchange_recorder (exchange_medium::datagram)
                    .record (0, 1, exchange_kind::write, {}, {}, false, 256));
  EXPECT_FALSE (exchange_recorder (exchange_medium::datagram)
                    .record (0, 1, exchange_kind::read, {}, {}, false, -2));
  EXPECT_FALSE (
      exchange_recorder (exchange_medium::stream)
          .record (0, 1, exchange_kind::close, std::vector<std::uint8_t> (),
                   std::error_code (999, tr::error::transport_category ())));
}

TEST (LumexExchangeRecorder,
      GivenInterruptedOrCorruptWrites_WhenDecodingThenKeepPriorOutput)
{
  auto const data = datagram ();
  exchange_trace_t output;
  ASSERT_TRUE (decode_exchange (partial_timeout (), output));
  for (std::size_t i = 0; i < data.size (); ++i)
    {
      SCOPED_TRACE (i);
      EXPECT_FALSE (
          decode_exchange (exchange_bytes_t (data).first (i), output));
      auto damaged = data;
      damaged[i] ^= 1u;
      EXPECT_FALSE (decode_exchange (damaged, output));
    }
  bytes_t check;
  ASSERT_TRUE (encode_exchange (output, check));
  EXPECT_EQ (check, partial_timeout ());
}

TEST (LumexExchangeRecorder,
      GivenValidChecksums_WhenFieldsDisagreeThenRejectBeforePublication)
{
  exchange_trace_t output;
  output.dropped = 12;
  struct mutation_t
  {
    std::size_t offset;
    std::uint8_t value;
  };
  mutation_t const changes[] = {
    { 0, 0 },    { 4, 2 },    { 5, 9 },
    { 5, 1 }, // signature, version and medium
    { 6, 0 },    { 6, 2 },    { 8, 1 },
    { 18, 2 },                // count and sequence
    { 42, 4 },   { 49, 255 }, // truncated and oversized payloads
    { 50, 0 },   { 50, 1 },   { 51, 3 },
    { 51, 1 },   { 51, 21 },            // kind and flags
    { 53, 255 }, { 53, 1 },   { 54, 1 } // domain/code mismatch
  };
  for (auto const &change : changes)
    {
      SCOPED_TRACE (change.offset);
      auto data = datagram ();
      data[change.offset] = change.value;
      repair_trailer (data);
      EXPECT_FALSE (decode_exchange (data, output));
      EXPECT_EQ (output.dropped, 12u);
    }
  auto data = datagram ();
  data.push_back (0);
  repair_trailer (data);
  EXPECT_FALSE (decode_exchange (data, output));
  EXPECT_EQ (output.dropped, 12u);
}

TEST (LumexExchangeRecorder,
      GivenEditedTrace_WhenInvalidThenLeaveEncodingUntouched)
{
  exchange_trace_t trace;
  ASSERT_TRUE (decode_exchange (datagram (), trace));
  ASSERT_TRUE (valid_exchange (trace));
  auto &event = trace.events.front ();
  event.bytes.pop_back ();
  EXPECT_FALSE (valid_exchange (trace));
  bytes_t output = { 17 };
  EXPECT_FALSE (encode_exchange (trace, output));
  EXPECT_EQ (output, bytes_t{ 17 });
  event.payload = exchange_payload::omitted;
  EXPECT_FALSE (valid_exchange (trace));
  event.bytes.clear ();
  EXPECT_TRUE (valid_exchange (trace));
  event.link = 0;
  EXPECT_FALSE (valid_exchange (trace));
  event.link = 1;
  auto next = event;
  next.sequence = 2;
  --next.elapsed_us;
  trace.events.push_back (next);
  EXPECT_FALSE (valid_exchange (trace));
  trace.events.back ().elapsed_us = trace.events[0].elapsed_us;
  EXPECT_TRUE (valid_exchange (trace));
  trace.events.resize (KEXCHANGE_MAX_EVENTS + 1);
  EXPECT_FALSE (valid_exchange (trace));
}

// Measure the call boundary, excluding setup, snapshots and serialization.
// Use a fresh recorder per batch. Time is informational, never a pass
// criterion.
TEST (LumexExchangeRecorder,
      GivenThreeCaptureModes_WhenRecordingThenMeasureMedianCost)
{
  std::size_t const count = 2048;
  bytes_t const data (32, 12);
  std::vector<std::int64_t> samples[3];
  for (int run = 0; run < 8; ++run)
    for (int j = 0; j < 3; ++j)
      {
        int const mode = (run + j) % 3;
        exchange_options_t options;
        options.enabled = mode != 0;
        options.copy_payload = mode == 2;
        exchange_recorder recorder (exchange_medium::stream, options);
        std::size_t retained = 0;
        auto const start = std::chrono::steady_clock::now ();
        for (std::size_t i = 0; i < count; ++i)
          if (recorder.record (i, 1, exchange_kind::write, data))
            ++retained;
        auto const elapsed = std::chrono::steady_clock::now () - start;
        auto const trace = recorder.snapshot ();
        ASSERT_EQ (retained, options.enabled ? count : 0u);
        ASSERT_EQ (trace.events.size (), retained);
        EXPECT_EQ (trace.dropped, 0u);
        for (auto const &event : trace.events)
          {
            EXPECT_EQ (event.transferred, data.size ());
            EXPECT_EQ (event.bytes.size (),
                       options.copy_payload ? data.size () : 0u);
          }
        if (run != 0)
          samples[mode].push_back (
              std::chrono::duration_cast<std::chrono::nanoseconds> (elapsed)
                  .count ());
      }
  char const *names[] = { "disabled_ns", "metadata_ns", "copy_ns" };
  for (int i = 0; i < 3; ++i)
    {
      std::sort (samples[i].begin (), samples[i].end ());
      RecordProperty (
          names[i],
          std::to_string (samples[i][3] / static_cast<std::int64_t> (count)));
    }
}
} // namespace
