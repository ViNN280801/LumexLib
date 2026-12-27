// Client operations use the normal transport interfaces and a shared clock.
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <stdexcept>
#include <system_error>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/applied/transport/LumexTransport"
#include "lumex/applied/transport/testing/LumexExchangeRecorder.hpp"
#include "lumex/applied/transport/testing/LumexExchangeReplay.hpp"
#include "lumex/applied/transport/testing/LumexPacedReplay.hpp"
#include "lumex/tests/support/LumexPerfSkip.hpp"

namespace
{
namespace tr = lumex::applied::transport;
namespace tt = tr::testing;
using kind = tt::exchange_kind;
using medium = tt::exchange_medium;
using status = tt::exchange_replay_status;
using tr::error::transport_errc;
using tt::paced_replay;
using bytes_t = std::vector<std::uint8_t>;
using ms = std::chrono::milliseconds;
using ns = std::chrono::nanoseconds;
using tr::timing::time_point_t;

tt::exchange_options_t
capture ()
{
  tt::exchange_options_t options;
  options.copy_payload = true;
  return options;
}

tt::exchange_trace_t
retry_trace ()
{
  tt::exchange_recorder recorder (medium::stream, capture ());
  bytes_t const request = { 0x51 }, response = { 0x31 };
  EXPECT_TRUE (recorder.record (0, 1, kind::open));
  EXPECT_TRUE (recorder.record (0, 1, kind::write, request));
  EXPECT_TRUE (
      recorder.record (40000, 1, kind::read, {}, transport_errc::timeout));
  EXPECT_TRUE (recorder.record (40000, 1, kind::write, request));
  EXPECT_TRUE (recorder.record (80000, 1, kind::read, response));
  EXPECT_TRUE (recorder.record (600000, 1, kind::close));
  return recorder.snapshot ();
}

// The first timeout belongs to the recording. The second attempt competes
// with an independent application timer. A late reply stays unread.
void
run_retry (tt::exchange_trace_t const &trace, tt::virtual_clock *clock,
           double speed, bool expect_timeout)
{
  asio::io_context context;
  auto const source
      = clock ? clock->source () : tr::timing::steady_timer_source ();
  paced_replay replay (trace, source, speed);
  auto stream = replay.make_stream (context.get_executor ());
  auto alarm = source.make_timer (stream.get_strand ());
  auto const deadline = replay.at (500000);
  bytes_t const request = { 0x51 };
  bytes_t response (1, 0);
  int writes = 0, reads = 0, alarms = 0;
  bool timed_out = false;
  std::function<void ()> attempt;
  attempt = [&]
    {
      stream.async_write_all (
          request,
          [&] (std::error_code error, std::size_t n)
            {
              ASSERT_FALSE (error);
              ASSERT_EQ (1u, n);
              ++writes;
              if (writes == 2)
                alarm.async_wait_until (
                    deadline,
                    [&] (std::error_code result)
                      {
                        ++alarms;
                        if (!result)
                          {
                            timed_out = true;
                            stream.cancel ();
                          }
                        else
                          EXPECT_EQ (transport_errc::cancelled, result);
                      });
              stream.async_read_some (
                  response,
                  [&] (std::error_code result, std::size_t count)
                    {
                      if (++reads == 1)
                        {
                          ASSERT_EQ (transport_errc::timeout, result);
                          ASSERT_EQ (0u, count);
                          EXPECT_GE (source.now (), replay.at (40000));
                          attempt ();
                          return;
                        }
                      if (timed_out)
                        {
                          EXPECT_EQ (transport_errc::cancelled, result);
                          EXPECT_EQ (0u, count);
                          return;
                        }
                      alarm.cancel ();
                      EXPECT_FALSE (result);
                      EXPECT_EQ (1u, count);
                      EXPECT_GE (source.now (),
                                 replay.at (trace.events[4].elapsed_us));
                      EXPECT_LT (source.now (), deadline);
                      stream.close ();
                    });
            });
    };
  stream.async_open (
      [&] (std::error_code error)
        {
          ASSERT_FALSE (error);
          attempt ();
        });
  if (clock)
    {
      ASSERT_TRUE (tt::run_until (
          context, *clock, [&] { return reads == 2 && alarms == 1; },
          ms (2000)));
    }
  else
    context.run_for (ms (2000));
  EXPECT_EQ (2, writes);
  EXPECT_EQ (2, reads);
  EXPECT_EQ (1, alarms);
  EXPECT_EQ (expect_timeout, timed_out);
  EXPECT_EQ (expect_timeout ? 0 : 0x31, response.front ());
  EXPECT_EQ (expect_timeout ? status::pending : status::complete,
             replay.result ().status);
  if (expect_timeout)
    {
      EXPECT_EQ (5u, replay.result ().sequence);
    }
}

TEST (LumexPacedReplay, MovingOnlyTheReplyAcrossTheDeadlineChangesTheResult)
{
  auto trace = retry_trace ();
  tt::virtual_clock clock;
  run_retry (trace, &clock, 1.0, false);
  EXPECT_EQ (time_point_t (ms (80)), clock.now ());
  trace.events[4].elapsed_us = 500001;
  run_retry (trace, &clock, 1.0, true);
  EXPECT_EQ (time_point_t (ms (580)), clock.now ());
  trace.events[4].elapsed_us = 499999;
  run_retry (trace, &clock, 2.0, false);
  EXPECT_EQ (time_point_t (ns (829999500)), clock.now ());
  trace.events[4].elapsed_us = 500001;
  run_retry (trace, &clock, 2.0, true);
  EXPECT_EQ (time_point_t (ns (1079999500)), clock.now ());
}

TEST (LumexPacedReplay, Perf_OriginalAndScaledRetryAgreeWithVirtualTime)
{
#if LUMEX_PERF_WALL_CLOCK_ENABLED
  auto const trace = retry_trace ();
  tt::virtual_clock clock;
  run_retry (trace, &clock, 1.0, false);
  run_retry (trace, nullptr, 1.0, false);
  run_retry (trace, nullptr, 2.0, false);
#else
  GTEST_SKIP () << "Real-time bounds require an unsanitized release build";
#endif
}

TEST (LumexPacedReplay, ValidatesEveryOffsetBeforeOpening)
{
  auto trace = retry_trace ();
  tt::virtual_clock clock;
  for (double rate : { 0.0, -0.1, std::numeric_limits<double>::infinity (),
                       std::numeric_limits<double>::quiet_NaN () })
    EXPECT_THROW (paced_replay (trace, clock.source (), rate),
                  std::invalid_argument);
  EXPECT_THROW (paced_replay (trace, clock.source (),
                              (std::numeric_limits<double>::min) ()),
                std::overflow_error);
  auto const end = (time_point_t::max)();
  tt::virtual_clock late (end - ms (600));
  paced_replay exact (trace, late.source ());
  EXPECT_EQ (end, exact.at (600000));
  EXPECT_THROW (
      {
        auto const value = exact.at (600001);
        static_cast<void> (value);
      },
      std::overflow_error);
  late.advance (ms (1));
  EXPECT_THROW (paced_replay (trace, late.source ()), std::overflow_error);
  trace.events.back ().elapsed_us = std::uint64_t (1) << 63;
  EXPECT_THROW (paced_replay (trace, clock.source (), 1000.0),
                std::overflow_error);
  trace.events.back ().elapsed_us = 79999;
  EXPECT_THROW (paced_replay (trace, clock.source ()), std::invalid_argument);
}

TEST (LumexPacedReplay, UsesAnAbsoluteOriginAndRoundsFractionalTicksUp)
{
  tt::virtual_clock clock (time_point_t (ms (7)));
  auto const trace = retry_trace ();
  paced_replay triple (trace, clock.source (), 3.0);
  paced_replay slow (trace, clock.source (), 0.5);
  paced_replay fast (trace, clock.source (), 3000.0);
  clock.advance (ms (8));
  EXPECT_EQ (time_point_t (ms (7)), triple.at (0));
  EXPECT_EQ (time_point_t (ms (7) + ns (334)), triple.at (1));
  EXPECT_EQ (time_point_t (ms (7) + ns (1)), fast.at (1));
  EXPECT_EQ (time_point_t (ms (9)), slow.at (1000));
}

TEST (LumexPacedReplay, LongDelaysKeepTheLastFractionalTick)
{
  tt::virtual_clock clock;
  auto const trace = retry_trace ();
  paced_replay normal (trace, clock.source (), 1.5);
  paced_replay fast (trace, clock.source (), 3001.0);
  EXPECT_EQ (time_point_t (ns (6004799503161334LL)),
             normal.at (9007199254742ULL));
  EXPECT_EQ (time_point_t (ns (6146865735991186797LL)),
             fast.at (18446744073709551575ULL));

  paced_replay nanos (trace, clock.source (), 1000.0);
  EXPECT_EQ ((time_point_t::max)(), nanos.at (9223372036854775807ULL));
  paced_replay extreme (trace, clock.source (),
                        (std::numeric_limits<double>::max) ());
  EXPECT_EQ (time_point_t (ns (1)), extreme.at (1));
  EXPECT_EQ (time_point_t (ns (1)), extreme.at (18446744073709551615ULL));
}

class LumexPacedTransport : public ::testing::Test
{
protected:
  asio::io_context context;
  tt::virtual_clock clock;
  tt::exchange_recorder trace{ medium::stream, capture () };
  tt::exchange_recorder messages{ medium::datagram, capture () };
  int calls = 0;

