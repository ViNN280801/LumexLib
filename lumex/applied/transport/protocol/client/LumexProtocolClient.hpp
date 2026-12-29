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
 * @file LumexProtocolClient.hpp
 * @brief `client<P>`: the class generated from a protocol table. Every row of
 * layer `P` is a method named by the identifier of the row, in every token
 * style; `identify ()` learns what the device is and selects its layer;
 * `as<L> ()` reaches the rows of the layer it selected.
 * @details The client is a thin layer of templates over `dialogue_engine`: a
 * method instantiates what that one row needs (its request, its reply) and
 * nothing else. The forms of a method, told apart by the number of arguments
 * at compile time:
 * @code
 * client.ROW (args...);                // sync: the row's timeout and retries
 * client.ROW (args..., deadline_t (500));  // sync: at most that long
 * client.ROW (args..., token);         // async: void (error_code,
 * reply_of<Row>) client.ERASE (confirm, args...);     // a dangerous row, in
 * any of the forms
 * @endcode
 * There is one argument per request field. A wrong number of them, a dangerous
 * row without `confirm` and `confirm` on another row do not compile. An
 * argument that does not fit its field (`invalid_value`) sends nothing and
 * ends the call the way any error does. The specification name of a row is
 * what the logs and `index.describe` write; the method carries the identifier,
 * since `X_AS` exists for a name C++ cannot spell. A row named like a member
 * of the class (`close`, `on`, `as`, ...) does not compile: the name would be
 * ambiguous between the member and the method, so the table names the row with
 * another identifier by `X_AS`, keeping the name as its specification name.
 *
 * Results. A sync call returns `call_result_t<Row>`: the value or the error of
 * the exchange (`timeout`, `retries_exhausted`, `refused`, `link_lost`, ...).
 * The error of `would_deadlock` comes at once, with nothing sent, from a
 * thread that runs the executor of the link: the reply would need that very
 * thread. A sync call needs another thread to run the executor; on a stopped
 * `io_context` it ends with `cancelled`, and it blocks as long as no thread
 * has started to run one that never stopped (the deadline form ends in any
 * case). The deadline ends the wait with `protocol_errc::timeout` and cancels
 * the exchange, whose late reply then is a late one; it is wall-clock time
 * whatever the timer source of the options is, while the timeouts and the
 * retries of the row run on that source. An async call completes exactly once,
 * never inside the call, on the associated executor of its handler (by default
 * the strand of the dialogue), and the client keeps no work on that executor.
 * On an error the handler gets a default value, except a reply that was read
 * and refused (`refused`, `not_confirmed`): then the value the device sent.
 * What `dialogue_engine` says of per-exchange cancellation holds for the
 * async form.
 *
 * Layers. The client is typed by one layer `P`. A protocol option
 * `layer_set<L...>` names the layers a device may speak and
 * `identify_with<Row, Reader>` the row that tells and, in `Reader`, how its
 * reply reads as an identity (without a `Reader`, `identity_of_t<P>` says).
 * `identify ()` then fills the session (model, firmware, layer,
 * named values) and selects the layer the identity names: frames, logs,
 * events, the features of the table and the decoders from then on follow it.
 * Of the options, `max_in_flight`, the default timeout, the default retries
 * and `late_reply_window_ms` follow it only where they are what the layer in
 * use gives: a value the application changed stays (the options of
 * `client_options_t ()` hold none of the table, so each stays where it differs
 * from what the layer gives). A layer that says nothing of one of them gives
 * the value of the library, as for a new client over it. A device
 * that names no layer of the set ends `identify ()` with `not_supported` and
 * changes nothing. After that, a method of `P` whose row the identified layer
 * has not (it is another layer's, or the layer replaced it), or which is not
 * in the firmware and the model of the session, answers `not_supported` and
 * sends nothing. A row of another layer goes through `client.template as<L>
 * ()`, which answers `not_supported` until `identify ()` found `L` or a layer
 * derived from it; a layer that is no layer of this client does not compile.
 * Without `layer_set` the identified layer is `P`. The codec belongs to the
 * link the client was given: a layer of another wire form needs a client over
 * a link of its own.
 *
 * Reconnect. A client over a link that connects again by itself (a framed
 * adapter over `stream_session::as_byte_stream` or
 * `message_session::as_message_transport`) knows its device only through the
 * connection it identified it on. `dialogue_engine` ("Reconnect") says what
 * happens to the calls; the client adds what a device is:
 * - The loss forgets it: `session ()` loses the model, the firmware and the
 *   layer (named values stay, the next `identify ()` replaces those it names),
 *   `identity ()` answers `link_lost`, a call through `as<L> ()` and a method
 *   of `P` answer `link_lost`, with nothing sent. `engine ().index ()` stays
 *   the layer found last until a new one is found.
 * - A new connection repeats the identification before anything else. `on_
 *   reconnect` then says how it went. Until it did, the answers above hold.
 * - It found the same device (the same model, firmware, serial number and
 *   layer): the calls that waited go out, the streams are on again.
 * - It found another device: the new identity holds at once, as after an
 *   `identify ()` that found it, what waited ends with `link_lost` and no
 * stream is turned on. The handler sees it in the identity.
 * - It failed: a timeout gives the connection up, so the link connects again
 *   and the identification runs again, with the backoff of the link. A device
 *   that names no layer of `layer_set` (or a reply that does not read) leaves
 *   the link open and the client unchecked: `identity ()`, `as<L> ()` and the
 *   methods of `P` answer `not_supported`, until a new connection or an
 *   `identify ()` of the application that finds the device.
 * A table without `identify_with` (or without a `Reader` and an
 * `identity_of_t`, or whose row has request fields) cannot tell: its session
 * stays, the new connection counts as the same device, `identity ()` answers
 * `not_supported` and `on_reconnect` gets an empty identity. The first open of
 * the link is no reconnect.
 *
 * Threads and lifetime. Every member may be called from any thread. The
 * session is a value the client replaces as a whole, so `session ()` gives a
 * copy that stays true; a request is encoded and a reply decoded with the
 * session of that moment. A table the index refuses (two rows of one name)
 * answers every call with the error of the index. Destroying the client, also
 * inside one of its handlers and from a handler that owns it, closes the
 * dialogue asynchronously and returns: the calls in flight end with
 * `cancelled`. A handler that owns the client is a cycle until `close ()` or
 * the end of the `io_context`, which break it as they do for
 * `dialogue_engine`. The client is not copied but moved (it holds the shared
 * state of its dialogue): `connect<P>` hands one out. A client that was moved
 * from, and a default constructed one, is empty: its rows end with
 * `transport_errc::cancelled` (never inside the call), `identify ()` and
 * `async_identify` with `not_supported`, `identity ()` says `not_supported`,
 * `session ()`, `statistics ()` and `session_statistics ()` are empty,
 * `cancel ()`, `close ()`, `set_session`, `on_reconnect`, `on_unknown` and
 * `unsubscribe` do nothing, `on<Row>` gives a subscription of 0 and
 * `async_enable_streams` ends with `cancelled`; only `engine ()` and
 * `get_strand ()` need a client that has a dialogue. Assigning a client to
 * another closes the dialogue the other had. Like every object on a strand,
 * it goes before the `io_context` when nothing else owns it.
 */
#ifndef LUMEX_APPLIED_TRANSPORT_PROTOCOL_CLIENT_PROTOCOL_CLIENT_HPP
#define LUMEX_APPLIED_TRANSPORT_PROTOCOL_CLIENT_PROTOCOL_CLIENT_HPP

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <system_error>
#include <tuple>
#include <type_traits>
#include <utility>

#include "lumex/applied/transport/detail/LumexAsio.hpp"
#include "lumex/applied/transport/detail/LumexErasedHandlers.hpp"
#include "lumex/applied/transport/detail/LumexSyncWait.hpp"
#include "lumex/applied/transport/error/LumexTransportErrc.hpp"
#include "lumex/applied/transport/log/LumexTransportLog.hpp"
#include "lumex/applied/transport/protocol/LumexDialogueTypes.hpp"
#include "lumex/applied/transport/protocol/client/LumexClientTypes.hpp"
#include "lumex/applied/transport/protocol/dialogue/LumexDialogue.hpp"
#include "lumex/applied/transport/protocol/dialogue/LumexDialogueFeatures.hpp"
#include "lumex/applied/transport/protocol/dialogue/LumexReplyReader.hpp"
#include "lumex/applied/transport/protocol/dsl/LumexDialogueVocabulary.hpp"
#include "lumex/applied/transport/protocol/link/LumexFrameLink.hpp"
#include "lumex/core/contracts/LumexContracts"
#include "lumex/core/expected/Expected"
#include "lumex/core/protocol/dsl/LumexProtocolRow.hpp"
#include "lumex/core/protocol/dsl/LumexProtocolTypeList.hpp"
#include "lumex/core/protocol/error/LumexProtocolErrc.hpp"
#include "lumex/core/protocol/field/LumexProtocolContext.hpp"
#include "lumex/core/protocol/index/LumexProtocolIndex.hpp"
#include "lumex/core/protocol/index/LumexProtocolSession.hpp"
#include "lumex/core/protocol/layout/LumexProtocolCodec.hpp"
#include "lumex/core/protocol/layout/LumexProtocolLayoutBase.hpp"
#include "lumex/core/protocol/layout/LumexProtocolMessage.hpp"
#include "lumex/core/utility/macros/LumexKeywords.hpp"
#include "lumex/core/utility/sequence/LumexIndexSequence.hpp"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpadded"
#pragma clang diagnostic ignored "-Wunsafe-buffer-usage"
#pragma clang diagnostic ignored "-Wexit-time-destructors"
#endif

namespace lumex
{
namespace applied
{
namespace transport
{
namespace protocol
{
template <typename P> class client;
template <typename Owner, typename L> class client_layer;

namespace detail
{
template <typename P> class client_members_t;
}

namespace detail
{
namespace client_dsl = ::lumex::core::protocol::dsl;
namespace client_index = ::lumex::core::protocol::index;
namespace client_layout = ::lumex::core::protocol::layout;
namespace client_field = ::lumex::core::protocol::field;
namespace client_error = ::lumex::core::protocol::error;
namespace client_tdetail = ::lumex::applied::transport::detail;

/// @brief What a call reads of the client at one moment: never changed once
/// made.
struct client_snapshot_t
{
  /// The session of the device.
  client_index::session_context_t session;
  /// The position of the identified layer in the layers of the client, -1
  /// before `identify ()` found one and after a loss of the connection.
  int layer = -1;
  /// What the calls that need a layer hear while `layer` is -1 (none: the
  /// client never looked for one).
  std::error_code why;
  /// What the device said in the last identification, also one that failed;
  /// emptied by a loss.
  identity_t said;
  /// The identity of the device of the connection before.
  bool has_previous = false;
  identity_t previous;
};

/// @brief What the client shares with its calls in flight: nothing that keeps
/// the dialogue or a handler alive.
class client_state_t
{
public:
  client_state_t () : current_ (std::make_shared<client_snapshot_t const> ())
  {
  }

  /// @brief What holds now (any thread).
  std::shared_ptr<client_snapshot_t const>
  snapshot () const
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    return current_;
  }

  /**
   * @brief Makes the next snapshot from the current one, by `change`, and
   * publishes it: the read, the change and the publication are one step (any
   * thread), so that two of them never start from the same snapshot. Gives the
   * snapshot published. `change` runs under the lock and does nothing else
   * than change the copy it gets (no call into the dialogue, no handler, no
   * post), so the lock is a leaf and cannot take part in a deadlock; nothing
   * is published when it throws.
   */
  template <typename Change>
  std::shared_ptr<client_snapshot_t const>
  update (Change &&change)
  {
    std::shared_ptr<client_snapshot_t> made
        = std::make_shared<client_snapshot_t> ();
    std::lock_guard<std::mutex> const lock (mutex_);
    *made = *current_;
    change (*made);
    current_ = std::move (made);
    return current_;
  }

  /// @brief The dialogue, for the steps of a reconnect, which the options of
  /// that very dialogue carry (held weakly; any thread).
  void
  set_engine (std::weak_ptr<dialogue_engine> engine)
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    engine_ = std::move (engine);
  }

  /// @brief The dialogue while it lives (any thread).
  std::shared_ptr<dialogue_engine>
  engine () const
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    return engine_.lock ();
  }

private:
  mutable std::mutex mutex_;
  std::shared_ptr<client_snapshot_t const> current_;
  std::weak_ptr<dialogue_engine> engine_;
};

/// @brief The dialogue and the state of a client, as a call holds them.
struct client_core_t
{
  std::weak_ptr<dialogue_engine> engine;
  std::shared_ptr<client_state_t> state;

  // The strand the initiating functions report (the system executor when the
  // client is gone).
  executor_type
  executor () const
  {
    std::shared_ptr<dialogue_engine> const live = engine.lock ();
    return live ? executor_type (live->get_strand ())
                : executor_type (asio::system_executor ());
  }
};

/// @brief The layers a client may find, at run time.
struct client_layer_entry_t
{
  char const *name;
  client_index::index_result_t const *index;
  protocol_features_t const *features;
};

template <typename List> struct client_layers_t;

template <typename... L> struct client_layers_t<client_dsl::type_list<L...>>
{
  static client_layer_entry_t const *
  get ()
  {
    static client_layer_entry_t const items[sizeof...(L)]
        = { { L::protocol_name (), &client_index::protocol_index<L> (),
              dialogue::features_of<L> () }... };
    return items;
  }

  // The layer at `at` is `Base` or derived from it.
  template <typename Base>
  static bool
  is_a (int at) LUMEX_NOEXCEPT
  {
    static bool const items[sizeof...(L)]
        = { std::is_base_of<Base, L>::value... };
    return items[at];
  }

  // The layer at `at` has this very row.
  template <typename Row>
  static bool
  has_row (int at) LUMEX_NOEXCEPT
  {
    static bool const items[sizeof...(L)] = { client_dsl::list_contains<
        typename client_dsl::commands_of<L>::type, Row>::value... };
    return items[at];
  }

  static LUMEX_CONSTEXPR int
  count () LUMEX_NOEXCEPT
  {
    return static_cast<int> (sizeof...(L));
  }
};

// Whether `L` can be the layer of a client of `Owner`: its own layer or one it
// derives from, a layer of the set or one those derive from.
template <typename Owner, typename L, typename List> struct layer_reachable_t;

template <typename Owner, typename L, typename... Set>
struct layer_reachable_t<Owner, L, client_dsl::type_list<Set...>>
    : dialogue::detail::all_t<std::is_base_of<L, Owner>::value
                              || !dialogue::detail::all_t<
                                  !std::is_base_of<L, Set>::value...>::value>
{
};

// The row's value as the client gives it.
template <typename Value>
inline client_layout::decode_result_t<Value>
decoded_value (Value value)
{
  return client_layout::decode_result_t<Value> (std::move (value));
}

template <typename Decoded, typename Reply> struct kind_value_of_t;

template <typename Decoded, typename A, typename N>
struct kind_value_of_t<Decoded, dialogue::ack_nak_t<A, N>>
{
  static typename dialogue::ack_nak_t<A, N>::value_type
  get (Decoded const &decoded)
  {
    return decoded.ack;
  }
};

template <typename Decoded, typename A, typename C>
struct kind_value_of_t<Decoded, dialogue::two_phase_t<A, C>>
{
  static typename dialogue::two_phase_t<A, C>::value_type
  get (Decoded const &decoded)
  {
    return decoded.completion;
  }
};

template <typename Decoded, typename T>
struct kind_value_of_t<Decoded, dialogue::echo_set_t<T>>
{
  static typename dialogue::echo_set_t<T>::value_type
  get (Decoded const &decoded)
  {
    return decoded.value;
  }
};

template <typename Decoded, typename T>
struct kind_value_of_t<Decoded, dialogue::echo_zero_on_error_t<T>>
{
  static typename dialogue::echo_zero_on_error_t<T>::value_type
  get (Decoded const &decoded)
  {
    return decoded.value;
  }
};

template <typename Decoded, typename T>
struct kind_value_of_t<Decoded, dialogue::state_instead_of_refusal_t<T>>
{
  static typename dialogue::state_instead_of_refusal_t<T>::value_type
  get (Decoded const &decoded)
  {
    return decoded.value;
  }
};

/// @brief How the frame that answered an exchange of `Row` reads, in layer
/// `L`.
template <typename L, typename Row,
          typename ReplyRow =
              typename dialogue::row_traits_t<L, Row>::reply_row,
          int Form = dialogue::detail::reply_form_t<Row>::value>
struct reply_decoder_t;

// No reply: the exchange ended with the write.
template <typename L, typename Row> struct reply_decoder_t<L, Row, void, 0>
{
  static client_layout::decode_result_t<reply_of<Row>>
  decode (client_layout::bytes_view_t, client_field::decode_context_t const *)
  {
    return decoded_value (reply_of<Row> ());
  }
};

// A field or a layout of the core.
template <typename L, typename Row> struct reply_decoder_t<L, Row, void, 1>
{
  static client_layout::decode_result_t<reply_of<Row>>
  decode (client_layout::bytes_view_t frame,
          client_field::decode_context_t const *context)
  {
    return client_layout::decode_reply_message<L, Row> (frame, context);
  }
};

// A reply kind of the dialogue: the reader already said it completes.
template <typename L, typename Row> struct reply_decoder_t<L, Row, void, 2>
{
  static client_layout::decode_result_t<reply_of<Row>>
  decode (client_layout::bytes_view_t frame,
          client_field::decode_context_t const *context)
  {
    using decoded_type = dialogue::decoded_reply_t<typename Row::reply_type>;
    client_layout::decode_result_t<decoded_type> const decoded
        = dialogue::decode_reply_kind<L, Row> (frame, context);
    if (!decoded)
      return ::lumex::core::expected::error::unexpected<std::error_code> (
          decoded.error ());
    return decoded_value (
        kind_value_of_t<decoded_type, typename Row::reply_type>::get (
            *decoded));
  }
};

// The message of the row of `reply_row<R>`.
template <typename L, typename Row, typename ReplyRow>
struct reply_decoder_t<L, Row, ReplyRow, 0>
{
  static client_layout::decode_result_t<reply_of<Row>>
  decode (client_layout::bytes_view_t frame,
          client_field::decode_context_t const *context)
  {
    return client_layout::decode_reply_message<L, ReplyRow> (frame, context);
  }
};

// The value of the NAK of the frame that ended an exchange of `Row` with
// `nak` (a default value when it does not decode, or for a row without NAK).
template <typename L, typename Row,
          bool HasNak = nak_slot_t<Row>::has_nak::value>
struct nak_decoder_t
{
  static nak_of<Row>
  decode (client_layout::bytes_view_t, client_field::decode_context_t const *)
  {
    return nak_of<Row> ();
  }
};

template <typename L, typename Row> struct nak_decoder_t<L, Row, true>
{
  static nak_of<Row>
  decode (client_layout::bytes_view_t frame,
          client_field::decode_context_t const *context)
  {
    using decoded_type = dialogue::decoded_reply_t<typename Row::reply_type>;
    client_layout::decode_result_t<decoded_type> const decoded
        = dialogue::decode_reply_kind<L, Row> (frame, context);
    if (decoded && decoded->part == dialogue::reply_part::nak)
      return decoded->nak;
    return nak_of<Row> ();
  }
};

// Whether a handler of a call of `Row` takes the NAK as a third argument: the
// row replies with `ack_nak<Ack, Nak>` and the handler can be called with the
// error, the value and the NAK but not with the error and the value alone (a
// handler that takes anything is given the two).
template <typename Handler, typename... Args> struct invocable_with_t
{
  template <typename H>
  static auto test (int) -> decltype (static_cast<void> (std::declval<H> () (
                                          std::declval<Args> ()...)),
                                      std::true_type ());
  template <typename H> static std::false_type test (...);
  using type = decltype (test<Handler> (0));
};

template <typename Handler, typename Row,
          bool HasNak = nak_slot_t<Row>::has_nak::value>
struct takes_nak_t : std::false_type
{
};

template <typename Handler, typename Row>
struct takes_nak_t<Handler, Row, true>
    : std::integral_constant<
          bool, invocable_with_t<Handler, std::error_code, reply_of<Row>,
                                 nak_of<Row>>::type::value
                    && !invocable_with_t<Handler, std::error_code,
                                         reply_of<Row>>::type::value>
{
};

// The handler of a call, called with what the row says: the NAK too when the
// handler takes it.
template <typename Row, typename Handler>
void
deliver (Handler &&handler, std::error_code const &error, reply_of<Row> value,
         nak_of<Row> nak, std::false_type)
{
  static_cast<void> (nak);
  std::forward<Handler> (handler) (error, std::move (value));
}

template <typename Row, typename Handler>
void
deliver (Handler &&handler, std::error_code const &error, reply_of<Row> value,
         nak_of<Row> nak, std::true_type)
{
  std::forward<Handler> (handler) (error, std::move (value), std::move (nak));
}

// An answer that never saw the device (a refused call, a client that was
// moved from): the handler with a default value, to be posted: it is called
// on its executor and never inside the call.
template <typename Row, typename Handler>
auto
appended_default (Handler &&handler, std::error_code const &error,
                  std::false_type)
    -> decltype (asio::append (std::forward<Handler> (handler), error,
                               reply_of<Row> ()))
{
  return asio::append (std::forward<Handler> (handler), error,
                       reply_of<Row> ());
}

template <typename Row, typename Handler>
auto
appended_default (Handler &&handler, std::error_code const &error,
                  std::true_type)
    -> decltype (asio::append (std::forward<Handler> (handler), error,
                               reply_of<Row> (), nak_of<Row> ()))
{
  return asio::append (std::forward<Handler> (handler), error,
                       reply_of<Row> (), nak_of<Row> ());
}

/**
 * @brief The handler of an exchange of a call: reads the frame into the value
 * of the row and calls the handler of the user, whose every association it
 * forwards. It holds nothing of the dialogue.
 */
template <typename L, typename Row, typename Handler> struct call_handler_t
{
  Handler handler;
  std::shared_ptr<client_state_t> state;

  void
  operator() (std::error_code error, reply_frame_t frame)
  {
    using value_type = reply_of<Row>;
    using nak_type = nak_of<Row>;
    using decoder = reply_decoder_t<L, Row>;
    using three = typename takes_nak_t<Handler, Row>::type;
    if (error && frame.empty ())
      {
        deliver<Row> (std::move (handler), error, value_type (), nak_type (),
                      three ());
        return;
      }
    std::shared_ptr<client_snapshot_t const> const snapshot
        = state->snapshot ();
    client_field::decode_context_t const context
        = snapshot->session.decode_context ();
    client_layout::bytes_view_t const bytes (frame.data (), frame.size ());
    if (error == client_error::protocol_errc::nak)
      {
        // The frame of the NAK that ended the exchange.
        deliver<Row> (std::move (handler), error, value_type (),
                      nak_decoder_t<L, Row>::decode (bytes, &context),
                      three ());
        return;
      }
    client_layout::decode_result_t<value_type> decoded
        = decoder::decode (bytes, &context);
    if (decoded)
      deliver<Row> (std::move (handler), error, std::move (*decoded),
                    nak_type (), three ());
    else
      deliver<Row> (std::move (handler), error ? error : decoded.error (),
                    value_type (), nak_type (), three ());
  }
};

/// @brief What a synchronous call waits on.
template <typename Value, typename Nak> struct call_wait_t
{
  std::mutex mutex;
  std::condition_variable done_signal;
  bool done = false;
  std::error_code error;
  Value value;
  Nak nak;
  // Emitted on the strand only, and only after the initiation returned.
  asio::cancellation_signal signal;

  call_wait_t () : value (), nak () {}
};

// The handler of a synchronous call of a row without a NAK takes the error and
// the value, that of a row with one takes the NAK too.
template <typename Value, typename Nak, bool HasNak> struct call_wait_handler_t
{
  std::shared_ptr<call_wait_t<Value, Nak>> wait;

  void
  operator() (std::error_code error, Value value)
  {
    std::lock_guard<std::mutex> const lock (wait->mutex);
    wait->error = error;
    wait->value = std::move (value);
    wait->done = true;
    wait->done_signal.notify_all ();
  }
};

template <typename Value, typename Nak>
struct call_wait_handler_t<Value, Nak, true>
{
  std::shared_ptr<call_wait_t<Value, Nak>> wait;

  void
  operator() (std::error_code error, Value value, Nak nak)
  {
    std::lock_guard<std::mutex> const lock (wait->mutex);
    wait->error = error;
    wait->value = std::move (value);
    wait->nak = std::move (nak);
    wait->done = true;
    wait->done_signal.notify_all ();
  }
};

template <typename Value, typename Nak> struct call_cancel_step_t
{
  std::shared_ptr<call_wait_t<Value, Nak>> wait;

  void
  operator() ()
  {
    wait->signal.emit (asio::cancellation_type::terminal);
  }
};

// Whether the `io_context` under `executor` stopped: nothing will complete.
inline bool
executor_stopped (executor_type const &executor) LUMEX_NOEXCEPT
{
  using context_executor = asio::io_context::executor_type;
  if (context_executor const *const context
      = executor.target<context_executor> ())
    return context->context ().stopped ();
  if (asio::strand<context_executor> const *const strand
      = executor.target<asio::strand<context_executor>> ())
    return strand->get_inner_executor ().context ().stopped ();
  return false;
}

// Whether the calling thread is one the reply would need.
inline bool
would_deadlock (dialogue_engine const &engine) LUMEX_NOEXCEPT
{
  return client_tdetail::runs_on (engine.get_executor ())
         || engine.get_strand ().running_in_this_thread ();
}

/// @brief How a wait for a call ended: the error (none for a completed call)
/// and the NAK the call ended with, a default value unless the error is the
/// NAK. The NAK is copied out of the wait while its mutex is held: a late
/// handler of a call that a deadline ended may still write the wait.
template <typename Nak> struct call_end_t
{
  std::error_code error;
  Nak nak;

  call_end_t () : error (), nak () {}
};

/**
 * @brief Waits for the call of `wait`: the error (or none, with the value in
 * `wait`) and the NAK. A deadline ends the wait with `timeout` and cancels
 * the exchange; a stopped `io_context` ends it with `cancelled`; both leave
 * the NAK a default value and read nothing the handler writes.
 */
template <typename Value, typename Nak>
call_end_t<Nak>
wait_for_call (dialogue_engine const &engine,
               std::shared_ptr<call_wait_t<Value, Nak>> const &wait,
               deadline_t const *deadline)
{
  call_end_t<Nak> end;
  using clock_type = std::chrono::steady_clock;
  // How often the wait looks whether the context stopped.
  std::chrono::milliseconds const poll (50);
  clock_type::time_point const started = clock_type::now ();
  executor_type const executor = engine.get_executor ();
  std::unique_lock<std::mutex> lock (wait->mutex);
  for (;;)
    {
      std::chrono::milliseconds step = poll;
      if (deadline != nullptr)
        {
          // In the unit of the deadline: it converted to that of the clock
          // overflows (undefined) for a deadline of more than 292 years.
          std::chrono::milliseconds const spent
              = std::chrono::duration_cast<std::chrono::milliseconds> (
                  clock_type::now () - started);
          if (spent >= *deadline && !wait->done)
            {
              lock.unlock ();
              call_cancel_step_t<Value, Nak> cancel = { wait };
              asio::post (engine.get_strand (), std::move (cancel));
              end.error = client_error::make_error_code (
                  client_error::protocol_errc::timeout);
              return end;
            }
          if (spent < *deadline && *deadline - spent < step)
            step = *deadline - spent;
        }
      if (wait->done_signal.wait_for (lock, step,
                                      [&wait] { return wait->done; }))
        {
          // The lock is held: the handler is done and writes no more.
          end.error = wait->error;
          if (end.error == client_error::protocol_errc::nak)
            end.nak = std::move (wait->nak);
          return end;
        }
      if (executor_stopped (executor))
        {
          end.error = make_error_code (error::transport_errc::cancelled);
          return end;
        }
    }
}

template <typename ReplyRow> struct reply_row_of_t
{
  static client_index::row_t const *
  get (client_index::protocol_index_t const &where)
  {
    return where.find_name (ReplyRow::identifier ());
  }
};

template <> struct reply_row_of_t<void>
{
  static client_index::row_t const *
  get (client_index::protocol_index_t const &)
  {
    return nullptr;
  }
};

/// @brief Fills `request` with the message of a call and what the engine
/// needs.
template <typename L, typename Row>
std::error_code
fill_request (exchange_t &request,
              typename client_layout::request_of<Row>::type const &record,
              client_index::row_t const &row,
              client_index::protocol_index_t const &where,
              client_index::session_context_t const &session)
{
  using traits = dialogue::row_traits_t<L, Row>;
  client_field::decode_context_t const context = session.decode_context ();
  client_layout::encode_result_t const encoded
      = client_layout::encode_message_record<L, Row> (request.message, record,
                                                      &context);
  if (!encoded)
    return encoded.error ();
  request.row = &row;
  request.how = traits::how ();
  request.matcher = traits::matcher ();
  request.reader = dialogue::reply_reader_of<L, Row> ();
  request.row_policy = true;
  request.reply_row = reply_row_of_t<typename traits::reply_row>::get (where);
  return std::error_code ();
}

/**
 * @brief The initiating function of a call of `Row` of layer `L` on a client
 * of `Owner`; `Gate`: through `as<L> ()`, which needs the identified layer to
 * be `L`. It reports the strand, as the transports do.
 */
template <typename Owner, typename L, typename Row, bool Gate>
struct initiate_call_t
{
  using executor_type = transport::executor_type;
  using record_result = client_layout::decode_result_t<
      typename client_layout::request_of<Row>::type>;
  using layers
      = client_layers_t<typename dialogue::protocol_traits_t<Owner>::layers>;

  explicit initiate_call_t (executor_type const &executor)
      : executor_ (executor)
  {
  }

  executor_type
  get_executor () const LUMEX_NOEXCEPT
  {
    return executor_;
  }

  static std::error_code
  make (exchange_t &request, record_result const &record,
        client_snapshot_t const &snapshot)
  {
    if (!record)
      return record.error ();
    client_index::index_result_t const &indexed
        = client_index::protocol_index<L> ();
    if (!indexed)
      return indexed.error ().code;
    if (Gate && snapshot.layer < 0 && snapshot.why)
      return snapshot.why;
    if ((Gate
         && (snapshot.layer < 0 || !layers::template is_a<L> (snapshot.layer)))
        || (snapshot.layer >= 0
            && !layers::template has_row<Row> (snapshot.layer)))
      return client_error::make_error_code (
          client_error::protocol_errc::not_supported);
    client_index::row_t const *const row
        = (*indexed).find_name (Row::identifier ());
    if (row == nullptr || !snapshot.session.available (*row->entry))
      return client_error::make_error_code (
          client_error::protocol_errc::not_supported);
    return fill_request<L, Row> (request, *record, *row, *indexed,
                                 snapshot.session);
  }

  template <typename Handler>
  void
  operator() (Handler &&handler, std::weak_ptr<dialogue_engine> engine,
              std::shared_ptr<client_state_t> state,
              record_result record) const
  {
    using three =
        typename takes_nak_t<typename std::decay<Handler>::type, Row>::type;
    std::shared_ptr<dialogue_engine> const live = engine.lock ();
    if (!live)
      {
        // No state either: the client was moved from.
        asio::post (
            asio::system_executor (),
            appended_default<Row> (
                std::forward<Handler> (handler),
                make_error_code (state ? error::transport_errc::closed
                                       : error::transport_errc::cancelled),
                three ()));
        return;
      }
    std::shared_ptr<client_snapshot_t const> const snapshot
        = state->snapshot ();
    exchange_t request;
    std::error_code const refused = make (request, record, *snapshot);
    if (refused)
      {
        asio::post (live->get_strand (),
                    appended_default<Row> (std::forward<Handler> (handler),
                                           refused, three ()));
        return;
      }
    call_handler_t<L, Row, typename std::decay<Handler>::type> wrapped
        = { std::forward<Handler> (handler), std::move (state) };
    live->async_exchange (std::move (request), std::move (wrapped));
  }

private:
  executor_type executor_;
};

/// @brief The shape of the arguments of a generated method.
template <typename... Args> struct first_is_confirm_t : std::false_type
{
};

template <typename First, typename... Rest>
struct first_is_confirm_t<First, Rest...>
    : std::is_same<typename std::decay<First>::type, confirm_t>
{
};

template <typename... Args> struct last_of_t
{
  using type = void;
};

template <typename Only> struct last_of_t<Only>
{
  using type = Only;
};

template <typename First, typename Second, typename... Rest>
struct last_of_t<First, Second, Rest...> : last_of_t<Second, Rest...>
{
};

// What may stand last as a token: not a value of a field by mistake.
template <typename T>
struct may_be_token_t
    : std::integral_constant<
          bool, !std::is_void<T>::value && !std::is_arithmetic<T>::value
                    && !std::is_enum<T>::value
                    && (!std::is_pointer<T>::value
                        || std::is_function<
                            typename std::remove_pointer<T>::type>::value)>
{
};

/// @brief What a method does with its arguments.
enum class call_form : int
{
  /// Sync, with the row's timeout.
  sync,
  /// Sync, with a deadline.
  deadline,
  /// Async, with a token.
  token,
  /// A mistake (a `static_assert` of `client_call_t` names it).
  wrong
};

template <typename Row, typename... Args> struct call_shape_t
{
  using last_type =
      typename std::decay<typename last_of_t<Args...>::type>::type;
  using confirmed = first_is_confirm_t<Args...>;
  using dangerous = dialogue::detail::row_dangerous_t<Row>;
  using confirm_right
      = std::integral_constant<bool, confirmed::value == dangerous::value>;
  using offset = std::integral_constant<std::size_t, confirmed::value ? 1 : 0>;
  using given
      = std::integral_constant<std::size_t, sizeof...(Args) - offset::value>;
  using fields = client_field::record_size<
      typename client_layout::request_of<Row>::type>;
  using timed = std::integral_constant<
      bool, given::value == fields::value + 1
                && std::is_convertible<last_type, deadline_t>::value>;
  using tokened
      = std::integral_constant<bool, given::value == fields::value + 1
                                         && !timed::value
                                         && may_be_token_t<last_type>::value>;
  using count_right
      = std::integral_constant<bool, given::value == fields::value
                                         || timed::value || tokened::value>;
  static LUMEX_CONSTEXPR call_form const form
      = !confirm_right::value || !count_right::value ? call_form::wrong
        : timed::value                               ? call_form::deadline
        : tokened::value                             ? call_form::token
                                                     : call_form::sync;
};

// The completion signature of a call of `Row` by `Token`: the NAK is a third
// argument only for a handler that takes it (a row with a NAK, a handler
// callable with the error, the value and the NAK and not without the NAK).
template <typename Row, typename Token> struct call_signature_t
{
  using type = typename std::conditional<
      takes_nak_t<typename std::decay<Token>::type, Row>::value,
      void (std::error_code, reply_of<Row>, nak_of<Row>),
      void (std::error_code, reply_of<Row>)>::type;
};

/// @brief What a method returns.
template <typename Owner, typename L, typename Row, bool Gate, call_form Form,
          typename... Args>
struct call_return_t
{
  using type = call_result_t<Row>;
};

template <typename Owner, typename L, typename Row, bool Gate,
          typename... Args>
struct call_return_t<Owner, L, Row, Gate, call_form::token, Args...>
{
  using token_type = typename last_of_t<Args...>::type;
  using initiation = initiate_call_t<Owner, L, Row, Gate>;
  using type = decltype (asio::async_initiate<
                         token_type,
                         typename call_signature_t<Row, token_type>::type> (
      std::declval<initiation> (), std::declval<token_type &> (),
      std::declval<std::weak_ptr<dialogue_engine>> (),
      std::declval<std::shared_ptr<client_state_t>> (),
      std::declval<typename initiation::record_result> ()));
};

template <typename Owner, typename L, typename Row, bool Gate,
          typename... Args>
using call_return_of =
    typename call_return_t<Owner, L, Row, Gate,
                           call_shape_t<Row, Args...>::form, Args...>::type;

/// @brief A generated method of `Row` of layer `L` on a client of `Owner`.
template <typename Owner, typename L, typename Row, bool Gate>
struct client_call_t
{
  using value_type = reply_of<Row>;
  using nak_type = nak_of<Row>;
  using error_type = call_error_t<Row>;
  using has_nak = typename nak_slot_t<Row>::has_nak;
  using initiation = initiate_call_t<Owner, L, Row, Gate>;
  using record_result = typename initiation::record_result;
  using result_type = call_result_t<Row>;
  using wait_type = call_wait_t<value_type, nak_type>;

  static result_type
  failed (std::error_code const &error)
  {
    return ::lumex::core::expected::error::unexpected<error_type> (
        error_type (error));
  }

  // The error of a call that waited: the NAK the device sent goes with the
  // error `nak` (the wait handed it over by value).
  static result_type
  failed_after (call_end_t<nak_type> &end, std::false_type)
  {
    return failed (end.error);
  }

  static result_type
  failed_after (call_end_t<nak_type> &end, std::true_type)
  {
    if (end.error != client_error::protocol_errc::nak)
      return failed (end.error);
    return ::lumex::core::expected::error::unexpected<error_type> (
        error_type (end.error, std::move (end.nak)));
  }

  template <std::size_t Offset, typename Tuple, std::size_t... I>
  static record_result
  make_record (Tuple &arguments,
               ::lumex::core::utility::sequence::index_sequence<I...>)
  {
    return client_layout::make_request<Row> (
        std::get<Offset + I> (arguments)...);
  }

  template <typename Handler>
  static void
  start (client_core_t const &core, record_result record, Handler &&handler)
  {
    asio::async_initiate<Handler,
                         typename call_signature_t<Row, Handler>::type> (
        initiation (core.executor ()), handler,
        std::weak_ptr<dialogue_engine> (core.engine),
        std::shared_ptr<client_state_t> (core.state), std::move (record));
  }

  static result_type
  run_sync (client_core_t const &core, record_result record,
            deadline_t const *deadline)
  {
    std::shared_ptr<dialogue_engine> const live = core.engine.lock ();
    if (!live)
      return failed (make_error_code (core.state
                                          ? error::transport_errc::closed
                                          : error::transport_errc::cancelled));
    if (would_deadlock (*live))
      return failed (make_error_code (error::transport_errc::would_deadlock));
    std::shared_ptr<wait_type> const wait = std::make_shared<wait_type> ();
    call_wait_handler_t<value_type, nak_type, has_nak::value> handler
        = { wait };
    start (core, std::move (record),
           asio::bind_cancellation_slot (wait->signal.slot (),
                                         std::move (handler)));
    call_end_t<nak_type> ended = wait_for_call (*live, wait, deadline);
    if (ended.error)
      return failed_after (ended, has_nak ());
    // The handler is done: nobody writes the value any more.
    return result_type (std::move (wait->value));
  }

  template <typename Shape, typename Tuple>
  static record_result
  record_of (Tuple &arguments)
  {
    return make_record<Shape::offset::value> (
        arguments, ::lumex::core::utility::sequence::make_index_sequence<
                       Shape::fields::value> ());
  }

  template <typename Shape, typename Tuple>
  static result_type
  dispatch (client_core_t const &core, Tuple &arguments,
            std::integral_constant<call_form, call_form::sync>)
  {
    return run_sync (core, record_of<Shape> (arguments), nullptr);
  }

  template <typename Shape, typename Tuple>
  static result_type
  dispatch (client_core_t const &core, Tuple &arguments,
            std::integral_constant<call_form, call_form::deadline>)
  {
    deadline_t const deadline
        = std::get<std::tuple_size<Tuple>::value - 1> (arguments);
    return run_sync (core, record_of<Shape> (arguments), &deadline);
  }

  template <typename Shape, typename Tuple>
  static result_type
  dispatch (client_core_t const &, Tuple &,
            std::integral_constant<call_form, call_form::wrong>)
  {
    return failed (client_error::make_error_code (
        client_error::protocol_errc::not_supported));
  }

  template <typename Shape, typename Token, typename Tuple>
  static auto
  dispatch_token (client_core_t const &core, Tuple &arguments, Token &&token)
      -> decltype (asio::async_initiate<
                   Token, typename call_signature_t<Row, Token>::type> (
          std::declval<initiation> (), token,
          std::declval<std::weak_ptr<dialogue_engine>> (),
          std::declval<std::shared_ptr<client_state_t>> (),
          std::declval<record_result> ()))
  {
    return asio::async_initiate<Token,
                                typename call_signature_t<Row, Token>::type> (
        initiation (core.executor ()), token,
        std::weak_ptr<dialogue_engine> (core.engine),
        std::shared_ptr<client_state_t> (core.state),
        record_of<Shape> (arguments));
  }

  template <typename... Args>
  static typename std::enable_if<
      call_shape_t<Row, Args...>::form != call_form::token, result_type>::type
  invoke (client_core_t const &core, Args &&...args)
  {
    check<Args...> ();
    using shape = call_shape_t<Row, Args...>;
    std::tuple<Args &&...> arguments (std::forward<Args> (args)...);
    return dispatch<shape> (core, arguments,
                            std::integral_constant<call_form, shape::form> ());
  }

  template <typename... Args>
  static typename std::enable_if<
      call_shape_t<Row, Args...>::form == call_form::token,
      call_return_of<Owner, L, Row, Gate, Args...>>::type
  invoke (client_core_t const &core, Args &&...args)
  {
    check<Args...> ();
    using shape = call_shape_t<Row, Args...>;
    using token_type = typename last_of_t<Args...>::type;
    std::tuple<Args &&...> arguments (std::forward<Args> (args)...);
    return dispatch_token<shape, token_type> (
        core, arguments,
        std::forward<token_type> (std::get<sizeof...(Args) - 1> (arguments)));
  }

  template <typename... Args>
  static void
  check ()
  {
    using shape = call_shape_t<Row, Args...>;
    static_assert (
        client_dsl::list_contains<typename client_dsl::commands_of<L>::type,
                                  Row>::value,
        "LUMEX_PROTOCOL: client: the row is no row of the layer of "
        "the client: a row of another layer goes through "
        "client.template as<Layer> ()");
    static_assert (!std::is_void<value_type>::value,
                   "LUMEX_PROTOCOL: client: the reply of the row is a reply "
                   "kind of another layer: the client cannot return it");
    static_assert (shape::confirmed::value || !shape::dangerous::value,
                   "LUMEX_PROTOCOL: client: a dangerous row needs confirm as "
                   "its first argument");
    static_assert (!shape::confirmed::value || shape::dangerous::value,
                   "LUMEX_PROTOCOL: client: confirm on a row that is not "
                   "dangerous");
    static_assert (shape::count_right::value,
                   "LUMEX_PROTOCOL: client: give one argument per request "
                   "field of the row, then at most a deadline_t or a "
                   "completion token");
  }
};

/// @brief The handler `on<Row>` gives the dialogue.
template <typename L, typename Row, typename Handler> struct event_handler_t
{
  Handler handler;
  std::shared_ptr<client_state_t> state;
  // Whether a frame that did not decode was said so: once per subscriber (the
  // copies of the handler share it). The row of a layer found may have the
  // identifier of the row subscribed and not its layout, and then every frame
  // of it would do.
  std::shared_ptr<std::atomic<bool>> warned;

  void
  operator() (reply_frame_t const &frame)
  {
    std::shared_ptr<client_snapshot_t const> const snapshot
        = state->snapshot ();
    client_field::decode_context_t const context
        = snapshot->session.decode_context ();
    client_layout::decode_result_t<
        typename client_layout::reply_message_of<Row>::type> const decoded
        = client_layout::decode_reply_message<L, Row> (
            client_layout::bytes_view_t (frame.data (), frame.size ()),
            &context);
    if (decoded)
      handler (*decoded);
    else if (!warned->exchange (true))
      {
        LUMEX_TRANSPORT_LOG (
            warning, "transport.client", L::protocol_name (),
            std::string ("a frame of ") + Row::specification_name ()
                + " does not decode: " + decoded.error ().message (),
            log::log_bytes_t ());
      }
  }
};

// `on<Row>`, for the client and for a layer of it.
template <typename L, typename Row, typename Handler>
subscription_t
subscribe_row (client_core_t const &core, Handler &&handler)
{
  static_assert (
      client_dsl::list_contains<typename client_dsl::commands_of<L>::type,
                                Row>::value,
      "LUMEX_PROTOCOL: client: on<Row>: the row is no row of the "
      "layer of the client");
  static_assert (dialogue::detail::reply_form_t<Row>::value != 2,
                 "LUMEX_PROTOCOL: client: on<Row>: a row whose reply is a "
                 "reply kind is no event: subscribe the row of its message");
  static_assert (
      std::is_void<typename dialogue::row_traits_t<L, Row>::reply_row>::value,
      "LUMEX_PROTOCOL: client: on<Row>: a row with reply_row<R> sends no "
      "message of its own: subscribe R");
  std::shared_ptr<dialogue_engine> const live = core.engine.lock ();
  if (!live)
    return subscription_t ();
  client_index::index_result_t const &indexed
      = client_index::protocol_index<L> ();
  if (!indexed)
    return subscription_t ();
  event_handler_t<L, Row, typename std::decay<Handler>::type> made
      = { std::forward<Handler> (handler), core.state,
          std::make_shared<std::atomic<bool>> (false) };
  return live->subscribe ((*indexed).find_name (Row::identifier ()),
                          frame_handler_t (std::move (made)));
}

// How the reply of the row of identify_with reads: its Reader, else the hook
// identity_of_t<Owner>.
template <typename Owner,
          typename Reader =
              typename dialogue::protocol_traits_t<Owner>::identity_reader>
struct identity_reader_of_t
{
  using type = Reader;
};

template <typename Owner> struct identity_reader_of_t<Owner, void>
{
  using type = identity_of_t<Owner>;
};

/// @brief Whether `Reader::read (reply, identity_t &)` can be called with the
/// reply of the row and gives something an `std::error_code` is made from.
template <typename Reader, typename Reply, typename = void>
struct reader_callable_t : std::false_type
{
};

template <typename Reader, typename Reply>
struct reader_callable_t<
    Reader, Reply,
    typename dialogue::detail::voider_t<decltype (Reader::read (
        std::declval<Reply const &> (), std::declval<identity_t &> ()))>::type>
    : std::is_convertible<decltype (Reader::read (
                              std::declval<Reply const &> (),
                              std::declval<identity_t &> ())),
                          std::error_code>
{
};

// Calls the reader (a static_assert of identify_check_t says so when it
// cannot be called, and the call is left out so that nothing else is
// reported), or says "not supported" for one that cannot be called.
template <typename Owner, typename Reply>
std::error_code
read_identity (Reply const &reply, identity_t &identity, std::true_type)
{
  return identity_reader_of_t<Owner>::type::read (reply, identity);
}

template <typename Owner, typename Reply>
std::error_code
read_identity (Reply const &, identity_t &, std::false_type)
{
  return client_error::make_error_code (
      client_error::protocol_errc::not_supported);
}

// What the reply of the row of `identify_with` teaches, on the strand of the
// dialogue: the session and the layer; nothing changes on an error.
template <typename Owner>
std::error_code
apply_identity (std::weak_ptr<dialogue_engine> const &engine,
                client_state_t &state, reply_frame_t const &frame,
                identity_t &identity)
{
  using traits = dialogue::protocol_traits_t<Owner>;
  using row_type = typename traits::identify_row;
  using layers = client_layers_t<typename traits::layers>;
  using named_set = std::integral_constant<
      bool, !std::is_void<typename dialogue::detail::protocol_option_t<
                Owner, dialogue::detail::layer_set_kind_t>::type>::value>;
  std::shared_ptr<client_snapshot_t const> const snapshot = state.snapshot ();
  client_field::decode_context_t const context
      = snapshot->session.decode_context ();
  client_layout::decode_result_t<reply_of<row_type>> const decoded
      = reply_decoder_t<Owner, row_type>::decode (
          client_layout::bytes_view_t (frame.data (), frame.size ()),
          &context);
  if (!decoded)
    return decoded.error ();
  std::error_code const read = read_identity<Owner> (
      *decoded, identity,
      std::integral_constant<
          bool, reader_callable_t<typename identity_reader_of_t<Owner>::type,
                                  reply_of<row_type>>::value> ());
  if (read)
    return std::error_code (read);
  int at = -1;
  if (named_set::value)
    {
      for (int i = 0; i < layers::count () && at < 0; ++i)
        if (identity.layer == layers::get ()[i].name)
          at = i;
      if (at < 0)
        return client_error::make_error_code (
            client_error::protocol_errc::not_supported);
    }
  else
    {
      at = 0;
      identity.layer = Owner::protocol_name ();
    }
  client_layer_entry_t const &entry = layers::get ()[at];
  if (!*entry.index)
    return entry.index->error ().code;
  std::shared_ptr<dialogue_engine> const live = engine.lock ();
  if (!live)
    return make_error_code (error::transport_errc::cancelled);
  // Made from the session now in the state: a set_session in between is not
  // lost, and its layer is not put back.
  std::shared_ptr<client_snapshot_t const> const published = state.update (
      [&identity, at] (client_snapshot_t &now)
        {
          now.session.set_model (identity.model);
          now.session.set_firmware (identity.firmware);
          now.session.set_layer (identity.layer);
          for (std::size_t i = 0; i < identity.values.size (); ++i)
            now.session.set (identity.values[i].first,
                             identity.values[i].second);
          now.layer = at;
          now.why = std::error_code ();
          now.said = identity;
        });
  // A set_session after the publication has its own step behind this one on
  // the strand, and that step copies the state as it is then.
  live->session () = published->session;
  live->select_layer (**entry.index, entry.features);
  // After the layer: a device that was not checked is, from here on.
  live->device_checked ();
  return std::error_code ();
}

/// @brief The end of the exchange of `identify ()`, on the strand of the
/// dialogue; the handler of the user then runs on its own executor.
template <typename Owner, typename Handler> struct identify_step_t
{
  Handler handler;
  std::weak_ptr<dialogue_engine> engine;
  std::shared_ptr<client_state_t> state;
  dialogue_engine::strand_type strand;

  void
  operator() (std::error_code error, reply_frame_t frame)
  {
    identity_t identity;
    if (!error)
      error = apply_identity<Owner> (engine, *state, frame, identity);
    asio::post (strand, asio::append (std::move (handler), error,
                                      std::move (identity)));
  }
};

/// @brief The request of an identification.
template <typename Owner>
std::error_code
identify_request (exchange_t &request, client_state_t const &state)
{
  using row_type = typename dialogue::protocol_traits_t<Owner>::identify_row;
  client_index::index_result_t const &indexed
      = client_index::protocol_index<Owner> ();
  if (!indexed)
    return indexed.error ().code;
  // Whatever the identified layer says: this row finds it out again.
  std::shared_ptr<client_snapshot_t const> const snapshot = state.snapshot ();
  request.before_check = true;
  return fill_request<Owner, row_type> (
      request, typename client_layout::request_of<row_type>::type (),
      *(*indexed).find_name (row_type::identifier ()), *indexed,
      snapshot->session);
}

/// @brief The initiating function of `identify ()`.
template <typename Owner> struct initiate_identify_t
{
  using executor_type = transport::executor_type;
  using row_type = typename dialogue::protocol_traits_t<Owner>::identify_row;

  explicit initiate_identify_t (executor_type const &executor)
      : executor_ (executor)
  {
  }

  executor_type
  get_executor () const LUMEX_NOEXCEPT
  {
    return executor_;
  }

  template <typename Handler>
  void
  operator() (Handler &&handler, std::weak_ptr<dialogue_engine> engine,
              std::shared_ptr<client_state_t> state) const
  {
    std::shared_ptr<dialogue_engine> const live = engine.lock ();
    if (!live)
      {
        // No state either: the client was moved from.
        client_tdetail::complete_detached (
            std::forward<Handler> (handler),
            state ? make_error_code (error::transport_errc::closed)
                  : client_error::make_error_code (
                        client_error::protocol_errc::not_supported),
            identity_t ());
        return;
      }
    exchange_t request;
    std::error_code const refused = identify_request<Owner> (request, *state);
    if (refused)
      {
        asio::post (live->get_strand (),
                    asio::append (std::forward<Handler> (handler), refused,
                                  identity_t ()));
        return;
      }
    // The slot of the user's handler still ends the exchange; the step has no
    // executor of its own, so it runs on the strand, as what it changes asks.
    auto const slot = asio::get_associated_cancellation_slot (handler);
    identify_step_t<Owner, typename std::decay<Handler>::type> step
        = { std::forward<Handler> (handler), std::move (engine),
            std::move (state), live->get_strand () };
    live->async_exchange (std::move (request), asio::bind_cancellation_slot (
                                                   slot, std::move (step)));
  }

private:
  executor_type executor_;
};

/// @brief `set_session` on the strand: the dialogue takes the session the
/// state holds when the step runs, not the one of the call that posted it.
/// Steps run in the order they were posted and each reads the latest, so
/// whichever call published last, the dialogue ends with its session.
struct set_session_step_t
{
  std::weak_ptr<dialogue_engine> engine;
  std::shared_ptr<client_state_t> state;

  void
  operator() ()
  {
    std::shared_ptr<dialogue_engine> const live = engine.lock ();
    if (live)
      live->session () = state->snapshot ()->session;
  }
};

/// @brief The initiating function of a call of a client that was moved from:
/// it completes on the system executor with `cancelled`.
struct initiate_moved_from_t
{
  using executor_type = transport::executor_type;

  executor_type
  get_executor () const
  {
    return executor_type (asio::system_executor ());
  }

  template <typename Handler>
  void
  operator() (Handler &&handler) const
  {
    client_tdetail::complete_detached (
        std::forward<Handler> (handler),
        make_error_code (error::transport_errc::cancelled), std::size_t (0));
  }
};

/// @brief Whether nobody said how the identity of a table reads: no reader
/// in `identify_with<Row, Reader>` and no `identity_of_t<T>` of the layer or a
/// base of it.
template <typename T, typename = void> struct no_hook_t : std::false_type
{
};

template <typename T>
struct no_hook_t<T, typename dialogue::detail::voider_t<
                        typename identity_of_t<T>::lumex_no_identity>::type>
    : std::true_type
{
};

template <typename T>
struct no_reader_t
    : std::integral_constant<bool,
                             std::is_void<typename dialogue::protocol_traits_t<
                                 T>::identity_reader>::value
                                 && no_hook_t<T>::value>
{
};

/// @brief What the checks of `identify ()` need of a table.
template <typename Owner> struct identify_check_t
{
  using row_type = typename dialogue::protocol_traits_t<Owner>::identify_row;

  static_assert (!std::is_void<row_type>::value,
                 "LUMEX_PROTOCOL: client: identify (): the protocol names no "
                 "identify_with<Row>");
  static_assert (!no_reader_t<Owner>::value,
                 "LUMEX_PROTOCOL: client: identify (): name a Reader in "
                 "identify_with<Row, Reader> or specialize identity_of_t<P> "
                 "for the layer or a base of it: it says how the reply of "
                 "identify_with<Row> reads as an identity_t");

  template <typename Row, bool Fields> struct reader_ok_t : std::true_type
  {
    static_assert (
        no_reader_t<Owner>::value
            || reader_callable_t<typename identity_reader_of_t<Owner>::type,
                                 reply_of<Row>>::value,
        "LUMEX_PROTOCOL: client: identify (): the reader of the identity "
        "(identify_with<Row, Reader>: Reader::read, or "
        "identity_of_t<P>::read) "
        "takes the reply of the row and an identity_t & and returns an "
        "std::error_code");
  };

  template <typename Row> struct reader_ok_t<Row, false> : std::true_type
  {
  };

  template <typename Row, bool Fields> struct no_fields_t : std::true_type
  {
    static_assert (client_field::record_size<
                       typename client_layout::request_of<Row>::type>::value
                       == 0,
                   "LUMEX_PROTOCOL: client: identify (): the row of "
                   "identify_with<Row> has no request fields: identify () "
                   "takes no arguments");
  };

  template <typename Row> struct no_fields_t<Row, false> : std::true_type
  {
  };

  static LUMEX_CONSTEXPR bool const value
      = no_fields_t<row_type, !std::is_void<row_type>::value>::value
        && reader_ok_t<row_type, !std::is_void<row_type>::value>::value;
};

// Clang makes static constexpr members inline with the Microsoft ABI.
#if __cplusplus < 201703L                                                     \
    && !(defined(__clang__) && defined(_WIN32) && defined(_MSC_VER)           \
         && !defined(__MINGW32__))
template <typename Owner>
LUMEX_CONSTEXPR bool const identify_check_t<Owner>::value;
#endif

/// @brief Whether a client of `Owner` can identify its device by itself: the
/// table names the row and how it reads, and it takes no arguments.
template <typename Owner, typename Row>
struct can_identify_t
    : std::integral_constant<
          bool,
          !no_reader_t<Owner>::value
              && client_field::record_size<
                     typename client_layout::request_of<Row>::type>::value
                     == 0>
{
};

template <typename Owner> struct can_identify_t<Owner, void> : std::false_type
{
};

/// @brief What a lost connection takes: what identification learned of the
/// device, on the strand.
struct client_forget_t
{
  std::shared_ptr<client_state_t> state;

  void
  operator() () const
  {
    std::shared_ptr<client_snapshot_t const> const published = state->update (
        [] (client_snapshot_t &now)
          {
            if (now.layer >= 0)
              {
                now.has_previous = true;
                now.previous = now.said;
              }
            now.layer = -1;
            now.why = client_error::make_error_code (
                client_error::protocol_errc::link_lost);
            now.said = identity_t ();
            now.session.set_model (std::string ());
            now.session.set_firmware (0);
            now.session.set_layer (std::string ());
          });
    std::shared_ptr<dialogue_engine> const live = state->engine ();
    if (live)
      live->session () = published->session;
  }
};

/// @brief The end of the identification of a new connection, on the strand of
/// the dialogue.
template <typename Owner> struct client_check_end_t
{
  std::shared_ptr<client_state_t> state;
  reconnect_done_t done;

  void
  operator() (std::error_code error, reply_frame_t frame)
  {
    identity_t identity;
    if (!error)
      {
        error = apply_identity<Owner> (state->engine (), *state, frame,
                                       identity);
      }
    // A failure that may pass with the next connection stays a lost one.
    bool const goes_on
        = !error
          || error
                 == client_error::make_error_code (
                     client_error::protocol_errc::timeout)
          || error
                 == client_error::make_error_code (
                     client_error::protocol_errc::retries_exhausted)
          || error
                 == client_error::make_error_code (
                     client_error::protocol_errc::link_lost)
          || error::is_transport_error (error,
                                        error::transport_errc::cancelled);
    std::shared_ptr<client_snapshot_t const> const now = state->update (
        [&identity, goes_on] (client_snapshot_t &next)
          {
            next.said = identity;
            if (!goes_on)
              next.why = client_error::make_error_code (
                  client_error::protocol_errc::not_supported);
          });
    bool const same
        = !now->has_previous
          || (now->previous.model == identity.model
              && now->previous.firmware == identity.firmware
              && now->previous.serial_number == identity.serial_number
              && now->previous.layer == identity.layer);
    done (error, same);
  }
};

/// @brief The check of a new connection: the identification of the table.
template <typename Owner> struct client_check_t
{
  std::shared_ptr<client_state_t> state;

  void
  operator() (reconnect_done_t done) const
  {
    std::shared_ptr<dialogue_engine> const live = state->engine ();
    if (!live)
      {
        // The client is being made: its restoration starts again.
        done (make_error_code (error::transport_errc::cancelled), true);
        return;
      }
    exchange_t request;
    std::error_code const refused = identify_request<Owner> (request, *state);
    if (refused)
      {
        done (refused, true);
        return;
      }
    client_check_end_t<Owner> ended = { state, std::move (done) };
    live->async_exchange (std::move (request), std::move (ended));
  }
};

/// @brief Fills the steps of a reconnect of a client of `Owner`.
template <typename Owner,
          bool Can
          = can_identify_t<Owner, typename dialogue::protocol_traits_t<
                                      Owner>::identify_row>::value>
struct client_reconnect_steps_t
{
  static void
  fill (reconnect_steps_t &, std::shared_ptr<client_state_t> const &)
  {
  }
};

template <typename Owner> struct client_reconnect_steps_t<Owner, true>
{
  static void
  fill (reconnect_steps_t &steps, std::shared_ptr<client_state_t> const &state)
  {
    // The check of a new connection reads the identity like identify () does:
    // a reader that does not fit is said here, before any client is made.
    static_assert (identify_check_t<Owner>::value,
                   "LUMEX_PROTOCOL: client: the identification of the table "
                   "is checked");
    client_forget_t forget = { state };
    client_check_t<Owner> check = { state };
    steps.forget = forget;
    steps.check = check;
  }
};

/// @brief What `on_reconnect` gives the dialogue.
template <typename Handler> struct client_reconnect_handler_t
{
  Handler handler;
  std::shared_ptr<client_state_t> state;

  void
  operator() (std::error_code const &error)
  {
    std::shared_ptr<client_snapshot_t const> const now = state->snapshot ();
    handler (error, now->said);
  }
};

/// @brief Why a table cannot name a row so: the name would be ambiguous.
/// @details A client has its members in one base class
/// (`client_members_t`, `client_layer_members_t`) and the methods named by the
/// rows in another one, siblings. A row named like a member makes the name
/// found in both bases, so a call `client.close ()` is an ambiguous lookup
/// (an error, not a call of either), and no method of the row could be
/// called. Every name the members declare, of any kind (a function, an
/// overloaded one, a template, a type, a data member, private ones too), is
/// found by the lookup of the row's identifier in a class derived from them
/// and from a class that declares only that identifier: it is ambiguous there
/// (`lumex_name_free_in_t` of the row). The private members carry the prefix
/// `lumex_`, so the names a table is likely to use are free.
template <typename Row, typename Own> struct client_row_name_t
{
  static_assert (
      Row::template lumex_name_free_in_t<Own>::value,
      "LUMEX_PROTOCOL: client<P>: a row is named like a member of client<P> "
      "(the Row of this instance), so that a call of that name is ambiguous: "
      "give the row another identifier with X_AS (identifier, "
      "\"specification name\", ...); the specification name may stay");
  static LUMEX_CONSTEXPR bool const value = true;
};

template <typename Row, typename Own> struct layer_row_name_t
{
  static_assert (
      Row::template lumex_name_free_in_t<Own>::value,
      "LUMEX_PROTOCOL: client_layer<Owner, L>: a row is named like a member "
      "of client_layer<Owner, L> (the Row of this instance), so that a call "
      "of that name is ambiguous: give the row another identifier with X_AS "
      "(identifier, \"specification name\", ...); the specification name may "
      "stay");
  static LUMEX_CONSTEXPR bool const value = true;
};

#if __cplusplus < 201703L                                                     \
    && !(defined(__clang__) && defined(_WIN32) && defined(_MSC_VER)           \
         && !defined(__MINGW32__))
template <typename Row, typename Own>
LUMEX_CONSTEXPR bool const client_row_name_t<Row, Own>::value;
template <typename Row, typename Own>
LUMEX_CONSTEXPR bool const layer_row_name_t<Row, Own>::value;
#endif

template <template <typename, typename> class Check, typename Own,
          typename List>
struct rows_named_free_t;

template <template <typename, typename> class Check, typename Own,
          typename... Rows>
struct rows_named_free_t<Check, Own, client_dsl::type_list<Rows...>>
    : dialogue::detail::all_t<Check<Rows, Own>::value...>
{
};

/// @brief The names a class declares apart from its members: its own name.
struct client_class_names_t
{
  using client = void;
};

struct client_layer_class_names_t
{
  using client_layer = void;
};

/// @brief Every member of `client_layer<Owner, L>` apart from the methods of
/// the rows.
template <typename Owner, typename L> class client_layer_members_t
{
public:
  /// @brief What a generated method calls.
  template <typename Row, typename... Args>
  auto
  lumex_invoke (Args &&...args) -> call_return_of<Owner, L, Row, true, Args...>
  {
    return client_call_t<Owner, L, Row, true>::invoke (
        lumex_core_, std::forward<Args> (args)...);
  }

  /// @brief `client::on<Row>` for a row of this layer: an id of 0 until the
  /// layer in use has the row.
  template <typename Row, typename Handler>
  subscription_t
  on (Handler &&handler)
  {
    return subscribe_row<L, Row> (lumex_core_,
                                  std::forward<Handler> (handler));
  }

protected:
  explicit client_layer_members_t (client_core_t core)
      : lumex_core_ (std::move (core))
  {
  }

private:
  client_core_t lumex_core_;
};

/// @brief The names of a layer of a client that a row may not take.
template <typename Owner, typename L>
struct client_layer_names_t : client_layer_members_t<Owner, L>,
                              client_layer_class_names_t
{
};

} // namespace detail

/**
 * @brief The rows of layer `L` on a client of `Owner` (see the file
 * description): what `client.template as<L> ()` gives. A small value that may
 * be kept: after the client is gone its calls end with `closed`.
 */
template <typename Owner, typename L>
class client_layer : public detail::client_layer_members_t<Owner, L>,
                     public L::template lumex_methods<client_layer<Owner, L>>
{
  static_assert (
      detail::rows_named_free_t<
          detail::layer_row_name_t, detail::client_layer_names_t<Owner, L>,
          typename detail::client_dsl::commands_of<L>::type>::value,
      "LUMEX_PROTOCOL: client_layer<Owner, L>: no row is named like a member");

private:
  friend class detail::client_members_t<Owner>;

  explicit client_layer (detail::client_core_t core)
      : detail::client_layer_members_t<Owner, L> (std::move (core))
  {
  }
};

namespace detail
{
/// @brief Every member of `client<P>` apart from the methods of the rows.
template <typename P> class client_members_t
{
  static_assert (::lumex::core::protocol::dsl::is_protocol<P>::value,
                 "LUMEX_PROTOCOL: client<P>: P is a LUMEX_PROTOCOL_DEFINE or "
                 "LUMEX_PROTOCOL_EXTEND type");
  static_assert (dialogue::check_protocol_t<P>::value,
                 "LUMEX_PROTOCOL: client<P>: the protocol is valid for the "
                 "dialogue");

  using lumex_traits = dialogue::protocol_traits_t<P>;
  using lumex_identify_signature = void (std::error_code, identity_t);

public:
  /// @brief The executor type the initiating functions report.
  using executor_type = transport::executor_type;
  /// @brief The strand of the dialogue.
  using strand_type = dialogue_engine::strand_type;
  /// @brief The layer the client is typed by.
  using protocol_type = P;

  /**
   * @brief A client over `link` (not empty; moved in). Reading begins at once.
   * The default options are what the table says; start from
   * `client_options_for<P> ()` to change some (the name, the timers, ...).
   */
  client_members_t (frame_link link, client_options_t options)
      : lumex_state_ (std::make_shared<client_state_t> ()),
        lumex_link_ (link.impl ())
  {
    namespace index = ::lumex::core::protocol::index;
    static index::protocol_index_t const nothing;
    index::index_result_t const &indexed = index::protocol_index<P> ();
    if (options.dialogue.features == nullptr)
      options.dialogue.features = dialogue::features_of<P> ();
    if (link.reconnects ())
      detail::client_reconnect_steps_t<P>::fill (options.dialogue.reconnect,
                                                 lumex_state_);
    lumex_engine_ = std::make_shared<dialogue_engine> (
        std::move (link), indexed ? *indexed : nothing, options.dialogue);
    lumex_state_->set_engine (lumex_engine_);
  }

  /// @brief An empty client, as one that was moved from (see the file
  /// description).
  client_members_t () LUMEX_NOEXCEPT {}

  client_members_t (client_members_t const &) = delete;
  client_members_t &operator= (client_members_t const &) = delete;
  client_members_t (client_members_t &&) LUMEX_NOEXCEPT = default;
  client_members_t &operator= (client_members_t &&) LUMEX_NOEXCEPT = default;

  /// @brief Closes (asynchronously) and returns; the calls in flight end with
  /// `cancelled`.
  ~client_members_t () = default;

  /// @brief What a generated method calls: `client.ROW (args...)`.
  template <typename Row, typename... Args>
  auto
  lumex_invoke (Args &&...args)
      -> detail::call_return_of<P, P, Row, false, Args...>
  {
    return detail::client_call_t<P, P, Row, false>::invoke (
        lumex_core (), std::forward<Args> (args)...);
  }

  /**
   * @brief The rows of layer `L`: it answers `not_supported` until `identify
   * ()` found `L` or a layer derived from it. A layer that is neither that of
   * the client, nor one of `layer_set<...>`, nor a base of those does not
   * compile.
   */
  template <typename L>
  client_layer<P, L>
  as ()
  {
    static_assert (
        detail::layer_reachable_t<P, L, typename lumex_traits::layers>::value,
        "LUMEX_PROTOCOL: client: as<L> (): L is no layer of this client: "
        "neither its own layer, nor a layer of layer_set<...>, nor a base of "
        "one");
    return client_layer<P, L> (lumex_core ());
  }

  /**
   * @brief Calls `handler` (`void (M const &)`, `M` the value of the message
   * of the row) with every frame of `Row` that answers no call, on the strand;
   * with the rules of `dialogue_engine::subscribe`. A frame that does not
   * decode is logged and dropped.
   * @return The subscription for `unsubscribe`; an id of 0 when refused.
   */
  template <typename Row, typename Handler>
  subscription_t
  on (Handler &&handler)
  {
    return detail::subscribe_row<P, Row> (lumex_core (),
                                          std::forward<Handler> (handler));
  }

  /// @brief Ends a subscription (any thread); false when it was none.
  bool
  unsubscribe (subscription_t subscription)
  {
    return lumex_engine_ && lumex_engine_->unsubscribe (subscription);
  }

  /// @brief Calls `handler` with every frame whose key matches no row
  /// (`dialogue_engine::on_unknown`).
  template <typename Handler>
  void
  on_unknown (Handler &&handler)
  {
    if (lumex_engine_)
      lumex_engine_->on_unknown (
          frame_handler_t (std::forward<Handler> (handler)));
  }

  /**
   * @brief Sends the row of `identify_with`, fills the session and selects the
   * layer the device names; the token gets `void (std::error_code,
   * identity_t)`, the handler sees the new session and layer.
   * @details The errors are those of the exchange and the decoder, the error
   * of `identity_of_t<P>::read`, `not_supported` for a device that names no
   * layer of `layer_set<...>` (with what it said in the identity); on an error
   * the session and the layer stay. The row needs no request fields and has a
   * reply of the core, which the table and the client check at compile time.
   */
  template <typename Token>
  auto
  async_identify (Token &&token)
      -> decltype (asio::async_initiate<Token, lumex_identify_signature> (
          std::declval<detail::initiate_identify_t<P>> (), token,
          std::declval<std::weak_ptr<dialogue_engine>> (),
          std::declval<std::shared_ptr<detail::client_state_t>> ()))
  {
    static_assert (detail::identify_check_t<P>::value,
                   "LUMEX_PROTOCOL: client: identify (): checked");
    return asio::async_initiate<Token, lumex_identify_signature> (
        detail::initiate_identify_t<P> (lumex_core ().executor ()), token,
        std::weak_ptr<dialogue_engine> (lumex_engine_),
        std::shared_ptr<detail::client_state_t> (lumex_state_));
  }

  /// @brief `async_identify` as a synchronous call: the rules of a generated
  /// method without a deadline.
  identity_result_t
  identify ()
  {
    return lumex_identify_sync (nullptr);
  }

  /// @brief `async_identify` as a synchronous call with a deadline.
  identity_result_t
  identify (deadline_t deadline)
  {
    return lumex_identify_sync (&deadline);
  }

  /// @brief Sends the rows that turn on streams
  /// (`dialogue_engine::async_enable_streams`).
  template <typename Token>
  auto
  async_enable_streams (Token &&token)
      -> decltype (std::declval<dialogue_engine &> ().async_enable_streams (
          std::forward<Token> (token)))
  {
    if (!lumex_engine_)
      return asio::async_initiate<Token, sequence_signature_t> (
          detail::initiate_moved_from_t (), token);
    return lumex_engine_->async_enable_streams (std::forward<Token> (token));
  }

  /**
   * @brief Calls `handler` (`void (std::error_code const &, identity_t const
   * &)`) when the dialogue comes back from a lost connection, on the strand,
   * never inside a call of the client (see "Reconnect" in the file
   * description): an empty error means it accepts calls again, with the
   * identity found, another device's when the serial number, the model, the
   * firmware or the layer differ; an error says why not, with what the device
   * said. It has the rules of `on`: it may destroy the client, and a handler
   * that owns the client is a cycle until `close ()` or the end of the
   * `io_context`. It replaces the handler before; the one that goes dies
   * outside every lock. Any thread.
   */
  template <typename Handler>
  void
  on_reconnect (Handler &&handler)
  {
    if (!lumex_engine_)
      return;
    detail::client_reconnect_handler_t<typename std::decay<Handler>::type> made
        = { std::forward<Handler> (handler), lumex_state_ };
    lumex_engine_->on_reconnect (reconnect_handler_t (std::move (made)));
  }

  /// @brief Removes the handler of `on_reconnect` (any thread).
  void
  on_reconnect (std::nullptr_t)
  {
    if (lumex_engine_)
      lumex_engine_->on_reconnect (reconnect_handler_t ());
  }

  /// @brief The session as it is now: a copy (any thread); a default one for
  /// a client that was moved from.
  ::lumex::core::protocol::index::session_context_t
  session () const
  {
    if (!lumex_state_)
      return ::lumex::core::protocol::index::session_context_t ();
    return lumex_state_->snapshot ()->session;
  }

  /**
   * @brief What `identify ()` found on this connection (any thread): the
   * identity; `not_supported` before it found anything and for a device it
   * could not read; `link_lost` from the loss of the connection to the end of
   * the identification of the next one.
   */
  identity_result_t
  identity () const
  {
    using unexpected_error
        = ::lumex::core::expected::error::unexpected<std::error_code>;
    if (!lumex_state_)
      return unexpected_error (detail::client_error::make_error_code (
          detail::client_error::protocol_errc::not_supported));
    std::shared_ptr<detail::client_snapshot_t const> const now
        = lumex_state_->snapshot ();
    if (now->layer >= 0)
      return identity_result_t (now->said);
    return unexpected_error (
        now->why ? now->why
                 : detail::client_error::make_error_code (
                       detail::client_error::protocol_errc::not_supported));
  }

  /**
   * @brief Replaces the session (any thread), for what the application knows
   * of the device: requests started after the call use it. The layer stays
   * what `identify ()` said; `identify ()` keeps the values it does not name.
   */
  void
  set_session (::lumex::core::protocol::index::session_context_t session)
  {
    if (!lumex_engine_)
      return;
    lumex_state_->update (
        [&session] (detail::client_snapshot_t &now)
          {
            session.set_layer (now.session.layer ());
            now.session = std::move (session);
          });
    detail::set_session_step_t step = { lumex_engine_, lumex_state_ };
    asio::post (lumex_engine_->get_strand (), std::move (step));
  }

  /// @brief The counters of the dialogue (any thread).
  dialogue_statistics_t
  statistics () const LUMEX_NOEXCEPT
  {
    return lumex_engine_ ? lumex_engine_->statistics ()
                         : dialogue_statistics_t ();
  }

  /**
   * @brief The counters of the session under the client (a client made by
   * `connect<P>` with `reconnect` on); zeros without one, and for a client
   * that was moved from (any thread).
   */
  session::session_statistics_t
  session_statistics () const LUMEX_NOEXCEPT
  {
    std::shared_ptr<frame_link_impl> const link = lumex_link_.lock ();
    return link ? link->session_statistics ()
                : session::session_statistics_t ();
  }

  /// @brief Ends every call with `cancelled`; the link stays (any thread).
  void
  cancel () LUMEX_NOEXCEPT
  {
    if (lumex_engine_)
      lumex_engine_->cancel ();
  }

  /// @brief Ends every call with `cancelled` and closes the link, for good
  /// (any thread, idempotent).
  void
  close () LUMEX_NOEXCEPT
  {
    if (lumex_engine_)
      lumex_engine_->close ();
  }

  /// @brief The executor of the transport (the system executor for a client
  /// that was moved from).
  executor_type
  get_executor () const
  {
    return lumex_engine_ ? lumex_engine_->get_executor ()
                         : executor_type (asio::system_executor ());
  }

  /// @brief The strand of the dialogue (not for a client that was moved
  /// from).
  strand_type
  get_strand () const
  {
    LUMEX_CONTRACT_ASSERT (lumex_engine_ != nullptr);
    return lumex_engine_->get_strand ();
  }

  /**
   * @brief The dialogue under the client, for what it does not repeat: edges,
   * the link state, the keepalive generator, the last known state, scenarios.
   * Leave the session and the layer to the client. Not for a client that was
   * moved from.
   */
  dialogue_engine &
  engine () LUMEX_NOEXCEPT
  {
    LUMEX_CONTRACT_ASSERT (lumex_engine_ != nullptr);
    return *lumex_engine_;
  }

private:
  detail::client_core_t
  lumex_core () const
  {
    detail::client_core_t made;
    made.engine = lumex_engine_;
    made.state = lumex_state_;
    return made;
  }

  identity_result_t
  lumex_identify_sync (deadline_t const *deadline)
  {
    static_assert (detail::identify_check_t<P>::value,
                   "LUMEX_PROTOCOL: client: identify (): checked");
    using unexpected_error
        = ::lumex::core::expected::error::unexpected<std::error_code>;
    if (!lumex_engine_)
      return unexpected_error (detail::client_error::make_error_code (
          detail::client_error::protocol_errc::not_supported));
    if (detail::would_deadlock (*lumex_engine_))
      return unexpected_error (
          make_error_code (error::transport_errc::would_deadlock));
    using wait_type = detail::call_wait_t<identity_t, detail::no_nak_t>;
    std::shared_ptr<wait_type> const wait = std::make_shared<wait_type> ();
    detail::call_wait_handler_t<identity_t, detail::no_nak_t, false> handler
        = { wait };
    async_identify (asio::bind_cancellation_slot (wait->signal.slot (),
                                                  std::move (handler)));
    detail::call_end_t<detail::no_nak_t> const ended
        = detail::wait_for_call (*lumex_engine_, wait, deadline);
    if (ended.error)
      return unexpected_error (ended.error);
    return identity_result_t (std::move (wait->value));
  }

  std::shared_ptr<client_state_t> lumex_state_;
  std::shared_ptr<dialogue_engine> lumex_engine_;
  // The link under the dialogue, for the counters of its session (the
  // dialogue owns it).
  std::weak_ptr<frame_link_impl> lumex_link_;
};

/// @brief The names of a client that a row may not take.
template <typename P>
struct client_names_t : client_members_t<P>, client_class_names_t
{
};
} // namespace detail

/// @brief The client of a protocol layer (see the file description).
template <typename P>
class client : public detail::client_members_t<P>,
               public P::template lumex_methods<client<P>>
{
  static_assert (detail::rows_named_free_t<
                     detail::client_row_name_t, detail::client_names_t<P>,
                     typename detail::client_dsl::commands_of<P>::type>::value,
                 "LUMEX_PROTOCOL: client<P>: no row is named like a member");

public:
  /// @brief A client over `link` (not empty; moved in). Reading begins at
  /// once. The default options are what the table says; start from
  /// `client_options_for<P> ()` to change some (the name, the timers, ...).
  explicit client (frame_link link,
                   client_options_t options = client_options_for<P> ())
      : detail::client_members_t<P> (std::move (link), std::move (options))
  {
  }

  /// @brief An empty client: the state of a client that was moved from (see
  /// the file description).
  client () LUMEX_NOEXCEPT {}

  client (client const &) = delete;
  client &operator= (client const &) = delete;

  /// @brief Takes over the dialogue of `other`, which is empty from then on.
  client (client &&other) LUMEX_NOEXCEPT
      : detail::client_members_t<P> (
            std::move (static_cast<detail::client_members_t<P> &> (other)))
  {
  }

  /// @brief Closes the dialogue this client had (asynchronously) and takes
  /// over that of `other`, which is empty from then on.
  client &
  operator= (client &&other) LUMEX_NOEXCEPT
  {
    detail::client_members_t<P>::operator= (
        std::move (static_cast<detail::client_members_t<P> &> (other)));
    return *this;
  }

  /// @brief Closes (asynchronously) and returns; the calls in flight end with
  /// `cancelled`.
  ~client () = default;
};
} // namespace protocol
} // namespace transport
} // namespace applied
} // namespace lumex

