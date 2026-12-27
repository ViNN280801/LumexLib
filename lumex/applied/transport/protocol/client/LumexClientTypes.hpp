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
 * @file LumexClientTypes.hpp
 * @brief The types of the generated client of `applied/transport/protocol`:
 * the confirmation of a dangerous row, what a row returns, the identity of a
 * device, the options of a client.
 */
#ifndef LUMEX_APPLIED_TRANSPORT_PROTOCOL_CLIENT_CLIENT_TYPES_HPP
#define LUMEX_APPLIED_TRANSPORT_PROTOCOL_CLIENT_CLIENT_TYPES_HPP

#include <cstdint>
#include <string>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

#include "lumex/applied/transport/protocol/LumexDialogueTypes.hpp"
#include "lumex/applied/transport/protocol/dialogue/LumexDialogueFeatures.hpp"
#include "lumex/applied/transport/protocol/dsl/LumexDialogueVocabulary.hpp"
#include "lumex/core/expected/Expected"
#include "lumex/core/protocol/dsl/LumexProtocolScenario.hpp"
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
/// @brief The confirmation a `dangerous` row needs as its first argument, the
/// type a scenario takes too.
using ::lumex::core::protocol::dsl::confirm_t;

/// @brief `client.ROW (confirm, args...)`.
using ::lumex::core::protocol::dsl::confirm;

/// @brief What the client gives for `Row`: the value of a field or a layout,
/// `field::record<>` without a reply, the value of the message of
/// `reply_row<R>`, the `value_type` of a reply kind of the dialogue.
template <typename Row>
using reply_of = typename dialogue::reply_value_of_t<Row>::type;

namespace detail
{
/// @brief What a call of a row that has no NAK hands the handler in the
/// place of one.
struct no_nak_t
{
};

// The value of the NAK of the reply kind of a row, `no_nak_t` for any other
// reply; and whether there is one.
template <typename Reply> struct nak_slot_of_reply_t
{
  using has_nak = std::false_type;
  using type = no_nak_t;
};

template <typename Ack, typename Nak>
struct nak_slot_of_reply_t<dialogue::ack_nak_t<Ack, Nak>>
{
  using has_nak = std::true_type;
  using type = typename dialogue::ack_nak_t<Ack, Nak>::nak_value_type;
};

template <typename Row>
struct nak_slot_t : nak_slot_of_reply_t<typename Row::reply_type>
{
};
} // namespace detail

/**
 * @brief `nak_of<Row>`: the value of the NAK of a row whose reply is
 * `ack_nak<Ack, Nak>` (the value of `Nak`: a layout's named value, a
 * field's value).
 */
template <typename Row> using nak_of = typename detail::nak_slot_t<Row>::type;

/**
 * @brief The error of a call of a row whose reply is `ack_nak<Ack, Nak>`:
 * an `std::error_code` that also holds the value the device refused with.
 * @details It converts to `std::error_code` implicitly, tells whether it is
 * an error, compares with error codes, error conditions and the enumerators
 * of `protocol_errc` and `transport_errc`, and has `message ()`. `nak ()` is
 * the NAK of the device when the error is `protocol_errc::nak` (a NAK that
 * ended the exchange after its retries: the last one), else a default value.
 */
template <typename Nak> class nak_error_t
{
public:
  /// @brief No error.
  nak_error_t () : code_ (), nak_ () {}

  /// @brief An error that came with no NAK.
  nak_error_t (std::error_code const &code) : code_ (code), nak_ () {}

  /// @brief An error with the NAK the device sent.
  nak_error_t (std::error_code const &code, Nak nak)
      : code_ (code), nak_ (std::move (nak))
  {
  }

  /// @brief The error as `std::error_code`.
  operator std::error_code () const LUMEX_NOEXCEPT { return code_; }

  /// @brief The error as `std::error_code`.
  std::error_code const &
  code () const LUMEX_NOEXCEPT
  {
    return code_;
  }

  /// @brief Whether it is an error.
  explicit
  operator bool () const LUMEX_NOEXCEPT
  {
    return static_cast<bool> (code_);
  }

  /// @brief The value of the code.
  int
  value () const LUMEX_NOEXCEPT
  {
    return code_.value ();
  }

  /// @brief The category of the code.
  std::error_category const &
  category () const LUMEX_NOEXCEPT
  {
    return code_.category ();
  }

  /// @brief The text of the code.
  std::string
  message () const
  {
    return code_.message ();
  }

  /// @brief The NAK of the device: its value when the error is the NAK that
  /// ended the exchange, a default value otherwise.
  Nak const &
  nak () const LUMEX_NOEXCEPT
  {
    return nak_;
  }

  /// @brief Compares the code.
  friend bool
  operator== (nak_error_t const &left, nak_error_t const &right) LUMEX_NOEXCEPT
  {
    return left.code_ == right.code_;
  }

  /// @brief Compares the code.
  friend bool
  operator!= (nak_error_t const &left, nak_error_t const &right) LUMEX_NOEXCEPT
  {
    return left.code_ != right.code_;
  }

  /// @brief Compares the code with an error code.
  friend bool
  operator== (nak_error_t const &left,
              std::error_code const &right) LUMEX_NOEXCEPT
  {
    return left.code_ == right;
  }

  /// @brief Compares the code with an error code.
  friend bool
  operator== (std::error_code const &left,
              nak_error_t const &right) LUMEX_NOEXCEPT
  {
    return left == right.code_;
  }

  /// @brief Compares the code with an error code.
  friend bool
  operator!= (nak_error_t const &left,
              std::error_code const &right) LUMEX_NOEXCEPT
  {
    return left.code_ != right;
  }

  /// @brief Compares the code with an error code.
  friend bool
  operator!= (std::error_code const &left,
              nak_error_t const &right) LUMEX_NOEXCEPT
  {
    return left != right.code_;
  }

  /// @brief Compares the code with an error condition.
  friend bool
  operator== (nak_error_t const &left,
              std::error_condition const &right) LUMEX_NOEXCEPT
  {
    return left.code_ == right;
  }

  /// @brief Compares the code with an error condition.
  friend bool
  operator!= (nak_error_t const &left,
              std::error_condition const &right) LUMEX_NOEXCEPT
  {
    return left.code_ != right;
  }

  /// @brief Compares the code with an enumerator of an error enumeration.
  template <typename E>
  friend typename std::enable_if<std::is_error_code_enum<E>::value, bool>::type
  operator== (nak_error_t const &left, E right) LUMEX_NOEXCEPT
  {
    return left.code_ == make_error_code (right);
  }

  /// @copydoc operator==
  template <typename E>
  friend typename std::enable_if<std::is_error_code_enum<E>::value, bool>::type
  operator!= (nak_error_t const &left, E right) LUMEX_NOEXCEPT
  {
    return left.code_ != make_error_code (right);
  }

  /// @copydoc operator==
  template <typename E>
  friend typename std::enable_if<std::is_error_condition_enum<E>::value,
                                 bool>::type
  operator== (nak_error_t const &left, E right) LUMEX_NOEXCEPT
  {
    return left.code_ == std::error_condition (right);
  }

  /// @copydoc operator==
  template <typename E>
  friend typename std::enable_if<std::is_error_condition_enum<E>::value,
                                 bool>::type
  operator!= (nak_error_t const &left, E right) LUMEX_NOEXCEPT
  {
    return left.code_ != std::error_condition (right);
  }

private:
  std::error_code code_;
  Nak nak_;
};

