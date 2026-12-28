#include <gtest/gtest.h>

#include "LumexProfileReference.hpp"
#include "LumexSensorWire.hpp"

namespace
{
using namespace lumex_sensor_test;
namespace tr = lumex::applied::transport;
using frames_t = std::vector<bytes_t>;
void
drain (asio::io_context &io)
{
  if (io.stopped ())
    io.restart ();
  io.poll ();
}

frames_t
exchange (unsigned revision, bool packets)
{
  auto const description = model (revision);
  tt::operation_dispatch device (description);
  asio::io_context io;
  auto stream = tt::make_mock_stream (io.get_executor ());
  auto datagram = tt::make_mock_datagram (io.get_executor ());
  auto ok = [] (std::error_code ec) { EXPECT_FALSE (ec); };
  frames_t result;
  std::uint64_t id = 0;
  auto handler = [&] (bytes_t const &data)
    {
      for (auto const &op : description.operations)
        {
          if (data
              == frame ({ static_cast<std::uint8_t> (op.row->key.integer) }))
            {
              device.submit (0, ++id, op.rule.row, encoder (revision));
              return;
            }
        }
      ADD_FAILURE () << "unrecognized command";
    };
  if (packets)
    {
      datagram.control.on_send ([&] (tr::datagram::message_t const &m)
                                  { handler (m.payload); });
      datagram.transport.async_open (ok);
    }
  else
    {
      stream.control.on_write (handler);
      stream.stream.async_open (ok);
    }
  drain (io);
  for (auto const &request : lumex_profile_test::requests ())
    {
      if (packets)
        {
          tr::datagram::message_t msg;
          msg.payload = request;
          datagram.transport.async_send (msg, ok);
        }
      else
        stream.stream.async_write_all (
            tr::const_bytes_t (request.data (), request.size ()),
            [] (std::error_code ec, std::size_t) { EXPECT_FALSE (ec); });
      drain (io);
      for (std::uint64_t tick = 1; tick <= 3; ++tick)
        {
          device.advance_to (
              tick,
              [&] (bytes_t const &data)
                {
                  if (packets)
                    {
                      tr::datagram::message_t msg;
                      msg.payload = data;
                      datagram.control.deliver (msg);
                      datagram.transport.async_receive (
                          [&] (std::error_code ec,
                               tr::datagram::message_t reply)
                            {
                              EXPECT_FALSE (ec);
                              result.push_back (reply.payload);
                            });
                      drain (io);
                    }
                  else
                    {
                      bytes_t buffer (32);
                      stream.control.feed (data);
                      stream.stream.async_read_some (
                          tr::mutable_bytes_t (buffer.data (), buffer.size ()),
                          [&] (std::error_code ec, std::size_t count)
                            {
                              EXPECT_FALSE (ec);
                              buffer.resize (count);
                              result.push_back (buffer);
                            });
                      drain (io);
                    }
                });
        }
    }
  if (packets)
    datagram.transport.close ();
  else
    stream.stream.close ();
  drain (io);
  EXPECT_EQ (3u, device.actions ());
  return result;
}
TEST (OperationDispatch, ReentrantEncoderCannotRepopulateAClosedLink)
{
  tt::operation_dispatch device (model (4));
  auto nested = [&] (tt::indexed_operation_t const &, phase)
    {
      device.reconnect ();
      return bytes_t ();
    };
  EXPECT_THROW (device.submit (0, 1, "START", nested), std::logic_error);
  EXPECT_EQ (0u, device.actions ());
  EXPECT_EQ (0u, device.pending ());
  device.submit (0, 1, "START", encoder (4));
  EXPECT_EQ (1u, device.actions ());
}
TEST (OperationDispatch, SamePlanDrivesTwoMedia)
{
  for (auto packets : { false, true })
    {
      EXPECT_EQ (lumex_profile_test::revision_a (), exchange (2, packets));
      EXPECT_EQ (lumex_profile_test::revision_b (), exchange (4, packets));
    }
}
TEST (OperationDispatch, RetryBeforeAckCannotRepeatActionOrCrossLinks)
{
  tt::operation_dispatch left (model (4)), right (model (4));
  auto encode = encoder (4);
  tt::operation_options_t options;
  options.extra_delay_us = 30;
  left.submit (0, 1, "START", encode, options);
  left.submit (0, 1, "START", encode, options);
  right.submit (0, 1, "START", encode, options);
  EXPECT_EQ (1u, left.actions ());
  EXPECT_THROW (left.submit (0, 1, "READ", encode), std::invalid_argument);
  EXPECT_THROW (left.submit (0, 2, "RESET", encode), std::invalid_argument);
  EXPECT_THROW (left.submit (UINT64_MAX, 2, "START", encode),
                std::overflow_error);
  frames_t frames;
  auto save = [&] (bytes_t const &f) { frames.push_back (f); };
  left.advance_to (1, save);
  ASSERT_EQ (1u, frames.size ());
  left.reconnect ();
  left.advance_to (100, save);
  EXPECT_EQ (1u, frames.size ());
  right.advance_to (32, save);
  EXPECT_EQ (3u, frames.size ());
  EXPECT_EQ (0u, right.pending ());
}
}
