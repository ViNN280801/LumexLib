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
 * @file LumexWire.hpp
 * @brief `wire_of_t<P>`: the wire a protocol layer speaks, read from the
 * `framing_` argument of its table, and `has_wire_t<P>`.
 * @details The `framing_` argument of `LUMEX_PROTOCOL_DEFINE` and
 * `LUMEX_PROTOCOL_EXTEND_FRAMED` is one of:
 * - a codec of `core/framing` that its default `options_type` constructs
 *   (`framing::slip::slip_codec`, a `framing::stage::pipeline<...>`): the
 *   wire is that codec;
 * - a wire struct, for a codec with options or a device with more to say:
 *   @code
 *   struct lamp_wire_t
 *   {
 *     using codec_type = framing::length::length_prefix_codec;
 *     static codec_type make_codec ();
 *     // Optional, for a message transport (HID): the report ID of requests.
 *     static std::uint8_t report_id ();
 *     // Optional: written as they are after the open, before the framing (a
 *     // device that has to be switched to the protocol first).
 *     static std::vector<std::uint8_t> out_of_band (endpoint_t const &);
 *   };
 *   @endcode
 * - any other type, as before (a tag): the table names no wire, and
 *   `connect<P>` and `async_discover<P>` need a `Wire` of their own then. A
 *   codec that needs option values (no default options) is such a type: name a
 *   wire struct.
 *
 * `LUMEX_PROTOCOL_EXTEND` takes the wire of its base, and
 * `LUMEX_PROTOCOL_EXTEND_FRAMED` names its own. `core/protocol` does not
 * learn framing: it stores the argument as `framing_type`, and this header
 * reads it. A layer that speaks two wires on two transports passes a `Wire`
 * of its own to `connect<P, Wire>` and `async_discover<P, Wire>`: a class with
 * `static frame_link link (endpoint_t const &, stream::byte_stream)` and, for
 * messages, `link (endpoint_t const &, datagram::message_transport)` (each
 * may take a `framed::framed_options_t const &` after the transport), and the
 * optional `out_of_band`. A `Wire` that has a `link` is used as it is; the
 * wire struct of the table or a codec, given as the `Wire` without a `link`,
 * is made a wire the way a table's `framing_` argument is; any other type does
 * not compile (`Wire has no link for a stream or messages`).
 */
#ifndef LUMEX_APPLIED_TRANSPORT_PROTOCOL_LINK_WIRE_HPP
#define LUMEX_APPLIED_TRANSPORT_PROTOCOL_LINK_WIRE_HPP

#include <cstdint>
#include <type_traits>
#include <utility>

