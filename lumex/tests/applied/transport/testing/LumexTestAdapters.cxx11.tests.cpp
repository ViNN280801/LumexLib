// Application I/O conventions exercised with test doubles and a local TCP
// peer.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/applied/transport/net/LumexNetTransports.hpp"
#include "lumex/applied/transport/stream/LumexIoRunner.hpp"
#include "lumex/applied/transport/testing/LumexMockDatagram.hpp"
#include "lumex/applied/transport/testing/LumexMockStream.hpp"

namespace
{
namespace tr = lumex::applied::transport;
using tr::error::transport_errc;
using bytes_t = std::vector<std::uint8_t>;
tr::deadline_t const guard (5000);

std::error_code
status (tr::status_result_t const &result)
{
  return result.has_value () ? std::error_code () : result.error ();
}

// The only candidate is the injected mock. A failed lookup must also
// invalidate a previous selection.
template <typename Channel>
std::error_code
open_virtual (Channel &channel, std::string const &name)
{
  channel.close ();
  if (name.empty () || name != channel.name ())
    return transport_errc::invalid_endpoint;
  return status (channel.open (guard));
}

// This application exchanges three-byte reports, including the ID.
struct report_adapter_t
{
  tr::testing::mock_datagram &device;

  std::error_code
  open (std::string const &name)
  {
    return open_virtual (device.transport, name);
  }

  std::error_code
  write (bytes_t const &report)
  {
    if (report.size () != 3)
      return std::make_error_code (std::errc::message_size);
    if (report.front () != 7)
      return transport_errc::unknown_report_id;
    tr::datagram::message_t message;
    message.report_id = report.front ();
    message.payload.assign (report.begin () + 1, report.end ());
    return status (device.transport.send (message, guard));
  }

  std::error_code
  read (bytes_t &report, tr::deadline_t timeout)
  {
    report.clear ();
    auto const result = device.transport.receive (timeout);
    if (!result.has_value ())
      return result.error ();
    auto const &message = result.value ();
    if (message.report_id != 8)
      return transport_errc::unknown_report_id;
    if (message.payload.size () != 2)
      return std::make_error_code (std::errc::message_size);
    report.push_back (message.report_id);
    report.insert (report.end (), message.payload.begin (),
                   message.payload.end ());
    return {};
  }
};

struct serial_adapter_t
{
  tr::testing::mock_stream &port;

  std::error_code
  open (std::string const &name)
  {
    return open_virtual (port.stream, name);
  }

  std::error_code
  write (bytes_t const &data)
  {
    return status (port.stream.write_all (tr::const_bytes_t (data), guard));
  }

