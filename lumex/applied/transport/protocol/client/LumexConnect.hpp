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
 * @file LumexConnect.hpp
 * @brief `connect<P>` and `async_connect<P>`: from an endpoint to a working
 * `client<P>` in one call, and `connect_options_t`.
 * @details A connect makes the transport of the endpoint, opens it within
 * `open_deadline`, writes the out-of-band sequence of the wire when it has
 * one, frames the transport with the wire (`wire_of_t<P>`, the `framing_`
 * argument of the table, or a `Wire` given as the second template argument),
 * makes the client and, when the table names how the device identifies itself
 * (`identify_with<Row, Reader>` with a reader, or `identity_of_t<P>`) and
 * `connect_options_t::identify` is on, identifies it. The client is never
 * handed out half-made: a failed open, an identification that fails or a
 * device that is not one of the table is the error of the connect.
 * @code
 * stream::io_runner runner (1);
 * auto lamp = protocol::connect<lamp_text> (
 *     runner, protocol::tcp ("192.0.2.10", 5000));
 * if (!lamp)
 *   return report (lamp.error ());
 * auto status = lamp->STATUS ();
 *
 * // A session under the client, kept by the client.
 * auto options = protocol::connect_options_for<lamp_text> ();
 * options.reconnect = true;
 * auto steady = protocol::connect<lamp_text> (
 *     runner, protocol::serial ("/dev/ttyUSB0"), options);
 *
 * protocol::async_connect<lamp_text> (
 *     executor, protocol::tcp (host, port),
 *     [] (std::error_code error, protocol::client<lamp_text> lamp) {});
 * @endcode
 *
 * Reconnect. Off by default: a failed open is reported at once and a lost
 * connection stays lost. With `reconnect` on, the client stands on a session
 * (`stream_session` or `message_session`) that opens again by itself after a
 * loss, with `session` as its options, and that the client keeps alive:
 * nothing needs declaring before it, and `client.session_statistics ()` has
 * its counters. The first open is bounded by `open_deadline` as without a
 * session: when it fails or does not come in time the connect gives up and
 * closes the session. The out-of-band sequence of the wire is written after
 * every open, also each one after a lost link and before the check of the
 * device (a device that lost its power or enumerated again is switched back
 * first); the session does it in the after-open step it takes
 * (`stream_session` / `message_session`), so a write that fails is a failed
 * open of that round, with the usual backoff, and `open_timeout` covers the
 * open, the write and the pause.
 *
 * The synchronous forms wait on the calling thread and need another thread to
 * run the executor (`would_deadlock` from a thread that runs it, with nothing
 * started); a context that stopped, before the call or while it waits, ends
 * the wait with `cancelled`. The asynchronous form completes exactly once,
 * never inside the call, on the associated executor of its handler, and keeps
 * no work on that executor; the token gets `void (std::error_code,
 * client<P>)`, with an empty client (the state of a moved-from one) on an
 * error. A `cancellation_type::terminal`, `partial` or `total` on the slot of
 * the handler ends the open or the identification with `cancelled`. The
 * deadline of the open and the timers of the identification run on
 * `client.dialogue.timers` (the steady source by default, a
 * `testing::virtual_clock` in tests).
 */
#ifndef LUMEX_APPLIED_TRANSPORT_PROTOCOL_CLIENT_CONNECT_HPP
#define LUMEX_APPLIED_TRANSPORT_PROTOCOL_CLIENT_CONNECT_HPP

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

#include "lumex/applied/transport/datagram/LumexMessageTransport.hpp"
#include "lumex/applied/transport/detail/LumexAsio.hpp"
#include "lumex/applied/transport/detail/LumexCountingHandler.hpp"
#include "lumex/applied/transport/detail/LumexErasedHandlers.hpp"
#include "lumex/applied/transport/detail/LumexSyncWait.hpp"
#include "lumex/applied/transport/error/LumexTransportErrc.hpp"
#include "lumex/applied/transport/framed/LumexFramedTypes.hpp"
#include "lumex/applied/transport/log/LumexTransportLog.hpp"
#include "lumex/applied/transport/protocol/LumexEndpoint.hpp"
#include "lumex/applied/transport/protocol/client/LumexClientTypes.hpp"
#include "lumex/applied/transport/protocol/client/LumexProtocolClient.hpp"
#include "lumex/applied/transport/protocol/link/LumexFrameLink.hpp"
#include "lumex/applied/transport/protocol/link/LumexWire.hpp"
#include "lumex/applied/transport/session/LumexSessionTypes.hpp"
#include "lumex/applied/transport/stream/LumexByteStream.hpp"
#include "lumex/applied/transport/stream/LumexIoRunner.hpp"
#include "lumex/applied/transport/stream/LumexStreamTypes.hpp"
#include "lumex/applied/transport/timing/LumexTimerSource.hpp"
#include "lumex/core/expected/Expected"
#include "lumex/core/utility/macros/LumexKeywords.hpp"

