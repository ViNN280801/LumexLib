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
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <memory>
#include <stdexcept>
#include <system_error>
#include <utility>
#include <vector>

#include "lumex/applied/transport/datagram/LumexMessageTransport.hpp"
#include "lumex/applied/transport/detail/LumexAsio.hpp"
#include "lumex/applied/transport/error/LumexTransportErrc.hpp"
#include "lumex/applied/transport/stream/LumexByteStream.hpp"
#include "lumex/applied/transport/stream/LumexStreamTypes.hpp"
#include "lumex/applied/transport/testing/LumexExchangeRecorder.hpp"
#include "lumex/applied/transport/testing/LumexExchangeReplay.hpp"
#include "lumex/applied/transport/testing/LumexPacedReplay.hpp"
#include "lumex/applied/transport/timing/LumexTimerSource.hpp"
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
namespace testing
{
namespace
{
using kind = exchange_kind;
using timing::time_point_t;

// Split the positive speed into an integer divisor and a binary exponent.
// Keeping the remainder until the last step preserves a fractional tick
// even when the timestamp itself needs more significant bits than a double.
std::chrono::nanoseconds
scaled_delay (std::uint64_t elapsed_us, double speed)
{
  using ticks = std::chrono::nanoseconds;
  if (!elapsed_us)
    return ticks::zero ();

  int const bits = std::numeric_limits<double>::digits;
  static_assert (
      std::numeric_limits<double>::radix == 2 && bits >= 11 && bits <= 54,
      "Replay requires a binary double with 11 to 54 bits of precision");
  int exponent = 0;
  double const fraction = std::frexp (speed, &exponent);
  auto const divisor
      = static_cast<std::uint64_t> (std::ldexp (fraction, bits));
  int shift = bits - exponent;

  // Divide first. Both components fit after conversion from microseconds
  // to nanoseconds because the normalized divisor has at least 11 bits
  // and the remainder has at most 54.
  std::uint64_t remainder = (elapsed_us % divisor) * 1000;
  std::uint64_t whole = (elapsed_us / divisor) * 1000 + remainder / divisor;
  remainder %= divisor;
  auto const limit = static_cast<std::uint64_t> ((ticks::max)().count ());

  // Long division adds one quotient bit per shift. In the other direction
  // only the presence of discarded bits matters for the final rounding.
  while (shift > 0)
    {
      if (whole > limit / 2)
        throw std::overflow_error ("Replay delay out of range");
      whole *= 2;
      remainder *= 2;
      if (remainder >= divisor)
        {
          remainder -= divisor;
          ++whole;
        }
      --shift;
    }
  while (shift < 0 && whole)
    {
      remainder |= whole & 1u;
      whole >>= 1;
      ++shift;
    }
  if (remainder)
    ++whole;
  if (whole > limit)
    throw std::overflow_error ("Replay delay out of range");
  return ticks (static_cast<ticks::rep> (whole));
}

struct boundary_t
{
  time_point_t due;
  std::size_t bytes;
  bool split;
};

struct stream_op_t
{
  kind operation;
  status_handler_t opened;
  io_handler_t transfer;
  mutable_bytes_t buffer;
  const_bytes_t data;
};

struct datagram_op_t
{
  kind operation;
  status_handler_t opened;
  status_handler_t sent;
  datagram::message_handler_t received;
  datagram::message_t message;
};
} // namespace

class paced_replay::state
{
public:
  template <typename Base, typename Mock, typename Operation> class endpoint;
  class paced_stream;
  class paced_datagram;

  state (exchange_trace_t const &trace, timing::timer_source const &source,
         double speed)
      : clock (source), origin (source.now ()), rate (speed), replay (trace)
  {
    if (!std::isfinite (rate) || rate <= 0)
      throw std::invalid_argument ("Invalid replay speed");

    // One linear pass stores only timing and chunk boundaries. The strict
    // cursor remains the sole owner of the copied payload and the position.
    boundaries.reserve (trace.events.size ());
    for (std::size_t i = 0; i < trace.events.size (); ++i)
      {
        auto const &event = trace.events[i];
        bool const split
            = event.kind == kind::read
              || (event.kind == kind::write && i + 1 < trace.events.size ()
                  && trace.events[i + 1].kind == kind::write);
        boundaries.push_back (
            { at (event.elapsed_us), event.bytes.size (), split });
      }
  }
  ~state () = default;
  state (state const &) = delete;
  state &operator= (state const &) = delete;
  state (state &&) = delete;
  state &operator= (state &&) = delete;

