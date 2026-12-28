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
 * @file LumexOperationCases.hpp
 * @brief Enumerate stable phase and field cases for indexed operations.
 */
#ifndef LUMEX_APPLIED_TRANSPORT_TESTING_SIMULATOR_OPERATION_CASES_HPP
#define LUMEX_APPLIED_TRANSPORT_TESTING_SIMULATOR_OPERATION_CASES_HPP

#include <cstddef>
#include <string>
#include <vector>

#include "lumex/applied/transport/testing/simulator/LumexOperationModel.hpp"

namespace lumex
{
namespace applied
{
namespace transport
{
namespace testing
{

enum class operation_case_kind
{
  successful,
  request_min,
  request_max,
  reply_min,
  reply_max,
  refusal,
  lost_ack,
  delayed,
  retry,
  cancellation,
  optional_reply
};
struct operation_case_t
{
  std::string name;
  std::string row;
  operation_case_kind kind;
  std::size_t field_index;
};
struct operation_cases_t
{
  std::vector<operation_case_t> generated;
  std::vector<std::string> missing;
};

/// A field case identifies the position in the index. The consumer selects
/// a legal boundary in the field's own domain (including units or enums).
inline operation_cases_t
operation_cases (operation_model_t const &model)
{
  using kind = operation_case_kind;
  operation_cases_t result;
  result.missing = model.gaps;
  for (auto const &op : model.operations)
    {
      auto const &row = *op.row;
      auto const &rule = op.rule;
      auto const prefix
          = rule.row + ".v" + std::to_string (model.revision) + ".";
      auto add = [&] (kind choice, std::string const &label, std::size_t field)
        {
          result.generated.push_back (
              { prefix + label, rule.row, choice, field });
        };
      add (kind::successful, "success", 0);
      for (std::size_t i = 0; i < row.request_count; ++i)
        {
          auto const field = "request." + std::to_string (i);
          add (kind::request_min, field + ".min", i);
          add (kind::request_max, field + ".max", i);
        }
      for (std::size_t i = 0; i < row.reply_count; ++i)
        {
          auto const field = "reply." + std::to_string (i);
          add (kind::reply_min, field + ".min", i);
          add (kind::reply_max, field + ".max", i);
        }
      if (rule.refuse)
        add (kind::refusal, "refusal", 0);
      for (auto const &step : rule.steps)
        {
          if (step.phase == operation_phase::acknowledgement)
            add (kind::lost_ack, "lost_ack", 0);
          if (step.optional)
            add (kind::optional_reply, "busy", 0);
        }
      add (kind::delayed, "delayed", 0);
      if (rule.deduplicate)
        add (kind::retry, "retry", 0);
      if (rule.cancel)
        add (kind::cancellation, "cancel", 0);
    }
  return result;
}

enum class operation_verdict
{
  passed,
  failed,
  missing
};
struct operation_coverage_t
{
  std::size_t generated = 0;
  std::size_t executed = 0;
  std::size_t passed = 0;
  std::vector<std::string> failed;
  std::vector<std::string> missing;
};

/// Keep gaps visible even if the selected runner cannot exercise a field.
template <class Runner>
operation_coverage_t
run_operations (operation_cases_t const &cases, Runner run)
{
  operation_coverage_t report;
  report.generated = cases.generated.size ();
  report.missing = cases.missing;
  for (auto const &test : cases.generated)
    {
      auto const verdict = run (test);
      if (verdict == operation_verdict::missing)
        {
          report.missing.push_back (test.name);
          continue;
        }
      ++report.executed;
      if (verdict == operation_verdict::passed)
        ++report.passed;
      else
        report.failed.push_back (test.name);
    }
  return report;
}
}
}
}
}
#endif // !LUMEX_APPLIED_TRANSPORT_TESTING_SIMULATOR_OPERATION_CASES_HPP
