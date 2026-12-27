// Repeat the same request on a new connection before the old reply is due.
// The payload identifies the responder even when the report ID is reused.
#include <chrono>
#include <cstdint>
#include <utility>

#include <gtest/gtest.h>

#include "lumex/applied/transport/LumexTransport"
#include "lumex/tests/applied/transport/framed/LumexFramedTestSupport.hpp"

namespace
{
using namespace lumex_framed_test;
namespace tt = tr::testing;
using tr::error::transport_errc;

enum class scenario
{
  bound,
  stale,
  cancel
};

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

  void
  advance (ms by = ms (0))
  {
    tt::run_until (context, clock, [] () { return false; }, by);
  }
};

struct stream_t : timeline_t
{
  tt::mock_stream mock
      = tt::make_mock_stream (context.get_executor (), options ());
  tr::framed::framed_stream<delimiter_case::codec_t> link{
    std::move (mock.stream), delimiter_case::make (32), framing ()
  };

  static tr::framed::framed_options_t
  framing ()
  {
    tr::framed::framed_options_t result;
    result.read_chunk_size = 1;
    return result;
  }

  void
  request (seen &sent)
  {
    link.async_write_frame (tr::const_bytes_t (query),
                            status_recorder{ &sent });
  }

  void
  read (seen &result)
  {
    link.async_read_frame (frame_recorder{ &result });
  }

  void
  schedule_first (bool stale)
  {
    // Leave the decoder inside a CRLF delimiter on the first connection.
    mock.control.feed (bytes_t{ '!', '\r' });
    bytes_t const reply{ 'A', '\r', '\n' };
    if (stale)
      mock.control.feed_after (ms (10), reply);
    else
      mock.control.feed_after_on_link (ms (10), reply);
    advance ();
    EXPECT_EQ (link.statistics ().bytes_in, 2u);
    EXPECT_EQ (link.statistics ().frames_in, 0u);
  }

  void
  schedule_second ()
  {
    EXPECT_EQ (mock.control.written (),
               (bytes_t{ '?', '\r', '\n', '?', '\r', '\n' }));
    mock.control.feed_after_on_link (ms (2), bytes_t{ 'B', '\r', '\n' });
  }

  bytes_t const query{ '?' };
  std::uint8_t const report_id = 0;
};

struct datagram_t : timeline_t
{
  tt::mock_datagram mock
      = tt::make_mock_datagram (context.get_executor (), options ());
  tr::framed::framed_datagram<delimiter_case::codec_t> link{
    std::move (mock.transport), delimiter_case::make (32)
  };

  void
  request (seen &sent)
  {
    link.async_write_frame (report_id, tr::const_bytes_t (query),
                            status_recorder{ &sent });
  }

  void
  read (seen &result)
  {
    link.async_read_frame (message_recorder{ &result });
  }

  tr::datagram::message_t
  message (std::uint8_t value) const
  {
    tr::datagram::message_t reply;
    reply.report_id = report_id;
    reply.payload = bytes_t{ value, '\r', '\n' };
    return reply;
  }

  void
  schedule_first (bool stale)
  {
    if (stale)
      mock.control.deliver_after (ms (10), message ('A'));
    else
      mock.control.deliver_after_on_link (ms (10), message ('A'));
  }

  void
  schedule_second ()
  {
    auto const sent = mock.control.sent ();
    ASSERT_EQ (sent.size (), 2u);
    for (auto const &item : sent)
      {
        EXPECT_EQ (item.report_id, report_id);
        EXPECT_EQ (item.payload, (bytes_t{ '?', '\r', '\n' }));
      }
    mock.control.deliver_after_on_link (ms (2), message ('B'));
  }

  bytes_t const query{ '?' };
  std::uint8_t const report_id = 7;
};

