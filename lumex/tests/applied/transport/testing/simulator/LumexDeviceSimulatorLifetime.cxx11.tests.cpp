// The device simulator on a bare mock, with no dialogue engine: bytes and
// datagrams written by hand (split, joined, damaged, of another report), the
// life of the simulator (destroyed inside a handler or a generator, while a
// stream runs, after or before its io_context, a handler that throws, no
// capture cycle) and its use from other threads. The lab table of the
// simulator tests.

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <future>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/applied/transport/LumexTransport"
#include "lumex/core/framing/LumexFraming"
#include "lumex/tests/applied/transport/testing/simulator/LumexSimulatorRawBench.hpp"
#include "lumex/tests/applied/transport/testing/simulator/LumexSimulatorTestTables.hpp"
#include "lumex/tests/support/LumexTestThreads.hpp"

namespace
{
namespace tr = lumex::applied::transport;
namespace fr = lumex::core::framing;
namespace field = lumex::core::protocol::field;
namespace layout = lumex::core::protocol::layout;
namespace tables = lumex_tests::simulator_tables;
using lab = tables::lab_t;
using bytes_t = std::vector<std::uint8_t>;
using ms = std::chrono::milliseconds;
using device_t = tr::testing::device_simulator<lab>;
using lumex_simulator_test::datagram_bench_t;
using lumex_simulator_test::drain;
using lumex_simulator_test::framed;
using lumex_simulator_test::frames_of;
using lumex_simulator_test::info_request;
using lumex_simulator_test::raw_bench_t;
using tables::bytes;

// Start each batch with one configuration between served requests. Then
// race the remaining changes against the writes. Bounding the batch keeps
// repeated stream cancellations from feeding poll() indefinitely.
template <typename Configure, typename Serve>
void
serve_while_configuring (int groups, Configure configure, Serve serve)
{
  int const batch = 10;
  for (int first = 0; first < groups; first += batch)
    {
      int const last = std::min (first + batch, groups);
      lumex_test::Rendezvous start (2);
      // The future joins even if serve throws. After the rendezvous the
      // worker can finish without any further signal from this thread.
      auto worker = std::async (std::launch::async,
                                [&configure, &start, first, last] () -> int
                                  {
                                    configure (first);
                                    if (!start.meet (5000))
                                      return 0;
                                    int rounds = 1;
                                    for (int i = first + 1; i < last; ++i)
                                      {
                                        configure (i);
                                        ++rounds;
                                      }
                                    return rounds;
                                  });
      bool const ready = start.meet (5000);
      if (ready)
        for (int i = first; i < last; ++i)
          serve ();
      int const rounds = worker.get ();
      ASSERT_TRUE (ready);
      ASSERT_EQ (rounds, last - first);
    }
}
} // namespace

// --- the wire

TEST (LumexDeviceSimulatorWire, Simulator_RequestSplitInManyWritesIsAnswered)
{
  raw_bench_t bench;
  bytes_t const wire = framed (info_request ());
  for (std::size_t i = 0; i < wire.size (); ++i)
    bench.write (bytes_t (1, wire[i]));
  ASSERT_EQ (bench.replies ().size (), 1u);
  bytes_t sample;
  layout::sample_reply_message<lab, lab::INFO_t> (sample);
  EXPECT_EQ (bench.replies ()[0], sample);
}

TEST (LumexDeviceSimulatorWire, Simulator_TwoRequestsInOneWriteAreBothAnswered)
{
  raw_bench_t bench;
  bytes_t wire = framed (info_request ());
  bytes_t const second = framed (bytes ({ 0x22 }));
  wire.insert (wire.end (), second.begin (), second.end ());
  bench.write (wire);
  std::vector<bytes_t> const replies = bench.replies ();
  ASSERT_EQ (replies.size (), 2u);
  EXPECT_EQ (replies[1], bytes ({ 0x06 }));
  EXPECT_EQ (bench.device->statistics ().requests, 2u);
}

