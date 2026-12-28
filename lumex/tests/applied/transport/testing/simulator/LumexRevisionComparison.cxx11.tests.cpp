// Check a single synthetic script against its declared operation phases.
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

#include <gtest/gtest.h>

#include "lumex/applied/transport/testing/LumexExchangeRecorder.hpp"
#include "lumex/tests/applied/transport/testing/simulator/LumexProfileReference.hpp"

namespace
{
using namespace lumex_profile_test;

enum class verdict
{
  inconclusive,
  synthetic_match,
  synthetic_difference
};

struct result_t
{
  verdict outcome;
  std::string first;
};

// Both runs must use the same three requests. Walk their replies in order,
// checking command and phase before any field-specific allowance.
result_t
compare_runs (reference_t const &a, reference_t const &b)
{
  if (classify (a, &b) != evidence::synthetic_pair)
    return { verdict::inconclusive, "references" };

  auto const &left = a.trace.events;
  auto const &right = b.trace.events;
  char const *const steps[]
      = { "VERSION reply", "READ reply", "START ack", "START completion" };
  std::size_t next = 1, send = 0;
  for (std::size_t i = 0; i < 4; ++i)
    {
      auto const difference = [&] (std::string const &reason)
        {
          return result_t{ verdict::synthetic_difference,
                           std::string (steps[i]) + " " + reason };
        };
      if (i != 3)
        {
          if (left[next].kind != kind::write
              || right[next].kind != kind::write)
            return difference ("unexpected response before request");
          send = next++;
        }

      // Preflight guarantees a final close. Only consume an expected event,
      // so even a missing reply always leaves a valid cursor.
      auto const &x = left[next];
      auto const &y = right[next];
      if (x.kind != kind::read)
        return difference ("missing in A");
      if (y.kind != kind::read)
        return difference ("missing in B");
      auto const first = reply_issue (x.bytes, i);
      if (!first.empty ())
        return difference ("A " + first);
      auto const second = reply_issue (y.bytes, i);
      if (!second.empty ())
        return difference ("B " + second);

      // Version is bound to its own run. Only READ's counter (byte 6)
      // may vary freely. Both check bytes were verified above.
      if (i == 0 && (x.bytes[4] != a.revision || y.bytes[4] != b.revision))
        return { verdict::inconclusive, "VERSION reply contradicts revision" };
      if (i == 1 && x.bytes[5] != y.bytes[5])
        return difference ("value A=" + std::to_string (x.bytes[5])
                           + " B=" + std::to_string (y.bytes[5]));
      if (i == 3 && x.bytes[4] != y.bytes[4])
        return difference ("result A=" + std::to_string (x.bytes[4])
                           + " B=" + std::to_string (y.bytes[4]));

      auto const before = x.elapsed_us - left[send].elapsed_us;
      auto const after = y.elapsed_us - right[send].elapsed_us;
      auto const delta = before > after ? before - after : after - before;
      // Only completion is sampled on a separate 1 us virtual tick.
      if (delta > (i == 3 ? 1u : 0u))
        return difference ("delay_us A=" + std::to_string (before)
                           + " B=" + std::to_string (after));
      ++next;
    }
  if (left[next].kind != kind::close || right[next].kind != kind::close)
    return { verdict::synthetic_difference,
             "START completion unexpected trailing response" };
  return { verdict::synthetic_match, {} };
}

TEST (RevisionComparison, OnlyDeclaredRevisionAndCounterMayChange)
{
  auto const a = reference_a ();
  auto b = reference_b ();
  EXPECT_EQ (verdict::synthetic_match, compare_runs (a, b).outcome);
  auto replies = revision_b ();
  replies[1] = { 7, 2, 1, 0, 1, 25, 14, 43 };
  b.trace = capture (replies);
  EXPECT_EQ (verdict::synthetic_match, compare_runs (a, b).outcome);
  replies[1].back () = 42;
  b.trace = capture (replies);
  EXPECT_EQ ("READ reply B checksum", compare_runs (a, b).first);
  b = reference_b ();
  b.revision = 5;
  EXPECT_EQ (verdict::inconclusive, compare_runs (a, b).outcome);
}

TEST (RevisionComparison, EarlierMeasurementPrecedesLaterBadStatus)
{
  auto const a = reference_a ();
  auto b = reference_b ();
  auto replies = revision_b ();
  replies[2] = { 4, 3, 2, 1, 6 };
  b.trace = capture (replies);
  EXPECT_EQ ("START ack B status", compare_runs (a, b).first);
  replies[1] = { 7, 2, 1, 0, 1, 26, 13, 43 };
  b.trace = capture (replies);
  auto const result = compare_runs (a, b);
  EXPECT_EQ (verdict::synthetic_difference, result.outcome);
  EXPECT_EQ ("READ reply value A=25 B=26", result.first);
  RecordProperty ("first", result.first);
}

TEST (RevisionComparison, OrderAndCompletionAreExact)
{
  auto const a = reference_a ();
  auto b = reference_b ();
  auto replies = revision_b ();
  std::swap (replies[2], replies[3]);
  b.trace = capture (replies);
  EXPECT_EQ ("START ack B phase", compare_runs (a, b).first);
  replies = revision_b ();
  replies[3] = { 5, 3, 3, 0, 26, 32 };
  b.trace = capture (replies);
  EXPECT_EQ ("START completion result A=25 B=26", compare_runs (a, b).first);
  replies = revision_b ();
  replies.push_back (replies.back ());
  b.trace = capture (replies);
  EXPECT_EQ ("START completion unexpected trailing response",
             compare_runs (a, b).first);
}

TEST (RevisionComparison, EachSendIsScheduledRelativeToOpen)
{
  auto const a = reference_a ();
  auto b = reference_b ();
  auto &events = b.trace.events;
  ASSERT_EQ (9u, events.size ());
  for (auto &event : events)
    event.elapsed_us += 100;
  ASSERT_EQ (verdict::synthetic_match, compare_runs (a, b).outcome);

  // Shift each request with its replies, preserving all response delays.
  for (std::size_t send = 1; send <= 3; send += 2)
    {
      ++events[send].elapsed_us;
      ++events[send + 1].elapsed_us;
      EXPECT_EQ (verdict::inconclusive, compare_runs (a, b).outcome);
      --events[send].elapsed_us;
      --events[send + 1].elapsed_us;
    }
  for (std::size_t i = 5; i < events.size (); ++i)
    events[i].elapsed_us += 100;
  EXPECT_EQ (verdict::inconclusive, compare_runs (a, b).outcome);
}

TEST (RevisionComparison, OnlyCompletionAllowsOneTickFromItsRequest)
{
  auto const a = reference_a ();
  auto b = reference_b ();
  auto &events = b.trace.events;
  ASSERT_EQ (9u, events.size ());
  events[7].elapsed_us = 6;
  EXPECT_EQ (verdict::synthetic_match, compare_runs (a, b).outcome);
  events[7].elapsed_us = 8;
  EXPECT_EQ (verdict::synthetic_match, compare_runs (a, b).outcome);
  events[7].elapsed_us = 9;
  EXPECT_EQ ("START completion delay_us A=2 B=4", compare_runs (a, b).first);
  events[6].elapsed_us = 7;
  EXPECT_EQ ("START ack delay_us A=1 B=2", compare_runs (a, b).first);
}

TEST (RevisionComparison, MissingCompletionRequiresTheFullObservationWindow)
{
  auto const a = reference_a ();
  auto b = reference_b ();
  auto replies = revision_b ();
  replies.pop_back ();
  b.trace = capture (replies);
  auto const result = compare_runs (a, b);
  EXPECT_EQ (verdict::synthetic_difference, result.outcome);
  EXPECT_EQ ("START completion missing in B", result.first);
  ASSERT_EQ (8u, b.trace.events.size ());
  b.trace.events.back ().elapsed_us = 14;
  EXPECT_EQ (verdict::inconclusive, compare_runs (a, b).outcome);
  b.trace.events.pop_back ();
  EXPECT_EQ (verdict::inconclusive, compare_runs (a, b).outcome);
}

TEST (RevisionComparison, InadequateEvidenceCannotGiveAVerdict)
{
  auto a = reference_a ();
  auto b = reference_b ();
  ASSERT_EQ (9u, b.trace.events.size ());
  b.trace.events[4].payload = tt::exchange_payload::redacted;
  EXPECT_EQ (verdict::inconclusive, compare_runs (a, b).outcome);
  b = reference_b ();
  b.trace.dropped = 1;
  EXPECT_EQ (verdict::inconclusive, compare_runs (b, a).outcome);
  b = reference_b ();
  a.origin = b.origin = source::device;
  EXPECT_EQ (verdict::inconclusive, compare_runs (a, b).outcome);
}
} // namespace
