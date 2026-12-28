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
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "lumex/applied/transport/detail/LumexHandlerKeeper.hpp"
#include "lumex/applied/transport/detail/LumexScheduledDeliveries.hpp"
#include "lumex/applied/transport/error/LumexTransportErrc.hpp"
#include "lumex/applied/transport/testing/LumexExchangeReplay.hpp"
#include "lumex/applied/transport/testing/LumexMockDatagram.hpp"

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
#endif

namespace lumex
{
namespace applied
{
namespace transport
{
namespace testing
{
using datagram::message_t;
using error::transport_errc;

/// The implementation of a mock message transport; every member is guarded
/// by mutex_. Observers are called outside the lock.
class mock_datagram_impl : public datagram::message_impl
{
public:
  mock_datagram_impl (executor_type const &executor,
                      mock_options_t const &options)
      : message_impl (executor, options.name), timers_ (options.timers),
        script_enlisted_ (false)
  {
  }

  // The simulator installs one cleanup action for the connection from
  // the mock strand. The same strand runs do_close.
  void
  cancel_on_close (std::function<void ()> cancel)
  {
    cancel_on_close_ = std::move (cancel);
  }

  std::size_t
  open_count () const
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    return open_count_;
  }

  void
  deliver (message_t const &message)
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    if (disconnected_)
      return;
    incoming_.push_back (message);
    serve_receives ();
  }

  void
  fail_open (std::error_code error)
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    open_error_ = error;
  }

  void
  hold_next_open ()
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    hold_open_ = true;
  }

  // The oldest pending receive ends with `error`; without one the next
  // receive does.
  void
  fail_next_receive (std::error_code error)
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    if (!receives_.empty ())
      {
        datagram::message_handler_t handler = std::move (receives_.front ());
        receives_.pop_front ();
        complete (std::move (handler), error, message_t ());
        return;
      }
    receive_error_ = error;
  }

  void
  fail_next_send (std::error_code error)
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    send_error_ = error;
  }

  void
  fail_send_after (std::size_t sends, std::error_code error)
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    sends_before_failure_ = sends;
    delayed_send_error_ = error;
  }

  void
  disconnect ()
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    disconnected_ = true;
    serve_receives ();
    end_pending_sends (transport_errc::disconnected);
  }

  std::vector<message_t>
  sent () const
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    return sent_;
  }

  void
  on_send (send_observer_t observer)
  {
    // An observer may own a control of this mock (a cycle): the shutdown of
    // the context drops it, which needs the mock to be enlisted.
    observer_ptr_t fresh;
    if (observer)
      {
        detail::enlist_keeper (script_enlisted_, executor (),
                               std::static_pointer_cast<mock_datagram_impl> (
                                   shared_from_this ()));
        fresh = std::make_shared<send_observer_t const> (std::move (observer));
      }
    {
      std::lock_guard<std::mutex> const lock (mutex_);
      observer_.swap (fresh);
    }
    // The replaced observer dies here, outside the lock.
  }

  void
  deliver_after (std::chrono::milliseconds delay, message_t const &message)
  {
    scripted_step_t step;
    step.kind = scripted_step_t::deliver_message;
    step.message = message;
    schedule (delay, std::move (step));
  }

  void
  deliver_after_on_link (std::chrono::milliseconds delay,
                         message_t const &message)
  {
    scripted_step_t step;
    step.kind = scripted_step_t::deliver_message;
    step.on_link = true;
    step.message = message;
    schedule (delay, std::move (step));
  }

  void
  disconnect_after (std::chrono::milliseconds delay)
  {
    scripted_step_t step;
    step.kind = scripted_step_t::hang_up;
    step.on_link = true;
    schedule (delay, std::move (step));
  }

  void
  fail_opens_for (std::chrono::milliseconds duration, std::error_code error)
  {
    timing::time_point_t const until
        = detail::saturating_add (timers_.now (), duration);
    std::lock_guard<std::mutex> const lock (mutex_);
    open_fail_until_ = until;
    open_fail_error_ = error;
  }

  void
  hold_sends ()
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    hold_sends_ = true;
  }

  // Held sends go on the strand, in order, one by one (an observer may hold
  // again between two of them).
  void
  release_sends ()
  {
    {
      std::lock_guard<std::mutex> const lock (mutex_);
      hold_sends_ = false;
      if (sends_.empty ())
        return;
    }
    release_step_t step = { std::static_pointer_cast<mock_datagram_impl> (
        shared_from_this ()) };
    asio::post (strand (), std::move (step));
  }

  // A scheduled step came due (on the strand): its message becomes
  // receivable, or the link goes down.
  void
  deliver_scheduled (std::uint64_t id)
  {
    scripted_step_t step;
    timing::timer expired;
    {
      std::lock_guard<std::mutex> const lock (mutex_);
      if (!scheduled_.take (id, step, expired))
        return;
      // A step of a connection that is gone (closed or opened again) is
      // dropped; so are messages that come after a hang-up.
      if (step.on_link && step.epoch != link_epoch_)
        return;
      switch (step.kind)
        {
        case scripted_step_t::deliver_message:
          if (!disconnected_)
            incoming_.push_back (std::move (step.message));
          break;
        case scripted_step_t::hang_up:
          disconnected_ = true;
          end_pending_sends (transport_errc::disconnected);
          break;
        default:
          break;
        }
      serve_receives ();
    }
  }

  // The io_context is being destroyed: the pending receives and open and the
  // observer die uncalled, after the lock is released (their destructors may
  // destroy the last owner of this transport).
  void
  drop_kept_handlers () LUMEX_NOEXCEPT override
  {
    std::deque<datagram::message_handler_t> receives;
    status_handler_t open;
    std::deque<pending_send_t> sends;
    observer_ptr_t observer;
    {
      std::lock_guard<std::mutex> const lock (mutex_);
      receives.swap (receives_);
      sends.swap (sends_);
      open = std::move (pending_open_);
      observer.swap (observer_);
      has_pending_open_ = false;
    }
  }

