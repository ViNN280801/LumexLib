// Replay through the ordinary client interfaces, without a device or a clock.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <stdexcept>
#include <system_error>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/applied/transport/LumexTransport"
#include "lumex/applied/transport/testing/LumexExchangeRecorder.hpp"
#include "lumex/applied/transport/testing/LumexExchangeReplay.hpp"

namespace
{
namespace tr = lumex::applied::transport;
namespace tt = tr::testing;
using bytes_t = std::vector<std::uint8_t>;
using kind = tt::exchange_kind;
using medium = tt::exchange_medium;
using status = tt::exchange_replay_status;
using tr::error::transport_errc;
using tt::exchange_replay;

tt::exchange_options_t
capture ()
{
  tt::exchange_options_t options;
  options.copy_payload = true;
  return options;
}

tr::datagram::message_t
message (std::uint8_t id, bytes_t bytes)
{
  tr::datagram::message_t result;
  result.report_id = id;
  result.payload = std::move (bytes);
  return result;
}

class LumexExchangeReplay : public ::testing::Test
{
protected:
  asio::io_context context;
  tt::exchange_recorder stream_trace{ medium::stream, capture () };
  tt::exchange_recorder datagrams{ medium::datagram, capture () };

  // Each completion checks its own result. Draining also detects a missing
  // handler, even if nothing is keeping the context alive.
  std::function<void (std::error_code)>
  done (std::error_code expected = {})
  {
    ++pending_;
    return [this, expected] (std::error_code error)
      {
        --pending_;
        EXPECT_EQ (expected, error);
      };
  }

  std::function<void (std::error_code, std::size_t)>
  transfer (std::size_t count, std::error_code expected = {})
  {
    auto const check = done (expected);
    return [check, count] (std::error_code error, std::size_t transferred)
      {
        check (error);
        EXPECT_EQ (count, transferred);
      };
  }

  std::function<void (std::error_code, tr::datagram::message_t)>
  received (std::uint8_t id, bytes_t bytes, std::error_code expected = {})
  {
    auto const check = done (expected);
    return [id, bytes, check] (std::error_code error,
                               tr::datagram::message_t actual)
      {
        check (error);
        EXPECT_EQ (id, actual.report_id);
        EXPECT_EQ (bytes, actual.payload);
      };
  }

  void
  drain ()
  {
    if (context.stopped ())
      context.restart ();
    context.poll ();
    EXPECT_EQ (0, pending_);
  }

  template <typename Transport>
  void
  open (Transport &transport)
  {
    transport.async_open (done ());
    drain ();
    ASSERT_TRUE (transport.is_open ());
  }

  tt::exchange_trace_t
  request ()
  {
    bytes_t const command = { 1, 2, 3 };
    EXPECT_TRUE (stream_trace.record (0, 1, kind::open));
    EXPECT_TRUE (stream_trace.record (1, 1, kind::write, command));
    EXPECT_TRUE (stream_trace.record (2, 1, kind::close));
    return stream_trace.snapshot ();
  }

