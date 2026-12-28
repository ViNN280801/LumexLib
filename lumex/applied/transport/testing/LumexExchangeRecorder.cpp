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
#include <limits>
#include <mutex>
#include <new>
#include <stdexcept>
#include <system_error>
#include <utility>
#include <vector>

#include "lumex/applied/transport/error/LumexTransportErrc.hpp"
#include "lumex/applied/transport/testing/LumexExchangeRecorder.hpp"
#include "lumex/applied/transport/testing/detail/LumexExchangeValidation.hpp"
#include "lumex/core/utility/macros/LumexKeywords.hpp"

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
using buffer_t = std::vector<std::uint8_t>;

bool
known_medium (exchange_medium medium)
{
  return medium == exchange_medium::stream
         || medium == exchange_medium::datagram;
}

exchange_options_t
capture_options (exchange_medium medium, exchange_options_t const &options)
{
  if (!known_medium (medium) || options.masks.size () > 64)
    throw std::invalid_argument ("Invalid exchange medium or mask count");

  exchange_options_t result;
  result.enabled = options.enabled;
  result.copy_payload = options.copy_payload;
  result.max_events = (std::min)(options.max_events, KEXCHANGE_MAX_EVENTS);
  result.max_payload_bytes
      = (std::min)(options.max_payload_bytes, KEXCHANGE_MAX_PAYLOAD_BYTES);
  if (options.enabled && options.copy_payload)
    {
      result.masks = options.masks;
      std::sort (result.masks.begin (), result.masks.end (),
                 [] (exchange_mask_t const &a, exchange_mask_t const &b)
                   { return a.offset < b.offset; });
    }
  return result;
}

// Only copy the gaps between sorted ranges. Clipping before addition also
// handles a mask extending through the end of every possible transfer.
void
capture_bytes (exchange_bytes_t input,
               std::vector<exchange_mask_t> const &masks,
               exchange_event_t &event)
{
  event.payload = exchange_payload::copied;
  event.bytes.resize (input.size ());
  std::size_t position = 0;
  for (auto const &mask : masks)
    {
      if (mask.offset >= input.size ())
        break;
      if (mask.length == 0)
        continue;
      for (; position < mask.offset; ++position)
        event.bytes[position] = input[position];
      auto const end
          = mask.offset + (std::min)(mask.length, input.size () - mask.offset);
      position = (std::max)(position, end);
      event.payload = exchange_payload::redacted;
    }
  for (; position < input.size (); ++position)
    event.bytes[position] = input[position];
}

// Native numeric codes only have meaning on the original platform.
#if defined(_WIN32)
LUMEX_CONSTEXPR int native_domain = 2;
#elif defined(__linux__)
LUMEX_CONSTEXPR int native_domain = 4;
#elif defined(__APPLE__)
LUMEX_CONSTEXPR int native_domain = 6;
#else
LUMEX_CONSTEXPR int native_domain = -2;
#endif

int
error_domain (std::error_code const &code)
{
  if (!code)
    return 0;
  if (code.category () == std::system_category ())
    return native_domain;
  if (code.category () == std::generic_category ())
    return native_domain + 1;
  if (code.value () > 0
      && code.value () <= static_cast<int> (error::KTRANSPORT_ERRC_LAST)
      && error::is_transport_error (
          code, static_cast<error::transport_errc> (code.value ())))
    return 1;
  return -1;
}

bool
restore_error (int domain, std::uint32_t raw, std::error_code &result)
{
  if (domain == 0 || raw == 0)
    return domain == 0 && raw == 0;
  // Decode a signed 32-bit value without an out-of-range conversion.
  std::int64_t value = raw;
  if (raw > 0x7fffffffu)
    value -= 0x100000000LL;
  if (domain == 1 && value > 0
      && value <= static_cast<int> (error::KTRANSPORT_ERRC_LAST))
    result = std::error_code (static_cast<int> (value),
                              error::transport_category ());
  else if (domain == native_domain)
    result
        = std::error_code (static_cast<int> (value), std::system_category ());
  else if (domain == native_domain + 1)
    result
        = std::error_code (static_cast<int> (value), std::generic_category ());
  else
    return false;
  return true;
}