protected:
  void
  do_open (status_handler_t handler) override
  {
    timing::time_point_t const now = timers_.now ();
    std::lock_guard<std::mutex> const lock (mutex_);
    if (open_error_)
      {
        std::error_code const error = open_error_;
        open_error_ = std::error_code ();
        complete (std::move (handler), error);
        return;
      }
    if (open_fail_error_ && now < open_fail_until_)
      {
        complete (std::move (handler), open_fail_error_);
        return;
      }
    if (hold_open_)
      {
        hold_open_ = false;
        pending_open_ = std::move (handler);
        has_pending_open_ = true;
        return;
      }
    ++open_count_;
    ++link_epoch_;
    disconnected_ = false;
    set_open (true);
    complete (std::move (handler), std::error_code ());
  }

  void
  do_receive (datagram::message_handler_t handler) override
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    if (receive_error_)
      {
        std::error_code const error = receive_error_;
        receive_error_ = std::error_code ();
        complete (std::move (handler), error, message_t ());
        return;
      }
    receives_.push_back (std::move (handler));
    serve_receives ();
  }

  void
  do_send (message_t message, status_handler_t handler) override
  {
    {
      std::lock_guard<std::mutex> const lock (mutex_);
      // On a hung-up link a send is not held: it fails (take_send).
      if (!disconnected_ && (hold_sends_ || !sends_.empty ()))
        {
          // Behind the held sends, so that they keep their order.
          pending_send_t held = { std::move (message), std::move (handler) };
          sends_.push_back (std::move (held));
          return;
        }
    }
    accept_send (std::move (message), std::move (handler));
  }

  void
  do_cancel () override
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    end_pending_open ();
    end_pending_receives (transport_errc::cancelled);
    end_pending_sends (transport_errc::cancelled);
  }

  void
  do_close () override
  {
    if (cancel_on_close_)
      {
        std::function<void ()> cancel;
        cancel.swap (cancel_on_close_);
        cancel ();
      }
    std::lock_guard<std::mutex> const lock (mutex_);
    ++link_epoch_;
    // What nobody received is gone with the connection.
    incoming_.clear ();
    end_pending_open ();
    end_pending_receives (transport_errc::cancelled);
    end_pending_sends (transport_errc::cancelled);
  }

