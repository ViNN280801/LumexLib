// Shared wire references for the synthetic datagram procedure.
#ifndef LUMEX_TESTS_APPLIED_TRANSPORT_TESTING_SIMULATOR_PROFILE_REFERENCE_HPP
#define LUMEX_TESTS_APPLIED_TRANSPORT_TESTING_SIMULATOR_PROFILE_REFERENCE_HPP

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/applied/transport/testing/LumexExchangeRecorder.hpp"
#include "lumex/applied/transport/testing/LumexExchangeReplay.hpp"
#include "lumex/core/framing/LumexFraming"

namespace lumex_profile_test
{
namespace tt = lumex::applied::transport::testing;
using bytes_t = std::vector<std::uint8_t>;
using frames_t = std::vector<bytes_t>;
using kind = tt::exchange_kind;

inline frames_t
requests ()
{
  return { { 2, 1, 1 }, { 2, 2, 2 }, { 2, 3, 3 } };
}

// Each reply holds length, command, phase, status, data and sum8.
// Keep the check bytes literal, independent of both decoder and model.
inline frames_t
revision_a ()
{
  return { { 5, 1, 1, 0, 2, 4 },
           { 7, 2, 1, 0, 1, 25, 9, 38 },
           { 4, 3, 2, 0, 5 },
           { 5, 3, 3, 0, 25, 31 } };
}

inline frames_t
revision_b ()
{
  return { { 5, 1, 1, 0, 4, 6 },
           { 7, 2, 1, 0, 1, 25, 13, 42 },
           { 4, 3, 2, 0, 5 },
           { 5, 3, 3, 0, 25, 31 } };
}

inline tt::exchange_trace_t
capture (frames_t const &replies)
{
  tt::exchange_options_t options;
  options.copy_payload = true;
  tt::exchange_recorder recorder (tt::exchange_medium::datagram, options);
  auto const commands = requests ();
  std::uint64_t time = 0;
  EXPECT_TRUE (recorder.record (time++, 1, kind::open));
  for (std::size_t i = 0; i < replies.size (); ++i)
    {
      if (i < commands.size ())
        EXPECT_TRUE (recorder.record (time++, 1, kind::write, commands[i]));
      EXPECT_TRUE (recorder.record (time++, 1, kind::read, replies[i]));
    }
  EXPECT_TRUE (recorder.record (15, 1, kind::close));
  return recorder.snapshot ();
}

// Validate the envelope before identifying the response. A swapped pair
// can have different lengths and still contain two well-formed datagrams.
inline std::string
reply_issue (bytes_t const &frame, std::size_t index)
{
  namespace fr = lumex::core::framing;
  struct layout_t
  {
    std::size_t length;
    unsigned command;
    unsigned phase;
  };
  layout_t const layout[]
      = { { 5, 1, 1 }, { 7, 2, 1 }, { 4, 3, 2 }, { 5, 3, 3 } };
  if (index >= 4)
    return "sequence";
  auto const &row = layout[index];
  if (frame.size () < 5 || frame.size () - 1 != frame.front ())
    return "length";
  fr::codec::bytes_view_t const body (frame.data () + 1, frame.size () - 2);
  if (fr::stage::sum8::compute (body) != frame.back ())
    return "checksum";
  if (frame[1] != row.command)
    return "command";
  if (frame[2] != row.phase)
    return "phase";
  if (frame.front () != row.length)
    return "length";
  if (frame[3] != 0)
    return "status";
  if (index == 1 && frame[4] != 1)
    return "unit";
  return {};
}

enum class source
{
  unknown,
  synthetic,
  device
};

struct reference_t
{
  source origin;
  std::string run;
  std::string model;
  unsigned revision;
  std::string state;
  std::string clock;
  tt::exchange_trace_t trace;
};

inline reference_t
reference_a ()
{
  return {
    source::synthetic,      "A", "Sensor", 2, "idle, input 25", "virtual us",
    capture (revision_a ())
  };
}

inline reference_t
reference_b ()
{
  return {
    source::synthetic,      "B", "Sensor", 4, "idle, input 25", "virtual us",
    capture (revision_b ())
  };
}

enum class evidence
{
  inconclusive,
  baseline,
  synthetic_pair,
  review_required
};

// A replayable trace can still belong to a different experiment. Require
// one successful connection and all three sends, leaving replies to the
// comparison so an absent response is distinguishable from lost evidence.
inline bool
usable (reference_t const &sample)
{
  if (sample.origin == source::unknown || sample.run.empty ()
      || sample.model.empty () || !sample.revision || sample.state.empty ()
      || sample.clock.empty ()
      || sample.trace.medium != tt::exchange_medium::datagram)
    return false;
  try
    {
      tt::exchange_replay checked (sample.trace);
    }
  catch (std::invalid_argument const &)
    {
      return false;
    }
  auto const commands = requests ();
  std::uint64_t const send_offsets_us[] = { 1, 3, 5 };
  std::size_t sent = 0;
  std::uint64_t last_send = 0;
  for (auto const &event : sample.trace.events)
    {
      if (event.link != 1 || event.has_report_id || event.error)
        return false;
      if (event.kind == kind::write)
        {
          if (sent == commands.size () || event.bytes != commands[sent])
            return false;
          auto const opened = sample.trace.events.front ().elapsed_us;
          if (event.elapsed_us - opened != send_offsets_us[sent])
            return false;
          ++sent;
          last_send = event.elapsed_us;
        }
    }
  return sent == commands.size ()
         && sample.trace.events.back ().elapsed_us - last_send >= 10;
}

inline evidence
classify (reference_t const &a, reference_t const *b = nullptr)
{
  if (!usable (a))
    return evidence::inconclusive;
  if (!b)
    return evidence::baseline;
  if (!usable (*b) || a.run == b->run || a.origin != b->origin
      || a.model != b->model || a.state != b->state || a.clock != b->clock)
    return evidence::inconclusive;
  if (a.revision == b->revision)
    return evidence::baseline;
  return a.origin == source::synthetic ? evidence::synthetic_pair
                                       : evidence::review_required;
}
} // namespace lumex_profile_test

#endif // !LUMEX_TESTS_APPLIED_TRANSPORT_TESTING_SIMULATOR_PROFILE_REFERENCE_HPP