TEST (LumexDeviceSimulatorWire, Simulator_NoiseAndDamagedFramesAreCounted)
{
  raw_bench_t bench;
  // A frame longer than any the codec keeps, with no delimiter in it.
  bench.write (bytes_t (70000, 0xAB));
  bench.write (bytes ({ 0xC0 }));
  EXPECT_GE (bench.device->statistics ().framing_errors, 1u);
  EXPECT_TRUE (bench.replies ().empty ());
  // Bytes of every value, in short frames: the device survives them and
  // still answers the next good request.
  bytes_t noise;
  for (int value = 0; value < 256; ++value)
    {
      noise.push_back (static_cast<std::uint8_t> (value));
      if (value % 7 == 0)
        noise.push_back (0xC0);
    }
  bench.write (noise);
  bench.write (framed (info_request ()));
  ASSERT_FALSE (bench.replies ().empty ());
  bytes_t sample;
  layout::sample_reply_message<lab, lab::INFO_t> (sample);
  EXPECT_EQ (bench.replies ().back (), sample);
}

TEST (LumexDeviceSimulatorWire, Simulator_ARefusalSendsExactlyOneMessage)
{
  raw_bench_t bench;
  field::layout_value_t<tables::reject_t> nak;
  nak.code () = 3;
  nak.detail () = 0x0A0B;
  ASSERT_TRUE (bench.device->refuse_with<lab::MOVE_t> (nak));
  // Of the mark: the NAK that was set, and nothing after it.
  bytes_t const move = framed (bytes ({ 0x21, 0x01 }));
  for (std::size_t round = 1; round <= 3; ++round)
    {
      bench.write (move);
      EXPECT_EQ (bench.replies ().size (), round);
      EXPECT_EQ (bench.device->statistics ().replies, round);
      EXPECT_EQ (bench.device->statistics ().refused, round);
    }
  EXPECT_EQ (bench.replies ().back (), bytes ({ 0x21, 0x03, 0x0B, 0x0A }));
  // Of the state, with the sample NAK.
  EXPECT_TRUE (bench.device->reset_nak<lab::MOVE_t> ());
  bench.device->set_state (
      static_cast<std::int64_t> (tables::lab_state::busy));
  bench.write (move);
  EXPECT_EQ (bench.replies ().size (), 4u);
  EXPECT_EQ (bench.device->statistics ().replies, 4u);
  EXPECT_EQ (bench.replies ().back (), bytes ({ 0x21, 0x00, 0x00, 0x00 }));
  // Of a reply that cannot be read, with a NAK that was set.
  field::layout_value_t<tables::code_t> ask_nak;
  ask_nak.code () = 6;
  ASSERT_TRUE (bench.device->set_nak<lab::PARAM_ASK_t> (ask_nak));
  bench.write (framed (bytes ({ 0x42, 0x04 })));
  EXPECT_EQ (bench.replies ().size (), 5u);
  EXPECT_EQ (bench.device->statistics ().replies, 5u);
  EXPECT_EQ (bench.replies ().back (), bytes ({ 0x42, 0x06 }));
}

TEST (LumexDeviceSimulatorWire,
      Simulator_DatagramOfAnotherReportIsNotForTheDevice)
{
  datagram_bench_t bench (7);
  bench.send (8, framed (info_request ()));
  EXPECT_TRUE (bench.received.empty ());
  EXPECT_EQ (bench.device->statistics ().foreign_reports, 1u);
  bench.send (7, framed (info_request ()));
  ASSERT_EQ (bench.received.size (), 1u);
  EXPECT_EQ (bench.received[0].report_id, 7);
  EXPECT_EQ (bench.device->statistics ().requests, 1u);
}

