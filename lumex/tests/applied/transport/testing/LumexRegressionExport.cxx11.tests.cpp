// A version read before reconnect changes how the client formats a later
// query.
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>

#include "LumexExchangeReduction.hpp"
#include "lumex/applied/transport/testing/LumexRegressionExport.hpp"

namespace
{
using namespace exchange_reduction;
using bytes_t = std::vector<std::uint8_t>;
using links_t = std::vector<std::uint64_t>;
using kind = tt::exchange_kind;
using state = tt::exchange_replay_status;
using message_t = lumex::applied::transport::datagram::message_t;
using trace_t = tt::exchange_trace_t;

trace_t
sensor_trace ()
{
  tt::exchange_options_t options;
  options.copy_payload = true;
  tt::exchange_recorder recorder (tt::exchange_medium::datagram, options);
  for (std::uint64_t link = 1; link <= 4; ++link)
    {
      auto const version = link == 2;
      auto const request = version ? bytes_t{ 2, 1, 1 } : bytes_t{ 2, 2, 2 };
      auto const response = version ? bytes_t{ 5, 1, 1, 0, 2, 4 }
                                    : bytes_t{ 7, 2, 1, 0, 1, 25, 9, 38 };
      EXPECT_TRUE (recorder.record (10 * link, link, kind::open));
      EXPECT_TRUE (
          recorder.record (10 * link + 1, link, kind::write, request));
      EXPECT_TRUE (
          recorder.record (10 * link + 2, link, kind::read, response));
      EXPECT_TRUE (recorder.record (10 * link + 3, link, kind::close));
    }
  return recorder.snapshot ();
}

// Learn the firmware from the replayed reply rather than preloading it.
// The affected client corrupts the check byte of its last READ on firmware 2.
struct driver_t
{
  bool buggy;