bool
is_transfer (exchange_kind kind)
{
  return kind == exchange_kind::read || kind == exchange_kind::write;
}

bool
valid_metadata (exchange_event_t const &event, exchange_medium medium,
                std::uint64_t previous_us, std::size_t index)
{
  if (event.link == 0 || event.sequence != index + 1
      || event.elapsed_us < previous_us
      || (!event.has_report_id && event.report_id != 0))
    return false;
  if (!is_transfer (event.kind))
    return (event.kind == exchange_kind::open
            || event.kind == exchange_kind::close)
           && event.transferred == 0 && !event.partial && !event.has_report_id
           && event.payload == exchange_payload::omitted;
  return (!event.has_report_id || medium == exchange_medium::datagram)
         && (event.payload == exchange_payload::omitted
             || event.payload == exchange_payload::copied
             || (event.payload == exchange_payload::redacted
                 && event.transferred != 0));
}

bool
drop (exchange_trace_t &trace)
{
  if (trace.dropped < (std::numeric_limits<std::uint64_t>::max) ())
    ++trace.dropped;
  return false;
}
} // namespace

exchange_recorder::exchange_recorder (exchange_medium medium,
                                      exchange_options_t const &options)
    : options_ (capture_options (medium, options))
{
  trace_.medium = medium;
}

bool
exchange_recorder::record (std::uint64_t elapsed_us, std::uint64_t link,
                           exchange_kind kind, exchange_bytes_t transferred,
                           std::error_code error, bool partial, int report_id)
{
  if (!options_.enabled)
    return false;

  exchange_event_t event;
  event.elapsed_us = elapsed_us;
  event.link = link;
  event.kind = kind;
  event.transferred = transferred.size ();
  event.partial = partial;
  return store (event, transferred, error, report_id, nullptr);
}

void
exchange_recorder::reject (bool const &attached)
{
  std::lock_guard<std::mutex> guard (mutex_);
  if (attached)
    drop (trace_);
}

void
exchange_recorder::stage_send (exchange_event_t &event, exchange_bytes_t data)
{
  if (options_.copy_payload && data.size () <= options_.max_payload_bytes)
    capture_bytes (data, options_.masks, event);
}

bool
exchange_recorder::store (exchange_event_t &event, exchange_bytes_t data,
                          std::error_code error, int report_id,
                          bool const *attached)
{
  // An error category can belong to another binary. Inspect it before taking
  // the lock and retain only a code in a local category.
  int const domain = error_domain (error);
  event.has_report_id = report_id >= 0;
  if (event.has_report_id)
    event.report_id = static_cast<std::uint8_t> (report_id);

  std::lock_guard<std::mutex> guard (mutex_);
  auto &events = trace_.events;
  if (attached)
    {
      if (!*attached)
        return false;
      // Two handler threads can sample the clock in the opposite order
      // to acquiring this lock. Keep manual timestamps strict.
      if (!events.empty ())
        event.elapsed_us
            = (std::max)(event.elapsed_us, events.back ().elapsed_us);
    }
  event.sequence = events.size () + 1;
  if (trace_.dropped || events.size () >= options_.max_events || report_id < -1
      || report_id > 255 || domain < 0
      || !restore_error (domain, static_cast<std::uint32_t> (error.value ()),
                         event.error)
      || !valid_metadata (event, trace_.medium,
                          events.empty () ? 0 : events.back ().elapsed_us,
                          events.size ()))
    return drop (trace_);

  try
    {
      if (options_.copy_payload && is_transfer (event.kind))
        {
          if (event.transferred > options_.max_payload_bytes - payload_bytes_)
            return drop (trace_);
          if (event.payload == exchange_payload::omitted)
            {
              if (data.size () != event.transferred)
                return drop (trace_);
              capture_bytes (data, options_.masks, event);
            }
        }
      events.push_back (std::move (event));
      payload_bytes_ += events.back ().bytes.size ();
      return true;
    }
  catch (std::bad_alloc const &)
    {
      return drop (trace_);
    }
}

