#include <algorithm>
#include <set>

#include <gtest/gtest.h>

#include "LumexSensorWire.hpp"
#include "lumex/applied/transport/testing/simulator/LumexOperationCases.hpp"

namespace
{
using namespace lumex_sensor_test;
using kind = tt::operation_case_kind;
using verdict = tt::operation_verdict;

verdict
exercise (tt::operation_model_t const &description,
          tt::operation_case_t const &test)
{
  auto const &op = description.at (test.row);
  auto const choice = test.kind;
  tt::operation_options_t opt;
  opt.refuse = choice == kind::refusal;
  opt.drop_ack = choice == kind::lost_ack;
  opt.include_optional = choice == kind::optional_reply;
  opt.extra_delay_us = choice == kind::delayed ? 5u : 0u;
  auto const &steps = op.rule.steps;
  std::uint8_t const boundary = choice == kind::reply_min ? 0 : 255;
  bool const field = choice == kind::reply_min || choice == kind::reply_max;
  if (choice == kind::request_min || choice == kind::request_max)
    return verdict::missing;
  auto const encode = encoder (description.revision);
  auto const send = [&] (tt::indexed_operation_t const &row, phase part)
    {
      auto data = encode (row, part);
      if (field)
        {
          // The Sensor reply payload begins after length, row, phase and
          // status.
          std::size_t offset = 4;
          for (std::size_t i = 0; i < test.field_index; ++i)
            offset += row.row->reply_fields[i].info.binary_size;
          data.at (offset) = boundary;
          data = frame (bytes_t (data.begin () + 1, data.end () - 1));
        }
      return data;
    };
  tt::operation_dispatch device (description);
  device.submit (0, 1, test.row, send, opt);
  if (choice == kind::retry)
    device.submit (0, 1, test.row, send, opt);
  std::vector<bytes_t> actual;
  auto collect = [&] (bytes_t const &bytes) { actual.push_back (bytes); };
  if (choice == kind::cancellation)
    {
      device.advance_to (1, collect);
      if (!device.cancel (1))
        return verdict::failed;
    }
  auto due = (opt.include_optional ? steps.back ().latest_us
                                   : steps.back ().earliest_us)
             + opt.extra_delay_us;
  if (!opt.refuse)
    {
      device.advance_to (due - 1, collect);
      if (choice != kind::cancellation && device.pending () != 1)
        return verdict::failed;
    }
  device.advance_to (due, collect);
  std::vector<bytes_t> expected;
  if (opt.refuse)
    expected.push_back (send (op, phase::refusal));
  else
    for (auto const &step : steps)
      {
        if ((step.optional && !opt.include_optional)
            || (opt.drop_ack && step.phase == phase::acknowledgement)
            || (choice == kind::cancellation
                && step.phase == phase::completion))
          continue;
        expected.push_back (send (op, step.phase));
      }
  if (field
      && (actual.empty ()
          || actual.front ().at (4 + test.field_index) != boundary))
    return verdict::failed;
  return actual == expected && device.pending () == 0
                 && device.actions () == (opt.refuse ? 0u : 1u)
             ? verdict::passed
             : verdict::failed;
}

TEST (OperationCases, ReportsEveryApplicableRowAndPhase)
{
  for (auto revision : { 2u, 4u })
    {
      auto const source = model (revision);
      auto const plan = tt::operation_cases (source);
      std::set<std::string> names;
      auto report = tt::run_operations (
          plan,
          [&] (tt::operation_case_t const &item)
            {
              EXPECT_TRUE (names.insert (item.name).second);
              SCOPED_TRACE (item.name);
              return exercise (source, item);
            });
      EXPECT_EQ (report.generated, report.executed);
      EXPECT_EQ (report.generated, report.passed);
      EXPECT_TRUE (report.failed.empty ());
      EXPECT_TRUE (report.missing.empty ());
      EXPECT_EQ (1u, names.count ("READ.v" + std::to_string (revision)
                                  + ".reply.1.min"));
      EXPECT_EQ (1u, names.count ("START.v" + std::to_string (revision)
                                  + ".lost_ack"));
      EXPECT_EQ (revision == 4 ? 1u : 0u, names.count ("START.v4.busy"));
      auto const repeat = tt::operation_cases (source);
      ASSERT_EQ (plan.generated.size (), repeat.generated.size ());
      for (std::size_t i = 0; i < plan.generated.size (); ++i)
        EXPECT_EQ (plan.generated[i].name, repeat.generated[i].name);
    }
}
TEST (OperationCases, CompletionBoundariesUseTheDeviceField)
{
  // The two-phase DSL indexes the reply kind rather than its completion
  // fields.
  for (auto value : { 0u, 255u })
    {
      tt::operation_dispatch device (model (4));
      tt::operation_options_t options;
      options.include_optional = true;
      device.submit (0, 1, "START",
                     encoder (4, static_cast<std::uint8_t> (value)), options);
      std::vector<bytes_t> replies;
      auto save = [&] (bytes_t const &f) { replies.push_back (f); };
      device.advance_to (1, save);
      ASSERT_EQ (1u, replies.size ());
      EXPECT_EQ ((bytes_t{ 4, 3, 2, 0, 5 }), replies.front ());
      device.advance_to (2, save);
      ASSERT_EQ (2u, replies.size ());
      EXPECT_EQ ((bytes_t{ 4, 3, 4, 0, 7 }), replies.back ());
      device.advance_to (3, save);
      ASSERT_EQ (3u, replies.size ());
      EXPECT_EQ (value == 0 ? (bytes_t{ 5, 3, 3, 0, 0, 6 })
                            : (bytes_t{ 5, 3, 3, 0, 255, 5 }),
                 replies.back ());
    }
}
TEST (OperationCases, GapsAreNotPasses)
{
  auto missing = rules ();
  missing.erase (missing.begin ());
  auto plan
      = tt::operation_cases (tt::validate_operations (table (), 2, missing));
  auto report = tt::run_operations (plan,
                                    [] (tt::operation_case_t const &item)
                                      {
                                        return item.kind == kind::refusal
                                                   ? verdict::failed
                                                   : verdict::missing;
                                      });
  EXPECT_EQ (2u, report.failed.size ());
  EXPECT_EQ (2u, report.executed);
  EXPECT_EQ (0u, report.passed);
  EXPECT_EQ (report.generated - 2 + 1, report.missing.size ());
  EXPECT_EQ ("VERSION", report.missing.front ());
}
}
