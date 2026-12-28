// Two workers share the mock clock. Hold a completion open while the
// other worker shuts down the link or expires a previous connection's reply.
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <future>
#include <iostream>
#include <mutex>
#include <sstream>
#include <system_error>
#include <utility>

#include <gtest/gtest.h>

#include "lumex/applied/transport/testing/LumexExchangeCapture.hpp"
#include "lumex/tests/applied/transport/framed/LumexFramedTestSupport.hpp"

namespace
{
using namespace lumex_framed_test;
namespace tt = tr::testing;

struct gate_t
{
  // Only the watchdog uses real time. All transport deadlines use the clock.
  void
  hold ()
  {
    std::unique_lock<std::mutex> lock (mutex);
    entered = true;
    changed.notify_one ();
    if (!changed.wait_for (lock, std::chrono::seconds (5),
                           [this] { return released; }))
      timed_out = true;
  }

  template <typename Action>
  void
  during_completion (Action action)
  {
    std::unique_lock<std::mutex> lock (mutex);
    if (changed.wait_for (lock, std::chrono::seconds (5),
                          [this] { return entered; }))
      {
        lock.unlock ();
        action ();
        lock.lock ();
      }
    else
      timed_out = true;
    released = true;
    changed.notify_one ();
  }

  std::mutex mutex;
  std::condition_variable changed;
  bool entered = false;
  bool released = false;
  bool timed_out = false;
};

struct journal_t
{
  void
  note (char const *name)
  {
    std::lock_guard<std::mutex> lock (mutex);
    order << ' ' << name;
  }

  std::mutex mutex;
  std::ostringstream order;
};

// Keep counts per operation, so a duplicate cannot hide a missing callback.
// Read results only after both workers return.
struct token_t
{
  journal_t &journal;
  char const *name;
  seen &result;
  gate_t *gate;

  void
  record (std::error_code error, bytes_t data, std::uint8_t report) const
  {
    {
      std::lock_guard<std::mutex> lock (journal.mutex);
      journal.order << ' ' << name << '(' << error.value () << ')';
      if (++result.calls != 1)
        return;
      result.error = error;
      result.frame = std::move (data);
      result.report_id = report;
    }
    if (gate)
      gate->hold ();
  }

  void
  operator() (std::error_code error) const
  {
    record (error, {}, 0);
  }

  void
  operator() (std::error_code error, tr::framed::frame_t frame) const
  {
    record (error, std::move (frame), 0);
  }

  void
  operator() (std::error_code error, tr::datagram::message_t message) const
  {
    record (error, std::move (message.payload), message.report_id);
  }
};

struct stream_t
{
  stream_t (tr::executor_type const &executor, tt::mock_options_t const &opts)
      : mock (tt::make_mock_stream (executor, opts)),
        link (std::move (mock.stream), delimiter_case::make (32))
  {
  }

  void
  after (ms delay, std::uint8_t value)
  {
    mock.control.feed_after_on_link (delay, bytes_t{ value, '\r', '\n' });
  }

  std::uint8_t const report = 0;
  tt::mock_stream mock;
  tr::framed::framed_stream<delimiter_case::codec_t> link;
};

struct datagram_t
{
  datagram_t (tr::executor_type const &executor,
              tt::mock_options_t const &opts)
      : mock (tt::make_mock_datagram (executor, opts)),
        link (std::move (mock.transport), delimiter_case::make (32))
  {
  }

  void
  after (ms delay, std::uint8_t value)
  {
    tr::datagram::message_t message;
    message.report_id = report;
    message.payload = bytes_t{ value, '\r', '\n' };
    mock.control.deliver_after_on_link (delay, message);
  }