  time_point_t
  at (std::uint64_t elapsed_us) const
  {
    auto const delay = scaled_delay (elapsed_us, rate);
    if (origin > (time_point_t::max)() - delay)
      throw std::overflow_error ("Replay deadline out of range");
    return origin + delay;
  }

  timing::timer_source const clock;
  time_point_t const origin;
  double const rate;
  exchange_replay replay;
  std::vector<boundary_t> boundaries;
};

// Only the outer strand drives this queue. The private context runs just
// the immediate strict mock and its forwarding handlers. Polling it makes
// advancing the cursor and settling an operation one strand step. It never
// runs a client handler or waits for the clock.
template <typename Base, typename Mock, typename Operation>
class paced_replay::state::endpoint : public Base
{
public:
  endpoint (executor_type const &executor, std::shared_ptr<state> const &plan,
            Mock (exchange_replay::*make) (executor_type const &))
      : Base (executor, "paced replay"), plan_ (plan),
        timer_ (plan->clock.make_timer (this->strand ())),
        mock_ ((plan->replay.*make) (context_.get_executor ()))
  {
  }
  ~endpoint () override = default;
  endpoint (endpoint const &) = delete;
  endpoint &operator= (endpoint const &) = delete;
  endpoint (endpoint &&) = delete;
  endpoint &operator= (endpoint &&) = delete;

  void
  drop_kept_handlers () LUMEX_NOEXCEPT override
  {
    pending_.clear ();
  }

protected:
  using request = std::shared_ptr<Operation>;

  void
  submit (request const &op)
  {
    pending_.push_back (op);
    if (pending_.size () == 1)
      pump ();
  }

  Mock &
  mock ()
  {
    return mock_;
  }

private:
  virtual void transfer (request const &op, std::size_t limit,
                         std::error_code error)
      = 0;

  void
  do_open (status_handler_t handler) override
  {
    auto op = std::make_shared<Operation> ();
    op->operation = kind::open;
    op->opened = std::move (handler);
    submit (op);
  }

  void
  do_cancel () override
  {
    ++generation_;
    timer_.cancel ();
    abort_pending (error::transport_errc::cancelled);
  }

  void
  do_close () override
  {
    do_cancel ();
    mock_.close ();
    drain ();
  }

  void
  abort_pending (std::error_code error)
  {
    while (!pending_.empty ())
      {
        auto const &op = pending_.front ();
        if (op->operation == kind::open)
          this->complete (std::move (op->opened), error);
        else
          transfer (op, 0, error);
        pending_.pop_front ();
      }
  }

  void
  wait (time_point_t due)
  {
    auto const ticket = ++generation_;
    std::weak_ptr<endpoint> const owner
        = std::static_pointer_cast<endpoint> (this->shared_from_this ());
    timer_.async_wait_until (due,
                             [owner, ticket] (std::error_code error)
                               {
                                 auto self = owner.lock ();
                                 if (!self || self->generation_ != ticket)
                                   return;
                                 if (error)
                                   self->abort_pending (error);
                                 else
                                   self->pump ();
                               });
  }

  void
  pump ()
  {
    while (!pending_.empty ())
      {
        auto const op = pending_.front ();
        auto const position = plan_->replay.result ();
        auto limit = (std::numeric_limits<std::size_t>::max) ();
        if (position.status == exchange_replay_status::pending
            && position.expected == op->operation)
          {
            auto const &boundary = plan_->boundaries[static_cast<std::size_t> (
                position.sequence - 1)];
            if (timer_.now () < boundary.due)
              {
                wait (boundary.due);
                return;
              }
            // A recorded empty or zero-byte partial completion still
            // needs the caller's original buffer length for validation.
            if (boundary.split && boundary.bytes > position.offset)
              limit = boundary.bytes - position.offset;
          }

        if (op->operation == kind::open)
          mock_.async_open (
              [this, op] (std::error_code error)
                {
                  this->set_open (!error);
                  this->complete (std::move (op->opened), error);
                });
        else
          transfer (op, limit, {});
        drain ();
        pending_.pop_front ();
      }
  }

  void
  drain ()
  {
    if (context_.stopped ())
      context_.restart ();
    context_.poll ();
  }

