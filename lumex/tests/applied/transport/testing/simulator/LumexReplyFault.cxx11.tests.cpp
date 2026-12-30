// Match at dispatch even when other replies overtake a delayed phase.
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/applied/transport/testing/simulator/LumexReplyFault.hpp"
#include "lumex/tests/applied/transport/testing/simulator/LumexSimulatorRawBench.hpp"

namespace
{
namespace st = lumex_simulator_test;
namespace tt = st::tr::testing;
using st::bytes;
using st::bytes_t;
using st::framed;
using st::lab;
using st::ms;
using tt::reply_phase;
using frames = std::vector<bytes_t>;

void
expect_unused (tt::reply_fault const &rule)
{
  auto const error = rule.verify ();
  EXPECT_EQ (rule.matches (), 0u);
  EXPECT_EQ (error.category (), std::generic_category ());
#if defined(ENODATA)
  EXPECT_EQ (error.value (), ENODATA);
#elif defined(_LIBCPP_VERSION)
  EXPECT_EQ (error.value (), ENOMSG);
#else
  EXPECT_EQ (error.value (),
             static_cast<int> (std::errc::no_message_available));
#endif
  // libc++ also deprecates the enumerator in earlier language modes.
#if !defined(_LIBCPP_VERSION) && __cplusplus <= 202002L                       \
    && (!defined(_MSVC_LANG) || _MSVC_LANG <= 202002L)
  EXPECT_EQ (error, std::errc::no_message_available);
#endif
}

TEST (LumexReplyFault, SixthCompletionAloneIsLostWithOtherRequestsInFlight)
{
  // PRIME has an unkeyed acknowledgement. A dialogue using by_order
  // serializes it, so put concurrent requests directly on the mock wire.
  st::raw_bench_t a, b;
  auto const lost = tt::drop_reply<lab::PRIME_t> (*a.device, 1, 6,
                                                  reply_phase::completion);
  auto const poll = tt::delay_reply<lab::ASK_STATE_t> (
      *a.device, 1, 1, reply_phase::first, ms (4));
  auto const unused
      = tt::drop_reply<lab::PRIME_t> (*a.device, 1, 8, reply_phase::first);
  auto const volume = [] (st::layout::request_of<lab::PRIME_t>::type const &r)
    { return st::field::get<0> (r); };
  ASSERT_TRUE (a.device->on<lab::PRIME_t> (volume));
  ASSERT_TRUE (b.device->on<lab::PRIME_t> (volume));
  auto const ack = bytes ({ 0x06 });
  frames expected;
  for (int n = 1; n <= 5; ++n)
    {
      auto const prime = bytes ({ 0x26, n, 0 });
      a.write (framed (prime));
      b.write (framed (prime));
      expected.push_back (ack);
      expected.push_back (prime);
    }
  EXPECT_EQ (a.replies (), expected);
  EXPECT_EQ (lost.matches (), 0u);

  auto batch = framed (bytes ({ 0x54 }));
  auto const sixth = bytes ({ 0x26, 6, 0 });
  auto const flow = bytes ({ 0x25, 23, 1 });
  for (auto const &request : { framed (sixth), framed (flow) })
    batch.insert (batch.end (), request.begin (), request.end ());
  a.write (batch);
  b.write (framed (sixth));
  expected.push_back (ack);
  frames other = expected;
  other.push_back (sixth);
  EXPECT_EQ (b.replies (), other);
  expected.push_back (flow);
  EXPECT_EQ (a.replies (), expected);

  a.advance (ms (4));
  expected.push_back (bytes ({ 0x12, 0, 0 }));
  EXPECT_EQ (a.replies (), expected);
  auto const seventh = bytes ({ 0x26, 7, 0 });
  a.write (framed (seventh));
  expected.push_back (ack);
  expected.push_back (seventh);
  EXPECT_EQ (a.replies (), expected);
  EXPECT_EQ (a.device->statistics ().replies, expected.size ());
  EXPECT_EQ (a.device->statistics ().requests_of ("PRIME"), 7u);
  EXPECT_EQ (a.device->statistics ().not_processed, 0u);
  EXPECT_EQ (lost.matches (), 1u);
  EXPECT_FALSE (lost.verify ());
  EXPECT_FALSE (poll.verify ());
  expect_unused (unused);
  EXPECT_EQ (a.clock.pending (), 0u);
}

TEST (LumexReplyFault, ResetDoesNotRenumberAndForeignReportsDoNotCount)
{
  st::datagram_bench_t bench (7);
  auto const first
      = tt::drop_reply<lab::PRIME_t> (*bench.device, 1, 2, reply_phase::first);
  auto const request = framed (bytes ({ 0x26, 4, 0 }));
  bench.send (8, request);
  bench.send (7, request);
  ASSERT_EQ (bench.received.size (), 2u);
  bench.device->reset_statistics ();
  bench.send (7, request);
  ASSERT_EQ (bench.received.size (), 3u);
  EXPECT_EQ (bench.received[0].payload, framed (bytes ({ 0x06 })));
  EXPECT_EQ (bench.received[2].payload, framed (bytes ({ 0x26, 0, 0 })));
  EXPECT_EQ (bench.received[2].report_id, 7u);
  EXPECT_EQ (bench.device->statistics ().requests, 1u);
  EXPECT_EQ (bench.device->statistics ().replies, 1u);
  EXPECT_FALSE (first.verify ());
}

TEST (LumexReplyFault, OneSelectionCoversEveryPieceOfThePhase)
{
  st::raw_bench_t bench;
  bench.device->set_behavior (tt::behavior::slow_trickle (ms (1)));
  auto const lost = tt::drop_reply<lab::PRIME_t> (*bench.device, 1, 1,
                                                  reply_phase::completion);
  auto const held = tt::delay_reply<lab::PRIME_t> (*bench.device, 1, 1,
                                                   reply_phase::first, ms (2));
  bench.write (framed (bytes ({ 0x26, 1, 0 })));
  EXPECT_FALSE (lost.verify ());
  EXPECT_FALSE (held.verify ());
  bench.advance (ms (2));
  EXPECT_TRUE (bench.received.empty ());
  bench.advance (ms (2));
  EXPECT_EQ (bench.received.size (), 2u);
  bench.advance (ms (20));
  EXPECT_EQ (bench.received, framed (bytes ({ 0x06 })));
  EXPECT_EQ (bench.clock.pending (), 0u);
}

TEST (LumexReplyFault, InvalidDuplicateAndMissingPhaseAreReported)
{
  st::raw_bench_t bench;
  auto &device = *bench.device;
  auto const first = reply_phase::first;
  for (auto const &invalid :
       { tt::drop_reply<lab::ASK_STATE_t> (device, 0, 1, first),
         tt::drop_reply<lab::ASK_STATE_t> (device, 1, 0, first),
         tt::drop_reply<lab::ASK_STATE_t> (device, 1, 1,
                                           static_cast<reply_phase> (7)),
         tt::delay_reply<lab::ASK_STATE_t> (device, 1, 1, first, ms (0)),
         tt::delay_reply<lab::ASK_STATE_t> (device, 1, 1, first, ms (-1)) })
    {
      EXPECT_EQ (invalid.verify (), std::errc::invalid_argument);
      EXPECT_EQ (invalid.matches (), 0u);
    }
  auto const missing = tt::drop_reply<lab::ASK_STATE_t> (
      device, 1, 1, reply_phase::completion);
  auto const held
      = tt::delay_reply<lab::ASK_STATE_t> (device, 1, 1, first, ms (7));
  auto const duplicate
      = tt::drop_reply<lab::ASK_STATE_t> (device, 1, 1, first);
  EXPECT_EQ (duplicate.verify (), std::errc::invalid_argument);
  bench.write (framed (bytes ({ 0x54 })));
  expect_unused (missing);
  EXPECT_EQ (bench.clock.pending (), 1u);
  bench.device.reset ();
  expect_unused (missing);
  EXPECT_FALSE (held.verify ());
  EXPECT_EQ (bench.clock.pending (), 0u);
  bench.advance (ms (8));
  EXPECT_TRUE (bench.received.empty ());
}

TEST (LumexReplyFault, HandlerInstallationAppliesOnlyToFutureDispatch)
{
  st::raw_bench_t bench;
  auto const lost = tt::drop_reply<lab::PRIME_t> (*bench.device, 1, 2,
                                                  reply_phase::completion);
  int actions = 0;
  ASSERT_TRUE (bench.device->on<lab::PRIME_t> (
      [&] (st::layout::request_of<lab::PRIME_t>::type const &)
        {
          if (++actions == 1)
            tt::drop_reply<lab::PRIME_t> (*bench.device, 1, 1,
                                          reply_phase::completion);
        }));
  auto const request = framed (bytes ({ 0x26, 6, 0 }));
  bench.write (request);
  bench.write (request);
  EXPECT_EQ (actions, 2);
  frames const expected
      = { bytes ({ 0x06 }), bytes ({ 0x26, 0, 0 }), bytes ({ 0x06 }) };
  EXPECT_EQ (bench.replies (), expected);
  EXPECT_FALSE (lost.verify ());
}

TEST (LumexReplyFault, NoMatchWhenTheDeviceDoesNotProcessTheRequest)
{
  st::raw_bench_t bench;
  auto const lost
      = tt::drop_reply<lab::PRIME_t> (*bench.device, 1, 1, reply_phase::first);
  bench.device->set_behavior (tt::behavior::silent ());
  bench.write (framed (bytes ({ 0x26, 1, 0 })));
  bench.device->set_behavior (tt::behavior::perfect ());
  bench.write (framed (bytes ({ 0x26, 2, 0 })));
  expect_unused (lost);
  EXPECT_EQ (bench.device->statistics ().not_processed, 1u);
  EXPECT_EQ (bench.replies ().size (), 2u);
}
TEST (LumexReplyFault, CloseDiscardsOnlyTheDelaysOfThisConnection)
{
  bool step = false;
  st::raw_bench_t bench;
  bench.device->after (ms (9), [&] { step = true; });
  for (std::uint64_t n = 1; n <= 2; ++n)
    {
      auto const held = tt::delay_reply<lab::PRIME_t> (
          *bench.device, 1, n, reply_phase::completion, ms (500));
      bench.write (framed (bytes ({ 0x26, 4, 0 })));
      EXPECT_FALSE (held.verify ());
    }
  ASSERT_EQ (bench.clock.pending (), 3u);
  bench.mock->stream.close ();
  st::drain (bench.context);
  EXPECT_EQ (bench.clock.pending (), 1u);
  bench.advance (ms (9));
  EXPECT_TRUE (step);
  EXPECT_EQ (bench.clock.pending (), 0u);

  st::datagram_bench_t reports (7);
  auto const rule = tt::delay_reply<lab::ASK_STATE_t> (
      *reports.device, 1, 1, reply_phase::first, ms (500));
  reports.send (7, framed (bytes ({ 0x54 })));
  ASSERT_FALSE (rule.verify ());
  EXPECT_EQ (reports.clock.pending (), 1u);
  reports.mock->transport.close ();
  st::drain (reports.context);
  EXPECT_EQ (reports.clock.pending (), 0u);
}
} // namespace
