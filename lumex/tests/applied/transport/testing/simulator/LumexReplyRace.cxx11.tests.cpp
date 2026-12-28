// A reply must reach the dialogue strictly before the deadline. In this
// single-driver fixture the mock releases a tied frame at the deadline,
// then the posted read and decode follow the already queued timeout.
#include <chrono>
#include <cstdint>
#include <memory>
#include <system_error>

#include <gtest/gtest.h>

#include "lumex/applied/transport/LumexTransport"
#include "lumex/applied/transport/testing/simulator/LumexReplyFault.hpp"
#include "lumex/core/protocol/LumexProtocol"
#include "lumex/tests/applied/transport/protocol/client/LumexClientWireTables.hpp"
#include "lumex/tests/applied/transport/testing/simulator/LumexSimulatorClientFixture.hpp"
#include "lumex/tests/applied/transport/testing/simulator/LumexSimulatorTestSupport.hpp"
#include "lumex/tests/applied/transport/testing/simulator/LumexSimulatorTestTables.hpp"

namespace
{
namespace st = lumex_simulator_test;
namespace tt = st::tr::testing;
namespace field = lumex::core::protocol::field;
using lab = lumex_tests::simulator_tables::lab_t;
using tower = lumex_tests::wire_tables::plain_tower_t;
using us = std::chrono::microseconds;
using lumex_tests::simulator_tables::bytes;
using st::ms;
using tt::reply_phase;

st::pr::dialogue_options_t
options ()
{
  st::pr::dialogue_options_t result;
  result.defaults.timeout_ms = 200;
  result.defaults.retries = 1;
  // The lab acknowledgement has no key. Wait out a late frame before
  // another by_order operation or a retry can consume it.
  result.late_reply_window_ms = 2;
  return result;
}

void
check_completion (int offset, bool cancel)
{
  SCOPED_TRACE (offset);
  SCOPED_TRACE (cancel);
  int actions = 0;
  st::bench_t<lab> bench (tt::simulator_options_t (), options ());
  ASSERT_TRUE (bench.device->on<lab::PRIME_t> (
      [&actions] (st::layout::request_of<lab::PRIME_t>::type const &request)
        {
          ++actions;
          return field::get<0> (request);
        }));
  us const delay (200000 + offset);
  auto const old = tt::delay_reply<lab::PRIME_t> (
      *bench.device, 1, 1, reply_phase::completion, delay);
  auto const start = bench.clock.now ();
  auto const first = bench.start_exchange (
      bench.make_exchange<lab::PRIME_t> (std::uint16_t (11)));
  bench.advance (ms (199));
  ASSERT_FALSE (old.verify ());
  ASSERT_EQ (actions, 1);
  ASSERT_EQ (bench.engine->statistics ().replies, 1u);
  ASSERT_EQ (first->calls, 0);
  if (cancel)
    bench.engine->cancel ();
  ASSERT_TRUE (bench.run_until ([&] { return first->calls != 0; }, ms (1)));
  bool const accepted = !cancel && offset < 0;
  if (cancel)
    {
      EXPECT_EQ (first->error, st::transport_errc::cancelled);
      EXPECT_EQ (first->at - start, ms (199));
    }
  else if (accepted)
    {
      EXPECT_FALSE (first->error);
      EXPECT_EQ (first->at - start, delay);
      EXPECT_EQ (first->frame, bytes ({ 0x26, 11, 0 }));
    }
  else
    {
      EXPECT_EQ (first->error, st::protocol_errc::timeout);
      EXPECT_EQ (first->at - start, ms (200));
    }
  if (!accepted)
    EXPECT_TRUE (first->frame.empty ());

  auto const next = bench.start_exchange (
      bench.make_exchange<lab::PRIME_t> (std::uint16_t (22)));
  bench.settle ();
  EXPECT_EQ (next->calls, accepted ? 1 : 0);
  bench.advance (ms (500));
  EXPECT_EQ (first->calls, 1);
  EXPECT_EQ (next->calls, 1);
  EXPECT_FALSE (next->error);
  EXPECT_EQ (next->frame, bytes ({ 0x26, 22, 0 }));
  EXPECT_EQ (next->at, accepted ? first->at : first->at + ms (2));
  EXPECT_EQ (actions, 2);
  EXPECT_EQ (bench.device->statistics ().requests_of ("PRIME"), 2u);
  auto const stats = bench.engine->statistics ();
  EXPECT_EQ (stats.late_replies, accepted ? 0u : 1u);
  EXPECT_EQ (stats.timeouts, !cancel && !accepted ? 1u : 0u);
  EXPECT_EQ (stats.retries, 0u);
  EXPECT_EQ (bench.clock.pending (), 0u);
}

TEST (LumexReplyRace, CompletionBeforeAtAndAfterTheDeadline)
{
  for (int offset : { -1, 0, 1 })
    check_completion (offset, false);
}

TEST (LumexReplyRace, CancelQuarantinesTheOldCompletion)
{
  for (int offset : { -1, 0, 1 })
    check_completion (offset, true);
}

TEST (LumexReplyRace, MissingAcknowledgementCanRepeatAPhysicalAction)
{
  // Model the same physical command twice. An acknowledged action is
  // never retried. With both replies missing, a configured retry can
  // execute it twice even though the caller sees just one success.
  for (bool lose_ack : { false, true })
    {
      SCOPED_TRACE (lose_ack);
      int actions = 0;
      st::bench_t<lab> bench (tt::simulator_options_t (), options ());
      ASSERT_TRUE (bench.device->on<lab::PRIME_t> (
          [&actions] (st::layout::request_of<lab::PRIME_t>::type const &)
            { return static_cast<std::uint16_t> (++actions); }));
      if (lose_ack)
        tt::drop_reply<lab::PRIME_t> (*bench.device, 1, 1, reply_phase::first);
      auto const late = tt::delay_reply<lab::PRIME_t> (
          *bench.device, 1, 1, reply_phase::completion, us (200001));
      auto const result = bench.start_exchange (
          bench.make_exchange<lab::PRIME_t> (std::uint16_t (42)));
      bench.advance (ms (201));
      EXPECT_FALSE (late.verify ());
      EXPECT_EQ (actions, 1);
      EXPECT_EQ (result->calls, lose_ack ? 0 : 1);
      EXPECT_EQ (bench.engine->statistics ().late_replies, 1u);
      bench.advance (ms (500));
      ASSERT_EQ (result->calls, 1);
      EXPECT_EQ (bench.device->statistics ().requests_of ("PRIME"),
                 lose_ack ? 2u : 1u);
      EXPECT_EQ (bench.engine->statistics ().retries, lose_ack ? 1u : 0u);
      EXPECT_EQ (actions, lose_ack ? 2 : 1);
      if (lose_ack)
        {
          EXPECT_FALSE (result->error);
          EXPECT_EQ (result->frame, bytes ({ 0x26, 2, 0 }));
        }
      else
        EXPECT_EQ (result->error, st::protocol_errc::timeout);
      EXPECT_EQ (bench.clock.pending (), 0u);
    }
}

void
check_reopen (st::medium medium, int offset)
{
  SCOPED_TRACE (offset);
  SCOPED_TRACE (medium == st::medium::stream ? "stream" : "datagram");
  using status = st::pr::reply_of<tower::STATUS_t>;
  int calls = 0;
  int actions = 0;
  asio::io_context context;
  tt::virtual_clock clock;
  tt::mock_options_t mock;
  mock.timers = clock.source ();
  auto connect = st::pr::connect_options_for<tower> ();
  connect.session.policy.initial_delay = ms (100);
  {
    st::client_fixture<tower> bench (context.get_executor (), clock, mock,
                                     medium, connect);
    ASSERT_TRUE (bench.client);
    ASSERT_TRUE (bench.device->on<tower::STATUS_t> (
        [&actions] (st::layout::request_of<tower::STATUS_t>::type const &)
          {
            status reply;
            field::get<0> (reply) = 1;
            field::get<1> (reply) = static_cast<std::uint16_t> (++actions);
            return reply;
          }));
    auto const first = tt::delay_reply<tower::STATUS_t> (
        *bench.device, 1, 1, reply_phase::first, us (150000 + offset));
    auto const second = tt::delay_reply<tower::STATUS_t> (
        *bench.device, 2, 1, reply_phase::first, ms (20));
    auto const start = clock.now ();
    bench.client->STATUS (
        [&calls, &clock, start] (std::error_code error, status reply)
          {
            ++calls;
            EXPECT_FALSE (error) << error.message ();
            EXPECT_EQ (field::get<1> (reply), 2);
            EXPECT_EQ (clock.now () - start, ms (160));
          });
    bench.advance (ms (40));
    ASSERT_FALSE (first.verify ());
    ASSERT_EQ (actions, 1);
    if (medium == st::medium::stream)
      bench.stream->control.disconnect ();
    else
      bench.datagram->control.disconnect ();
    bench.advance (ms (100));
    ASSERT_FALSE (second.verify ());
    EXPECT_EQ (actions, 2);
    EXPECT_EQ (calls, 0);
    EXPECT_EQ (clock.next_expiry (), start + ms (160));
    bench.advance (ms (19));
    EXPECT_EQ (calls, 0);
    bench.advance (ms (500));
    EXPECT_EQ (calls, 1);
    EXPECT_EQ (actions, 2);
    EXPECT_EQ (bench.client->session_statistics ().reconnects, 1u);
    EXPECT_EQ (bench.device->statistics ().requests_of ("STATUS"), 2u);
    if (medium == st::medium::datagram)
      {
        auto const sent = bench.datagram->control.sent ();
        ASSERT_EQ (sent.size (), 4u);
        EXPECT_EQ (sent[1].report_id, 3u);
        EXPECT_EQ (sent[3].report_id, 3u);
        EXPECT_EQ (sent[1].payload, sent[3].payload);
      }
  }
  EXPECT_EQ (calls, 1);
  EXPECT_EQ (clock.pending (), 0u);
}

TEST (LumexReplyRace, ReopenCannotReuseAnOldResponse)
{
  for (int offset : { -1, 0, 1 })
    for (auto medium : { st::medium::stream, st::medium::datagram })
      check_reopen (medium, offset);
}
} // namespace
