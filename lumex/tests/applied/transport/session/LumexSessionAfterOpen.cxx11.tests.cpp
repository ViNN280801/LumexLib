// The after-open step of stream_session and message_session: it runs after
// every successful open of a transport (the first and each after a lost
// link), before the state turns open; its error is a failed open of that
// round (the usual backoff), a throw too, and open_timeout covers it. Mocks
// and a virtual clock; the test polls the context itself.

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <stdexcept>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/applied/transport/LumexTransport"

namespace
{
namespace tr = lumex::applied::transport;
namespace ss = lumex::applied::transport::session;
using ms = std::chrono::milliseconds;
using state = ss::channel_state;
using tr::error::transport_errc;

/// A stream session over one mock that opens again after a loss, with a hook.
class hooked_bench_t
{
public:
  hooked_bench_t ()
  {
    tr::testing::mock_options_t mock_options;
    mock_options.timers = clock.source ();
    mock.reset (new tr::testing::mock_stream (tr::testing::make_mock_stream (
        context.get_executor (), mock_options)));
    impl = mock->stream.impl ();
  }

  ~hooked_bench_t ()
  {
    session.reset ();
    settle ();
    mock.reset ();
    impl.reset ();
    settle ();
  }

  void
  make (ss::stream_session::after_open_t hook, ms open_timeout = ms (1000))
  {
    ss::session_options_t options;
    options.name = "hooked";
    options.policy.initial_delay = ms (100);
    options.policy.max_delay = ms (1000);
    options.policy.jitter = 0;
    options.open_timeout = open_timeout;
    options.timers = clock.source ();
    std::shared_ptr<tr::stream::stream_impl> const held = impl;
    session.reset (new ss::stream_session (
        context.get_executor (), [held] (tr::executor_type const &)
          { return tr::stream::byte_stream (held); }, options,
        std::move (hook)));
    session->start ();
    settle ();
  }

  void
  settle ()
  {
    tr::testing::run_until (context, clock, [] () { return false; }, ms (0));
  }

  bool
  run_until (std::function<bool ()> const &done, ms budget = ms (60000))
  {
    return tr::testing::run_until (context, clock, done, budget);
  }

  asio::io_context context;
  tr::testing::virtual_clock clock;
  std::unique_ptr<tr::testing::mock_stream> mock;
  std::shared_ptr<tr::stream::stream_impl> impl;
  std::unique_ptr<ss::stream_session> session;
};
} // namespace

TEST (LumexSessionAfterOpen,
      Hook_WhenTheTransportOpens_ThenItRunsBeforeTheStateIsOpen)
{
  hooked_bench_t bench;
  int calls = 0;
  state seen = state::closed;
  bool open_in_hook = false;
  ss::stream_session::after_open_done_t finish;
  bench.make (
      [&] (tr::stream::byte_stream &transport,
           ss::stream_session::after_open_done_t done)
        {
          ++calls;
          seen = bench.session->state ();
          open_in_hook = transport.is_open ();
          finish = std::move (done);
        });
  EXPECT_EQ (calls, 1);
  EXPECT_EQ (seen, state::connecting);
  EXPECT_TRUE (open_in_hook);
  // The hook has not finished: the session is not open.
  EXPECT_EQ (bench.session->state (), state::connecting);
  finish (std::error_code ());
  bench.settle ();
  EXPECT_EQ (bench.session->state (), state::open);
}

TEST (LumexSessionAfterOpen, Hook_WhenTheLinkIsLost_ThenItRunsAtEveryOpen)
{
  hooked_bench_t bench;
  int calls = 0;
  bench.make (
      [&] (tr::stream::byte_stream &,
           ss::stream_session::after_open_done_t done)
        {
          ++calls;
          done (std::error_code ());
        });
  EXPECT_EQ (bench.session->state (), state::open);
  EXPECT_EQ (calls, 1);
  bench.clock.advance (ms (200));
  bench.settle ();
  // A read is pending, so the loss is noticed.
  std::vector<std::uint8_t> buffer (8);
  bench.session->async_read_some (tr::mutable_bytes_t (buffer),
                                  [] (std::error_code, std::size_t) {});
  bench.settle ();
  bench.mock->control.disconnect ();
  bench.settle ();
  EXPECT_TRUE (bench.run_until ([&] () { return calls == 2; }));
  EXPECT_TRUE (bench.run_until (
      [&] () { return bench.session->state () == state::open; }));
  bench.settle ();
  EXPECT_EQ (calls, 2);
  EXPECT_EQ (bench.session->session_statistics ().reconnects, 1u);
}