#if defined(__clang__)
#pragma clang diagnostic push
#if __has_warning("-Wlifetime-safety-intra-tu-suggestions")
// Clang 23 suggests [[clang::lifetimebound]] for the accessors of a connect
// under way, which return a member (a suggestion, not a finding: the run
// outlives every use of them).
#pragma clang diagnostic ignored "-Wlifetime-safety-intra-tu-suggestions"
#endif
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
/// @brief What a connect asks of the program besides the endpoint.
struct connect_options_t
{
  /// The client (its dialogue options start from what the table says, see
  /// `connect_options_for<P> ()`).
  client_options_t client;
  /// How long the first open may take, counted from the call (0: no limit).
  deadline_t open_deadline = deadline_t (3000);
  /// Identify the device before returning, when the table says how
  /// (`identify_with<Row, Reader>` or `identity_of_t<P>`); a table that does
  /// not is never identified here.
  bool identify = true;
  /// Stand the client on a session that opens again after a loss.
  bool reconnect = false;
  /// The session when `reconnect` is on (policy, name, timers).
  session::session_options_t session;
  /// The options of the framed adapter.
  framed::framed_options_t framing;
  /// The wait after each write of the out-of-band sequence of the wire, on
  /// `client.dialogue.timers`, before the framing (and the check of the
  /// device).
  std::chrono::milliseconds out_of_band_pause = std::chrono::milliseconds (0);
};

/// @brief The options of a connect to layer `P` as the table says.
template <typename P>
connect_options_t
connect_options_for ()
{
  connect_options_t out;
  out.client = client_options_for<P> ();
  return out;
}

namespace detail
{
/// @brief What the open of an endpoint made: the transport (one of the two)
/// and the session under it, if any.
struct connect_opened_t
{
  std::unique_ptr<stream::byte_stream> stream;
  std::unique_ptr<datagram::message_transport> message;
  std::shared_ptr<link_owner> owner;
};

/// @brief The completion of the open of an endpoint.
using connect_opened_handler_t
    = asio::any_completion_handler<void (std::error_code, connect_opened_t)>;

/// @brief What the open needs of `connect_options_t`.
struct connect_open_options_t
{
  deadline_t open_deadline = deadline_t (0);
  bool reconnect = false;
  std::chrono::milliseconds out_of_band_pause = std::chrono::milliseconds (0);
  session::session_options_t session;
  timing::timer_source timers;
};

/// @brief What the wire gives the open: its out-of-band sequence, null when
/// it has none.
struct connect_open_ops_t
{
  std::vector<std::uint8_t> (*out_of_band) (endpoint_t const &) = nullptr;
};

/// @brief An open under way, which can be cancelled.
class connect_open_t
{
public:
  connect_open_t () = default;
  virtual ~connect_open_t ();
  connect_open_t (connect_open_t const &) = delete;
  connect_open_t &operator= (connect_open_t const &) = delete;

