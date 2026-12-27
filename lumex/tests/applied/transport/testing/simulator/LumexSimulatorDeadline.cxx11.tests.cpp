// A single clock drives the mock, reconnects, retries and application timers.
#include <chrono>
#include <functional>
#include <initializer_list>
#include <string>
#include <system_error>

#include <gtest/gtest.h>

#include "lumex/applied/transport/LumexTransport"
#include "lumex/core/protocol/LumexProtocol"
#include "lumex/tests/applied/transport/protocol/client/LumexClientWireTables.hpp"
#include "lumex/tests/applied/transport/testing/simulator/LumexSimulatorClientFixture.hpp"

namespace
{
namespace tr = lumex::applied::transport;
namespace tt = tr::testing;
namespace field = lumex::core::protocol::field;
using tower = lumex_tests::wire_tables::plain_tower_t;
using fixture = lumex_simulator_test::client_fixture<tower>;
using lumex_simulator_test::medium;
using status = tr::protocol::reply_of<tower::STATUS_t>;
using ms = std::chrono::milliseconds;
using time_point = tr::timing::time_point_t;

struct timeline_t
{
  asio::io_context context;
  tt::virtual_clock clock;

  tt::mock_options_t
  options ()
  {
    tt::mock_options_t result;
    result.timers = clock.source ();
    return result;
  }

  ::testing::AssertionResult
  until (char const *step, std::function<bool ()> const &done, ms budget)
  {
    if (tt::run_until (context, clock, done, budget))
      return ::testing::AssertionSuccess ();
    return ::testing::AssertionFailure ()
           << "Pending " << step << " at "
           << std::chrono::duration_cast<ms> (clock.now () - time_point ())
                  .count ()
           << " ms on virtual_clock, budget " << budget.count () << " ms";
  }
};

enum class verdict
{
  pending,
  accepted,
  expired
};

// The application accepts a reply strictly before its own deadline. The
// transport still delivers the reply even when the application has given up.
struct decision_t
{
  verdict result = verdict::pending;
  time_point at;
  int reports = 0;

