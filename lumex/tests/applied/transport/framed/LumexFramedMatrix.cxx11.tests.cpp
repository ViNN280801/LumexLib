// Reopen one of two devices sharing a clock before its old reply is due.
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <memory>
#include <system_error>
#include <utility>

#include <gtest/gtest.h>
#if defined(_WIN32)
// Asio needs Winsock 2 before windows.h can include Winsock 1.
#include <winsock2.h>

#include <windows.h>

// MinGW's psapi.h requires the Windows types above.
#include <psapi.h>
#elif defined(__linux__)
#include <sys/resource.h>
#endif

#include "lumex/applied/transport/LumexTransport"
#include "lumex/applied/transport/testing/LumexExchangeRecorder.hpp"
#include "lumex/tests/applied/transport/framed/LumexFramedTestSupport.hpp"

namespace
{
using namespace lumex_framed_test;
namespace tt = tr::testing;
using medium = tt::exchange_medium;
using us = std::chrono::microseconds;

std::uint64_t
peak_kib ()
{
#if defined(_WIN32) && defined(PSAPI_VERSION) && PSAPI_VERSION >= 2
  PROCESS_MEMORY_COUNTERS counters{};
  counters.cb = static_cast<DWORD> (sizeof counters);
  if (GetProcessMemoryInfo (GetCurrentProcess (), &counters, counters.cb))
    return counters.PeakWorkingSetSize / 1024;
#elif defined(__linux__)
  struct rusage usage{};
  if (getrusage (RUSAGE_SELF, &usage) == 0 && usage.ru_maxrss > 0)
    return static_cast<std::uint64_t> (usage.ru_maxrss);
#endif
  return 0;
}

// Copies of one completion token share one observation. A duplicate must
// never cancel out a missing callback in the outstanding count.
struct completion_t
{
  explicit completion_t (int &pending) : outstanding (pending)
  {
    ++outstanding;
  }

  void
  operator() (std::error_code error) const
  {
    if (++result->calls == 1)
      --outstanding;
    else
      ADD_FAILURE () << "Duplicate callback";
    result->error = error;
  }

  void
  operator() (std::error_code error, tr::framed::frame_t frame) const
  {
    result->frame = std::move (frame);
    (*this) (error);
  }

  void
  operator() (std::error_code error, tr::datagram::message_t message) const
  {
    result->report_id = message.report_id;
    (*this) (error, std::move (message.payload));
  }

  int &outstanding;
  std::shared_ptr<seen> result = std::make_shared<seen> ();
};

struct timeline_t
{
  void
  advance (ms by = ms (0))
  {
    auto const until = clock.now () + by;
    tt::run_until (context, clock, [] { return false; }, by);
    EXPECT_EQ (clock.now (), until);
  }

  int outstanding = 0;
  asio::io_context context;
  tt::virtual_clock clock;
};

struct stream_t
{
  stream_t (tr::executor_type const &executor,
            tt::mock_options_t const &options)
      : mock (tt::make_mock_stream (executor, options)),
        link (std::move (mock.stream), delimiter_case::make (32))
  {
  }

  void
  request (completion_t sent)
  {
    link.async_write_frame (tr::const_bytes_t (query), sent);
  }

  void
  reply (ms delay, bytes_t const &bytes)
  {
    mock.control.feed_after_on_link (delay, bytes);
  }

  void
  partial (ms delay, std::uint8_t value)
  {
    mock.control.feed (bytes_t{ value, '\r' });
    reply (delay, bytes_t{ '\n' });
  }

  bytes_t const query{ '?' };
  int const report_id = -1;
  tt::mock_stream mock;
  tr::framed::framed_stream<delimiter_case::codec_t> link;
};

struct datagram_t
{
  datagram_t (tr::executor_type const &executor,
              tt::mock_options_t const &options)
      : mock (tt::make_mock_datagram (executor, options)),
        link (std::move (mock.transport), delimiter_case::make (32))
  {
  }

  void
  request (completion_t sent)
  {
    link.async_write_frame (static_cast<std::uint8_t> (report_id),
                            tr::const_bytes_t (query), sent);
  }

  void
  reply (ms delay, bytes_t const &bytes)
  {
    tr::datagram::message_t message;
    message.report_id = static_cast<std::uint8_t> (report_id);
    message.payload = bytes;
    mock.control.deliver_after_on_link (delay, message);
  }

  void
  partial (ms delay, std::uint8_t value)
  {
    reply (ms (0), bytes_t{ '!', '\r' });
    reply (delay, bytes_t{ value, '\r', '\n' });
  }

