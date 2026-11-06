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

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <system_error>
#include <utility>
#include <vector>

#include "lumex/applied/transport/detail/LumexAsio.hpp"
#include "lumex/applied/transport/detail/LumexHandlerKeeper.hpp"
#include "lumex/applied/transport/error/LumexTransportErrc.hpp"
#include "lumex/applied/transport/protocol/client/LumexConnect.hpp"
#include "lumex/applied/transport/session/LumexMessageSession.hpp"
#include "lumex/applied/transport/session/LumexStreamSession.hpp"
#include "lumex/core/protocol/error/LumexProtocolErrc.hpp"

#if defined(__clang__)
// The library's clang-cl set: -Wall there is -Weverything (as in the other
// modules' sources).
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpadded"
#pragma clang diagnostic ignored "-Wunsafe-buffer-usage"
#if __has_warning("-Wunsafe-buffer-usage-in-libc-call")
#pragma clang diagnostic ignored "-Wunsafe-buffer-usage-in-libc-call"
#endif
#pragma clang diagnostic ignored "-Wcovered-switch-default"
#pragma clang diagnostic ignored "-Wswitch-enum"
#if __has_warning("-Wnrvo")
#pragma clang diagnostic ignored "-Wnrvo"
#endif
#pragma clang diagnostic ignored "-Wexit-time-destructors"
#pragma clang diagnostic ignored "-Wglobal-constructors"
#pragma clang diagnostic ignored "-Wweak-vtables"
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
connect_open_t::~connect_open_t () {}

namespace
{
namespace tdetail = ::lumex::applied::transport::detail;
using error::transport_errc;

/// The session a view stands on, as the link keeps it.
template <typename Session> class session_owner_t final : public link_owner
{
public:
  explicit session_owner_t (std::shared_ptr<Session> const &session)
      : session_ (session)
  {
  }

  session::session_statistics_t
  session_statistics () const override
  {
    return session_->session_statistics ();
  }

private:
  std::shared_ptr<Session> session_;
};

/// One round of the out-of-band sequence after an open of a session: the
/// bytes, then the pause, then the end. It lives in the handlers of its steps.
struct oob_round_t
{
  std::shared_ptr<std::vector<std::uint8_t> const> bytes;
  timing::timer pause;
  std::function<void (std::error_code const &)> done;
};

using oob_round_ptr = std::shared_ptr<oob_round_t>;

/// The end of the pause of a round.
struct oob_paused_t
{
  oob_round_ptr round;

  void
  operator() (std::error_code error) const
  {
    round->done (error);
  }
};

/// The end of the write of a round: the pause, if there is one, then done.
struct oob_written_t
{
  oob_round_ptr round;
  timing::timer_source timers;
  std::chrono::milliseconds pause;
  executor_type executor;

  void
  finish (std::error_code const &error) const
  {
    if (error || pause.count () <= 0)
      {
        round->done (error);
        return;
      }
    try
      {
        round->pause = timers.make_timer (executor);
        oob_paused_t ended = { round };
        round->pause.async_wait_for (pause, std::move (ended));
      }
    catch (...)
      {
        round->done (make_error_code (std::errc::not_enough_memory));
      }
  }

  void
  operator() (std::error_code error) const
  {
    finish (error);
  }