TEST (LumexDeviceSimulatorWire,
      Simulator_DatagramHoldsWholeFramesAndTheCodecStartsAfresh)
{
  datagram_bench_t bench (3);
  // Two frames in one datagram: two replies, in two datagrams.
  bytes_t two = framed (info_request ());
  bytes_t const stop = framed (bytes ({ 0x22 }));
  two.insert (two.end (), stop.begin (), stop.end ());
  bench.send (3, two);
  EXPECT_EQ (bench.received.size (), 2u);
  // The head of a frame in one datagram is not completed by the next one.
  bytes_t const whole = framed (info_request ());
  bench.send (3, bytes_t (whole.begin (), whole.begin () + 2));
  bench.send (3, bytes_t (whole.begin () + 2, whole.end ()));
  EXPECT_EQ (bench.received.size (), 2u);
  EXPECT_GE (bench.device->statistics ().framing_errors, 1u);
  // An empty datagram is nothing.
  bench.send (3, bytes_t ());
  EXPECT_EQ (bench.received.size (), 2u);
}

// --- the life of the simulator

TEST (LumexDeviceSimulatorLifetime,
      Simulator_DestroyedInsideAHandlerAnswersNothing)
{
  raw_bench_t bench;
  bench.device->on<lab::INFO_t> (
      [&bench] (layout::request_of<lab::INFO_t>::type const &)
        { bench.device.reset (); });
  bench.write (framed (info_request ()));
  bench.advance (ms (100));
  EXPECT_FALSE (bench.device);
  EXPECT_TRUE (bench.replies ().empty ());
  // The mock is free of the observer: a further write is just a write.
  bench.write (framed (info_request ()));
  EXPECT_TRUE (bench.replies ().empty ());
}

TEST (LumexDeviceSimulatorLifetime,
      Simulator_DestroyedInsideAStreamGeneratorEndsTheStream)
{
  raw_bench_t bench;
  int made = 0;
  bench.device->start_stream_with<lab::LEVEL_t> (
      [&bench, &made] ()
        {
          if (++made == 2)
            bench.device.reset ();
          return std::uint8_t (1);
        });
  bench.advance (ms (2000));
  EXPECT_EQ (made, 2);
  EXPECT_FALSE (bench.device);
  // The first message went out; the one being made when the device died did
  // not.
  EXPECT_EQ (bench.replies ().size (), 1u);
  EXPECT_EQ (bench.clock.pending (), 0u);
}

TEST (LumexDeviceSimulatorLifetime,
      Simulator_DestroyedWhileAStreamRunsLeavesNoWait)
{
  raw_bench_t bench;
  bench.device->start_streams ();
  bench.device->after (ms (5000), [] () {});
  bench.advance (ms (350));
  std::size_t const before = bench.replies ().size ();
  EXPECT_GE (before, 3u);
  bench.device.reset ();
  bench.advance (ms (6000));
  EXPECT_EQ (bench.replies ().size (), before);
  EXPECT_EQ (bench.clock.pending (), 0u);
}

TEST (LumexDeviceSimulatorLifetime,
      Simulator_HandlerThatThrowsIsCountedAndTheDeviceGoesOn)
{
  raw_bench_t bench;
  bool throw_now = true;
  bench.device->on<lab::INFO_t> (
      [&throw_now] (layout::request_of<lab::INFO_t>::type const &)
        {
          if (throw_now)
            throw std::runtime_error ("handler");
        });
  bytes_t const wire = framed (info_request ());
  std::shared_ptr<bytes_t> const kept = std::make_shared<bytes_t> (wire);
  bench.mock->stream.async_write_all (
      tr::const_bytes_t (kept->data (), kept->size ()),
      [kept] (std::error_code, std::size_t) {});
  // The exception leaves the run () of the strand, as the mock documents for
  // an observer that throws; the write itself completed.
  EXPECT_THROW (drain (bench.context), std::runtime_error);
  drain (bench.context);
  tr::testing::simulator_statistics_t counted = bench.device->statistics ();
  EXPECT_EQ (counted.handler_errors, 1u);
  EXPECT_EQ (counted.replies, 0u);
  EXPECT_TRUE (bench.replies ().empty ());
  throw_now = false;
  bench.write (wire);
  EXPECT_EQ (bench.replies ().size (), 1u);
}

