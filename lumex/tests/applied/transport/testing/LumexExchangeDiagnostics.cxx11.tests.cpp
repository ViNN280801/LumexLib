// Keep the command decoder and the decision to reset on open in this client.
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <istream>
#include <limits>
#include <locale>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/applied/transport/LumexTransport"
#include "lumex/applied/transport/testing/LumexExchangeDiagnostics.hpp"
#include "lumex/applied/transport/testing/LumexExchangeRecorder.hpp"
#include "lumex/applied/transport/testing/LumexExchangeReplay.hpp"

namespace
{
namespace tt = lumex::applied::transport::testing;
using bytes_t = std::vector<std::uint8_t>;
using kind = tt::exchange_kind;
using status = tt::exchange_replay_status;
using trace_t = tt::exchange_trace_t;

struct scenario_t
{
  unsigned links;
  unsigned fault_link;
  unsigned occurrence;
};

trace_t
record (unsigned links, bool mask = false)
{
  tt::exchange_options_t options;
  options.copy_payload = true;
  if (mask)
    options.masks.push_back ({ 1, 1 });
  tt::exchange_recorder recorder (tt::exchange_medium::stream, options);
  for (unsigned link = 1; link <= links; ++link)
    {
      auto const start = (link - 1) * 100;
      EXPECT_TRUE (recorder.record (start, link, kind::open));
      unsigned time = start;
      for (std::uint8_t level = 1; level <= 6; ++level)
        {
          time += 10;
          EXPECT_TRUE (recorder.record (time, link, kind::write,
                                        bytes_t{ 0x31, level }));
          if (level == 3)
            {
              time += 10;
              EXPECT_TRUE (
                  recorder.record (time, link, kind::write, bytes_t{ 0x32 }));
            }
        }
      EXPECT_TRUE (recorder.record (start + 80, link, kind::close));
    }
  return recorder.snapshot ();
}

struct run_t
{
  tt::exchange_replay_result_t result;
  bytes_t attempted;
  unsigned fired = 0;
};

// The client starts a new SET counter at each open. The POLL in the
// middle and the number of callbacks never affect the selection.
run_t
run (trace_t const &trace, scenario_t scenario, unsigned seed)
{
  asio::io_context context;
  tt::exchange_replay replay (trace);
  auto stream = replay.make_stream (context.get_executor ());
  auto const drain = [&context] ()
    {
      if (context.stopped ())
        context.restart ();
      context.poll ();
    };

  run_t trial;
  for (unsigned link = 1; link <= scenario.links; ++link)
    {
      stream.async_open ([] (std::error_code error) { EXPECT_FALSE (error); });
      drain ();
      EXPECT_TRUE (stream.is_open ());
      unsigned count = 0;
      for (unsigned index = 1; index <= 7; ++index)
        {
          bytes_t command = { 0x32 };
          if (index != 4)
            {
              ++count;
              command = { 0x31, static_cast<std::uint8_t> (count) };
              if (link == scenario.fault_link && count == scenario.occurrence)
                {
                  trial.fired = count;
                  command[1] ^= static_cast<std::uint8_t> (1u << (seed % 8));
                }
            }
          unsigned calls = 0;
          std::error_code error;
          stream.async_write_some (command,
                                   [&] (std::error_code ec, std::size_t size)
                                     {
                                       ++calls;
                                       error = ec;
                                       EXPECT_EQ (ec ? 0u : command.size (),
                                                  size);
                                     });
          drain ();
          EXPECT_EQ (1u, calls);
          if (error)
            {
              EXPECT_EQ (std::errc::protocol_error, error);
              trial.attempted = command;
              break;
            }
        }
      stream.close ();
      drain ();
      if (!trial.attempted.empty ())
        break;
    }
  trial.result = replay.result ();
  return trial;
}

// A whole link is the smallest independent unit of this fixture. Preserve
// the time origin and the medium. Strict replay checks the new lifecycle.
trace_t
one_link (trace_t const &trace, std::uint64_t link)
{
  trace_t candidate;
  candidate.medium = trace.medium;
  candidate.dropped = trace.dropped;
  for (auto const &event : trace.events)
    if (event.link == link)
      {
        candidate.events.push_back (event);
        auto &copy = candidate.events.back ();
        copy.link = 1;
        copy.sequence = candidate.events.size ();
      }
  return candidate;
}

bool
same_failure (run_t const &original, run_t const &reduced)
{
  auto const &a = original.result;
  auto const &b = reduced.result;
  return a.status == status::byte_mismatch && b.status == a.status
         && a.actual == b.actual && a.expected == b.expected
         && a.elapsed_us == b.elapsed_us && a.offset == b.offset
         && original.fired != 0 && original.fired == reduced.fired
         && original.attempted == reduced.attempted;
}

// Only the two synthetic opcodes and one public level field are printable.
std::string
decode (tt::exchange_event_t const &event, bytes_t const &attempted)
{
  if (event.payload != tt::exchange_payload::copied
      || event.kind != kind::write)
    return {};
  if (event.bytes == bytes_t{ 0x32 } && event.bytes == attempted)
    return "POLL";
  if (event.bytes.size () != 2 || event.bytes[0] != 0x31
      || attempted.size () != 2 || attempted[0] != 0x31)
    return {};
  return "SET level expected=" + std::to_string (event.bytes[1])
         + " actual=" + std::to_string (attempted[1]);
}

char const example_fixture[] = "lumex/examples/transport/exchange_failure.txt";

bool
read_scenario (std::istream &input, scenario_t &scenario)
{
  input.imbue (std::locale::classic ());
  return (input >> scenario.links >> scenario.fault_link
          >> scenario.occurrence)
         && (input >> std::ws).eof () && scenario.links >= 2
         && scenario.links <= 128 && scenario.fault_link >= 1
         && scenario.fault_link <= scenario.links && scenario.occurrence >= 1
         && scenario.occurrence <= 6;
}

// Only the fixed example path or three validated numbers reach the shell.
std::string
rerun_command (scenario_t scenario, unsigned seed, bool example)
{
  std::ostringstream out;
  out.imbue (std::locale::classic ());
  if (example)
    out << "LUMEX_EXCHANGE_FIXTURE=" << example_fixture;
  else
    out << "printf '%s\\n' '" << scenario.links << ' ' << scenario.fault_link
        << ' ' << scenario.occurrence << "' | LUMEX_EXCHANGE_FIXTURE=-";
  out << " ./build/bin/LumexTransportTestingCxx11Tests "
      << "--gtest_filter=LumexExchangeDiagnostics.Reproduce "
      << "--gtest_random_seed=" << seed;
  return out.str ();
}

TEST (LumexExchangeDiagnostics, CustomFixtureReproducesWithoutItsPath)
{
  std::istringstream input ("2 2 1\n");
  scenario_t scenario = {};
  ASSERT_TRUE (read_scenario (input, scenario));
  EXPECT_EQ ("printf '%s\\n' '2 2 1' | LUMEX_EXCHANGE_FIXTURE=- "
             "./build/bin/LumexTransportTestingCxx11Tests "
             "--gtest_filter=LumexExchangeDiagnostics.Reproduce "
             "--gtest_random_seed=17",
             rerun_command (scenario, 17, false));
  auto const trial = run (record (scenario.links), scenario, 17);
  EXPECT_EQ (11u, trial.result.sequence);
  EXPECT_EQ (2u, trial.result.link);
  EXPECT_EQ (status::byte_mismatch, trial.result.status);
  EXPECT_EQ (bytes_t ({ 0x31, 3 }), trial.attempted);
  std::istringstream invalid ("2 2 1 extra");
  EXPECT_FALSE (read_scenario (invalid, scenario));
  std::istringstream missing ("2 2");
  EXPECT_FALSE (read_scenario (missing, scenario));
  std::istringstream unreachable ("2 3 1");
  EXPECT_FALSE (read_scenario (unreachable, scenario));
}

TEST (LumexExchangeDiagnostics, Reproduce)
{
  scenario_t scenario = { 64, 37, 6 };
  auto const path = std::getenv ("LUMEX_EXCHANGE_FIXTURE");
  bool const example = !path || std::strcmp (path, example_fixture) == 0;
  if (path && std::strcmp (path, "-") == 0)
    {
      ASSERT_TRUE (read_scenario (std::cin, scenario));
    }
  else if (path)
    {
      std::ifstream input (path);
      ASSERT_TRUE (read_scenario (input, scenario));
    }
  auto const flag = GTEST_FLAG_GET (random_seed);
  auto const seed = flag > 0 ? static_cast<unsigned> (flag) : 17u;

  auto const trace = record (scenario.links);
  auto const original = run (trace, scenario, seed);
  auto const &failure = original.result;
  ASSERT_EQ (status::byte_mismatch, failure.status);
  ASSERT_EQ (scenario.fault_link, failure.link);
  ASSERT_EQ (scenario.occurrence, original.fired);
  ASSERT_EQ (kind::write, failure.expected);
  ASSERT_EQ (kind::write, failure.actual);
  ASSERT_EQ (1u, failure.offset);
  auto const step = scenario.occurrence + (scenario.occurrence > 3 ? 1u : 0u);
  ASSERT_EQ ((scenario.fault_link - 1) * 9 + 1 + step, failure.sequence);
  auto const deadline = scenario.fault_link * 100;
  EXPECT_EQ (deadline - 100 + step * 10, failure.elapsed_us);

  auto const reduced = one_link (trace, failure.link);
  ASSERT_EQ (9u, reduced.events.size ());
  EXPECT_LT (reduced.events.size (), trace.events.size ());
  scenario_t single = { 1, 1, scenario.occurrence };
  auto const rerun = run (reduced, single, seed);
  ASSERT_TRUE (same_failure (original, rerun));
  EXPECT_EQ (1u, rerun.result.link);
  EXPECT_EQ (1 + step, rerun.result.sequence);
  EXPECT_FALSE (same_failure (original, run (reduced, single, seed + 1)));
  single.fault_link = 0;
  auto const fixed = run (reduced, single, seed);
  EXPECT_EQ (status::complete, fixed.result.status);
  EXPECT_FALSE (same_failure (original, fixed));

  auto const &event = trace.events.at (failure.sequence - 1);
  auto const fields = decode (event, original.attempted);
  EXPECT_EQ ("SET level expected=" + std::to_string (scenario.occurrence)
                 + " actual="
                 + std::to_string (scenario.occurrence ^ (1u << (seed % 8))),
             fields);
  auto const report
      = tt::describe_exchange (trace, failure, deadline, original.fired);
  EXPECT_LE (report.size (), tt::KEXCHANGE_REPORT_BYTES);
  EXPECT_NE (std::string::npos,
             report.find ("expected=write(ok) actual=write(byte_mismatch)"));
  EXPECT_NE (std::string::npos,
             report.find ("remaining_us=" + std::to_string (100 - step * 10)));
  EXPECT_NE (std::string::npos,
             report.find ("fault_occurrence="
                          + std::to_string (scenario.occurrence)));

  std::ostringstream sample;
  sample.imbue (std::locale::classic ());
  sample << fields << '\n'
         << report << "events=" << trace.events.size ()
         << " reduced=" << reduced.events.size () << '\n'
         << rerun_command (scenario, seed, example) << '\n';
  EXPECT_LE (sample.str ().size (), 1536u);
  std::cout << sample.str ();
}

TEST (LumexExchangeDiagnostics, MasksSuppressEvenTheSyntheticDecoder)
{
  auto const trace = record (1);
  auto const trial = run (trace, { 1, 1, 6 }, 17);
  auto const masked = record (1, true);
  ASSERT_EQ (status::byte_mismatch, trial.result.status);
  auto const &event = masked.events.at (trial.result.sequence - 1);
  ASSERT_EQ (tt::exchange_payload::redacted, event.payload);
  EXPECT_TRUE (decode (event, trial.attempted).empty ());
  EXPECT_EQ ("POLL", decode (trace.events.at (4), { 0x32 }));
  EXPECT_TRUE (decode (trace.events.at (4), { 0x31 }).empty ());
  EXPECT_EQ ("event=8 link=1 offset=1 expected=write(ok) "
             "actual=write(byte_mismatch)\n"
             "elapsed_us=70 remaining_us=0 fault_occurrence=6\n"
             "  6 link=1 t_us=50 write(ok) bytes=2 redacted\n"
             "  7 link=1 t_us=60 write(ok) bytes=2 redacted\n"
             "> 8 link=1 t_us=70 write(ok) bytes=2 redacted\n"
             "  9 link=1 t_us=80 close(ok)\n",
             tt::describe_exchange (masked, trial.result, 1, trial.fired));
}

TEST (LumexExchangeDiagnostics, ShowsOnlyTheLocalWindow)
{
  auto const trace = record (128);
  auto const trial = run (trace, { 128, 2, 3 }, 17);
  auto const report = tt::describe_exchange (trace, trial.result, 130);
  EXPECT_EQ ("event=13 link=2 offset=1 expected=write(ok) "
             "actual=write(byte_mismatch)\n"
             "elapsed_us=130 remaining_us=0\n"
             "  11 link=2 t_us=110 write(ok) bytes=2\n"
             "  12 link=2 t_us=120 write(ok) bytes=2\n"
             "> 13 link=2 t_us=130 write(ok) bytes=2\n"
             "  14 link=2 t_us=140 write(ok) bytes=1\n"
             "  15 link=2 t_us=150 write(ok) bytes=2\n",
             report);
  EXPECT_LE (report.size (), tt::KEXCHANGE_REPORT_BYTES);
}

TEST (LumexExchangeDiagnostics, StartEndAndInconsistentPositions)
{
  auto trace = record (1);
  tt::exchange_replay replay (trace);
  auto const pending = replay.result ();
  EXPECT_EQ ("event=1 link=1 offset=0 expected=open(ok) actual=pending\n"
             "elapsed_us=0 remaining_us=0\n"
             "> 1 link=1 t_us=0 open(ok)\n"
             "  2 link=1 t_us=10 write(ok) bytes=2\n"
             "  3 link=1 t_us=20 write(ok) bytes=2\n",
             tt::describe_exchange (trace, pending, 0));
  auto end = run (trace, { 1, 0, 0 }, 17).result;
  EXPECT_EQ ("event=10 link=1 offset=0 expected=end actual=complete\n"
             "elapsed_us=80 remaining_us=20\n"
             "  8 link=1 t_us=70 write(ok) bytes=2\n"
             "  9 link=1 t_us=80 close(ok)\n",
             tt::describe_exchange (trace, end, 100));
  end.status = status::unexpected_event;
  end.actual = kind::open;
  EXPECT_NE (std::string::npos,
             tt::describe_exchange (trace, end, 100)
                 .find ("expected=end actual=open(unexpected_event)"));
  end.sequence = (std::numeric_limits<std::uint64_t>::max) ();
  EXPECT_EQ ("Invalid replay position\n",
             tt::describe_exchange (trace, end, 100));
  end.sequence = 0;
  EXPECT_EQ ("Invalid replay position\n",
             tt::describe_exchange (trace, end, 100));
  ++trace.events.front ().link;
  EXPECT_EQ ("Invalid replay position\n",
             tt::describe_exchange (trace, pending, 100));
  trace.dropped = 1;
  EXPECT_EQ ("Incomplete exchange: first_dropped=10 dropped=1\n",
             tt::describe_exchange (trace, pending, 100));
  trace.events.front ().sequence = 0;
  EXPECT_EQ ("Invalid or incomplete exchange\n",
             tt::describe_exchange (trace, pending, 100));
  EXPECT_EQ ("Invalid or incomplete exchange\n",
             tt::describe_exchange ({}, pending, 0));
}

TEST (LumexExchangeDiagnostics, UnknownValuesPreserveTheOtherField)
{
  auto const trace = record (1);
  auto result = tt::exchange_replay (trace).result ();
  result.actual = static_cast<kind> (255);
  result.status = status::unexpected_event;
  auto const operation = tt::describe_exchange (trace, result, 100);
  EXPECT_NE (std::string::npos,
             operation.find ("actual=unknown(unexpected_event)"));

  result.actual = kind::read;
  result.status = static_cast<status> (255);
  auto const outcome = tt::describe_exchange (trace, result, 100);
  EXPECT_NE (std::string::npos, outcome.find ("actual=read(unknown)"));
}

TEST (LumexExchangeDiagnostics, MissingPayloadAndExtremeMetadataStayBounded)
{
  auto trace = record (1);
  auto result = run (trace, { 1, 1, 3 }, 17).result;
  auto const maximum = (std::numeric_limits<std::uint64_t>::max) ();
  for (auto &event : trace.events)
    {
      event.elapsed_us = maximum;
      event.link = maximum;
      if (event.kind == kind::write)
        {
          event.payload = tt::exchange_payload::omitted;
          event.bytes.clear ();
          event.transferred = maximum;
          event.partial = true;
          event.error = std::make_error_code (std::errc::timed_out);
        }
    }
  result.elapsed_us = maximum;
  result.link = maximum;
  result.status = status::length_mismatch;
  auto const report = tt::describe_exchange (trace, result, 0, maximum);
  EXPECT_LE (report.size (), tt::KEXCHANGE_REPORT_BYTES);
  EXPECT_NE (std::string::npos, report.find ("write(error="));
  EXPECT_NE (std::string::npos, report.find (",partial)"));
  EXPECT_NE (std::string::npos, report.find ("actual=write(length_mismatch)"));
  EXPECT_NE (std::string::npos, report.find ("remaining_us=0"));
  EXPECT_NE (std::string::npos, report.find (" omitted"));
  result.status = status::report_mismatch;
  EXPECT_NE (std::string::npos, tt::describe_exchange (trace, result, 0)
                                    .find ("actual=write(report_mismatch)"));
}
} // namespace