namespace detail
{
template <typename Row, bool HasNak = detail::nak_slot_t<Row>::has_nak::value>
struct call_error_select_t
{
  using type = std::error_code;
};

template <typename Row> struct call_error_select_t<Row, true>
{
  using type = nak_error_t<typename nak_slot_t<Row>::type>;
};
} // namespace detail

/**
 * @brief The error of a synchronous call of `Row`: `std::error_code`, and
 * for a row whose reply is `ack_nak<Ack, Nak>` a `nak_error_t` whose `nak ()`
 * is the value of the NAK.
 */
template <typename Row>
using call_error_t = typename detail::call_error_select_t<Row>::type;

/// @brief The result of a synchronous call of `Row`.
template <typename Row>
using call_result_t
    = ::lumex::core::expected::result::expected<reply_of<Row>,
                                                call_error_t<Row>>;

/**
 * @brief What a device says of itself in the reply of `identify_with<Row>`.
 * @details The reader of the table (`identify_with<Row, Reader>`, else
 * `identity_of_t<P>`) fills it. `model`, `firmware` and `values`
 * go into the session of the client (`session_context_t`), which the decoders
 * and the availability of the rows read; `layer` names the layer of
 * `layer_set<...>` the device speaks.
 */
struct identity_t
{
  /// The model name, empty when the device does not say.
  std::string model;
  /// The firmware version as the table writes it (see `firmware (from, to)`),
  /// 0 when the device does not say.
  std::uint32_t firmware = 0;
  /// The serial number, empty when the device does not say.
  std::string serial_number;
  /// The `protocol_name ()` of the layer of the device; without `layer_set`
  /// the client puts the name of its own layer here.
  std::string layer;
  /// Named values for the session (the key of a `union_by_context_`).
  std::vector<std::pair<std::string, std::int64_t>> values;
};

/// @brief The result of a synchronous `identify ()`.
using identity_result_t
    = ::lumex::core::expected::result::expected<identity_t, std::error_code>;

/**
 * @brief How the reply of `identify_with<Row>` of layer `P` reads as an
 * identity, when the table names no reader (`identify_with<Row, Reader>`
 * does, next to the row: prefer it); the author of the table specializes it,
 * for the layer that names the row or a base of it (a layer takes what its
 * base says). It stays the hook for a table one cannot edit.
 * @code
 * template <> struct identity_of_t<my_base>
 * {
 *   static std::error_code
 *   read (reply_of<my_base::INFO_t> const &reply, identity_t &identity)
 *   {
 *     identity.firmware = field::get<1> (reply);
 *     identity.layer = field::get<2> (reply) == 2 ? "my_v2" : "my_v1";
 *     return std::error_code ();
 *   }
 * };
 * @endcode
 * An error ends the identification with it.
 */
template <typename P>
struct identity_of_t
/// @cond LUMEX_INTERNAL
    : identity_of_t<typename P::base_protocol>
/// @endcond
{
};

/// @brief The end of the chain: nobody said how the identity reads.
template <> struct identity_of_t<void>
{
  /// Marks the end of the chain.
  using lumex_no_identity = void;
};

/// @brief The options of a `client`.
struct client_options_t
{
  /// The options of its dialogue: `dialogue::options_for<P> ()` holds what
  /// the table says, `client_options_for<P> ()` starts from them. The
  /// features of the table are put in when empty.
  dialogue_options_t dialogue;
};

/// @brief The options of a client of layer `P` as the table says.
template <typename P>
client_options_t
client_options_for ()
{
  client_options_t out;
  out.dialogue = dialogue::options_for<P> ();
  return out;
}
} // namespace protocol
} // namespace transport
} // namespace applied
} // namespace lumex

#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#endif // !LUMEX_APPLIED_TRANSPORT_PROTOCOL_CLIENT_CLIENT_TYPES_HPP
