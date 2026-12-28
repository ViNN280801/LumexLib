/*
 * Copyright (c) 2026 Vladislav Semykin <vladislav.semykin@gmail.com>
 *
 *
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of
 * charge, to any person obtaining a copy
 * of this software and associated
 * documentation files (the "Software"), to deal
 * in the Software without
 * restriction, including without limitation the rights
 * to use, copy,
 * modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the
 * Software, and to permit persons to whom the Software is
 * furnished to do
 * so, subject to the following conditions:
 *
 * The above copyright notice
 * and this permission notice shall be included in
 * all copies or substantial
 * portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT
 * WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO
 * THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND
 * NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE
 * LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF
 * CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH
 * THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

/**
 * @file LumexRegressionExport.hpp
 * @brief Turn approved, replayable v1 connections into a C++11 regression
 * fixture.
 */
#ifndef LUMEX_APPLIED_TRANSPORT_TESTING_REGRESSION_EXPORT_HPP
#define LUMEX_APPLIED_TRANSPORT_TESTING_REGRESSION_EXPORT_HPP

#include <cstddef>
#include <cstdint>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "lumex/applied/transport/testing/LumexPacedReplay.hpp"
#include "lumex/applied/transport/testing/LumexVirtualClock.hpp"
#include "lumex/core/utility/attr/LumexAttributes.hpp"

namespace lumex
{
namespace applied
{
namespace transport
{
namespace testing
{
/// @brief Decisions on the exact input trace. The default denies export.
struct regression_review_t
{
  /// @brief Set all three decisions after reviewing the source recording.
  regression_review_t (bool permitted = false, bool whole = false,
                       bool resolved = false)
      : approved (permitted), complete (whole), unambiguous (resolved)
  {
  }

