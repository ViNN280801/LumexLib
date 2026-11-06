/*
 * Copyright (c) 2026 Vladislav Semykin <vladislav.semykin@gmail.com>
 *
 *
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of
 * charge, to any person obtaining a copy
 * of this software and associated
 * documentation files (the "Software"), to deal
 * in the Software without
 * restriction, including without limitation the rights
 * to use, copy,
 * modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the
 * Software, and to permit persons to whom the Software is
 * furnished to do
 * so, subject to the following conditions:
 *
 * The above copyright notice
 * and this permission notice shall be included in
 * all copies or substantial
 * portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT
 * WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO
 * THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND
 * NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE
 * LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF
 * CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH
 * THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

/**
 * @file LumexEndpoint.hpp
 * @brief `endpoint_t`: where a device is (a serial port, a USB serial
 * adapter, a HID device, a TCP or UDP peer, or a transport of one's own), the
 * one type `connect<P>` and `async_discover<P>` take.
 * @details An endpoint is made by a helper (`tcp`, `udp`, `serial`,
 * `serial_usb`, `hid`, `stream_factory`, `message_factory`) and says nothing
 * of the protocol: the wire of the table decides how it is framed. A serial
 * port named by its USB identity is looked up at every open, so a port that
 * came back under another name is found again. `discovery_candidate_t` is the
 * former name of the type and stays an alias.
 * @code
 * auto lamp = protocol::connect<lamp_text> (
 *     runner, protocol::tcp ("192.0.2.10", 5000));
 * auto port = protocol::serial ("/dev/ttyUSB0", settings);
 * auto adapter = protocol::serial_usb ("16E0", "0001", "SN1");
 * @endcode
 */
#ifndef LUMEX_APPLIED_TRANSPORT_PROTOCOL_ENDPOINT_HPP
#define LUMEX_APPLIED_TRANSPORT_PROTOCOL_ENDPOINT_HPP

#include <cstdint>
#include <string>

#include "lumex/applied/transport/datagram/LumexMessageTransport.hpp"
#include "lumex/applied/transport/net/LumexNetTransports.hpp"
#include "lumex/applied/transport/serial/LumexSerialStream.hpp"
#include "lumex/applied/transport/session/LumexMessageSession.hpp"
#include "lumex/applied/transport/session/LumexSessionSelectors.hpp"
#include "lumex/applied/transport/session/LumexStreamSession.hpp"
#include "lumex/applied/transport/stream/LumexByteStream.hpp"

#if defined(LUMEX_TRANSPORT_WITH_HID)
#include "lumex/applied/transport/hid/LumexHidSelectors.hpp"
#endif

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpadded"
#endif

namespace lumex
{
namespace applied
{
namespace transport
{
namespace protocol
{
/// @brief One place a device may be (see the file description).
struct endpoint_t
{
  /// Which of the members below says where.
  enum class candidate_kind : std::uint8_t
  {
    /// `serial`: a stream.
    serial,
    /// `hid`: messages (only with `LUMEX_TRANSPORT_WITH_HID`).
    hid,
    /// `network` and `tcp`: a TCP stream.
    network,
    /// `network` and `udp`: UDP messages.
    network_datagram,
    /// `stream_factory`: a stream of one's own.
    stream,
    /// `message_factory`: messages of one's own.
    message
  };

  /// Which one it is.
  candidate_kind kind = candidate_kind::serial;
  /// A serial port by path or by the USB identity of its adapter, with its
  /// settings.
  session::serial_selector_t serial;
#if defined(LUMEX_TRANSPORT_WITH_HID)
  /// A HID device.
  hid::hid_selector_t hid;
#endif
  /// The host and the port of a TCP or UDP peer.
  session::net_selector_t network;
  /// The options of a TCP stream. `network` says where the peer is: its host
  /// and port replace those of the options when the stream is made (`tcp ()`
  /// fills both the same).
  net::tcp_options_t tcp;
  /// The options of a UDP socket, with the same rule for `host` and `port`.
  net::udp_options_t udp;
  /// The streams of `candidate_kind::stream`.
  session::stream_session::factory_t stream_factory;
  /// The messages of `candidate_kind::message`.
  session::message_session::factory_t message_factory;
};

/// @brief The former name of `endpoint_t`.
using discovery_candidate_t = endpoint_t;

/// @brief A TCP peer; `options` are the rest of the options of the stream.
endpoint_t tcp (std::string host, std::uint16_t port,
                net::tcp_options_t options = net::tcp_options_t ());

/// @brief A UDP peer; `options` are the rest of the options of the socket.
endpoint_t udp (std::string host, std::uint16_t port,
                net::udp_options_t options = net::udp_options_t ());

/// @brief A serial port by its path ("COM3", "/dev/ttyUSB0").
endpoint_t serial (std::string path,
                   transport::serial::serial_settings_t settings
                   = transport::serial::serial_settings_t ());

/// @brief A serial port by the USB identity of its adapter (the port that
/// has it now, looked up at every open); `serial_number` may be empty.
endpoint_t serial_usb (std::string vid, std::string pid,
                       std::string serial_number = std::string (),
                       transport::serial::serial_settings_t settings
                       = transport::serial::serial_settings_t ());

#if defined(LUMEX_TRANSPORT_WITH_HID)
/// @brief A HID device (only with `LUMEX_TRANSPORT_WITH_HID`).
endpoint_t hid (transport::hid::hid_selector_t selector);
#endif

/// @brief A byte stream of one's own: `factory` makes it on the executor of
/// the connection, at every open (mocks, other transports).
endpoint_t stream_factory (session::stream_session::factory_t factory);

/// @brief A message transport of one's own, as `stream_factory`.
endpoint_t message_factory (session::message_session::factory_t factory);

namespace detail
{
/// @brief The factory of the stream an endpoint is, empty for an endpoint
/// that is not a stream (or a stream of one's own without a factory).
session::stream_session::factory_t stream_factory_of (endpoint_t const &where);

/// @brief The factory of the messages an endpoint is, empty for an endpoint
/// that is not a message transport.
session::message_session::factory_t
message_factory_of (endpoint_t const &where);
} // namespace detail
} // namespace protocol
} // namespace transport
} // namespace applied
} // namespace lumex

#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#endif // !LUMEX_APPLIED_TRANSPORT_PROTOCOL_ENDPOINT_HPP
