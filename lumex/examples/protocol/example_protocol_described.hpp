// What the examples of a described protocol (example_protocol_json.cpp,
// example_protocol_xml.cpp) share: the walk from the table that
// lumex_protocol_generate wrote to a client that talks to a simulated stage
// lamp over loopback TCP. The table itself is not here: each example includes
// the header made from its own description file, names the format and passes
// the layers and the enumerations of that table in a small description of the
// lamp (`lamp_t`), so this code sees only the table and reads it by the
// names of its fields.
#ifndef LUMEX_EXAMPLES_PROTOCOL_DESCRIBED_HPP
#define LUMEX_EXAMPLES_PROTOCOL_DESCRIBED_HPP

#include <atomic>
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <system_error>
#include <utility>

#include "example_protocol_check.hpp"
#include "example_protocol_loopback.hpp"
#include "lumex/applied/transport/LumexTransport"
#include "lumex/core/protocol/export/LumexProtocolExportMarkdown.hpp"

#if defined(LUMEX_TRANSPORT_WITH_PROTOCOL)                                    \
    && defined(LUMEX_TRANSPORT_WITH_TESTING)
namespace described
{
namespace pr = lumex::applied::transport::protocol;
namespace tr = lumex::applied::transport;
namespace field = lumex::core::protocol::field;

/// What the lamp remembers between two requests: the brightness it was given.
/// The simulator calls the handlers on the thread of its device.
template <typename L> class lamp_model_t
{
public:
  using protocol = typename L::protocol;

  explicit lamp_model_t (loopback::device_t<protocol> &device)
      : device_ (device), level_raw_ (0)
  {
  }

  /// Tells the device who it is (model 3, firmware 12, serial 4711) and how it
  /// answers.
  static void
  install (loopback::device_t<protocol> &device)
  {
    std::shared_ptr<lamp_model_t> const model
        = std::make_shared<lamp_model_t> (device);
    pr::reply_of<typename protocol::WHO_t> who;
    who.model () = 3;
    who.firmware () = 12;
    who.serial () = 4711;
    device.simulator ().template set_reply<typename protocol::WHO_t> (who);
    device.simulator ().template on<typename protocol::STATUS_t> (
        [model] (field::record<> const &) { return model->status (); });
    device.simulator ().template on<typename protocol::SET_LEVEL_t> (
        [model] (typename tr::testing::device_simulator<protocol>::
                     template request_of<typename protocol::SET_LEVEL_t> const
                         &request)
          {
            model->level_raw_ = request.brightness ().raw;
            return model->status ();
          });
    // A started channel runs: the state decides what the device accepts.
    device.simulator ().template on<typename protocol::START_t> (
        [model] (
            typename tr::testing::device_simulator<protocol>::
                template request_of<typename protocol::START_t> const &request)
          {
            model->device_.simulator ().set_state (
                static_cast<std::int64_t> (L::state::on));
            pr::reply_of<typename protocol::START_t> started;
            started.channel () = request.channel ();
            return started;
          });
  }

private:
  pr::reply_of<typename protocol::STATUS_t>
  status () const
  {
    pr::reply_of<typename protocol::STATUS_t> out;
    out.state () = device_.simulator ().state ()
                           == static_cast<std::int64_t> (L::state::on)
                       ? L::run_state::on
                       : L::run_state::off;
    out.brightness ().raw = level_raw_;
    out.hours () = 1500;
    return out;
  }

  loopback::device_t<protocol> &device_;
  std::atomic<std::uint16_t> level_raw_;
};

/// The whole path of a described table, for the binary layer of `L`: the
/// table in Markdown, a client over TCP, the calls by name. `format` and
/// `description_file` are only printed.
template <typename L>
int
walk (char const *format, char const *description_file)
{
  using protocol = typename L::protocol;
  std::cout << "=== lumex::protocol: a table described in " << format
            << " ===\n\n";
  std::cout << "The description is " << description_file
            << "; lumex_protocol_generate turned it into the C++ table at "
               "build time.\n\n";

  std::cout << "--- the table, as its export tells it\n";
  lumex::core::protocol::index::index_result_t const &built
      = lumex::core::protocol::index::protocol_index<protocol> ();
  if (!built.has_value ())
    {
      std::cout << "the table does not index: " << built.error ().message
                << '\n';
      return 1;
    }
  std::string const markdown
      = lumex::core::protocol::index::export_markdown (*built);
  std::cout << markdown << '\n';
  check::expect (markdown.find ("ERASE_LOG") != std::string::npos
                     && markdown.find ("DELETE") != std::string::npos,
                 "the export names the row ERASE_LOG and its specification "
                 "name DELETE");
  check::expect (markdown.find ("brightness") != std::string::npos,
                 "the export names the field brightness");

  tr::stream::io_runner runner (1);
  loopback::device_t<protocol> device;
  lamp_model_t<L>::install (device);

  std::cout << "--- connect (): open, frame with the wire of the table, "
               "identify\n";
  pr::connect_options_t options = pr::connect_options_for<protocol> ();
  ::lumex::core::expected::result::expected<pr::client<protocol>,
                                            std::error_code>
      connected = pr::connect<protocol> (
          runner, pr::tcp ("127.0.0.1", device.port ()), options);
  if (!connected.has_value ())
    {
      std::cout << "cannot connect: " << connected.error ().message () << '\n';
      return 1;
    }
  pr::client<protocol> &client = connected.value ();
  pr::identity_result_t const who = client.identity ();
  if (!who.has_value ())
    {
      std::cout << "no identity: " << who.error ().message () << '\n';
      return 1;
    }
  std::cout << "  model " << who.value ().model << ", firmware "
            << who.value ().firmware << ", serial "
            << who.value ().serial_number << ", layer " << who.value ().layer
            << '\n';
  check::expect (who.value ().model == "StageLamp-3"
                     && who.value ().firmware == 12
                     && who.value ().serial_number == "4711",
                 "the identity reader of the description reads the model, the "
                 "firmware and the serial number");

  std::cout << "--- a reply read by the names of its fields\n";
  pr::call_result_t<typename protocol::STATUS_t> const status
      = client.STATUS ();
  if (!status.has_value ())
    {
      std::cout << "STATUS failed: " << status.error ().message () << '\n';
      return 1;
    }
  std::cout << "  STATUS () -> state " << to_string (status->state ())
            << ", brightness " << status->brightness ().value () << " %, "
            << status->hours () << " h lit\n";
  check::expect (status->state () == L::run_state::off
                     && status->hours () == 1500,
                 "STATUS of an idle lamp: state off, 1500 h lit");

  pr::call_result_t<typename protocol::SET_LEVEL_t> const level
      = client.SET_LEVEL (62.5);
  std::cout << "  SET_LEVEL (62.5) -> "
            << (level.has_value () ? "accepted" : level.error ().message ())
            << '\n';
  check::expect (level.has_value () && level->brightness ().raw == 625,
                 "SET_LEVEL (62.5) is accepted and the device holds 625 "
                 "tenths of a percent");

  std::cout << "--- a refusal: the NAK of a row that was refused\n";
  pr::call_result_t<typename protocol::START_t> const started
      = client.START (1);
  std::cout << "  START (1) -> "
            << (started.has_value ()
                    ? "channel " + std::to_string (int (started->channel ()))
                    : started.error ().message ())
            << '\n';
  check::expect (started.has_value () && int (started->channel ()) == 1,
                 "START (1) starts channel 1");
  pr::call_result_t<typename protocol::START_t> const again = client.START (2);
  std::cout << "  START (2) -> "
            << (again.has_value () ? "accepted" : again.error ().message ())
            << '\n';
  bool const refused
      = !again.has_value ()
        && again.error () == lumex::core::protocol::error::protocol_errc::nak;
  check::expect (refused, "START (2) in a running channel ends with "
                          "protocol_errc::nak");
  if (refused)
    {
      std::cout << "  the NAK: code " << int (again.error ().nak ().code ())
                << ", detail " << again.error ().nak ().detail () << '\n';
      check::expect (again.error ().nak ().code () == 0
                         && again.error ().nak ().detail () == 0,
                     "the NAK of the simulator is the sample refusal (0, 0)");
    }

  std::cout << "--- a dangerous row asks for confirm\n";
  // client.ERASE_LOG (3) does not compile: the row is marked dangerous in the
  // description ("dangerous": true).
  pr::call_result_t<typename protocol::ERASE_LOG_t> const erased
      = client.ERASE_LOG (pr::confirm, 3);
  std::cout << "  ERASE_LOG (confirm, 3) -> "
            << (erased.has_value () ? "done" : erased.error ().message ())
            << '\n';
  check::expect (erased.has_value (), "ERASE_LOG (confirm, 3) is done");

  client.close ();
  return check::exit_code ();
}
} // namespace described
#endif

#endif // !LUMEX_EXAMPLES_PROTOCOL_DESCRIBED_HPP