  std::shared_ptr<state> plan_;
  timing::timer timer_;
  std::uint64_t generation_ = 0;
  std::deque<request> pending_;
  asio::io_context context_;
  Mock mock_;
};

class paced_replay::state::paced_stream final
    : public endpoint<stream::stream_impl, stream::byte_stream, stream_op_t>
{
public:
  paced_stream (executor_type const &executor,
                std::shared_ptr<state> const &plan)
      : endpoint (executor, plan, &exchange_replay::make_stream)
  {
  }
  ~paced_stream () override = default;
  paced_stream (paced_stream const &) = delete;
  paced_stream &operator= (paced_stream const &) = delete;
  paced_stream (paced_stream &&) = delete;
  paced_stream &operator= (paced_stream &&) = delete;

private:
  void
  do_read_some (mutable_bytes_t buffer, io_handler_t handler) override
  {
    auto op = std::make_shared<stream_op_t> ();
    op->operation = kind::read;
    op->buffer = buffer;
    op->transfer = std::move (handler);
    submit (op);
  }

  void
  do_write_some (const_bytes_t data, io_handler_t handler) override
  {
    auto op = std::make_shared<stream_op_t> ();
    op->operation = kind::write;
    op->data = data;
    op->transfer = std::move (handler);
    submit (op);
  }

  void
  transfer (request const &op, std::size_t limit,
            std::error_code error) override
  {
    auto const done = [this, op] (std::error_code result, std::size_t bytes)
      { complete (std::move (op->transfer), result, bytes); };
    if (error)
      done (error, 0);
    else if (op->operation == kind::read)
      mock ().async_read_some (
          op->buffer.first ((std::min)(limit, op->buffer.size ())), done);
    else
      mock ().async_write_some (
          op->data.first ((std::min)(limit, op->data.size ())), done);
  }
};

class paced_replay::state::paced_datagram final
    : public endpoint<datagram::message_impl, datagram::message_transport,
                      datagram_op_t>
{
public:
  paced_datagram (executor_type const &executor,
                  std::shared_ptr<state> const &plan)
      : endpoint (executor, plan, &exchange_replay::make_datagram)
  {
  }
  ~paced_datagram () override = default;
  paced_datagram (paced_datagram const &) = delete;
  paced_datagram &operator= (paced_datagram const &) = delete;
  paced_datagram (paced_datagram &&) = delete;
  paced_datagram &operator= (paced_datagram &&) = delete;

private:
  void
  do_receive (datagram::message_handler_t handler) override
  {
    auto op = std::make_shared<datagram_op_t> ();
    op->operation = kind::read;
    op->received = std::move (handler);
    submit (op);
  }

  void
  do_send (datagram::message_t message, status_handler_t handler) override
  {
    auto op = std::make_shared<datagram_op_t> ();
    op->operation = kind::write;
    op->message = std::move (message);
    op->sent = std::move (handler);
    submit (op);
  }

  void
  transfer (request const &op, std::size_t, std::error_code error) override
  {
    if (op->operation == kind::read)
      {
        if (error)
          complete (std::move (op->received), error, {});
        else
          mock ().async_receive (
              [this, op] (std::error_code result, datagram::message_t message)
                {
                  complete (std::move (op->received), result,
                            std::move (message));
                });
      }
    else if (error)
      complete (std::move (op->sent), error);
    else
      mock ().async_send (std::move (op->message),
                          [this, op] (std::error_code result)
                            { complete (std::move (op->sent), result); });
  }
};

paced_replay::paced_replay (exchange_trace_t const &trace,
                            timing::timer_source const &source, double speed)
    : state_ (std::make_shared<state> (trace, source, speed))
{
}

timing::time_point_t
paced_replay::at (std::uint64_t elapsed_us) const
{
  return state_->at (elapsed_us);
}

stream::byte_stream
paced_replay::make_stream (executor_type const &executor)
{
  return stream::byte_stream (
      std::make_shared<state::paced_stream> (executor, state_));
}

datagram::message_transport
paced_replay::make_datagram (executor_type const &executor)
{
  return datagram::message_transport (
      std::make_shared<state::paced_datagram> (executor, state_));
}

exchange_replay_result_t
paced_replay::result () const
{
  return state_->replay.result ();
}
} // namespace testing
} // namespace transport
} // namespace applied
} // namespace lumex

#if defined(__clang__)
#pragma clang diagnostic pop
#endif
