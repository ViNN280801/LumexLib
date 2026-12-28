// A lamp pattern runs on the device clock, across connection boundaries.
#include <chrono>
#include <cstdint>
#include <memory>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/applied/transport/LumexTransport"
#include "lumex/applied/transport/testing/LumexExchangeRecorder.hpp"
#include "lumex/applied/transport/testing/LumexExchangeReplay.hpp"
#include "lumex/core/framing/LumexFraming"
#include "lumex/core/protocol/LumexProtocol"
#include "lumex/tests/applied/transport/protocol/client/LumexClientTestSupport.hpp"
#include "lumex/tests/applied/transport/protocol/client/LumexClientWireTables.hpp"
#include "lumex/tests/applied/transport/testing/simulator/LumexSimulatorClientFixture.hpp"

namespace
{
namespace st = lumex_simulator_test;
namespace ct = lumex_client_test;
namespace tt = st::tt;
namespace layout = lumex::core::protocol::layout;
using ct::ms;
using st::medium;
using bytes_t = std::vector<std::uint8_t>;
using message_t = st::tr::datagram::message_t;
using base_t = lumex_tests::wire_tables::plain_tower_t;
using codec_t = lumex::core::framing::slip::slip_codec;
using header_t = lumex_tests::wire_tables::plain_header_t;

enum class phase
{
  idle,
  busy
};

LUMEX_PROTOCOL_LAYOUT (pattern_status_t, (u8_, u16_be_), (busy, last));

// The pattern controller uses plain SLIP. ACK and NAK differ in length.
// clang-format off
#define LUMEX_PATTERN_ROWS(X, X_AS) \
  X (STATUS, 0x10, "Last completed pattern", (), (), (pattern_status_t), (idempotent)) \
  X (PLAY, 0x20, "Start a pattern", (u16_be_), (pattern), \
     (ack_nak<u8_, u16_be_>), (accepted_in (phase::idle))) \
  X (HALT, 0x21, "Cancel the pattern", (), (), \
     (ack_nak<u8_, u16_be_>), (accepted_in (phase::busy)))
// clang-format on
LUMEX_PROTOCOL_EXTEND_FRAMED (tower_t, base_t, codec_t, header_t,
                              LUMEX_PATTERN_ROWS);
#undef LUMEX_PATTERN_ROWS

using fixture = st::client_fixture<tower_t>;
using simulator = tt::device_simulator<tower_t>;

struct model_t
{
  std::uint16_t last = 0;
  unsigned starts = 0;
  unsigned completions = 0;
  unsigned cancellations = 0;
};

void
install (simulator &device, std::shared_ptr<model_t> model)
{
  ASSERT_TRUE (device.on<tower_t::PLAY_t> (
      [&device,
       model] (layout::request_of<tower_t::PLAY_t>::type const &request)
        {
          auto const pattern = request.pattern ();
          auto const ticket = ++model->starts;
          device.set_state (1);
          device.after (ms (20),
                        [&device, model, ticket, pattern] ()
                          {
                            // A cancelled timer can expire while a new pattern
                            // is busy.
                            if (ticket != model->starts
                                || device.state () == 0)
                              return;
                            model->last = pattern;
                            ++model->completions;
                            device.set_state (0);
                          });
          return std::uint8_t (6);
        }));
  ASSERT_TRUE (device.on<tower_t::HALT_t> (
      [&device, model] (layout::request_of<tower_t::HALT_t>::type const &)
        {
          ++model->cancellations;
          device.set_state (0);
          return std::uint8_t (6);
        }));
  ASSERT_TRUE (device.on<tower_t::STATUS_t> (
      [&device, model] (layout::request_of<tower_t::STATUS_t>::type const &)
        {
          st::pr::reply_of<tower_t::STATUS_t> result;
          result.busy () = static_cast<std::uint8_t> (device.state ());
          result.last () = model->last;
          return result;
        }));
}

void
status (fixture &bench, int busy, std::uint16_t last)
{
  using row = tower_t::STATUS_t;
  auto const out = ct::new_outcome<row> ();
  bench.client->STATUS (ct::into<row> (out));
  bench.advance ();
  ASSERT_EQ (out->calls, 1);
  ASSERT_FALSE (out->error) << out->error.message ();
  EXPECT_EQ (out->value.busy (), busy);
  EXPECT_EQ (out->value.last (), last);
}

void
play (fixture &bench, std::uint16_t pattern, bool refused = false)
{
  using row = tower_t::PLAY_t;
  auto const out = ct::new_outcome<row> ();
  bench.client->PLAY (pattern, ct::into<row> (out));
  bench.advance ();
  ASSERT_EQ (out->calls, 1);
  if (refused)
    EXPECT_EQ (out->error, ct::protocol_errc::nak);
  else
    {
      ASSERT_FALSE (out->error) << out->error.message ();
      EXPECT_EQ (out->value, 6);
    }
}

void
halt (fixture &bench)
{
  using row = tower_t::HALT_t;
  auto const out = ct::new_outcome<row> ();
  bench.client->HALT (ct::into<row> (out));
  bench.advance ();
  ASSERT_EQ (out->calls, 1);
  ASSERT_FALSE (out->error) << out->error.message ();
  EXPECT_EQ (out->value, 6);
}

// Literal SLIP frames for PLAY(0x1234) and its acceptance.
bytes_t const request_bytes = { 0xc0, 0x20, 0x12, 0x34, 0xc0 };
bytes_t const reply_bytes = { 0xc0, 0x20, 0x06, 0xc0 };

void
lifecycle (medium channel)
{
  asio::io_context context;
  tt::virtual_clock clock;
  tt::mock_options_t mock;
  mock.timers = clock.source ();
  auto options = st::pr::connect_options_for<tower_t> ();
  options.session.policy.initial_delay = ms (5);
  fixture bench (context.get_executor (), clock, mock, channel, options);
  ASSERT_TRUE (bench.client);
  auto const model = std::make_shared<model_t> ();
  install (*bench.device, model);

  play (bench, 0x1234);
  if (channel == medium::stream)
    EXPECT_EQ (bench.stream->control.written (), request_bytes);
  else
    {
      auto const sent = bench.datagram->control.sent ();
      ASSERT_EQ (sent.size (), 1u);
      EXPECT_EQ (sent.front ().report_id, 0);
      EXPECT_EQ (sent.front ().payload, request_bytes);
    }
  status (bench, 1, 0);
  bench.advance (ms (4));
  play (bench, 0x4321, true);
  EXPECT_EQ (model->starts, 1u);
  EXPECT_EQ (bench.device->statistics ().refused, 1u);
  status (bench, 1, 0);

  if (bench.stream)
    bench.stream->control.disconnect ();
  else
    bench.datagram->control.disconnect ();
  bench.advance ();
  ASSERT_FALSE (bench.states->empty ());
  ASSERT_EQ (bench.states->back (),
             st::tr::session::channel_state::reconnecting);
  bench.advance (ms (5));
  ASSERT_EQ (bench.states->back (), st::tr::session::channel_state::open);
  EXPECT_EQ (bench.client->session_statistics ().reconnects, 1u);
  status (bench, 1, 0);
  bench.advance (ms (10));
  status (bench, 1, 0);
  bench.advance (ms (1));
  status (bench, 0, 0x1234);
  EXPECT_EQ (bench.device->statistics ().requests_of ("PLAY"), 2u);
  EXPECT_EQ (model->completions, 1u);

  play (bench, 7);
  bench.advance (ms (5));
  halt (bench);
  status (bench, 0, 0x1234);
  play (bench, 8);
  bench.advance (ms (15));
  status (bench, 1, 0x1234);
  bench.advance (ms (5));
  status (bench, 0, 8);
  EXPECT_EQ (model->starts, 3u);
  EXPECT_EQ (model->cancellations, 1u);
  EXPECT_EQ (model->completions, 2u);
}

TEST (LumexSimulatorOperation, Stream) { lifecycle (medium::stream); }

TEST (LumexSimulatorOperation, Datagram) { lifecycle (medium::datagram); }

// A strict recording has one open, one request, one ACK and one close.
// Drive one operation at a time so a receive cannot precede the write.
void
exchange (asio::io_context &context, st::tr::datagram::message_transport &link,
          message_t const &request, bool mismatch)
{
  auto const calls = std::make_shared<int> (0);
  auto const drain = [&] (int expected)
    {
      if (context.stopped ())
        context.restart ();
      context.poll ();
      EXPECT_EQ (*calls, expected);
    };
  link.async_open (
      [calls] (std::error_code error)
        {
          ++*calls;
          EXPECT_FALSE (error);
        });
  drain (1);
  link.async_send (request,
                   [calls, mismatch] (std::error_code error)
                     {
                       ++*calls;
                       if (mismatch)
                         EXPECT_EQ (error, std::errc::protocol_error);
                       else
                         EXPECT_FALSE (error);
                     });
  drain (2);
  if (!mismatch)
    {
      link.async_receive (
          [calls] (std::error_code error, message_t reply)
            {
              ++*calls;
              EXPECT_FALSE (error);
              EXPECT_EQ (reply.report_id, 0);
              EXPECT_EQ (reply.payload, reply_bytes);
            });
      drain (3);
    }
  link.close ();
  drain (mismatch ? 2 : 3);
}

TEST (LumexSimulatorOperation, OnlyAFreshModelAnswersANewPattern)
{
  asio::io_context context;
  tt::virtual_clock clock;
  tt::mock_options_t mock;
  mock.timers = clock.source ();
  message_t original;
  original.report_id = 0;
  original.payload = request_bytes;
  {
    auto raw = tt::make_mock_datagram (context.get_executor (), mock);
    simulator device (raw.control, clock);
    install (device, std::make_shared<model_t> ());
    exchange (context, raw.transport, original, false);
  }

  using kind = tt::exchange_kind;
  using replay_status = tt::exchange_replay_status;
  tt::exchange_options_t options;
  options.copy_payload = true;
  tt::exchange_recorder recording (tt::exchange_medium::datagram, options);
  ASSERT_TRUE (recording.record (0, 1, kind::open));
  ASSERT_TRUE (
      recording.record (1, 1, kind::write, request_bytes, {}, false, 0));
  ASSERT_TRUE (recording.record (2, 1, kind::read, reply_bytes, {}, false, 0));
  ASSERT_TRUE (recording.record (3, 1, kind::close));
  tt::exchange_replay exact (recording.snapshot ());
  auto matched = exact.make_datagram (context.get_executor ());
  exchange (context, matched, original, false);
  ASSERT_EQ (exact.result ().status, replay_status::complete);

  fixture fresh (context.get_executor (), clock, mock, medium::datagram);
  ASSERT_TRUE (fresh.client);
  install (*fresh.device, std::make_shared<model_t> ());
  play (fresh, 0x1235);
  auto const sent = fresh.datagram->control.sent ();
  ASSERT_EQ (sent.size (), 1u);
  ASSERT_EQ (sent.front ().payload, (bytes_t{ 0xc0, 0x20, 0x12, 0x35, 0xc0 }));
  fresh.advance (ms (20));
  status (fresh, 0, 0x1235);

  tt::exchange_replay changed (recording.snapshot ());
  auto unmatched = changed.make_datagram (context.get_executor ());
  exchange (context, unmatched, sent.front (), true);
  auto const result = changed.result ();
  EXPECT_EQ (result.status, replay_status::byte_mismatch);
  EXPECT_EQ (result.sequence, 2u);
  EXPECT_EQ (result.offset, 3u);
}
} // namespace
