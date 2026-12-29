// The transport matrix itself: every cell is registered once, named by the
// letters of its device and layer, its transport and its behaviour, and the
// datagram layer leaves out exactly the kinds without a datagram meaning.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/tests/applied/transport/matrix/LumexTransportMatrixSupport.hpp"

namespace
{
namespace mx = lumex_matrix_test;

// The layers of the device tables with a wire form of their own: 20 on a
// stream (one of them a layer of the matrix that reads replies of device L,
// one the table of device I over COBS), one on a datagram transport.
std::size_t const kstream_layers = 20;
std::size_t const kdatagram_layers = 1;

bool
is_kind (std::string const &name)
{
  std::vector<mx::behavior_kind> const kinds
      = lumex::applied::transport::testing::all_behavior_kinds ();
  for (std::size_t i = 0; i < kinds.size (); ++i)
    if (name
        == lumex::applied::transport::testing::behavior_kind_name (kinds[i]))
      return true;
  return false;
}

// device_<letter>.<letter>.<stream|datagram>.<kind>
bool
is_cell_name (std::string const &name)
{
  if (name.size () < 12 || name.compare (0, 7, "device_") != 0)
    return false;
  if (name[7] < 'a' || name[7] > 'm' || name[8] != '.' || name[9] < 'a'
      || name[9] > 'z' || name[10] != '.')
    return false;
  std::string const rest = name.substr (11);
  std::string kind;
  if (rest.compare (0, 7, "stream.") == 0)
    kind = rest.substr (7);
  else if (rest.compare (0, 9, "datagram.") == 0)
    kind = rest.substr (9);
  else
    return false;
  return is_kind (kind);
}
} // namespace

TEST (LumexTransportMatrix, ThreadedDriver_DrainsRepliesBeforeTimeout)
{
  std::mutex mutex;
  std::condition_variable ready;
  int arrived = 0;
  std::atomic<bool> overlapped (true);
  std::atomic<bool> delivered (false);
  std::atomic<bool> timed_out (false);
  mx::driver_t driver (true);
  mx::tr::testing::virtual_clock clock;
  auto const executor = driver.executor ();
  auto const start = clock.now ();
  auto timer = clock.source ().make_timer (executor);
  timer.async_wait_for (mx::ms (10), [&timed_out] (std::error_code error)
                          { timed_out.store (!error); });

  // Require four handlers in flight. One is descheduled while handling a
  // reply and posts its completion after the other workers have gone idle.
  for (int i = 0; i < 4; ++i)
    asio::post (executor,
                [&, i] ()
                  {
                    std::unique_lock<std::mutex> lock (mutex);
                    ++arrived;
                    ready.notify_all ();
                    if (!ready.wait_for (lock, std::chrono::seconds (1),
                                         [&arrived] ()
                                           { return arrived == 4; }))
                      overlapped.store (false);
                    lock.unlock ();
                    if (i == 0)
                      {
                        std::this_thread::sleep_for (mx::ms (120));
                        asio::post (executor, [&delivered] ()
                                      { delivered.store (true); });
                      }
                  });
  bool const done = driver.run_until (
      clock, [&delivered] () { return delivered.load (); }, mx::ms (1000));
  driver.stop ();
  EXPECT_EQ (arrived, 4);
  EXPECT_TRUE (overlapped.load ());
  EXPECT_TRUE (done);
  EXPECT_FALSE (timed_out.load ());
  EXPECT_EQ (clock.now (), start);
}