template <typename Channel>
void
repeat_request (scenario test)
{
  seen opened_a, opened_b, sent_a, sent_b, first, second, next;
  Channel channel;
  channel.link.transport ().async_open (status_recorder{ &opened_a });
  channel.advance ();
  ASSERT_EQ (opened_a.calls, 1);
  ASSERT_FALSE (opened_a.error);
  channel.request (sent_a);
  channel.read (first);
  channel.advance ();
  ASSERT_EQ (sent_a.calls, 1);
  ASSERT_FALSE (sent_a.error);
  channel.schedule_first (test == scenario::stale);
  channel.advance (ms (9));
  ASSERT_EQ (first.calls, 0);

  channel.link.close ();
  channel.advance ();
  ASSERT_EQ (first.calls, 1);
  EXPECT_EQ (first.error, transport_errc::cancelled);
  EXPECT_TRUE (first.frame.empty ());
  channel.link.transport ().async_open (status_recorder{ &opened_b });
  channel.advance ();
  ASSERT_EQ (opened_b.calls, 1);
  ASSERT_FALSE (opened_b.error);
  channel.request (sent_b);
  channel.read (second);
  channel.advance ();
  ASSERT_EQ (sent_b.calls, 1);
  ASSERT_FALSE (sent_b.error);
  channel.schedule_second ();
  EXPECT_EQ (second.calls, 0);

  // At 10 ms only A is due. A stale delivery can satisfy B's first read.
  channel.advance (ms (1));
  if (test == scenario::stale)
    {
      ASSERT_EQ (second.calls, 1);
      EXPECT_FALSE (second.error);
      EXPECT_EQ (second.frame, bytes_t{ 'A' });
      EXPECT_EQ (second.report_id, channel.report_id);
    }
  else
    ASSERT_EQ (second.calls, 0);

  if (test == scenario::cancel)
    {
      channel.link.cancel ();
      channel.advance ();
      ASSERT_EQ (second.calls, 1);
      EXPECT_EQ (second.error, transport_errc::cancelled);
      EXPECT_TRUE (second.frame.empty ());
    }
  if (test != scenario::bound)
    {
      channel.read (next);
      channel.advance ();
      EXPECT_EQ (next.calls, 0);
    }

  channel.advance (ms (1));
  seen const &current = test == scenario::bound ? second : next;
  ASSERT_EQ (current.calls, 1);
  EXPECT_FALSE (current.error);
  EXPECT_EQ (current.frame, bytes_t{ 'B' });
  EXPECT_EQ (current.report_id, channel.report_id);
  channel.link.close ();
  channel.advance (ms (100));
  EXPECT_EQ (channel.link.statistics ().frames_in,
             test == scenario::stale ? 2u : 1u);
  EXPECT_EQ (channel.clock.pending (), 0u);
  EXPECT_EQ (opened_a.calls, 1);
  EXPECT_EQ (opened_b.calls, 1);
  EXPECT_EQ (sent_a.calls, 1);
  EXPECT_EQ (sent_b.calls, 1);
  EXPECT_EQ (first.calls, 1);
  EXPECT_EQ (second.calls, 1);
  EXPECT_EQ (next.calls, test == scenario::bound ? 0 : 1);
}
} // namespace

TEST (LumexFramedReconnect, StreamDropsTheOldReplyAndPartialFrame)
{
  repeat_request<stream_t> (scenario::bound);
}

TEST (LumexFramedReconnect, DatagramDropsTheOldReplyWithTheSameReportId)
{
  repeat_request<datagram_t> (scenario::bound);
}

TEST (LumexFramedReconnect, StreamCanInjectAStaleReply)
{
  repeat_request<stream_t> (scenario::stale);
}

TEST (LumexFramedReconnect, DatagramCanInjectAStaleReply)
{
  repeat_request<datagram_t> (scenario::stale);
}

TEST (LumexFramedReconnect, StreamCancelsTheReadWhenTheOldReplyIsDue)
{
  repeat_request<stream_t> (scenario::cancel);
}

TEST (LumexFramedReconnect, DatagramCancelsTheReadWhenTheOldReplyIsDue)
{
  repeat_request<datagram_t> (scenario::cancel);
}
