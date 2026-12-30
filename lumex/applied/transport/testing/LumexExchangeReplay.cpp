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
#include <cstddef>
#include <cstdint>
#include <locale>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>

#include "lumex/applied/transport/error/LumexTransportErrc.hpp"
#include "lumex/applied/transport/testing/LumexExchangeInspection.hpp"
#include "lumex/applied/transport/testing/LumexExchangeRecorder.hpp"
#include "lumex/applied/transport/testing/LumexExchangeReplay.hpp"
#include "lumex/applied/transport/testing/detail/LumexExchangeValidation.hpp"
#include "lumex/core/utility/attr/LumexAttributes.hpp"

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
using status = exchange_replay_status;
using kind = exchange_kind;

// A rejected event may carry an unrecognized operation code.
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wcovered-switch-default"
#endif

char const *
direction (kind operation)
{
  switch (operation)
    {
    case kind::open:
      return "open";
    case kind::close:
      return "close";
    case kind::read:
      return "read";
    case kind::write:
      return "write";
    default:
      return "unknown";
    }
}

#if defined(__clang__)
#pragma clang diagnostic pop
#endif

// Never include payloads or invoke a caller-provided error message.
LUMEX_ATTRIBUTE_NORETURN void
reject (std::size_t sequence, exchange_event_t const &event,
        char const *reason)
{
  std::ostringstream out;
  out.imbue (std::locale::classic ());
  out << "event=" << sequence << " link=" << event.link
      << " t_us=" << event.elapsed_us << " " << direction (event.kind)
      << " bytes=" << event.transferred << ": " << reason;
  throw std::invalid_argument (out.str ());
}

void
validate_replay (exchange_trace_t const &trace)
{
  if (trace.medium != exchange_medium::stream
      && trace.medium != exchange_medium::datagram)
    throw std::invalid_argument ("Unknown exchange medium");
  if (trace.events.size () > KEXCHANGE_MAX_EVENTS)
    throw std::invalid_argument ("Too many exchange events");
  std::uint64_t link = 0, previous = 0;
  std::size_t index = 0, remaining = KEXCHANGE_MAX_PAYLOAD_BYTES;
  bool open = false;
  bool disconnected = false;
  for (auto const &event : trace.events)
    {
      auto const issue = exchange_detail::event_issue (
          event, trace.medium, previous, index, remaining);
      ++index;
      if (issue)
        reject (index, event, issue);
      previous = event.elapsed_us;
      if (event.kind == kind::open)
        {
          if (open)
            reject (index, event, "already open");
          if (event.link != ++link)
            reject (index, event, "unexpected connection");
          open = !event.error;
          disconnected = false;
          continue;
        }
      if (event.link != link)
        reject (index, event, "unexpected connection");
      if (event.kind == kind::close)
        {
          if ((!open && !disconnected) || event.error)
            reject (index, event, "invalid close");
          open = false;
          disconnected = false;
          continue;
        }
      if (!open)
        reject (index, event, "connection closed");
      if (event.payload != exchange_payload::copied)
        reject (index, event,
                event.payload == exchange_payload::redacted
                    ? "payload redacted"
                    : "payload omitted");
      if (trace.medium == exchange_medium::datagram
          && (event.partial || (event.error && !event.bytes.empty ())))
        reject (index, event, "partial or failed datagram with data");
      if (error::is_transport_error (event.error,
                                     error::transport_errc::disconnected))
        {
          open = false;
          disconnected = true;
        }
    }
  if (trace.dropped || open)
    {
      std::ostringstream out;
      out.imbue (std::locale::classic ());
      out << "event=" << index + 1;
      if (trace.dropped)
        out << " dropped=" << trace.dropped;
      else
        out << " link=" << link << " missing close";
      throw std::invalid_argument (out.str ());
    }
  if (!index)
    throw std::invalid_argument ("Empty exchange");
}
} // namespace

std::string
inspect_exchange (exchange_bytes_t input)
{
  exchange_trace_t trace;
  exchange_detail::decode_context_t context;
  if (auto issue = exchange_detail::decode (input, trace, context))
    {
      std::ostringstream out;
      out.imbue (std::locale::classic ());
      if (context.number)
        out << "event=" << context.number << ' ';
      if (context.offset < input.size ())
        out << "offset=" << context.offset << ' ';
      if (context.has_header)
        {
          auto const &event = context.header;
          out << "link=" << event.link << " t_us=" << event.elapsed_us << " "
              << direction (event.kind) << " bytes=" << event.transferred
              << ": ";
        }
      out << issue;
      return out.str ();
    }
  try
    {
      validate_replay (trace);
      return {};
    }
  catch (std::invalid_argument const &error)
    {
      return error.what ();
    }
}

// The cursor only owns the recording. It has no reference back to either
// mock, its executor, the user's completion handlers or their buffers.
class exchange_replay::cursor
{
public:
  explicit cursor (exchange_trace_t const &trace) : trace_ (trace)
  {
    // A transport category may belong to the binary that supplied the
    // snapshot. Keep only local categories before taking the cursor lock.
    for (auto &event : trace_.events)
      {
        if (!event.error)
          event.error.clear ();
        else if (event.error.category () != std::system_category ()
                 && event.error.category () != std::generic_category ())
          event.error = std::error_code (event.error.value (),
                                         error::transport_category ());
      }
  }
  ~cursor () = default;
  cursor (cursor const &) = delete;
  cursor &operator= (cursor const &) = delete;
  cursor (cursor &&) = delete;
  cursor &operator= (cursor &&) = delete;

  void
  attach (exchange_medium medium)
  {
    std::lock_guard<std::mutex> guard (mutex_);
    if (attached_ || medium != trace_.medium)
      throw std::logic_error (
          "Replay transport already created or wrong medium");
    attached_ = true;
  }

