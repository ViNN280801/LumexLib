// Automatic completion recording on synthetic byte and message devices.

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <system_error>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/applied/transport/log/LumexTransportLog.hpp"
#include "lumex/applied/transport/stream/LumexIoRunner.hpp"
#include "lumex/applied/transport/testing/LumexExchangeCapture.hpp"
#include "lumex/applied/transport/testing/LumexExchangeReplay.hpp"
#include "lumex/applied/transport/testing/LumexMockDatagram.hpp"
#include "lumex/applied/transport/testing/LumexMockStream.hpp"

namespace
{
namespace tr = lumex::applied::transport;
using namespace tr::testing;
using tr::error::transport_errc;
using bytes_t = std::vector<std::uint8_t>;
using ms = std::chrono::milliseconds;

exchange_options_t
with_bytes ()
{
  exchange_options_t options;
  options.copy_payload = true;
  return options;
}

void
drain (asio::io_context &context)
{
  if (context.stopped ())
    context.restart ();
  context.poll ();
}

TEST (LumexExchangeCapture,
      GivenChunkedWrite_WhenItFailsThenOnlyThePrefixIsRecorded)
{
  asio::io_context context;
  auto mock = make_mock_stream (context.get_executor ());
  auto const sink = tr::log::get_log_sink ();
  exchange_capture capture (mock.stream, with_bytes ());
  mock.stream.async_open ([] (std::error_code error)
                            { EXPECT_FALSE (error); });
  drain (context);
  mock.control.set_write_chunk (2);
  mock.control.fail_write_after (2, transport_errc::timeout);
  bytes_t request = { 1, 2, 3, 4, 5 };
  bytes_t response (5);
  mock.stream.async_write_all (tr::const_bytes_t (request),
                               [&] (std::error_code error, std::size_t count)
                                 {
                                   EXPECT_EQ (error, transport_errc::timeout);
                                   EXPECT_EQ (count, 4u);
                                   EXPECT_EQ (
                                       capture.snapshot ().events.size (), 2u);
                                   request.clear ();
                                 });
  drain (context);
  mock.control.feed ({ 9, 8 });
  mock.stream.async_read_some (tr::mutable_bytes_t (response),
                               [&] (std::error_code error, std::size_t count)
                                 {
                                   EXPECT_FALSE (error);
                                   EXPECT_EQ (count, 2u);
                                   response.clear ();
                                 });
  drain (context);
  mock.stream.close ();
  mock.stream.close ();
  drain (context);

  auto trace = capture.snapshot ();
  ASSERT_EQ (trace.events.size (), 4u);
  ASSERT_TRUE (valid_exchange (trace));
  exchange_recorder expected (exchange_medium::stream, with_bytes ());
  ASSERT_TRUE (expected.record (0, 1, exchange_kind::open));
  bytes_t const prefix = { 1, 2, 3, 4 };
  ASSERT_TRUE (expected.record (0, 1, exchange_kind::write, prefix,
                                transport_errc::timeout, true));
  bytes_t const incoming = { 9, 8 };
  ASSERT_TRUE (
      expected.record (0, 1, exchange_kind::read, incoming, {}, true));
  ASSERT_TRUE (expected.record (0, 1, exchange_kind::close));
  for (auto &event : trace.events)
    event.elapsed_us = 0;
  bytes_t actual_bytes, expected_bytes;
  ASSERT_TRUE (encode_exchange (trace, actual_bytes));
  ASSERT_TRUE (encode_exchange (expected.snapshot (), expected_bytes));
  EXPECT_EQ (actual_bytes, expected_bytes);
  EXPECT_EQ (tr::log::get_log_sink (), sink);
}

ms const guard (5000);

TEST (LumexExchangeCapture,
      GivenSyncCalls_WhenTheDeadlineExpiresThenCaptureUsesTheFinalResult)
{
  tr::stream::io_runner runner;
  auto mock = make_mock_stream (runner.get_executor ());
  exchange_capture capture (mock.stream, with_bytes ());
  mock.control.fail_open (transport_errc::timeout);
  ASSERT_FALSE (mock.stream.open (guard).has_value ());
  ASSERT_TRUE (mock.stream.open (guard).has_value ());
  mock.control.set_write_chunk (1);
  mock.control.fail_write_after (1, transport_errc::cancelled);
  bytes_t const bytes = { 7, 6 };
  auto const failed = mock.stream.write_all (tr::const_bytes_t (bytes), guard);
  ASSERT_FALSE (failed.has_value ());
  EXPECT_EQ (failed.error (), transport_errc::cancelled);
  ASSERT_TRUE (
      mock.stream.write_some (tr::const_bytes_t (bytes), guard).has_value ());
  bytes_t buffer (2);
  auto const read
      = mock.stream.read_some (tr::mutable_bytes_t (buffer), ms (0));
  ASSERT_FALSE (read.has_value ());
  EXPECT_EQ (read.error (), transport_errc::timeout);

  auto const trace = capture.snapshot ();
  ASSERT_EQ (trace.events.size (), 5u);
  EXPECT_EQ (trace.events[0].error, transport_errc::timeout);
  EXPECT_EQ (trace.events[0].link, 1u);
  EXPECT_EQ (trace.events[1].link, 2u);
  EXPECT_EQ (trace.events[2].link, 2u);
  EXPECT_EQ (trace.events[2].bytes, bytes_t ({ 7 }));
  EXPECT_EQ (trace.events[2].error, transport_errc::cancelled);
  EXPECT_TRUE (trace.events[2].partial);
  EXPECT_TRUE (trace.events[3].partial);
  EXPECT_FALSE (trace.events[3].error);
  EXPECT_EQ (trace.events[4].error, transport_errc::timeout);
  EXPECT_TRUE (trace.events[4].bytes.empty ());
}

TEST (LumexExchangeCapture,
      GivenPendingRead_WhenClosedThenALateCompletionKeepsItsLink)
{
  asio::io_context context;
  auto mock = make_mock_stream (context.get_executor ());
  exchange_capture capture (mock.stream, with_bytes ());
  auto opened = [] (std::error_code error) { EXPECT_FALSE (error); };
  mock.stream.async_open (opened);
  drain (context);
  bytes_t buffer (1);
  int cancelled = 0;
  auto read = [&] (std::error_code error, std::size_t n)
    {
      EXPECT_EQ (error, transport_errc::cancelled);
      EXPECT_EQ (n, 0u);
      ++cancelled;
    };
  mock.stream.async_read_some (tr::mutable_bytes_t (buffer), read);
  mock.stream.cancel ();
  drain (context);
  mock.stream.async_read_some (tr::mutable_bytes_t (buffer), read);
  mock.stream.close ();
  mock.stream.async_open (opened);
  drain (context);
  mock.stream.close ();
  drain (context);

  EXPECT_EQ (cancelled, 2);
  auto const trace = capture.snapshot ();
  ASSERT_EQ (trace.events.size (), 6u);
  EXPECT_EQ (trace.events[1].error, transport_errc::cancelled);
  EXPECT_EQ (trace.events[2].kind, exchange_kind::close);
  EXPECT_EQ (trace.events[3].kind, exchange_kind::read);
  EXPECT_EQ (trace.events[3].error, transport_errc::cancelled);
  EXPECT_EQ (trace.events[3].link, 1u);
  EXPECT_EQ (trace.events[4].link, 2u);
  EXPECT_EQ (trace.events[5].link, 2u);
  EXPECT_THROW (exchange_replay{ trace }, std::invalid_argument);
}

TEST (LumexExchangeCapture,
      GivenNumberedReports_WhenSendingFailsThenOnlyTheIdSurvives)
{
  asio::io_context context;
  auto mock = make_mock_datagram (context.get_executor ());
  auto options = with_bytes ();
  options.masks = { { 1, 1 } };
  options.max_payload_bytes = 3;
  exchange_capture capture (mock.transport, options);
  auto success = [] (std::error_code error) { EXPECT_FALSE (error); };
  mock.transport.async_open (success);
  drain (context);
  tr::datagram::message_t message;
  message.report_id = 255;
  message.payload = { 2, 7, 3 };
  mock.control.fail_next_send (transport_errc::unknown_report_id);
  mock.transport.async_send (message,
                             [&] (std::error_code error)
                               {
                                 EXPECT_EQ (error,
                                            transport_errc::unknown_report_id);
                                 message.report_id = 0;
                                 mock.transport.async_send (message, success);
                               });
  drain (context);
  message.report_id = 5;
  message.payload.clear ();
  mock.control.deliver (message);
  mock.transport.async_receive (
      [] (std::error_code error, tr::datagram::message_t reply)
        {
          EXPECT_FALSE (error);
          EXPECT_EQ (reply.report_id, 5);
          EXPECT_TRUE (reply.payload.empty ());
        });
  drain (context);
  mock.transport.close ();
  drain (context);

  auto const trace = capture.snapshot ();
  ASSERT_TRUE (valid_exchange (trace));
  ASSERT_EQ (trace.events.size (), 5u);
  EXPECT_EQ (trace.medium, exchange_medium::datagram);
  EXPECT_EQ (trace.events[1].error, transport_errc::unknown_report_id);
  EXPECT_TRUE (trace.events[1].has_report_id);
  EXPECT_EQ (trace.events[1].report_id, 255);
  EXPECT_EQ (trace.events[1].transferred, 0u);
  EXPECT_TRUE (trace.events[1].bytes.empty ());
  EXPECT_FALSE (trace.events[1].partial);
  EXPECT_TRUE (trace.events[2].has_report_id);
  EXPECT_EQ (trace.events[2].report_id, 0);
  EXPECT_EQ (trace.events[2].payload, exchange_payload::redacted);
  EXPECT_EQ (trace.events[2].bytes, bytes_t ({ 2, 0, 3 }));
  EXPECT_EQ (trace.events[3].kind, exchange_kind::read);
  EXPECT_EQ (trace.events[3].report_id, 5);
  EXPECT_EQ (trace.events[3].payload, exchange_payload::copied);
  EXPECT_EQ (trace.events[4].kind, exchange_kind::close);
}

TEST (LumexExchangeCapture,
      GivenDisabledCapture_WhenMessagesCompleteThenTheDeviceRemainsAvailable)
{
  tr::stream::io_runner runner;
  auto mock = make_mock_datagram (runner.get_executor ());
  auto disabled = with_bytes ();
  disabled.enabled = false;
  exchange_capture off (mock.transport, disabled);
  ASSERT_TRUE (mock.transport.open (guard).has_value ());
  tr::datagram::message_t message;
  message.report_id = 4;
  message.payload = { 2, 7, 3 };
  ASSERT_TRUE (mock.transport.send (message, guard).has_value ());
  mock.control.deliver (message);
  auto const received = mock.transport.receive (guard);
  ASSERT_TRUE (received.has_value ());
  EXPECT_EQ (received.value ().payload, message.payload);

  // A disabled capture never occupies the device's only observation slot.
  exchange_capture metadata (mock.transport);
  ASSERT_TRUE (mock.transport.send (message, guard).has_value ());
  mock.control.deliver (message);
  ASSERT_TRUE (mock.transport.receive (guard).has_value ());
  auto const trace = metadata.snapshot ();
  ASSERT_EQ (trace.events.size (), 2u);
  EXPECT_EQ (trace.events[0].kind, exchange_kind::write);
  EXPECT_EQ (trace.events[1].kind, exchange_kind::read);
  for (auto const &event : trace.events)
    {
      EXPECT_EQ (event.transferred, 3u);
      EXPECT_EQ (event.payload, exchange_payload::omitted);
      EXPECT_TRUE (event.bytes.empty ());
      EXPECT_EQ (event.report_id, 4);
    }
  EXPECT_TRUE (off.snapshot ().events.empty ());
  EXPECT_EQ (off.snapshot ().dropped, 0u);
  auto const sent = mock.control.sent ();
  ASSERT_EQ (sent.size (), 2u);
  EXPECT_EQ (sent[0].payload, sent[1].payload);
}

TEST (LumexExchangeCapture,
      GivenReattachment_WhenOldHandlersRunThenNeitherCaptureTakesThem)
{
  asio::io_context context;
  auto mock = make_mock_stream (context.get_executor ());
  auto other = make_mock_stream (context.get_executor ());
  int completed = 0;
  auto opened = [&] (std::error_code error)
    {
      EXPECT_FALSE (error);
      ++completed;
    };
  mock.stream.async_open (opened);
  exchange_capture first (mock.stream, with_bytes ());
  EXPECT_THROW (exchange_capture{ mock.stream }, std::logic_error);
  other.stream.async_open (opened);
  drain (context);
  EXPECT_TRUE (first.snapshot ().events.empty ());
  auto written = [&] (std::error_code error, std::size_t n)
    {
      EXPECT_FALSE (error);
      EXPECT_EQ (n, 1u);
      ++completed;
    };
  bytes_t const data = { 8 };
  mock.stream.async_write_some (tr::const_bytes_t (data), written);
  first.detach ();
  {
    exchange_capture second (mock.stream, with_bytes ());
    mock.stream.async_write_some (tr::const_bytes_t (data), written);
  }
  exchange_capture last (mock.stream, with_bytes ());
  first.detach ();
  drain (context);
  EXPECT_TRUE (first.snapshot ().events.empty ());
  EXPECT_TRUE (last.snapshot ().events.empty ());
  mock.stream.async_write_some (tr::const_bytes_t (data), written);
  mock.stream.close ();
  drain (context);
  EXPECT_EQ (completed, 5);
  auto const trace = last.snapshot ();
  ASSERT_EQ (trace.events.size (), 2u);
  EXPECT_THROW (exchange_replay{ trace }, std::invalid_argument);
}

TEST (LumexExchangeCapture,
      GivenAMovedDevice_WhenItDiesThenCaptureKeepsOnlyTheTrace)
{
  asio::io_context context;
  std::weak_ptr<tr::stream::stream_impl> device;
  std::unique_ptr<exchange_capture> capture;
  {
    auto mock = make_mock_stream (context.get_executor ());
    device = mock.stream.impl ();
    capture.reset (new exchange_capture (mock.stream));
    tr::stream::byte_stream stream (std::move (mock.stream));
    stream.async_open (
        [&] (std::error_code error)
          {
            EXPECT_FALSE (error);
            // This call cannot submit a transfer on its own executor thread.
            bytes_t buffer (1);
            auto const result
                = stream.read_some (tr::mutable_bytes_t (buffer), guard);
            ASSERT_FALSE (result.has_value ());
            EXPECT_EQ (result.error (), transport_errc::would_deadlock);
          });
    drain (context);
  }
  drain (context);
  EXPECT_TRUE (device.expired ());
  capture->detach ();
  auto const trace = capture->snapshot ();
  ASSERT_EQ (trace.events.size (), 2u);
  EXPECT_EQ (trace.events.front ().kind, exchange_kind::open);
  EXPECT_EQ (trace.events.back ().kind, exchange_kind::close);
}

TEST (LumexExchangeCapture,
      GivenABoundedCapture_WhenTheLimitIsReachedThenSendsContinue)
{
  asio::io_context context;
  auto mock = make_mock_datagram (context.get_executor ());
  auto options = with_bytes ();
  options.max_payload_bytes = 1;
  exchange_capture capture (mock.transport, options);
  mock.transport.async_open ([] (std::error_code error)
                               { EXPECT_FALSE (error); });
  drain (context);
  int sent = 0;
  mock.control.hold_sends ();
  tr::datagram::message_t message;
  message.payload = { 9 };
  for (int i = 0; i < 3; ++i)
    mock.transport.async_send (message,
                               [&] (std::error_code error)
                                 {
                                   EXPECT_FALSE (error);
                                   ++sent;
                                 });
  drain (context);
  EXPECT_EQ (capture.snapshot ().events.size (), 1u);
  mock.control.release_sends ();
  drain (context);
  EXPECT_EQ (sent, 3);
  auto const trace = capture.snapshot ();
  ASSERT_EQ (trace.events.size (), 2u);
  EXPECT_EQ (trace.events.back ().bytes, message.payload);
  EXPECT_EQ (trace.dropped, 2u);
  EXPECT_EQ (mock.control.sent ().size (), 3u);
}
} // namespace