  void
  finish (time_point now, time_point deadline, bool reply)
  {
    if (result != verdict::pending)
      return;
    result = reply && now < deadline ? verdict::accepted : verdict::expired;
    at = now;
    ++reports;
  }
};

void
check_boundary (ms limit, bool timer_first)
{
  SCOPED_TRACE (limit.count ());
  SCOPED_TRACE (timer_first);
  decision_t decision;
  int responses = 0;
  int alarms = 0;
  timeline_t line;
  auto timer = line.clock.source ().make_timer (line.context.get_executor ());
  fixture bench (line.context.get_executor (), line.clock, line.options (),
                 medium::stream);
  ASSERT_TRUE (bench.client);
  status reply;
  field::get<0> (reply) = 1;
  field::get<1> (reply) = 42;
  ASSERT_TRUE (bench.device->set_reply<tower::STATUS_t> (reply));
  // Six SLIP bytes, including both delimiters, with no escaping.
  bench.device->set_behavior (tt::behavior::slow_trickle (ms (20)));

  auto const start = line.clock.now ();
  auto const deadline = start + limit;
  auto arm = [&]
    {
      timer.async_wait_until (deadline,
                              [&, deadline] (std::error_code error)
                                {
                                  EXPECT_FALSE (error);
                                  EXPECT_EQ (line.clock.now (), deadline);
                                  ++alarms;
                                  decision.finish (line.clock.now (), deadline,
                                                   false);
                                });
    };
  if (timer_first)
    arm ();
  bench.client->STATUS (
      [&, start, deadline] (std::error_code error, status value)
        {
          EXPECT_FALSE (error);
          EXPECT_EQ (field::get<1> (value), 42);
          EXPECT_EQ (line.clock.now () - start, ms (120));
          ++responses;
          decision.finish (line.clock.now (), deadline, true);
        });
  bench.advance ();
  if (!timer_first)
    arm ();

  ASSERT_TRUE (line.until (
      "STATUS and application deadline", [&] { return responses && alarms; },
      ms (200)));
  EXPECT_EQ (responses, 1);
  EXPECT_EQ (alarms, 1);
  EXPECT_EQ (decision.reports, 1);
  EXPECT_EQ (decision.result,
             limit > ms (120) ? verdict::accepted : verdict::expired);
  EXPECT_EQ (decision.at, limit > ms (120) ? start + ms (120) : deadline);
}

TEST (LumexSimulatorDeadline, ReplyBeforeAtAndAfterApplicationDeadline)
{
  check_boundary (ms (121), true);
  check_boundary (ms (120), true);
  check_boundary (ms (120), false);
  check_boundary (ms (119), false);

  // A strand can finish processing a frame after the timer callback even
  // when the mock queued its last byte first. Exercise both callback orders.
  time_point const deadline = time_point () + ms (120);
  for (bool reply_first : { true, false })
    {
      decision_t decision;
      decision.finish (deadline, deadline, reply_first);
      decision.finish (deadline, deadline, !reply_first);
      EXPECT_EQ (decision.result, verdict::expired);
      EXPECT_EQ (decision.reports, 1);
    }
}

TEST (LumexSimulatorDeadline, LostFirstReplyRetriesAtTheRowTimeout)
{
  int calls = 0;
  timeline_t line;
  auto connect = tr::protocol::connect_options_for<tower> ();
  connect.client.dialogue.defaults.retries = 1;
  fixture bench (line.context.get_executor (), line.clock, line.options (),
                 medium::stream, connect);
  ASSERT_TRUE (bench.client);
  bench.device->set_behavior (tt::behavior::intermittent (1, 1000, 1));
  auto const start = line.clock.now ();
  bench.client->STATUS (
      [&] (std::error_code error, status)
        {
          EXPECT_FALSE (error);
          ++calls;
        });
  bench.advance (ms (149));
  EXPECT_EQ (calls, 0);
  EXPECT_EQ (bench.device->statistics ().requests, 1u);
  ASSERT_TRUE (
      line.until ("STATUS retry", [&] { return calls != 0; }, ms (1)));
  EXPECT_EQ (line.clock.now () - start, ms (150));
  EXPECT_EQ (bench.device->statistics ().requests, 2u);
  EXPECT_EQ (bench.client->statistics ().retries, 1u);
  EXPECT_EQ (calls, 1);
}

TEST (LumexSimulatorDeadline, ReconnectAndPollEveryMinuteForAnHour)
{
  int ticks = 0;
  int readings = 0;
  bool device_ready = false;
  timeline_t line;
  {
    fixture bench (line.context.get_executor (), line.clock, line.options (),
                   medium::stream);
    ASSERT_TRUE (bench.client);
    auto const lost = line.clock.now ();
    bench.stream->control.disconnect_after (ms (10));
    ASSERT_TRUE (line.until (
        "session reopen",
        [&]
          {
            return bench.stream->control.open_count () == 2
                   && !bench.states->empty ()
                   && bench.states->back ()
                          == tr::session::channel_state::open;
          },
        ms (200)));
    EXPECT_EQ (line.clock.now () - lost, ms (110));

    auto const start = line.clock.now ();
    auto const hour = std::chrono::hours (1);
    bench.device->after (hour, [&] { device_ready = true; });
    auto timer
        = line.clock.source ().make_timer (line.context.get_executor ());
    for (int minute = 1; minute <= 60; ++minute)
      {
        SCOPED_TRACE (minute);
        timer.async_wait_for (std::chrono::minutes (1),
                              [&] (std::error_code error)
                                {
                                  EXPECT_FALSE (error);
                                  ++ticks;
                                });
        ASSERT_TRUE (line.until (
            "minute timer", [&] { return ticks == minute; }, ms (60000)));
        EXPECT_EQ (line.clock.now () - start, std::chrono::minutes (minute));
        EXPECT_EQ (device_ready, minute == 60);
        bench.client->STATUS (
            [&] (std::error_code error, status)
              {
                EXPECT_FALSE (error);
                ++readings;
              });
        ASSERT_TRUE (line.until (
            "minute STATUS", [&] { return readings == minute; }, ms (150)));
      }
    EXPECT_EQ (line.clock.now () - start, hour);
    EXPECT_EQ (bench.device->statistics ().requests, 60u);
  }
  EXPECT_EQ (readings, 60);
  EXPECT_EQ (line.clock.pending (), 0u);
}

TEST (LumexSimulatorDeadline, VirtualTimeCannotAdvanceASteadyTimer)
{
  int calls = 0;
  timeline_t line;
  auto timer = tr::timing::steady_timer_source ().make_timer (
      line.context.get_executor ());
  timer.async_wait_for (std::chrono::hours (1),
                        [&] (std::error_code error)
                          {
                            EXPECT_EQ (error,
                                       tr::error::transport_errc::cancelled);
                            ++calls;
                          });
  auto const done = [&] { return calls != 0; };
  auto const result
      = line.until ("steady timer", done, std::chrono::hours (2));
  ASSERT_FALSE (result);
  std::string const message = result.message ();
  EXPECT_NE (message.find ("steady timer"), std::string::npos);
  EXPECT_NE (message.find ("virtual_clock"), std::string::npos);
  EXPECT_EQ (line.clock.now () - time_point (), std::chrono::hours (2));
  EXPECT_EQ (timer.cancel (), 1u);
  ASSERT_TRUE (line.until ("steady timer cancellation", done, ms (0)));
  EXPECT_EQ (calls, 1);
}
} // namespace
