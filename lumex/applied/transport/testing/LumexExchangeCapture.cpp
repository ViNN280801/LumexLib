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
#include <memory>
#include <mutex>
#include <new>
#include <stdexcept>
#include <system_error>
#include <vector>

#include "lumex/applied/transport/datagram/LumexMessageTransport.hpp"
#include "lumex/applied/transport/stream/LumexByteStream.hpp"
#include "lumex/applied/transport/testing/LumexExchangeCapture.hpp"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpadded"
#if __has_warning("-Wthread-safety-negative")
#pragma clang diagnostic ignored "-Wthread-safety-negative"
#endif
#endif

namespace lumex
{
namespace applied
{
namespace transport
{
namespace testing
{
class capture_state : public detail::capture_source_t,
                      public std::enable_shared_from_this<capture_state>
{
  using clock_type = std::chrono::steady_clock;
  using kind = detail::capture_kind;

  struct operation_t : detail::capture_operation_t
  {
    std::weak_ptr<capture_state> owner;
    exchange_event_t event;
    const_bytes_t buffer;
    std::size_t staged = 0;
    int id = -1;

    void
    release (capture_state &state) LUMEX_NOEXCEPT
    {
      if (staged)
        {
          state.pending_.fetch_sub (staged, std::memory_order_relaxed);
          staged = 0;
        }
    }

    ~operation_t () override
    {
      // A context can discard a handler without calling it.
      if (staged)
        if (auto state = owner.lock ())
          release (*state);
    }

    void
    finish (std::error_code error, std::size_t count, const_bytes_t payload,
            int report_id) LUMEX_NOEXCEPT override
    {
      auto state = owner.lock ();
      if (!state)
        return;
      if (id >= 0)
        {
          // A send transfers the entire message or nothing. Preserve the
          // report ID even when no payload made it to the device.
          report_id = id;
          if (error)
            {
              event.transferred = 0;
              event.payload = exchange_payload::omitted;
              std::vector<std::uint8_t> ().swap (event.bytes);
            }
        }
      else if (report_id >= 0)
        event.transferred = payload.size ();
      else if (event.kind == exchange_kind::read
               || event.kind == exchange_kind::write)
        {
          if (count > buffer.size ())
            {
              state->recorder_.reject (state->attached_);
              return;
            }
          event.transferred = count;
          event.partial = count < buffer.size ();
          payload = buffer.first (count);
        }

      auto const elapsed = clock_type::now () - state->origin_;
      event.elapsed_us = static_cast<std::uint64_t> (
          std::chrono::duration_cast<std::chrono::microseconds> (elapsed)
              .count ());
      state->recorder_.store (event, payload, error, report_id,
                              &state->attached_);
      // A send handler can immediately start another send.
      release (*state);
    }
  };

public:
  capture_state (exchange_medium medium, exchange_options_t const &options,
                 bool open)
      : recorder_ (medium, options), origin_ (clock_type::now ()),
        link_ (open ? 1u : 0u)
  {
  }

  // The device slot serializes initiation. Never retain a pointer into
  // a send. Read and write buffers are valid until their handlers run.
  detail::capture_ptr
  start (kind action, const_bytes_t buffer,
         int report_id) LUMEX_NOEXCEPT override
  {
    try
      {
        auto op = std::make_shared<operation_t> ();
        op->owner = shared_from_this ();
        if (action == kind::open)
          {
            ++link_;
            op->event.kind = exchange_kind::open;
          }
        else if (action == kind::close)
          op->event.kind = exchange_kind::close;
        else
          {
            op->event.kind = action == kind::read || action == kind::receive
                                 ? exchange_kind::read
                                 : exchange_kind::write;
            if (action == kind::send)
              {
                op->id = report_id;
                op->event.transferred = buffer.size ();
                auto const limit = recorder_.options_.max_payload_bytes;
                if (buffer.size ()
                    <= limit - pending_.load (std::memory_order_relaxed))
                  {
                    recorder_.stage_send (op->event, buffer);
                    op->staged = op->event.bytes.size ();
                    pending_.fetch_add (op->staged, std::memory_order_relaxed);
                  }
              }
            else
              op->buffer = buffer;
          }
        op->event.link = link_ ? link_ : 1;
        return op;
      }
    catch (std::bad_alloc const &)
      {
        recorder_.reject (attached_);
        return {};
      }
  }

  void
  stop ()
  {
    std::lock_guard<std::mutex> guard (recorder_.mutex_);
    attached_ = false;
  }

  exchange_trace_t
  snapshot () const
  {
    return recorder_.snapshot ();
  }

private:
  exchange_recorder recorder_;
  clock_type::time_point const origin_;
  std::uint64_t link_;
  std::atomic<std::size_t> pending_{ 0 };
  bool attached_ = true;
};

exchange_capture::exchange_capture (stream::byte_stream &device,
                                    exchange_options_t const &options)
    : state_ (std::make_shared<capture_state> (exchange_medium::stream,
                                               options, device.is_open ()))
{
  if (!device.impl ())
    throw std::invalid_argument ("Empty byte stream");
  if (options.enabled)
    {
      std::shared_ptr<detail::capture_slot> slot (device.impl (),
                                                  &device.impl ()->capture_);
      slot->attach (state_);
      slot_ = slot;
    }
}

exchange_capture::exchange_capture (datagram::message_transport &device,
                                    exchange_options_t const &options)
    : state_ (std::make_shared<capture_state> (exchange_medium::datagram,
                                               options, device.is_open ()))
{
  if (!device.impl ())
    throw std::invalid_argument ("Empty message transport");
  if (options.enabled)
    {
      std::shared_ptr<detail::capture_slot> slot (device.impl (),
                                                  &device.impl ()->capture_);
      slot->attach (state_);
      slot_ = slot;
    }
}

exchange_capture::~exchange_capture () { detach (); }

void
exchange_capture::detach ()
{
  if (auto slot = slot_.lock ())
    slot->detach (state_);
  state_->stop ();
}

exchange_trace_t
exchange_capture::snapshot () const
{
  return state_->snapshot ();
}
} // namespace testing
} // namespace transport
} // namespace applied
} // namespace lumex

#if defined(__clang__)
#pragma clang diagnostic pop
#endif