  std::uint8_t const report = 7;
  tt::mock_datagram mock;
  tr::framed::framed_datagram<delimiter_case::codec_t> link;
};

void
drain (asio::io_context &context)
{
  if (context.stopped ())
    context.restart ();
  auto worker = std::async (std::launch::async, [&] { context.run (); });
  context.run ();
  worker.get ();
}

template <typename Device>
void
exercise (journal_t &journal, std::uint32_t seed, bool close, bool completed)
{
  asio::io_context context;
  tt::virtual_clock clock;
  tt::mock_options_t options;
  options.timers = clock.source ();
  Device left (context.get_executor (), options);
  Device right (context.get_executor (), options);
  tt::exchange_options_t limits;
  limits.copy_payload = true;
  tt::exchange_capture capture (left.link.transport (), limits);
  tt::exchange_capture peer (right.link.transport (), limits);
  seen a, b, first, queued, other, reopened, second, fresh;
  left.link.transport ().async_open (token_t{ journal, "open.L", a, nullptr });
  right.link.transport ().async_open (
      token_t{ journal, "open.R", b, nullptr });
  drain (context);
  ASSERT_TRUE (left.link.is_open ());
  ASSERT_TRUE (right.link.is_open ());

  gate_t shutdown;
  left.link.async_read_frame (
      token_t{ journal, "first.L", first, completed ? &shutdown : nullptr });
  left.link.async_read_frame (token_t{ journal, "queued.L", queued, nullptr });
  right.link.async_read_frame (
      token_t{ journal, "first.R", other, completed ? nullptr : &shutdown });
  auto const sample = noise (1, seed).front ();
  ms const lag (2 + sample % 19);
  left.after (lag + ms (1), 'X');
  if (completed)
    left.after (ms (1), 'L');
  right.after (ms (1), 'R');
  drain (context);
  ASSERT_EQ (clock.pending (), completed ? 3u : 2u);

  // With no left reply, hold the peer callback instead. Both left reads
  // must then be pending when the second worker cancels or closes them.
  asio::post (context,
              [&]
                {
                  shutdown.during_completion (
                      [&]
                        {
                          journal.note ("detach");
                          capture.detach ();
                          if (close)
                            {
                              journal.note ("close");
                              left.link.close ();
                            }
                          else
                            {
                              journal.note ("cancel");
                              left.link.cancel ();
                            }
                        });
                });
  clock.advance (ms (1));
  drain (context);
  ASSERT_FALSE (shutdown.timed_out);
  EXPECT_EQ (first.calls, 1);
  EXPECT_EQ (queued.calls, 1);
  EXPECT_EQ (queued.error, tr::error::transport_errc::cancelled);
  if (completed)
    {
      EXPECT_FALSE (first.error);
      EXPECT_EQ (first.frame, bytes_t{ 'L' });
      EXPECT_EQ (first.report_id, left.report);
    }
  else
    {
      EXPECT_EQ (first.error, tr::error::transport_errc::cancelled);
    }
  EXPECT_EQ (other.report_id, right.report);
  EXPECT_EQ (other.frame, bytes_t{ 'R' });
  EXPECT_TRUE (right.link.is_open ());
  EXPECT_EQ (left.link.is_open (), !close);
  if (!close)
    {
      left.link.close ();
      drain (context);
    }

  // Overlap reconnect with the stale timer and a fresh peer reply.
  gate_t reconnect;
  right.link.async_read_frame (
      token_t{ journal, "second.R", second, nullptr });
  right.after (lag, 'S');
  left.link.transport ().async_open (
      token_t{ journal, "reopen.L", reopened, &reconnect });
  asio::post (context,
              [&]
                {
                  reconnect.during_completion (
                      [&]
                        {
                          journal.note ("expire");
                          clock.advance (lag);
                        });
                });
  drain (context);
  ASSERT_FALSE (reconnect.timed_out);
  ASSERT_FALSE (reopened.error);
  ASSERT_TRUE (left.link.is_open ());
  EXPECT_EQ (second.report_id, right.report);
  EXPECT_EQ (second.frame, bytes_t{ 'S' });

  left.link.async_read_frame (token_t{ journal, "fresh.L", fresh, nullptr });
  drain (context);
  EXPECT_EQ (fresh.calls, 0);
  auto const value = static_cast<std::uint8_t> ('a' + sample % 26);
  left.after (ms (1), value);
  drain (context);
  clock.advance (ms (1));
  drain (context);
  EXPECT_EQ (fresh.frame, bytes_t{ value });
  EXPECT_EQ (fresh.report_id, left.report);
  left.link.close ();
  right.link.close ();
  drain (context);
  clock.advance (std::chrono::hours (1));
  drain (context);

  for (auto const *operation :
       { &a, &b, &first, &queued, &other, &reopened, &second, &fresh })
    EXPECT_EQ (operation->calls, 1);
  for (auto const *success : { &a, &b, &other, &reopened, &second, &fresh })
    EXPECT_FALSE (success->error);
  EXPECT_EQ (clock.pending (), 0u);
  context.restart ();
  EXPECT_EQ (context.poll (), 0u);

  auto const trace = capture.snapshot ();
  EXPECT_EQ (trace.dropped, 0u);
  ASSERT_EQ (trace.events.size (), completed ? 2u : 1u);
  EXPECT_EQ (trace.events.front ().kind, tt::exchange_kind::open);
  if (completed)
    {
      EXPECT_EQ (trace.events.back ().kind, tt::exchange_kind::read);
      EXPECT_EQ (trace.events.back ().bytes, (bytes_t{ 'L', '\r', '\n' }));
    }
  auto const active = peer.snapshot ();
  EXPECT_EQ (active.dropped, 0u);
  ASSERT_GE (active.events.size (), 3u);
  EXPECT_EQ (active.events[1].bytes, (bytes_t{ 'R', '\r', '\n' }));
  EXPECT_EQ (active.events[2].bytes, (bytes_t{ 'S', '\r', '\n' }));
}

template <typename Device>
void
run_cases ()
{
  for (auto seed : { 17u, 3907u, 5821u })
    for (bool close : { false, true })
      for (bool completed : { false, true })
        {
          journal_t journal;
          SCOPED_TRACE (::testing::Message ()
                        << "seed=" << seed << " close=" << close
                        << " completed=" << completed);
          exercise<Device> (journal, seed, close, completed);
          std::cout << "seed=" << seed << " close=" << close
                    << " completed=" << completed
                    << " order=" << journal.order.str () << std::endl;
          if (::testing::Test::HasFailure ())
            return;
        }
}
} // namespace

TEST (LumexFramedConcurrentShutdown, Stream) { run_cases<stream_t> (); }

TEST (LumexFramedConcurrentShutdown, Datagram) { run_cases<datagram_t> (); }