TEST (LumexDeviceSimulatorLifetime,
      Simulator_ThrowingHandlerDoesNotTakeTheOtherFramesOfTheChunk)
{
  raw_bench_t bench;
  bench.device->on<lab::STOP_t> (
      [] (layout::request_of<lab::STOP_t>::type const &)
        { throw std::runtime_error ("first frame"); });
  bytes_t wire = framed (bytes ({ 0x22 }));
  bytes_t const second = framed (info_request ());
  wire.insert (wire.end (), second.begin (), second.end ());
  std::shared_ptr<bytes_t> const kept = std::make_shared<bytes_t> (wire);
  bench.mock->stream.async_write_all (
      tr::const_bytes_t (kept->data (), kept->size ()),
      [kept] (std::error_code, std::size_t) {});
  EXPECT_THROW (drain (bench.context), std::runtime_error);
  drain (bench.context);
  // The second request of the chunk was served all the same.
  EXPECT_EQ (bench.replies ().size (), 1u);
  EXPECT_EQ (bench.device->statistics ().handler_errors, 1u);
  EXPECT_EQ (bench.device->statistics ().requests, 2u);
}

TEST (LumexDeviceSimulatorLifetime,
      Simulator_ThrowingGeneratorDoesNotEndTheStream)
{
  raw_bench_t bench;
  int calls = 0;
  bench.device->start_stream_with<lab::LEVEL_t> (
      [&calls] ()
        {
          if (++calls == 1)
            throw std::runtime_error ("generator");
          return std::uint8_t (4);
        });
  EXPECT_THROW (bench.advance (ms (250)), std::runtime_error);
  bench.advance (ms (1000));
  EXPECT_GE (calls, 2);
  EXPECT_FALSE (bench.replies ().empty ());
  EXPECT_EQ (bench.device->statistics ().handler_errors, 1u);
}

TEST (LumexDeviceSimulatorLifetime,
      Simulator_HandlersAreReleasedWithTheSimulator)
{
  std::shared_ptr<int> const token = std::make_shared<int> (0);
  {
    raw_bench_t bench;
    bench.device->on<lab::INFO_t> (
        [token] (layout::request_of<lab::INFO_t>::type const &) {});
    bench.device->start_stream_with<lab::LEVEL_t> (
        [token] () { return std::uint8_t (0); });
    bench.device->after (ms (10), [token] () {});
    EXPECT_GT (token.use_count (), 1);
    bench.device.reset ();
    EXPECT_EQ (token.use_count (), 1);
  }
  EXPECT_EQ (token.use_count (), 1);
}

TEST (LumexDeviceSimulatorLifetime,
      Simulator_HandlersAreDroppedWhenTheIoContextShutsDown)
{
  std::weak_ptr<device_t> weak;
  std::shared_ptr<int> const token = std::make_shared<int> (0);
  {
    std::unique_ptr<asio::io_context> context (new asio::io_context ());
    tr::testing::virtual_clock clock;
    tr::testing::mock_options_t options;
    options.timers = clock.source ();
    std::shared_ptr<device_t> device;
    {
      tr::testing::mock_stream mock
          = tr::testing::make_mock_stream (context->get_executor (), options);
      mock.stream.async_open ([] (std::error_code) {});
      drain (*context);
      device.reset (
          new device_t (mock.control, fr::slip::slip_codec (), clock));
    }
    weak = device;
    // A cycle: the handler holds the simulator that holds the handler. And
    // a stream and a step in flight, with a function that holds the token.
    device->on<lab::INFO_t> (
        [device] (layout::request_of<lab::INFO_t>::type const &) {});
    device->start_stream_with<lab::LEVEL_t> ([token] ()
                                               { return std::uint8_t (0); });
    device->after (ms (100), [token] () {});
    device.reset ();
    EXPECT_FALSE (weak.expired ());
    EXPECT_GT (token.use_count (), 1);
    // The shutdown of the context drops what the simulator keeps, and with
    // it the last owner of the simulator.
    context.reset ();
    EXPECT_TRUE (weak.expired ());
    EXPECT_EQ (token.use_count (), 1);
  }
}