TEST (LumexTransportMatrix, ThreadedDriver_StopsBetweenFractionalExpiries)
{
  using us = std::chrono::microseconds;
  std::atomic<bool> first (false);
  std::atomic<bool> second (false);
  mx::driver_t driver (true);
  mx::tr::testing::virtual_clock clock;
  auto const start = clock.now ();
  auto early = clock.source ().make_timer (driver.executor ());
  auto late = clock.source ().make_timer (driver.executor ());
  early.async_wait_until (start + us (500), [&first] (std::error_code error)
                            { first.store (!error); });
  late.async_wait_until (start + us (1250), [&second] (std::error_code error)
                           { second.store (!error); });
  auto const done = [&second] () { return second.load (); };

  // Rounding the remaining 500 microseconds up would fire both waits.
  EXPECT_FALSE (driver.run_until (clock, done, mx::ms (1)));
  EXPECT_TRUE (first.load ());
  EXPECT_FALSE (second.load ());
  EXPECT_EQ (clock.now (), start + mx::ms (1));
  EXPECT_EQ (clock.pending (), 1u);
  EXPECT_EQ (clock.next_expiry (), start + us (1250));
  EXPECT_TRUE (driver.run_until (clock, done, mx::ms (1)));
  EXPECT_EQ (clock.now (), start + us (1250));
  EXPECT_EQ (clock.pending (), 0u);
}

TEST (LumexTransportMatrix, ThreadedDriver_SaturatesAtClockMaximum)
{
  std::atomic<bool> fired (false);
  mx::driver_t driver (true);
  auto const end = mx::tr::timing::time_point_t::max ();
  auto const start = end - std::chrono::microseconds (500);
  mx::tr::testing::virtual_clock clock (start);
  auto const never = [] () { return false; };
  EXPECT_FALSE (driver.run_until (clock, never, mx::ms (-1)));
  EXPECT_EQ (clock.now (), start);
  EXPECT_FALSE (driver.run_until (clock, never, mx::ms (1)));
  EXPECT_EQ (clock.now (), end);
  EXPECT_EQ (clock.pending (), 0u);

  // At the maximum, a due wait and an empty queue have the same next_expiry.
  auto timer = clock.source ().make_timer (driver.executor ());
  timer.async_wait_until (end, [&fired] (std::error_code error)
                            { fired.store (!error); });
  EXPECT_TRUE (driver.run_until (
      clock, [&fired] () { return fired.load (); }, mx::ms (0)));
  EXPECT_EQ (clock.pending (), 0u);
  EXPECT_FALSE (driver.run_until (clock, never, mx::ms (0)));
  EXPECT_EQ (clock.now (), end);
}

TEST (LumexTransportMatrix, Matrix_EveryCellIsNamedByLettersOnce)
{
  std::vector<std::string> names = mx::registered_cells ();
  std::size_t threaded = 0;
  for (std::size_t i = 0; i < names.size (); ++i)
    {
      std::string name = names[i];
      if (name.compare (0, 8, "threads.") == 0)
        {
          ++threaded;
          name = name.substr (8);
        }
      EXPECT_TRUE (is_cell_name (name)) << names[i];
    }
  std::sort (names.begin (), names.end ());
  EXPECT_TRUE (std::adjacent_find (names.begin (), names.end ())
               == names.end ());
  std::size_t const kinds = mx::kinds_for (false).size ();
  std::size_t const datagram_kinds = mx::kinds_for (true).size ();
  EXPECT_EQ (kinds, 18u);
  EXPECT_EQ (datagram_kinds, 16u);
  EXPECT_EQ (names.size () - threaded,
             kstream_layers * kinds + kdatagram_layers * datagram_kinds);
  // The subset for the thread sanitizer: one stream and one datagram layer.
  EXPECT_EQ (threaded, kinds + datagram_kinds);
}

TEST (LumexTransportMatrix, Matrix_DatagramLeavesOutTheStreamOnlyKinds)
{
  std::vector<mx::behavior_kind> const kinds = mx::kinds_for (true);
  EXPECT_TRUE (
      std::find (kinds.begin (), kinds.end (), mx::behavior_kind::zero_read)
      == kinds.end ());
  EXPECT_TRUE (
      std::find (kinds.begin (), kinds.end (), mx::behavior_kind::fragmented)
      == kinds.end ());
  EXPECT_TRUE (std::find (kinds.begin (), kinds.end (),
                          mx::behavior_kind::partial_then_frozen)
               != kinds.end ());
}