  /// @brief Ends the open with `cancelled` (any thread; once the open is
  /// over it does nothing).
  virtual void cancel () LUMEX_NOEXCEPT = 0;
};

/// @brief Starts the open of `where` on `strand`: makes the transport (a
/// session view with `reconnect`), opens it within the deadline, writes the
/// out-of-band sequence and pauses. `handler` runs on its associated
/// executor, exactly once and never inside this call, with the error, or the
/// transport.
std::shared_ptr<connect_open_t>
start_connect_open (asio::strand<executor_type> const &strand,
                    endpoint_t where, connect_open_options_t const &options,
                    connect_open_ops_t const &ops,
                    connect_opened_handler_t handler);

/// @brief The link of `Wire` over an opened transport, with the options of
/// the framed adapter where the wire takes them; empty when the wire has no
/// link for that transport.
template <typename Wire, typename Transport>
auto
wire_link (endpoint_t const &where, Transport &opened,
           framed::framed_options_t const &options, int)
    -> decltype (Wire::link (where, std::move (opened), options))
{
  return Wire::link (where, std::move (opened), options);
}

template <typename Wire, typename Transport>
auto
wire_link (endpoint_t const &where, Transport &opened,
           framed::framed_options_t const &, long)
    -> decltype (Wire::link (where, std::move (opened)))
{
  return Wire::link (where, std::move (opened));
}

template <typename Wire, typename Transport>
frame_link
wire_link (endpoint_t const &, Transport &, framed::framed_options_t const &,
           ...)
{
  return frame_link ();
}

/// @brief The state of a connect: the client being made, on one strand.
template <typename P, typename Wire>
class connect_run_t
    : public std::enable_shared_from_this<connect_run_t<P, Wire>>
{
public:
  using handler_type
      = asio::any_completion_handler<void (std::error_code, client<P>)>;
  using strand_type = asio::strand<executor_type>;
  using identify_row = typename dialogue::protocol_traits_t<P>::identify_row;

  connect_run_t (strand_type const &strand, endpoint_t where,
                 connect_options_t options, handler_type handler)
      : strand_ (strand), endpoint_ (std::move (where)),
        options_ (std::move (options)), handler_ (std::move (handler)),
        identifying_ (false), cancelled_ (false), done_ (false)
  {
  }

  handler_type &
  handler () LUMEX_NOEXCEPT
  {
    return handler_;
  }

  ::lumex::applied::transport::detail::mark_registry &
  marks () LUMEX_NOEXCEPT
  {
    return marks_;
  }

  strand_type const &
  strand () const LUMEX_NOEXCEPT
  {
    return strand_;
  }

  /// On the strand: starts the open.
  void
  start ()
  {
    if (cancelled_)
      {
        finish (make_error_code (error::transport_errc::cancelled));
        return;
      }
    connect_open_options_t open;
    open.open_deadline = options_.open_deadline;
    open.reconnect = options_.reconnect;
    open.out_of_band_pause = options_.out_of_band_pause;
    open.session = options_.session;
    open.timers = options_.client.dialogue.timers;
    connect_open_ops_t ops;
    ops.out_of_band = wire_out_of_band_t<Wire>::value;
    open_ = start_connect_open (
        strand_, endpoint_, open, ops,
        connect_opened_handler_t (opened_step_t (this->shared_from_this ())));
  }

  /// On the strand: ends the connect with `cancelled`.
  void
  cancel ()
  {
    if (done_)
      return;
    cancelled_ = true;
    if (identifying_)
      client_.cancel ();
    else if (open_)
      open_->cancel ();
  }

private:
  // Each handler the machine gives away runs on its strand.
  struct step_base_t
  {
    using executor_type = transport::executor_type;

    explicit step_base_t (std::shared_ptr<connect_run_t> const &owner)
        : run (owner)
    {
    }

    executor_type
    get_executor () const LUMEX_NOEXCEPT
    {
      return executor_type (run->strand_);
    }

    std::shared_ptr<connect_run_t> run;
  };

  struct opened_step_t : step_base_t
  {
    explicit opened_step_t (std::shared_ptr<connect_run_t> const &owner)
        : step_base_t (owner)
    {
    }

    void
    operator() (std::error_code error, connect_opened_t made)
    {
      this->run->opened (error, std::move (made));
    }
  };

  struct identified_step_t : step_base_t
  {
    explicit identified_step_t (std::shared_ptr<connect_run_t> const &owner)
        : step_base_t (owner)
    {
    }

    void
    operator() (std::error_code error, identity_t)
    {
      this->run->identified (error);
    }
  };

  void
  opened (std::error_code error, connect_opened_t made)
  {
    if (done_)
      return;
    open_.reset ();
    if (!error && cancelled_)
      error = make_error_code (error::transport_errc::cancelled);
    if (error)
      {
        finish (error);
        return;
      }
    try
      {
        frame_link link;
        bool const made_message = !made.stream;
        if (made.stream)
          link
              = wire_link<Wire> (endpoint_, *made.stream, options_.framing, 0);
        else if (made.message)
          link = wire_link<Wire> (endpoint_, *made.message, options_.framing,
                                  0);
        made.stream.reset ();
        made.message.reset ();
        if (link.empty ())
          {
            LUMEX_TRANSPORT_LOG (
                warning, "transport.connect", P::protocol_name (),
                std::string ("the wire has no link for ")
                    + (made_message ? "messages" : "a stream")
                    + ": an endpoint of that kind cannot be connected "
                      "with it",
                log::log_bytes_t ());
            finish (::lumex::core::protocol::error::make_error_code (
                ::lumex::core::protocol::error::protocol_errc::not_supported));
            return;
          }
        keep_link_alive (link, std::move (made.owner));
        client_ = client<P> (std::move (link), options_.client);
      }
    catch (std::system_error const &failure)
      {
        finish (failure.code ());
        return;
      }
    catch (...)
      {
        finish (make_error_code (std::errc::not_enough_memory));
        return;
      }
    identify (
        std::integral_constant<bool,
                               can_identify_t<P, identify_row>::value> ());
  }

  void
  identify (std::true_type)
  {
    if (!options_.identify)
      {
        finish (std::error_code ());
        return;
      }
    identifying_ = true;
    client_.async_identify (identified_step_t (this->shared_from_this ()));
  }

  void
  identify (std::false_type)
  {
    finish (std::error_code ());
  }

  void
  identified (std::error_code error)
  {
    if (done_)
      return;
    identifying_ = false;
    if (!error && cancelled_)
      error = make_error_code (error::transport_errc::cancelled);
    finish (error);
  }

  void
  finish (std::error_code const &error)
  {
    if (done_)
      return;
    done_ = true;
    marks_.settle (handler_);
    handler_type handler (std::move (handler_));
    client<P> made;
    if (!error)
      made = std::move (client_);
    else
      {
        // A client that is not given away is closed with the connect.
        client<P> dropped (std::move (client_));
      }
    open_.reset ();
    asio::post (strand_,
                asio::append (std::move (handler), error, std::move (made)));
  }

  strand_type strand_;
  endpoint_t endpoint_;
  connect_options_t options_;
  handler_type handler_;
  ::lumex::applied::transport::detail::mark_registry marks_;
  std::shared_ptr<connect_open_t> open_;
  client<P> client_;
  bool identifying_;
  bool cancelled_;
  bool done_;
};

/// @brief The slot handler of a connect.
template <typename P, typename Wire> class connect_cancellation_t
{
public:
  connect_cancellation_t (
      std::shared_ptr<connect_run_t<P, Wire>> const &run,
      ::lumex::applied::transport::detail::operation_mark_ptr const &mark)
      : run_ (run), mark_ (mark)
  {
  }

  void
  operator() (asio::cancellation_type_t type)
  {
    if ((type
         & (asio::cancellation_type::terminal
            | asio::cancellation_type::partial
            | asio::cancellation_type::total))
        == asio::cancellation_type::none)
      return;
    std::shared_ptr<connect_run_t<P, Wire>> const alive = run_.lock ();
    if (!alive
        || !::lumex::applied::transport::detail::request_cancellation (mark_))
      return;
    try
      {
        cancel_step_t step = { alive, mark_ };
        asio::post (alive->strand (), std::move (step));
      }
    catch (...)
      {
        // Out of memory: not cancelled; a later signal may try again.
        ::lumex::applied::transport::detail::take_cancellation_request (mark_);
      }
  }

private:
  struct cancel_step_t
  {
    std::shared_ptr<connect_run_t<P, Wire>> run;
    std::weak_ptr<::lumex::applied::transport::detail::operation_mark> mark;

    void
    operator() ()
    {
      if (::lumex::applied::transport::detail::take_cancellation_request (
              mark))
        run->cancel ();
    }
  };

  std::weak_ptr<connect_run_t<P, Wire>> run_;
  std::weak_ptr<::lumex::applied::transport::detail::operation_mark> mark_;
};

/// @brief The initiating function of a connect; it reports its strand, as the
/// transports do.
template <typename P, typename Wire> class initiate_connect_t
{
public:
  using executor_type = transport::executor_type;
  using run_type = connect_run_t<P, Wire>;

  explicit initiate_connect_t (asio::strand<executor_type> const &strand)
      : strand_ (strand)
  {
  }

  executor_type
  get_executor () const LUMEX_NOEXCEPT
  {
    return executor_type (strand_);
  }

  template <typename Handler>
  void
  operator() (Handler &&handler, endpoint_t where,
              connect_options_t options) const
  {
    ::lumex::applied::transport::detail::operation_mark_ptr const mark
        = ::lumex::applied::transport::detail::cancellation_mark (handler);
    std::shared_ptr<run_type> const run = std::make_shared<run_type> (
        strand_, std::move (where), std::move (options),
        ::lumex::applied::transport::detail::erase_once<
            typename run_type::handler_type> (std::forward<Handler> (handler),
                                              mark));
    if (mark)
      {
        asio::cancellation_slot slot
            = asio::get_associated_cancellation_slot (run->handler ());
        if (slot.is_connected ())
          {
            slot.template emplace<connect_cancellation_t<P, Wire>> (run, mark);
            run->marks ().watch (slot, mark);
          }
      }
    start_step_t step = { run };
    asio::post (strand_, std::move (step));
  }

private:
  struct start_step_t
  {
    std::shared_ptr<run_type> run;

    void
    operator() ()
    {
      run->start ();
    }
  };

  asio::strand<executor_type> strand_;
};

/// @brief What a synchronous connect waits on.
template <typename P> struct connect_wait_t
{
  std::mutex mutex;
  std::condition_variable signal;
  bool done = false;
  std::error_code error;
  client<P> value;
};

template <typename P> struct connect_wait_handler_t
{
  std::shared_ptr<connect_wait_t<P>> wait;

  void
  operator() (std::error_code error, client<P> made)
  {
    std::lock_guard<std::mutex> const lock (wait->mutex);
    wait->error = error;
    wait->value = std::move (made);
    wait->done = true;
    wait->signal.notify_all ();
  }
};
} // namespace detail