  void
  operator() (tt::paced_replay &replay, tt::virtual_clock &clock,
              links_t const &links) const
  {
    asio::io_context context;
    auto connection = replay.make_datagram (context.get_executor ());
    bool done = false;
    std::error_code error;
    auto const complete = [&] (std::error_code ec)
      {
        done = true;
        error = ec;
      };
    auto const wait = [&] ()
      {
        EXPECT_TRUE (tt::run_until (
            context, clock, [&] { return done; },
            std::chrono::milliseconds (1)));
        done = false;
      };

    unsigned firmware = 0;
    for (auto link : links)
      {
        connection.async_open (complete);
        wait ();
        ASSERT_FALSE (error);
        message_t request;
        request.payload = link == 2 ? bytes_t{ 2, 1, 1 } : bytes_t{ 2, 2, 2 };
        if (buggy && link == 4 && firmware == 2)
          request.payload.back () = 3;
        connection.async_send (request, complete);
        wait ();
        if (!error)
          {
            connection.async_receive (
                [&] (std::error_code ec, message_t reply)
                  {
                    complete (ec);
                    if (link == 2 && !ec)
                      {
                        ASSERT_EQ (6u, reply.payload.size ());
                        firmware = reply.payload[4];
                      }
                  });
            wait ();
            ASSERT_FALSE (error);
          }
        connection.close ();
        if (context.stopped ())
          context.restart ();
        context.poll ();
        if (error)
          {
            EXPECT_EQ (std::errc::protocol_error, error);
            return;
          }
      }
  }
};

struct observation_t
{
  tt::exchange_replay_result_t result;
  std::uint64_t source_link;
};

observation_t
run (candidate_t const &sample)
{
  tt::virtual_clock clock;
  tt::paced_replay replay (sample.trace, clock.source ());
  driver_t{ true }(replay, clock, sample.links);
  auto const result = replay.result ();
  return { result,
           sample.links.at (static_cast<std::size_t> (result.link - 1)) };
}

bool
same_failure (observation_t const &a, observation_t const &b)
{
  return a.source_link == b.source_link
         && a.result.expected == b.result.expected
         && a.result.actual == b.result.actual
         && a.result.offset == b.result.offset
         && a.result.elapsed_us == b.result.elapsed_us;
}

bool
synthetic (tt::exchange_event_t const &event)
{
  return event.link == 2 || event.link == 4;
}

tt::regression_review_t const approved{ true, true, true };

std::string
emit_fixture (trace_t const &trace, links_t const &links,
              tt::regression_review_t review = approved)
{
  return tt::export_regression (trace, links, review, synthetic,
                                driver_t{ true }, driver_t{ false });
}

TEST (RegressionExport, KeepsTheVersionQueryAndMapsEveryOriginalEvent)
{
  auto const trace = sensor_trace ();
  bytes_t before, after;
  ASSERT_TRUE (tt::encode_exchange (trace, before));
  auto const reduced = reduce (trace, run, same_failure, 16);
  ASSERT_EQ (outcome::reduced, reduced.status);
  ASSERT_EQ ((links_t{ 2, 4 }), reduced.sample.links);
  auto const fixture = emit_fixture (trace, reduced.sample.links);
  EXPECT_NE (std::string::npos, fixture.find ("status[] = \"byte_mismatch\""));
  EXPECT_NE (std::string::npos, fixture.find ("sequence = 6;"));
  EXPECT_NE (std::string::npos, fixture.find ("offset = 2;"));
  EXPECT_NE (std::string::npos, fixture.find ("{5, 2, 20ULL}"));
  EXPECT_NE (std::string::npos, fixture.find ("{14, 4, 41ULL}"));
  EXPECT_NE (std::string::npos, fixture.find ("{16, 4, 43ULL}"));
  EXPECT_EQ (fixture, emit_fixture (trace, reduced.sample.links));
  ASSERT_TRUE (tt::encode_exchange (trace, after));
  EXPECT_EQ (before, after);

  // Re-read every emitted byte independently and reproduce the failure.
  std::string const marker = "unsigned char v1[] = {";
  auto const pos = fixture.find (marker);
  ASSERT_NE (std::string::npos, pos);
  std::istringstream body (fixture.substr (pos + marker.size ()));
  bytes_t serialized, reference;
  unsigned value = 0;
  char comma = 0;
  while (body >> value >> comma)
    {
      ASSERT_EQ (',', comma);
      ASSERT_LE (value, 255u);
      serialized.push_back (static_cast<std::uint8_t> (value));
    }
  ASSERT_TRUE (tt::encode_exchange (reduced.sample.trace, reference));
  EXPECT_EQ (reference, serialized);
  candidate_t restored;
  restored.links = reduced.sample.links;
  ASSERT_TRUE (tt::decode_exchange (serialized, restored.trace));
  auto const result = run (restored);
  EXPECT_EQ (4u, result.source_link);
  EXPECT_EQ (state::byte_mismatch, result.result.status);
  EXPECT_EQ (2u, result.result.offset);
  EXPECT_EQ (41u, result.result.elapsed_us);
}

TEST (RegressionExport, RequiresApprovalBeforeAnyReplay)
{
  auto const trace = sensor_trace ();
  tt::regression_review_t unset;
  EXPECT_THROW (emit_fixture (trace, { 2, 4 }, unset), std::invalid_argument);
  for (auto review : { tt::regression_review_t{ false, true, true },
                       tt::regression_review_t{ true, false, true },
                       tt::regression_review_t{ true, true, false } })
    EXPECT_THROW (emit_fixture (trace, { 2, 4 }, review),
                  std::invalid_argument);
  auto const never
      = [] (tt::paced_replay &, tt::virtual_clock &, links_t const &)
    { FAIL () << "Replayed an unapproved event"; };
  EXPECT_THROW (tt::export_regression (trace, { 1, 2, 4 }, approved, synthetic,
                                       never, never),
                std::invalid_argument);
}

TEST (RegressionExport, RejectsIncompleteOrUnsafeBytesEvenInRemovedLinks)
{
  auto trace = sensor_trace ();
  trace.dropped = 1;
  EXPECT_THROW (emit_fixture (trace, { 2, 4 }), std::invalid_argument);
  trace = sensor_trace ();
  trace.events[1].payload = tt::exchange_payload::redacted;
  EXPECT_THROW (emit_fixture (trace, { 2, 4 }), std::invalid_argument);
  trace = sensor_trace ();
  trace.events[5].payload = tt::exchange_payload::omitted;
  trace.events[5].bytes.clear ();
  EXPECT_THROW (emit_fixture (trace, { 2, 4 }), std::invalid_argument);
}

TEST (RegressionExport, RejectsLostPrerequisiteOrUnverifiedCorrection)
{
  auto const trace = sensor_trace ();
  for (auto const &links : { links_t{}, links_t{ 4 }, links_t{ 2, 2, 4 },
                             links_t{ 4, 2 }, links_t{ 0 }, links_t{ 5 } })
    EXPECT_THROW (emit_fixture (trace, links), std::invalid_argument);
  driver_t broken{ true };
  driver_t fixed{ false };
  EXPECT_THROW (tt::export_regression (trace, { 2, 4 }, approved, synthetic,
                                       broken, broken),
                std::invalid_argument);
  EXPECT_THROW (tt::export_regression (trace, { 2, 4 }, approved, synthetic,
                                       fixed, fixed),
                std::invalid_argument);
}
} // namespace
