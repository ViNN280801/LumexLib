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
 * @file LumexOperationModel.hpp
 * @brief Resolve operation rules against an indexed protocol revision.
 */
#ifndef LUMEX_APPLIED_TRANSPORT_TESTING_SIMULATOR_OPERATION_MODEL_HPP
#define LUMEX_APPLIED_TRANSPORT_TESTING_SIMULATOR_OPERATION_MODEL_HPP

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "lumex/core/protocol/LumexProtocol"

namespace lumex
{
namespace applied
{
namespace transport
{
namespace testing
{

enum class operation_phase
{
  reply,
  acknowledgement,
  busy,
  completion,
  refusal,
  cancel
};

/// Times in microseconds relative to the request, inclusive at both ends.
struct operation_step_t
{
  operation_phase phase;
  std::uint64_t earliest_us;
  std::uint64_t latest_us;
  bool optional;
};

/// The revision bounds are inclusive. A repeated write can be a retry only
/// when the device recognizes it as the same operation.
struct operation_rule_t
{
  std::string row;
  unsigned first_revision;
  unsigned last_revision;
  std::vector<operation_step_t> steps;
  bool refuse;
  bool cancel;
  bool deduplicate;
};

/// Own the behavior, but retain a pointer to the static protocol table.
struct indexed_operation_t
{
  core::protocol::index::row_t const *row;
  operation_rule_t rule;
};

struct operation_model_t
{
  unsigned revision;
  std::vector<indexed_operation_t> operations;
  std::vector<std::string> gaps;
  indexed_operation_t const &
  at (std::string const &name) const
  {
    for (auto const &op : operations)
      if (op.rule.row == name)
        return op;
    throw std::invalid_argument ("unsupported operation: " + name);
  }
};

namespace operation_detail
{
inline std::invalid_argument
invalid_rule (unsigned revision, std::string const &name, std::size_t state,
              std::string const &why)
{
  return std::invalid_argument ("revision=" + std::to_string (revision)
                                + " row=" + name + " state="
                                + std::to_string (state) + " " + why);
}
}

/// Validate all rules before selecting a revision. The index defines the
/// stable order, even when callers load their rules in a different order.
inline operation_model_t
validate_operations (core::protocol::index::protocol_index_t const &index,
                     unsigned revision,
                     std::vector<operation_rule_t> const &rules)
{
  using operation_detail::invalid_rule;
  operation_model_t model{ revision, {}, {} };
  for (std::size_t i = 0; i < rules.size (); ++i)
    {
      auto const &rule = rules[i];
      auto invalid = [&] (std::size_t state, std::string const &reason)
        { return invalid_rule (revision, rule.row, state, reason); };
      std::size_t matches = 0;
      for (auto const &row : index.rows ())
        if (rule.row == row.entry->identifier)
          {
            auto const &limits = row.entry->options;
            if (row.is_event)
              throw invalid (0, "event cannot accept requests");
            if (limits.has_firmware
                && (rule.first_revision < limits.firmware_from
                    || rule.last_revision > limits.firmware_to))
              throw invalid (0, "firmware not available");
            ++matches;
          }
      if (matches != 1)
        throw invalid (0, matches ? "ambiguous row" : "unknown row");
      if (rule.first_revision > rule.last_revision)
        throw invalid (0, "revision range");
      for (std::size_t j = 0; j < i; ++j)
        {
          auto const &other = rules[j];
          if (rule.row == other.row
              && rule.first_revision <= other.last_revision
              && other.first_revision <= rule.last_revision)
            throw invalid (0, "overlapping revisions");
        }
      bool ack = false, busy = false, terminal = false;
      std::uint64_t last = 0;
      std::size_t state = 0;
      for (auto const &step : rule.steps)
        {
          if (step.earliest_us > step.latest_us || step.earliest_us < last)
            throw invalid (state, "impossible timing");
          if (terminal
              || (step.optional && step.phase != operation_phase::busy))
            throw invalid (state, "ambiguous transition");
          if (state == 0 && step.phase == operation_phase::acknowledgement)
            ack = true;
          else if (ack && !busy && step.phase == operation_phase::busy)
            busy = true;
          else if ((state == 0 && step.phase == operation_phase::reply)
                   || (ack && step.phase == operation_phase::completion))
            terminal = true;
          else
            throw invalid (state, "ambiguous transition");
          last = step.latest_us;
          ++state;
        }
      if (!terminal)
        throw invalid (state, "missing terminal outcome");
    }
  for (auto const &row : index.rows ())
    {
      auto const &limits = row.entry->options;
      if (row.is_event
          || (limits.has_firmware
              && (revision < limits.firmware_from
                  || revision > limits.firmware_to)))
        continue;
      auto before = model.operations.size ();
      for (auto const &rule : rules)
        {
          if (rule.row == row.entry->identifier
              && revision >= rule.first_revision
              && revision <= rule.last_revision)
            model.operations.push_back ({ &row, rule });
        }
      if (model.operations.size () == before)
        model.gaps.emplace_back (row.entry->identifier);
    }
  return model;
}
}
}
}
}
#endif // !LUMEX_APPLIED_TRANSPORT_TESTING_SIMULATOR_OPERATION_MODEL_HPP