#include "lumex/applied/transport/datagram/LumexMessageTransport.hpp"
#include "lumex/applied/transport/framed/LumexFramedDatagram.hpp"
#include "lumex/applied/transport/framed/LumexFramedStream.hpp"
#include "lumex/applied/transport/framed/LumexFramedTypes.hpp"
#include "lumex/applied/transport/protocol/LumexEndpoint.hpp"
#include "lumex/applied/transport/protocol/link/LumexFrameLink.hpp"
#include "lumex/applied/transport/stream/LumexByteStream.hpp"
#include "lumex/core/utility/macros/LumexKeywords.hpp"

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
namespace detail
{
template <typename... Ts> struct wire_void_t
{
  using type = void;
};

/// A wire struct: `codec_type` and `make_codec ()` giving it.
template <typename W, typename = void>
struct is_wire_struct_t : std::false_type
{
};

template <typename W>
struct is_wire_struct_t<
    W, typename wire_void_t<typename W::codec_type,
                            decltype (W::make_codec ())>::type>
    : std::is_same<typename std::decay<decltype (W::make_codec ())>::type,
                   typename W::codec_type>
{
};

/// A codec of `core/framing` that its default options construct.
template <typename C, typename = void>
struct is_default_codec_t : std::false_type
{
};

template <typename C>
struct is_default_codec_t<C,
                          typename wire_void_t<typename C::options_type>::type>
    : std::integral_constant<
          bool, std::is_default_constructible<typename C::options_type>::value
                    && std::is_constructible<
                        C, typename C::options_type const &>::value>
{
};

/// The report ID of a wire struct: its `report_id ()`, else 0.
template <typename W, typename = void> struct wire_report_id_t
{
  static std::uint8_t
  get ()
  {
    return 0;
  }
};

template <typename W>
struct wire_report_id_t<W,
                        typename wire_void_t<decltype (W::report_id ())>::type>
{
  static std::uint8_t
  get ()
  {
    return static_cast<std::uint8_t> (W::report_id ());
  }
};

/// What the `framing_` argument `F` is: a wire struct, a codec, or nothing.
template <typename F, bool Struct = is_wire_struct_t<F>::value,
          bool Codec = is_default_codec_t<F>::value>
struct wire_select_t
{
  static bool const known = false;
};

template <typename F, bool Codec> struct wire_select_t<F, true, Codec>
{
  static bool const known = true;
  using codec_type = typename F::codec_type;
  using source_type = F;

  static codec_type
  make_codec ()
  {
    return F::make_codec ();
  }

  static std::uint8_t
  report_id ()
  {
    return wire_report_id_t<F>::get ();
  }
};

template <typename F> struct wire_select_t<F, false, true>
{
  static bool const known = true;
  using codec_type = F;
  using source_type = void;

  static codec_type
  make_codec ()
  {
    return codec_type (typename F::options_type ());
  }

  static std::uint8_t
  report_id ()
  {
    return 0;
  }
};

template <typename F, bool Struct, bool Codec>
bool const wire_select_t<F, Struct, Codec>::known;
template <typename F, bool Codec>
bool const wire_select_t<F, true, Codec>::known;
template <typename F> bool const wire_select_t<F, false, true>::known;

/// What a wire has for a transport: a pointer to its function, null when it
/// has none (see discovery and connect).
template <typename Wire, typename = void> struct wire_stream_link_t
{
  static LUMEX_CONSTEXPR frame_link (*const value) (endpoint_t const &,
                                                    stream::byte_stream)
      = nullptr;
};

template <typename Wire>
struct wire_stream_link_t<Wire,
                          typename wire_void_t<decltype (Wire::link (
                              std::declval<endpoint_t const &> (),
                              std::declval<stream::byte_stream> ()))>::type>
{
  static frame_link
  value (endpoint_t const &candidate, stream::byte_stream opened)
  {
    return Wire::link (candidate, std::move (opened));
  }
};

template <typename Wire, typename = void> struct wire_message_link_t
{
  static LUMEX_CONSTEXPR
  frame_link (*const value) (endpoint_t const &, datagram::message_transport)
      = nullptr;
};

template <typename Wire>
struct wire_message_link_t<
    Wire, typename wire_void_t<decltype (Wire::link (
              std::declval<endpoint_t const &> (),
              std::declval<datagram::message_transport> ()))>::type>
{
  static frame_link
  value (endpoint_t const &candidate, datagram::message_transport opened)
  {
    return Wire::link (candidate, std::move (opened));
  }
};

template <typename Wire, typename = void> struct wire_out_of_band_t
{
  static LUMEX_CONSTEXPR
  std::vector<std::uint8_t> (*const value) (endpoint_t const &)
      = nullptr;
};

template <typename Wire>
struct wire_out_of_band_t<Wire,
                          typename wire_void_t<decltype (Wire::out_of_band (
                              std::declval<endpoint_t const &> ()))>::type>
{
  static std::vector<std::uint8_t>
  value (endpoint_t const &candidate)
  {
    return Wire::out_of_band (candidate);
  }
};

/// A table that names no wire.
template <typename P, bool Known> struct wire_of_impl_t
{
  static_assert (Known,
                 "LUMEX_PROTOCOL: the table names no wire for this layer: "
                 "give the framing_ argument of the table a codec of "
                 "core/framing or a wire struct (codec_type and make_codec "
                 "()), or pass a Wire to connect<P, Wire> and "
                 "async_discover<P, Wire>; a codec that needs option values: "
                 "name a wire struct");
  /// Marks the wire of a table that names none (its own message is the one).
  using lumex_no_wire = void;
};

/// The wire a `framing_` argument `F` (a wire struct or a codec) makes.
template <typename F> struct wire_over_t
{
  using selected = wire_select_t<F>;
  using codec_type = typename selected::codec_type;

  static codec_type
  make_codec ()
  {
    return selected::make_codec ();
  }

  static std::uint8_t
  report_id ()
  {
    return selected::report_id ();
  }

  /// The sequence the wire struct wants written first, when it has one.
  template <typename W = typename selected::source_type>
  static auto
  out_of_band (endpoint_t const &where) -> decltype (W::out_of_band (where))
  {
    return W::out_of_band (where);
  }

  static frame_link
  link (endpoint_t const &, stream::byte_stream opened,
        framed::framed_options_t const &options = framed::framed_options_t ())
  {
    return frame_link (framed::framed_stream<codec_type> (
        std::move (opened), make_codec (), options));
  }

  static frame_link
  link (endpoint_t const &, datagram::message_transport opened,
        framed::framed_options_t const &options = framed::framed_options_t ())
  {
    return frame_link (framed::framed_datagram<codec_type> (
                           std::move (opened), make_codec (), options),
                       report_id ());
  }
};

template <typename P>
struct wire_of_impl_t<P, true> : wire_over_t<typename P::framing_type>
{
};

/// Whether `Wire` links a stream or messages itself.
template <typename Wire, typename = void>
struct wire_links_stream_t : std::false_type
{
};

template <typename Wire>
struct wire_links_stream_t<Wire,
                           typename wire_void_t<decltype (Wire::link (
                               std::declval<endpoint_t const &> (),
                               std::declval<stream::byte_stream> ()))>::type>
    : std::true_type
{
};

template <typename Wire, typename = void>
struct wire_links_messages_t : std::false_type
{
};

template <typename Wire>
struct wire_links_messages_t<
    Wire, typename wire_void_t<decltype (Wire::link (
              std::declval<endpoint_t const &> (),
              std::declval<datagram::message_transport> ()))>::type>
    : std::true_type
{
};

/**
 * The wire `connect` and `async_discover` use for an explicit `Wire`: one
 * with a `link` as it is; a wire struct or a codec without one (the
 * `framing_` argument of a table, given as it is) made a wire by
 * `wire_over_t`; anything else is refused.
 */
/// Whether `Wire` is the wire of a table that names none: the message of the
/// table says it, no other is added.
template <typename Wire, typename = void>
struct wire_names_nothing_t : std::false_type
{
};

template <typename Wire>
struct wire_names_nothing_t<
    Wire, typename wire_void_t<typename Wire::lumex_no_wire>::type>
    : std::true_type
{
};

template <typename Wire,
          bool Link = wire_links_stream_t<Wire>::value
                      || wire_links_messages_t<Wire>::value,
          bool Own
          = is_wire_struct_t<Wire>::value || is_default_codec_t<Wire>::value>
struct normalized_wire_t
{
  static_assert (Link || Own || wire_names_nothing_t<Wire>::value,
                 "LUMEX_PROTOCOL: Wire has no link for a stream or messages: "
                 "give it static link (endpoint_t const &, "
                 "stream::byte_stream) or link (endpoint_t const &, "
                 "datagram::message_transport), or pass a wire struct "
                 "(codec_type and make_codec ()) or a codec of core/framing");
  using type = Wire;
};

template <typename Wire, bool Own> struct normalized_wire_t<Wire, true, Own>
{
  using type = Wire;
};

template <typename Wire> struct normalized_wire_t<Wire, false, true>
{
  using type = wire_over_t<Wire>;
};

template <typename Wire>
using wire_for_t = typename normalized_wire_t<Wire>::type;
} // namespace detail

/// @brief True when the `framing_` argument of the table of `P` names a wire
/// (a codec or a wire struct, see the file description).
template <typename P>
struct has_wire_t
    : std::integral_constant<
          bool, detail::wire_select_t<typename P::framing_type>::known>
{
};

/// @brief The wire layer `P` speaks (see the file description): `codec_type`,
/// `make_codec ()`, `report_id ()`, `link (endpoint, stream)`,
/// `link (endpoint, messages)` and, when the wire struct has it,
/// `out_of_band (endpoint)`.
template <typename P>
struct wire_of_t : detail::wire_of_impl_t<P, has_wire_t<P>::value>
{
};
} // namespace protocol
} // namespace transport
} // namespace applied
} // namespace lumex

#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#endif // !LUMEX_APPLIED_TRANSPORT_PROTOCOL_LINK_WIRE_HPP
