// Preflight must identify the first incompatible event before a link exists.
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/applied/transport/testing/LumexExchangeRecorder.hpp"
#include "lumex/applied/transport/testing/LumexExchangeReplay.hpp"

namespace
{
using namespace lumex::applied::transport::testing;

std::string
inspect (exchange_trace_t const &trace)
{
  try
    {
      exchange_replay checked (trace);
      return "ready";
    }
  catch (std::invalid_argument const &error)
    {
      return error.what ();
    }
}

exchange_trace_t
session ()
{
  exchange_options_t options;
  options.copy_payload = true;
  exchange_recorder recorder (exchange_medium::stream, options);
  std::vector<std::uint8_t> bytes = { 'H', 'I', 'D', 'E' };
  EXPECT_TRUE (recorder.record (0, 1, exchange_kind::open));
  EXPECT_TRUE (recorder.record (8, 1, exchange_kind::write, bytes));
  EXPECT_TRUE (recorder.record (17, 1, exchange_kind::read, bytes));
  EXPECT_TRUE (recorder.record (30, 1, exchange_kind::close));
  return recorder.snapshot ();
}

TEST (LumexReplayInspection, FirstProblemPrecedesBadTailAndMissingCompletions)
{
  auto trace = session ();
  ASSERT_EQ (4u, trace.events.size ());
  EXPECT_EQ ("ready", inspect (trace));
  auto &command = trace.events[1];
  auto &reply = trace.events[2];
  trace.dropped = 3;
  EXPECT_EQ ("event=5 dropped=3", inspect (trace));
  reply.sequence = 999;
  EXPECT_EQ ("event=3 link=1 t_us=17 read bytes=4: invalid metadata",
             inspect (trace));
  command.payload = exchange_payload::redacted;
  EXPECT_EQ ("event=2 link=1 t_us=8 write bytes=4: payload redacted",
             inspect (trace));
  command.payload = exchange_payload::omitted;
  command.bytes.clear ();
  EXPECT_EQ ("event=2 link=1 t_us=8 write bytes=4: payload omitted",
             inspect (trace));
}

TEST (LumexReplayInspection, UnknownOperationIdentifiesTheRejectedEvent)
{
  auto trace = session ();
  ASSERT_EQ (4u, trace.events.size ());
  trace.events[1].kind = static_cast<exchange_kind> (255);

  EXPECT_EQ ("event=2 link=1 t_us=8 unknown bytes=4: invalid metadata",
             inspect (trace));
}

class private_error final : public std::error_category
{
public:
  char const *
  name () const noexcept override
  {
    return "synthetic";
  }
  std::string
  message (int) const override
  {
    ADD_FAILURE () << "Unexpected formatting";
    return "HIDE";
  }
};

TEST (LumexReplayInspection, UnknownErrorDoesNotInvokeTheCategoryFormatter)
{
  private_error domain;
  auto trace = session ();
  ASSERT_EQ (4u, trace.events.size ());
  trace.events[2].error = std::error_code (42, domain);
  EXPECT_EQ (
      "event=3 link=1 t_us=17 read bytes=4: unsupported error domain or value",
      inspect (trace));
  EXPECT_FALSE (valid_exchange (trace));
}

TEST (LumexReplayInspection, UntrustedCountsDoNotDetermineReportSize)
{
  auto trace = session ();
  ASSERT_EQ (4u, trace.events.size ());
  trace.events.pop_back ();
  EXPECT_EQ ("event=4 link=1 missing close", inspect (trace));
  trace.events[2].link = 2;
  EXPECT_EQ ("event=3 link=2 t_us=17 read bytes=4: unexpected connection",
             inspect (trace));
  trace.events[1].transferred = (std::numeric_limits<std::uint64_t>::max) ();
  auto const text = inspect (trace);
  EXPECT_LT (text.size (), 200u);
  EXPECT_EQ (0u, text.find ("event=2 "));
  EXPECT_NE (std::string::npos, text.find ("invalid payload size"));
  EXPECT_EQ (std::string::npos, text.find ("HIDE"));
}
} // namespace