  bytes_t const query{ '?' };
  int const report_id = 7;
  tt::mock_datagram mock;
  tr::framed::framed_datagram<delimiter_case::codec_t> link;
};

template <typename Channel>
void
cycle (timeline_t &line, tt::exchange_recorder &recording, std::size_t number,
       std::uint8_t sample)
{
  tt::mock_options_t options;
  options.timers = line.clock.source ();
  Channel left (line.context.get_executor (), options);
  Channel right (line.context.get_executor (), options);
  completion_t a (line.outstanding), b (line.outstanding);
  left.link.transport ().async_open (a);
  right.link.transport ().async_open (b);
  line.advance ();
  ASSERT_EQ (line.outstanding, 0);
  ASSERT_FALSE (a.result->error);
  ASSERT_FALSE (b.result->error);

  completion_t sent_a (line.outstanding), sent_b (line.outstanding);
  left.request (sent_a);
  right.request (sent_b);
  completion_t silent (line.outstanding), normal (line.outstanding);
  left.link.async_read_frame (silent);
  right.link.async_read_frame (normal);
  line.advance ();
  ASSERT_EQ (sent_a.result->calls, 1);
  ASSERT_EQ (sent_b.result->calls, 1);
  ASSERT_FALSE (sent_a.result->error);
  ASSERT_FALSE (sent_b.result->error);
  ASSERT_EQ (line.outstanding, 2);

  right.reply (ms (0), bytes_t{ 'R', '\r', '\n' });
  line.advance (ms (100));
  ASSERT_EQ (normal.result->calls, 1);
  ASSERT_FALSE (normal.result->error);
  ASSERT_EQ (normal.result->frame, bytes_t{ 'R' });
  ASSERT_EQ (silent.result->calls, 0);
  left.link.cancel ();
  line.advance ();
  ASSERT_EQ (silent.result->calls, 1);
  ASSERT_EQ (silent.result->error, tr::error::transport_errc::cancelled);
  ms const delay (3 + sample % 31);
  left.reply (delay - ms (1), bytes_t{ 'X', '\r', '\n' });
  left.link.close ();
  line.advance ();

  completion_t reopened (line.outstanding);
  left.link.transport ().async_open (reopened);
  line.advance ();
  ASSERT_EQ (reopened.result->calls, 1);
  ASSERT_FALSE (reopened.result->error);
  completion_t retry (line.outstanding), fresh (line.outstanding);
  left.request (retry);
  left.link.async_read_frame (fresh);
  line.advance ();
  ASSERT_EQ (retry.result->calls, 1);
  ASSERT_FALSE (retry.result->error);

  // The previous generation's reply is due one tick before the new one.
  auto const value = static_cast<std::uint8_t> ('a' + sample % 26);
  left.partial (delay, value);
  line.advance (delay - ms (1));
  ASSERT_EQ (fresh.result->calls, 0);
  ASSERT_EQ (left.link.statistics ().bytes_in, 2u);
  ASSERT_EQ (left.link.statistics ().errors_of (framing_errc::truncated),
             left.report_id < 0 ? 0u : 1u);
  line.advance (ms (1));
  ASSERT_EQ (fresh.result->calls, 1);
  ASSERT_FALSE (fresh.result->error);
  ASSERT_EQ (fresh.result->frame, bytes_t{ value });
  if (left.report_id >= 0)
    {
      ASSERT_EQ (fresh.result->report_id, left.report_id);
      ASSERT_EQ (normal.result->report_id, right.report_id);
    }

  auto const elapsed = std::chrono::duration_cast<us> (
      line.clock.now () - tr::timing::time_point_t ());
  ASSERT_EQ (recording.record (static_cast<std::uint64_t> (elapsed.count ()),
                               2 * number, tt::exchange_kind::read,
                               fresh.result->frame, {}, false, left.report_id),
             number <= 8);
  left.link.close ();
  right.link.close ();
  line.advance ();
  EXPECT_EQ (line.outstanding, 0);
  EXPECT_EQ (line.clock.pending (), 0u);
}

template <typename Channel>
void
run_matrix (medium kind, std::uint32_t seed, std::size_t rounds)
{
  auto const start = clock_type::now ();
  timeline_t line;
  tt::exchange_options_t limits;
  limits.copy_payload = true;
  limits.max_events = kind == medium::stream ? 16 : 8;
  limits.max_payload_bytes = kind == medium::stream ? 8 : 16;
  tt::exchange_recorder recording (kind, limits);
  std::cout << "matrix seed=" << seed << " rounds=" << rounds << std::endl;
  std::size_t finished = 0;
  for (std::size_t i = 1; i <= rounds; ++i)
    {
      SCOPED_TRACE (::testing::Message ()
                    << "seed=" << seed << " cycle=" << i);
      auto const sample = noise (1, seed + static_cast<std::uint32_t> (i));
      cycle<Channel> (line, recording, i, sample.front ());
      line.advance (std::chrono::hours (1));
      if (::testing::Test::HasFailure ())
        break;
      EXPECT_EQ (line.clock.pending (), 0u);
      EXPECT_EQ (line.outstanding, 0);
      auto const trace = recording.snapshot ();
      auto const retained = (std::min)(i, std::size_t (8));
      EXPECT_EQ (trace.events.size (), retained);
      EXPECT_EQ (trace.dropped, i - retained);
      std::size_t bytes = 0;
      for (auto const &event : trace.events)
        bytes += event.bytes.size ();
      EXPECT_EQ (bytes, retained);
      if (::testing::Test::HasFailure ())
        break;
      ++finished;
    }
  auto const elapsed
      = std::chrono::duration_cast<us> (clock_type::now () - start);
  auto const peak = peak_kib ();
  std::cout << "seed=" << seed << " cycles=" << finished << "/" << rounds
            << " elapsed_us=" << elapsed.count () << " process_peak_KiB=";
  if (peak)
    std::cout << peak;
  else
    std::cout << "unavailable";
  std::cout << " outstanding_callbacks=" << line.outstanding
            << " pending_timers=" << line.clock.pending ()
            << " first_failure_cycle=";
  if (finished == rounds)
    std::cout << "none";
  else
    std::cout << finished + 1;
  std::cout << '\n';
}
} // namespace

TEST (LumexFramedMatrix, Quick_Stream)
{
  run_matrix<stream_t> (medium::stream, 17, 1);
}

TEST (LumexFramedMatrix, Quick_Datagram)
{
  run_matrix<datagram_t> (medium::datagram, 17, 1);
}

TEST (LumexFramedMatrix, Stress_Stream)
{
  run_matrix<stream_t> (medium::stream, 3907, 1024);
}

TEST (LumexFramedMatrix, Stress_Datagram)
{
  run_matrix<datagram_t> (medium::datagram, 5821, 1024);
}
