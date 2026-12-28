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
 * @file LumexOperationAnalysis.hpp
 * @brief Offline matching of captured operations against a protocol revision.
 */
#ifndef LUMEX_APPLIED_TRANSPORT_TESTING_SIMULATOR_OPERATION_ANALYSIS_HPP
#define LUMEX_APPLIED_TRANSPORT_TESTING_SIMULATOR_OPERATION_ANALYSIS_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "lumex/applied/transport/error/LumexTransportErrc.hpp"
#include "lumex/applied/transport/testing/LumexExchangeInspection.hpp"
#include "lumex/applied/transport/testing/simulator/LumexOperationModel.hpp"

namespace lumex
{
namespace applied
{
namespace transport
{
namespace testing
{
/// @brief Each call sees one additional byte of a possible frame.
enum class operation_frame_status
{
  more,
  ready,
  invalid
};

/// @brief On ready, return a row of the index used to validate the model.
/// A null row identifies an unknown command. Only reads carry a phase.
struct operation_frame_t
{
  operation_frame_t (operation_frame_status state,
                     core::protocol::index::row_t const *entry,
                     operation_phase part, std::uint64_t id = 0)
      : status (state), row (entry), phase (part), correlation (id)
  {
  }
  operation_frame_status status;
  core::protocol::index::row_t const *row;
  operation_phase phase;
  /// A protocol-defined action ID. Zero means no ID was observed.
  std::uint64_t correlation;
};

/// @brief A session boundary or a decoded frame. Ranges include both ends.
/// @details All event numbers start at one. Multiple frames can share a
/// capture event. The final byte determines the time. For a read, latency
/// starts at the latest attempt. A missing report ID is -1.
struct operation_event_t
{
  std::uint64_t first_event;
  std::uint64_t last_event;
  std::uint64_t request_event;
  std::uint64_t link;
  std::uint64_t elapsed_us;
  std::uint64_t latency_us;
  std::string row;
  exchange_kind kind;
  operation_phase phase;
  int report_id;
  bool retry;
};

/// @brief Only metadata is retained. An empty issue means no divergence.
/// @details first_event identifies the first evidence of a failure. Zero
/// means no reliable event number. An incomplete or ambiguous analysis
/// cannot establish a safe replay selection.
struct operation_analysis_t
{
  bool ambiguous = false;
  bool incomplete = false;
  std::string issue;
  std::uint64_t first_event = 0;
  std::vector<operation_event_t> events;
};

namespace operation_detail
{
struct pending_t
{
  indexed_operation_t const *operation;
  std::size_t step;
  std::uint64_t sent;
  std::uint64_t event;
  int report;
  std::uint64_t correlation;
  std::vector<std::uint8_t> request;
};

struct prefix_t
{
  std::uint64_t first = 0;
  std::vector<std::uint8_t> bytes;
};

class analysis
{
public:
  explicit analysis (operation_model_t const &model) : model_ (model) {}

  template <typename Recognize>
  operation_analysis_t
  run (exchange_trace_t const &trace, Recognize &recognize)
  {
    if (!valid_exchange (trace) || trace.events.empty ())
      stop (0, "invalid or empty exchange", true);
    else if (model_.operations.size () > 1024)
      stop (0, "model limit", true);
    else
      {
        for (auto const &event : trace.events)
          {
            if (!consume (event, trace.medium, recognize))
              break;
          }
        if (result_.issue.empty ())
          {
            if (trace.dropped)
              stop (trace.events.size () + 1, "dropped events", true);
            else if (open_)
              stop (trace.events.size () + 1, "missing close", true);
          }
      }
    // A divergent prefix may still belong to an incomplete recording.
    if (trace.dropped
        || (!trace.events.empty ()
            && trace.events.back ().kind != exchange_kind::close))
      result_.incomplete = true;
    if (!result_.incomplete && !result_.issue.empty ())
      {
        std::uint64_t previous = 0;
        bool active = false;
        for (auto const &event : trace.events)
          {
            if (event.error)
              result_.incomplete = true;
            if (event.kind == exchange_kind::open)
              {
                if (active || event.link != ++previous)
                  result_.incomplete = true;
                active = true;
              }
            else if (event.link != previous || !active)
              result_.incomplete = true;
            else if (event.kind == exchange_kind::close)
              active = false;
            else if (event.payload != exchange_payload::copied
                     || (trace.medium == exchange_medium::datagram
                         && event.partial))
              result_.incomplete = true;
          }
      }
    return std::move (result_);
  }

private:
  bool
  stop (std::uint64_t number, char const *issue, bool incomplete = false)
  {
    result_.first_event = number;
    result_.issue = issue;
    result_.incomplete = incomplete;
    return false;
  }

