#include <chrono>
#include <iostream>
#include <system_error>
#include <utility>

#include "lumex/applied/transport/LumexTransport"
#include "lumex/core/framing/LumexFraming"
#include "lumex/core/protocol/LumexProtocol"

namespace tr = lumex::applied::transport;
namespace pr = tr::protocol;
namespace tt = tr::testing;

namespace lumex
{
namespace examples
{
namespace transport
{
namespace sensor
{
// A single command byte identifies a request and its reply inside a SLIP
// frame.
struct header_t
{
  using lumex_vocabulary = pr::dialogue::vocabulary_t;
  using key_reader = lumex::core::protocol::index::key_at<0, 1>;
};

#define SENSOR_ROWS(X, X_AS)                                                  \
  X (MEASURE, 0x01, "Read the sensor", (), (), (u8_), (timeout (100)))
LUMEX_PROTOCOL_DEFINE (sensor_t, lumex::core::framing::slip::slip_codec,
                       header_t, SENSOR_ROWS);
#undef SENSOR_ROWS
} // namespace sensor
} // namespace transport
} // namespace examples
} // namespace lumex

int
main ()
{
  using lumex::examples::transport::sensor::sensor_t;
  using ms = std::chrono::milliseconds;
  tr::log::set_log_level (tr::log::log_level::off);

  // The callbacks share the main thread and their results outlive the context.
  std::error_code error;
  bool opened = false;
  int completed = 0;
  int reading = 0;
  asio::io_context context;
  tt::virtual_clock clock;
  tt::mock_options_t mock_options;
  mock_options.timers = clock.source ();
  auto mock = tt::make_mock_stream (context.get_executor (), mock_options);
  mock.stream.async_open (
      [&] (std::error_code ec)
        {
          error = ec;
          opened = true;
        });
  if (!tt::run_until (
          context, clock, [&] { return opened; }, ms (10))
      || error)
    {
      std::cerr << "Could not open the mock stream\n";
      return 1;
    }

  tt::device_simulator<sensor_t> device (mock.control, clock);
  if (!device.set_reply<sensor_t::MEASURE_t> (42))
    {
      std::cerr << "Could not set the sensor reply\n";
      return 1;
    }

  auto options = pr::client_options_for<sensor_t> ();
  options.dialogue.timers = clock.source ();
  pr::client<sensor_t> client (pr::wire_of_t<sensor_t>::link (
                                   pr::endpoint_t (), std::move (mock.stream)),
                               options);
  auto measure = [&] (int count)
    {
      client.MEASURE (
          [&] (std::error_code ec, pr::reply_of<sensor_t::MEASURE_t> value)
            {
              error = ec;
              reading = value;
              ++completed;
            });
      return tt::run_until (
          context, clock, [&] { return completed == count; }, ms (200));
    };

  if (!measure (1) || error || reading != 42)
    {
      std::cerr << "Expected a reading of 42\n";
      return 1;
    }
  std::cout << "MEASURE: " << reading << '\n';

  device.set_behavior (tt::behavior::silent ());
  auto const start = clock.now ();
  if (!measure (2)
      || error != lumex::core::protocol::error::protocol_errc::timeout
      || clock.now () - start != ms (100)
      || device.statistics ().not_processed != 1)
    {
      std::cerr << "Expected a timeout after 100 ms of virtual time\n";
      return 1;
    }
  std::cout << "MEASURE: timeout\n";
}