private:
  // What a scripted delivery does when its time comes.
  struct scripted_step_t
  {
    enum kind_t
    {
      deliver_message,
      hang_up
    };

    kind_t kind = deliver_message;
    // Bound to the connection that was current when it was scheduled.
    bool on_link = false;
    std::size_t epoch = 0;
    message_t message;
  };

  using scheduled_t
      = detail::scheduled_deliveries<mock_datagram_impl, scripted_step_t>;
  using observer_ptr_t = std::shared_ptr<send_observer_t const>;

  void
  schedule (std::chrono::milliseconds delay, scripted_step_t step)
  {
    std::shared_ptr<mock_datagram_impl> const self
        = std::static_pointer_cast<mock_datagram_impl> (shared_from_this ());
    std::uint64_t id = 0;
    {
      std::lock_guard<std::mutex> const lock (mutex_);
      step.epoch = link_epoch_;
      id = scheduled_.add (std::move (step));
    }
    // The timer is made and the wait started outside the lock.
    timing::timer timer;
    try
      {
        timer = scheduled_t::start (self, timers_, executor_type (strand ()),
                                    delay, id);
      }
    catch (...)
      {
        std::lock_guard<std::mutex> const lock (mutex_);
        scheduled_.remove (id);
        throw;
      }
    {
      std::lock_guard<std::mutex> const lock (mutex_);
      scheduled_.attach (id, timer);
    }
  }

  struct pending_send_t
  {
    message_t message;
    status_handler_t handler;
  };

  // The posted step that lets the held sends go.
  struct release_step_t
  {
    std::shared_ptr<mock_datagram_impl> impl;

    void
    operator() ()
    {
      impl->flush_sends ();
    }
  };

  // Takes one send under the lock, calls the observer outside it. On the
  // strand.
  void
  accept_send (message_t message, status_handler_t handler)
  {
    observer_ptr_t observer;
    message_t seen;
    {
      std::lock_guard<std::mutex> const lock (mutex_);
      if (!take_send (std::move (message), std::move (handler), observer,
                      seen))
        return;
    }
    if (observer)
      (*observer) (seen);
  }

  void
  flush_sends ()
  {
    for (;;)
      {
        observer_ptr_t observer;
        message_t seen;
        {
          std::lock_guard<std::mutex> const lock (mutex_);
          if (hold_sends_ || sends_.empty ())
            return;
          pending_send_t held = std::move (sends_.front ());
          sends_.pop_front ();
          if (!take_send (std::move (held.message), std::move (held.handler),
                          observer, seen))
            continue;
        }
        if (!observer)
          continue;
        try
          {
            (*observer) (seen);
          }
        catch (...)
          {
            // The held sends that are left must not wait for ever: flush
            // them in a new step, then let the exception go.
            repost_flush ();
            throw;
          }
      }
  }

  void
  repost_flush ()
  {
    {
      std::lock_guard<std::mutex> const lock (mutex_);
      if (hold_sends_ || sends_.empty ())
        return;
    }
    release_step_t step = { std::static_pointer_cast<mock_datagram_impl> (
        shared_from_this ()) };
    asio::post (strand (), std::move (step));
  }

  // Expects mutex_ held. Fails, or records the message and completes; true
  // when the send was accepted (the observer, if any, is returned with a
  // copy of the message to be called outside the lock).
  bool
  take_send (message_t message, status_handler_t handler,
             observer_ptr_t &observer, message_t &seen)
  {
    if (disconnected_)
      {
        complete (std::move (handler),
                  make_error_code (transport_errc::disconnected));
        return false;
      }
    if (send_error_)
      {
        std::error_code const error = send_error_;
        send_error_ = std::error_code ();
        complete (std::move (handler), error);
        return false;
      }
    if (delayed_send_error_)
      {
        if (sends_before_failure_ == 0)
          {
            std::error_code const error = delayed_send_error_;
            delayed_send_error_ = std::error_code ();
            complete (std::move (handler), error);
            return false;
          }
        --sends_before_failure_;
      }
    if (observer_)
      {
        observer = observer_;
        seen = message;
      }
    sent_.push_back (std::move (message));
    complete (std::move (handler), std::error_code ());
    return true;
  }

  void
  end_pending_sends (transport_errc reason)
  {
    while (!sends_.empty ())
      {
        status_handler_t handler = std::move (sends_.front ().handler);
        sends_.pop_front ();
        complete (std::move (handler), make_error_code (reason));
      }
  }

  // Expects mutex_ held: serves the pending receives in the order they
  // started while there is something to give them.
  void
  serve_receives ()
  {
    while (!receives_.empty ())
      {
        if (!incoming_.empty ())
          {
            message_t message = std::move (incoming_.front ());
            incoming_.pop_front ();
            datagram::message_handler_t handler
                = std::move (receives_.front ());
            receives_.pop_front ();
            complete (std::move (handler), std::error_code (),
                      std::move (message));
            continue;
          }
        if (disconnected_)
          end_pending_receives (transport_errc::disconnected);
        return;
      }
  }

  void
  end_pending_open ()
  {
    if (!has_pending_open_)
      return;
    has_pending_open_ = false;
    complete (std::move (pending_open_),
              make_error_code (transport_errc::cancelled));
  }

  void
  end_pending_receives (transport_errc reason)
  {
    while (!receives_.empty ())
      {
        datagram::message_handler_t handler = std::move (receives_.front ());
        receives_.pop_front ();
        complete (std::move (handler), make_error_code (reason), message_t ());
      }
  }

  mutable std::mutex mutex_;
  timing::timer_source timers_;
  std::atomic<bool> script_enlisted_;
  std::deque<message_t> incoming_;
  std::vector<message_t> sent_;
  std::deque<datagram::message_handler_t> receives_;
  scheduled_t scheduled_;
  observer_ptr_t observer_;
  std::function<void ()> cancel_on_close_;
  std::deque<pending_send_t> sends_;
  bool hold_sends_ = false;
  status_handler_t pending_open_;
  bool has_pending_open_ = false;
  bool hold_open_ = false;
  bool disconnected_ = false;
  // Bumped by every open and every close: what a bound step waits for.
  std::size_t link_epoch_ = 0;
  std::size_t open_count_ = 0;
  std::error_code open_error_;
  std::error_code open_fail_error_;
  timing::time_point_t open_fail_until_;
  std::error_code receive_error_;
  std::error_code send_error_;
  std::error_code delayed_send_error_;
  std::size_t sends_before_failure_ = 0;
};