  void
  operator() (std::error_code error, std::size_t) const
  {
    finish (error);
  }
};

/// The hook of a session over `Transport`: writes the out-of-band sequence of
/// the wire after every open (the first one and each after a lost link),
/// waits the pause, then lets the session turn open. A failure is a failed
/// open of that round.
template <typename Transport> struct oob_hook_t
{
  endpoint_t where;
  connect_open_ops_t ops;
  timing::timer_source timers;
  std::chrono::milliseconds pause;
  executor_type executor;

  void
  start (stream::byte_stream &transport, oob_written_t written,
         oob_round_ptr const &round) const
  {
    transport.async_write_all (
        const_bytes_t (round->bytes->data (), round->bytes->size ()),
        std::move (written));
  }

  void
  start (datagram::message_transport &transport, oob_written_t written,
         oob_round_ptr const &round) const
  {
    datagram::message_t message;
    message.payload = *round->bytes;
    transport.async_send (std::move (message), std::move (written));
  }

  void
  operator() (Transport &transport,
              std::function<void (std::error_code const &)> done) const
  {
    std::vector<std::uint8_t> bytes;
    if (ops.out_of_band != nullptr)
      bytes = ops.out_of_band (where);
    if (bytes.empty ())
      {
        done (std::error_code ());
        return;
      }
    oob_round_ptr const round = std::make_shared<oob_round_t> ();
    round->bytes = std::make_shared<std::vector<std::uint8_t> const> (
        std::move (bytes));
    round->done = std::move (done);
    oob_written_t written = { round, timers, pause, executor };
    start (transport, std::move (written), round);
  }
};

/// An open under way: everything on its strand.
class connect_open_run_t final
    : public tdetail::handler_keeper,
      public connect_open_t,
      public std::enable_shared_from_this<connect_open_run_t>
{
public:
  using strand_type = asio::strand<executor_type>;

  connect_open_run_t (strand_type const &strand, endpoint_t where,
                      connect_open_options_t const &options,
                      connect_open_ops_t const &ops,
                      connect_opened_handler_t handler)
      : strand_ (strand), where_ (std::move (where)), options_ (options),
        ops_ (ops), handler_ (std::move (handler)), finished_ (false),
        enlisted_ (false)
  {
  }

  void
  enlist ()
  {
    tdetail::enlist_keeper (enlisted_, strand_, shared_from_this ());
  }

  strand_type const &
  strand () const LUMEX_NOEXCEPT
  {
    return strand_;
  }

  void drop_kept_handlers () LUMEX_NOEXCEPT override;
  void cancel () LUMEX_NOEXCEPT override;

  void start ();
  void opened (std::error_code const &error);
  void written (std::error_code const &error);
  void paused (std::error_code const &error);
  void deadline (std::error_code const &error);
  void finish (std::error_code const &error);

private:
  void after_open ();
  void end_open ();

  strand_type strand_;
  endpoint_t where_;
  connect_open_options_t options_;
  connect_open_ops_t ops_;
  connect_opened_handler_t handler_;
  std::unique_ptr<stream::byte_stream> stream_;
  std::unique_ptr<datagram::message_transport> message_;
  std::shared_ptr<link_owner> owner_;
  std::shared_ptr<std::vector<std::uint8_t> const> out_of_band_;
  timing::timer deadline_timer_;
  timing::timer pause_timer_;
  bool finished_;
  std::atomic<bool> enlisted_;
};

using run_ptr = std::shared_ptr<connect_open_run_t>;

// Each handler the open gives away runs on its strand.
struct open_step_t
{
  using executor_type = asio::strand<transport::executor_type>;

  explicit open_step_t (run_ptr const &owner) : run (owner) {}

  executor_type
  get_executor () const LUMEX_NOEXCEPT
  {
    return run->strand ();
  }

  run_ptr run;
};

struct opened_t : open_step_t
{
  explicit opened_t (run_ptr const &owner) : open_step_t (owner) {}

  void
  operator() (std::error_code error)
  {
    run->opened (error);
  }
};

struct written_t : open_step_t
{
  explicit written_t (run_ptr const &owner) : open_step_t (owner) {}

  void
  operator() (std::error_code error)
  {
    run->written (error);
  }

  void
  operator() (std::error_code error, std::size_t)
  {
    run->written (error);
  }
};

struct paused_t : open_step_t
{
  explicit paused_t (run_ptr const &owner) : open_step_t (owner) {}

  void
  operator() (std::error_code error)
  {
    run->paused (error);
  }
};

struct deadline_end_t : open_step_t
{
  explicit deadline_end_t (run_ptr const &owner) : open_step_t (owner) {}

  void
  operator() (std::error_code error)
  {
    run->deadline (error);
  }
};

struct cancel_step_t
{
  run_ptr run;

