// One process measures one engine, workload and thread count.
#include <algorithm>
#include <atomic>
#include <barrier>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

#include "adapter_folly.hpp"
#include "lumex/core/hazard_pointer/LumexHazardPointer"

namespace
{
namespace hp = lumex::core::hazard_pointer;
using clock_type = std::chrono::steady_clock;
using count_type = std::uint64_t;
using namespace std::chrono_literals;

struct lumex_adapter_t
{
  template <class Node> using base = hp::hazard_pointer_obj_base<Node>;
  static void
  initialize ()
  {
  }
  static auto
  make ()
  {
    return hp::make_hazard_pointer ();
  }
  static void
  cleanup ()
  {
    hp::clean_up ();
  }
};

void
require (bool condition, const char *message)
{
  if (!condition)
    {
      std::cerr << message << '\n';
      std::exit (EXIT_FAILURE);
    }
}

// The intrusive bases differ in size. Place the read in the same half of
// the same cache line and make identical requests of the allocator.
template <class Engine, bool Tracked = false>
struct alignas (64) node_t : Engine::template base<node_t<Engine, Tracked>>
{
  explicit node_t (count_type n) : value (n) {}

  ~node_t ()
  {
    if constexpr (Tracked)
      {
        if (value == 0)
          pinned_destroyed.store (true, std::memory_order_relaxed);
        destroyed.fetch_add (1, std::memory_order_relaxed);
      }
  }

  alignas (32) const count_type value;
  static inline std::atomic<count_type> destroyed{ 0 };
  static inline std::atomic<bool> pinned_destroyed{ false };
};

template <class Engine>
void
check_adapter ()
{
  using node = node_t<Engine, true>;
  static_assert (sizeof (node) == 64 && sizeof (node_t<Engine>) == 64);
  Engine::initialize ();
  std::atomic<node *> source{ nullptr };
  auto holder = Engine::make ();
  require (!holder.protect (source), "non-null protection of empty source");

  source.store (new node (0));
  auto *p = holder.protect (source);
  require (p == source.load (), "protected the wrong node");
  require (reinterpret_cast<std::uintptr_t> (&p->value) % 64 == 32,
           "unexpected payload offset");

  std::thread remover (
      [&]
        {
          source.exchange (nullptr)->retire ();
          for (int i = 1; i <= 4096; ++i)
            (new node (i))->retire ();
          Engine::cleanup ();
        });
  remover.join ();
  require (!node::pinned_destroyed && node::destroyed == 4096,
           "protected or unprotected reclamation failed");
  require (p->value == 0, "payload changed while protected");
  holder.reset_protection ();
  Engine::cleanup ();
  require (node::pinned_destroyed && node::destroyed == 4097,
           "cleanup after reset failed");

  source.store (new node (1));
  {
    auto fresh = Engine::make ();
    require (fresh.protect (source) == source.load (), "wrong fresh holder");
    source.exchange (nullptr)->retire ();
    Engine::cleanup ();
    require (node::destroyed == 4097, "fresh holder lost protection");
  }
  Engine::cleanup ();
  require (node::destroyed == 4098, "cleanup after destruction failed");
}

count_type
ns (clock_type::duration d)
{
  return std::chrono::duration_cast<std::chrono::nanoseconds> (d).count ();
}

template <class Engine>
count_type
drain ()
{
  auto start = clock_type::now ();
  Engine::cleanup ();
  return ns (clock_type::now () - start);
}

struct result_t
{
  count_type operations = 0;
  count_type checksum = 0;
  count_type elapsed = 0;

