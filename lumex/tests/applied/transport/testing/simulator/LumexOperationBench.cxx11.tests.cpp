#include <gtest/gtest.h>

#include "LumexOfflineBench.hpp"
#include "LumexSensorRecognition.hpp"
#include "LumexSensorWire.hpp"

namespace
{
using namespace lumex_sensor_test;
namespace bench = lumex_bench_test;
namespace profile = lumex_profile_test;

profile::reference_t
simulated (unsigned revision, bool busy)
{
  auto const description = model (revision);
  tt::operation_dispatch device (description);
  tt::exchange_options_t options;
  options.copy_payload = true;
  tt::exchange_recorder recorder (tt::exchange_medium::datagram, options);
  EXPECT_TRUE (recorder.record (0, 1, kind::open));
  std::uint64_t tick = 1;
  for (auto const &request : profile::requests ())
    {
      EXPECT_TRUE (recorder.record (tick, 1, kind::write, request));
      auto const *row = table ().find_integer (request.at (1));
      if (!row)
        throw std::logic_error ("unknown Sensor request");
      tt::operation_options_t mode;
      mode.include_optional = busy;
      device.submit (tick, tick, row->entry->identifier, encoder (revision),
                     mode);
      for (auto at = tick + 1; at <= tick + 3 && device.pending (); ++at)
        {
          device.advance_to (
              at, [&] (bytes_t const &f)
                { EXPECT_TRUE (recorder.record (at, 1, kind::read, f)); });
        }
      tick += 2;
    }
  EXPECT_EQ (0u, device.pending ());
  EXPECT_TRUE (recorder.record (15, 1, kind::close));
  return { profile::source::synthetic,
           "simulated-" + std::to_string (revision),
           "Sensor",
           revision,
           "idle, input 25",
           "virtual us",
           recorder.snapshot () };
}

TEST (OfflineBench, GeneratedRepliesPassAnalysisAndIndependentComparison)
{
  auto const first = simulated (2, false);
  auto const second = simulated (4, true);
  for (auto const &run : { first, second })
    {
      std::vector<std::uint8_t> bytes;
      ASSERT_TRUE (tt::encode_exchange (run.trace, bytes));
      auto const analysis = tt::analyze_operations (
          tt::exchange_bytes_t (bytes.data (), bytes.size ()),
          model (run.revision), sensor);
      ASSERT_TRUE (analysis.issue.empty ()) << analysis.issue;
      EXPECT_FALSE (analysis.ambiguous);
      EXPECT_FALSE (analysis.incomplete);
      EXPECT_EQ (run.trace.events.size (), analysis.events.size ());
      ASSERT_EQ (run.revision == 4 ? 10u : 9u, analysis.events.size ());
      if (run.revision == 4)
        EXPECT_EQ (phase::busy, analysis.events[7].phase);
      auto const independent = run.revision == 2 ? profile::reference_a ()
                                                 : profile::reference_b ();
      auto const comparison = bench::compare (independent, run);
      EXPECT_EQ (bench::verdict::baseline, comparison.outcome)
          << comparison.first;
    }
  auto const change = bench::compare (first, second);
  EXPECT_EQ (bench::verdict::documented_change, change.outcome)
      << change.first;
}
}