  void
  operator() ()
  {
    run->finish (make_error_code (transport_errc::cancelled));
  }
};

// Strand data, but nothing runs the strand any more: the io_context is being
// destroyed. Taken first: what dies may own the last owner of the run.
void
connect_open_run_t::drop_kept_handlers () LUMEX_NOEXCEPT
{
  connect_opened_handler_t const handler (std::move (handler_));
  std::unique_ptr<stream::byte_stream> const stream (std::move (stream_));
  std::unique_ptr<datagram::message_transport> const message (
      std::move (message_));
  std::shared_ptr<link_owner> const owner (std::move (owner_));
  finished_ = true;
}

void
connect_open_run_t::cancel () LUMEX_NOEXCEPT
{
  try
    {
      cancel_step_t step = { shared_from_this () };
      asio::post (strand_, std::move (step));
    }
  catch (...)
    {
      // Out of memory: not cancelled; the deadline still ends the open.
    }
}

void
connect_open_run_t::start ()
{
  if (finished_)
    return;
  try
    {
      executor_type const executor = strand_.get_inner_executor ();
      if (options_.open_deadline.count () > 0)
        {
          deadline_timer_
              = options_.timers.make_timer (executor_type (strand_));
          deadline_timer_.async_wait_for (
              options_.open_deadline, deadline_end_t (shared_from_this ()));
        }
      session::stream_session::factory_t const stream_factory
          = stream_factory_of (where_);
      if (stream_factory)
        {
          if (options_.reconnect)
            {
              std::shared_ptr<session::stream_session> const made
                  = std::make_shared<session::stream_session> (
                      executor, stream_factory, options_.session,
                      oob_hook_t<stream::byte_stream>{
                          where_, ops_, options_.timers,
                          options_.out_of_band_pause, executor });
              stream_.reset (
                  new stream::byte_stream (made->as_byte_stream ()));
              owner_ = std::make_shared<
                  session_owner_t<session::stream_session>> (made);
            }
          else
            stream_.reset (
                new stream::byte_stream (stream_factory (executor)));
          stream_->async_open (opened_t (shared_from_this ()));
          return;
        }
      session::message_session::factory_t const message_factory
          = message_factory_of (where_);
      if (message_factory)
        {
          if (options_.reconnect)
            {
              std::shared_ptr<session::message_session> const made
                  = std::make_shared<session::message_session> (
                      executor, message_factory, options_.session,
                      oob_hook_t<datagram::message_transport>{
                          where_, ops_, options_.timers,
                          options_.out_of_band_pause, executor });
              message_.reset (new datagram::message_transport (
                  made->as_message_transport ()));
              owner_ = std::make_shared<
                  session_owner_t<session::message_session>> (made);
            }
          else
            message_.reset (
                new datagram::message_transport (message_factory (executor)));
          message_->async_open (opened_t (shared_from_this ()));
          return;
        }
      finish (::lumex::core::protocol::error::make_error_code (
          ::lumex::core::protocol::error::protocol_errc::not_supported));
    }
  catch (std::system_error const &failure)
    {
      finish (failure.code ()
                  ? failure.code ()
                  : make_error_code (transport_errc::invalid_endpoint));
    }
  catch (...)
    {
      finish (make_error_code (transport_errc::invalid_endpoint));
    }
}

void
connect_open_run_t::opened (std::error_code const &error)
{
  if (finished_)
    return;
  if (error)
    {
      finish (error);
      return;
    }
  after_open ();
}

// The wire may want a sequence written before the framing.
void
connect_open_run_t::after_open ()
{
  // Over a session the hook of the session has written it, with this open
  // and with each later one.
  if (options_.reconnect)
    {
      end_open ();
      return;
    }
  try
    {
      std::vector<std::uint8_t> bytes;
      if (ops_.out_of_band != nullptr)
        bytes = ops_.out_of_band (where_);
      if (bytes.empty ())
        {
          end_open ();
          return;
        }
      if (stream_)
        {
          out_of_band_ = std::make_shared<std::vector<std::uint8_t> const> (
              std::move (bytes));
          stream_->async_write_all (
              const_bytes_t (out_of_band_->data (), out_of_band_->size ()),
              written_t (shared_from_this ()));
          return;
        }
      datagram::message_t message;
      message.payload = std::move (bytes);
      message_->async_send (std::move (message),
                            written_t (shared_from_this ()));
    }
  catch (std::system_error const &failure)
    {
      finish (failure.code ());
    }
  catch (...)
    {
      finish (make_error_code (std::errc::not_enough_memory));
    }
}

void
connect_open_run_t::written (std::error_code const &error)
{
  if (finished_)
    return;
  if (error)
    {
      finish (error);
      return;
    }
  if (options_.out_of_band_pause.count () <= 0)
    {
      end_open ();
      return;
    }
  try
    {
      pause_timer_ = options_.timers.make_timer (executor_type (strand_));
      pause_timer_.async_wait_for (options_.out_of_band_pause,
                                   paused_t (shared_from_this ()));
    }
  catch (...)
    {
      finish (make_error_code (std::errc::not_enough_memory));
    }
}

void
connect_open_run_t::paused (std::error_code const &error)
{
  if (error || finished_)
    return;
  end_open ();
}

void
connect_open_run_t::deadline (std::error_code const &error)
{
  if (error || finished_)
    return;
  finish (make_error_code (transport_errc::timeout));
}

void
connect_open_run_t::end_open ()
{
  finish (std::error_code ());
}

// The result goes out by a post: a handler never runs inside the call that
// started the open.
void
connect_open_run_t::finish (std::error_code const &error)
{
  if (finished_)
    return;
  finished_ = true;
  deadline_timer_.cancel ();
  pause_timer_.cancel ();
  connect_opened_t made;
  if (!error)
    {
      made.stream = std::move (stream_);
      made.message = std::move (message_);
      made.owner = std::move (owner_);
    }
  else
    {
      // Each closes as it goes, the view before the session under it.
      stream_.reset ();
      message_.reset ();
      owner_.reset ();
    }
  connect_opened_handler_t handler (std::move (handler_));
  asio::post (strand_,
              asio::append (std::move (handler), error, std::move (made)));
}
} // namespace

std::shared_ptr<connect_open_t>
start_connect_open (asio::strand<executor_type> const &strand,
                    endpoint_t where, connect_open_options_t const &options,
                    connect_open_ops_t const &ops,
                    connect_opened_handler_t handler)
{
  run_ptr const run = std::make_shared<connect_open_run_t> (
      strand, std::move (where), options, ops, std::move (handler));
  try
    {
      run->enlist ();
    }
  catch (...)
    {
      run->finish (make_error_code (std::errc::not_enough_memory));
      return run;
    }
  run->start ();
  return run;
}
} // namespace detail
} // namespace protocol
} // namespace transport
} // namespace applied
} // namespace lumex

#if defined(__clang__)
#pragma clang diagnostic pop
#endif
