// Select a request by row before the simulator builds its reply plan.
#include <chrono>
#include <cstdint>
#include <memory>
#include <system_error>

#include <gtest/gtest.h>

#include "lumex/applied/transport/LumexTransport"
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
using st::ms;
using tt::behavior;
using lab = lumex_tests::simulator_tables::lab_t;
using tower = lumex_tests::wire_tables::plain_tower_t;

// One driver, no unsolicited input, one request in flight. Dispatch until
// the device sees the request, without advancing time. Restore the normal
// behavior before a queued command or an automatic retry can reach it.
template <typename Row, typename P, typename Dispatch>
bool
inject (tt::device_simulator<P> &device, std::uint64_t occurrence,
        behavior const &fault, Dispatch dispatch)
{
  auto const count = [&device] ()
    { return device.statistics ().requests_of (Row::identifier ()); };
  auto const before = count ();
  bool const selected = before + 1 == occurrence;
  if (selected)
    device.set_behavior (fault);
  dispatch ();
  if (selected)
    device.set_behavior (behavior::perfect ());
  EXPECT_EQ (count (), before + 1);
  return selected && count () == occurrence;
}

LUMEX_PROTOCOL_SCENARIO (prime_and_poll, lab, (send<lab::PRIME_t> (6)),
                         (send<lab::ASK_STATE_t> ()));

TEST (LumexSimulatorFault, SixthPrimeLosesOnlyItsCompletion)
{
  st::bench_t<lab> bench;
  ASSERT_TRUE (bench.device->on<lab::PRIME_t> (
      [] (st::layout::request_of<lab::PRIME_t>::type const &request)
        { return field::get<0> (request); }));
  int hits = 0;
  for (std::uint16_t volume = 1; volume <= 7; ++volume)
    {
      SCOPED_TRACE (volume);
      // Extra status polls must not move the target. The third PRIME has
      // already produced the sixth reply of that row.
      if (volume % 2 == 0)
        {
          ASSERT_FALSE (bench.call<lab::ASK_STATE_t> ()->error);
        }
      if (volume == 6)
        {
          ASSERT_TRUE (bench.device->play<prime_and_poll> ());
          bench.settle ();
        }
      auto const before = bench.engine->statistics ().replies;
      st::outcome_ptr prime, queued;
      bool const fired = inject<lab::PRIME_t> (
          *bench.device, 6,
          behavior::frozen (1).then (behavior::slow_trickle (ms (1))),
          [&] ()
            {
              auto request = bench.make_exchange<lab::PRIME_t> (volume);
              // Use PRIME's 5000 ms timeout, as the generated client does.
              request.row_policy = true;
              prime = bench.start_exchange (request);
              if (volume == 6)
                queued = bench.start_exchange (
                    bench.make_exchange<lab::ASK_STATE_t> ());
              bench.settle ();
            });
      hits += fired ? 1 : 0;
      EXPECT_EQ (fired, volume == 6);
      if (volume == 6)
        {
          // The three bytes of the SLIP acknowledgement arrive one by one.
          // Only a decoded ACK restarts the completion timeout at 3 ms.
          bench.advance (ms (2));
          EXPECT_EQ (bench.engine->statistics ().replies, before);
          bench.advance (ms (1));
          EXPECT_EQ (bench.engine->statistics ().replies, before + 1);
          EXPECT_EQ (bench.device->playback ().step, 1u);
          bench.advance (ms (4999));
          EXPECT_EQ (prime->calls, 0);
          EXPECT_EQ (queued->calls, 0);
          bench.advance (ms (1));
          EXPECT_EQ (prime->calls, 1);
          EXPECT_EQ (prime->error, st::protocol_errc::timeout);
          EXPECT_EQ (queued->calls, 1);
          EXPECT_FALSE (queued->error);
          EXPECT_EQ (bench.device->playback ().state,
                     tt::playback_state::finished);
        }
      else
        {
          ASSERT_EQ (prime->calls, 1);
          ASSERT_FALSE (prime->error) << prime->error.message ();
          EXPECT_EQ (bench.engine->statistics ().replies, before + 2);
          EXPECT_EQ (prime->frame, lumex_tests::simulator_tables::bytes (
                                       { 0x26, volume, 0 }));
        }
    }
  EXPECT_EQ (hits, 1);
  EXPECT_EQ (bench.device->statistics ().requests_of ("PRIME"), 7u);
  EXPECT_EQ (bench.device->statistics ().requests_of ("ASK_STATE"), 4u);
  EXPECT_EQ (bench.engine->statistics ().timeouts, 1u);
}

TEST (LumexSimulatorFault, RetryAndReconnectCountAsNewRequestsOfTheSameRow)
{
  asio::io_context context;
  tt::virtual_clock clock;
  tt::mock_options_t mock;
  mock.timers = clock.source ();
  auto options = st::pr::connect_options_for<tower> ();
  options.client.dialogue.defaults.retries = 1;
  options.session.policy.initial_delay = ms (200);
  st::client_fixture<tower> bench (context.get_executor (), clock, mock,
                                   st::medium::stream, options);
  ASSERT_TRUE (bench.client);

  using status = st::pr::reply_of<tower::STATUS_t>;
  auto const calls = std::make_shared<int> (0);
  auto const send = [&] ()
    {
      bench.client->STATUS (
          [calls] (std::error_code error, status)
            {
              EXPECT_FALSE (error) << error.message ();
              ++*calls;
            });
      bench.advance ();
    };
  auto const count
      = [&] () { return bench.device->statistics ().requests_of ("STATUS"); };

  // A silent first attempt still reached the device. Its retry is #2.
  ASSERT_TRUE (
      inject<tower::STATUS_t> (*bench.device, 1, behavior::silent (), send));
  EXPECT_EQ (*calls, 0);
  bench.advance (ms (150));
  ASSERT_EQ (*calls, 1);
  EXPECT_EQ (bench.client->statistics ().retries, 1u);
  EXPECT_EQ (count (), 2u);

  // Lose the link on #3. The session resends the idempotent request on
  // the new connection. The device keeps counting across the reopen.
  ASSERT_TRUE (inject<tower::STATUS_t> (
      *bench.device, 3, behavior::works_then_disconnects (0), send));
  bench.advance (ms (300));
  EXPECT_EQ (*calls, 2);
  EXPECT_EQ (count (), 4u);
  EXPECT_EQ (bench.client->session_statistics ().reconnects, 1u);
  EXPECT_FALSE (inject<tower::STATUS_t> (
      *bench.device, 3, behavior::works_then_disconnects (0), send));
  bench.advance (ms (1000));
  EXPECT_EQ (*calls, 3);
  EXPECT_EQ (count (), 5u);
  EXPECT_EQ (bench.stream->control.open_count (), 2u);
}
} // namespace
