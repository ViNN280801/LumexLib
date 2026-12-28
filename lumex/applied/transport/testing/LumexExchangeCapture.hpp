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
 * @file LumexExchangeCapture.hpp
 * @brief Automatic per-device completion recording with
 * LUMEX_TRANSPORT_WITH_TESTING.
 */
#ifndef LUMEX_APPLIED_TRANSPORT_TESTING_EXCHANGE_CAPTURE_HPP
#define LUMEX_APPLIED_TRANSPORT_TESTING_EXCHANGE_CAPTURE_HPP

#include <memory>

#include "lumex/applied/transport/testing/LumexExchangeRecorder.hpp"

namespace lumex
{
namespace applied
{
namespace transport
{
namespace stream
{
class byte_stream;
}
namespace datagram
{
class message_transport;
}
namespace detail
{
class capture_slot;
}

namespace testing
{
class capture_state;

/**
 * @brief Observes one device without changing its handlers or log sink.
 * @details Attach before open. The device may move or go away first.
 * Operations belong to the capture active at initiation and must complete
 * before detach. Async events precede the user handler. Sync events use the
 * final deadline result. Close is posted, so drain the executor before
 * taking the final snapshot. Payload capture requires explicit opt-in.
 */
class exchange_capture
{
public:
  /// @brief Attach to a byte stream. A composed write produces one event.
  /// @throws std::logic_error if the device already has an active capture.
  explicit exchange_capture (stream::byte_stream &device,
                             exchange_options_t const &options = {});
  /// @brief Attach to a message transport. Report IDs include explicit zero.
  /// @throws std::logic_error if the device already has an active capture.
  explicit exchange_capture (datagram::message_transport &device,
                             exchange_options_t const &options = {});
  ~exchange_capture ();
  exchange_capture (exchange_capture const &) = delete;
  exchange_capture &operator= (exchange_capture const &) = delete;
  exchange_capture (exchange_capture &&) = delete;
  exchange_capture &operator= (exchange_capture &&) = delete;

  /// @brief Stop recording, including pending operations. Idempotent.
  void detach ();
  /// @brief Return an independent snapshot, also after detach.
  LUMEX_ATTRIBUTE_NODISCARD ("The copy owns all captured payloads")
  exchange_trace_t snapshot () const;

private:
  std::weak_ptr<detail::capture_slot> slot_;
  std::shared_ptr<capture_state> state_;
};
} // namespace testing
} // namespace transport
} // namespace applied
} // namespace lumex

#endif // !LUMEX_APPLIED_TRANSPORT_TESTING_EXCHANGE_CAPTURE_HPP
