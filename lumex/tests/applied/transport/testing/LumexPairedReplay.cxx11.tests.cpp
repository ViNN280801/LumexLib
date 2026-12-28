#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <system_error>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/applied/transport/error/LumexTransportErrc.hpp"
#include "lumex/applied/transport/stream/LumexByteStream.hpp"
#include "lumex/applied/transport/testing/LumexExchangeRecorder.hpp"
#include "lumex/applied/transport/testing/LumexExchangeReplay.hpp"
#include "lumex/applied/transport/testing/LumexVirtualClock.hpp"
#include "lumex/tests/applied/transport/testing/LumexPairedReplay.hpp"

namespace
{
namespace tr = lumex::applied::transport;
namespace tt = tr::testing;
namespace paired = lumex_transport_tests::paired;
using kind = tt::exchange_kind;
using status = tt::exchange_replay_status;
using paired::device;
using tr::error::transport_errc;
using tr::stream::byte_stream;
using bytes_t = std::vector<std::uint8_t>;
using replies_t = std::vector<std::pair<std::int64_t, char>>;

tt::exchange_options_t
capture ()
{
  tt::exchange_options_t options;
  options.copy_payload = true;
  return options;
}

tt::exchange_trace_t
reconnecting_device ()
{
  tt::exchange_recorder recorder (tt::exchange_medium::stream, capture ());
  bytes_t const query = { 'P', 'A' }, first = { 'a' }, last = { 'b' };
  EXPECT_TRUE (recorder.record (0, 1, kind::open));
  EXPECT_TRUE (recorder.record (0, 1, kind::write, query));
  EXPECT_TRUE (recorder.record (35, 1, kind::read, first));
  EXPECT_TRUE (recorder.record (40, 1, kind::write, query));
  EXPECT_TRUE (
      recorder.record (45, 1, kind::read, {}, transport_errc::disconnected));
  EXPECT_TRUE (recorder.record (45, 1, kind::close));
  EXPECT_TRUE (recorder.record (65, 2, kind::open));
  EXPECT_TRUE (recorder.record (65, 2, kind::write, query));
  EXPECT_TRUE (recorder.record (75, 2, kind::read, last));
  EXPECT_TRUE (recorder.record (75, 2, kind::close));
  return recorder.snapshot ();
}

tt::exchange_trace_t
steady_device ()
{
  tt::exchange_recorder recorder (tt::exchange_medium::stream, capture ());
  bytes_t const query = { 'P', 'B' };
  EXPECT_TRUE (recorder.record (2, 1, kind::open));
  auto const poll
      = [&] (std::uint64_t sent, std::uint64_t received, std::uint8_t value)
    {
      bytes_t const reply = { value };
      EXPECT_TRUE (recorder.record (sent, 1, kind::write, query));
      EXPECT_TRUE (recorder.record (received, 1, kind::read, reply));
    };
  poll (2, 10, 'c');
  poll (12, 50, 'd');
  poll (55, 70, 'e');
  poll (75, 90, 'f');
  poll (95, 110, 'g');
  EXPECT_TRUE (recorder.record (110, 1, kind::close));
  return recorder.snapshot ();
}

class polling_client
{
public:
  polling_client (std::uint8_t id, int polls, int corrupt, replies_t &replies)
      : request_{ 'P', id }, polls_ (polls), corrupt_ (corrupt),
        replies_ (replies)
  {
  }
  ~polling_client () = default;
  polling_client (polling_client const &) = delete;
  polling_client &operator= (polling_client const &) = delete;
  polling_client (polling_client &&) = delete;
  polling_client &operator= (polling_client &&) = delete;

  void
  operator() (byte_stream &stream, tt::virtual_clock const &clock)
  {
    stream.async_open (
        [this, &stream, &clock] (std::error_code error)
          {
            ASSERT_FALSE (error);
            poll (stream, clock);
          });
  }

private:
  void
  poll (byte_stream &stream, tt::virtual_clock const &clock)
  {
    if (++attempt_ == corrupt_)
      request_[1] = 'X';
    stream.async_write_all (
        request_,
        [this, &stream, &clock] (std::error_code error, std::size_t count)
          {
            if (error)
              {
                EXPECT_EQ (std::make_error_code (std::errc::protocol_error),
                           error);
                EXPECT_EQ (corrupt_, attempt_);
                stream.close ();
                return;
              }
            ASSERT_EQ (request_.size (), count);
            read_reply (stream, clock);
          });
  }

  void
  read_reply (byte_stream &stream, tt::virtual_clock const &clock)
  {
    stream.async_read_some (
        reply_,
        [this, &stream, &clock] (std::error_code error, std::size_t count)
          {
            auto const now
                = std::chrono::duration_cast<std::chrono::microseconds> (
                      clock.now ().time_since_epoch ())
                      .count ();
            if (error)
              {
                ASSERT_EQ (transport_errc::disconnected, error);
                ASSERT_EQ (0u, count);
                replies_.emplace_back (now, '!');
                stream.close ();
                if (attempt_ < polls_)
                  (*this) (stream, clock);
                return;
              }
            ASSERT_EQ (1u, count);
            replies_.emplace_back (now, static_cast<char> (reply_.front ()));
            if (attempt_ < polls_)
              poll (stream, clock);
            else
              stream.close ();
          });
  }