TEST (LumexSessionAfterOpen,
      Hook_WhenItFails_ThenTheAttemptFailsAndTheNextOneWaitsItsDelay)
{
  hooked_bench_t bench;
  int calls = 0;
  bench.make (
      [&] (tr::stream::byte_stream &,
           ss::stream_session::after_open_done_t done)
        {
          ++calls;
          done (calls == 1 ? std::make_error_code (std::errc::io_error)
                           : std::error_code ());
        });
  EXPECT_EQ (calls, 1);
  EXPECT_EQ (bench.session->session_statistics ().failed_attempts, 1u);
  EXPECT_EQ (bench.session->session_statistics ().attempts, 1u);
  // The backoff: the second attempt is not made before the delay.
  bench.clock.advance (ms (50));
  bench.settle ();
  EXPECT_EQ (calls, 1);
  EXPECT_TRUE (bench.run_until (
      [&] () { return bench.session->state () == state::open; }));
  EXPECT_EQ (calls, 2);
  EXPECT_EQ (bench.session->session_statistics ().attempts, 2u);
}

TEST (LumexSessionAfterOpen, Hook_WhenItThrows_ThenTheAttemptFails)
{
  hooked_bench_t bench;
  int calls = 0;
  bench.make (
      [&] (tr::stream::byte_stream &,
           ss::stream_session::after_open_done_t done)
        {
          if (++calls == 1)
            throw std::runtime_error ("no");
          done (std::error_code ());
        });
  EXPECT_EQ (bench.session->session_statistics ().failed_attempts, 1u);
  EXPECT_TRUE (bench.run_until (
      [&] () { return bench.session->state () == state::open; }));
  EXPECT_EQ (calls, 2);
}

TEST (LumexSessionAfterOpen,
      Hook_WhenItNeverEnds_ThenTheOpenTimeoutFailsTheAttempt)
{
  hooked_bench_t bench;
  int calls = 0;
  bench.make ([&] (tr::stream::byte_stream &,
                   ss::stream_session::after_open_done_t) { ++calls; },
              ms (300));
  EXPECT_EQ (calls, 1);
  bench.clock.advance (ms (400));
  bench.settle ();
  EXPECT_GE (bench.session->session_statistics ().failed_attempts, 1u);
  EXPECT_NE (bench.session->state (), state::open);
}

TEST (LumexSessionAfterOpen,
      Hook_WhenTheSessionCloses_ThenALateEndChangesNothing)
{
  hooked_bench_t bench;
  ss::stream_session::after_open_done_t finish;
  bench.make ([&] (tr::stream::byte_stream &,
                   ss::stream_session::after_open_done_t done)
                { finish = std::move (done); });
  bench.session->close ();
  bench.settle ();
  finish (std::error_code ());
  bench.settle ();
  EXPECT_EQ (bench.session->state (), state::closed);
}

TEST (LumexSessionAfterOpen,
      MessageSession_WhenTheHookRuns_ThenTheStateWaitsForIt)
{
  asio::io_context context;
  tr::testing::virtual_clock clock;
  tr::testing::mock_options_t mock_options;
  mock_options.timers = clock.source ();
  tr::testing::mock_datagram mock = tr::testing::make_mock_datagram (
      context.get_executor (), mock_options);
  std::shared_ptr<tr::datagram::message_impl> const impl
      = mock.transport.impl ();
  ss::session_options_t options;
  options.timers = clock.source ();
  int calls = 0;
  ss::message_session::after_open_done_t finish;
  {
    ss::message_session session (
        context.get_executor (), [impl] (tr::executor_type const &)
          { return tr::datagram::message_transport (impl); }, options,
        [&] (tr::datagram::message_transport &transport,
             ss::message_session::after_open_done_t done)
          {
            ++calls;
            EXPECT_TRUE (transport.is_open ());
            finish = std::move (done);
          });
    session.start ();
    tr::testing::run_until (context, clock, [] () { return false; }, ms (0));
    EXPECT_EQ (calls, 1);
    EXPECT_EQ (session.state (), state::connecting);
    finish (std::error_code ());
    tr::testing::run_until (context, clock, [] () { return false; }, ms (0));
    EXPECT_EQ (session.state (), state::open);
  }
  tr::testing::run_until (context, clock, [] () { return false; }, ms (0));
}
