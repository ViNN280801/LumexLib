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
#include <sstream>
#include <string>

#include "lumex/applied/transport/testing/LumexExchangeDiagnostics.hpp"
#include "lumex/applied/transport/testing/LumexExchangeRecorder.hpp"
#include "lumex/applied/transport/testing/LumexExchangeReplay.hpp"
#include "lumex/core/utility/compiler/LumexCheckCompiler.hpp"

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
using status = exchange_replay_status;

// GCC requires a default even for an exhaustive enum switch. Clang warns
// about that label. Both paths keep the fallback for unnamed values.
char const *
operation (kind value)
{
  switch (value)
    {
    case kind::open:
      return "open";
    case kind::close:
      return "close";
    case kind::read:
      return "read";
    case kind::write:
      return "write";
#if defined(LUMEX_COMPILER_GCC)
    default:
      break;
#endif
    }
  return "unknown";
}

char const *
outcome (status value)
{
  switch (value)
    {
    case status::pending:
      return "pending";
    case status::complete:
      return "complete";
    case status::unexpected_event:
      return "unexpected_event";
    case status::byte_mismatch:
      return "byte_mismatch";
    case status::length_mismatch:
      return "length_mismatch";
    case status::report_mismatch:
      return "report_mismatch";
#if defined(LUMEX_COMPILER_GCC)
    default:
      break;
#endif
    }
  return "unknown";
}

void
completion (std::ostringstream &out, exchange_event_t const &event)
{
  out << operation (event.kind) << '(';
  if (event.error)
    out << "error=" << event.error.value ();
  else
    out << "ok";
  if (event.partial)
    out << ",partial";
  out << ')';
}
} // namespace

std::string
describe_exchange (exchange_trace_t const &trace,
                   exchange_replay_result_t const &result,
                   std::uint64_t deadline_us, std::uint64_t fault_occurrence)
{
  auto const &events = trace.events;
  if (!valid_exchange (trace))
    return "Invalid or incomplete exchange\n";
  if (trace.dropped)
    {
      // The first rejected completion freezes the contiguous prefix.
      std::ostringstream loss;
      loss.imbue (std::locale::classic ());
      loss << "Incomplete exchange: first_dropped=" << events.size () + 1
           << " dropped=" << trace.dropped << '\n';
      return loss.str ();
    }
  if (events.empty ())
    return "Invalid or incomplete exchange\n";
  if (!result.sequence || result.sequence > events.size () + 1)
    return "Invalid replay position\n";
  auto const index = static_cast<std::size_t> (result.sequence - 1);
  bool const end = index == events.size ();
  auto const &event = end ? events.back () : events[index];
  if (result.link != event.link || result.elapsed_us != event.elapsed_us
      || (end ? result.offset != 0
              : (result.expected != event.kind
                 || result.offset > event.transferred))
      || (end ? result.status != status::complete
                    && result.status != status::unexpected_event
              : result.status == status::complete))
    return "Invalid replay position\n";

  std::ostringstream out;
  out.imbue (std::locale::classic ());
  out << "event=" << result.sequence << " link=" << result.link
      << " offset=" << result.offset << " expected=";
  if (end)
    out << "end";
  else
    completion (out, event);
  out << " actual=";
  if (result.status == status::pending || result.status == status::complete)
    out << outcome (result.status);
  else
    out << operation (result.actual) << '(' << outcome (result.status) << ')';
  auto const elapsed = result.elapsed_us;
  out << "\nelapsed_us=" << elapsed << " remaining_us="
      << (elapsed < deadline_us ? deadline_us - elapsed : 0);
  if (fault_occurrence)
    out << " fault_occurrence=" << fault_occurrence;
  out << '\n';

  auto const first = index > 2 ? index - 2 : 0;
  auto const last = (std::min)(index + 3, events.size ());
  for (auto i = first; i < last; ++i)
    {
      auto const &item = events[i];
      out << (i == index ? "> " : "  ") << item.sequence
          << " link=" << item.link << " t_us=" << item.elapsed_us << ' ';
      completion (out, item);
      if (item.kind == kind::read || item.kind == kind::write)
        {
          out << " bytes=" << item.transferred;
          if (item.payload == exchange_payload::redacted)
            out << " redacted";
          else if (item.payload == exchange_payload::omitted)
            out << " omitted";
        }
      out << '\n';
    }
  return out.str ().substr (0, KEXCHANGE_REPORT_BYTES);
}
} // namespace testing
} // namespace transport
} // namespace applied
} // namespace lumex
