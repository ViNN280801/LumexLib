// Exercise the Sensor procedure without selecting a host adapter or opening a
// device.
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <system_error>
#include <utility>

#include <gtest/gtest.h>

#include "lumex/applied/transport/testing/LumexExchangeCapture.hpp"
#include "lumex/applied/transport/testing/LumexMockDatagram.hpp"
#include "lumex/applied/transport/testing/LumexVirtualClock.hpp"
#include "lumex/tests/applied/transport/testing/simulator/LumexOfflineBench.hpp"

namespace
{
using namespace lumex_bench_test;
using message_t = lumex::applied::transport::datagram::message_t;
using ms = std::chrono::milliseconds;

struct selection_t
{
  std::string alias;
  std::string adapter;
  std::string model;
  std::uint8_t firmware;
  std::string os;
  std::string test_revision;
};

selection_t
target ()
{
#if defined(_WIN32)
  char const *os = "Windows";
#elif defined(__linux__)
  char const *os = "Linux";
#else
  char const *os = "other";
#endif
  return { "fixture-1", "mock-datagram", "Sensor", 2, os, "sensor-bench-v1" };
}

enum class fault
{
  none,
  absent,
  unplug,
  silent,
  wrong_device
};

struct report_t
{
  selection_t target;
  std::string stop;
  tt::exchange_trace_t trace;
};

// Simulated replies use a separate encoder. The expected wire bytes in
// LumexProfileReference.hpp never pass through it.
message_t
frame (bytes_t body)
{
  message_t packet;
  packet.payload.push_back (static_cast<std::uint8_t> (body.size () + 1));
  unsigned sum = 0;
  for (auto byte : body)
    {
      sum += byte;
      packet.payload.push_back (byte);
    }
  packet.payload.push_back (static_cast<std::uint8_t> (sum));
  return packet;
}

tt::mock_options_t
options (tt::virtual_clock const &clock)
{
  tt::mock_options_t result;
  result.timers = clock.source ();
  return result;
}

class link_t
{
public:
  link_t ()
      : mock (
            tt::make_mock_datagram (context.get_executor (), options (clock)))
  {
  }

  void
  close ()
  {
    mock.control.on_send ({});
    mock.transport.close ();
    advance (0);
    EXPECT_FALSE (mock.transport.is_open ());
    EXPECT_EQ (0u, clock.pending ());
  }

  void
  advance (int ticks)
  {
    tt::run_until (context, clock, [] { return false; }, ms (ticks));
  }

  bool
  open ()
  {
    mock.transport.async_open ([this] (std::error_code error)
                                 { finish (error); });
    return wait ();
  }

  bool
  send (std::uint8_t command)
  {
    mock.transport.async_send (frame ({ command }),
                               [this] (std::error_code error)
                                 { finish (error); });
    return wait ();
  }

  bool
  receive ()
  {
    mock.transport.async_receive (
        [this] (std::error_code error, message_t message)
          {
            last = std::move (message.payload);
            finish (error);
          });
    return wait ();
  }

  // A millisecond of mock-clock time represents a single logical Sensor
  // tick. Only the synthetic profile uses the one-microsecond tick scale.
  std::uint64_t
  tick () const
  {
    return static_cast<std::uint64_t> (
        std::chrono::duration_cast<ms> (clock.now ().time_since_epoch ())
            .count ());
  }

  asio::io_context context;
  tt::virtual_clock clock;
  tt::mock_datagram mock;
  bytes_t last;
  std::string stop;

private:
  bool completed_ = false;

  void
  finish (std::error_code error)
  {
    completed_ = true;
    if (error && stop.empty ())
      stop = "transport";
  }