// A dedicated mock can observe actual read and close requests on its
// strand. A write observer alone would miss both, and all failed writes.
class exchange_replay::datagram_mock final : public mock_datagram_impl
{
public:
  datagram_mock (executor_type const &executor, exchange_replay const &replay)
      : mock_datagram_impl (executor, mock_options_t ()), replay_ (replay)
  {
  }
  ~datagram_mock () override = default;
  datagram_mock (datagram_mock const &) = delete;
  datagram_mock &operator= (datagram_mock const &) = delete;
  datagram_mock (datagram_mock &&) = delete;
  datagram_mock &operator= (datagram_mock &&) = delete;

private:
  void
  do_open (status_handler_t handler) override
  {
    auto const step = replay_.next (exchange_kind::open);
    if (step.error)
      {
        set_open (false);
        fail_open (step.error);
      }
    mock_datagram_impl::do_open (std::move (handler));
  }

  void
  do_receive (datagram::message_handler_t handler) override
  {
    auto step = replay_.next (exchange_kind::read);
    message_t message;
    message.report_id = step.report_id;
    if (step.error)
      {
        if (error::is_transport_error (step.error,
                                       transport_errc::disconnected))
          disconnect ();
        complete (std::move (handler), step.error, std::move (message));
        return;
      }
    message.payload = std::move (step.bytes);
    deliver (message);
    mock_datagram_impl::do_receive (std::move (handler));
  }

