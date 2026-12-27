// A generated client and a simulated device on the same virtual timeline.
#ifndef LUMEX_TESTS_APPLIED_TRANSPORT_TESTING_SIMULATOR_CLIENT_FIXTURE_HPP
#define LUMEX_TESTS_APPLIED_TRANSPORT_TESTING_SIMULATOR_CLIENT_FIXTURE_HPP

#include <chrono>
#include <memory>
#include <system_error>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/applied/transport/LumexTransport"

namespace lumex_simulator_test
{
namespace tr = lumex::applied::transport;
namespace pr = tr::protocol;
namespace tt = tr::testing;

enum class medium
{
  stream,
  datagram
};

// The caller owns the context and the device clock. Use clock.source () in
// the mock options to run the transport, session and dialogue in lockstep.
// Use a table that opens immediately. The fixture sets session logging,
// deterministic reconnects, names and timer sources on the given options.
// Only the fixture's driver may poll this context during setup and teardown.
template <typename P> class client_fixture
{
public:
  using state_log = std::vector<tr::session::channel_state>;

  client_fixture (asio::io_context::executor_type const &executor,
                  tt::virtual_clock &clock, tt::mock_options_t const &options,
                  medium channel,
                  pr::connect_options_t connect
                  = pr::connect_options_for<P> ())
      : states (std::make_shared<state_log> ()),
        context_ (executor.context ()), clock_ (clock)
  {
    connect.reconnect = true;
    connect.session.policy.jitter = 0;
    connect.session.name = connect.client.dialogue.name = options.name;
    connect.session.timers = connect.client.dialogue.timers = options.timers;
    auto const log = states;
    connect.session.on_state_change
        = [log] (tr::session::state_change_t const &event) {
            log->push_back (event.current);
          };

    pr::endpoint_t const endpoint = make_device (executor, options, channel);
    struct opened_t
    {
      int calls = 0;
      std::unique_ptr<pr::client<P> > value;
    };
    auto const opened = std::make_shared<opened_t> ();
    pr::async_connect<P> (
        executor, endpoint, connect,
        [opened] (std::error_code error, pr::client<P> connected) {
          ++opened->calls;
          EXPECT_FALSE (error) << error.message ();
          if (!error)
            opened->value.reset (new pr::client<P> (std::move (connected)));
        });
    advance ();
    EXPECT_EQ (opened->calls, 1);
    client = std::move (opened->value);
  }

  ~client_fixture ()
  {
    client.reset ();
    advance ();
    device.reset ();
    stream.reset ();
    datagram.reset ();
    advance ();
  }

  client_fixture (client_fixture const &) = delete;
  client_fixture &operator= (client_fixture const &) = delete;
  client_fixture (client_fixture &&) = delete;
  client_fixture &operator= (client_fixture &&) = delete;

  void
  advance (std::chrono::milliseconds by = std::chrono::milliseconds (0))
  {
    tt::run_until (context_, clock_, [] () { return false; }, by);
  }

  std::shared_ptr<state_log> const states;
  std::unique_ptr<tt::mock_stream> stream;
  std::unique_ptr<tt::mock_datagram> datagram;
  std::unique_ptr<tt::device_simulator<P> > device;
  std::unique_ptr<pr::client<P> > client;

private:
  pr::endpoint_t
  make_device (tr::executor_type const &executor,
               tt::mock_options_t const &options, medium channel)
  {
    if (channel == medium::stream)
      {
        stream.reset (
            new tt::mock_stream (tt::make_mock_stream (executor, options)));
        device.reset (new tt::device_simulator<P> (stream->control, clock_));
        auto const impl = stream->stream.impl ();
        return pr::stream_factory ([impl] (tr::executor_type const &) {
          return tr::stream::byte_stream (impl);
        });
      }
    datagram.reset (
        new tt::mock_datagram (tt::make_mock_datagram (executor, options)));
    device.reset (new tt::device_simulator<P> (datagram->control, clock_));
    auto const impl = datagram->transport.impl ();
    return pr::message_factory ([impl] (tr::executor_type const &) {
      return tr::datagram::message_transport (impl);
    });
  }

  asio::io_context &context_;
  tt::virtual_clock &clock_;
};
} // namespace lumex_simulator_test

#endif // !LUMEX_TESTS_APPLIED_TRANSPORT_TESTING_SIMULATOR_CLIENT_FIXTURE_HPP
