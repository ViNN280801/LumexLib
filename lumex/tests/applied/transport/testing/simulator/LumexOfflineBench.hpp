// Compare synthetic Sensor captures in wire order. No device access.
#ifndef LUMEX_TESTS_APPLIED_TRANSPORT_TESTING_SIMULATOR_OFFLINE_BENCH_HPP
#define LUMEX_TESTS_APPLIED_TRANSPORT_TESTING_SIMULATOR_OFFLINE_BENCH_HPP

#include <cstddef>
#include <string>

#include "lumex/tests/applied/transport/testing/simulator/LumexProfileReference.hpp"

namespace lumex_bench_test
{
using namespace lumex_profile_test;

enum class verdict
{
  inconclusive,
  baseline,
  documented_change,
  difference
};

struct comparison_t
{
  verdict outcome;
  std::string first;
};

// Keep the independently specified wire examples as the oracle. Validate
// each side before permitting a difference between firmware revisions.
inline comparison_t
compare (reference_t const &expected, reference_t const &actual)
{
  auto const pair = classify (expected, &actual);
  if (expected.origin != source::synthetic
      || (pair != evidence::baseline && pair != evidence::synthetic_pair)
      || expected.model != "Sensor" || expected.state != "idle, input 25"
      || expected.clock != "virtual us")
    return { verdict::inconclusive, "recording, requests or conditions" };

  char const *const names[]
      = { "VERSION reply", "READ reply", "START ack", "START completion" };
  std::size_t cursor[] = { 1, 1 };
  std::size_t send[] = { 0, 0 };
  reference_t const *const runs[] = { &expected, &actual };
  for (std::size_t i = 0; i < 4; ++i)
    {
      for (std::size_t side = 0; side < 2; ++side)
        {
          auto const &run = *runs[side];
          if (run.revision != 2 && run.revision != 4)
            return { verdict::inconclusive, "unsupported firmware" };
          std::string const label = run.run + " " + names[i] + " ";
          auto const &events = run.trace.events;
          auto &next = cursor[side];
          // classify requires three fixed sends and a final close. Move
          // past a frame only after matching its kind, never past close.
          if (i != 3)
            {
              if (events[next].kind != kind::write)
                return { verdict::difference,
                         label + "unexpected response before request" };
              send[side] = next++;
            }
          bool busy = false;
          if (i == 3 && run.revision == 4 && events[next].kind == kind::read
              && events[next].bytes == bytes_t{ 4, 3, 4, 0, 7 })
            {
              if (events[next].elapsed_us - events[send[side]].elapsed_us != 2)
                return { verdict::difference, run.run + " START busy timing" };
              busy = true;
              ++next;
            }
          auto const &event = events[next];
          if (event.kind != kind::read)
            return { verdict::difference, label + "missing" };
          auto const issue = reply_issue (event.bytes, i);
          if (!issue.empty ())
            return { verdict::difference, label + issue };
          if (i == 0 && event.bytes[4] != run.revision)
            return { verdict::inconclusive, label + "wrong firmware" };
          if (i == 1 && event.bytes[5] != 25)
            return { verdict::difference, label + "value" };
          if (i == 3 && event.bytes[4] != 25)
            return { verdict::difference, label + "result" };
          auto const delay = event.elapsed_us - events[send[side]].elapsed_us;
          // Firmware 4 may spend one extra tick processing START.
          auto const earliest = i != 3 ? 1u : busy ? 3u : 2u;
          auto const latest = i == 3 && run.revision == 4 ? 3u : earliest;
          if (delay < earliest || delay > latest)
            return { verdict::difference, label + "timing" };
          ++next;
        }
    }
  for (std::size_t side = 0; side < 2; ++side)
    if (runs[side]->trace.events[cursor[side]].kind != kind::close)
      return { verdict::difference,
               runs[side]->run + " unexpected trailing response" };
  return { pair == evidence::baseline ? verdict::baseline
                                      : verdict::documented_change,
           {} };
}
} // namespace lumex_bench_test
#endif // !LUMEX_TESTS_APPLIED_TRANSPORT_TESTING_SIMULATOR_OFFLINE_BENCH_HPP