  bool approved;    ///< Permission to retain the selected bytes in source.
  bool complete;    ///< The analysis has the whole observation window.
  bool unambiguous; ///< The analyzer resolved the operation and response.
};

namespace regression_detail
{
template <typename Driver>
exchange_replay_result_t
verify (exchange_trace_t const &trace, std::vector<std::uint64_t> const &links,
        Driver driver)
{
  virtual_clock clock;
  paced_replay replay (trace, clock.source ());
  driver (replay, clock, links);
  if (clock.pending ())
    throw std::invalid_argument ("Unfinished replay timers");
  return replay.result ();
}

inline char const *
failure_name (exchange_replay_status status)
{
  switch (status)
    {
    case exchange_replay_status::unexpected_event:
      return "unexpected_event";
    case exchange_replay_status::byte_mismatch:
      return "byte_mismatch";
    case exchange_replay_status::length_mismatch:
      return "length_mismatch";
    case exchange_replay_status::report_mismatch:
      return "report_mismatch";
    case exchange_replay_status::pending:
    case exchange_replay_status::complete:
    default:
      throw std::invalid_argument ("An observed replay mismatch is required");
    }
}

// Encode only numbers and fixed labels. No path, message or user-supplied
// string can become source text. One fixture per translation unit.
inline std::string
render (exchange_trace_t const &sample,
        std::vector<std::uint64_t> const &links,
        std::vector<std::uint64_t> const &origins,
        exchange_replay_result_t const &failure)
{
  std::vector<std::uint8_t> buffer;
  if (!encode_exchange (sample, buffer))
    throw std::invalid_argument ("Cannot encode the selected recording");
  std::ostringstream out;
  out.exceptions (std::ios::badbit | std::ios::failbit);
  out.imbue (std::locale::classic ());
  out << "#ifndef LUMEX_REPLAY_FIXTURE_HPP\n#define LUMEX_REPLAY_FIXTURE_HPP\n"
         "namespace lumex_replay_fixture {\n"
         "struct event_t { unsigned long long source, link, elapsed_us; };\n"
         "constexpr event_t events[] = {\n";
  for (std::size_t i = 0; i < origins.size (); ++i)
    {
      auto const &event = sample.events[i];
      out << "  {" << origins[i] << ", "
          << links[static_cast<std::size_t> (event.link - 1)] << ", "
          << event.elapsed_us << "ULL},\n";
    }
  out << "};\nconstexpr char status[] = \"" << failure_name (failure.status)
      << "\";\nconstexpr unsigned sequence = " << failure.sequence
      << ";\nconstexpr unsigned offset = " << failure.offset
      << ";\nconstexpr unsigned expected = "
      << static_cast<unsigned> (failure.expected)
      << ";\nconstexpr unsigned actual = "
      << static_cast<unsigned> (failure.actual)
      << ";\nconstexpr unsigned char v1[] = {";
  std::size_t pos = 0;
  for (auto byte : buffer)
    {
      if (pos++ % 16 == 0)
        out << "\n  ";
      out << static_cast<unsigned> (byte) << ',';
    }
  out << "\n};\n}\n#endif\n";
  return out.str ();
}
} // namespace regression_detail

/**
 * @brief Emit a self-contained C++11 header for a verified replay mismatch.
 * @param input Unmodified complete recording. Keep it immutable throughout the
 * call.
 * @param links Increasing original link numbers selected by a reducer.
 * @param review Explicit permission and analysis of this recording.
 * @param retain Predicate approving each retained original event, including
 * metadata.
 * @param broken Copyable driver reproducing the first mismatch on both
 * recordings.
 * @param corrected Driver that must finish the reduced recording successfully.
 * @details Drivers receive a new paced_replay, its virtual_clock and the
 * original link numbers for that run. Create a fresh offline client each
 * time. Drain all operations before returning. Driver copies must not share
 * client state. Only whole connections are retained. The reduced trace is
 * limited to 1024 events and 64 KiB of payload. Include one generated
 * fixture per translation unit. Decode lumex_replay_fixture::v1 using
 * decode_exchange. events[sequence - 1] identifies the original failure.
 * @throws std::invalid_argument if review, recording, selection or replay
 * evidence is insufficient. Driver and predicate exceptions propagate.
 */
template <typename Retain, typename Broken, typename Corrected>
LUMEX_ATTRIBUTE_NODISCARD ("The fixture is returned without writing to disk")
std::string export_regression (exchange_trace_t const &input,
                               std::vector<std::uint64_t> const &links,
                               regression_review_t review, Retain retain,
                               Broken broken, Corrected corrected)
{
  if (!review.approved || !review.complete || !review.unambiguous
      || links.empty ())
    throw std::invalid_argument (
        "Explicit review and a nonempty selection are required");
  (void)exchange_replay (input);
  if (links.size () > 1024)
    throw std::invalid_argument ("Too many connections for a fixture");
  for (std::size_t i = 0; i < links.size (); ++i)
    if (!links[i] || links[i] > input.events.back ().link
        || (i && links[i - 1] >= links[i]))
      throw std::invalid_argument ("Invalid original link number");

  exchange_trace_t sample;
  sample.medium = input.medium;
  std::vector<std::uint64_t> all, origins;
  std::size_t index = 0;
  std::size_t available = 64 * 1024;
  for (auto const &event : input.events)
    {
      if (event.kind == exchange_kind::open)
        all.push_back (event.link);
      if (index < links.size () && event.link > links[index])
        ++index;
      if (index == links.size () || event.link != links[index])
        continue;
      if (sample.events.size () >= 1024 || event.bytes.size () > available
          || !retain (event))
        throw std::invalid_argument (
            "Event not approved or fixture too large");
      available -= event.bytes.size ();
      origins.push_back (event.sequence);
      sample.events.push_back (event);
      sample.events.back ().sequence = origins.size ();
      sample.events.back ().link = index + 1;
    }

  auto const before = regression_detail::verify (input, all, broken);
  (void)regression_detail::failure_name (before.status);
  auto const after = regression_detail::verify (sample, links, broken);
  if (before.status != after.status || !after.sequence
      || after.sequence > origins.size ()
      || origins[static_cast<std::size_t> (after.sequence - 1)]
             != before.sequence
      || before.offset != after.offset || before.expected != after.expected
      || before.actual != after.actual
      || before.elapsed_us != after.elapsed_us)
    throw std::invalid_argument ("The reduction changed the first mismatch");
  if (regression_detail::verify (sample, links, corrected).status
      != exchange_replay_status::complete)
    throw std::invalid_argument ("Corrected replay did not complete");
  return regression_detail::render (sample, links, origins, after);
}
} // namespace testing
} // namespace transport
} // namespace applied
} // namespace lumex

#endif // !LUMEX_APPLIED_TRANSPORT_TESTING_REGRESSION_EXPORT_HPP