  std::error_code
  read (bytes_t &buffer, std::size_t &count, tr::deadline_t timeout)
  {
    count = 0;
    if (buffer.empty ())
      return std::make_error_code (std::errc::invalid_argument);
    auto const result
        = port.stream.read_some (tr::mutable_bytes_t (buffer), timeout);
    if (!result.has_value ())
      return result.error ();
    count = result.value ();
    return {};
  }
};

tr::datagram::message_t
message (std::uint8_t id, bytes_t const &payload)
{
  tr::datagram::message_t value;
  value.report_id = id;
  value.payload = payload;
  return value;
}

TEST (LumexTestAdapters, NumberedReportsMatchDirectDatagrams)
{
  tr::stream::io_runner runner;
  auto direct = tr::testing::make_mock_datagram (runner.get_executor ());
  auto mock
      = tr::testing::make_mock_datagram (runner.get_executor (), "reports");
  report_adapter_t hid = { mock };
  ASSERT_TRUE (direct.transport.open (guard).has_value ());
  ASSERT_FALSE (hid.open ("reports"));

  ASSERT_TRUE (
      direct.transport.send (message (7, { 0, 255 }), guard).has_value ());
  ASSERT_FALSE (hid.write ({ 7, 0, 255 }));
  auto const reference = direct.control.sent ();
  auto const sent = mock.control.sent ();
  ASSERT_EQ (reference.size (), 1u);
  ASSERT_EQ (sent.size (), 1u);
  EXPECT_EQ (sent.front ().report_id, reference.front ().report_id);
  EXPECT_EQ (sent.front ().payload, reference.front ().payload);
  EXPECT_EQ (sent.front ().report_id, 7);
  EXPECT_EQ (sent.front ().payload, (bytes_t{ 0, 255 }));

  mock.control.deliver (message (8, { 42, 0 }));
  direct.control.deliver (message (8, { 42, 0 }));
  auto const received = direct.transport.receive (guard);
  ASSERT_TRUE (received.has_value ());
  EXPECT_EQ (received.value ().report_id, 8);
  EXPECT_EQ (received.value ().payload, (bytes_t{ 42, 0 }));
  bytes_t report;
  ASSERT_FALSE (hid.read (report, guard));
  EXPECT_EQ (report, (bytes_t{ 8, 42, 0 }));
}

TEST (LumexTestAdapters, InvalidReportsAreNeitherSentNorReturned)
{
  tr::stream::io_runner runner;
  auto mock
      = tr::testing::make_mock_datagram (runner.get_executor (), "reports");
  report_adapter_t hid = { mock };
  ASSERT_FALSE (hid.open ("reports"));
  auto const wrong_size = std::make_error_code (std::errc::message_size);

  EXPECT_EQ (hid.write ({}), wrong_size);
  EXPECT_EQ (hid.write ({ 7, 1 }), wrong_size);
  EXPECT_EQ (hid.write ({ 7, 1, 2, 3 }), wrong_size);
  EXPECT_EQ (hid.write ({ 8, 1, 2 }), transport_errc::unknown_report_id);
  EXPECT_TRUE (mock.control.sent ().empty ());

  bytes_t report = { 8, 9, 10 };
  mock.control.deliver (message (8, { 1 }));
  mock.control.deliver (message (8, { 1, 2, 3 }));
  mock.control.deliver (message (7, { 1, 2 }));
  EXPECT_EQ (hid.read (report, guard), wrong_size);
  EXPECT_TRUE (report.empty ());
  EXPECT_EQ (hid.read (report, guard), wrong_size);
  EXPECT_TRUE (report.empty ());
  EXPECT_EQ (hid.read (report, guard), transport_errc::unknown_report_id);
  EXPECT_TRUE (report.empty ());
}

TEST (LumexTestAdapters, ReportTimeoutAndUnplugDoNotLeakIntoReopen)
{
  tr::stream::io_runner runner;
  auto mock
      = tr::testing::make_mock_datagram (runner.get_executor (), "reports");
  report_adapter_t hid = { mock };
  ASSERT_FALSE (hid.open ("reports"));
  bytes_t report = { 8, 1, 2 };

  EXPECT_EQ (hid.read (report, tr::deadline_t (10)), transport_errc::timeout);
  EXPECT_TRUE (report.empty ());
  EXPECT_TRUE (mock.transport.is_open ());
  mock.control.disconnect ();
  EXPECT_EQ (hid.read (report, guard), transport_errc::disconnected);
  EXPECT_EQ (hid.write ({ 7, 1, 2 }), transport_errc::disconnected);
  EXPECT_TRUE (mock.control.sent ().empty ());

  ASSERT_FALSE (hid.open ("reports"));
  ASSERT_FALSE (hid.write ({ 7, 3, 4 }));
  mock.control.deliver (message (8, { 5, 6 }));
  ASSERT_FALSE (hid.read (report, guard));
  EXPECT_EQ (report, (bytes_t{ 8, 5, 6 }));
  EXPECT_EQ (mock.transport.statistics ().opens, 2u);
}

TEST (LumexTestAdapters,
      MissingNameClosesPreviousSelectionWithoutOpeningAnother)
{
  tr::stream::io_runner runner;
  auto reports
      = tr::testing::make_mock_datagram (runner.get_executor (), "reports");
  auto bytes = tr::testing::make_mock_stream (runner.get_executor (), "bytes");
  report_adapter_t hid = { reports };
  serial_adapter_t serial = { bytes };
  ASSERT_FALSE (hid.open ("reports"));
  ASSERT_FALSE (serial.open ("bytes"));

  reports.control.fail_open (transport_errc::disconnected);
  bytes.control.fail_open (transport_errc::disconnected);
  EXPECT_EQ (hid.open ("bytes"), transport_errc::invalid_endpoint);
  EXPECT_EQ (serial.open ("reports"), transport_errc::invalid_endpoint);
  EXPECT_EQ (hid.write ({ 7, 1, 2 }), transport_errc::not_open);
  EXPECT_EQ (serial.write ({ 1, 2 }), transport_errc::not_open);
  EXPECT_TRUE (reports.control.sent ().empty ());
  EXPECT_TRUE (bytes.control.written ().empty ());

  // A rejected name must not consume even a scripted open failure.
  EXPECT_EQ (hid.open ("reports"), transport_errc::disconnected);
  EXPECT_EQ (serial.open ("bytes"), transport_errc::disconnected);
  EXPECT_EQ (reports.transport.statistics ().opens, 1u);
  EXPECT_EQ (bytes.control.open_count (), 1u);
}

TEST (LumexTestAdapters, AnUnnamedMockCannotBeSelected)
{
  tr::stream::io_runner runner;
  auto mock = tr::testing::make_mock_datagram (runner.get_executor (), "");
  report_adapter_t hid = { mock };
  EXPECT_EQ (hid.open (""), transport_errc::invalid_endpoint);
  EXPECT_EQ (mock.transport.statistics ().opens, 0u);
}

TEST (LumexTestAdapters, RunnerTeardownReleasesTheReportObserver)
{
  std::weak_ptr<bytes_t> observer_data;
  {
    tr::stream::io_runner runner;
    auto mock
        = tr::testing::make_mock_datagram (runner.get_executor (), "reports");
    report_adapter_t hid = { mock };
    ASSERT_FALSE (hid.open ("reports"));
    auto payload = std::make_shared<bytes_t> ();
    observer_data = payload;
    mock.control.on_send ([payload] (tr::datagram::message_t const &value)
                            { *payload = value.payload; });
    payload.reset ();
    ASSERT_FALSE (hid.write ({ 7, 1, 2 }));
    EXPECT_FALSE (observer_data.expired ());
  }
  EXPECT_TRUE (observer_data.expired ());
}

TEST (LumexTestAdapters, SerialWritesAllButReturnsEachShortRead)
{
  tr::stream::io_runner runner;
  auto direct = tr::testing::make_mock_stream (runner.get_executor ());
  auto mock = tr::testing::make_mock_stream (runner.get_executor (), "bytes");
  serial_adapter_t serial = { mock };
  ASSERT_TRUE (direct.stream.open (guard).has_value ());
  ASSERT_FALSE (serial.open ("bytes"));
  bytes_t const request = { 0, 255, 1 };
  direct.control.set_write_chunk (1);
  mock.control.set_write_chunk (1);
  ASSERT_TRUE (direct.stream.write_all (tr::const_bytes_t (request), guard)
                   .has_value ());
  ASSERT_FALSE (serial.write (request));
  EXPECT_EQ (direct.control.written (), request);
  EXPECT_EQ (mock.control.written (), request);

  direct.control.set_read_chunk (1);
  mock.control.set_read_chunk (1);
  bytes_t const response = { 42, 0 };
  direct.control.feed (response);
  mock.control.feed (response);
  for (auto byte : response)
    {
      bytes_t reference (3, 99);
      bytes_t buffer (3, 99);
      std::size_t count = 0;
      auto const read
          = direct.stream.read_some (tr::mutable_bytes_t (reference), guard);
      ASSERT_TRUE (read.has_value ());
      ASSERT_FALSE (serial.read (buffer, count, guard));
      EXPECT_EQ (read.value (), 1u);
      EXPECT_EQ (count, read.value ());
      EXPECT_EQ (buffer, reference);
      EXPECT_EQ (buffer, (bytes_t{ byte, 99, 99 }));
    }
}

TEST (LumexTestAdapters, SerialErrorsClearCountAndReopenRestoresReads)
{
  tr::stream::io_runner runner;
  auto mock = tr::testing::make_mock_stream (runner.get_executor (), "bytes");
  serial_adapter_t serial = { mock };
  ASSERT_FALSE (serial.open ("bytes"));
  bytes_t buffer;
  std::size_t count = 1;
  EXPECT_EQ (serial.read (buffer, count, guard),
             std::make_error_code (std::errc::invalid_argument));
  EXPECT_EQ (count, 0u);

  buffer.resize (1);
  count = 1;
  EXPECT_EQ (serial.read (buffer, count, tr::deadline_t (10)),
             transport_errc::timeout);
  EXPECT_EQ (count, 0u);
  mock.control.fail_next_read (transport_errc::cancelled);
  EXPECT_EQ (serial.read (buffer, count, guard), transport_errc::cancelled);
  mock.control.disconnect ();
  EXPECT_EQ (serial.read (buffer, count, guard), transport_errc::disconnected);
  EXPECT_EQ (serial.write ({ 9 }), transport_errc::disconnected);
  EXPECT_TRUE (mock.control.written ().empty ());

  ASSERT_FALSE (serial.open ("bytes"));
  mock.control.feed ({ 42 });
  ASSERT_FALSE (serial.read (buffer, count, guard));
  EXPECT_EQ (count, 1u);
  EXPECT_EQ (buffer.front (), 42);
  EXPECT_EQ (mock.control.open_count (), 2u);
}

TEST (LumexTestAdapters, LoopbackAndMockCarryTheSameBytes)
{
  using tcp = asio::ip::tcp;
  bytes_t const request = { 0, 255, 1 };
  bytes_t const reply = { 42 };
  bytes_t observed (request.size ());
  bool replied = false;
  asio::io_context context;
  tcp::acceptor listener (
      context, tcp::endpoint (asio::ip::address_v4::loopback (), 0), false);
  tcp::socket peer (context);
  listener.async_accept (
      peer,
      [&] (asio::error_code error)
        {
          ASSERT_FALSE (error);
          asio::async_read (
              peer, asio::buffer (observed),
              [&] (asio::error_code read_error, std::size_t)
                {
                  ASSERT_FALSE (read_error);
                  asio::async_write (
                      peer, asio::buffer (reply),
                      [&] (asio::error_code write_error, std::size_t)
                        {
                          ASSERT_FALSE (write_error);
                          replied = true;
                        });
                });
        });

  tr::stream::io_runner runner;
  tr::net::tcp_options_t options;
  options.host = "127.0.0.1";
  options.port = listener.local_endpoint ().port ();
  auto client = tr::net::make_tcp_stream (runner.get_executor (), options);
  auto mock = tr::testing::make_mock_stream (runner.get_executor ());
  ASSERT_TRUE (client.open (guard).has_value ());
  ASSERT_TRUE (mock.stream.open (guard).has_value ());
  ASSERT_TRUE (
      client.write_all (tr::const_bytes_t (request), guard).has_value ());
  ASSERT_TRUE (
      mock.stream.write_all (tr::const_bytes_t (request), guard).has_value ());
  context.run_for (guard);
  ASSERT_TRUE (replied);
  EXPECT_EQ (observed, request);
  EXPECT_EQ (observed, mock.control.written ());

  mock.control.feed (reply);
  for (auto stream : { &client, &mock.stream })
    {
      bytes_t buffer (1);
      auto const result
          = stream->read_some (tr::mutable_bytes_t (buffer), guard);
      ASSERT_TRUE (result.has_value ());
      EXPECT_EQ (result.value (), 1u);
      EXPECT_EQ (buffer, reply);
      stream->close ();
    }
}
} // namespace
