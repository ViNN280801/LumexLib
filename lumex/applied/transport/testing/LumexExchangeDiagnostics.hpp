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
 * @file LumexExchangeDiagnostics.hpp
 * @brief Bounded replay reports. Link lumex::transport built with
 * LUMEX_TRANSPORT_WITH_TESTING.
 */
#ifndef LUMEX_APPLIED_TRANSPORT_TESTING_EXCHANGE_DIAGNOSTICS_HPP
#define LUMEX_APPLIED_TRANSPORT_TESTING_EXCHANGE_DIAGNOSTICS_HPP

#include <cstddef>
#include <cstdint>
#include <string>

#include "lumex/applied/transport/testing/LumexExchangeRecorder.hpp"
#include "lumex/applied/transport/testing/LumexExchangeReplay.hpp"
#include "lumex/core/utility/attr/LumexAttributes.hpp"
#include "lumex/core/utility/macros/LumexKeywords.hpp"

namespace lumex
{
namespace applied
{
namespace transport
{
namespace testing
{
/// @brief Maximum size in bytes of the string returned by describe_exchange.
LUMEX_CONSTEXPR std::size_t KEXCHANGE_REPORT_BYTES = 1024;

/**
 * @brief Describes the replay position and up to two recorded events on
 * either side. The report never prints payload bytes or error messages.
 * @param trace The recording used for replay. A copy with payloads omitted
 * or masked is also suitable if the event metadata is unchanged.
 * @param result Snapshot after the operations under test have settled.
 * @param deadline_us Deadline relative to the recording's time origin.
 * Remaining time saturates at zero. At end of input the clock stays at the
 * last recorded completion.
 * @param fault_occurrence Command occurrence that triggered an injected
 * fault. Zero omits the annotation.
 * @return At most KEXCHANGE_REPORT_BYTES bytes. A malformed trace or a
 * mismatched position produces a diagnostic without an event window.
 * For a valid prefix with drops the report gives the first rejected
 * sequence and total drop count, even when no event was retained.
 */
LUMEX_ATTRIBUTE_NODISCARD ("The report is returned without logging it")
std::string describe_exchange (exchange_trace_t const &trace,
                               exchange_replay_result_t const &result,
                               std::uint64_t deadline_us,
                               std::uint64_t fault_occurrence = 0);
} // namespace testing
} // namespace transport
} // namespace applied
} // namespace lumex

#endif // !LUMEX_APPLIED_TRANSPORT_TESTING_EXCHANGE_DIAGNOSTICS_HPP
