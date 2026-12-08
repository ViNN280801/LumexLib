// The client that the table of a protocol generates, over a real TCP
// connection on the loopback interface. The device is an invented stage lamp
// (example_protocol_lamp.hpp) that a testing::device_simulator makes from the
// same table; the program never sees the simulator on the wire, only bytes.
// The table has two layers, one wire form with hexadecimal digits in a line
// and one with bytes behind a length byte, and one function template runs the
// same calls on both clients. Shown here: connect (), a method per row in the
// synchronous form, with a callback and as a std::future, a reply the device
// refuses, a lost reply that the client asks for again (retries counted), a
// dangerous row that needs confirm, and the counters of both ends. One call,
// connect<P>, opens the connection, frames it with the wire the table names
// and identifies the device.
#include <atomic>
#include <chrono>
#include <cstdint>
#include <future>
#include <iostream>
#include <memory>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "example_protocol_check.hpp"
#include "example_protocol_lamp.hpp"
#include "example_protocol_loopback.hpp"

#if defined(LUMEX_TRANSPORT_WITH_PROTOCOL)                                    \
    && defined(LUMEX_TRANSPORT_WITH_TESTING)
namespace pr = lumex::applied::transport::protocol;
namespace tr = lumex::applied::transport;

namespace
{
namespace field = lumex::core::protocol::field;

// The transport log of this binary, restricted to the dialogue: the lines of
// the engine are the frames in the words of the table.
void
print_record (tr::log::log_record_t const &record)
{
  std::cout << "    [log] " << record.message << '\n';
}

// What the simulated lamp remembers between two requests: the brightness it
// was given and whether a channel runs. The simulator calls the handlers on
// the thread of the device; the main thread only reads the replies. The
// handlers share the model, so it lives as long as the simulator that holds
// them, however the caller's scopes end.
template <typename P> class lamp_model_t
{
public:
  explicit lamp_model_t (loopback::device_t<P> &device)
      : device_ (device), level_raw_ (0)
  {
  }

  // Tells the device who it is and how it answers.
  static void
  install (loopback::device_t<P> &device)
  {
    std::shared_ptr<lamp_model_t> const model
        = std::make_shared<lamp_model_t> (device);
    // Who the device is: StageLamp-3, firmware 12, serial 4711.
    device.simulator ().template set_reply<typename P::WHO_t> (
        lamp::who_reply<P> (3, 12, 4711));
    device.simulator ().template on<typename P::STATUS_t> (
        [model] (field::record<> const &) { return model->status (); });
    device.simulator ().template on<typename P::SET_LEVEL_t> (
        [model] (
            typename tr::testing::device_simulator<P>::template request_of<
                typename P::SET_LEVEL_t> const &request)
          {
            model->level_raw_ = request.brightness ().raw;
            return model->status ();
          });
    // A started channel runs: the state decides what the device accepts.
    device.simulator ().template on<typename P::START_t> (
        [model] (typename tr::testing::device_simulator<
                 P>::template request_of<typename P::START_t> const &request)
          {
            model->device_.simulator ().set_state (
                lamp::state_code (lamp::state::on));
            pr::reply_of<typename P::START_t> started;
            started.channel () = request.channel ();
            return started;
          });
  }

private:
  pr::reply_of<typename P::STATUS_t>
  status () const
  {
    pr::reply_of<typename P::STATUS_t> out;
    out.state ()
        = device_.simulator ().state () == lamp::state_code (lamp::state::on)
              ? lamp::run_state::on
              : lamp::run_state::off;
    out.brightness ().raw = level_raw_;
    out.hours () = 1500;
    return out;
  }

  loopback::device_t<P> &device_;
  std::atomic<std::uint16_t> level_raw_;
};

// The same calls for every layer of the table: what an application writes
// once.
template <typename P>
bool
talk (char const *title, loopback::device_t<P> &device,
      tr::stream::io_runner &runner)
{
  std::cout << "=== " << title << " ===\n";
  lamp_model_t<P>::install (device);

  // One call: the TCP stream, the wire of the table and the identification
  // (the reader of the table reads WHO as an identity).
  pr::connect_options_t options = pr::connect_options_for<P> ();
  options.client.dialogue.name = title;
  ::lumex::core::expected::result::expected<pr::client<P>, std::error_code>
      connected = pr::connect<P> (
          runner, pr::tcp ("127.0.0.1", device.port ()), options);
  if (!connected.has_value ())
    {
      std::cout << "cannot connect: " << connected.error ().message () << '\n';
      return false;
    }
  pr::client<P> &client = connected.value ();
  check::expect (client.engine ().name () == title,
                 "connect () gives options.client to the dialogue");

  std::cout << "--- connect (): WHO, read as an identity\n";
  pr::identity_result_t const who = client.identity ();
  if (!who.has_value ())
    {
      std::cout << "no identity: " << who.error ().message () << '\n';
      return false;
    }
  check::expect (
      who.value ().model == "StageLamp-3" && who.value ().firmware == 12
          && who.value ().serial_number == "4711",
      "connect () reads the model, the firmware and the serial number");
  std::cout << "  model " << who.value ().model << ", firmware "
            << who.value ().firmware << ", serial "
            << who.value ().serial_number << ", layer " << who.value ().layer
            << '\n';

  std::cout << "--- synchronous calls: one method per row\n";
  pr::call_result_t<typename P::STATUS_t> const status = client.STATUS ();
  if (!status.has_value ())
    {
      std::cout << "STATUS failed: " << status.error ().message () << '\n';
      return false;
    }
  std::cout << "  STATUS () -> " << lamp::show_status<P> (status.value ())
            << '\n';
  check::expect (lamp::show_status<P> (status.value ())
                     == "state off, brightness 0.0 %, 1500 h lit",
                 "STATUS of an idle lamp");
  // An argument is the engineering value of its field (tenths on the wire).
  pr::call_result_t<typename P::SET_LEVEL_t> const level
      = client.SET_LEVEL (62.5, tr::deadline_t (500));
  std::cout << "  SET_LEVEL (62.5, deadline 500 ms) -> "
            << (level.has_value () ? "accepted" : level.error ().message ())
            << '\n';
  check::expect (
      level.has_value () && level->brightness ().raw == 625,
      "SET_LEVEL (62.5) is accepted and the device holds 625 tenths");
  pr::call_result_t<typename P::START_t> const started = client.START (1);
  std::cout << "  START (1) -> "
            << (started.has_value ()
                    ? "channel " + std::to_string (int (started->channel ()))
                    : started.error ().message ())
            << '\n';

  check::expect (started.has_value () && int (started->channel ()) == 1,
                 "START (1) starts channel 1");

  std::cout << "--- the channel runs now, so START again is refused (NAK)\n";
  pr::call_result_t<typename P::START_t> const again = client.START (2);
  std::cout << "  START (2) -> "
            << (again.has_value () ? "accepted" : again.error ().message ())
            << '\n';
  check::expect (
      !again.has_value ()
          && again.error ()
                 == lumex::core::protocol::error::protocol_errc::nak,
      "START (2) in a running channel ends with protocol_errc::nak");
  // The error of an ack_nak row holds what the device refused with, read by
  // the names of the NAK layout (the simulator refuses with the sample NAK).
  std::cout << "  the NAK: code " << int (again.error ().nak ().code ())
            << ", detail " << again.error ().nak ().detail () << '\n';
  check::expect (again.error ().nak ().code () == 0
                     && again.error ().nak ().detail () == 0,
                 "the NAK of the simulator is the sample refusal (0, 0)");

  std::cout << "--- asynchronous calls: a callback and a future\n";
  std::promise<std::string> reported;
  client.STATUS (
      [&reported] (std::error_code error,
                   pr::reply_of<typename P::STATUS_t> value)
        {
          reported.set_value (error ? error.message ()
                                    : lamp::show_status<P> (value));
        });
  std::string const by_callback = reported.get_future ().get ();
  std::cout << "  callback: " << by_callback << '\n';
  check::expect (by_callback == "state on, brightness 62.5 %, 1500 h lit",
                 "the callback gets the status of the running lamp");
  try
    {
      std::future<pr::reply_of<typename P::STATUS_t>> later
          = client.STATUS (asio::use_future);
      std::string const by_future = lamp::show_status<P> (later.get ());
      std::cout << "  future:   " << by_future << '\n';
      check::expect (by_future == "state on, brightness 62.5 %, 1500 h lit",
                     "the future gets the status of the running lamp");
    }
  catch (std::system_error const &error)
    {
      std::cout << "  future failed: " << error.code ().message () << '\n';
      check::expect (false, "the future holds a reply");
    }

  std::cout << "--- a lost reply: the client asks again (retries (2) of "
               "STATUS)\n";
  pr::dialogue_statistics_t const before = client.statistics ();
  // The device loses the first reply it would send and is perfect after it.
  device.simulator ().set_behavior (
      tr::testing::behavior::intermittent (1, 1000, 1));
  pr::call_result_t<typename P::STATUS_t> const retried = client.STATUS ();
  device.simulator ().set_behavior (tr::testing::behavior::perfect ());
  pr::dialogue_statistics_t const after = client.statistics ();
  std::cout << "  STATUS () -> "
            << (retried.has_value () ? lamp::show_status<P> (retried.value ())
                                     : retried.error ().message ())
            << "\n  requests written " << after.requests - before.requests
            << ", timeouts " << after.timeouts - before.timeouts
            << ", retries " << after.retries - before.retries << '\n';
  check::expect (
      retried.has_value () && after.retries - before.retries == 1
          && after.timeouts - before.timeouts == 1
          && after.requests - before.requests == 2,
      "the lost reply costs one timeout and one retry (two requests)");

  std::cout << "--- a dangerous row: the first argument is confirm\n";
  // client.ERASE_LOG (3) does not compile: a row marked dangerous asks for
  // the confirmation in the call itself.
  pr::call_result_t<typename P::ERASE_LOG_t> const erased
      = client.ERASE_LOG (pr::confirm, 3);
  std::cout << "  ERASE_LOG (confirm, 3) -> "
            << (erased.has_value () ? "done" : erased.error ().message ())
            << '\n';
  check::expect (erased.has_value (), "ERASE_LOG (confirm, 3) is done");

  std::cout << "--- the counters\n";
  pr::dialogue_statistics_t const total = client.statistics ();
  std::cout << "  client: requests " << total.requests << ", replies "
            << total.replies << ", retries " << total.retries << ", timeouts "
            << total.timeouts << ", naks " << total.naks << ", late replies "
            << total.late_replies << '\n';
  tr::testing::simulator_statistics_t const seen
      = device.simulator ().statistics ();
  std::cout << "  device: requests " << seen.requests << ", replies "
            << seen.replies << ", refused " << seen.refused
            << ", START requested " << seen.requests_of ("START") << " time(s)"
            << '\n';
  check::expect (total.naks == 1 && total.retries == 1,
                 "the client counted one NAK and one retry");
  check::expect (seen.requests_of ("START") == 2 && seen.refused == 1,
                 "the device was asked START twice and refused once");
  client.close ();
  return true;
}
} // namespace

