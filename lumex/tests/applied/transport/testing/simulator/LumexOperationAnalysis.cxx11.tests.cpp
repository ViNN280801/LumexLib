// Independent checks of the observation boundary, timing and ambiguity.
#include <cstdint>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>

#include "LumexSensorRecognition.hpp"

namespace
{
using namespace lumex_sensor_test;
namespace reference = lumex_profile_test;
using medium = tt::exchange_medium;

tt::exchange_options_t
with_payload ()
{
  tt::exchange_options_t result;
  result.copy_payload = true;
  return result;
}

struct recording_t
{
  explicit recording_t (medium type = medium::datagram)
      : recorder (type, with_payload ())
  {
    EXPECT_TRUE (recorder.record (0, 1, kind::open));
  }

  void
  add (std::uint64_t time, kind direction, bytes_t const &bytes, int id = -1)
  {
    EXPECT_TRUE (recorder.record (time, 1, direction, bytes, {}, false, id));
  }

  tt::exchange_trace_t
  finish (std::uint64_t time)
  {
    EXPECT_TRUE (recorder.record (time, 1, kind::close));
    return recorder.snapshot ();
  }

  tt::exchange_recorder recorder;
};

tt::operation_analysis_t
analyze (tt::exchange_trace_t const &trace)
{
  return tt::analyze_operations (trace, model (2), sensor);
}

TEST (LumexOperationAnalysis,
      GivenGoldenV1_WhenDecoded_ThenRetainsTheTwoPhases)
{
  auto const trace = reference::capture (reference::revision_a ());
  bytes_t wire;
  ASSERT_TRUE (tt::encode_exchange (trace, wire));
  auto const result = tt::analyze_operations (tt::exchange_bytes_t (wire),
                                              model (2), sensor);
  EXPECT_EQ ("", result.issue);
  EXPECT_FALSE (result.incomplete);
  EXPECT_FALSE (result.ambiguous);
  ASSERT_EQ (9u, result.events.size ());
  EXPECT_EQ ("START", result.events[6].row);
  EXPECT_EQ (phase::acknowledgement, result.events[6].phase);
  EXPECT_EQ (phase::completion, result.events[7].phase);
  EXPECT_EQ (2u, result.events[7].latency_us);
  EXPECT_EQ (6u, result.events[7].request_event);
  EXPECT_EQ (8u, result.events[7].last_event);
  wire.pop_back ();
  auto const cut = tt::analyze_operations (tt::exchange_bytes_t (wire),
                                           model (2), sensor);
  EXPECT_TRUE (cut.incomplete);
  EXPECT_EQ (tt::inspect_exchange (tt::exchange_bytes_t (wire)), cut.issue);
  EXPECT_TRUE (cut.events.empty ());
}

TEST (LumexOperationAnalysis,
      GivenSplitAndCoalescedTraffic_WhenMatched_ThenReportsOriginalRanges)
{
  recording_t log (medium::stream);
  log.add (1, kind::write, { 2, 1 });
  log.add (1, kind::write, { 1, 2, 2, 2 });
  log.add (2, kind::read, { 7, 2, 1, 0, 1 });
  log.add (2, kind::read, { 25, 9, 38, 5, 1, 1, 0, 2, 4 });
  auto trace = log.finish (3);
  trace.events[3].partial = true;
  auto const result = analyze (trace);
  EXPECT_EQ ("", result.issue);
  ASSERT_EQ (6u, result.events.size ());
  EXPECT_EQ (2u, result.events[1].first_event);
  EXPECT_EQ (3u, result.events[1].last_event);
  EXPECT_EQ ("READ", result.events[3].row);
  EXPECT_EQ (4u, result.events[3].first_event);
  EXPECT_EQ (5u, result.events[3].last_event);
  EXPECT_EQ (3u, result.events[3].request_event);
  EXPECT_EQ ("VERSION", result.events[4].row);
  EXPECT_EQ (5u, result.events[4].first_event);
  EXPECT_EQ (2u, result.events[4].request_event);
}

TEST (LumexOperationAnalysis,
      GivenIdenticalPolls_WhenRepliesCoincide_ThenNeverGuess)
{
  recording_t log;
  log.add (1, kind::write, reference::requests ()[1]);
  log.add (1, kind::write, reference::requests ()[1]);
  log.add (2, kind::read, reference::revision_a ()[1]);
  log.add (2, kind::read, reference::revision_a ()[1]);
  auto const result = analyze (log.finish (3));
  EXPECT_TRUE (result.ambiguous);
  EXPECT_EQ (4u, result.first_event);
  EXPECT_EQ (3u, result.events.size ());
}

TEST (LumexOperationAnalysis,
      GivenReportZeroAndNoReport_WhenReordered_ThenDoNotMerge)
{
  recording_t log;
  log.add (1, kind::write, reference::requests ()[1], 0);
  log.add (1, kind::write, reference::requests ()[1]);
  log.add (2, kind::read, reference::revision_a ()[1]);
  log.add (2, kind::read, reference::revision_a ()[1], 0);
  auto trace = log.finish (3);
  auto const result = analyze (trace);
  ASSERT_EQ ("", result.issue);
  ASSERT_EQ (6u, result.events.size ());
  EXPECT_EQ (-1, result.events[3].report_id);
  EXPECT_EQ (3u, result.events[3].request_event);
  EXPECT_EQ (0, result.events[4].report_id);
  EXPECT_EQ (2u, result.events[4].request_event);
  trace.events[4].report_id = 8;
  EXPECT_EQ ("unmatched reply", analyze (trace).issue);
}

TEST (LumexOperationAnalysis,
      GivenRetry_WhenIdentityIsKnown_ThenRestartsTheSchedule)
{
  recording_t log;
  log.add (1, kind::write, reference::requests ()[2]);
  log.add (2, kind::write, reference::requests ()[2]);
  log.add (3, kind::read, reference::revision_a ()[2]);
  log.add (4, kind::read, reference::revision_a ()[3]);
  auto const trace = log.finish (5);
  auto const identity = [] (kind direction, tt::exchange_bytes_t prefix)
    {
      auto frame = sensor (direction, prefix);
      frame.correlation = 43;
      return frame;
    };
  auto const result = tt::analyze_operations (trace, model (2), identity);
  ASSERT_EQ ("", result.issue);
  ASSERT_EQ (6u, result.events.size ());
  EXPECT_TRUE (result.events[2].retry);
  EXPECT_EQ (2u, result.events[2].request_event);
  EXPECT_EQ (2u, result.events[4].latency_us);
  auto same_time = trace;
  same_time.events[2].elapsed_us = 1;
  same_time.events[3].elapsed_us = 2;
  EXPECT_TRUE (analyze (same_time).ambiguous);
}

TEST (LumexOperationAnalysis,
      GivenNewRevision_WhenBusyPrecedesCompletion_ThenUseItsTimingWindow)
{
  recording_t log;
  log.add (1, kind::write, reference::requests ()[2]);
  log.add (2, kind::read, reference::revision_a ()[2]);
  log.add (3, kind::read, { 4, 3, 4, 0, 7 });
  log.add (4, kind::read, reference::revision_a ()[3]);
  auto const trace = log.finish (5);
  EXPECT_EQ ("unexpected phase", analyze (trace).issue);
  EXPECT_EQ ("", tt::analyze_operations (trace, model (4), sensor).issue);
  auto const direct = reference::capture (reference::revision_b ());
  EXPECT_EQ ("", tt::analyze_operations (direct, model (4), sensor).issue);
}

TEST (LumexOperationAnalysis,
      GivenLateUnknownReply_WhenMatched_ThenDeadlineTakesPriority)
{
  recording_t log;
  log.add (1, kind::write, reference::requests ()[0]);
  log.add (3, kind::read, { 4, 9, 1, 0, 10 });
  auto trace = log.finish (4);
  auto const late = analyze (trace);
  EXPECT_EQ ("deadline exceeded", late.issue);
  EXPECT_EQ (3u, late.first_event);
  trace.events[2].elapsed_us = 2;
  EXPECT_EQ ("unknown command", analyze (trace).issue);
  trace.events[2].bytes.back () = 0;
  EXPECT_EQ ("invalid frame", analyze (trace).issue);
}

TEST (LumexOperationAnalysis,
      GivenRefusalAfterAcknowledgement_ThenFlagInvalidTransition)
{
  recording_t log;
  log.add (1, kind::write, reference::requests ()[2]);
  log.add (2, kind::read, reference::revision_a ()[2]);
  log.add (2, kind::read, { 4, 3, 1, 1, 5 });
  EXPECT_EQ ("unexpected phase", analyze (log.finish (2)).issue);
  recording_t refused;
  refused.add (1, kind::write, reference::requests ()[2]);
  refused.add (1, kind::read, { 4, 3, 1, 1, 5 });
  EXPECT_EQ ("", analyze (refused.finish (1)).issue);
}

TEST (LumexOperationAnalysis, GivenCorrectChecksumButBadLayout_ThenRejectFrame)
{
  auto replies = reference::revision_a ();
  replies[3] = { 4, 3, 3, 0, 6 };
  EXPECT_EQ ("invalid frame", analyze (reference::capture (replies)).issue);
  replies[1] = { 7, 2, 1, 0, 2, 25, 9, 39 };
  auto const report = analyze (reference::capture (replies));
  EXPECT_EQ ("invalid frame", report.issue);
  EXPECT_EQ (5u, report.first_event);
}

TEST (LumexOperationAnalysis,
      GivenLocalCancellation_ThenDoNotInferDeviceCancellation)
{
  for (auto const &error :
       { std::make_error_code (std::errc::operation_canceled),
         lumex::applied::transport::error::make_error_code (
             lumex::applied::transport::error::transport_errc::cancelled) })
    {
      recording_t log;
      log.add (1, kind::write, reference::requests ()[2]);
      ASSERT_TRUE (log.recorder.record (1, 1, kind::read, {}, error));
      auto const result = analyze (log.finish (2));
      EXPECT_EQ ("local cancellation", result.issue);
      EXPECT_TRUE (result.incomplete);
    }
}

TEST (LumexOperationAnalysis,
      GivenPartialAndUnavailableEvidence_ThenRejectReconstruction)
{
  auto trace = reference::capture (reference::revision_a ());
  trace.events[2].partial = true;
  EXPECT_TRUE (analyze (trace).incomplete);
  trace.events[2].partial = false;
  trace.events[2].payload = tt::exchange_payload::redacted;
  EXPECT_TRUE (analyze (trace).incomplete);
  trace.events[2].payload = tt::exchange_payload::omitted;
  trace.events[2].bytes.clear ();
  EXPECT_TRUE (analyze (trace).incomplete);
  trace = reference::capture (reference::revision_a ());
  trace.dropped = 1;
  EXPECT_TRUE (analyze (trace).incomplete);
  trace.dropped = 0;
  trace.events.pop_back ();
  EXPECT_TRUE (analyze (trace).incomplete);
  recording_t log;
  log.add (1, kind::write, reference::requests ()[2]);
  EXPECT_TRUE (analyze (log.finish (1)).incomplete);
}

TEST (LumexOperationAnalysis, GivenReopenedSession_ThenLinkNumbersCannotCross)
{
  recording_t log;
  auto const first = log.finish (1);
  ASSERT_TRUE (log.recorder.record (1, 2, kind::open));
  ASSERT_TRUE (
      log.recorder.record (1, 2, kind::write, reference::requests ()[0]));
  ASSERT_TRUE (
      log.recorder.record (2, 2, kind::read, reference::revision_a ()[0]));
  ASSERT_TRUE (log.recorder.record (3, 2, kind::close));
  auto trace = log.recorder.snapshot ();
  auto const result = analyze (trace);
  ASSERT_EQ ("", result.issue);
  ASSERT_EQ (6u, result.events.size ());
  EXPECT_EQ (2u, result.events[4].link);
  trace.events[4].link = first.events.back ().link;
  EXPECT_EQ ("unexpected connection", analyze (trace).issue);
}

TEST (LumexOperationAnalysis, GivenUnboundedInputs_ThenStopAtFiniteLimits)
{
  recording_t log (medium::stream);
  log.add (0, kind::write, bytes_t (4097, 0));
  auto const more = [] (kind, tt::exchange_bytes_t)
    { return tt::operation_frame_t{ status::more, nullptr, phase::reply }; };
  EXPECT_EQ ("frame or work limit",
             tt::analyze_operations (log.finish (1), model (2), more).issue);

  recording_t flood;
  for (unsigned i = 0; i < 65; ++i)
    flood.add (0, kind::write, reference::requests ()[0]);
  EXPECT_EQ ("pending operation limit", analyze (flood.finish (0)).issue);

  recording_t full;
  for (unsigned i = 0; i < 512; ++i)
    {
      full.add (i, kind::write, reference::requests ()[0]);
      full.add (i + 1u, kind::read, reference::revision_a ()[0]);
    }
  auto const bounded = analyze (full.finish (512));
  EXPECT_EQ ("report limit", bounded.issue);
  EXPECT_EQ (1024u, bounded.events.size ());
}
} // namespace