  bool
  unknown (std::uint64_t number)
  {
    result_.ambiguous = true;
    return stop (number, "unknown request for reply");
  }

  static std::size_t
  required (pending_t const &pending)
  {
    auto const &steps = pending.operation->rule.steps;
    auto step = pending.step;
    while (step < steps.size () && steps[step].optional)
      ++step;
    return step;
  }

  template <typename Recognize>
  bool
  consume (exchange_event_t const &event, exchange_medium medium,
           Recognize &recognize)
  {
    auto const seq = event.sequence;
    auto const kind = event.kind;
    for (auto const &item : pending_)
      {
        auto const &steps = item.operation->rule.steps;
        auto const step = required (item);
        if (step >= steps.size ())
          return stop (seq, "invalid operation rule", true);
        if (event.elapsed_us - item.sent > steps[step].latest_us)
          return stop (seq, "deadline exceeded");
      }
    if (result_.events.size () >= 1024)
      return stop (seq, "report limit", true);
    operation_event_t out{ seq,
                           seq,
                           0,
                           event.link,
                           event.elapsed_us,
                           0,
                           {},
                           kind,
                           operation_phase::reply,
                           event.has_report_id
                               ? static_cast<int> (event.report_id)
                               : -1,
                           false };
    if (kind == exchange_kind::open)
      {
        if (open_ || event.link != ++link_)
          return stop (seq, "unexpected open", true);
        if (event.error)
          return stop (seq, "open failed", true);
        open_ = true;
        result_.events.push_back (out);
        return true;
      }
    if (!open_ || event.link != link_)
      return stop (seq, "unexpected connection", true);
    if (event.error)
      {
        if (event.error == std::errc::operation_canceled
            || error::is_transport_error (event.error,
                                          error::transport_errc::cancelled))
          return stop (seq, "local cancellation", true);
        return stop (seq, "transport error", true);
      }
    if (kind == exchange_kind::close)
      {
        if (!reads_.bytes.empty () || !writes_.bytes.empty ())
          return stop (seq, "truncated frame", true);
        if (!pending_.empty ())
          return stop (seq, "missing reply", true);
        open_ = false;
        result_.events.push_back (out);
        return true;
      }
    if (event.payload != exchange_payload::copied)
      return stop (seq, "missing or masked payload", true);
    bool const datagram = medium == exchange_medium::datagram;
    if (datagram && (event.partial || event.bytes.empty ()))
      return stop (seq, "incomplete datagram", true);

    auto &prefix = kind == exchange_kind::write ? writes_ : reads_;
    for (auto byte : event.bytes)
      {
        if (prefix.bytes.empty ())
          prefix.first = seq;
        if (prefix.bytes.size () >= 4096 || prefix.bytes.size () >= budget_)
          return stop (seq, "frame or work limit", true);
        prefix.bytes.push_back (byte);
        budget_ -= prefix.bytes.size ();
        auto const frame = recognize (kind, exchange_bytes_t (prefix.bytes));
        if (frame.status == operation_frame_status::more)
          continue;
        if (frame.status != operation_frame_status::ready)
          return stop (seq, "invalid frame", true);
        if (datagram && prefix.bytes.size () != event.bytes.size ())
          return stop (seq, "trailing datagram bytes", true);
        if (result_.events.size () >= 1024)
          return stop (seq, "report limit", true);
        out.first_event = prefix.first;
        if (!match (frame, prefix.bytes, out))
          return false;
        prefix.bytes.clear ();
      }
    if (datagram && !prefix.bytes.empty ())
      return stop (seq, "truncated datagram", true);
    return true;
  }

