// A SET on one connection changes how a subsequent client writes START.
// Removing the SET causes a different mismatch on the same command.
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>

#include "LumexExchangeReduction.hpp"
#include "lumex/applied/transport/LumexTransport"

namespace
{
using namespace exchange_reduction;
using bytes_t = std::vector<std::uint8_t>;
using kind = tt::exchange_kind;
using trace_t = tt::exchange_trace_t;

trace_t
record_sessions ()
{
  tt::exchange_options_t options;
  options.copy_payload = true;
  tt::exchange_recorder recorder (tt::exchange_medium::stream, options);
  for (std::uint64_t i = 1; i <= 5; ++i)
    {
      bytes_t const command = i == 2   ? bytes_t{ 0x20, 8 }
                              : i == 4 ? bytes_t{ 0x21, 8, 4 }
                                       : bytes_t{ 0x10 };
      EXPECT_TRUE (recorder.record (i * 10, i, kind::open));
      EXPECT_TRUE (recorder.record (i * 10 + 1, i, kind::write, command));
      EXPECT_TRUE (recorder.record (i * 10 + 2, i, kind::close));
    }
  return recorder.snapshot ();
}

struct observation_t
{
  tt::exchange_replay_result_t result;
  std::uint64_t original_link = 0;
  unsigned occurrence = 0;
  bytes_t attempted;
};

observation_t
execute (candidate_t const &sample, bool corrupt)
{
  asio::io_context context;
  tt::exchange_replay replay (sample.trace);
  auto stream = replay.make_stream (context.get_executor ());
  auto const drain = [&]
    {
      if (context.stopped ())
        context.restart ();
      context.poll ();
    };
  observation_t out;
  std::uint8_t level = 0;
  for (auto id : sample.links)
    {
      stream.async_open ([] (std::error_code error) { EXPECT_FALSE (error); });
      drain ();
      bytes_t command = { 0x10 };
      if (id == 2)
        command = { 0x20, 8 };
      if (id == 4)
        {
          ++out.occurrence;
          command
              = { 0x21, level, static_cast<std::uint8_t> (corrupt ? 5 : 4) };
        }
      std::error_code failure;
      unsigned writes = 0;
      stream.async_write_some (command,
                               [&] (std::error_code ec, std::size_t count)
                                 {
                                   failure = ec;
                                   ++writes;
                                   EXPECT_EQ (ec ? 0u : command.size (),
                                              count);
                                 });
      drain ();
      EXPECT_EQ (1u, writes);
      stream.close ();
      drain ();
      if (failure)
        {
          EXPECT_EQ (std::errc::protocol_error, failure);
          out.original_link = id;
          out.attempted = command;
          break;
        }
      if (id == 2)
        level = command[1];
    }
  out.result = replay.result ();
  return out;
}

bool
same (observation_t const &a, observation_t const &b)
{
  return a.result.status == b.result.status
         && a.result.expected == b.result.expected
         && a.result.actual == b.result.actual
         && a.original_link == b.original_link && a.occurrence == b.occurrence
         && a.result.offset == b.result.offset
         && a.result.elapsed_us == b.result.elapsed_us
         && a.attempted == b.attempted;
}

TEST (LumexExchangeReduction, PreserveEarlierStateAndRejectAnEarlierMismatch)
{
  auto const trace = record_sessions ();
  bytes_t before, after;
  ASSERT_TRUE (tt::encode_exchange (trace, before));
  auto const trial = [] (candidate_t const &c) { return execute (c, true); };
  auto const reduced = reduce (trace, trial, same, 32);
  ASSERT_EQ (outcome::reduced, reduced.status);
  std::vector<std::uint64_t> const expected = { 2, 4 };
  ASSERT_EQ (expected, reduced.sample.links);
  EXPECT_EQ (6u, reduced.sample.trace.events.size ());
  auto const replayed = trial (reduced.sample);
  EXPECT_EQ (tt::exchange_replay_status::byte_mismatch,
             replayed.result.status);
  EXPECT_EQ (2u, replayed.result.offset);
  EXPECT_EQ (41u, replayed.result.elapsed_us);
  EXPECT_EQ (1u, replayed.occurrence);
  EXPECT_EQ (tt::exchange_replay_status::complete,
             execute (reduced.sample, false).result.status);
  ASSERT_TRUE (tt::encode_exchange (trace, after));
  EXPECT_EQ (before, after);
}

TEST (LumexExchangeReduction, BudgetAndMissingEvidenceAreExplicit)
{
  auto trace = record_sessions ();
  auto const trial = [] (candidate_t const &c) { return execute (c, true); };
  auto const partial = reduce (trace, trial, same, 1);
  EXPECT_EQ (outcome::exhausted, partial.status);
  EXPECT_EQ (1u, partial.attempts);
  EXPECT_EQ (4u, partial.sample.links.size ());
  auto const healthy
      = [] (candidate_t const &c) { return execute (c, false); };
  EXPECT_EQ (outcome::no_failure, reduce (trace, healthy, same, 32).status);
  ++trace.dropped;
  EXPECT_THROW ((void)reduce (trace, trial, same, 32), std::invalid_argument);
}
TEST (LumexExchangeReduction, PendingReplayKeepsTheLastVerifiedSample)
{
  auto const trace = record_sessions ();
  for (std::size_t stop = 0; stop <= 2; ++stop)
    {
      std::size_t runs = 0;
      auto const interrupt = [&] (candidate_t const &c)
        {
          if (runs++ != stop)
            return execute (c, true);
          tt::exchange_replay replay (c.trace);
          observation_t out;
          out.result = replay.result ();
          return out;
        };
      auto const result = reduce (trace, interrupt, same, 32);
      EXPECT_EQ (outcome::inconclusive, result.status);
      EXPECT_EQ (stop, result.attempts);
      EXPECT_EQ (stop == 2 ? 4u : 5u, result.sample.links.size ());
    }
}
} // namespace
