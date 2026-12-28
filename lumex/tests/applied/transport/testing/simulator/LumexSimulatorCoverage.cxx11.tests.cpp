// Attach evidence from completed cases to the same index as the reference.
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/core/protocol/LumexProtocol"
#include "lumex/tests/applied/transport/protocol/client/LumexClientWireTables.hpp"
#include "lumex/tests/applied/transport/testing/simulator/LumexSimulatorTestSupport.hpp"
#include "lumex/tests/applied/transport/testing/simulator/LumexSimulatorTestTables.hpp"

namespace
{
namespace st = lumex_simulator_test;
namespace field = lumex::core::protocol::field;
using st::bytes_t;
using base = lumex_tests::wire_tables::plain_tower_t;

enum class light
{
  off,
  on
};

// clang-format off
#define LUMEX_PULSE_ROWS(X, X_AS) \
  X (PULSE, 0x12, "Flash once", (), (), (two_phase<u8_, u16_le_>), \
     (accepted_in (light::off, light::on)))
#define LUMEX_EXTRA_ROWS(X, X_AS) \
  X (DIM, 0x13, "Dim the light", (u8_), (level), (u8_), \
     (accepted_in (light::on)))
// clang-format on
LUMEX_PROTOCOL_EXTEND (pulsed_t, base, LUMEX_PULSE_ROWS);
LUMEX_PROTOCOL_EXTEND (tower_t, pulsed_t, LUMEX_EXTRA_ROWS);
#undef LUMEX_EXTRA_ROWS
#undef LUMEX_PULSE_ROWS

using bench_t = st::bench_t<tower_t>;
using evidence = std::map<st::index::row_t const *, std::string>;

struct report_t
{
  std::string reference;
  std::string coverage;
  std::vector<std::string> gaps;
};

report_t
report (st::index::protocol_index_t const &index, evidence const &cases)
{
  report_t result;
  result.reference = st::index::export_markdown (index);
  std::ostringstream lines;
  for (auto const &row : index.rows ())
    {
      auto const &entry = *row.entry;
      lines << entry.identifier << " accepted_in=";
      auto const states = entry.options.accepted_states;
      if (states.empty ())
        lines << "unknown";
      for (std::size_t i = 0; i < states.size (); ++i)
        lines << (i ? "," : "") << states[i];

      lines << " reply=";
      if (row.reply == st::index::reply_form::none)
        lines << "none";
      else if (row.reply == st::index::reply_form::single_field
               || row.reply == st::index::reply_form::layout)
        lines << "single";
      else if (row.reply_kind && *row.reply_kind)
        lines << row.reply_kind;
      else
        lines << "unknown";

      auto const found = cases.find (&row);
      if (found == cases.end ())
        {
          result.gaps.emplace_back (entry.identifier);
          lines << " GAP\n";
        }
      else
        lines << " checks=" << found->second << '\n';
    }
  result.coverage = lines.str ();
  return result;
}

template <typename Row>
void
check_sample (bench_t &bench, evidence &cases)
{
  bytes_t expected;
  ASSERT_TRUE ((
      st::layout::sample_reply_message<tower_t, Row> (expected).has_value ()));
  auto const reply = bench.call<Row> ();
  ASSERT_EQ (reply->calls, 1);
  ASSERT_FALSE (reply->error);
  ASSERT_EQ (reply->frame, expected);
  cases[bench_t::row_of<Row> ()] = "sample";
}

void
check_switch (bench_t &bench, evidence &cases)
{
  using row = tower_t::SET_LIGHT_t;
  auto const calls = std::make_shared<int> (0);
  ASSERT_TRUE (bench.device->on<row> (
      [&bench, calls] (st::layout::request_of<row>::type const &request)
        {
          ++*calls;
          auto const value = field::get<0> (request);
          bench.device->set_state (value);
          return value;
        }));
  ASSERT_EQ (bench.device->state (), 0);
  auto const reply = bench.call<row> (std::uint8_t (1));
  ASSERT_EQ (reply->calls, 1);
  ASSERT_FALSE (reply->error);
  ASSERT_EQ (*calls, 1);
  auto &checked = cases[bench_t::row_of<row> ()];
  checked = "handler";
  ASSERT_EQ (bench.device->state (), 1);
  checked += ",transition";
  // The dialogue returns a protocol message without SLIP delimiters.
  ASSERT_EQ (bench.stream_control->written (),
             (bytes_t{ 0xc0, 0x11, 1, 0xc0 }));
  ASSERT_EQ (reply->frame, (bytes_t{ 0x11, 1 }));
  checked += ",literal";
}

void
check_pulse (bench_t &bench, evidence &cases)
{
  using row = tower_t::PULSE_t;
  auto const before = bench.engine->statistics ().replies;
  auto const reply = bench.call<row> ();
  ASSERT_EQ (reply->calls, 1);
  ASSERT_FALSE (reply->error);
  ASSERT_EQ (bench.engine->statistics ().replies, before + 2);
  auto const decoded = st::dialogue::decode_reply_kind<tower_t, row> (
      st::view_of (reply->frame));
  ASSERT_TRUE (decoded.has_value ());
  ASSERT_EQ (decoded->part, st::dialogue::reply_part::completion);
  ASSERT_EQ (decoded->completion, 0);
  cases[bench_t::row_of<row> ()] = "sample(ack+completion)";
}

TEST (LumexSimulatorCoverage, NoReplyIsAnExplicitContract)
{
  using lab = lumex_tests::simulator_tables::lab_t;
  auto const result = report (st::bench_t<lab>::index_of (), {});
  EXPECT_NE (
      std::string::npos,
      result.coverage.find ("RESET accepted_in=unknown reply=none GAP\n"));
}

TEST (LumexSimulatorCoverage, OnlyTheNewCommandLacksACase)
{
  bench_t bench;
  evidence cases;
  check_switch (bench, cases);
  check_sample<tower_t::WHO_t> (bench, cases);
  check_sample<tower_t::STATUS_t> (bench, cases);
  check_pulse (bench, cases);
  ASSERT_FALSE (HasFailure ());

  auto const result = report (bench_t::index_of (), cases);
  std::cout << result.reference << result.coverage;
  EXPECT_NE (result.reference.find ("### DIM\n"), std::string::npos);
  EXPECT_NE (result.reference.find ("accepted in 0, 1"), std::string::npos);
  EXPECT_NE (result.reference.find ("two_phase (ACK:"), std::string::npos);
  EXPECT_EQ (result.gaps, (std::vector<std::string>{ "DIM" }));
  EXPECT_EQ (result.coverage,
             "WHO accepted_in=unknown reply=single checks=sample\n"
             "STATUS accepted_in=unknown reply=single checks=sample\n"
             "SET_LIGHT accepted_in=unknown reply=single "
             "checks=handler,transition,literal\n"
             "PULSE accepted_in=0,1 reply=two_phase (ACK: one field; "
             "completion: one field) checks=sample(ack+completion)\n"
             "DIM accepted_in=1 reply=single GAP\n");
}

TEST (LumexSimulatorCoverage, RunningOnlyOneCaseLeavesAllOtherRowsOpen)
{
  bench_t bench;
  evidence cases;
  check_sample<tower_t::STATUS_t> (bench, cases);
  auto const result = report (bench_t::index_of (), cases);
  EXPECT_EQ (result.gaps,
             (std::vector<std::string>{ "WHO", "SET_LIGHT", "PULSE", "DIM" }));
}
} // namespace