  bool
  match (operation_frame_t const &frame,
         std::vector<std::uint8_t> const &bytes, operation_event_t out)
  {
    indexed_operation_t const *operation = nullptr;
    for (auto const &candidate : model_.operations)
      if (candidate.row == frame.row)
        {
          operation = &candidate;
          break;
        }
    if (!frame.row || !operation)
      return stop (out.last_event, "unknown command", true);
    if (operation->rule.row.size () > 128)
      return stop (out.last_event, "row name limit", true);
    out.row = operation->rule.row;
    if (out.kind == exchange_kind::write)
      {
        out.request_event = out.first_event;
        for (auto &item : pending_)
          if (frame.correlation && frame.correlation == item.correlation
              && item.report == out.report_id)
            {
              if (item.operation != operation || !operation->rule.deduplicate
                  || item.request != bytes)
                return stop (out.last_event, "conflicting retry");
              item.sent = out.elapsed_us;
              item.step = 0;
              out.request_event = item.event;
              out.retry = true;
              result_.events.push_back (out);
              return true;
            }
        if (pending_.size () >= 64)
          return stop (out.last_event, "pending operation limit", true);
        pending_.push_back ({ operation, 0, out.elapsed_us, out.first_event,
                              out.report_id, frame.correlation, bytes });
        result_.events.push_back (out);
        return true;
      }

    auto match = pending_.end ();
    for (auto it = pending_.begin (); it != pending_.end (); ++it)
      if (it->operation == operation && it->report == out.report_id
          && (!frame.correlation || frame.correlation == it->correlation))
        {
          if (match != pending_.end ())
            return unknown (out.last_event);
          match = it;
        }
    if (match == pending_.end ())
      return stop (out.last_event, "unmatched reply");
    out.request_event = match->event;
    out.phase = frame.phase;
    out.latency_us = out.elapsed_us - match->sent;
    auto const &rule = operation->rule;
    auto const &steps = rule.steps;
    auto step = match->step;
    if ((frame.phase == operation_phase::refusal && rule.refuse && step == 0)
        || (frame.phase == operation_phase::cancel && rule.cancel))
      pending_.erase (match);
    else
      {
        if (step < steps.size () && steps[step].optional
            && steps[step].phase != out.phase)
          step = required (*match);
        if (step >= steps.size () || steps[step].phase != out.phase)
          return stop (out.last_event, "unexpected phase");
        if (out.latency_us < steps[step].earliest_us
            || out.latency_us > steps[step].latest_us)
          return stop (out.last_event, "phase timing");
        if (++step == steps.size ())
          pending_.erase (match);
        else
          match->step = step;
      }
    result_.events.push_back (out);
    return true;
  }

  operation_model_t const &model_;
  operation_analysis_t result_;
  bool open_ = false;
  std::uint64_t link_ = 0;
  std::size_t budget_ = 16 * 1024 * 1024;
  prefix_t reads_, writes_;
  std::vector<pending_t> pending_;
};
} // namespace operation_detail

/**
 * @brief Analyze a v1 exchange with a validated operation model.
 * @details recognize(kind, prefix) examines a borrowed frame prefix and
 * returns operation_frame_t. Check the envelope, checksum, row and phase.
 * Do not retain the span. Keep this callback bounded and free of I/O.
 * Each datagram must contain exactly one frame. Streams may split or combine
 * frames. A retry requires the same nonzero
 * correlation, report, row and bytes in a deduplicated operation. It restarts
 * the reply schedule and retains the original request event. Equal timestamps
 * retain their recorded order. An early failure ends the analysis.
 *
 * At most 1024 report entries, 64 pending requests, 4096 bytes per frame,
 * 128 bytes per row name and 16 MiB of cumulative prefix input are allowed.
 * The model is limited to 1024 indexed operations. Reported labels come
 * from the model. Input bytes are never copied to the report.
 */
template <typename Recognize>
LUMEX_ATTRIBUTE_NODISCARD ("Check the issue and evidence flags")
operation_analysis_t
    analyze_operations (exchange_trace_t const &trace,
                        operation_model_t const &model, Recognize recognize)
{
  return operation_detail::analysis (model).run (trace, recognize);
}

/// @brief Analyze a serialized v1 recording. Inspection explains decode
/// errors.
template <typename Recognize>
LUMEX_ATTRIBUTE_NODISCARD ("Check the issue and evidence flags")
operation_analysis_t
    analyze_operations (exchange_bytes_t input, operation_model_t const &model,
                        Recognize recognize)
{
  exchange_trace_t trace;
  if (!decode_exchange (input, trace))
    {
      operation_analysis_t result;
      result.incomplete = true;
      result.issue = inspect_exchange (input);
      return result;
    }
  return analyze_operations (trace, model, recognize);
}
} // namespace testing
} // namespace transport
} // namespace applied
} // namespace lumex

#endif // !LUMEX_APPLIED_TRANSPORT_TESTING_SIMULATOR_OPERATION_ANALYSIS_HPP