  std::error_code const mismatch
      = std::make_error_code (std::errc::protocol_error);

private:
  int pending_ = 0;
};

TEST_F (LumexExchangeReplay, RoundTripSplitsAndJoinsBothDirections)
{
  bytes_t const a = { 0, 0xff, 2 };
  bytes_t const b = { 3, 4 };
  ASSERT_TRUE (stream_trace.record (0, 1, kind::open));
  ASSERT_TRUE (stream_trace.record (1, 1, kind::write, a));
  ASSERT_TRUE (stream_trace.record (1, 1, kind::write, b));
  ASSERT_TRUE (stream_trace.record (2, 1, kind::read, b));
  ASSERT_TRUE (stream_trace.record (3, 1, kind::read, a));
  ASSERT_TRUE (stream_trace.record (4, 1, kind::close));
  bytes_t encoded;
  ASSERT_TRUE (tt::encode_exchange (stream_trace.snapshot (), encoded));
  tt::exchange_trace_t trace;
  ASSERT_TRUE (tt::decode_exchange (encoded, trace));

  exchange_replay replay (trace);
  trace.events.clear ();
  auto stream = replay.make_stream (context.get_executor ());
  open (stream);
  bytes_t const first = { 0 }, rest = { 0xff, 2, 3, 4 };
  stream.async_write_some (first, transfer (1));
  drain ();
  EXPECT_EQ (1u, replay.result ().offset);
  stream.async_write_all (rest, transfer (4));
  drain ();
  EXPECT_EQ (kind::read, replay.result ().expected);
  EXPECT_EQ (status::pending, replay.result ().status);
  bytes_t prefix (1), tail (6, 0x77);
  stream.async_read_some (prefix, transfer (1));
  stream.async_read_some (tail, transfer (4));
  drain ();
  EXPECT_EQ (bytes_t ({ 3 }), prefix);
  EXPECT_EQ (bytes_t ({ 4, 0, 0xff, 2, 0x77, 0x77 }), tail);
  EXPECT_EQ (kind::close, replay.result ().expected);
  EXPECT_EQ (status::pending, replay.result ().status);
  stream.close ();
  drain ();
  EXPECT_EQ (status::complete, replay.result ().status);
}

TEST_F (LumexExchangeReplay, FirstBadByteSurvivesLateTraffic)
{
  exchange_replay replay (request ());
  auto stream = replay.make_stream (context.get_executor ());
  open (stream);
  bytes_t const a = { 1 }, b = { 2, 4 }, late = { 2, 3 };
  stream.async_write_some (a, transfer (1));
  stream.async_write_some (b, transfer (0, mismatch));
  stream.async_write_some (late, transfer (0, mismatch));
  stream.close ();
  drain ();
  auto const result = replay.result ();
  EXPECT_EQ (status::byte_mismatch, result.status);
  EXPECT_EQ (2u, result.sequence);
  EXPECT_EQ (kind::write, result.expected);
  EXPECT_EQ (kind::write, result.actual);
  EXPECT_EQ (1u, result.link);
  EXPECT_EQ (1u, result.elapsed_us);
  EXPECT_EQ (2u, result.offset);
}

TEST_F (LumexExchangeReplay, MismatchInSecondEventRejectsTheWholeWrite)
{
  bytes_t const first = { 1, 2 }, second = { 3, 4 };
  ASSERT_TRUE (stream_trace.record (0, 1, kind::open));
  ASSERT_TRUE (stream_trace.record (1, 1, kind::write, first));
  ASSERT_TRUE (stream_trace.record (2, 1, kind::write, second));
  ASSERT_TRUE (stream_trace.record (3, 1, kind::close));
  exchange_replay replay (stream_trace.snapshot ());
  auto stream = replay.make_stream (context.get_executor ());
  open (stream);

  bytes_t const joined = { 1, 2, 3, 9 };
  stream.async_write_some (joined, transfer (0, mismatch));
  drain ();
  auto const result = replay.result ();
  EXPECT_EQ (status::byte_mismatch, result.status);
  EXPECT_EQ (3u, result.sequence);
  EXPECT_EQ (1u, result.offset);
}

TEST_F (LumexExchangeReplay, MissingCommandStaysPendingUntilPrematureClose)
{
  exchange_replay replay (request ());
  auto stream = replay.make_stream (context.get_executor ());
  open (stream);
  EXPECT_EQ (status::pending, replay.result ().status);
  stream.close ();
  drain ();
  EXPECT_EQ (status::unexpected_event, replay.result ().status);
  EXPECT_EQ (kind::write, replay.result ().expected);
  EXPECT_EQ (kind::close, replay.result ().actual);
}

TEST_F (LumexExchangeReplay, ExtraCommandFailsBeforeClose)
{
  exchange_replay replay (request ());
  auto stream = replay.make_stream (context.get_executor ());
  open (stream);
  bytes_t const command = { 1, 2, 3 };
  stream.async_write_some (command, transfer (3));
  stream.async_write_some (command, transfer (0, mismatch));
  drain ();
  EXPECT_EQ (status::unexpected_event, replay.result ().status);
  EXPECT_EQ (kind::close, replay.result ().expected);
  EXPECT_EQ (kind::write, replay.result ().actual);
}

TEST_F (LumexExchangeReplay, OneWriteCannotAppendBytesPastAnEventBarrier)
{
  exchange_replay replay (request ());
  auto stream = replay.make_stream (context.get_executor ());
  open (stream);
  bytes_t const command = { 1, 2, 3, 4 };
  stream.async_write_some (command, transfer (0, mismatch));
  drain ();
  EXPECT_EQ (status::length_mismatch, replay.result ().status);
  EXPECT_EQ (3u, replay.result ().offset);
}

TEST_F (LumexExchangeReplay, UnreadInputCannotBeSkippedByReopening)
{
  bytes_t const welcome = { 0, 3 };
  ASSERT_TRUE (stream_trace.record (0, 1, kind::open));
  ASSERT_TRUE (stream_trace.record (1, 1, kind::read, welcome));
  ASSERT_TRUE (stream_trace.record (2, 1, kind::close));
  ASSERT_TRUE (stream_trace.record (3, 2, kind::open));
  ASSERT_TRUE (stream_trace.record (4, 2, kind::close));
  exchange_replay replay (stream_trace.snapshot ());
  auto stream = replay.make_stream (context.get_executor ());
  open (stream);
  bytes_t byte (1);
  stream.async_read_some (byte, transfer (1));
  stream.close ();
  stream.async_open (done (mismatch));
  drain ();
  EXPECT_EQ (status::unexpected_event, replay.result ().status);
  EXPECT_EQ (kind::read, replay.result ().expected);
  EXPECT_EQ (kind::close, replay.result ().actual);
  EXPECT_EQ (1u, replay.result ().offset);
  EXPECT_EQ (1u, replay.result ().link);
}

TEST_F (LumexExchangeReplay, TimeoutLateReplyAndReopenKeepOrderAcrossHandlers)
{
  bytes_t const reply = { 6 }, greeting = { 9 };
  ASSERT_TRUE (
      stream_trace.record (0, 1, kind::open, {}, transport_errc::timeout));
  ASSERT_TRUE (stream_trace.record (1, 2, kind::open));
  ASSERT_TRUE (
      stream_trace.record (2, 2, kind::read, {}, transport_errc::timeout));
  ASSERT_TRUE (stream_trace.record (3, 2, kind::read, reply));
  ASSERT_TRUE (stream_trace.record (4, 2, kind::read, {},
                                    transport_errc::disconnected));
  ASSERT_TRUE (stream_trace.record (4, 2, kind::close));
  ASSERT_TRUE (stream_trace.record (5, 3, kind::open));
  ASSERT_TRUE (stream_trace.record (5, 3, kind::read, greeting));
  ASSERT_TRUE (stream_trace.record (5, 3, kind::close));
  exchange_replay replay (stream_trace.snapshot ());
  auto stream = replay.make_stream (context.get_executor ());
  stream.async_open (done (transport_errc::timeout));
  drain ();
  ASSERT_FALSE (stream.is_open ());
  open (stream);
  bytes_t timeout (1, 3), late (2, 0), lost (1, 7), welcome (1);
  stream.async_read_some (timeout, transfer (0, transport_errc::timeout));
  stream.async_read_some (late, transfer (1));
  stream.async_read_some (lost, transfer (0, transport_errc::disconnected));
  stream.close ();
  stream.async_open (done ());
  stream.async_read_some (welcome, transfer (1));
  stream.close ();
  drain ();
  EXPECT_EQ (bytes_t ({ 3 }), timeout);
  EXPECT_EQ (bytes_t ({ 6, 0 }), late);
  EXPECT_EQ (bytes_t ({ 7 }), lost);
  EXPECT_EQ (greeting, welcome);
  EXPECT_EQ (3u, replay.result ().link);
  EXPECT_EQ (status::complete, replay.result ().status);
}

TEST_F (LumexExchangeReplay,
        PartialWritesAndReadErrorsRetainTheTransferredPrefix)
{
  bytes_t const a = { 1, 2 }, b = { 3 }, request_bytes = { 1, 2, 3, 4 };
  ASSERT_TRUE (stream_trace.record (0, 1, kind::open));
  ASSERT_TRUE (stream_trace.record (1, 1, kind::write, a, {}, true));
  ASSERT_TRUE (stream_trace.record (2, 1, kind::write, b,
                                    transport_errc::timeout, true));
  ASSERT_TRUE (stream_trace.record (3, 1, kind::read));
  ASSERT_TRUE (stream_trace.record (4, 1, kind::read, a,
                                    transport_errc::disconnected, true));
  exchange_replay replay (stream_trace.snapshot ());
  auto stream = replay.make_stream (context.get_executor ());
  open (stream);
  stream.async_write_all (request_bytes,
                          transfer (3, transport_errc::timeout));
  drain ();
  bytes_t empty (1, 9), first (1), last (1);
  stream.async_read_some (empty, transfer (0));
  stream.async_read_some (first, transfer (1));
  stream.async_read_some (last, transfer (1, transport_errc::disconnected));
  drain ();
  EXPECT_EQ (bytes_t ({ 9 }), empty);
  EXPECT_EQ (bytes_t ({ 1 }), first);
  EXPECT_EQ (bytes_t ({ 2 }), last);
  EXPECT_EQ (status::complete, replay.result ().status);
  stream.async_write_some (b, transfer (0, mismatch));
  drain ();
  EXPECT_EQ (status::unexpected_event, replay.result ().status);
  EXPECT_EQ (6u, replay.result ().sequence);
}

TEST_F (LumexExchangeReplay, ZeroBytePartialWritePreservesTheRetry)
{
  bytes_t const command = { 11 };
  ASSERT_TRUE (stream_trace.record (0, 1, kind::open));
  ASSERT_TRUE (stream_trace.record (1, 1, kind::write, {}, {}, true));
  ASSERT_TRUE (stream_trace.record (2, 1, kind::write, command));
  ASSERT_TRUE (stream_trace.record (3, 1, kind::close));
  exchange_replay replay (stream_trace.snapshot ());
  auto stream = replay.make_stream (context.get_executor ());
  open (stream);
  stream.async_write_some (command, transfer (0));
  drain ();
  EXPECT_EQ (status::pending, replay.result ().status);
  EXPECT_EQ (3u, replay.result ().sequence);
  stream.async_write_some (command, transfer (1));
  stream.close ();
  drain ();
  EXPECT_EQ (status::complete, replay.result ().status);
}

TEST_F (LumexExchangeReplay, EmptyAndPartialStreamTransfersAreDistinct)
{
  for (auto direction : { kind::write, kind::read })
    {
      tt::exchange_recorder recorder (medium::stream, capture ());
      ASSERT_TRUE (recorder.record (0, 1, kind::open));
      ASSERT_TRUE (recorder.record (1, 1, direction, {}, {}, true));
      ASSERT_TRUE (recorder.record (2, 1, kind::close));
      exchange_replay replay (recorder.snapshot ());
      auto stream = replay.make_stream (context.get_executor ());
      open (stream);
      bytes_t empty;
      if (direction == kind::write)
        stream.async_write_some (empty, transfer (0, mismatch));
      else
        stream.async_read_some (empty, transfer (0, mismatch));
      drain ();
      EXPECT_EQ (status::length_mismatch, replay.result ().status);
    }
  ASSERT_TRUE (stream_trace.record (0, 1, kind::open));
  ASSERT_TRUE (stream_trace.record (1, 1, kind::write));
  ASSERT_TRUE (stream_trace.record (2, 1, kind::close));
  exchange_replay replay (stream_trace.snapshot ());
  auto stream = replay.make_stream (context.get_executor ());
  open (stream);
  bytes_t const nonempty = { 11 };
  stream.async_write_some (nonempty, transfer (0, mismatch));
  drain ();
  EXPECT_EQ (status::length_mismatch, replay.result ().status);
}

TEST_F (LumexExchangeReplay, ReceiveErrorPreservesTheReportId)
{
  ASSERT_TRUE (datagrams.record (0, 1, kind::open));
  ASSERT_TRUE (datagrams.record (1, 1, kind::read, {}, transport_errc::timeout,
                                 false, 7));
  ASSERT_TRUE (datagrams.record (2, 1, kind::close));
  exchange_replay replay (datagrams.snapshot ());
  auto transport = replay.make_datagram (context.get_executor ());
  open (transport);
  transport.async_receive (received (7, {}, transport_errc::timeout));
  transport.close ();
  drain ();
  EXPECT_EQ (status::complete, replay.result ().status);
}

TEST_F (LumexExchangeReplay,
        DatagramReportsIncludeEmptyMessagesAndRetainBoundaries)
{
  bytes_t const a = { 8, 7 };
  ASSERT_TRUE (datagrams.record (0, 1, kind::open));
  ASSERT_TRUE (datagrams.record (1, 1, kind::read, {}, {}, false, 7));
  ASSERT_TRUE (datagrams.record (2, 1, kind::write, a, {}, false, 3));
  ASSERT_TRUE (datagrams.record (3, 1, kind::write, {}, {}, false, 3));
  ASSERT_TRUE (
      datagrams.record (4, 1, kind::read, {}, transport_errc::timeout));
  ASSERT_TRUE (datagrams.record (5, 1, kind::read, a));
  ASSERT_TRUE (
      datagrams.record (6, 1, kind::write, {}, transport_errc::disconnected));
  ASSERT_TRUE (datagrams.record (7, 2, kind::open));
  ASSERT_TRUE (datagrams.record (7, 2, kind::read, a, {}, false, 5));
  ASSERT_TRUE (datagrams.record (8, 2, kind::close));

  exchange_replay replay (datagrams.snapshot ());
  auto transport = replay.make_datagram (context.get_executor ());
  open (transport);
  transport.async_receive (received (7, {}));
  transport.async_send (message (3, a), done ());
  transport.async_send (message (3, {}), done ());
  transport.async_receive (received (0, {}, transport_errc::timeout));
  transport.async_receive (received (0, a));
  transport.async_send (message (0, a), done (transport_errc::disconnected));
  transport.async_open (done ());
  transport.async_receive (received (5, a));
  transport.close ();
  drain ();
  EXPECT_EQ (status::complete, replay.result ().status);
}

TEST_F (LumexExchangeReplay, DatagramSplitMergeByteAndReportChangesDiverge)
{
  bytes_t const a = { 1, 2 }, b = { 3 };
  ASSERT_TRUE (datagrams.record (0, 1, kind::open));
  ASSERT_TRUE (datagrams.record (1, 1, kind::write, a, {}, false, 5));
  ASSERT_TRUE (datagrams.record (2, 1, kind::write, b, {}, false, 5));
  ASSERT_TRUE (datagrams.record (3, 1, kind::close));
  auto const changed
      = [&] (tr::datagram::message_t actual, status reason, std::size_t offset)
    {
      exchange_replay replay (datagrams.snapshot ());
      auto transport = replay.make_datagram (context.get_executor ());
      open (transport);
      transport.async_send (actual, done (mismatch));
      drain ();
      EXPECT_EQ (reason, replay.result ().status);
      EXPECT_EQ (offset, replay.result ().offset);
      EXPECT_EQ (2u, replay.result ().sequence);
    };
  changed (message (5, { 1 }), status::length_mismatch, 1);
  changed (message (5, { 1, 2, 3 }), status::length_mismatch, 2);
  changed (message (5, { 1, 9 }), status::byte_mismatch, 1);
  changed (message (0, a), status::report_mismatch, 0);
}

TEST_F (LumexExchangeReplay, MalformedAndInexactCapturesNeverStart)
{
  auto const original = request ();
  auto const invalid = [] (tt::exchange_trace_t const &trace)
    {
      EXPECT_THROW (
          { exchange_replay rejected (trace); }, std::invalid_argument);
    };
  auto trace = original;
  trace.events.clear ();
  invalid (trace);
  trace = original;
  trace.dropped = 1;
  invalid (trace);
  trace = original;
  trace.events.pop_back ();
  invalid (trace);
  trace = original;
  trace.events[1].link = 2;
  invalid (trace);
  trace = original;
  trace.events[1].sequence = 3;
  invalid (trace);
  trace = original;
  trace.events[1].elapsed_us = 3;
  invalid (trace);
  trace = original;
  trace.events[1].payload = tt::exchange_payload::redacted;
  invalid (trace);
  trace.events[1].payload = tt::exchange_payload::omitted;
  trace.events[1].bytes.clear ();
  invalid (trace);
  trace = original;
  trace.medium = medium::datagram;
  trace.events[1].partial = true;
  invalid (trace);
  trace = original;
  trace.events[2].error = transport_errc::cancelled;
  invalid (trace);
  trace = original;
  trace.events[1].error = transport_errc::disconnected;
  trace.events[2].kind = kind::read;
  trace.events[2].payload = tt::exchange_payload::copied;
  invalid (trace);
  trace = original;
  trace.events[1].transferred = tt::KEXCHANGE_MAX_PAYLOAD_BYTES + 1;
  trace.events[1].bytes.resize (tt::KEXCHANGE_MAX_PAYLOAD_BYTES + 1);
  invalid (trace);
}

TEST_F (LumexExchangeReplay, OneEndpointPerRecordingAndNoOwnershipCycle)
{
  auto const trace = request ();
  exchange_replay replay (trace);
  EXPECT_THROW (
      { auto transport = replay.make_datagram (context.get_executor ()); },
      std::logic_error);
  std::weak_ptr<tr::stream::stream_impl> weak;
  {
    auto stream = replay.make_stream (context.get_executor ());
    weak = stream.impl ();
    EXPECT_THROW (
        { auto duplicate = replay.make_stream (context.get_executor ()); },
        std::logic_error);
    open (stream);
    bytes_t const bytes = { 1, 2, 3 };
    stream.async_write_some (bytes, transfer (3));
    drain ();
  }
  drain ();
  EXPECT_TRUE (weak.expired ());
  EXPECT_EQ (status::complete, replay.result ().status);
}
} // namespace
