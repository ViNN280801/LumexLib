// Bounded, offline polling with real elapsed time and simulated device delays.
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <future>
#include <iostream>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#if defined(_WIN32)
#include <winsock2.h>

#include <windows.h>

#include <psapi.h>
#elif defined(__linux__)
#include <dirent.h>
#include <sys/resource.h>
#include <unistd.h>
#endif

#include "lumex/applied/transport/testing/LumexExchangeCapture.hpp"
#include "lumex/applied/transport/testing/LumexMockStream.hpp"
#include "lumex/applied/transport/testing/LumexVirtualClock.hpp"

namespace
{
namespace tr = lumex::applied::transport;
namespace tt = tr::testing;
using ms = std::chrono::milliseconds;
using wall = std::chrono::steady_clock;
using counter = std::uint64_t;
using bytes_t = std::vector<std::uint8_t>;

void
require (bool ok, char const *message)
{
  if (!ok)
    throw std::runtime_error (message);
}

// Keep only counters. Bucket i records wall latencies up to 2^i us.
struct histogram_t
{
  std::array<counter, 48> bins{};
  counter polls = 0;

  void
  add (counter us)
  {
    std::size_t i = 0;
    while ((counter (1) << i) < us && i + 1 < bins.size ())
      ++i;
    ++bins[i];
    ++polls;
  }

  counter
  percentile (unsigned percent) const
  {
    auto rank = (polls * percent + 99) / 100;
    for (std::size_t i = 0; i < bins.size (); ++i)
      {
        if (bins[i] >= rank)
          return counter (1) << i;
        rank -= bins[i];
      }
    return 0;
  }
};

struct timeline_t
{
  asio::io_context context;
  tt::virtual_clock clock;
  histogram_t latency;

  void
  drain ()
  {
    if (context.stopped ())
      context.restart ();
    context.poll ();
  }

  void
  open (tt::mock_stream &mock)
  {
    unsigned calls = 0;
    mock.stream.async_open (
        [&] (std::error_code error)
          {
            require (!error, "open failed");
            ++calls;
          });
    drain ();
    require (calls == 1, "open callback count");
  }

  void
  poll (tt::mock_stream &mock, std::uint8_t value, ms delay)
  {
    auto const start = wall::now ();
    unsigned writes = 0;
    bytes_t const request{ '?', value };
    mock.stream.async_write_all (
        tr::const_bytes_t (request),
        [&] (std::error_code error, std::size_t size)
          {
            require (!error && size == request.size (), "poll write failed");
            ++writes;
          });
    drain ();
    require (writes == 1, "write callback count");

    bytes_t reply (1);
    unsigned reads = 0;
    std::error_code result;
    std::size_t count = 0;
    mock.stream.async_read_some (tr::mutable_bytes_t (reply),
                                 [&] (std::error_code error, std::size_t size)
                                   {
                                     ++reads;
                                     result = error;
                                     count = size;
                                   });
    mock.control.feed_after_on_link (delay, bytes_t{ value });
    ms const deadline (8);
    auto const arrived
        = tt::run_until (context, clock, [&] { return reads != 0; }, deadline);
    require (arrived == (delay <= deadline), "wrong deadline outcome");
    if (!arrived)
      {
        mock.stream.cancel ();
        drain ();
        require (result == tr::error::transport_errc::cancelled && count == 0,
                 "timeout did not cancel read");
      }
    else
      require (!result && count == 1 && reply.front () == value,
               "stale or invalid reply");
    require (reads == 1, "read callback count");
    auto const elapsed
        = std::chrono::duration_cast<std::chrono::microseconds> (wall::now ()
                                                                 - start);
    latency.add (static_cast<counter> (elapsed.count ()));
  }