exchange_trace_t
exchange_recorder::snapshot () const
{
  std::lock_guard<std::mutex> guard (mutex_);
  return trace_;
}

char const *
exchange_detail::event_issue (exchange_event_t const &event,
                              exchange_medium medium, std::uint64_t previous,
                              std::size_t index, std::size_t &remaining)
{
  if (!valid_metadata (event, medium, previous, index))
    return "invalid metadata";
  auto const size
      = event.payload == exchange_payload::omitted ? 0 : event.transferred;
  if (size != event.bytes.size () || size > remaining)
    return "invalid payload size";
  if (error_domain (event.error) < 0)
    return "unsupported error domain or value";
  remaining -= event.bytes.size ();
  return nullptr;
}

bool
valid_exchange (exchange_trace_t const &trace)
{
  if (!known_medium (trace.medium)
      || trace.events.size () > KEXCHANGE_MAX_EVENTS)
    return false;
  std::uint64_t previous = 0;
  std::size_t remaining = KEXCHANGE_MAX_PAYLOAD_BYTES;
  std::size_t index = 0;
  for (auto const &event : trace.events)
    {
      if (exchange_detail::event_issue (event, trace.medium, previous, index,
                                        remaining))
        return false;
      previous = event.elapsed_us;
      ++index;
    }
  return true;
}

namespace
{
// All v1 fields are little-endian. Payload length follows from its presence
// tag and transferred count. The trailer detects interrupted or damaged
// writes.
LUMEX_CONSTEXPR std::size_t header_size = 18;
LUMEX_CONSTEXPR std::size_t event_size = 40;
LUMEX_CONSTEXPR std::size_t trailer_size = 4;
LUMEX_CONSTEXPR std::uint32_t exchange_magic = 0x58454d4cu; // LMEX

std::uint32_t
adler32 (exchange_bytes_t bytes)
{
  std::uint32_t a = 1;
  std::uint32_t b = 0;
  for (auto byte : bytes)
    {
      a = (a + byte) % 65521u;
      b = (b + a) % 65521u;
    }
  return (b << 16) | a;
}

void
append (buffer_t &buffer, std::uint64_t value, unsigned int width)
{
  for (unsigned int i = 0; i < width; ++i)
    {
      buffer.push_back (static_cast<std::uint8_t> (value));
      value >>= 8;
    }
}

// The decoder checks a complete fixed-size header, event or trailer before
// accessing its fields, and checks the variable payload separately.
std::uint64_t
field (exchange_bytes_t input, std::size_t offset, unsigned int width)
{
  std::uint64_t value = 0;
  for (unsigned int i = 0; i < width; ++i)
    value |= static_cast<std::uint64_t> (input[offset + i]) << (8 * i);
  return value;
}

char const *
read_event (exchange_bytes_t &input, exchange_trace_t &trace,
            std::size_t &remaining, exchange_event_t &event)
{
  if (input.size () < event_size)
    return "truncated event";

  event.sequence = field (input, 0, 8);
  event.elapsed_us = field (input, 8, 8);
  event.link = field (input, 16, 8);
  event.transferred = field (input, 24, 8);
  event.kind = static_cast<exchange_kind> (input[32]);
  auto flags = input[33];
  event.payload = static_cast<exchange_payload> (flags & 3u);
  event.has_report_id = (flags & 4u) != 0;
  event.partial = (flags & 8u) != 0;
  event.report_id = input[34];
  auto const &events = trace.events;
  if (flags > 15)
    return "invalid flags";
  if (!restore_error (input[35],
                      static_cast<std::uint32_t> (field (input, 36, 4)),
                      event.error))
    return "unsupported error domain or value";
  if (!valid_metadata (event, trace.medium,
                       events.empty () ? 0 : events.back ().elapsed_us,
                       events.size ()))
    return "invalid metadata";

  input = input.subspan (event_size);
  if (event.payload != exchange_payload::omitted)
    {
      if (event.transferred > remaining || event.transferred > input.size ())
        return "invalid payload size";
      auto const size = static_cast<std::size_t> (event.transferred);
      auto bytes = input.first (size);
      event.bytes.assign (bytes.begin (), bytes.end ());
      remaining -= size;
      input = input.subspan (size);
    }
  trace.events.push_back (std::move (event));
  return nullptr;
}
} // namespace