int
main ()
{
  std::cout << "=== lumex::transport: a generated client over loopback TCP "
               "===\n\n";
  // The lines of the dialogue, frames as the table describes them.
  tr::log::set_log_sink (&print_record);
  tr::log::set_log_level (tr::log::log_level::info);
  std::vector<std::string> allow;
  allow.push_back ("transport.dialogue");
  tr::log::set_component_filter (allow, std::vector<std::string> ());

  // One thread runs the streams; the synchronous calls wait on this one.
  tr::stream::io_runner runner (1);
  bool ok = true;
  {
    loopback::device_t<lamp::lamp_text> device;
    ok = talk<lamp::lamp_text> ("text form: hex digits in a line", device,
                                runner)
         && ok;
  }
  std::cout << '\n';
  {
    loopback::device_t<lamp::lamp_binary> device;
    ok = talk<lamp::lamp_binary> ("binary form: bytes behind a length", device,
                                  runner)
         && ok;
  }
  return ok && check::exit_code () == 0 ? 0 : 1;
}
#else
int
main ()
{
  std::cout << "built without the dialogue layer or the testing support "
               "(LUMEX_BUILD_PROTOCOL, LUMEX_BUILD_FRAMING, "
               "LUMEX_TRANSPORT_WITH_TESTING): nothing to show\n";
  return 0;
}
#endif
