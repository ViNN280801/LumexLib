// The bench of the wire and connect tests: a device simulator of table P on a
// mock stream or a mock datagram transport, built from the table's wire (no
// codec given), on a virtual clock the test moves. The factories of the
// endpoints give the same mock again, as a device that comes back on the same
// wire.
#ifndef LUMEX_TESTS_APPLIED_TRANSPORT_PROTOCOL_CLIENT_WIRE_BENCH_HPP
#define LUMEX_TESTS_APPLIED_TRANSPORT_PROTOCOL_CLIENT_WIRE_BENCH_HPP

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/applied/transport/LumexTransport"
#include "lumex/tests/applied/transport/protocol/client/LumexClientWireTables.hpp"

namespace lumex_wire_test
{
namespace tr = lumex::applied::transport;
namespace pr = lumex::applied::transport::protocol;
namespace fr = lumex::core::framing;
namespace field = lumex::core::protocol::field;
namespace tables = lumex_tests::wire_tables;
using ms = std::chrono::milliseconds;
using lumex::core::protocol::error::protocol_errc;
using tr::error::transport_errc;

/// What WHO of the tower says.
template <typename P>
pr::reply_of<typename P::WHO_t>
tower_who (int model, int firmware, int serial)
{
  pr::reply_of<typename P::WHO_t> who;
  field::get<0> (who) = static_cast<std::uint8_t> (model);
  field::get<1> (who) = static_cast<std::uint16_t> (firmware);
  field::get<2> (who) = static_cast<std::uint16_t> (serial);
  return who;
}

/// A device of table `P` on a mock stream, with the codec of the table.
template <typename P> class stream_device_t
{
public:
  stream_device_t ()
  {
    tr::testing::mock_options_t options;
    options.timers = clock.source ();
    mock.reset (new tr::testing::mock_stream (
        tr::testing::make_mock_stream (context.get_executor (), options)));
    impl = mock->stream.impl ();
    device.reset (new tr::testing::device_simulator<P> (mock->control, clock));
    device->template set_reply<typename P::WHO_t> (tower_who<P> (7, 12, 345));
  }

  ~stream_device_t ()
  {
    device.reset ();
    settle ();
    mock.reset ();
    impl.reset ();
    settle ();
  }

  stream_device_t (stream_device_t const &) = delete;
  stream_device_t &operator= (stream_device_t const &) = delete;

  /// The endpoint that gives the mock stream (every call gives the same one).
  pr::endpoint_t
  endpoint ()
  {
    std::shared_ptr<tr::stream::stream_impl> const held = impl;
    return pr::stream_factory ([held] (tr::executor_type const &)
                                 { return tr::stream::byte_stream (held); });
  }

  /// Runs the ready handlers without moving the clock.
  void
  settle ()
  {
    tr::testing::run_until (context, clock, [] () { return false; }, ms (0));
  }

  /// Runs and moves the clock until `done` or `budget` passed.
  bool
  run_until (std::function<bool ()> const &done, ms budget = ms (60000))
  {
    return tr::testing::run_until (context, clock, done, budget);
  }

  asio::io_context context;
  tr::testing::virtual_clock clock;
  std::unique_ptr<tr::testing::mock_stream> mock;
  std::shared_ptr<tr::stream::stream_impl> impl;
  std::unique_ptr<tr::testing::device_simulator<P>> device;
};

/// A device of table `P` on a mock datagram transport.
template <typename P> class datagram_device_t
{
public:
  datagram_device_t ()
  {
    tr::testing::mock_options_t options;
    options.timers = clock.source ();
    mock.reset (new tr::testing::mock_datagram (
        tr::testing::make_mock_datagram (context.get_executor (), options)));
    impl = mock->transport.impl ();
    device.reset (new tr::testing::device_simulator<P> (mock->control, clock));
    device->template set_reply<typename P::WHO_t> (tower_who<P> (7, 12, 345));
  }

  ~datagram_device_t ()
  {
    device.reset ();
    settle ();
    mock.reset ();
    impl.reset ();
    settle ();
  }

  datagram_device_t (datagram_device_t const &) = delete;
  datagram_device_t &operator= (datagram_device_t const &) = delete;

  pr::endpoint_t
  endpoint ()
  {
    std::shared_ptr<tr::datagram::message_impl> const held = impl;
    return pr::message_factory (
        [held] (tr::executor_type const &)
          { return tr::datagram::message_transport (held); });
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
  std::unique_ptr<tr::testing::mock_datagram> mock;
  std::shared_ptr<tr::datagram::message_impl> impl;
  std::unique_ptr<tr::testing::device_simulator<P>> device;
};

/// What an identification ended with.
struct identified_t
{
  int calls = 0;
  std::error_code error;
  pr::identity_t identity;
};

/// Runs `identify` of `client` on `bench` to its end.
template <typename Bench, typename Client>
identified_t
identify_on (Bench &bench, Client &client)
{
  std::shared_ptr<identified_t> const out = std::make_shared<identified_t> ();
  client.async_identify (
      [out] (std::error_code error, pr::identity_t identity)
        {
          ++out->calls;
          out->error = error;
          out->identity = std::move (identity);
        });
  EXPECT_TRUE (bench.run_until ([&] () { return out->calls != 0; }));
  bench.settle ();
  EXPECT_EQ (out->calls, 1);
  return *out;
}
} // namespace lumex_wire_test

#endif // !LUMEX_TESTS_APPLIED_TRANSPORT_PROTOCOL_CLIENT_WIRE_BENCH_HPP
