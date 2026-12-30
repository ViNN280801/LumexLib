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
 * @file LumexExchangeValidation.hpp
 * @brief Internal checks common to v1 encoding and replay preflight.
 */
#ifndef LUMEX_APPLIED_TRANSPORT_TESTING_DETAIL_EXCHANGE_VALIDATION_HPP
#define LUMEX_APPLIED_TRANSPORT_TESTING_DETAIL_EXCHANGE_VALIDATION_HPP

#include <cstddef>
#include <cstdint>

#include "lumex/applied/transport/testing/LumexExchangeRecorder.hpp"

namespace lumex
{
namespace applied
{
namespace transport
{
namespace testing
{
namespace exchange_detail
{
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpadded"
#endif

struct decode_context_t
{
  std::size_t offset = 0;
  std::size_t number = 0;
  bool has_header = false;
  exchange_event_t header;
};

#if defined(__clang__)
#pragma clang diagnostic pop
#endif

/// Return null on success. On failure the offset points to a field or
/// event start, or to input.size() if the cause cannot be localized.
char const *decode (exchange_bytes_t input, exchange_trace_t &output,
                    decode_context_t &context);
/// Return the first structural problem or null. Only valid events consume
/// budget.
char const *event_issue (exchange_event_t const &event, exchange_medium medium,
                         std::uint64_t previous, std::size_t index,
                         std::size_t &remaining);
}
}
}
}
}
#endif // !LUMEX_APPLIED_TRANSPORT_TESTING_DETAIL_EXCHANGE_VALIDATION_HPP
