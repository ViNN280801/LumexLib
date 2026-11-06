// connect<P> and async_connect<P> (todo 185): endpoint_t and its helpers, the
// options (identify on connect, reconnect), every failure of the open and of
// the identification, a session under the client that the client keeps, the
// completion token styles (exactly one completion, never inline), a loopback
// TCP and UDP peer, and the movable client with its moved-from state. The
// device is the simulator of the table on mocks and a virtual clock; the
// synchronous forms run with a runner on another thread.

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <string>
#include <system_error>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#if defined(__linux__)
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#endif

#include <gtest/gtest.h>

#include "lumex/tests/applied/transport/protocol/client/LumexClientWireBench.hpp"

namespace
{
using namespace lumex_wire_test;
using tables::tower_t;
namespace ss = lumex::applied::transport::session;

/// What a connect ended with.
template <typename P> struct connected_t
{
  int calls = 0;
  std::error_code error;
  std::unique_ptr<pr::client<P>> client;
};

/// Starts `async_connect` with a callback that records the outcome.
template <typename P, typename Bench>
std::shared_ptr<connected_t<P>>
start_connect (Bench &bench, pr::endpoint_t const &endpoint,
               pr::connect_options_t const &options)
{
  std::shared_ptr<connected_t<P>> const out
      = std::make_shared<connected_t<P>> ();
  pr::async_connect<P> (bench.context.get_executor (), endpoint, options,
                        [out] (std::error_code error, pr::client<P> client)
                          {
                            ++out->calls;
                            out->error = error;
                            if (!error)
                              out->client.reset (
                                  new pr::client<P> (std::move (client)));
                          });
  return out;
}

/// The options of the benches: the clock of the bench everywhere.
template <typename P, typename Bench>
pr::connect_options_t
bench_options (Bench &bench)
{
  pr::connect_options_t options = pr::connect_options_for<P> ();
  options.client.dialogue.timers = bench.clock.source ();
  options.session.name = "connect-bench";
  options.session.policy.initial_delay = ms (100);
  options.session.policy.max_delay = ms (1000);
  options.session.policy.jitter = 0;
  options.session.open_timeout = ms (1000);
  options.session.timers = bench.clock.source ();
  return options;
}

/// Runs a connect of `endpoint` to its completion.
template <typename P, typename Bench>
std::shared_ptr<connected_t<P>>
connect_to_end (Bench &bench, pr::endpoint_t const &endpoint,
                pr::connect_options_t const &options)
{
  std::shared_ptr<connected_t<P>> const out
      = start_connect<P> (bench, endpoint, options);
  EXPECT_EQ (out->calls, 0) << "completed inside the call";
  EXPECT_TRUE (bench.run_until ([&] () { return out->calls != 0; }));
  bench.settle ();
  EXPECT_EQ (out->calls, 1);
  return out;
}

template <typename P, typename Bench>
pr::call_result_t<typename P::STATUS_t>
read_status (Bench &bench, pr::client<P> &client)
{
  std::shared_ptr<int> const calls = std::make_shared<int> (0);
  std::shared_ptr<std::error_code> const error
      = std::make_shared<std::error_code> ();
  std::shared_ptr<pr::reply_of<typename P::STATUS_t>> const value
      = std::make_shared<pr::reply_of<typename P::STATUS_t>> ();
  client.STATUS (
      [calls, error, value] (std::error_code ended,
                             pr::reply_of<typename P::STATUS_t> got)
        {
          ++*calls;
          *error = ended;
          *value = got;
        });
  EXPECT_TRUE (bench.run_until ([&] () { return *calls != 0; }));
  bench.settle ();
  if (*error)
    return ::lumex::core::expected::error::unexpected<std::error_code> (
        *error);
  return pr::call_result_t<typename P::STATUS_t> (*value);
}

/// How a call of a client that was moved from ended: the code, and whether the
/// handler ran on another thread than the one that called (it never runs
/// inside the call; the empty client completes on the system executor).
struct detached_t
{
  std::error_code error;
  bool elsewhere = false;
};

/// Runs `call (report)`, where `call` starts an asynchronous operation whose
/// handler calls `report (error)`.
template <typename Call>
detached_t
run_detached (Call call)
{
  std::shared_ptr<std::promise<detached_t>> const done
      = std::make_shared<std::promise<detached_t>> ();
  std::thread::id const caller = std::this_thread::get_id ();
  call (
      [done, caller] (std::error_code error)
        {
          detached_t out;
          out.error = error;
          out.elsewhere = std::this_thread::get_id () != caller;
          done->set_value (out);
        });
  return done->get_future ().get ();
}

std::uint64_t
requests_of (tr::testing::simulator_statistics_t const &statistics)
{
  return statistics.requests;
}

TEST (LumexClientConnect,
      Defaults_WhenOptionsAreMadeForATable_ThenTheyAreTheDecidedOnes)
{
  // Decisions 185.3 and 185.4: reconnect off, identify on, three seconds to
  // open.
  pr::connect_options_t const options = pr::connect_options_for<tower_t> ();
  EXPECT_FALSE (options.reconnect);
  EXPECT_TRUE (options.identify);
  EXPECT_EQ (options.open_deadline, ms (3000));
}

TEST (LumexClientConnect,
      Endpoint_WhenMadeByTheHelpers_ThenTheKindAndTheFieldsAreSet)
{
  using kind = pr::endpoint_t::candidate_kind;
  tr::net::tcp_options_t tcp_options;
  tcp_options.no_delay = false;
  pr::endpoint_t const tcp = pr::tcp ("10.0.0.5", 5000, tcp_options);
  EXPECT_EQ (tcp.kind, kind::network);
  EXPECT_EQ (tcp.network.host, "10.0.0.5");
  EXPECT_EQ (tcp.network.port, 5000);
  EXPECT_FALSE (tcp.tcp.no_delay);
  pr::endpoint_t const udp = pr::udp ("10.0.0.6", 5001);
  EXPECT_EQ (udp.kind, kind::network_datagram);
  EXPECT_EQ (udp.network.host, "10.0.0.6");
  EXPECT_EQ (udp.network.port, 5001);
  tr::serial::serial_settings_t settings;
  settings.baud_rate = 19200;
  pr::endpoint_t const serial = pr::serial ("/dev/ttyUSB0", settings);
  EXPECT_EQ (serial.kind, kind::serial);
  EXPECT_EQ (serial.serial.path, "/dev/ttyUSB0");
  EXPECT_EQ (serial.serial.settings.baud_rate, 19200u);
  pr::endpoint_t const usb = pr::serial_usb ("16E0", "0001", "SN9", settings);
  EXPECT_EQ (usb.kind, kind::serial);
  EXPECT_TRUE (usb.serial.path.empty ());
  EXPECT_EQ (usb.serial.vid, "16E0");
  EXPECT_EQ (usb.serial.pid, "0001");
  EXPECT_EQ (usb.serial.serial_number, "SN9");
  EXPECT_EQ (usb.serial.settings.baud_rate, 19200u);
  pr::endpoint_t const own_stream = pr::stream_factory (
      [] (tr::executor_type const &) -> tr::stream::byte_stream
        { throw std::runtime_error ("not used"); });
  EXPECT_EQ (own_stream.kind, kind::stream);
  EXPECT_TRUE (static_cast<bool> (own_stream.stream_factory));
  pr::endpoint_t const own_messages = pr::message_factory (
      [] (tr::executor_type const &) -> tr::datagram::message_transport
        { throw std::runtime_error ("not used"); });
  EXPECT_EQ (own_messages.kind, kind::message);
  EXPECT_TRUE (static_cast<bool> (own_messages.message_factory));
#if defined(LUMEX_TRANSPORT_WITH_HID)
  tr::hid::hid_selector_t selector;
  selector.vendor_id = 0x16E0;
  pr::endpoint_t const hid = pr::hid (selector);
  EXPECT_EQ (hid.kind, kind::hid);
  EXPECT_EQ (hid.hid.vendor_id, 0x16E0);
#endif
  // The name of the discovery's candidate is the same type.
  EXPECT_TRUE (
      (std::is_same<pr::discovery_candidate_t, pr::endpoint_t>::value));
}

TEST (LumexClientConnect,
      Connect_WhenTheDeviceAnswers_ThenAnIdentifiedClientComesOnce)
{
  // Falsified by a completion inside the call, a second completion, or a
  // client that was not identified.
  stream_device_t<tower_t> bench;
  std::shared_ptr<connected_t<tower_t>> const out = connect_to_end<tower_t> (
      bench, bench.endpoint (), bench_options<tower_t> (bench));
  ASSERT_FALSE (out->error) << out->error.message ();
  ASSERT_TRUE (static_cast<bool> (out->client));
  pr::identity_result_t const identity = out->client->identity ();
  ASSERT_TRUE (identity.has_value ());
  EXPECT_EQ (identity->model, "Tower-7");
  EXPECT_EQ (identity->serial_number, "345");
  // The wire of the table: its out-of-band bytes opened the exchange.
  std::vector<std::uint8_t> const written = bench.mock->control.written ();
  ASSERT_GE (written.size (), 3u);
  EXPECT_EQ (written[0], 0xAA);
  EXPECT_EQ (written[1], 0x55);
  pr::reply_of<tower_t::STATUS_t> status;
  field::get<0> (status) = 2;
  field::get<1> (status) = 77;
  bench.device->set_reply<tower_t::STATUS_t> (status);
  pr::call_result_t<tower_t::STATUS_t> const read
      = read_status (bench, *out->client);
  ASSERT_TRUE (read.has_value ());
  EXPECT_EQ (field::get<1> (*read), 77);
  bench.run_until ([] () { return false; }, ms (100));
  EXPECT_EQ (out->calls, 1);
}

TEST (LumexClientConnect,
      Identify_WhenTheTableNamesNoReaderOrTheOptionIsOff_ThenNothingIsSent)
{
  // Falsified by an identification sent regardless of the table or of
  // options.identify: the device saw a request.
  {
    stream_device_t<tables::plain_tower_t> bench;
    std::shared_ptr<connected_t<tables::plain_tower_t>> const out
        = connect_to_end<tables::plain_tower_t> (
            bench, bench.endpoint (),
            bench_options<tables::plain_tower_t> (bench));
    ASSERT_FALSE (out->error) << out->error.message ();
    EXPECT_EQ (requests_of (bench.device->statistics ()), 0u);
    EXPECT_FALSE (out->client->identity ().has_value ());
  }
  {
    stream_device_t<tables::unread_tower_t> bench;
    std::shared_ptr<connected_t<tables::unread_tower_t>> const out
        = connect_to_end<tables::unread_tower_t> (
            bench, bench.endpoint (),
            bench_options<tables::unread_tower_t> (bench));
    ASSERT_FALSE (out->error) << out->error.message ();
    EXPECT_EQ (requests_of (bench.device->statistics ()), 0u);
  }
  {
    stream_device_t<tower_t> bench;
    pr::connect_options_t options = bench_options<tower_t> (bench);
    options.identify = false;
    std::shared_ptr<connected_t<tower_t>> const out
        = connect_to_end<tower_t> (bench, bench.endpoint (), options);
    ASSERT_FALSE (out->error) << out->error.message ();
    EXPECT_EQ (requests_of (bench.device->statistics ()), 0u);
    // identify () by hand still works.
    pr::identity_result_t unused;
    std::shared_ptr<identified_t> const hand
        = std::make_shared<identified_t> ();
    out->client->async_identify (
        [hand] (std::error_code error, pr::identity_t identity)
          {
            ++hand->calls;
            hand->error = error;
            hand->identity = identity;
          });
    EXPECT_TRUE (bench.run_until ([&] () { return hand->calls != 0; }));
    EXPECT_EQ (hand->identity.model, "Tower-7");
  }
}

TEST (LumexClientConnect,
      Identify_WhenTheTableHasAHookOnly_ThenConnectReadsThroughIt)
{
  stream_device_t<tables::hook_tower_t> bench;
  std::shared_ptr<connected_t<tables::hook_tower_t>> const out
      = connect_to_end<tables::hook_tower_t> (
          bench, bench.endpoint (),
          bench_options<tables::hook_tower_t> (bench));
  ASSERT_FALSE (out->error) << out->error.message ();
  EXPECT_EQ (out->client->identity ()->model, "Hook-7");
}

TEST (LumexClientConnect,
      OpenFails_WhenTheTransportRefuses_ThenTheErrorIsTheOneOfConnect)
{
  stream_device_t<tower_t> bench;
  bench.mock->control.fail_open (
      std::make_error_code (std::errc::no_such_device));
  std::shared_ptr<connected_t<tower_t>> const out = connect_to_end<tower_t> (
      bench, bench.endpoint (), bench_options<tower_t> (bench));
  EXPECT_EQ (out->error, std::errc::no_such_device);
  EXPECT_FALSE (static_cast<bool> (out->client));
  EXPECT_EQ (requests_of (bench.device->statistics ()), 0u);
}

TEST (LumexClientConnect, OpenHangs_WhenTheDeadlinePasses_ThenItIsATimeout)
{
  // Falsified by no deadline (the connect never ends) or by one that does not
  // use the clock of the options.
  stream_device_t<tower_t> bench;
  bench.mock->control.hold_next_open ();
  pr::connect_options_t options = bench_options<tower_t> (bench);
  options.open_deadline = ms (500);
  std::shared_ptr<connected_t<tower_t>> const out
      = start_connect<tower_t> (bench, bench.endpoint (), options);
  bench.settle ();
  bench.clock.advance (ms (400));
  bench.settle ();
  EXPECT_EQ (out->calls, 0);
  bench.clock.advance (ms (200));
  EXPECT_TRUE (
      bench.run_until ([&] () { return out->calls != 0; }, ms (1000)));
  bench.settle ();
  EXPECT_EQ (out->calls, 1);
  EXPECT_EQ (out->error, transport_errc::timeout);
  EXPECT_FALSE (static_cast<bool> (out->client));
}

TEST (LumexClientConnect,
      DeviceIsSilent_WhenItIsIdentified_ThenConnectEndsWithTheError)
{
  stream_device_t<tower_t> bench;
  bench.device->set_behavior (tr::testing::behavior::silent ());
  std::shared_ptr<connected_t<tower_t>> const out = connect_to_end<tower_t> (
      bench, bench.endpoint (), bench_options<tower_t> (bench));
  EXPECT_TRUE (out->error);
  EXPECT_FALSE (static_cast<bool> (out->client));
  EXPECT_EQ (out->calls, 1);
}

TEST (LumexClientConnect,
      WrongDevice_WhenTheReaderRefuses_ThenConnectEndsWithTheError)
{
  stream_device_t<tower_t> bench;
  bench.device->set_reply<tower_t::WHO_t> (tower_who<tower_t> (0, 1, 1));
  std::shared_ptr<connected_t<tower_t>> const out = connect_to_end<tower_t> (
      bench, bench.endpoint (), bench_options<tower_t> (bench));
  EXPECT_EQ (out->error, protocol_errc::invalid_value);
  EXPECT_FALSE (static_cast<bool> (out->client));
}

TEST (LumexClientConnect,
      FactoryThrows_WhenConnecting_ThenTheErrorComesLaterNotInsideTheCall)
{
  // Falsified by a completion in the call that started the connect.
  stream_device_t<tower_t> bench;
  pr::endpoint_t const endpoint = pr::stream_factory (
      [] (tr::executor_type const &) -> tr::stream::byte_stream
        {
          throw std::system_error (
              std::make_error_code (std::errc::no_such_file_or_directory));
        });
  std::shared_ptr<connected_t<tower_t>> const out = connect_to_end<tower_t> (
      bench, endpoint, bench_options<tower_t> (bench));
  EXPECT_EQ (out->error, std::errc::no_such_file_or_directory);
  EXPECT_FALSE (static_cast<bool> (out->client));
}

TEST (LumexClientConnect,
      EndpointOfAnotherKind_WhenTheWireHasNoLinkForIt_ThenNotSupported)
{
  // A stream endpoint without a factory.
  stream_device_t<tower_t> bench;
  pr::endpoint_t endpoint;
  endpoint.kind = pr::endpoint_t::candidate_kind::stream;
  std::shared_ptr<connected_t<tower_t>> const out = connect_to_end<tower_t> (
      bench, endpoint, bench_options<tower_t> (bench));
  EXPECT_EQ (out->error, protocol_errc::not_supported);
}

TEST (LumexClientConnect,
      NoReconnect_WhenTheDeviceDropsTheConnection_ThenItStaysLost)
{
  // Falsified by a session under the client when reconnect is off (decision
  // 185.3): the stream would be opened again.
  stream_device_t<tower_t> bench;
  std::shared_ptr<connected_t<tower_t>> const out = connect_to_end<tower_t> (
      bench, bench.endpoint (), bench_options<tower_t> (bench));
  ASSERT_FALSE (out->error) << out->error.message ();
  EXPECT_EQ (bench.mock->control.open_count (), 1u);
  bench.mock->control.disconnect ();
  bench.settle ();
  bench.clock.advance (ms (5000));
  bench.settle ();
  EXPECT_EQ (bench.mock->control.open_count (), 1u);
  EXPECT_EQ (out->client->session_statistics ().attempts, 0u);
  pr::call_result_t<tower_t::STATUS_t> const read
      = read_status (bench, *out->client);
  EXPECT_FALSE (read.has_value ());
}

TEST (
    LumexClientConnect,
    Reconnect_WhenOnAndTheConnectionDrops_ThenTheClientStandsOnASessionItKeeps)
{
  // Falsified by a session that dies with the connect call (the keep-alive of
  // the client), by a flag that is ignored, and by counters that stay empty.
  stream_device_t<tower_t> bench;
  pr::connect_options_t options = bench_options<tower_t> (bench);
  options.reconnect = true;
  std::shared_ptr<connected_t<tower_t>> const out
      = connect_to_end<tower_t> (bench, bench.endpoint (), options);
  ASSERT_FALSE (out->error) << out->error.message ();
  bench.clock.advance (ms (200));
  bench.settle ();
  EXPECT_EQ (out->client->session_statistics ().attempts, 1u);
  pr::call_result_t<tower_t::STATUS_t> const before
      = read_status (bench, *out->client);
  EXPECT_TRUE (before.has_value ());
  bench.mock->control.disconnect ();
  bench.settle ();
  EXPECT_TRUE (bench.run_until (
      [&] () { return bench.mock->control.open_count () >= 2; }));
  bench.clock.advance (ms (500));
  bench.settle ();
  EXPECT_GE (out->client->session_statistics ().reconnects, 1u);
  pr::call_result_t<tower_t::STATUS_t> const after
      = read_status (bench, *out->client);
  EXPECT_TRUE (after.has_value ())
      << (after.has_value () ? "" : after.error ().message ());
}

TEST (LumexClientConnect,
      Reconnect_WhenTheFirstOpenFails_ThenConnectGivesUpAndTheSessionStops)
{
  // Falsified by a connect that waits for ever (the session retries), and by
  // a session left running after the failure (attempts keep coming).
  stream_device_t<tower_t> bench;
  bench.mock->control.fail_opens_for (
      ms (1000000), std::make_error_code (std::errc::connection_refused));
  // Every attempt of the session asks the factory for a stream.
  std::shared_ptr<std::atomic<int>> const attempts
      = std::make_shared<std::atomic<int>> (0);
  std::shared_ptr<tr::stream::stream_impl> const held = bench.impl;
  pr::endpoint_t const where = pr::stream_factory (
      [held, attempts] (tr::executor_type const &)
        {
          ++*attempts;
          return tr::stream::byte_stream (held);
        });
  pr::connect_options_t options = bench_options<tower_t> (bench);
  options.reconnect = true;
  options.open_deadline = ms (700);
  std::shared_ptr<connected_t<tower_t>> const out
      = connect_to_end<tower_t> (bench, where, options);
  EXPECT_TRUE (out->error);
  EXPECT_FALSE (static_cast<bool> (out->client));
  // The session did retry while the connect waited ...
  int const seen = attempts->load ();
  EXPECT_GE (seen, 2);
  // ... and stopped with it.
  bench.clock.advance (ms (20000));
  bench.settle ();
  EXPECT_EQ (attempts->load (), seen);
}

TEST (LumexClientConnect,
      UseFuture_WhenConnected_ThenTheFutureHoldsTheMoveOnlyClient)
{
  stream_device_t<tower_t> bench;
  std::future<pr::client<tower_t>> future = pr::async_connect<tower_t> (
      bench.context.get_executor (), bench.endpoint (),
      bench_options<tower_t> (bench), asio::use_future);
  EXPECT_TRUE (bench.run_until (
      [&] ()
        {
          return future.wait_for (std::chrono::seconds (0))
                 == std::future_status::ready;
        }));
  pr::client<tower_t> client = future.get ();
  EXPECT_EQ (client.identity ()->model, "Tower-7");
}

TEST (LumexClientConnect, UseFuture_WhenTheOpenFails_ThenGetThrowsTheCode)
{
  stream_device_t<tower_t> bench;
  bench.mock->control.fail_open (
      std::make_error_code (std::errc::no_such_device));
  std::future<pr::client<tower_t>> future = pr::async_connect<tower_t> (
      bench.context.get_executor (), bench.endpoint (),
      bench_options<tower_t> (bench), asio::use_future);
  EXPECT_TRUE (bench.run_until (
      [&] ()
        {
          return future.wait_for (std::chrono::seconds (0))
                 == std::future_status::ready;
        }));
  try
    {
      future.get ();
      FAIL () << "a failed connect gave a client";
    }
  catch (std::system_error const &failure)
    {
      EXPECT_EQ (failure.code (), std::errc::no_such_device);
    }
}

TEST (LumexClientConnect, Deferred_WhenStartedLater_ThenItConnectsOnce)
{
  stream_device_t<tower_t> bench;
  auto operation = pr::async_connect<tower_t> (
      bench.context.get_executor (), bench.endpoint (),
      bench_options<tower_t> (bench), asio::deferred);
  bench.settle ();
  EXPECT_EQ (bench.mock->control.open_count (), 0u);
  int calls = 0;
  std::error_code error;
  std::unique_ptr<pr::client<tower_t>> client;
  std::move (operation) (
      [&] (std::error_code ended, pr::client<tower_t> made)
        {
          ++calls;
          error = ended;
          if (!ended)
            client.reset (new pr::client<tower_t> (std::move (made)));
        });
  EXPECT_TRUE (bench.run_until ([&] () { return calls != 0; }));
  bench.settle ();
  EXPECT_EQ (calls, 1);
  EXPECT_FALSE (error) << error.message ();
  ASSERT_TRUE (static_cast<bool> (client));
}

#if defined(LUMEX_TRANSPORT_WITH_SPAWN)
TEST (LumexClientConnect,
      YieldContext_WhenConnected_ThenTheCoroutineGetsTheClient)
{
  stream_device_t<tower_t> bench;
  int calls = 0;
  std::string model;
  asio::spawn (
      bench.context.get_executor (),
      [&] (asio::yield_context yield)
        {
          std::error_code error;
          pr::client<tower_t> client = pr::async_connect<tower_t> (
              bench.context.get_executor (), bench.endpoint (),
              bench_options<tower_t> (bench), yield[error]);
          if (!error)
            model = client.identity ()->model;
          ++calls;
        },
      [] (std::exception_ptr failure)
        {
          if (failure)
            std::rethrow_exception (failure);
        });
  EXPECT_TRUE (bench.run_until ([&] () { return calls != 0; }));
  bench.settle ();
  EXPECT_EQ (model, "Tower-7");
}
#endif

TEST (LumexClientConnect,
      Handler_WhenItHasAnExecutor_ThenTheCompletionRunsThere)
{
  // Falsified by a completion called on the strand of the connect instead of
  // being handed to the executor the handler is associated with.
  stream_device_t<tower_t> bench;
  asio::io_context elsewhere;
  int calls = 0;
  std::error_code error;
  pr::async_connect<tower_t> (
      bench.context.get_executor (), bench.endpoint (),
      bench_options<tower_t> (bench),
      asio::bind_executor (elsewhere.get_executor (),
                           [&] (std::error_code ended, pr::client<tower_t>)
                             {
                               ++calls;
                               error = ended;
                             }));
  // The device answers and the connect ends; the handler waits on its own
  // context, which nobody runs yet.
  EXPECT_TRUE (bench.run_until (
      [&] () { return bench.device->statistics ().requests != 0; }));
  bench.settle ();
  bench.clock.advance (ms (100));
  bench.settle ();
  EXPECT_EQ (calls, 0);
  elsewhere.run_for (ms (1000));
  EXPECT_EQ (calls, 1);
  EXPECT_FALSE (error) << error.message ();
}

TEST (LumexClientConnect,
      Cancel_WhenTheOpenIsPending_ThenItEndsOnceWithCancelled)
{
  stream_device_t<tower_t> bench;
  bench.mock->control.hold_next_open ();
  asio::cancellation_signal signal;
  int calls = 0;
  std::error_code error;
  pr::async_connect<tower_t> (
      bench.context.get_executor (), bench.endpoint (),
      bench_options<tower_t> (bench),
      asio::bind_cancellation_slot (
          signal.slot (),
          [&] (std::error_code ended, pr::client<tower_t>)
            {
              ++calls;
              error = ended;
            }));
  bench.settle ();
  EXPECT_EQ (calls, 0);
  signal.emit (asio::cancellation_type::terminal);
  EXPECT_TRUE (bench.run_until ([&] () { return calls != 0; }));
  bench.settle ();
  bench.clock.advance (ms (10000));
  bench.settle ();
  EXPECT_EQ (calls, 1);
  EXPECT_EQ (error, std::errc::operation_canceled);
}

TEST (LumexClientConnect,
      Cancel_WhenTheIdentificationIsPending_ThenItEndsOnceWithCancelled)
{
  stream_device_t<tower_t> bench;
  bench.device->set_behavior (tr::testing::behavior::silent ());
  asio::cancellation_signal signal;
  int calls = 0;
  std::error_code error;
  pr::async_connect<tower_t> (
      bench.context.get_executor (), bench.endpoint (),
      bench_options<tower_t> (bench),
      asio::bind_cancellation_slot (
          signal.slot (),
          [&] (std::error_code ended, pr::client<tower_t>)
            {
              ++calls;
              error = ended;
            }));
  // The open is over and the request is out.
  EXPECT_TRUE (bench.run_until (
      [&] () { return bench.device->statistics ().requests != 0; }));
  EXPECT_EQ (calls, 0);
  signal.emit (asio::cancellation_type::terminal);
  EXPECT_TRUE (bench.run_until ([&] () { return calls != 0; }));
  bench.settle ();
  bench.clock.advance (ms (10000));
  bench.settle ();
  EXPECT_EQ (calls, 1);
  EXPECT_EQ (error, std::errc::operation_canceled);
}

TEST (LumexClientConnect,
      Datagrams_WhenTheEndpointIsAMessageFactory_ThenTheReportIdIsTheWires)
{
  // The path of HID and UDP: a message transport, framed with the codec of
  // the table, every report with the report ID of its wire.
  datagram_device_t<tower_t> bench;
  std::shared_ptr<connected_t<tower_t>> const out = connect_to_end<tower_t> (
      bench, bench.endpoint (), bench_options<tower_t> (bench));
  ASSERT_FALSE (out->error) << out->error.message ();
  EXPECT_EQ (out->client->identity ()->model, "Tower-7");
  std::vector<tr::datagram::message_t> const sent
      = bench.mock->control.sent ();
  // The first message is the out-of-band sequence of the wire, as it is; the
  // requests that follow are reports of the wire.
  ASSERT_GE (sent.size (), 2u);
  EXPECT_EQ (sent[0].payload, (std::vector<std::uint8_t>{ 0xAA, 0x55 }));
  for (std::size_t i = 1; i < sent.size (); ++i)
    EXPECT_EQ (sent[i].report_id, 3);
}

TEST (LumexClientConnect,
      MovedFrom_WhenTheClientMovedOn_ThenItAnswersCancelledAndDoesNotCrash)
{
  // Falsified by a member that dereferences the empty state (every one is
  // called), and by a moved-to client that does not work.
  stream_device_t<tower_t> bench;
  std::shared_ptr<connected_t<tower_t>> const out = connect_to_end<tower_t> (
      bench, bench.endpoint (), bench_options<tower_t> (bench));
  ASSERT_FALSE (out->error) << out->error.message ();
  pr::client<tower_t> first (std::move (*out->client));
  pr::client<tower_t> &moved_from = *out->client;
  // Rows: sync and async; the async handler runs elsewhere, never inside the
  // call.
  pr::call_result_t<tower_t::STATUS_t> const sync = moved_from.STATUS ();
  ASSERT_FALSE (sync.has_value ());
  EXPECT_EQ (sync.error (), transport_errc::cancelled);
  detached_t const async_row = run_detached (
      [&] (std::function<void (std::error_code)> report)
        {
          moved_from.STATUS (
              [report] (std::error_code ended, pr::reply_of<tower_t::STATUS_t>)
                { report (ended); });
        });
  EXPECT_EQ (async_row.error, transport_errc::cancelled);
  EXPECT_TRUE (async_row.elsewhere);
  pr::call_result_t<tower_t::SET_LIGHT_t> const set = moved_from.SET_LIGHT (1);
  ASSERT_FALSE (set.has_value ());
  EXPECT_EQ (set.error (), transport_errc::cancelled);
  // identify () and the identity: not supported.
  pr::identity_result_t const identified = moved_from.identify ();
  ASSERT_FALSE (identified.has_value ());
  EXPECT_EQ (identified.error (), protocol_errc::not_supported);
  detached_t const async_identify = run_detached (
      [&] (std::function<void (std::error_code)> report)
        {
          moved_from.async_identify (
              [report] (std::error_code ended, pr::identity_t)
                { report (ended); });
        });
  EXPECT_EQ (async_identify.error, protocol_errc::not_supported);
  EXPECT_TRUE (async_identify.elsewhere);
  ASSERT_FALSE (moved_from.identity ().has_value ());
  EXPECT_EQ (moved_from.identity ().error (), protocol_errc::not_supported);
  // The rest of the members.
  moved_from.cancel ();
  moved_from.close ();
  moved_from.set_session (moved_from.session ());
  EXPECT_EQ (moved_from.session_statistics ().attempts, 0u);
  EXPECT_EQ (moved_from.statistics ().requests, 0u);
  EXPECT_FALSE (moved_from.unsubscribe (pr::subscription_t ()));
  EXPECT_EQ (moved_from
                 .template on<tower_t::STATUS_t> (
                     [] (pr::reply_of<tower_t::STATUS_t> const &) {})
                 .id,
             0u);
  moved_from.on_unknown ([] (pr::reply_frame_t const &) {});
  moved_from.on_reconnect (
      [] (std::error_code const &, pr::identity_t const &) {});
  moved_from.on_reconnect (nullptr);
  detached_t const streams = run_detached (
      [&] (std::function<void (std::error_code)> report)
        {
          moved_from.async_enable_streams (
              [report] (std::error_code ended, std::size_t)
                { report (ended); });
        });
  EXPECT_EQ (streams.error, transport_errc::cancelled);
  EXPECT_TRUE (streams.elsewhere);
  pr::call_result_t<tower_t::STATUS_t> const layer
      = moved_from.template as<tower_t> ().STATUS ();
  ASSERT_FALSE (layer.has_value ());
  EXPECT_EQ (layer.error (), transport_errc::cancelled);
  // The client it moved to works, and a move assignment moves again.
  pr::call_result_t<tower_t::STATUS_t> const read = read_status (bench, first);
  EXPECT_TRUE (read.has_value ());
  pr::client<tower_t> second (std::move (first));
  moved_from = std::move (second);
  EXPECT_TRUE (read_status (bench, moved_from).has_value ());
  EXPECT_FALSE (first.STATUS ().has_value ());
}

TEST (LumexClientConnect, MovedFrom_WhenDestroyed_ThenTheDeviceLinkIsClosed)
{
  // The client that took the dialogue closes it when it dies; the one moved
  // from has nothing to close.
  stream_device_t<tower_t> bench;
  std::shared_ptr<connected_t<tower_t>> const out = connect_to_end<tower_t> (
      bench, bench.endpoint (), bench_options<tower_t> (bench));
  ASSERT_FALSE (out->error) << out->error.message ();
  {
    pr::client<tower_t> taken (std::move (*out->client));
    bench.settle ();
    EXPECT_TRUE (bench.mock->stream.is_open ());
  }
  bench.settle ();
  EXPECT_FALSE (bench.mock->stream.is_open ());
}

TEST (LumexClientConnect,
      Expected_WhenTheClientIsTheValue_ThenItMovesThroughIt)
{
  using result = ::lumex::core::expected::result::expected<pr::client<tower_t>,
                                                           std::error_code>;
  EXPECT_TRUE (
      (std::is_nothrow_move_constructible<pr::client<tower_t>>::value));
  EXPECT_TRUE ((std::is_nothrow_move_assignable<pr::client<tower_t>>::value));
  EXPECT_FALSE ((std::is_copy_constructible<pr::client<tower_t>>::value));
  stream_device_t<tower_t> bench;
  std::shared_ptr<connected_t<tower_t>> const out = connect_to_end<tower_t> (
      bench, bench.endpoint (), bench_options<tower_t> (bench));
  ASSERT_FALSE (out->error) << out->error.message ();
  result made (std::move (*out->client));
  ASSERT_TRUE (made.has_value ());
  EXPECT_TRUE (read_status (bench, *made).has_value ());
}

/// The synchronous forms: a runner on another thread, the real clock.
struct runner_device_t
{
  runner_device_t () : guard (asio::make_work_guard (context))
  {
    tr::testing::mock_stream mock
        = tr::testing::make_mock_stream (context.get_executor ());
    control.reset (new tr::testing::mock_stream_control (mock.control));
    impl = mock.stream.impl ();
    device.reset (
        new tr::testing::device_simulator<tower_t> (mock.control, clock));
    device->set_reply<tower_t::WHO_t> (tower_who<tower_t> (7, 12, 345));
    runner = std::thread ([this] () { context.run (); });
  }