/**
 * @brief Connects to `where` and gives the client; the token gets `void
 * (std::error_code, client<P>)` (see the file description).
 * @tparam Wire How the layer is framed on the endpoint: the wire of the table
 * by default.
 */
template <typename P, typename Wire = wire_of_t<P>, typename Token>
auto
async_connect (
    executor_type const &executor, endpoint_t const &where,
    connect_options_t options,
    Token &&
        token) -> decltype (asio::async_initiate<Token, void (std::error_code,
                                                              client<P>)> (
    std::declval<detail::initiate_connect_t<P, detail::wire_for_t<Wire>>> (),
    token, std::declval<endpoint_t> (), std::declval<connect_options_t> ()))
{
  return asio::async_initiate<Token, void (std::error_code, client<P>)> (
      detail::initiate_connect_t<P, detail::wire_for_t<Wire>> (
          asio::make_strand (executor)),
      token, endpoint_t (where), std::move (options));
}

/// @brief `async_connect` with the options the table says
/// (`connect_options_for<P> ()`).
template <typename P, typename Wire = wire_of_t<P>, typename Token>
auto
async_connect (executor_type const &executor, endpoint_t const &where,
               Token &&token)
    -> decltype (async_connect<P, Wire> (executor, where,
                                         connect_options_for<P> (),
                                         std::forward<Token> (token)))
{
  return async_connect<P, Wire> (executor, where, connect_options_for<P> (),
                                 std::forward<Token> (token));
}