  void
  poll ()
  {
    if (context.stopped ())
      context.restart ();
    context.poll ();
  }

  void
  next ()
  {
    ASSERT_EQ (1u, clock.advance_to_next ());
    poll ();
  }

  std::function<void (std::error_code)>
  done (std::error_code expected = {})
  {
    return [this, expected] (std::error_code error)
      {
        ++calls;
        EXPECT_EQ (expected, error);
      };
  }

  std::function<void (std::error_code, std::size_t)>
  transferred (std::size_t bytes, std::error_code expected = {})
  {
    auto const check = done (expected);
    return [bytes, check] (std::error_code error, std::size_t size)
      {
        check (error);
        EXPECT_EQ (bytes, size);
      };
  }

  template <typename Transport>
  void
  open (Transport &transport)
  {
    transport.async_open (done ());
    poll ();
    ASSERT_TRUE (transport.is_open ());
    ASSERT_EQ (1, calls);
    calls = 0;
  }
};

TEST_F (LumexPacedTransport, OpenAndQueuedReadsRespectEventBoundariesAndTies)
{
  bytes_t const a = { 1, 2 }, b = { 3 }, c = { 4 };
  ASSERT_TRUE (trace.record (1000, 1, kind::open));
  ASSERT_TRUE (trace.record (2000, 1, kind::read, a));
  ASSERT_TRUE (trace.record (5000, 1, kind::read, b));
  ASSERT_TRUE (trace.record (5000, 1, kind::read, c));
  ASSERT_TRUE (trace.record (6000, 1, kind::close));
  paced_replay replay (trace.snapshot (), clock.source (), 2.0);
  EXPECT_THROW (
      {
        auto const value = replay.make_datagram (context.get_executor ());
        static_cast<void> (value);
      },
      std::logic_error);
  auto stream = replay.make_stream (context.get_executor ());
  EXPECT_THROW (
      {
        auto const value = replay.make_stream (context.get_executor ());
        static_cast<void> (value);
      },
      std::logic_error);
  stream.async_open (done ());
  poll ();
  EXPECT_FALSE (stream.is_open ());
  EXPECT_EQ (0, calls);
  next ();
  ASSERT_TRUE (stream.is_open ());
  EXPECT_EQ (time_point_t (ns (500000)), clock.now ());
  bytes_t prefix (1), tail (3), second (2), third (2);
  stream.async_read_some (prefix, transferred (1));
  stream.async_read_some (tail, transferred (1));
  stream.async_read_some (second, transferred (1));
  stream.async_read_some (third, transferred (1));
  poll ();
  EXPECT_EQ (1, calls);
  next ();
  EXPECT_EQ (time_point_t (ms (1)), clock.now ());
  EXPECT_EQ (3, calls);
  EXPECT_EQ (bytes_t ({ 1 }), prefix);
  EXPECT_EQ (bytes_t ({ 2, 0, 0 }), tail);
  EXPECT_EQ (bytes_t (2), second);
  EXPECT_EQ (3u, replay.result ().sequence);
  next ();
  EXPECT_EQ (time_point_t (ns (2500000)), clock.now ());
  EXPECT_EQ (5, calls);
  EXPECT_EQ (bytes_t ({ 3, 0 }), second);
  EXPECT_EQ (bytes_t ({ 4, 0 }), third);
  stream.close ();
  poll ();
  EXPECT_EQ (status::complete, replay.result ().status);
  EXPECT_EQ (0u, clock.pending ());
}

TEST_F (LumexPacedTransport, WriteAllRespectsEachDueTimeAndRejectsExtraBytes)
{
  bytes_t const a = { 1 }, b = { 2 }, combined = { 1, 2 }, extra = { 1, 2, 3 };
  ASSERT_TRUE (trace.record (0, 1, kind::open));
  ASSERT_TRUE (trace.record (500, 1, kind::write, a));
  ASSERT_TRUE (trace.record (501, 1, kind::write, b));
  ASSERT_TRUE (trace.record (501, 1, kind::close));
  for (bool bad : { false, true })
    {
      calls = 0;
      paced_replay replay (trace.snapshot (), clock.source ());
      auto stream = replay.make_stream (context.get_executor ());
      open (stream);
      stream.async_write_all (
          bad ? extra : combined,
          bad ? transferred (1,
                             std::make_error_code (std::errc::protocol_error))
              : transferred (2));
      poll ();
      next ();
      EXPECT_EQ (0, calls);
      EXPECT_EQ (3u, replay.result ().sequence);
      EXPECT_EQ (replay.at (501), clock.next_expiry ());
      next ();
      EXPECT_EQ (1, calls);
      stream.close ();
      poll ();
      EXPECT_EQ (bad ? status::length_mismatch : status::complete,
                 replay.result ().status);
    }
}

TEST_F (LumexPacedTransport, UnexpectedDirectionFailsWithoutWaiting)
{
  bytes_t data = { 9 };
  ASSERT_TRUE (trace.record (0, 1, kind::open));
  ASSERT_TRUE (trace.record (50000, 1, kind::write, data));
  ASSERT_TRUE (trace.record (50000, 1, kind::close));
  paced_replay replay (trace.snapshot (), clock.source ());
  auto stream = replay.make_stream (context.get_executor ());
  open (stream);
  stream.async_read_some (
      data, transferred (0, std::make_error_code (std::errc::protocol_error)));
  poll ();
  EXPECT_EQ (1, calls);
  EXPECT_EQ (status::unexpected_event, replay.result ().status);
  EXPECT_EQ (kind::read, replay.result ().actual);
  EXPECT_EQ (0u, clock.pending ());
}

TEST_F (LumexPacedTransport, CancelBeforeDispatchInvalidatesEvenAnExpiredWait)
{
  bytes_t const a = { 1 }, b = { 2 };
  ASSERT_TRUE (trace.record (0, 1, kind::open));
  ASSERT_TRUE (trace.record (5000, 1, kind::read, a));
  ASSERT_TRUE (trace.record (7000, 1, kind::read, b));
  ASSERT_TRUE (trace.record (8000, 1, kind::close));
  paced_replay replay (trace.snapshot (), clock.source ());
  auto stream = replay.make_stream (context.get_executor ());
  open (stream);
  bytes_t discarded (1), first (1), second (1);
  stream.async_read_some (discarded,
                          transferred (0, transport_errc::cancelled));
  poll ();
  stream.cancel ();
  stream.async_read_some (first, transferred (1));
  stream.async_read_some (second, transferred (1));
  ASSERT_EQ (1u, clock.advance (ms (5)));
  poll ();
  EXPECT_EQ (2, calls);
  EXPECT_EQ (0, discarded[0]);
  EXPECT_EQ (1, first[0]);
  EXPECT_EQ (0, second[0]);
  EXPECT_EQ (3u, replay.result ().sequence);
  next ();
  EXPECT_EQ (3, calls);
  EXPECT_EQ (2, second[0]);
  stream.close ();
  poll ();
  EXPECT_EQ (status::complete, replay.result ().status);
}

TEST_F (LumexPacedTransport, DatagramCancellationKeepsBothMessagesAndReportIds)
{
  bytes_t const a = { 0, 1 }, b = { 2 };
  ASSERT_TRUE (messages.record (0, 1, kind::open));
  ASSERT_TRUE (messages.record (1000, 1, kind::write, a, {}, false, 7));
  ASSERT_TRUE (messages.record (2000, 1, kind::read, b, {}, false, 9));
  ASSERT_TRUE (messages.record (3000, 1, kind::read, a, {}, false, 11));
  ASSERT_TRUE (messages.record (3000, 1, kind::close));
  paced_replay replay (messages.snapshot (), clock.source ());
  auto transport = replay.make_datagram (context.get_executor ());
  open (transport);
  tr::datagram::message_t request;
  request.payload = a;
  request.report_id = 7;
  transport.async_send (request, done (transport_errc::cancelled));
  transport.async_receive (
      [&] (std::error_code ec, tr::datagram::message_t message)
        {
          EXPECT_EQ (transport_errc::cancelled, ec);
          EXPECT_TRUE (message.payload.empty ());
          ++calls;
        });
  poll ();
  transport.cancel ();
  poll ();
  EXPECT_EQ (2, calls);
  EXPECT_EQ (2u, replay.result ().sequence);
  EXPECT_EQ (0u, clock.pending ());
  transport.async_send (request, done ());
  auto receive = [&] (std::error_code ec, tr::datagram::message_t message)
    {
      EXPECT_FALSE (ec);
      EXPECT_EQ (calls == 3 ? 9 : 11, message.report_id);
      EXPECT_EQ (calls == 3 ? b : a, message.payload);
      ++calls;
    };
  transport.async_receive (receive);
  transport.async_receive (receive);
  poll ();
  next ();
  EXPECT_EQ (3, calls);
  next ();
  EXPECT_EQ (4, calls);
  next ();
  EXPECT_EQ (5, calls);
  transport.close ();
  poll ();
  EXPECT_EQ (status::complete, replay.result ().status);
}

TEST_F (LumexPacedTransport, CloseCancelsQueuedInputWithoutAdvancingTheCursor)
{
  bytes_t data = { 9 };
  ASSERT_TRUE (trace.record (0, 1, kind::open));
  ASSERT_TRUE (trace.record (1000, 1, kind::read, data));
  ASSERT_TRUE (trace.record (1000, 1, kind::close));
  paced_replay replay (trace.snapshot (), clock.source ());
  auto stream = replay.make_stream (context.get_executor ());
  open (stream);
  stream.async_read_some (data, transferred (0, transport_errc::cancelled));
  stream.close ();
  poll ();
  EXPECT_EQ (1, calls);
  EXPECT_EQ (0u, clock.pending ());
  EXPECT_EQ (status::unexpected_event, replay.result ().status);
  EXPECT_EQ (2u, replay.result ().sequence);
  EXPECT_EQ (kind::close, replay.result ().actual);
}

TEST_F (LumexPacedTransport,
        TransportSurvivesHandleAndClockShutdownCancelsOpen)
{
  std::unique_ptr<tt::virtual_clock> source (new tt::virtual_clock ());
  ASSERT_TRUE (trace.record (1, 1, kind::open));
  ASSERT_TRUE (trace.record (2, 1, kind::close));
  auto stream = paced_replay (trace.snapshot (), source->source ())
                    .make_stream (context.get_executor ());
  stream.async_open (done (transport_errc::cancelled));
  poll ();
  ASSERT_EQ (1u, source->pending ());
  source.reset ();
  poll ();
  EXPECT_EQ (1, calls);
  EXPECT_FALSE (stream.is_open ());
}

TEST_F (LumexPacedTransport, ContextShutdownDropsHandlersOwningTheTransport)
{
  ASSERT_TRUE (trace.record (1, 1, kind::open));
  ASSERT_TRUE (trace.record (2, 1, kind::close));
  paced_replay replay (trace.snapshot (), clock.source ());
  std::weak_ptr<tr::stream::byte_stream> owner;
  {
    asio::io_context local;
    auto stream = std::make_shared<tr::stream::byte_stream> (
        replay.make_stream (local.get_executor ()));
    owner = stream;
    stream->async_open ([stream] (std::error_code) { ADD_FAILURE (); });
    local.poll ();
    EXPECT_EQ (1u, clock.pending ());
  }
  EXPECT_TRUE (owner.expired ());
  EXPECT_EQ (0u, clock.pending ());
  EXPECT_EQ (1u, replay.result ().sequence);
}
} // namespace
