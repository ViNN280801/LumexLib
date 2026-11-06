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

#include <cstdint>
#include <string>
#include <utility>

#include "lumex/applied/transport/protocol/LumexEndpoint.hpp"

#if defined(__clang__)
// The library's clang-cl set: -Wall there is -Weverything (as in the other
// modules' sources).
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpadded"
#pragma clang diagnostic ignored "-Wunsafe-buffer-usage"
#pragma clang diagnostic ignored "-Wcovered-switch-default"
#pragma clang diagnostic ignored "-Wswitch-enum"
#endif

namespace lumex
{
namespace applied
{
namespace transport
{
namespace protocol
{
endpoint_t
tcp (std::string host, std::uint16_t port, net::tcp_options_t options)
{
  endpoint_t made;
  made.kind = endpoint_t::candidate_kind::network;
  // One host and port: the options carry the same ones as `network`, which is
  // what the stream is made from.
  options.host = host;
  options.port = port;
  made.network.host = std::move (host);
  made.network.port = port;
  made.tcp = std::move (options);
  return made;
}

endpoint_t
udp (std::string host, std::uint16_t port, net::udp_options_t options)
{
  endpoint_t made;
  made.kind = endpoint_t::candidate_kind::network_datagram;
  options.host = host;
  options.port = port;
  made.network.host = std::move (host);
  made.network.port = port;
  made.udp = std::move (options);
  return made;
}

endpoint_t
serial (std::string path, transport::serial::serial_settings_t settings)
{
  endpoint_t made;
  made.kind = endpoint_t::candidate_kind::serial;
  made.serial.path = std::move (path);
  made.serial.settings = settings;
  return made;
}

endpoint_t
serial_usb (std::string vid, std::string pid, std::string serial_number,
            transport::serial::serial_settings_t settings)
{
  endpoint_t made;
  made.kind = endpoint_t::candidate_kind::serial;
  made.serial.vid = std::move (vid);
  made.serial.pid = std::move (pid);
  made.serial.serial_number = std::move (serial_number);
  made.serial.settings = settings;
  return made;
}

#if defined(LUMEX_TRANSPORT_WITH_HID)
endpoint_t
hid (transport::hid::hid_selector_t selector)
{
  endpoint_t made;
  made.kind = endpoint_t::candidate_kind::hid;
  made.hid = std::move (selector);
  return made;
}
#endif

endpoint_t
stream_factory (session::stream_session::factory_t factory)
{
  endpoint_t made;
  made.kind = endpoint_t::candidate_kind::stream;
  made.stream_factory = std::move (factory);
  return made;
}

endpoint_t
message_factory (session::message_session::factory_t factory)
{
  endpoint_t made;
  made.kind = endpoint_t::candidate_kind::message;
  made.message_factory = std::move (factory);
  return made;
}

namespace detail
{
session::stream_session::factory_t
stream_factory_of (endpoint_t const &where)
{
  switch (where.kind)
    {
    case endpoint_t::candidate_kind::serial:
      return session::make_serial_factory (where.serial);
    case endpoint_t::candidate_kind::network:
      return session::make_tcp_factory (where.network, where.tcp);
    case endpoint_t::candidate_kind::stream:
      return where.stream_factory;
    case endpoint_t::candidate_kind::hid:
    case endpoint_t::candidate_kind::network_datagram:
    case endpoint_t::candidate_kind::message:
    default:
      break;
    }
  return session::stream_session::factory_t ();
}

session::message_session::factory_t
message_factory_of (endpoint_t const &where)
{
  switch (where.kind)
    {
    case endpoint_t::candidate_kind::network_datagram:
      return session::make_udp_factory (where.network, where.udp);
    case endpoint_t::candidate_kind::hid:
#if defined(LUMEX_TRANSPORT_WITH_HID)
      return hid::make_hid_factory (where.hid);
#else
      break;
#endif
    case endpoint_t::candidate_kind::message:
      return where.message_factory;
    case endpoint_t::candidate_kind::serial:
    case endpoint_t::candidate_kind::network:
    case endpoint_t::candidate_kind::stream:
    default:
      break;
    }
  return session::message_session::factory_t ();
}
} // namespace detail
} // namespace protocol
} // namespace transport
} // namespace applied
} // namespace lumex

#if defined(__clang__)
#pragma clang diagnostic pop
#endif