  ~runner_device_t ()
  {
    guard.reset ();
    context.stop ();
    runner.join ();
    device.reset ();
    impl.reset ();
  }

  pr::endpoint_t
  endpoint ()
  {
    std::shared_ptr<tr::stream::stream_impl> const held = impl;
    return pr::stream_factory ([held] (tr::executor_type const &)
                                 { return tr::stream::byte_stream (held); });
  }

  asio::io_context context;
  asio::executor_work_guard<asio::io_context::executor_type> guard;
  tr::testing::virtual_clock clock;
  std::unique_ptr<tr::testing::mock_stream_control> control;
  std::shared_ptr<tr::stream::stream_impl> impl;
  std::unique_ptr<tr::testing::device_simulator<tower_t>> device;
  std::thread runner;
};

TEST (LumexClientConnect,
      SyncConnect_WhenTheDeviceAnswers_ThenTheExpectedHoldsTheClient)
{
  runner_device_t bench;
  ::lumex::core::expected::result::expected<pr::client<tower_t>,
                                            std::error_code>
      made = pr::connect<tower_t> (bench.context.get_executor (),
                                   bench.endpoint ());
  ASSERT_TRUE (made.has_value ()) << made.error ().message ();
  EXPECT_EQ (made->identity ()->model, "Tower-7");
  pr::call_result_t<tower_t::STATUS_t> const status = made->STATUS ();
  EXPECT_TRUE (status.has_value ());
}

TEST (LumexClientConnect,
      SyncConnect_WhenTheOpenFails_ThenTheExpectedHoldsTheError)
{
  runner_device_t bench;
  bench.control->fail_open (std::make_error_code (std::errc::no_such_device));
  auto made = pr::connect<tower_t> (bench.context.get_executor (),
                                    bench.endpoint ());
  ASSERT_FALSE (made.has_value ());
  EXPECT_EQ (made.error (), std::errc::no_such_device);
}

TEST (LumexClientConnect, SyncConnect_WhenTheOpenHangs_ThenTheDeadlineEndsIt)
{
  runner_device_t bench;
  bench.control->hold_next_open ();
  pr::connect_options_t options = pr::connect_options_for<tower_t> ();
  options.open_deadline = ms (150);
  auto made = pr::connect<tower_t> (bench.context.get_executor (),
                                    bench.endpoint (), options);
  ASSERT_FALSE (made.has_value ());
  EXPECT_EQ (made.error (), transport_errc::timeout);
}

TEST (LumexClientConnect,
      SyncConnect_WhenCalledOnTheThreadOfTheExecutor_ThenWouldDeadlock)
{
  runner_device_t bench;
  std::promise<std::error_code> done;
  asio::post (bench.context,
              [&] ()
                {
                  auto made = pr::connect<tower_t> (
                      bench.context.get_executor (), bench.endpoint ());
                  done.set_value (made.has_value () ? std::error_code ()
                                                    : made.error ());
                });
  EXPECT_EQ (done.get_future ().get (), transport_errc::would_deadlock);
}

TEST (LumexClientConnect, SyncConnect_WhenGivenARunner_ThenItRunsOnIt)
{
  tr::stream::io_runner runner (1);
  tr::testing::virtual_clock clock;
  tr::testing::mock_stream mock
      = tr::testing::make_mock_stream (runner.get_executor ());
  std::shared_ptr<tr::stream::stream_impl> const impl = mock.stream.impl ();
  tr::testing::device_simulator<tower_t> device (mock.control, clock);
  device.set_reply<tower_t::WHO_t> (tower_who<tower_t> (9, 1, 2));
  pr::endpoint_t const endpoint
      = pr::stream_factory ([impl] (tr::executor_type const &)
                              { return tr::stream::byte_stream (impl); });
  auto made = pr::connect<tower_t> (runner, endpoint);
  ASSERT_TRUE (made.has_value ()) << made.error ().message ();
  EXPECT_EQ (made->identity ()->model, "Tower-9");
}

TEST (LumexClientConnect,
      Endpoint_WhenMadeForTcpOrUdp_ThenTheOptionsAgreeWithTheAddress)
{
  // One address: the options carry the host and the port of `network`.
  tr::net::tcp_options_t other;
  other.host = "somewhere.else";
  other.port = 9;
  pr::endpoint_t const tcp = pr::tcp ("10.0.0.5", 5000, other);
  EXPECT_EQ (tcp.tcp.host, "10.0.0.5");
  EXPECT_EQ (tcp.tcp.port, 5000);
  tr::net::udp_options_t udp_other;
  udp_other.host = "somewhere.else";
  udp_other.port = 9;
  pr::endpoint_t const udp = pr::udp ("10.0.0.6", 5001, udp_other);
  EXPECT_EQ (udp.udp.host, "10.0.0.6");
  EXPECT_EQ (udp.udp.port, 5001);
}

#if defined(__linux__)
/// An option of the socket of this process whose local port is `port`
/// (-1: no such socket).
int
option_of_local_port (std::uint16_t port, int level, int name)
{
  for (int fd = 3; fd < 4096; ++fd)
    {
      sockaddr_in local;
      socklen_t size = sizeof (local);
      if (::getsockname (fd, reinterpret_cast<sockaddr *> (&local), &size) != 0
          || local.sin_family != AF_INET || ntohs (local.sin_port) != port)
        continue;
      int value = -1;
      socklen_t length = sizeof (value);
      if (::getsockopt (fd, level, name, &value, &length) == 0)
        return value;
    }
  return -1;
}
#endif

TEST (LumexClientConnect, Tcp_WhenTheEndpointHasOptions_ThenTheSocketHasThem)
{
  // Falsified by options of tcp () that never reach the stream: the socket
  // would have Nagle off and no keep-alive, the defaults.
#if defined(__linux__)
  asio::io_context peer_context;
  asio::ip::tcp::acceptor acceptor (
      peer_context,
      asio::ip::tcp::endpoint (asio::ip::address_v4::loopback (), 0));
  std::promise<std::uint16_t> peer_port;
  std::thread server (
      [&]
        {
          asio::ip::tcp::socket accepted (peer_context);
          std::error_code error;
          acceptor.accept (accepted, error);
          peer_port.set_value (error ? std::uint16_t (0)
                                     : accepted.remote_endpoint ().port ());
          // The client is alive until the test ends; the peer waits for it.
          std::uint8_t byte;
          accepted.read_some (asio::buffer (&byte, 1), error);
        });
  tr::net::tcp_options_t tcp_options;
  tcp_options.no_delay = false;
  tcp_options.keep_alive = true;
  pr::connect_options_t options
      = pr::connect_options_for<tables::codec_tower_t> ();
  options.identify = false;
  tr::stream::io_runner runner (1);
  auto made = pr::connect<tables::codec_tower_t> (
      runner,
      pr::tcp ("127.0.0.1", acceptor.local_endpoint ().port (), tcp_options),
      options);
  ASSERT_TRUE (made.has_value ()) << made.error ().message ();
  std::uint16_t const local = peer_port.get_future ().get ();
  ASSERT_NE (local, 0);
  EXPECT_EQ (option_of_local_port (local, IPPROTO_TCP, TCP_NODELAY), 0);
  EXPECT_EQ (option_of_local_port (local, SOL_SOCKET, SO_KEEPALIVE), 1);
  made->close ();
  server.join ();
#else
  GTEST_SKIP () << "the socket options are read through POSIX";
#endif
}

TEST (LumexClientConnect,
      OutOfBandPause_WhenSet_ThenTheIdentificationWaitsForIt)
{
  // Falsified by a pause that is ignored: the request would go out at once.
  stream_device_t<tower_t> bench;
  pr::connect_options_t options = bench_options<tower_t> (bench);
  options.out_of_band_pause = ms (300);
  std::shared_ptr<connected_t<tower_t>> const out
      = start_connect<tower_t> (bench, bench.endpoint (), options);
  bench.settle ();
  EXPECT_EQ (bench.mock->control.written (),
             (std::vector<std::uint8_t>{ 0xAA, 0x55 }));
  EXPECT_EQ (bench.device->statistics ().requests, 0u);
  bench.clock.advance (ms (200));
  bench.settle ();
  EXPECT_EQ (bench.device->statistics ().requests, 0u);
  EXPECT_EQ (out->calls, 0);
  EXPECT_TRUE (bench.run_until ([&] () { return out->calls != 0; }));
  bench.settle ();
  EXPECT_FALSE (out->error) << out->error.message ();
  EXPECT_EQ (bench.device->statistics ().requests, 1u);
}

TEST (LumexClientConnect, OpenDeadline_WhenZero_ThenThereIsNoLimit)
{
  // 0 means no limit (documented): an open that hangs an hour is still
  // pending, and only a cancellation ends it.
  stream_device_t<tower_t> bench;
  bench.mock->control.hold_next_open ();
  pr::connect_options_t options = bench_options<tower_t> (bench);
  options.open_deadline = ms (0);
  asio::cancellation_signal signal;
  int calls = 0;
  std::error_code error;
  pr::async_connect<tower_t> (
      bench.context.get_executor (), bench.endpoint (), options,
      asio::bind_cancellation_slot (
          signal.slot (),
          [&] (std::error_code ended, pr::client<tower_t>)
            {
              ++calls;
              error = ended;
            }));
  bench.settle ();
  bench.clock.advance (ms (3600000));
  bench.settle ();
  EXPECT_EQ (calls, 0);
  signal.emit (asio::cancellation_type::terminal);
  EXPECT_TRUE (bench.run_until ([&] () { return calls != 0; }));
  EXPECT_EQ (error, transport_errc::cancelled);
}

/// The cancellation types a connect ends on.
class LumexClientConnectCancelTypes : public ::testing::TestWithParam<int>
{
protected:
  static asio::cancellation_type_t
  type_of (int index)
  {
    asio::cancellation_type_t const types[]
        = { asio::cancellation_type::terminal,
            asio::cancellation_type::partial, asio::cancellation_type::total };
    return types[index];
  }
};

TEST_P (LumexClientConnectCancelTypes,
        Cancel_WhenInTheOutOfBandPause_ThenCancelledOnce)
{
  stream_device_t<tower_t> bench;
  pr::connect_options_t options = bench_options<tower_t> (bench);
  options.out_of_band_pause = ms (500);
  asio::cancellation_signal signal;
  int calls = 0;
  std::error_code error;
  pr::async_connect<tower_t> (
      bench.context.get_executor (), bench.endpoint (), options,
      asio::bind_cancellation_slot (
          signal.slot (),
          [&] (std::error_code ended, pr::client<tower_t>)
            {
              ++calls;
              error = ended;
            }));
  bench.settle ();
  EXPECT_EQ (bench.mock->control.written (),
             (std::vector<std::uint8_t>{ 0xAA, 0x55 }));
  EXPECT_EQ (calls, 0);
  signal.emit (type_of (GetParam ()));
  bench.settle ();
  EXPECT_EQ (calls, 1);
  EXPECT_EQ (error, transport_errc::cancelled);
  EXPECT_FALSE (bench.mock->stream.is_open ());
  bench.clock.advance (ms (10000));
  bench.settle ();
  EXPECT_EQ (calls, 1);
  EXPECT_EQ (bench.device->statistics ().requests, 0u);
  // A late signal does nothing.
  signal.emit (asio::cancellation_type::terminal);
  bench.settle ();
  EXPECT_EQ (calls, 1);
}

TEST_P (LumexClientConnectCancelTypes,
        Cancel_WhenIdentifying_ThenCancelledOnceAndClosed)
{
  stream_device_t<tower_t> bench;
  bench.device->set_behavior (tr::testing::behavior::silent ());
  asio::cancellation_signal signal;
  int calls = 0;
  std::error_code error;
  pr::async_connect<tower_t> (
      bench.context.get_executor (), bench.endpoint (),
      bench_options<tower_t> (bench),
      asio::bind_cancellation_slot (
          signal.slot (),
          [&] (std::error_code ended, pr::client<tower_t>)
            {
              ++calls;
              error = ended;
            }));
  EXPECT_TRUE (bench.run_until (
      [&] () { return bench.device->statistics ().requests != 0; }));
  signal.emit (type_of (GetParam ()));
  bench.settle ();
  EXPECT_EQ (calls, 1);
  EXPECT_EQ (error, transport_errc::cancelled);
  EXPECT_FALSE (bench.mock->stream.is_open ());
  std::uint64_t const requests = bench.device->statistics ().requests;
  bench.clock.advance (ms (10000));
  bench.settle ();
  EXPECT_EQ (calls, 1);
  EXPECT_EQ (bench.device->statistics ().requests, requests);
}

TEST_P (LumexClientConnectCancelTypes,
        Cancel_WhenTheOpenIsPending_ThenCancelledOnce)
{
  stream_device_t<tower_t> bench;
  bench.mock->control.hold_next_open ();
  asio::cancellation_signal signal;
  int calls = 0;
  std::error_code error;
  pr::async_connect<tower_t> (
      bench.context.get_executor (), bench.endpoint (),
      bench_options<tower_t> (bench),
      asio::bind_cancellation_slot (
          signal.slot (),
          [&] (std::error_code ended, pr::client<tower_t>)
            {
              ++calls;
              error = ended;
            }));
  bench.settle ();
  signal.emit (type_of (GetParam ()));
  EXPECT_TRUE (bench.run_until ([&] () { return calls != 0; }));
  bench.settle ();
  EXPECT_EQ (calls, 1);
  EXPECT_EQ (error, transport_errc::cancelled);
}

INSTANTIATE_TEST_SUITE_P (Types, LumexClientConnectCancelTypes,
                          ::testing::Values (0, 1, 2));

TEST (LumexClientConnect,
      Cancel_WhenItRacesTheCompletionOfTheOpen_ThenItIsCancelled)
{
  // The open has completed (its handler waits on the strand) when the signal
  // comes: the connect ends cancelled, not with the client.
  // No out-of-band sequence: the open ends the open stage.
  stream_device_t<tables::codec_tower_t> bench;
  pr::connect_options_t options = bench_options<tables::codec_tower_t> (bench);
  options.identify = false;
  asio::cancellation_signal signal;
  int calls = 0;
  std::error_code error;
  pr::async_connect<tables::codec_tower_t> (
      bench.context.get_executor (), bench.endpoint (), options,
      asio::bind_cancellation_slot (
          signal.slot (),
          [&] (std::error_code ended, pr::client<tables::codec_tower_t>)
            {
              ++calls;
              error = ended;
            }));
  for (int step = 0; step < 100 && !bench.mock->stream.is_open (); ++step)
    bench.context.poll_one ();
  ASSERT_TRUE (bench.mock->stream.is_open ());
  signal.emit (asio::cancellation_type::terminal);
  EXPECT_TRUE (bench.run_until ([&] () { return calls != 0; }));
  bench.settle ();
  EXPECT_EQ (calls, 1);
  EXPECT_EQ (error, transport_errc::cancelled);
}

TEST (LumexClientConnect,
      Cancel_WhenItRacesTheCompletionOfTheIdentification_ThenItIsCancelled)
{
  // The reader of the table emits the signal while it reads a good reply: the
  // identification ends right behind the cancel, which wins.
  stream_device_t<tables::cancelling_tower_t> bench;
  pr::connect_options_t options
      = bench_options<tables::cancelling_tower_t> (bench);
  asio::cancellation_signal signal;
  tables::cancelling_identity_t::signal () = &signal;
  int calls = 0;
  std::error_code error;
  pr::async_connect<tables::cancelling_tower_t> (
      bench.context.get_executor (), bench.endpoint (), options,
      asio::bind_cancellation_slot (
          signal.slot (),
          [&] (std::error_code ended, pr::client<tables::cancelling_tower_t>)
            {
              ++calls;
              error = ended;
            }));
  EXPECT_TRUE (bench.run_until ([&] () { return calls != 0; }));
  bench.settle ();
  tables::cancelling_identity_t::signal () = nullptr;
  EXPECT_EQ (calls, 1);
  EXPECT_EQ (error, transport_errc::cancelled);
  EXPECT_GE (bench.device->statistics ().requests, 1u);
}

TEST (LumexClientConnect, Transport_WhenTheOpenTimesOut_ThenItIsReleased)
{
  // Falsified by a failed connect that keeps the stream it made: the held
  // open would hold the stream (and the connect) for ever.
  stream_device_t<tower_t> bench;
  bench.mock->control.hold_next_open ();
  pr::endpoint_t const where = bench.endpoint ();
  long const baseline = bench.impl.use_count ();
  pr::connect_options_t options = bench_options<tower_t> (bench);
  options.open_deadline = ms (500);
  std::shared_ptr<connected_t<tower_t>> const out
      = connect_to_end<tower_t> (bench, where, options);
  EXPECT_EQ (out->error, transport_errc::timeout);
  bench.settle ();
  EXPECT_EQ (bench.impl.use_count (), baseline);
  EXPECT_FALSE (bench.mock->stream.is_open ());
}

TEST (LumexClientConnect, Transport_WhenTheOpenIsCancelled_ThenItIsReleased)
{
  stream_device_t<tower_t> bench;
  bench.mock->control.hold_next_open ();
  pr::endpoint_t const where = bench.endpoint ();
  long const baseline = bench.impl.use_count ();
  asio::cancellation_signal signal;
  int calls = 0;
  pr::async_connect<tower_t> (
      bench.context.get_executor (), where, bench_options<tower_t> (bench),
      asio::bind_cancellation_slot (signal.slot (),
                                    [&] (std::error_code, pr::client<tower_t>)
                                      { ++calls; }));
  bench.settle ();
  signal.emit (asio::cancellation_type::terminal);
  EXPECT_TRUE (bench.run_until ([&] () { return calls != 0; }));
  bench.settle ();
  EXPECT_EQ (bench.impl.use_count (), baseline);
}

TEST (LumexClientConnect, Transport_WhenTheOpenFails_ThenItIsReleased)
{
  stream_device_t<tower_t> bench;
  bench.mock->control.fail_open (
      std::make_error_code (std::errc::no_such_device));
  pr::endpoint_t const where = bench.endpoint ();
  long const baseline = bench.impl.use_count ();
  std::shared_ptr<connected_t<tower_t>> const out
      = connect_to_end<tower_t> (bench, where, bench_options<tower_t> (bench));
  EXPECT_EQ (out->error, std::errc::no_such_device);
  bench.settle ();
  EXPECT_EQ (bench.impl.use_count (), baseline);
}

TEST (LumexClientConnect,
      MoveAssign_WhenACallIsInFlight_ThenItEndsCancelledAndTheOldLinkCloses)
{
  // Falsified by an assignment that keeps the old dialogue (the call would
  // stay pending and the link open).
  stream_device_t<tower_t> one;
  stream_device_t<tower_t> two;
  std::shared_ptr<connected_t<tower_t>> const a = connect_to_end<tower_t> (
      one, one.endpoint (), bench_options<tower_t> (one));
  std::shared_ptr<connected_t<tower_t>> const b = connect_to_end<tower_t> (
      two, two.endpoint (), bench_options<tower_t> (two));
  ASSERT_TRUE (a->client && b->client);
  one.device->set_behavior (tr::testing::behavior::silent ());
  int calls = 0;
  std::error_code error;
  a->client->STATUS (
      [&] (std::error_code ended, pr::reply_of<tower_t::STATUS_t>)
        {
          ++calls;
          error = ended;
        });
  one.settle ();
  EXPECT_EQ (calls, 0);
  *a->client = std::move (*b->client);
  one.settle ();
  EXPECT_EQ (calls, 1);
  EXPECT_EQ (error, transport_errc::cancelled);
  EXPECT_FALSE (one.mock->stream.is_open ());
  one.clock.advance (ms (5000));
  one.settle ();
  EXPECT_EQ (calls, 1);
  // a now speaks to the second device; b is empty.
  EXPECT_EQ (a->client->identity ()->model, "Tower-7");
  EXPECT_TRUE (two.mock->stream.is_open ());
  EXPECT_FALSE (b->client->identity ().has_value ());
  // Self move assignment is defined.
  pr::client<tower_t> &self = *a->client;
  *a->client = std::move (self);
  two.settle ();
}

TEST (LumexClientConnect, Empty_WhenDefaultConstructed_ThenEveryMemberAnswers)
{
  // Falsified by a member that reaches for the dialogue of an empty client,
  // get_executor () among them (the system executor).
  pr::client<tower_t> empty;
  EXPECT_EQ (empty.STATUS ().error (), transport_errc::cancelled);
  EXPECT_EQ (empty.identify ().error (), protocol_errc::not_supported);
  EXPECT_EQ (empty.session_statistics ().attempts, 0u);
  EXPECT_TRUE (empty.get_executor ()
               == tr::executor_type (asio::system_executor ()));
  pr::client<tower_t> other (std::move (empty));
  empty = std::move (other);
  empty.close ();
}

TEST (LumexClientConnect,
      SyncConnect_WhenTheRunnerStops_ThenItReturnsCancelled)
{
  // Falsified by a wait that looks for nothing but the completion: it would
  // wait for ever on a context that stopped under a held open.
  tr::stream::io_runner *runner = new tr::stream::io_runner (1);
  std::shared_ptr<std::promise<std::error_code>> const done
      = std::make_shared<std::promise<std::error_code>> ();
  std::future<std::error_code> ended = done->get_future ();
  std::thread caller;
  bool returned = false;
  {
    tr::testing::mock_stream mock
        = tr::testing::make_mock_stream (runner->get_executor ());
    mock.control.hold_next_open ();
    pr::connect_options_t options = pr::connect_options_for<tower_t> ();
    options.open_deadline = ms (20000);
    std::shared_ptr<tr::stream::stream_impl> impl = mock.stream.impl ();
    caller = std::thread (
        [runner, impl, options, done] ()
          {
            auto made = pr::connect<tower_t> (
                *runner,
                pr::stream_factory (
                    [impl] (tr::executor_type const &)
                      { return tr::stream::byte_stream (impl); }),
                options);
            done->set_value (made.has_value () ? std::error_code ()
                                               : made.error ());
          });
    impl.reset ();
    std::this_thread::sleep_for (ms (200));
    runner->stop ();
    returned = ended.wait_for (std::chrono::seconds (5))
               == std::future_status::ready;
    EXPECT_TRUE (returned)
        << "connect still waits 5 s after the runner stopped";
    if (!returned)
      {
        // The thread waits for ever: it keeps what it holds.
        caller.detach ();
        new tr::testing::mock_stream (std::move (mock));
      }
    else
      caller.join ();
  }
  if (returned)
    {
      EXPECT_EQ (ended.get (), transport_errc::cancelled);
      delete runner;
    }
}

TEST (LumexClientConnect,
      SyncConnect_WhenTheContextIsStopped_ThenItReturnsCancelled)
{
  asio::io_context *context = new asio::io_context ();
  context->stop ();
  pr::endpoint_t const endpoint = pr::tcp ("127.0.0.1", 1);
  std::shared_ptr<std::promise<std::error_code>> const done
      = std::make_shared<std::promise<std::error_code>> ();
  std::future<std::error_code> ended = done->get_future ();
  std::thread caller (
      [context, endpoint, done] ()
        {
          auto made = pr::connect<tables::codec_tower_t> (
              context->get_executor (), endpoint);
          done->set_value (made.has_value () ? std::error_code ()
                                             : made.error ());
        });
  bool const returned
      = ended.wait_for (std::chrono::seconds (5)) == std::future_status::ready;
  EXPECT_TRUE (returned) << "connect on a stopped context waits for ever";
  if (returned)
    {
      caller.join ();
      EXPECT_EQ (ended.get (), transport_errc::cancelled);
      delete context;
    }
  else
    caller.detach ();
}

/// The frame of the identification request on the SLIP wire of the tower.
std::vector<std::uint8_t>
who_frame ()
{
  std::vector<std::uint8_t> const payload (1, 0x01);
  std::vector<std::uint8_t> frame;
  fr::slip::slip_codec ().encode (lumex::core::protocol::layout::bytes_view_t (
                                      payload.data (), payload.size ()),
                                  frame);
  return frame;
}

/// `a` followed by `b`.
std::vector<std::uint8_t>
joined (std::vector<std::uint8_t> a, std::vector<std::uint8_t> const &b)
{
  a.insert (a.end (), b.begin (), b.end ());
  return a;
}

TEST (
    LumexClientConnect,
    OutOfBand_WhenTheConnectionIsLostAndReopened_ThenItIsWrittenAgainBeforeTheCheck)
{
  // Falsified by a sequence written at the first open only: a device that
  // power-cycled would be asked, still in its old mode, who it is.
  stream_device_t<tower_t> bench;
  pr::connect_options_t options = bench_options<tower_t> (bench);
  options.reconnect = true;
  std::shared_ptr<connected_t<tower_t>> const out
      = connect_to_end<tower_t> (bench, bench.endpoint (), options);
  ASSERT_FALSE (out->error) << out->error.message ();
  std::vector<std::uint8_t> const oob ({ 0xAA, 0x55 });
  // The first open: the sequence once (not once for the connect and once for
  // the session), then the identification.
  EXPECT_EQ (bench.mock->control.written (), joined (oob, who_frame ()));
  bench.clock.advance (ms (200));
  bench.settle ();
  bench.mock->control.disconnect ();
  bench.settle ();
  EXPECT_TRUE (bench.run_until (
      [&] () { return bench.mock->control.open_count () >= 2; }));
  EXPECT_TRUE (bench.run_until (
      [&] ()
        {
          return bench.mock->control.written ().size ()
                 >= 2 * (oob.size () + who_frame ().size ());
        }));
  bench.settle ();
  EXPECT_EQ (bench.mock->control.written (),
             joined (joined (joined (oob, who_frame ()), oob), who_frame ()));
}

TEST (LumexClientConnect,
      OutOfBand_WhenMessagesAreReopened_ThenItIsSentAgainBeforeTheCheck)
{
  datagram_device_t<tower_t> bench;
  pr::connect_options_t options = bench_options<tower_t> (bench);
  options.reconnect = true;
  std::shared_ptr<connected_t<tower_t>> const out
      = connect_to_end<tower_t> (bench, bench.endpoint (), options);
  ASSERT_FALSE (out->error) << out->error.message ();
  bench.clock.advance (ms (200));
  bench.settle ();
  bench.mock->control.disconnect ();
  bench.settle ();
  EXPECT_TRUE (bench.run_until (
      [&] () { return bench.mock->control.sent ().size () >= 4; }));
  bench.settle ();
  std::vector<tr::datagram::message_t> const sent
      = bench.mock->control.sent ();
  ASSERT_GE (sent.size (), 4u);
  std::vector<std::uint8_t> const oob ({ 0xAA, 0x55 });
  EXPECT_EQ (sent[0].payload, oob);
  EXPECT_EQ (sent[1].payload, who_frame ());
  EXPECT_EQ (sent[1].report_id, 3);
  EXPECT_EQ (sent[2].payload, oob);
  EXPECT_EQ (sent[3].payload, who_frame ());
  EXPECT_EQ (sent[3].report_id, 3);
}

TEST (LumexClientConnect,
      OutOfBandPause_WhenTheSessionReopens_ThenTheCheckWaitsForIt)
{
  // The pause is on the clock of the dialogue and comes after each write.
  stream_device_t<tower_t> bench;
  pr::connect_options_t options = bench_options<tower_t> (bench);
  options.reconnect = true;
  options.out_of_band_pause = ms (300);
  std::shared_ptr<connected_t<tower_t>> const out
      = connect_to_end<tower_t> (bench, bench.endpoint (), options);
  ASSERT_FALSE (out->error) << out->error.message ();
  EXPECT_EQ (bench.device->statistics ().requests, 1u);
  bench.clock.advance (ms (200));
  bench.settle ();
  bench.mock->control.disconnect ();
  bench.settle ();
  EXPECT_TRUE (bench.run_until (
      [&] () { return bench.mock->control.open_count () >= 2; }));
  bench.settle ();
  // The sequence is out; the pause runs; nothing was asked yet.
  EXPECT_EQ (bench.mock->control.written ().size (),
             2 * 2 + who_frame ().size ());
  EXPECT_EQ (bench.device->statistics ().requests, 1u);
  bench.clock.advance (ms (200));
  bench.settle ();
  EXPECT_EQ (bench.device->statistics ().requests, 1u);
  EXPECT_TRUE (bench.run_until (
      [&] () { return bench.device->statistics ().requests >= 2; }));
}

TEST (
    LumexClientConnect,
    OutOfBand_WhenTheWriteFailsAfterAReopen_ThenThatRoundFailsAndAnotherFollows)
{
  // Falsified by a failed write that leaves the session open (the check
  // would go to a device that was not switched) or that ends the session.
  stream_device_t<tower_t> bench;
  pr::connect_options_t options = bench_options<tower_t> (bench);
  options.reconnect = true;
  std::shared_ptr<connected_t<tower_t>> const out
      = connect_to_end<tower_t> (bench, bench.endpoint (), options);
  ASSERT_FALSE (out->error) << out->error.message ();
  bench.clock.advance (ms (200));
  bench.settle ();
  std::uint64_t const failed_before
      = out->client->session_statistics ().failed_attempts;
  bench.mock->control.disconnect ();
  bench.mock->control.fail_next_write (
      std::make_error_code (std::errc::io_error));
  bench.settle ();
  EXPECT_TRUE (bench.run_until (
      [&] ()
        {
          return out->client->session_statistics ().failed_attempts
                 > failed_before;
        }));
  // The next round writes the sequence and the check goes on.
  EXPECT_TRUE (bench.run_until (
      [&] () { return out->client->session_statistics ().reconnects >= 1; }));
  bench.clock.advance (ms (500));
  bench.settle ();
  pr::call_result_t<tower_t::STATUS_t> const after
      = read_status (bench, *out->client);
  EXPECT_TRUE (after.has_value ());
  EXPECT_GE (out->client->session_statistics ().attempts, 3u);
}

/// A loopback TCP peer that answers the identification of the SLIP wire.
class slip_tcp_peer_t
{
public:
  slip_tcp_peer_t ()
      : acceptor_ (context_, asio::ip::tcp::endpoint (
                                 asio::ip::address_v4::loopback (), 0)),
        socket_ (context_), buffer_ (256)
  {
    acceptor_.async_accept (socket_,
                            [this] (std::error_code error)
                              {
                                if (!error)
                                  read ();
                              });
    thread_ = std::thread ([this] () { context_.run (); });
  }

