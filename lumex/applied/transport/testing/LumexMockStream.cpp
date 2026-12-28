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

#include <algorithm>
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
#include "lumex/applied/transport/testing/LumexMockStream.hpp"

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
using error::transport_errc;

/// The implementation of a mock stream; every member is guarded by mutex_
/// (the control is called from test threads, the do_* functions on the
/// strand). Observers are called outside the lock.
class mock_stream_impl : public stream::stream_impl
{
public:
  mock_stream_impl (executor_type const &executor,
                    mock_options_t const &options)
      : stream_impl (executor, options.name), timers_ (options.timers),
        script_enlisted_ (false)
  {
  }

  void
  feed (std::vector<std::uint8_t> const &bytes)
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    if (disconnected_)
      return;
    received_.insert (received_.end (), bytes.begin (), bytes.end ());
    serve_reads ();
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

  // The oldest pending read ends with `error`; without one the next read
  // does.
  void
  fail_next_read (std::error_code error)
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    if (!reads_.empty ())
      {
        io_handler_t handler = std::move (reads_.front ().handler);
        reads_.pop_front ();
        complete (std::move (handler), error, 0);
        return;
      }
    read_error_ = error;
  }

  void
  fail_next_write (std::error_code error)
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    write_error_ = error;
  }

  void
  fail_write_after (std::size_t writes, std::error_code error)
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    writes_before_failure_ = writes;
    delayed_write_error_ = error;
  }

  void
  disconnect ()
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    disconnected_ = true;
    serve_reads ();
    end_pending_writes (transport_errc::disconnected);
  }

  void
  set_write_chunk (std::size_t bytes)
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    write_chunk_ = bytes;
  }

  std::vector<std::uint8_t>
  written () const
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    return written_;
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
  on_write (write_observer_t observer)
  {
    // An observer may own a control of this mock (a cycle): the shutdown of
    // the context drops it, which needs the mock to be enlisted.
    observer_ptr_t fresh;
    if (observer)
      {
        detail::enlist_keeper (
            script_enlisted_, executor (),
            std::static_pointer_cast<mock_stream_impl> (shared_from_this ()));
        fresh
            = std::make_shared<write_observer_t const> (std::move (observer));
      }
    {
      std::lock_guard<std::mutex> const lock (mutex_);
      observer_.swap (fresh);
    }
    // The replaced observer dies here, outside the lock (it may own the last
    // reference to something that calls back).
  }

  void
  feed_after (std::chrono::milliseconds delay,
              std::vector<std::uint8_t> const &bytes)
  {
    scripted_step_t step;
    step.kind = scripted_step_t::deliver_bytes;
    step.bytes = bytes;
    schedule (delay, std::move (step));
  }

  void
  feed_after_on_link (std::chrono::milliseconds delay,
                      std::vector<std::uint8_t> const &bytes)
  {
    scripted_step_t step;
    step.kind = scripted_step_t::deliver_bytes;
    step.on_link = true;
    step.bytes = bytes;
    schedule (delay, std::move (step));
  }

  void
  empty_read_after (std::chrono::milliseconds delay)
  {
    scripted_step_t step;
    step.kind = scripted_step_t::end_read_empty;
    step.on_link = true;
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

  // A scheduled step came due (on the strand): its bytes become readable, the
  // next read ends empty, or the link goes down.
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
      // dropped; so are bytes that come after a hang-up.
      if (step.on_link && step.epoch != link_epoch_)
        return;
      switch (step.kind)
        {
        case scripted_step_t::deliver_bytes:
          if (!disconnected_)
            received_.insert (received_.end (), step.bytes.begin (),
                              step.bytes.end ());
          break;
        case scripted_step_t::end_read_empty:
          ++empty_reads_;
          break;
        case scripted_step_t::hang_up:
          disconnected_ = true;
          end_pending_writes (transport_errc::disconnected);
          break;
        default:
          break;
        }
      serve_reads ();
    }
  }

  void
  set_read_chunk (std::size_t bytes)
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    read_chunk_ = bytes;
  }

  void
  hold_writes ()
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    hold_writes_ = true;
  }

  // Held writes go on the strand, in order, one by one (an observer may hold
  // again between two of them).
  void
  release_writes ()
  {
    {
      std::lock_guard<std::mutex> const lock (mutex_);
      hold_writes_ = false;
      if (writes_.empty ())
        return;
    }
    release_step_t step
        = { std::static_pointer_cast<mock_stream_impl> (shared_from_this ()) };
    asio::post (strand (), std::move (step));
  }

  void
  complete_next_read_empty ()
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    ++empty_reads_;
    serve_reads ();
  }

  // The io_context is being destroyed: the pending reads, writes and open and
  // the observer die uncalled, after the lock is released (their destructors
  // may destroy the last owner of this stream).
  void
  drop_kept_handlers () LUMEX_NOEXCEPT override
  {
    std::deque<pending_read_t> reads;
    std::deque<pending_write_t> writes;
    status_handler_t open;
    observer_ptr_t observer;
    {
      std::lock_guard<std::mutex> const lock (mutex_);
      reads.swap (reads_);
      writes.swap (writes_);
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
  do_read_some (mutable_bytes_t buffer, io_handler_t handler) override
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    if (read_error_)
      {
        std::error_code const error = read_error_;
        read_error_ = std::error_code ();
        complete (std::move (handler), error, 0);
        return;
      }
    pending_read_t read = { buffer, std::move (handler) };
    reads_.push_back (std::move (read));
    serve_reads ();
  }

  void
  do_write_some (const_bytes_t data, io_handler_t handler) override
  {
    {
      std::lock_guard<std::mutex> const lock (mutex_);
      // On a hung-up link a write is not held: it fails (take_write).
      if (!disconnected_ && (hold_writes_ || !writes_.empty ()))
        {
          // Behind the held writes, so that they keep their order.
          pending_write_t held = { data, std::move (handler) };
          writes_.push_back (std::move (held));
          return;
        }
    }
    accept_write (data, std::move (handler));
  }

  void
  do_cancel () override
  {
    std::lock_guard<std::mutex> const lock (mutex_);
    end_pending_open ();
    end_pending_reads (transport_errc::cancelled);
    end_pending_writes (transport_errc::cancelled);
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
    // What nobody read is gone with the connection.
    received_.clear ();
    end_pending_open ();
    end_pending_reads (transport_errc::cancelled);
    end_pending_writes (transport_errc::cancelled);
  }

private:
  // What a scripted delivery does when its time comes.
  struct scripted_step_t
  {
    enum kind_t
    {
      deliver_bytes,
      end_read_empty,
      hang_up
    };

    kind_t kind = deliver_bytes;
    // Bound to the connection that was current when it was scheduled.
    bool on_link = false;
    std::size_t epoch = 0;
    std::vector<std::uint8_t> bytes;
  };

  using scheduled_t
      = detail::scheduled_deliveries<mock_stream_impl, scripted_step_t>;
  using observer_ptr_t = std::shared_ptr<write_observer_t const>;

  void
  schedule (std::chrono::milliseconds delay, scripted_step_t step)
  {
    std::shared_ptr<mock_stream_impl> const self
        = std::static_pointer_cast<mock_stream_impl> (shared_from_this ());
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

  struct pending_read_t
  {
    mutable_bytes_t buffer;
    io_handler_t handler;
  };

  struct pending_write_t
  {
    const_bytes_t data;
    io_handler_t handler;
  };

  // The posted step that lets the held writes go.
  struct release_step_t
  {
    std::shared_ptr<mock_stream_impl> impl;

    void
    operator() ()
    {
      impl->flush_writes ();
    }
  };

  // Takes one write (as it is, or from the held ones) under the lock, calls
  // the observer outside it. On the strand.
  void
  accept_write (const_bytes_t data, io_handler_t handler)
  {
    observer_ptr_t observer;
    std::vector<std::uint8_t> chunk;
    {
      std::lock_guard<std::mutex> const lock (mutex_);
      if (!take_write (data, std::move (handler), observer, chunk))
        return;
    }
    if (observer)
      (*observer) (chunk);
  }

  void
  flush_writes ()
  {
    for (;;)
      {
        observer_ptr_t observer;
        std::vector<std::uint8_t> chunk;
        {
          std::lock_guard<std::mutex> const lock (mutex_);
          if (hold_writes_ || writes_.empty ())
            return;
          pending_write_t held = std::move (writes_.front ());
          writes_.pop_front ();
          if (!take_write (held.data, std::move (held.handler), observer,
                           chunk))
            continue;
        }
        if (!observer)
          continue;
        try
          {
            (*observer) (chunk);
          }
        catch (...)
          {
            // The held writes that are left must not wait for ever: flush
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
      if (hold_writes_ || writes_.empty ())
        return;
    }
    release_step_t step
        = { std::static_pointer_cast<mock_stream_impl> (shared_from_this ()) };
    asio::post (strand (), std::move (step));
  }

  // Expects mutex_ held. Fails, or records the chunk and completes; true
  // when the write was accepted (the observer, if any, is returned with the
  // chunk to be called outside the lock).
  bool
  take_write (const_bytes_t data, io_handler_t handler,
              observer_ptr_t &observer, std::vector<std::uint8_t> &chunk)
  {
    if (disconnected_)
      {
        complete (std::move (handler),
                  make_error_code (transport_errc::disconnected), 0);
        return false;
      }
    if (write_error_)
      {
        std::error_code const error = write_error_;
        write_error_ = std::error_code ();
        complete (std::move (handler), error, 0);
        return false;
      }
    if (delayed_write_error_)
      {
        if (writes_before_failure_ == 0)
          {
            std::error_code const error = delayed_write_error_;
            delayed_write_error_ = std::error_code ();
            complete (std::move (handler), error, 0);
            return false;
          }
        --writes_before_failure_;
      }
    std::size_t const count = write_chunk_ == 0
                                  ? data.size ()
                                  : std::min (write_chunk_, data.size ());
    written_.insert (written_.end (), data.begin (), data.begin () + count);
    complete (std::move (handler), std::error_code (), count);
    if (observer_)
      {
        observer = observer_;
        chunk.assign (data.begin (), data.begin () + count);
      }
    return true;
  }

  // Expects mutex_ held: serves the pending reads in the order they started
  // while there is something to give them.
  void
  serve_reads ()
  {
    while (!reads_.empty ())
      {
        if (empty_reads_ > 0)
          {
            --empty_reads_;
            io_handler_t handler = std::move (reads_.front ().handler);
            reads_.pop_front ();
            complete (std::move (handler), std::error_code (), 0);
            continue;
          }
        if (!received_.empty ())
          {
            pending_read_t &front = reads_.front ();
            std::size_t count
                = std::min (front.buffer.size (), received_.size ());
            if (read_chunk_ != 0)
              count = std::min (count, read_chunk_);
            std::copy (received_.begin (),
                       received_.begin ()
                           + static_cast<std::ptrdiff_t> (count),
                       front.buffer.begin ());
            received_.erase (received_.begin (),
                             received_.begin ()
                                 + static_cast<std::ptrdiff_t> (count));
            io_handler_t handler = std::move (front.handler);
            reads_.pop_front ();
            complete (std::move (handler), std::error_code (), count);
            continue;
          }
        if (disconnected_)
          end_pending_reads (transport_errc::disconnected);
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
  end_pending_reads (transport_errc reason)
  {
    while (!reads_.empty ())
      {
        io_handler_t handler = std::move (reads_.front ().handler);
        reads_.pop_front ();
        complete (std::move (handler), make_error_code (reason), 0);
      }
  }

  void
  end_pending_writes (transport_errc reason)
  {
    while (!writes_.empty ())
      {
        io_handler_t handler = std::move (writes_.front ().handler);
        writes_.pop_front ();
        complete (std::move (handler), make_error_code (reason), 0);
      }
  }

  mutable std::mutex mutex_;
  timing::timer_source timers_;
  std::atomic<bool> script_enlisted_;
  std::deque<std::uint8_t> received_;
  std::vector<std::uint8_t> written_;
  std::deque<pending_read_t> reads_;
  std::deque<pending_write_t> writes_;
  scheduled_t scheduled_;
  observer_ptr_t observer_;
  std::function<void ()> cancel_on_close_;
  status_handler_t pending_open_;
  bool has_pending_open_ = false;
  bool hold_open_ = false;
  bool hold_writes_ = false;
  bool disconnected_ = false;
  std::size_t write_chunk_ = 0;
  std::size_t read_chunk_ = 0;
  std::size_t empty_reads_ = 0;
  std::size_t open_count_ = 0;
  // Bumped by every open and every close: what a bound step waits for.
  std::size_t link_epoch_ = 0;
  std::error_code open_error_;
  std::error_code open_fail_error_;
  timing::time_point_t open_fail_until_;
  std::error_code read_error_;
  std::error_code write_error_;
  std::error_code delayed_write_error_;
  std::size_t writes_before_failure_ = 0;
};

// A dedicated mock can observe actual read and close requests on its
// strand. A write observer alone would miss both, and all failed writes.
class exchange_replay::stream_mock final : public mock_stream_impl
{
public:
  stream_mock (executor_type const &executor, exchange_replay const &replay)
      : mock_stream_impl (executor, mock_options_t ()), replay_ (replay)
  {
  }
  ~stream_mock () override = default;
  stream_mock (stream_mock const &) = delete;
  stream_mock &operator= (stream_mock const &) = delete;
  stream_mock (stream_mock &&) = delete;
  stream_mock &operator= (stream_mock &&) = delete;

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
    mock_stream_impl::do_open (std::move (handler));
  }

  void
  do_read_some (mutable_bytes_t buffer, io_handler_t handler) override
  {
    auto const step = replay_.next (exchange_kind::read, buffer.size ());
    if (step.error)
      {
        // The ordinary mock can only fail with zero bytes. A recorded
        // partial read returns both its prefix and its original error.
        if (!step.bytes.empty ())
          std::copy (step.bytes.begin (), step.bytes.end (), buffer.begin ());
        finish_error (step, std::move (handler));
        return;
      }
    if (step.bytes.empty ())
      complete_next_read_empty ();
    else
      feed (step.bytes);
    mock_stream_impl::do_read_some (buffer, std::move (handler));
  }

  void
  do_write_some (const_bytes_t data, io_handler_t handler) override
  {
    auto const step = replay_.next (exchange_kind::write, data.size (), data);
    if (step.error)
      {
        finish_error (step, std::move (handler));
        return;
      }
    if (!step.count)
      {
        complete (std::move (handler), {}, 0);
        return;
      }
    mock_stream_impl::do_write_some (data.first (step.count),
                                     std::move (handler));
  }

  void
  finish_error (step_t const &step, io_handler_t handler)
  {
    if (error::is_transport_error (step.error, transport_errc::disconnected))
      disconnect ();
    complete (std::move (handler), step.error, step.count);
  }

  void
  do_close () override
  {
    replay_.next (exchange_kind::close);
    mock_stream_impl::do_close ();
  }

  exchange_replay replay_;
};

stream::byte_stream
exchange_replay::make_stream (executor_type const &executor)
{
  auto mock = std::make_shared<stream_mock> (executor, *this);
  attach (exchange_medium::stream);
  return stream::byte_stream (std::move (mock));
}

mock_stream_control::mock_stream_control (
    std::shared_ptr<mock_stream_impl> impl)
    : impl_ (std::move (impl))
{
}

asio::strand<executor_type>
mock_stream_control::get_strand () const
{
  return impl_->strand ();
}

void
mock_stream_control::cancel_on_close (std::function<void ()> cancel)
{
  impl_->cancel_on_close (std::move (cancel));
}

std::size_t
mock_stream_control::current_open () const
{
  return impl_->is_open () ? impl_->open_count () : 0;
}

void
mock_stream_control::feed (std::vector<std::uint8_t> const &bytes)
{
  impl_->feed (bytes);
}

void
mock_stream_control::fail_open (std::error_code error)
{
  impl_->fail_open (error);
}

void
mock_stream_control::hold_next_open ()
{
  impl_->hold_next_open ();
}

void
mock_stream_control::fail_next_read (std::error_code error)
{
  impl_->fail_next_read (error);
}

void
mock_stream_control::fail_next_write (std::error_code error)
{
  impl_->fail_next_write (error);
}

void
mock_stream_control::fail_write_after (std::size_t writes,
                                       std::error_code error)
{
  impl_->fail_write_after (writes, error);
}

void
mock_stream_control::disconnect ()
{
  impl_->disconnect ();
}

void
mock_stream_control::set_write_chunk (std::size_t bytes)
{
  impl_->set_write_chunk (bytes);
}

std::vector<std::uint8_t>
mock_stream_control::written () const
{
  return impl_->written ();
}

std::size_t
mock_stream_control::open_count () const
{
  return impl_->open_count ();
}

void
mock_stream_control::on_write (write_observer_t observer)
{
  impl_->on_write (std::move (observer));
}

void
mock_stream_control::feed_after (std::chrono::milliseconds delay,
                                 std::vector<std::uint8_t> const &bytes)
{
  impl_->feed_after (delay, bytes);
}

void
mock_stream_control::feed_after_on_link (
    std::chrono::milliseconds delay, std::vector<std::uint8_t> const &bytes)
{
  impl_->feed_after_on_link (delay, bytes);
}

void
mock_stream_control::empty_read_after (std::chrono::milliseconds delay)
{
  impl_->empty_read_after (delay);
}

void
mock_stream_control::disconnect_after (std::chrono::milliseconds delay)
{
  impl_->disconnect_after (delay);
}

void
mock_stream_control::fail_opens_for (std::chrono::milliseconds duration,
                                     std::error_code error)
{
  impl_->fail_opens_for (duration, error);
}

void
mock_stream_control::set_read_chunk (std::size_t bytes)
{
  impl_->set_read_chunk (bytes);
}

void
mock_stream_control::hold_writes ()
{
  impl_->hold_writes ();
}

void
mock_stream_control::release_writes ()
{
  impl_->release_writes ();
}

void
mock_stream_control::complete_next_read_empty ()
{
  impl_->complete_next_read_empty ();
}

mock_stream
make_mock_stream (executor_type const &executor, mock_options_t const &options)
{
  std::shared_ptr<mock_stream_impl> const impl
      = std::make_shared<mock_stream_impl> (executor, options);
  mock_stream result
      = { stream::byte_stream (impl), mock_stream_control (impl) };
  return result;
}

mock_stream
make_mock_stream (executor_type const &executor, std::string const &name)
{
  mock_options_t options;
  options.name = name;
  return make_mock_stream (executor, options);
}
} // namespace testing
} // namespace transport
} // namespace applied
} // namespace lumex

#if defined(__clang__)
#pragma clang diagnostic pop
#endif
