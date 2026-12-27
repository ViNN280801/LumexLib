// Exercise the generated client's lifetime independently of the event loop.
#include <chrono>
#include <cstdint>
#include <memory>
#include <system_error>
#include <thread>
#include <vector>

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
using state = tr::session::channel_state;
using status = tr::protocol::reply_of<tower::STATUS_t>;
using bytes = std::vector<std::uint8_t>;
using ms = std::chrono::milliseconds;

struct driver_t
{
  asio::io_context context;
  tt::virtual_clock clock;

  tt::mock_options_t
  options (char const *name)
  {
    tt::mock_options_t result;
    result.name = name;
    result.timers = clock.source ();
    return result;
  }

  void
  drain ()
  {
    tt::run_until (context, clock, [] () { return false; }, ms (60000));
    EXPECT_EQ (clock.pending (), 0u);
  }
};

struct result_t
{
  int calls = 0;
  int late = 0;
  std::error_code error;
  std::uint16_t hours = 0;
};

std::shared_ptr<result_t>
read_status (fixture &bench, std::uint16_t hours)
{
  status reply;
  field::get<0> (reply) = 1;
  field::get<1> (reply) = hours;
  EXPECT_TRUE (bench.device->set_reply<tower::STATUS_t> (reply));

  auto const result = std::make_shared<result_t> ();
  std::weak_ptr<fixture::state_log> const lifetime = bench.states;
  bench.client->STATUS (
      [result, lifetime] (std::error_code error, status value) {
        ++result->calls;
        if (lifetime.expired ())
          ++result->late;
        result->error = error;
        if (!error)
          result->hours = field::get<1> (value);
      });
  return result;
}

TEST (LumexSimulatorClient, ParallelClientsKeepRepliesAndStateLogsSeparate)
{
  driver_t left, right;
  std::shared_ptr<result_t> a, b;
  auto const sink = tr::log::get_log_sink ();
  {
    fixture stream (left.context.get_executor (), left.clock,
                    left.options ("left"), medium::stream);
    fixture reports (right.context.get_executor (), right.clock,
                     right.options ("right"), medium::datagram);
    ASSERT_TRUE (stream.client);
    ASSERT_TRUE (reports.client);
    stream.device->set_behavior (tt::behavior::slow_trickle (ms (2)));
    reports.device->set_behavior (tt::behavior::slow_trickle (ms (2)));
    a = read_status (stream, 123);
    b = read_status (reports, 456);
    stream.advance ();
    reports.advance ();
    EXPECT_EQ (a->calls, 0);
    EXPECT_EQ (b->calls, 0);

    std::thread worker ([&stream] () { stream.advance (ms (30)); });
    reports.advance (ms (30));
    worker.join ();
    EXPECT_EQ (a->calls, 1);
    EXPECT_EQ (b->calls, 1);
    EXPECT_FALSE (a->error);
    EXPECT_FALSE (b->error);
    EXPECT_EQ (a->hours, 123);
    EXPECT_EQ (b->hours, 456);

    // The tower switches modes before its first SLIP request.
    EXPECT_EQ (stream.stream->control.written (),
               (bytes{ 0xAA, 0x55, 0xC0, 0x10, 0xC0 }));
    auto const sent = reports.datagram->control.sent ();
    ASSERT_EQ (sent.size (), 2u);
    EXPECT_EQ (sent[1].report_id, 3);
    EXPECT_EQ (sent[1].payload, (bytes{ 0xC0, 0x10, 0xC0 }));
    EXPECT_EQ (stream.device->statistics ().requests, 1u);
    EXPECT_EQ (reports.device->statistics ().requests, 1u);

    stream.stream->control.disconnect ();
    stream.advance ();
    reports.advance ();
    ASSERT_FALSE (stream.states->empty ());
    EXPECT_EQ (stream.states->back (), state::reconnecting);
    EXPECT_EQ (*reports.states,
               (fixture::state_log{ state::connecting, state::open }));
    EXPECT_EQ (tr::log::get_log_sink (), sink);
  }
  left.drain ();
  right.drain ();
  EXPECT_EQ (a->calls, 1);
  EXPECT_EQ (b->calls, 1);
  EXPECT_EQ (a->late + b->late, 0);
}

enum class pending
{
  read,
  delayed_reply,
  reconnect
};

void
destroy_during (pending operation)
{
  driver_t driver;
  std::shared_ptr<result_t> result;
  std::weak_ptr<fixture::state_log> lifetime;
  std::unique_ptr<tt::mock_stream_control> control;
  {
    fixture bench (driver.context.get_executor (), driver.clock,
                   driver.options ("teardown"), medium::stream);
    ASSERT_TRUE (bench.client);
    lifetime = bench.states;
    control.reset (new tt::mock_stream_control (bench.stream->control));
    bench.device->set_behavior (operation == pending::delayed_reply
                                    ? tt::behavior::slow_trickle (ms (5))
                                    : tt::behavior::silent ());
    result = read_status (bench, 77);
    bench.advance ();
    ASSERT_EQ (bench.device->statistics ().requests, 1u);
    if (operation == pending::delayed_reply)
      {
        ASSERT_EQ (bench.device->statistics ().replies, 1u);
        bench.advance (ms (6));
      }
    if (operation == pending::reconnect)
      {
        control->disconnect ();
        bench.advance ();
        ASSERT_FALSE (bench.states->empty ());
        ASSERT_EQ (bench.states->back (), state::reconnecting);
      }
    ASSERT_EQ (result->calls, 0);
    ASSERT_GT (driver.clock.pending (), 0u);
  }
  EXPECT_EQ (result->calls, 1);
  EXPECT_EQ (result->error, tr::error::transport_errc::cancelled);
  EXPECT_TRUE (lifetime.expired ());
  driver.drain ();
  EXPECT_EQ (control->open_count (), 1u);
  EXPECT_EQ (result->calls, 1);
  EXPECT_EQ (result->late, 0);
}

TEST (LumexSimulatorClient, ShutdownCancelsAPendingReadOnce)
{
  destroy_during (pending::read);
}

TEST (LumexSimulatorClient, ShutdownCancelsAPartlyDeliveredReplyOnce)
{
  destroy_during (pending::delayed_reply);
}

TEST (LumexSimulatorClient, ShutdownDuringReconnectDoesNotReopen)
{
  destroy_during (pending::reconnect);
}
} // namespace