  bool
  wait ()
  {
    if (!tt::run_until (context, clock, [this] { return completed_; }, ms (4)))
      stop = "timeout";
    completed_ = false;
    return stop.empty ();
  }
};

// This path can issue only VERSION and READ. Its input cannot supply
// packets or a connection factory. Never replay a recording into a bench.
report_t
probe (selection_t const &selected, fault mode)
{
  if (selected.alias != "fixture-1" || selected.adapter != "mock-datagram"
      || selected.model != "Sensor" || selected.firmware != 2
      || selected.os.empty () || selected.test_revision.empty ())
    return { selected, "selection", {} };

  link_t link;
  tt::exchange_capture sanitized (link.mock.transport);
  auto &control = link.mock.control;
  if (mode == fault::absent)
    control.fail_open (std::make_error_code (std::errc::no_such_device));
  control.on_send (
      [&] (message_t const &request)
        {
          if (mode == fault::unplug)
            control.disconnect_after (ms (1));
          else if (mode != fault::silent)
            {
              if (request.payload == bytes_t{ 2, 1, 1 })
                control.deliver (
                    frame ({ 1, 1, 0,
                             static_cast<std::uint8_t> (
                                 mode == fault::wrong_device ? 4 : 2) }));
              else if (request.payload == bytes_t{ 2, 2, 2 })
                control.deliver (frame ({ 2, 1, 0, 1, 25, 9 }));
            }
        });
  if (link.open () && link.send (1) && link.receive ())
    {
      if (!reply_issue (link.last, 0).empty ()
          || link.last[4] != selected.firmware)
        link.stop = "identity";
      else if (link.send (2) && link.receive ()
               && !reply_issue (link.last, 1).empty ())
        link.stop = "status";
    }
  link.close ();
  sanitized.detach ();
  auto const sent = control.sent ();
  auto const permitted = requests ();
  for (std::size_t i = 0; i < sent.size (); ++i)
    EXPECT_TRUE (i < 2 && sent[i].payload == permitted[i]);
  return { selected, link.stop, sanitized.snapshot () };
}

TEST (OfflineBench, ExplicitSelectionAndPayloadFreePreflight)
{
  auto choice = target ();
  choice.alias.clear ();
  EXPECT_EQ ("selection", probe (choice, fault::none).stop);
  choice = target ();
  choice.adapter = "auto";
  EXPECT_EQ ("selection", probe (choice, fault::none).stop);
  auto const report = probe (target (), fault::none);
  EXPECT_TRUE (report.stop.empty ());
  EXPECT_EQ ("Sensor", report.target.model);
  EXPECT_EQ (2u, report.target.firmware);
  EXPECT_FALSE (report.target.os.empty ());
  EXPECT_FALSE (report.target.test_revision.empty ());
  ASSERT_EQ (6u, report.trace.events.size ());
  EXPECT_EQ (kind::open, report.trace.events.front ().kind);
  EXPECT_EQ (kind::close, report.trace.events.back ().kind);
  EXPECT_EQ (0u, report.trace.dropped);
  for (auto const &event : report.trace.events)
    EXPECT_TRUE (event.bytes.empty ());
}

TEST (OfflineBench, StopsAfterAbsentDeviceDisconnectTimeoutOrIdentityMismatch)
{
  for (auto mode :
       { fault::absent, fault::unplug, fault::silent, fault::wrong_device })
    {
      auto const report = probe (target (), mode);
      unsigned sends = 0;
      for (auto const &event : report.trace.events)
        if (event.kind == kind::write)
          ++sends;
      EXPECT_EQ (mode == fault::absent ? 0u : 1u, sends);
      EXPECT_EQ (mode == fault::silent         ? "timeout"
                 : mode == fault::wrong_device ? "identity"
                                               : "transport",
                 report.stop);
    }
}

// The full cycle is private to a new synthetic mock. It never uses the
// selection, transport, or trace from the read-only procedure.
reference_t
simulate (std::uint8_t revision, std::string const &id)
{
  link_t link;
  tt::exchange_options_t config;
  config.copy_payload = true;
  tt::exchange_recorder trace (tt::exchange_medium::datagram, config);
  auto const record = [&] (kind direction, bytes_t const &bytes)
    { EXPECT_TRUE (trace.record (link.tick (), 1, direction, bytes)); };
  auto &control = link.mock.control;
  control.on_send (
      [&] (message_t const &request)
        {
          auto const &wire = request.payload;
          record (kind::write, wire);
          auto const answer = [&] (int ticks, bytes_t const &body)
            { control.deliver_after_on_link (ms (ticks), frame (body)); };
          if (wire == bytes_t{ 2, 1, 1 })
            answer (1, { 1, 1, 0, revision });
          else if (wire == bytes_t{ 2, 2, 2 })
            answer (1, { 2, 1, 0, 1, 25, 17 });
          else if (wire == bytes_t{ 2, 3, 3 })
            {
              answer (1, { 3, 2, 0 });
              if (revision == 4)
                answer (2, { 3, 4, 0 });
              answer (revision == 4 ? 3 : 2, { 3, 3, 0, 25 });
            }
        });
  EXPECT_TRUE (link.open ());
  record (kind::open, {});
  for (std::uint8_t command = 1; command <= 3; ++command)
    {
      link.advance (1);
      EXPECT_TRUE (link.send (command));
      int const replies = command != 3 ? 1 : revision == 4 ? 3 : 2;
      for (int i = 0; i < replies; ++i)
        {
          EXPECT_TRUE (link.receive ());
          record (kind::read, link.last);
        }
    }
  if (link.tick () < 15)
    link.advance (15 - static_cast<int> (link.tick ()));
  link.close ();
  record (kind::close, {});
  return { source::synthetic, id,           "Sensor",         revision,
           "idle, input 25",  "virtual us", trace.snapshot () };
}

reference_t
busy_reference ()
{
  auto result = reference_b ();
  auto replies = revision_b ();
  replies.insert (replies.begin () + 3, bytes_t{ 4, 3, 4, 0, 7 });
  result.trace = capture (replies);
  return result;
}

TEST (OfflineBench, TwoIndependentRunsPerProfileGiveSyntheticBaselines)
{
  for (auto const &sample : { reference_a (), busy_reference () })
    {
      auto const revision = static_cast<std::uint8_t> (sample.revision);
      auto const first = simulate (revision, "first");
      auto const second = simulate (revision, "second");
      for (auto const *run : { &first, &second })
        {
          auto const report = compare (sample, *run);
          EXPECT_EQ (verdict::baseline, report.outcome) << report.first;
        }
      EXPECT_EQ (verdict::baseline, compare (first, second).outcome);
    }
  RecordProperty (
      "coverage",
      "synthetic VERSION, READ, START ack and completion; busy on firmware 4");
  RecordProperty ("unobserved",
                  "refusal, cancellation, other commands, hardware");
}

TEST (OfflineBench, OnlyFirmwareFourMayInsertOneBusyBeforeCompletion)
{
  auto const a = reference_a ();
  auto const b = busy_reference ();
  EXPECT_EQ (verdict::documented_change, compare (a, b).outcome);
  EXPECT_EQ (verdict::documented_change, compare (a, reference_b ()).outcome);
  EXPECT_EQ (verdict::documented_change,
             compare (simulate (2, "old"), simulate (4, "new")).outcome);
  auto invalid = reference_a ();
  auto replies = revision_a ();
  replies.insert (replies.begin () + 3, bytes_t{ 4, 3, 4, 0, 7 });
  invalid.trace = capture (replies);
  EXPECT_EQ ("A START completion phase", compare (invalid, b).first);
  auto duplicate = b;
  replies = revision_b ();
  replies.insert (replies.begin () + 3, 2, bytes_t{ 4, 3, 4, 0, 7 });
  duplicate.trace = capture (replies);
  EXPECT_EQ ("B START completion phase", compare (a, duplicate).first);
}

TEST (OfflineBench, MissingCompletionRequiresAnIntactObservationWindow)
{
  auto b = reference_b ();
  auto replies = revision_b ();
  replies.back () = { 4, 3, 4, 0, 7 };
  b.trace = capture (replies);
  auto const result = compare (reference_a (), b);
  EXPECT_EQ (verdict::difference, result.outcome);
  EXPECT_EQ ("B START completion missing", result.first);
  b.trace.events.back ().elapsed_us = 14;
  EXPECT_EQ (verdict::inconclusive, compare (reference_a (), b).outcome);
}

TEST (OfflineBench, FirstDiscrepancySurvivesLaterErrors)
{
  auto const a = reference_a ();
  auto b = busy_reference ();
  ASSERT_EQ (10u, b.trace.events.size ());
  auto &events = b.trace.events;
  events[8].elapsed_us = 9;
  EXPECT_EQ ("B START completion timing", compare (a, b).first);
  events[7].elapsed_us = 6;
  EXPECT_EQ ("B START busy timing", compare (a, b).first);
  events[4].bytes = { 7, 2, 1, 0, 1, 26, 13, 43 };
  EXPECT_EQ ("B READ reply value", compare (a, b).first);
  events[4].bytes[6] = 17;
  EXPECT_EQ ("B READ reply checksum", compare (a, b).first);
}

TEST (OfflineBench, IncompatibleOrIncompleteEvidenceGivesNoVerdict)
{
  auto const a = reference_a ();
  auto b = reference_b ();
  b.state = "busy";
  EXPECT_EQ (verdict::inconclusive, compare (a, b).outcome);
  b = reference_b ();
  b.origin = source::device;
  EXPECT_EQ (verdict::inconclusive, compare (a, b).outcome);
  b = reference_b ();
  b.trace.dropped = 1;
  EXPECT_EQ (verdict::inconclusive, compare (a, b).outcome);
  b = reference_b ();
  b.trace.events[1].bytes = { 2, 4, 4 };
  EXPECT_EQ (verdict::inconclusive, compare (a, b).outcome);
  b = reference_b ();
  b.trace.events[4].payload = tt::exchange_payload::omitted;
  b.trace.events[4].bytes.clear ();
  EXPECT_EQ (verdict::inconclusive, compare (a, b).outcome);
}
} // namespace