namespace asio
{
template <template <typename, typename> class Associator, typename L,
          typename Row, typename Handler, typename DefaultCandidate>
struct associator<Associator,
                  lumex::applied::transport::protocol::detail::call_handler_t<
                      L, Row, Handler>,
                  DefaultCandidate> : Associator<Handler, DefaultCandidate>
{
  using wrapper_type
      = lumex::applied::transport::protocol::detail::call_handler_t<L, Row,
                                                                    Handler>;

  static typename Associator<Handler, DefaultCandidate>::type
  get (wrapper_type const &wrapper) LUMEX_NOEXCEPT
  {
    return Associator<Handler, DefaultCandidate>::get (wrapper.handler);
  }

  static auto
  get (wrapper_type const &wrapper,
       DefaultCandidate const &candidate) LUMEX_NOEXCEPT
      -> decltype (Associator<Handler, DefaultCandidate>::get (wrapper.handler,
                                                               candidate))
  {
    return Associator<Handler, DefaultCandidate>::get (wrapper.handler,
                                                       candidate);
  }
};

template <typename L, typename Row, typename Handler,
          typename DefaultCandidate>
struct associator<associated_allocator,
                  lumex::applied::transport::protocol::detail::call_handler_t<
                      L, Row, Handler>,
                  DefaultCandidate>
{
  using wrapper_type
      = lumex::applied::transport::protocol::detail::call_handler_t<L, Row,
                                                                    Handler>;
  using shield_type = lumex::applied::transport::detail::shielded_allocator<
      Handler, DefaultCandidate>;
  using type = typename shield_type::type;

  static type
  get (wrapper_type const &wrapper) LUMEX_NOEXCEPT
  {
    return shield_type::get (wrapper.handler, DefaultCandidate ());
  }

  static type
  get (wrapper_type const &wrapper,
       DefaultCandidate const &candidate) LUMEX_NOEXCEPT
  {
    return shield_type::get (wrapper.handler, candidate);
  }
};
} // namespace asio

#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#endif // !LUMEX_APPLIED_TRANSPORT_PROTOCOL_CLIENT_PROTOCOL_CLIENT_HPP