bool
encode_exchange (exchange_trace_t const &trace,
                 std::vector<std::uint8_t> &output)
{
  if (!valid_exchange (trace))
    return false;
  std::size_t size
      = header_size + trace.events.size () * event_size + trailer_size;
  for (auto const &event : trace.events)
    size += event.bytes.size ();
  buffer_t buffer;
  buffer.reserve (size);
  append (buffer, exchange_magic, 4);
  buffer.push_back (1);
  buffer.push_back (static_cast<std::uint8_t> (trace.medium));
  append (buffer, trace.events.size (), 4);
  append (buffer, trace.dropped, 8);
  for (auto const &event : trace.events)
    {
      append (buffer, event.sequence, 8);
      append (buffer, event.elapsed_us, 8);
      append (buffer, event.link, 8);
      append (buffer, event.transferred, 8);
      buffer.push_back (static_cast<std::uint8_t> (event.kind));
      auto flags = static_cast<unsigned int> (event.payload);
      if (event.has_report_id)
        flags |= 4u;
      if (event.partial)
        flags |= 8u;
      buffer.push_back (static_cast<std::uint8_t> (flags));
      buffer.push_back (event.report_id);
      buffer.push_back (
          static_cast<std::uint8_t> (error_domain (event.error)));
      append (buffer, static_cast<std::uint32_t> (event.error.value ()), 4);
      buffer.insert (buffer.end (), event.bytes.begin (), event.bytes.end ());
    }
  append (buffer, adler32 (buffer), 4);
  output.swap (buffer);
  return true;
}

char const *
exchange_detail::decode (exchange_bytes_t input, exchange_trace_t &output,
                         decode_context_t &context)
{
  auto &offset = context.offset;
  if (input.size () < header_size + trailer_size
      || input.size () > header_size + KEXCHANGE_MAX_EVENTS * event_size
                             + KEXCHANGE_MAX_PAYLOAD_BYTES + trailer_size)
    return "invalid buffer size";
  if (field (input, 0, 4) != exchange_magic)
    return "invalid signature";
  offset = 4;
  if (input[4] != 1)
    return "unsupported version";
  auto const end = input.size () - trailer_size;
  exchange_trace_t trace;
  trace.medium = static_cast<exchange_medium> (input[5]);
  auto const count = static_cast<std::size_t> (field (input, 6, 4));
  trace.dropped = field (input, 10, 8);
  offset = 5;
  if (!known_medium (trace.medium))
    return "unknown medium";
  offset = 6;
  if (count > KEXCHANGE_MAX_EVENTS || count > (end - header_size) / event_size
      || end - header_size - count * event_size > KEXCHANGE_MAX_PAYLOAD_BYTES)
    return "invalid event count or payload budget";

  if (field (input, end, 4) != adler32 (input.first (end)))
    {
      offset = input.size ();
      return "checksum mismatch";
    }

  input = input.subspan (header_size, end - header_size);
  trace.events.reserve (count);
  std::size_t remaining = KEXCHANGE_MAX_PAYLOAD_BYTES;
  for (std::size_t i = 0; i < count; ++i)
    {
      offset = end - input.size ();
      exchange_event_t event;
      bool const complete = input.size () >= event_size;
      if (auto issue = read_event (input, trace, remaining, event))
        {
          context.number = i + 1;
          context.has_header = complete;
          context.header = std::move (event);
          return issue;
        }
    }
  if (!input.empty ())
    {
      offset = end - input.size ();
      return "trailing data";
    }
  output = std::move (trace);
  return nullptr;
}

bool
decode_exchange (exchange_bytes_t input, exchange_trace_t &output)
{
  exchange_detail::decode_context_t context;
  return !exchange_detail::decode (input, output, context);
}
} // namespace testing
} // namespace transport
} // namespace applied
} // namespace lumex
