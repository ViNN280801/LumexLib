// Two independent datagram captures and a separate model for a new request.
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/applied/transport/LumexTransport"
#include "lumex/applied/transport/testing/LumexExchangeRecorder.hpp"
#include "lumex/applied/transport/testing/LumexExchangeReplay.hpp"
#include "lumex/core/framing/LumexFraming"
#include "lumex/core/protocol/LumexProtocol"
#include "lumex/tests/applied/transport/testing/simulator/LumexProfileReference.hpp"
#include "lumex/tests/applied/transport/testing/simulator/LumexSimulatorClientFixture.hpp"

namespace
{
namespace tr = lumex::applied::transport;
namespace tt = tr::testing;
namespace fr = lumex::core::framing;
using namespace lumex_profile_test;
using status = tt::exchange_replay_status;
using tr::datagram::message_t;

struct observation_t
{
  tt::exchange_replay_result_t replay;
  std::error_code error;
  frames_t frames;
};

// Submit one operation at a time. The strict mock settles each on its
// strand, so a missing completion cannot leave this test waiting for I/O.
observation_t
observe (tt::exchange_trace_t const &trace, bool extra_request = false)
{
  observation_t result;
  asio::io_context context;
  tt::exchange_replay replay (trace);
  auto transport = replay.make_datagram (context.get_executor ());
  int calls = 0;
  auto const done = [&] (std::error_code error)
    {
      ++calls;
      result.error = error;
    };
  auto const poll = [&] ()
    {
      if (context.stopped ())
        context.restart ();
      context.poll ();
      EXPECT_EQ (calls, 1);
      calls = 0;
      return !result.error;
    };
  auto const send = [&] (bytes_t command)
    {
      message_t request;
      request.payload = std::move (command);
      transport.async_send (std::move (request), done);
      return poll ();
    };
  auto const read = [&] ()
    {
      transport.async_receive (
          [&] (std::error_code error, message_t response)
            {
              done (error);
              EXPECT_EQ (0, response.report_id);
              if (!error)
                result.frames.push_back (std::move (response.payload));
            });
      return poll ();
    };

  transport.async_open (done);
  if (poll () && send ({ 2, 1, 1 }) && read () && send ({ 2, 2, 2 }) && read ()
      && send ({ 2, 3, 3 }) && read () && read () && extra_request)
    send ({ 2, 4, 4 });
  transport.close ();
  if (context.stopped ())
    context.restart ();
  context.poll ();
  result.replay = replay.result ();
  return result;
}

observation_t
observe (frames_t const &replies, bool extra_request = false)
{
  return observe (capture (replies), extra_request);
}

struct fields_t
{
  unsigned version;
  unsigned value;
  unsigned counter;
  unsigned completion;
};

std::string
decode (observation_t const &observed, fields_t &fields)
{
  if (observed.error || observed.replay.status != status::complete)
    return "replay";
  auto const &frames = observed.frames;
  if (frames.size () != 4)
    return "sequence";
  for (std::size_t i = 0; i < frames.size (); ++i)
    {
      auto const issue = reply_issue (frames[i], i);
      if (!issue.empty ())
        return issue;
    }
  fields = { frames[0][4], frames[1][5], frames[1][6], frames[3][4] };
  return {};
}

enum class allowance
{
  version,
  counter
};

struct comparison_t
{
  std::string failure;
  std::vector<std::string> allowed;
};

comparison_t
compare (observation_t const &a, observation_t const &b,
         std::vector<allowance> const &exceptions = {})
{
  comparison_t result;
  fields_t left{}, right{};
  result.failure = decode (a, left);
  if (result.failure.empty ())
    result.failure = decode (b, right);
  if (!result.failure.empty ())
    return result;
  if (exceptions.empty ())
    {
      if (a.frames != b.frames)
        result.failure = "bytes";
      return result;
    }

  auto const check = [&] (allowance field, std::string const &name,
                          unsigned before, unsigned after)
    {
      if (before == after)
        return;
      for (auto allowed : exceptions)
        if (allowed == field)
          {
            result.allowed.push_back (name + " " + std::to_string (before)
                                      + " to " + std::to_string (after));
            return;
          }
      if (result.failure.empty ())
        result.failure = name;
    };
  check (allowance::version, "version", left.version, right.version);
  check (allowance::counter, "counter", left.counter, right.counter);
  if (left.value != right.value)
    result.failure = "value";
  else if (left.completion != right.completion)
    result.failure = "completion";
  return result;
}

TEST (ExchangeProfiles, IndependentSyntheticRunsHaveKnownOutcomes)
{
  auto const a = reference_a ();
  auto const b = reference_b ();
  EXPECT_EQ (evidence::synthetic_pair, classify (a, &b));
  for (auto sample : { &a, &b })
    {
      fields_t fields{};
      ASSERT_EQ ("", decode (observe (sample->trace), fields));
      EXPECT_EQ (sample->revision, fields.version);
      EXPECT_EQ (25u, fields.value);
      EXPECT_EQ (25u, fields.completion);
    }
  RecordProperty ("source", "synthetic");
  RecordProperty ("hardware_compatibility", "unknown");
}

TEST (ExchangeProfiles, ProvenanceAndSetupLimitTheConclusion)
{
  auto a = reference_a ();
  auto b = reference_b ();
  EXPECT_EQ (evidence::baseline, classify (a));
  auto repeat = a;
  repeat.run = "A2";
  EXPECT_EQ (evidence::baseline, classify (a, &repeat));
  b.run = a.run;
  EXPECT_EQ (evidence::inconclusive, classify (a, &b));
  b = reference_b ();
  b.origin = source::unknown;
  EXPECT_EQ (evidence::inconclusive, classify (b));
  b.origin = source::device;
  EXPECT_EQ (evidence::inconclusive, classify (a, &b));
  // Changing both labels still cannot establish independent acquisition.
  a.origin = source::device;
  EXPECT_EQ (evidence::review_required, classify (a, &b));

  a = reference_a ();
  for (auto member :
       { &reference_t::model, &reference_t::state, &reference_t::clock })
    {
      b = reference_b ();
      b.*member = "different";
      EXPECT_EQ (evidence::inconclusive, classify (a, &b));
      (a.*member).clear ();
      (b.*member).clear ();
      EXPECT_EQ (evidence::inconclusive, classify (a, &b));
      a = reference_a ();
    }
  b = reference_b ();
  b.trace.medium = tt::exchange_medium::stream;
  EXPECT_EQ (evidence::inconclusive, classify (a, &b));
  b = reference_b ();
  ASSERT_EQ (9u, b.trace.events.size ());
  b.trace.events[3].bytes = { 2, 4, 4 };
  EXPECT_EQ (evidence::inconclusive, classify (a, &b));
}

TEST (ExchangeProfiles, StrictByDefaultAndOnlyNamedChangesAreReported)
{
  auto const a = observe (revision_a ());
  auto const b = observe (revision_b ());
  ASSERT_EQ (status::complete, a.replay.status);
  ASSERT_EQ (status::complete, b.replay.status);
  EXPECT_EQ (a.frames, revision_a ());
  EXPECT_EQ (b.frames, revision_b ());
  EXPECT_TRUE (compare (a, a).failure.empty ());
  EXPECT_EQ ("bytes", compare (a, b).failure);
  EXPECT_EQ ("counter", compare (a, b, { allowance::version }).failure);
  EXPECT_EQ ("version", compare (a, b, { allowance::counter }).failure);

  auto const result
      = compare (a, b, { allowance::version, allowance::counter });
  EXPECT_TRUE (result.failure.empty ()) << result.failure;
  ASSERT_EQ (result.allowed.size (), 2u);
  EXPECT_EQ ("version 2 to 4", result.allowed[0]);
  EXPECT_EQ ("counter 9 to 13", result.allowed[1]);
  RecordProperty ("allowed", result.allowed[0] + ", " + result.allowed[1]);
  EXPECT_TRUE (compare (b, b, { allowance::version }).allowed.empty ());
}

TEST (ExchangeProfiles, SemanticExceptionsNeverRelaxTheWireContract)
{
  auto const a = observe (revision_a ());
  auto const reject
      = [&] (std::size_t index, bytes_t frame, char const *reason)
    {
      SCOPED_TRACE (reason);
      auto changed = revision_b ();
      changed[index] = std::move (frame);
      auto const b = observe (changed);
      ASSERT_EQ (status::complete, b.replay.status);
      EXPECT_EQ (
          reason,
          compare (a, b, { allowance::version, allowance::counter }).failure);
      EXPECT_EQ (
          reason,
          compare (b, a, { allowance::version, allowance::counter }).failure);
    };
  reject (0, {}, "length");
  reject (0, { 4, 1, 1, 0, 4, 6 }, "length");
  // A wider value changes the layout despite a correct length and sum.
  reject (1, { 8, 2, 1, 0, 1, 0, 25, 13, 42 }, "length");
  reject (0, { 5, 1, 1, 0, 4, 5 }, "checksum");
  reject (1, { 7, 2, 1, 0, 1, 25, 13, 38 }, "checksum");
  reject (1, { 7, 7, 1, 0, 1, 25, 13, 47 }, "command");
  reject (1, { 7, 2, 1, 0, 2, 25, 13, 43 }, "unit");
  reject (2, { 4, 3, 3, 0, 6 }, "phase");
  reject (2, { 4, 3, 2, 1, 6 }, "status");
  reject (3, { 5, 3, 2, 0, 25, 30 }, "phase");
}

TEST (ExchangeProfiles, ReadingAndCompletionRemainExact)
{
  auto const a = observe (revision_a ());
  auto changed = revision_b ();
  changed[1] = { 7, 2, 1, 0, 1, 26, 13, 43 };
  EXPECT_EQ ("value", compare (a, observe (changed),
                               { allowance::version, allowance::counter })
                          .failure);
  changed = revision_b ();
  changed[3] = { 5, 3, 3, 0, 26, 32 };
  EXPECT_EQ ("completion", compare (a, observe (changed),
                                    { allowance::version, allowance::counter })
                               .failure);
}

TEST (ExchangeProfiles, AckAloneCannotCompleteTheCommand)
{
  auto incomplete = revision_b ();
  incomplete.pop_back ();
  auto const observed = observe (incomplete);
  EXPECT_EQ (std::errc::protocol_error, observed.error);
  EXPECT_EQ (status::unexpected_event, observed.replay.status);
  EXPECT_EQ (kind::read, observed.replay.actual);
  EXPECT_EQ (kind::close, observed.replay.expected);
  EXPECT_EQ (8u, observed.replay.sequence);
  EXPECT_EQ ("replay", compare (observe (revision_a ()), observed).failure);
}

TEST (ExchangeProfiles, UnrecordedRequestStopsReplay)
{
  auto const observed = observe (revision_b (), true);
  EXPECT_EQ (std::errc::protocol_error, observed.error);
  EXPECT_EQ (status::unexpected_event, observed.replay.status);
  EXPECT_EQ (kind::write, observed.replay.actual);
  EXPECT_EQ (kind::close, observed.replay.expected);
  EXPECT_EQ (9u, observed.replay.sequence);
}

// Only the new operation belongs to this model. Its answers cannot enter
// the comparison of recorded replies above.
struct header_t
{
  using lumex_vocabulary = tr::protocol::dialogue::vocabulary_t;
  using key_reader = lumex::core::protocol::index::key_at<0, 1>;
};
using wire_t = fr::stage::pipeline<fr::length::length_prefix_codec,
                                   fr::stage::checksum_stage<fr::stage::sum8>>;
#define PROFILE_ROWS(X, X_AS)                                                 \
  X (NEXT, 4, "Advance the counter", (), (), (u8_), (timeout (100)))
LUMEX_PROTOCOL_DEFINE (model_t, wire_t, header_t, PROFILE_ROWS);
#undef PROFILE_ROWS

TEST (ExchangeProfiles, NewRequestUsesAFreshStatefulModel)
{
  std::uint8_t counter = 40;
  std::vector<std::uint8_t> answers;
  asio::io_context context;
  tt::virtual_clock clock;
  tt::mock_options_t options;
  options.timers = clock.source ();
  lumex_simulator_test::client_fixture<model_t> model (
      context.get_executor (), clock, options,
      lumex_simulator_test::medium::datagram);
  ASSERT_TRUE (model.client);
  ASSERT_TRUE (model.device->on<model_t::NEXT_t> (
      [&] (tt::device_simulator<model_t>::request_of<model_t::NEXT_t> const &)
        { return ++counter; }));
  for (int i = 0; i < 2; ++i)
    {
      model.client->NEXT (
          [&] (std::error_code error, std::uint8_t value)
            {
              EXPECT_FALSE (error) << error.message ();
              answers.push_back (value);
            });
      model.advance (std::chrono::milliseconds (1));
    }
  EXPECT_EQ ((bytes_t{ 41, 42 }), answers);
  auto const sent = model.datagram->control.sent ();
  ASSERT_EQ (sent.size (), 2u);
  for (auto const &message : sent)
    EXPECT_EQ ((bytes_t{ 2, 4, 4 }), message.payload);
}
} // namespace
