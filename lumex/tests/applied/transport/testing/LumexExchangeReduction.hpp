/**
 * @file LumexExchangeReduction.hpp
 * @brief Test helper for minimizing a reproducible failure by connection.
 */
#ifndef LUMEX_TESTS_APPLIED_TRANSPORT_TESTING_EXCHANGE_REDUCTION_HPP
#define LUMEX_TESTS_APPLIED_TRANSPORT_TESTING_EXCHANGE_REDUCTION_HPP

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "lumex/applied/transport/testing/LumexExchangeReplay.hpp"

namespace exchange_reduction
{
namespace tt = lumex::applied::transport::testing;

struct candidate_t
{
  tt::exchange_trace_t trace;
  // Index by replay connection minus one to recover the original identity.
  std::vector<std::uint64_t> links;
};

enum class outcome
{
  no_failure,
  inconclusive,
  exhausted,
  reduced,
  irreducible
};

struct reduction_t
{
  candidate_t sample;
  outcome status = outcome::no_failure;
  std::size_t attempts = 0;
};

// Run constructs a fresh client for the selected original connections.
// Match compares an observed failure with the original, including the
// original operation identity. A successful or pending replay never matches.
// The budget counts additional executions after the baseline.
template <typename Run, typename Match>
reduction_t
reduce (tt::exchange_trace_t const &trace, Run run, Match match,
        std::size_t budget)
{
  // Validate before the first candidate copy. This also refuses any gaps.
  (void)tt::exchange_replay (trace);
  reduction_t result;
  auto &best = result.sample;
  best.trace = trace;
  for (auto const &event : trace.events)
    if (event.kind == tt::exchange_kind::open)
      best.links.push_back (event.link);
  auto const original = run (static_cast<candidate_t const &> (best));
  auto const status = original.result.status;
  if (status == tt::exchange_replay_status::pending)
    {
      result.status = outcome::inconclusive;
      return result;
    }
  if (status == tt::exchange_replay_status::complete)
    return result;
  result.status = outcome::irreducible;
  std::size_t i = 0;
  while (best.links.size () > 1 && i < best.links.size ())
    {
      if (result.attempts == budget)
        {
          result.status = outcome::exhausted;
          break;
        }
      ++result.attempts;
      candidate_t trial;
      trial.trace.medium = trace.medium;
      trial.links = best.links;
      trial.links.erase (trial.links.begin ()
                         + static_cast<std::ptrdiff_t> (i));
      for (auto const &event : best.trace.events)
        if (event.link != i + 1)
          {
            trial.trace.events.push_back (event);
            auto &kept = trial.trace.events.back ();
            kept.sequence = trial.trace.events.size ();
            if (kept.link > i + 1)
              --kept.link;
          }
      auto const current = run (static_cast<candidate_t const &> (trial));
      if (current.result.status == tt::exchange_replay_status::pending)
        {
          result.status = outcome::inconclusive;
          break;
        }
      if (current.result.status == status && match (original, current))
        {
          best = std::move (trial);
          result.status = outcome::reduced;
          // Later deletions can make an earlier connection redundant.
          i = 0;
        }
      else
        ++i;
    }
  return result;
}
} // namespace exchange_reduction
#endif
