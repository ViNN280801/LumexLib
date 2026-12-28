// Two independent stream clients share a virtual clock in a single thread.
#ifndef LUMEX_TESTS_APPLIED_TRANSPORT_TESTING_PAIRED_REPLAY_HPP
#define LUMEX_TESTS_APPLIED_TRANSPORT_TESTING_PAIRED_REPLAY_HPP

#include <cstdint>
#include <limits>
#include <stdexcept>

#include "lumex/applied/transport/detail/LumexAsio.hpp"
#include "lumex/applied/transport/testing/LumexExchangeRecorder.hpp"
#include "lumex/applied/transport/testing/LumexExchangeReplay.hpp"
#include "lumex/applied/transport/testing/LumexPacedReplay.hpp"
#include "lumex/applied/transport/testing/LumexVirtualClock.hpp"

namespace lumex_transport_tests
{
namespace paired
{
namespace tt = lumex::applied::transport::testing;

struct recording_t
{
  tt::exchange_trace_t const &trace;
  bool origin_known;
  std::uint64_t origin_us;
};

enum class device
{
  none,
  first,
  second
};

struct result_t
{
  device first_mismatch = device::none;
  tt::exchange_replay_result_t first;
  tt::exchange_replay_result_t second;
};

inline tt::exchange_trace_t
align (recording_t input)
{
  if (!input.origin_known)
    throw std::invalid_argument ("Unknown recording origin");
  if (input.trace.medium != tt::exchange_medium::stream
      || !tt::valid_exchange (input.trace))
    throw std::invalid_argument ("Expected a valid stream trace");

  auto copy = input.trace;
  for (auto &event : copy.events)
    {
      if (event.elapsed_us
          > (std::numeric_limits<std::uint64_t>::max) () - input.origin_us)
        throw std::overflow_error ("Recording offset out of range");
      event.elapsed_us += input.origin_us;
    }
  return copy;
}

inline tt::exchange_replay_result_t
drain (asio::io_context &context, tt::paced_replay const &replay,
       device current, device &first_mismatch)
{
  if (context.stopped ())
    context.restart ();
  context.poll ();
  auto const result = replay.result ();
  using status = tt::exchange_replay_status;
  if (first_mismatch == device::none && result.status != status::pending
      && result.status != status::complete)
    first_mismatch = current;
  return result;
}

// Each client starts a finite chain of operations on its own stream and
// keeps its buffers alive until replay returns. Close immediately after the
// last completion of each link, as paced_replay does not delay close.
template <typename First, typename Second>
result_t
replay_pair (recording_t first, recording_t second, First &start_first,
             Second &start_second)
{
  tt::virtual_clock clock;
  asio::io_context left, right;
  tt::paced_replay a (align (first), clock.source ());
  tt::paced_replay b (align (second), clock.source ());
  auto first_stream = a.make_stream (left.get_executor ());
  auto second_stream = b.make_stream (right.get_executor ());
  start_first (first_stream, clock);
  start_second (second_stream, clock);

  // Separate contexts make ties independent of which wait was armed first.
  // A mismatch is sticky, so the other client can finish normally.
  result_t result;
  do
    {
      result.first = drain (left, a, device::first, result.first_mismatch);
      result.second = drain (right, b, device::second, result.first_mismatch);
    }
  while (clock.advance_to_next ());
  return result;
}
} // namespace paired
} // namespace lumex_transport_tests

#endif // !LUMEX_TESTS_APPLIED_TRANSPORT_TESTING_PAIRED_REPLAY_HPP