  bytes_t request_;
  bytes_t reply_ = { 0 };
  int polls_;
  int corrupt_;
  int attempt_ = 0;
  replies_t &replies_;
};

paired::result_t
run (replies_t &replies, int corrupt_a, int corrupt_b)
{
  polling_client a ('A', 3, corrupt_a, replies);
  polling_client b ('B', 5, corrupt_b, replies);
  auto const first = reconnecting_device ();
  auto const second = steady_device ();
  auto result
      = paired::replay_pair ({ first, true, 15 }, { second, true, 0 }, a, b);
  EXPECT_EQ (35u, first.events[2].elapsed_us);
  return result;
}

TEST (LumexPairedReplay, DelayedReplyAndReconnectLeaveTheOtherPollsOnSchedule)
{
  replies_t replies;
  auto const result = run (replies, 0, 0);

  // B starts waiting for 'd' before A opens. A still wins both ties.
  replies_t const expected
      = { { 10, 'c' }, { 50, 'a' }, { 50, 'd' }, { 60, '!' },
          { 70, 'e' }, { 90, 'b' }, { 90, 'f' }, { 110, 'g' } };
  EXPECT_EQ (expected, replies);
  EXPECT_EQ (device::none, result.first_mismatch);
  EXPECT_EQ (status::complete, result.first.status);
  EXPECT_EQ (2u, result.first.link);
  EXPECT_EQ (90u, result.first.elapsed_us);
  EXPECT_EQ (status::complete, result.second.status);
  EXPECT_EQ (1u, result.second.link);
  EXPECT_EQ (110u, result.second.elapsed_us);
}

TEST (LumexPairedReplay, MismatchAfterReconnectDoesNotStopTheOtherClient)
{
  replies_t replies;
  auto const result = run (replies, 3, 0);

  EXPECT_EQ (device::first, result.first_mismatch);
  EXPECT_EQ (status::byte_mismatch, result.first.status);
  EXPECT_EQ (8u, result.first.sequence);
  EXPECT_EQ (2u, result.first.link);
  EXPECT_EQ (80u, result.first.elapsed_us);
  EXPECT_EQ (kind::write, result.first.actual);
  EXPECT_EQ (1u, result.first.offset);
  EXPECT_EQ (status::complete, result.second.status);
  EXPECT_EQ (1u, result.second.link);
  ASSERT_FALSE (replies.empty ());
  EXPECT_EQ ('g', replies.back ().second);
}

TEST (LumexPairedReplay, LaterFailureOnADoesNotHideTheFirstFailureOnB)
{
  replies_t replies;
  auto const result = run (replies, 3, 3);

  EXPECT_EQ (device::second, result.first_mismatch);
  EXPECT_EQ (status::byte_mismatch, result.second.status);
  EXPECT_EQ (6u, result.second.sequence);
  EXPECT_EQ (1u, result.second.link);
  EXPECT_EQ (55u, result.second.elapsed_us);
  EXPECT_EQ (status::byte_mismatch, result.first.status);
  EXPECT_EQ (80u, result.first.elapsed_us);
}

TEST (LumexPairedReplay, SimultaneousMismatchesFollowDeviceOrder)
{
  replies_t replies;
  auto const result = run (replies, 2, 3);

  EXPECT_EQ (device::first, result.first_mismatch);
  EXPECT_EQ (status::byte_mismatch, result.first.status);
  EXPECT_EQ (status::byte_mismatch, result.second.status);
  EXPECT_EQ (55u, result.first.elapsed_us);
  EXPECT_EQ (55u, result.second.elapsed_us);
}

TEST (LumexPairedReplay, AnIdleClientRemainsPendingWhileItsPeerFinishes)
{
  auto const trace = steady_device ();
  replies_t replies;
  auto const idle = [] (byte_stream &, tt::virtual_clock const &) {};
  polling_client b ('B', 5, 0, replies);

  auto const result
      = paired::replay_pair ({ trace, true, 0 }, { trace, true, 0 }, idle, b);

  EXPECT_EQ (device::none, result.first_mismatch);
  EXPECT_EQ (status::pending, result.first.status);
  EXPECT_EQ (1u, result.first.sequence);
  EXPECT_EQ (status::complete, result.second.status);
}

TEST (LumexPairedReplay, RejectsAmbiguousOrInvalidInputsBeforeStartingClients)
{
  auto const trace = steady_device ();
  paired::recording_t const known = { trace, true, 0 };
  paired::recording_t const unknown = { trace, false, 0 };
  paired::recording_t const late
      = { trace, true, (std::numeric_limits<std::uint64_t>::max) () };
  auto const start = [] (byte_stream &, tt::virtual_clock const &)
    { FAIL () << "Client started without a valid common timeline"; };

  EXPECT_THROW (paired::replay_pair (unknown, known, start, start),
                std::invalid_argument);
  EXPECT_THROW (paired::replay_pair (known, unknown, start, start),
                std::invalid_argument);
  EXPECT_THROW (paired::replay_pair (known, late, start, start),
                std::overflow_error);
  auto invalid = reconnecting_device ();
  paired::recording_t const other = { invalid, true, 15 };
  invalid.events.back ().link = 1;
  EXPECT_THROW (paired::replay_pair (known, other, start, start),
                std::invalid_argument);
  invalid.events.back ().sequence = 0;
  EXPECT_THROW (paired::replay_pair (other, known, start, start),
                std::invalid_argument);
}
} // namespace