  bool
  valid_checksum (bool writer) const
  {
    return writer ? checksum >= operations : checksum == operations;
  }
};

template <class Engine>
void
read_workload (bool reuse, int readers, int writer_hz, int window_ms)
{
  using node = node_t<Engine>;
  alignas (64) std::atomic<node *> source{ new node (1) };
  alignas (64) clock_type::time_point start;
  const int participants = readers + (writer_hz != 0);
  std::barrier phase (participants,
                      [&] () noexcept { start = clock_type::now (); });
  std::vector<result_t> warmup (participants);
  std::vector<result_t> results (participants);
  std::vector<std::thread> workers;
  count_type cleanup = 0;

  auto run = [&] (int index, auto operation)
    {
      phase.arrive_and_wait ();
      auto warm = operation (start + 50ms);
      phase.arrive_and_wait ();
      if (index == readers)
        Engine::cleanup ();
      phase.arrive_and_wait ();
      auto measured
          = operation (start + std::chrono::milliseconds (window_ms));
      phase.arrive_and_wait ();
      // No remaining hazard records protect a node. Keep the last live node
      // out of the deferred list and run cleanup on the writer before exit.
      if (index == readers)
        cleanup = drain<Engine> ();
      phase.arrive_and_wait ();
      warmup[index] = warm;
      results[index] = measured;
    };

  auto reader = [&] (int index, auto read)
    {
      run (index,
           [&] (clock_type::time_point deadline)
             {
               result_t result;
               auto now = clock_type::now ();
               while (now < deadline)
                 {
                   for (int i = 0; i < 256; ++i)
                     result.checksum += read ();
                   result.operations += 256;
                   now = clock_type::now ();
                 }
               result.elapsed = ns (now - start);
               return result;
             });
    };

  for (int i = 0; i < readers; ++i)
    workers.emplace_back (
        [&, i]
          {
            if (reuse)
              {
                auto holder = Engine::make ();
                reader (i,
                        [&]
                          {
                            auto value = holder.protect (source)->value;
                            holder.reset_protection ();
                            return value;
                          });
              }
            else
              reader (i,
                      [&]
                        {
                          auto holder = Engine::make ();
                          return holder.protect (source)->value;
                        });
          });

  if (writer_hz)
    workers.emplace_back (
        [&]
          {
            auto period = 1000000000ns / writer_hz;
            run (readers,
                 [&] (clock_type::time_point deadline)
                   {
                     result_t result;
                     auto next = start;
                     auto now = clock_type::now ();
                     while (now < deadline)
                       {
                         if (now >= next)
                           {
                             // Skip missed slots instead of issuing catch-up
                             // bursts.
                             next += (1 + (now - next) / period) * period;
                             auto *fresh = new node (++result.operations);
                             source
                                 .exchange (fresh, std::memory_order_acq_rel)
                                 ->retire ();
                           }
                         now = clock_type::now ();
                       }
                     result.elapsed = ns (now - start);
                     return result;
                   });
          });

  for (auto &worker : workers)
    worker.join ();
  delete source.load ();

  result_t total;
  for (int i = 0; i < participants; ++i)
    {
      auto const &r = results[i];
      require (r.operations > 0, "a worker did no measured work");
      total.elapsed = std::max (total.elapsed, r.elapsed);
      if (i < readers)
        {
          require (!warmup[i].operations
                       || warmup[i].valid_checksum (writer_hz != 0),
                   "invalid warm-up checksum");
          require (r.valid_checksum (writer_hz != 0),
                   "invalid measured checksum");
          total.operations += r.operations;
          total.checksum += r.checksum;
        }
    }

  std::cout << "operations=" << total.operations
            << " elapsed_ns=" << total.elapsed
            << " checksum=" << total.checksum
            << " writes=" << (writer_hz ? results.back ().operations : 0)
            << " cleanup_ns=" << cleanup << '\n';
}

// The nearest-rank definition keeps p99.9 and p99.99 on actual samples.
constexpr std::size_t
sample_index (std::size_t length, count_type basis_points)
{
  return static_cast<std::size_t> ((length * basis_points - 1) / 10000);
}

static_assert (sample_index (10000000, 9999) == 9998999);

count_type
quantile (std::vector<count_type> const &sorted, std::size_t basis_points)
{
  return sorted[sample_index (sorted.size (), basis_points)];
}

template <class Engine, bool Tracked>
void
warm_up ()
{
  using node = node_t<Engine, Tracked>;
  for (int i = 1; i <= 4096; ++i)
    (new node (i))->retire ();
  Engine::cleanup ();
  if constexpr (Tracked)
    {
      require (node::destroyed == 4096, "incomplete warm-up cleanup");
      node::destroyed = 0;
    }
}

template <class Engine>
void
retire_workload (count_type samples, bool latency)
{
  using node = node_t<Engine>;
  warm_up<Engine, false> ();
  if (!latency)
    {
      auto start = clock_type::now ();
      for (count_type i = 1; i <= samples; ++i)
        (new node (i))->retire ();
      auto elapsed = ns (clock_type::now () - start);
      auto cleanup = drain<Engine> ();
      std::cout << "operations=" << samples << " elapsed_ns=" << elapsed
                << " cleanup_ns=" << cleanup << '\n';
      return;
    }

  std::vector<count_type> clock_cost (4096);
  for (auto &cost : clock_cost)
    {
      auto start = clock_type::now ();
      cost = ns (clock_type::now () - start);
    }

  std::vector<count_type> times (samples);
  count_type sum = 0;
  for (count_type i = 0; i < samples; ++i)
    {
      auto *p = new node (i);
      auto start = clock_type::now ();
      p->retire ();
      times[i] = ns (clock_type::now () - start);
      sum += times[i];
    }
  auto cleanup = drain<Engine> ();
  std::sort (clock_cost.begin (), clock_cost.end ());
  std::sort (times.begin (), times.end ());
  std::cout << "operations=" << samples << " elapsed_ns=" << sum
            << " clock_p50_ns=" << quantile (clock_cost, 5000)
            << " p50_ns=" << quantile (times, 5000)
            << " p99_ns=" << quantile (times, 9900)
            << " p999_ns=" << quantile (times, 9990)
            << " p9999_ns=" << quantile (times, 9999)
            << " max_ns=" << times.back () << " cleanup_ns=" << cleanup
            << '\n';
}

template <class Engine>
void
retention_workload (count_type samples, bool pin)
{
  using node = node_t<Engine, true>;
  auto holder = Engine::make ();
  warm_up<Engine, true> ();
  count_type peak = 0;
  count_type returned_peak = 0;
  count_type pending = 0;
  for (count_type i = 0; i < samples; ++i)
    {
      auto *p = new node (i);
      if (pin && i == 0)
        {
          std::atomic<node *> source{ p };
          require (holder.protect (source) == p, "pin failed");
          source.store (nullptr);
        }
      // A single producer and inline reclamation make the handoff and
      // return counts exact. In particular a scan can reduce pending
      // before the threshold-crossing call returns.
      peak = std::max (peak, pending + 1);
      p->retire ();
      pending = i + 1 - node::destroyed.load (std::memory_order_relaxed);
      returned_peak = std::max (returned_peak, pending);
    }
  require (!pin || (!node::pinned_destroyed && pending > 0),
           "a protected node was reclaimed");
  holder.reset_protection ();
  auto cleanup = drain<Engine> ();
  require (node::destroyed == samples && node::pinned_destroyed,
           "incomplete final cleanup");
  std::cout << "operations=" << samples
            << " peak_bytes=" << peak * sizeof (node)
            << " returned_peak_bytes=" << returned_peak * sizeof (node)
            << " pending_bytes=" << pending * sizeof (node)
            << " cleanup_ns=" << cleanup << '\n';
}

int
number (std::string_view text, int low, int high)
{
  int value = 0;
  auto end = text.data () + text.size ();
  auto result = std::from_chars (text.data (), end, value);
  require (result.ec == std::errc{} && result.ptr == end && value >= low
               && value <= high,
           "invalid numeric argument");
  return value;
}

template <class Engine>
void
run (int argc, char **argv)
{
  Engine::initialize ();
  std::string_view mode = argv[2];
  if (mode == "protect_reset" || mode == "make_protect_destroy")
    {
      require (argc == 6, "expected READERS WRITER_HZ WINDOW_MS");
      read_workload<Engine> (mode == "protect_reset", number (argv[3], 1, 256),
                             number (argv[4], 0, 1000000),
                             number (argv[5], 1, 60000));
      return;
    }

  require (argc == 4, "expected SAMPLES");
  auto samples = number (argv[3], 10000, 10000000);
  if (mode == "retire" || mode == "retire_latency")
    retire_workload<Engine> (samples, mode == "retire_latency");
  else if (mode == "retention" || mode == "retention_pinned")
    retention_workload<Engine> (samples, mode == "retention_pinned");
  else
    require (false, "unknown workload");
}
} // namespace

int
main (int argc, char **argv)
{
  if (argc == 2 && std::string_view (argv[1]) == "--check")
    {
      check_adapter<lumex_adapter_t> ();
      check_adapter<folly_adapter_t> ();
      std::vector<count_type> ranks (10000);
      for (std::size_t i = 0; i < ranks.size (); ++i)
        ranks[i] = i + 1;
      require (quantile (ranks, 5000) == 5000 && quantile (ranks, 9900) == 9900
                   && quantile (ranks, 9990) == 9990
                   && quantile (ranks, 9999) == 9999,
               "unexpected percentile ranks");
      std::cout << "compiler=" << LUMEX_BENCH_COMPILER
                << " config=" << LUMEX_BENCH_CONFIG
                << " cplusplus=" << __cplusplus << '\n';
      return 0;
    }
  require (argc >= 4, "expected --check or ENGINE WORKLOAD ARGUMENTS");
  std::string_view engine = argv[1];
  if (engine == "lumex")
    run<lumex_adapter_t> (argc, argv);
  else if (engine == "folly")
    run<folly_adapter_t> (argc, argv);
  else
    require (false, "unknown engine");
}