  void
  cycle (std::uint32_t sample)
  {
    // Reuse the executor and timer source, but bound the mock's write history.
    tt::mock_options_t options;
    options.timers = clock.source ();
    auto mock = tt::make_mock_stream (context.get_executor (), options);
    tt::exchange_options_t limits;
    limits.max_events = 6;
    tt::exchange_capture capture (mock.stream, limits);
    auto const value = static_cast<std::uint8_t> (sample >> 8);
    open (mock);
    poll (mock, value, ms (1 + sample % 7));
    poll (mock, value, ms (9));
    mock.stream.close ();
    drain ();
    capture.detach ();
    auto const trace = capture.snapshot ();
    require (trace.events.size () == 6 && trace.dropped == 0
                 && tt::valid_exchange (trace),
             "incomplete capture");

    // The old reply would arrive one tick into the new link.
    open (mock);
    poll (mock, static_cast<std::uint8_t> (value ^ 0xffu),
          ms (2 + sample % 5));
    mock.stream.close ();
    drain ();
    require (capture.snapshot ().dropped == 0,
             "capture continued after detach");
    require (clock.pending () == 0, "timer left after reconnect");
  }
};

struct usage_t
{
  counter rss_kib = 0;
  counter peak_kib = 0;
  counter cpu_us = 0;
  counter handles = 0;
};

usage_t
measure ()
{
  usage_t usage;
#if defined(_WIN32) && defined(PSAPI_VERSION) && PSAPI_VERSION >= 2
  auto process = GetCurrentProcess ();
  PROCESS_MEMORY_COUNTERS memory{};
  memory.cb = static_cast<DWORD> (sizeof memory);
  FILETIME start{}, end{}, kernel{}, user{};
  DWORD handles = 0;
  require (GetProcessMemoryInfo (process, &memory, memory.cb)
               && GetProcessHandleCount (process, &handles)
               && GetProcessTimes (process, &start, &end, &kernel, &user),
           "process counters unavailable");
  auto const ticks = [] (FILETIME t) -> counter
    { return (counter (t.dwHighDateTime) << 32) | t.dwLowDateTime; };
  usage.cpu_us = (ticks (kernel) + ticks (user)) / 10;
  usage.handles = handles;
  usage.rss_kib = memory.WorkingSetSize / 1024;
  usage.peak_kib = memory.PeakWorkingSetSize / 1024;
#elif defined(__linux__)
  struct rusage stats{};
  counter pages = 0, resident = 0;
  auto const page_size = sysconf (_SC_PAGESIZE);
  require (getrusage (RUSAGE_SELF, &stats) == 0 && page_size > 0
               && (std::ifstream ("/proc/self/statm") >> pages >> resident),
           "process counters unavailable");
  usage.rss_kib = resident * static_cast<counter> (page_size) / 1024;
  usage.peak_kib = static_cast<counter> (stats.ru_maxrss);
  usage.cpu_us = (static_cast<counter> (stats.ru_utime.tv_sec)
                  + static_cast<counter> (stats.ru_stime.tv_sec))
                     * 1000000
                 + static_cast<counter> (stats.ru_utime.tv_usec)
                 + static_cast<counter> (stats.ru_stime.tv_usec);
  DIR *dir = opendir ("/proc/self/fd");
  require (dir != nullptr, "descriptor count unavailable");
  while (auto const *item = readdir (dir))
    if (item->d_name[0] != '.')
      ++usage.handles;
  closedir (dir);
  require (usage.handles > 0, "empty descriptor listing");
  --usage.handles; // Exclude the directory itself.
#endif
  usage.peak_kib = (std::max)(usage.peak_kib, usage.rss_kib);
  return usage;
}

struct limits_t
{
  std::uint32_t seed = 3907;
  ms duration{ 250 };
  counter memory_kib = 1024 * 1024;
  counter disk_bytes = 1024 * 1024;
};

counter
setting (char const *name, counter fallback, counter maximum)
{
  char const *s = std::getenv (name);
  if (!s)
    return fallback;
  counter result = 0;
  for (; *s; ++s)
    {
      require (*s >= '0' && *s <= '9', name);
      result = result * 10 + static_cast<unsigned> (*s - '0');
      require (result <= maximum, name);
    }
  require (result != 0, name);
  return result;
}

// An executor stuck inside poll() cannot run its own watchdog. The monitor
// only reads the completed-cycle counter, never the transport's state.
class watchdog
{
public:
  template <typename OnStall>
  watchdog (ms timeout, OnStall on_stall)
      : thread_ (
            [this, timeout, on_stall]
              {
                std::unique_lock<std::mutex> lock (mutex_);
                counter previous = 0;
                while (!wake_.wait_for (lock, timeout,
                                        [this] { return stopped_; }))
                  {
                    counter now = cycles.load ();
                    if (now == previous)
                      {
                        on_stall (now);
                        return;
                      }
                    previous = now;
                  }
              })
  {
  }

  ~watchdog ()
  {
    {
      std::lock_guard<std::mutex> lock (mutex_);
      stopped_ = true;
    }
    wake_.notify_one ();
    thread_.join ();
  }