TEST (LumexDeviceSimulatorLifetime,
      Simulator_ConfiguredFromAnotherThreadWhileServing)
{
  raw_bench_t bench;
  bytes_t const wire = framed (info_request ());
  bench.write (wire);
  bench.advance (ms (10));
  ASSERT_GE (bench.device->statistics ().requests, 1u);

  serve_while_configuring (
      200 - 1,
      [&bench] (int round)
        {
          bench.device->set_state (round % 3);
          bench.device->refuse<lab::STOP_t> (round % 2 == 0);
          bench.device->set_reply<lab::INFO_t> (
              layout::reply_message_of<lab::INFO_t>::type ());
          bench.device->start_stream<lab::LEVEL_t> (ms (100 + round % 5));
          bench.device->set_behavior (tr::testing::behavior::perfect ());
        },
      [&bench, &wire] ()
        {
          bench.write (wire);
          bench.advance (ms (10));
        });
  // What the other thread started is run to its end before the bench goes.
  drain (bench.context);
  EXPECT_GE (bench.device->statistics ().requests, 200u);
}

TEST (LumexDeviceSimulatorLifetime,
      Simulator_NakConfiguredFromAnotherThreadWhileServing)
{
  raw_bench_t bench;
  bytes_t const stop_wire = framed (bytes ({ 0x22 }));
  bytes_t const move_wire = framed (bytes ({ 0x21, 0x01 }));
  bytes_t const both_wire = framed (bytes ({ 0x52, 0x05 }));
  bench.write (stop_wire);
  bench.write (move_wire);
  bench.write (both_wire);
  bench.advance (ms (10));
  ASSERT_GE (bench.device->statistics ().requests, 3u);

  serve_while_configuring (
      300 - 1,
      [&bench] (int round)
        {
          field::layout_value_t<tables::reject_t> nak;
          nak.code () = static_cast<std::uint8_t> (1 + round % 7);
          nak.detail () = static_cast<std::uint16_t> (round);
          bench.device->set_nak<lab::STOP_t> (nak);
          bench.device->refuse<lab::STOP_t> (round % 2 == 0);
          bench.device->refuse_with<lab::MOVE_t> (nak);
          if (round % 3 == 0)
            bench.device->reset_nak<lab::MOVE_t> ();
          bench.device->set_nak<lab::BOTH_t> (
              static_cast<std::int8_t> (round % 100));
          if (round % 5 == 0)
            bench.device->reset_nak<lab::STOP_t> ();
        },
      [&bench, &stop_wire, &move_wire, &both_wire] ()
        {
          bench.write (stop_wire);
          bench.write (move_wire);
          bench.write (both_wire);
          bench.advance (ms (10));
        });
  drain (bench.context);
  EXPECT_GE (bench.device->statistics ().requests, 900u);
  // Every reply is a whole frame of its row: the acknowledgement or a NAK
  // of STOP, the acknowledgement or a NAK of MOVE, a frame of BOTH.
  std::vector<bytes_t> const got = bench.replies ();
  EXPECT_EQ (got.size (), 900u);
  std::size_t whole = 0;
  std::size_t move_naks = 0;
  for (std::size_t i = 0; i < got.size (); ++i)
    {
      bytes_t const &frame = got[i];
      bool const stop_ack = frame.size () == 1 && frame[0] == 0x06;
      bool const nak_frame
          = frame.size () == 4 && (frame[0] == 0x15 || frame[0] == 0x21);
      bool const field_frame
          = frame.size () == 2 && (frame[0] == 0x21 || frame[0] == 0x52);
      if (stop_ack || nak_frame || field_frame)
        ++whole;
      if (nak_frame && frame[0] == 0x21)
        ++move_naks;
    }
  EXPECT_EQ (whole, got.size ());
  // Only the initial MOVE precedes refuse_with. reset_nak changes the
  // refusal payload but leaves the refusal mark in place.
  EXPECT_EQ (move_naks, 299u);
}