/**
 * @brief Connects to `where` and gives the client, or the error (see the file
 * description). Needs another thread to run `executor`.
 */
template <typename P, typename Wire = wire_of_t<P>>
::lumex::core::expected::result::expected<client<P>, std::error_code>
connect (executor_type const &executor, endpoint_t const &where,
         connect_options_t options = connect_options_for<P> ())
{
  using unexpected_error
      = ::lumex::core::expected::error::unexpected<std::error_code>;
  if (::lumex::applied::transport::detail::runs_on (executor))
    return unexpected_error (
        make_error_code (error::transport_errc::would_deadlock));
  std::shared_ptr<detail::connect_wait_t<P>> const wait
      = std::make_shared<detail::connect_wait_t<P>> ();
  detail::connect_wait_handler_t<P> handler = { wait };
  async_connect<P, Wire> (executor, where, std::move (options),
                          std::move (handler));
  std::unique_lock<std::mutex> lock (wait->mutex);
  // A context that stopped (or was never run) completes nothing: look for it
  // as the synchronous calls of the client do.
  while (!wait->signal.wait_for (lock, std::chrono::milliseconds (50),
                                 [&wait] () { return wait->done; }))
    if (detail::executor_stopped (executor))
      return unexpected_error (
          make_error_code (error::transport_errc::cancelled));
  if (wait->error)
    return unexpected_error (wait->error);
  return ::lumex::core::expected::result::expected<client<P>,
                                                   std::error_code> (
      std::move (wait->value));
}

/// @brief `connect` on the executor of `runner`.
template <typename P, typename Wire = wire_of_t<P>>
::lumex::core::expected::result::expected<client<P>, std::error_code>
connect (stream::io_runner &runner, endpoint_t const &where,
         connect_options_t options = connect_options_for<P> ())
{
  return connect<P, Wire> (runner.get_executor (), where, std::move (options));
}
} // namespace protocol
} // namespace transport
} // namespace applied
} // namespace lumex

#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#endif // !LUMEX_APPLIED_TRANSPORT_PROTOCOL_CLIENT_CONNECT_HPP