  std::atomic<counter> cycles{ 0 };

private:
  std::mutex mutex_;
  std::condition_variable wake_;
  bool stopped_ = false;
  std::thread thread_;
};

// The report is the only generated run data. Keep the cap even if stdout
// goes to a file. There is no per-poll trace on disk.
void
emit (std::ostream &out, counter &remaining, std::string const &line)
{
  require (line.size () + 2 <= remaining, "report disk budget exhausted");
  remaining -= line.size () + 2; // Also reserve CRLF on Windows.
  out << line << std::endl;
  require (out.good (), "report write failed");
}

void
check_memory (usage_t const &sample, counter limit)
{
  require (sample.peak_kib <= limit, "process memory budget exhausted");
}

void
run (limits_t limits)
{
  auto const seed = limits.seed;
  watchdog progress (ms (10000),
                     [seed] (counter cycles)
                       {
                         std::fprintf (
                             stderr, "endurance stalled seed=%u cycle=%llu\n",
                             static_cast<unsigned> (seed),
                             static_cast<unsigned long long> (cycles + 1));
                         std::fflush (stderr);
                         std::_Exit (2);
                       });
  timeline_t line;
  auto const initial = measure ();
  auto const start = wall::now ();
  auto const warmup = start + (std::min)(limits.duration / 4, ms (5000));
  auto const end = start + limits.duration;
  auto measure_at = start;
  auto report_at = start + ms (1000);
  wall::time_point baseline_at{};
  counter baseline = 0;
  auto state = seed;
  try
    {
      check_memory (initial, limits.memory_kib);
      for (;;)
        {
          state = state * 1664525u + 1013904223u;
          line.cycle (state);
          ++progress.cycles;
          auto const now = wall::now ();
          if (now < measure_at && now < end)
            continue;
          auto const sample = measure ();
          check_memory (sample, limits.memory_kib);
          measure_at = now + ms (25);
          if (now >= warmup && !baseline)
            {
              baseline_at = now;
              baseline = sample.rss_kib;
            }
          if (now < report_at && now < end)
            continue;
          auto const seconds
              = std::chrono::duration<double> (now - start).count ();
          auto const &latency = line.latency;
          std::ostringstream row;
          row << "seed=" << seed << " cycles=" << progress.cycles.load ()
              << " elapsed_s=" << seconds
              << " polls_s=" << static_cast<double> (latency.polls) / seconds
              << " p50_us=" << latency.percentile (50)
              << " p95_us=" << latency.percentile (95)
              << " p99_us=" << latency.percentile (99)
              << " cpu_us=" << sample.cpu_us - initial.cpu_us
              << " peak_KiB=" << sample.peak_kib
              << " rss_KiB=" << sample.rss_kib << " rss_KiB_s=";
          if (baseline && baseline_at < now)
            row << (static_cast<double> (sample.rss_kib)
                    - static_cast<double> (baseline))
                       / std::chrono::duration<double> (now - baseline_at)
                             .count ();
          else
            row << "unavailable";
          row << " handles=" << sample.handles
              << " initial_handles=" << initial.handles
              << " pending_timers=" << line.clock.pending ();
          emit (std::cout, limits.disk_bytes, row.str ());
          if (now >= end)
            break;
          report_at = now + ms (1000);
        }
    }
  catch (std::exception const &error)
    {
      FAIL () << "seed=" << seed
              << " completed_cycles=" << progress.cycles.load ()
              << " reason=" << error.what ();
    }
}
} // namespace

TEST (LumexEndurance, Smoke)
{
#if defined(__linux__)                                                        \
    || (defined(_WIN32) && defined(PSAPI_VERSION) && PSAPI_VERSION >= 2)
  run (limits_t{});
#else
  GTEST_SKIP () << "Process counters require Linux or Windows with PSAPI v2";
#endif
}

TEST (LumexEndurance, DISABLED_Long)
{
  limits_t limits;
  limits.duration
      = ms (setting ("LUMEX_ENDURANCE_SECONDS", 60, 604800) * 1000);
  limits.seed = static_cast<std::uint32_t> (
      setting ("LUMEX_ENDURANCE_SEED", 3907, 4294967295u));
  limits.memory_kib
      = setting ("LUMEX_ENDURANCE_MEMORY_MIB", 1024, 1048576) * 1024;
  limits.disk_bytes
      = setting ("LUMEX_ENDURANCE_DISK_KIB", 65536, 1048576) * 1024;
  require (measure ().rss_kib > 0, "process counters unavailable");
  run (limits);
}

TEST (LumexEndurance, GivenRisingPeak_WhenMemoryLimitIsCrossed_ThenStops)
{
  usage_t leak;
  leak.peak_kib = 8192;
  check_memory (leak, 8192);
  leak.peak_kib += 4096;
  EXPECT_THROW (check_memory (leak, 8192), std::runtime_error);
}

TEST (LumexEndurance,
      GivenFullReport_WhenAnotherLineArrives_ThenNoPartialWrite)
{
  std::ostringstream output;
  counter remaining = 4;
  emit (output, remaining, "ok");
  EXPECT_THROW (emit (output, remaining, "over"), std::runtime_error);
  EXPECT_EQ ("ok\n", output.str ());
}

TEST (LumexEndurance,
      GivenStalledExecutor_WhenNoPollCompletes_ThenWatchdogFires)
{
  std::promise<counter> stalled;
  auto result = stalled.get_future ();
  watchdog progress (ms (25), [&] (counter n) { stalled.set_value (n); });
  ASSERT_EQ (std::future_status::ready, result.wait_for (ms (5000)));
  EXPECT_EQ (0u, result.get ());
}

TEST (LumexEndurance,
      GivenWallSamples_WhenReported_ThenPercentilesBoundLatency)
{
  histogram_t samples;
  for (unsigned i = 1; i <= 100; ++i)
    samples.add (i <= 95 ? 4u : 9u);
  EXPECT_EQ (4u, samples.percentile (50));
  EXPECT_EQ (4u, samples.percentile (95));
  EXPECT_EQ (16u, samples.percentile (99));
}