  ~slip_tcp_peer_t ()
  {
    context_.stop ();
    thread_.join ();
  }

  std::uint16_t
  port () const
  {
    return acceptor_.local_endpoint ().port ();
  }

private:
  void
  read ()
  {
    socket_.async_read_some (
        asio::buffer (buffer_),
        [this] (std::error_code error, std::size_t bytes)
          {
            if (error)
              return;
            for (std::size_t i = 0; i < bytes; ++i)
              if (buffer_[i] == 0xC0)
                {
                  // The frame of the request is whole: the reply.
                  std::vector<std::uint8_t> payload ({ 0x01, 5, 0, 1, 0, 9 });
                  std::vector<std::uint8_t> wire;
                  fr::slip::slip_codec ().encode (
                      lumex::core::protocol::layout::bytes_view_t (
                          payload.data (), payload.size ()),
                      wire);
                  reply_ = wire;
                  asio::async_write (socket_, asio::buffer (reply_),
                                     [this] (std::error_code, std::size_t)
                                       { read (); });
                  return;
                }
            read ();
          });
  }

  asio::io_context context_;
  asio::ip::tcp::acceptor acceptor_;
  asio::ip::tcp::socket socket_;
  std::vector<std::uint8_t> buffer_;
  std::vector<std::uint8_t> reply_;
  std::thread thread_;
};

TEST (LumexClientConnect,
      Tcp_WhenALoopbackPeerAnswers_ThenConnectOpensFramesAndIdentifies)
{
  slip_tcp_peer_t peer;
  tr::stream::io_runner runner (1);
  pr::connect_options_t options
      = pr::connect_options_for<tables::codec_tower_t> ();
  options.open_deadline = ms (3000);
  auto made = pr::connect<tables::codec_tower_t> (
      runner, pr::tcp ("127.0.0.1", peer.port ()), options);
  ASSERT_TRUE (made.has_value ()) << made.error ().message ();
  EXPECT_EQ (made->identity ()->model, "Tower-5");
  EXPECT_EQ (made->identity ()->serial_number, "9");
}

TEST (LumexClientConnect, Tcp_WhenNobodyListens_ThenTheRefusalIsTheError)
{
  tr::stream::io_runner runner (1);
  asio::io_context probe;
  std::uint16_t free_port = 0;
  {
    asio::ip::tcp::acceptor acceptor (
        probe, asio::ip::tcp::endpoint (asio::ip::address_v4::loopback (), 0));
    free_port = acceptor.local_endpoint ().port ();
  }
  auto made = pr::connect<tables::codec_tower_t> (
      runner, pr::tcp ("127.0.0.1", free_port));
  ASSERT_FALSE (made.has_value ());
  EXPECT_EQ (made.error (), std::errc::connection_refused);
}

TEST (LumexClientConnect,
      Udp_WhenALoopbackPeerAnswers_ThenConnectIdentifiesOverMessages)
{
  asio::io_context peer_context;
  asio::ip::udp::socket peer (
      peer_context,
      asio::ip::udp::endpoint (asio::ip::address_v4::loopback (), 0));
  std::uint16_t const port = peer.local_endpoint ().port ();
  std::thread server (
      [&peer]
        {
          std::array<std::uint8_t, 512> buffer;
          asio::ip::udp::endpoint from;
          std::error_code error;
          peer.receive_from (asio::buffer (buffer), from, 0, error);
          if (error)
            return;
          std::vector<std::uint8_t> const payload ({ 0x01, 4, 0, 1, 0, 8 });
          std::vector<std::uint8_t> wire;
          fr::slip::slip_codec ().encode (
              lumex::core::protocol::layout::bytes_view_t (payload.data (),
                                                           payload.size ()),
              wire);
          peer.send_to (asio::buffer (wire), from, 0, error);
        });
  tr::stream::io_runner runner (1);
  auto made = pr::connect<tables::codec_tower_t> (runner,
                                                  pr::udp ("127.0.0.1", port));
  if (!made.has_value ())
    peer.close ();
  server.join ();
  ASSERT_TRUE (made.has_value ()) << made.error ().message ();
  EXPECT_EQ (made->identity ()->model, "Tower-4");
}
} // namespace