  exchange_replay_result_t
  result () const
  {
    std::lock_guard<std::mutex> guard (mutex_);
    if (failure_.status != status::pending)
      return failure_;
    return position ();
  }

  step_t
  next (exchange_kind operation, std::size_t size, exchange_bytes_t data,
        std::uint8_t report_id)
  {
    std::lock_guard<std::mutex> guard (mutex_);
    if (failure_.status != status::pending)
      return rejected ();

    // Transport destructors post a close even after an explicit close.
    if (operation == kind::close && !open_ && !expects (kind::close))
      return {};
    if (!expects (operation))
      return fail (status::unexpected_event, operation);
    if (operation == kind::open || operation == kind::close)
      {
        step_t step;
        step.error = current ().error;
        advance ();
        open_ = operation == kind::open && !step.error;
        return step;
      }
    step_t step = trace_.medium == exchange_medium::datagram
                      ? message (operation, data, report_id)
                      : stream_step (operation, size, data);
    if (step.error == error::transport_errc::disconnected)
      open_ = false;
    return step;
  }

private:
  exchange_event_t const &
  current () const
  {
    return trace_.events[index_];
  }

  bool
  expects (exchange_kind operation) const
  {
    return index_ < trace_.events.size () && current ().kind == operation;
  }

  exchange_replay_result_t
  position () const
  {
    exchange_replay_result_t result;
    bool const end = index_ == trace_.events.size ();
    auto const &event = end ? trace_.events.back () : current ();
    result.status = end ? status::complete : status::pending;
    result.sequence = index_ + 1;
    result.link = event.link;
    result.elapsed_us = event.elapsed_us;
    result.expected = event.kind;
    result.offset = offset_;
    return result;
  }

  void
  advance ()
  {
    ++index_;
    offset_ = 0;
  }

  static step_t
  rejected ()
  {
    step_t step;
    step.error = std::make_error_code (std::errc::protocol_error);
    return step;
  }

  step_t
  fail (status reason, exchange_kind operation)
  {
    failure_ = position ();
    failure_.status = reason;
    failure_.actual = operation;
    return rejected ();
  }

  bool
  compare (exchange_bytes_t data, std::size_t start, std::size_t count)
  {
    auto const &bytes = current ().bytes;
    for (std::size_t i = 0; i < count; ++i, ++offset_)
      if (bytes[offset_] != data[start + i])
        return false;
    return true;
  }

  step_t
  message (exchange_kind operation, exchange_bytes_t data,
           std::uint8_t report_id)
  {
    auto const &event = current ();
    step_t step;
    step.report_id = event.report_id;
    step.error = event.error;
    if (operation == kind::read)
      step.bytes = event.bytes;
    else
      {
        if (report_id != event.report_id)
          {
            step = fail (status::report_mismatch, operation);
            return step;
          }
        // An unsuccessful send transferred no message. The attempted
        // payload is outside the recording.
        if (!step.error)
          {
            if (!compare (data, 0,
                          (std::min)(event.bytes.size (), data.size ())))
              {
                step = fail (status::byte_mismatch, operation);
                return step;
              }
            if (event.bytes.size () != data.size ())
              {
                step = fail (status::length_mismatch, operation);
                return step;
              }
          }
      }
    advance ();
    return step;
  }

  step_t
  stream_step (exchange_kind operation, std::size_t size,
               exchange_bytes_t data)
  {
    step_t step;
    do
      {
        auto const &event = current ();
        // A separate error or empty completion belongs to the next call.
        if (step.count && (event.error || event.bytes.empty ()))
          break;
        // A short transfer of zero bytes still had a nonempty buffer.
        if ((!size && (event.partial || !event.bytes.empty ()))
            || (operation == kind::write && size && !event.error
                && !event.partial && event.bytes.empty ()))
          {
            step = fail (status::length_mismatch, operation);
            break;
          }

        auto const count
            = (std::min)(size - step.count, event.bytes.size () - offset_);
        if (operation == kind::write)
          {
            if (!compare (data, step.count, count))
              {
                step = fail (status::byte_mismatch, operation);
                break;
              }
          }
        else
          {
            for (std::size_t i = 0; i < count; ++i)
              step.bytes.push_back (event.bytes[offset_++]);
          }
        step.count += count;
        if (offset_ != event.bytes.size ())
          break;
        step.error = event.error;
        if (operation == kind::write && step.count < size && !step.error
            && !event.partial
            && (index_ + 1 == trace_.events.size ()
                || trace_.events[index_ + 1].kind != kind::write))
          {
            step = fail (status::length_mismatch, operation);
            break;
          }
        advance ();
        if (step.error || event.partial || event.bytes.empty ())
          break;
      }
    while (step.count < size && expects (operation));
    return step;
  }

  exchange_trace_t trace_;
  mutable std::mutex mutex_;
  exchange_replay_result_t failure_;
  std::size_t index_ = 0;
  std::size_t offset_ = 0;
  bool attached_ = false;
  bool open_ = false;
};

exchange_replay::exchange_replay (exchange_trace_t const &trace)
{
  validate_replay (trace);
  cursor_ = std::make_shared<cursor> (trace);
}

void
exchange_replay::attach (exchange_medium medium)
{
  cursor_->attach (medium);
}

exchange_replay::step_t
exchange_replay::next (exchange_kind operation, std::size_t size,
                       exchange_bytes_t data, std::uint8_t report_id)
{
  return cursor_->next (operation, size, data, report_id);
}

exchange_replay_result_t
exchange_replay::result () const
{
  return cursor_->result ();
}
} // namespace testing
} // namespace transport
} // namespace applied
} // namespace lumex

#if defined(__clang__)
#pragma clang diagnostic pop
#endif