  void
  do_send (message_t message, status_handler_t handler) override
  {
    auto const step
        = replay_.next (exchange_kind::write, message.payload.size (),
                        exchange_bytes_t (message.payload), message.report_id);
    if (step.error)
      {
        if (error::is_transport_error (step.error,
                                       transport_errc::disconnected))
          disconnect ();
        complete (std::move (handler), step.error);
        return;
      }
    mock_datagram_impl::do_send (std::move (message), std::move (handler));
  }

  void
  do_close () override
  {
    replay_.next (exchange_kind::close);
    mock_datagram_impl::do_close ();
  }

  exchange_replay replay_;
};

datagram::message_transport
exchange_replay::make_datagram (executor_type const &executor)
{
  auto mock = std::make_shared<datagram_mock> (executor, *this);
  attach (exchange_medium::datagram);
  return datagram::message_transport (std::move (mock));
}

mock_datagram_control::mock_datagram_control (
    std::shared_ptr<mock_datagram_impl> impl)
    : impl_ (std::move (impl))
{
}

asio::strand<executor_type>
mock_datagram_control::get_strand () const
{
  return impl_->strand ();
}

void
mock_datagram_control::cancel_on_close (std::function<void ()> cancel)
{
  impl_->cancel_on_close (std::move (cancel));
}

std::size_t
mock_datagram_control::current_open () const
{
  return impl_->is_open () ? impl_->open_count () : 0;
}

void
mock_datagram_control::deliver (message_t const &message)
{
  impl_->deliver (message);
}

void
mock_datagram_control::fail_open (std::error_code error)
{
  impl_->fail_open (error);
}

void
mock_datagram_control::fail_next_receive (std::error_code error)
{
  impl_->fail_next_receive (error);
}

void
mock_datagram_control::fail_next_send (std::error_code error)
{
  impl_->fail_next_send (error);
}

void
mock_datagram_control::disconnect ()
{
  impl_->disconnect ();
}

std::vector<message_t>
mock_datagram_control::sent () const
{
  return impl_->sent ();
}

void
mock_datagram_control::on_send (send_observer_t observer)
{
  impl_->on_send (std::move (observer));
}

void
mock_datagram_control::deliver_after (std::chrono::milliseconds delay,
                                      message_t const &message)
{
  impl_->deliver_after (delay, message);
}

void
mock_datagram_control::deliver_after_on_link (
    std::chrono::milliseconds delay, datagram::message_t const &message)
{
  impl_->deliver_after_on_link (delay, message);
}

void
mock_datagram_control::disconnect_after (std::chrono::milliseconds delay)
{
  impl_->disconnect_after (delay);
}

void
mock_datagram_control::fail_opens_for (std::chrono::milliseconds duration,
                                       std::error_code error)
{
  impl_->fail_opens_for (duration, error);
}

void
mock_datagram_control::hold_sends ()
{
  impl_->hold_sends ();
}

void
mock_datagram_control::release_sends ()
{
  impl_->release_sends ();
}

void
mock_datagram_control::hold_next_open ()
{
  impl_->hold_next_open ();
}

void
mock_datagram_control::fail_send_after (std::size_t sends,
                                        std::error_code error)
{
  impl_->fail_send_after (sends, error);
}

mock_datagram
make_mock_datagram (executor_type const &executor,
                    mock_options_t const &options)
{
  std::shared_ptr<mock_datagram_impl> const impl
      = std::make_shared<mock_datagram_impl> (executor, options);
  mock_datagram result
      = { datagram::message_transport (impl), mock_datagram_control (impl) };
  return result;
}

mock_datagram
make_mock_datagram (executor_type const &executor, std::string const &name)
{
  mock_options_t options;
  options.name = name;
  return make_mock_datagram (executor, options);
}
} // namespace testing
} // namespace transport
} // namespace applied
} // namespace lumex

#if defined(__clang__)
#pragma clang diagnostic pop
#endif
