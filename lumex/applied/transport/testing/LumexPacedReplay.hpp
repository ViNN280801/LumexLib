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
 * @file LumexPacedReplay.hpp
 * @brief Strict offline replay with a selectable clock and playback speed.
 * Link lumex::transport built with LUMEX_TRANSPORT_WITH_TESTING.
 */
#ifndef LUMEX_APPLIED_TRANSPORT_TESTING_PACED_REPLAY_HPP
#define LUMEX_APPLIED_TRANSPORT_TESTING_PACED_REPLAY_HPP

#include <cstdint>
#include <memory>

#include "lumex/applied/transport/datagram/LumexMessageTransport.hpp"
#include "lumex/applied/transport/stream/LumexByteStream.hpp"
#include "lumex/applied/transport/stream/LumexStreamTypes.hpp"
#include "lumex/applied/transport/testing/LumexExchangeRecorder.hpp"
#include "lumex/applied/transport/testing/LumexExchangeReplay.hpp"
#include "lumex/applied/transport/timing/LumexTimerSource.hpp"
#include "lumex/core/utility/attr/LumexAttributes.hpp"

namespace lumex
{
namespace applied
{
namespace transport
{
namespace testing
{
/**
 * @brief Plays a recording through one strict exchange_replay.
 * @details Open and transfer operations may start early. The transport
 * processes them in strand order, even at equal timestamps. It waits for
 * the recorded time before passing a matching operation to the mock.
 * An unexpected operation at the head of the queue fails immediately.
 * A stream read stops at the current event. A write spanning successive
 * writes may complete short. Use async_write_all to send the whole buffer.
 *
 * Cancellation ends queued operations without consuming their events.
 * Close cancels the queue and reaches the mock immediately, irrespective
 * of the close timestamp. Closing before a required transfer is a mismatch.
 * The transport may outlive this handle. Destroy it before its context.
 * Keep a virtual clock alive until the last wait finishes.
 */
class paced_replay
{
public:
  /**
   * @brief Captures the time origin at construction.
   * @param trace A complete recording accepted by exchange_replay.
   * @param source The steady clock by default, or e.g. virtual_clock::source.
   * @param speed A finite positive multiplier. At 2.0 each delay is halved.
   * @throws std::invalid_argument for an invalid trace or speed.
   * @throws std::overflow_error if an event time is out of range.
   */
  explicit paced_replay (exchange_trace_t const &trace,
                         timing::timer_source const &source = {},
                         double speed = 1.0);
  ~paced_replay () = default;
  paced_replay (paced_replay const &) = delete;
  paced_replay &operator= (paced_replay const &) = delete;
  paced_replay (paced_replay &&) = delete;
  paced_replay &operator= (paced_replay &&) = delete;

  /// @brief Converts an absolute recording offset in microseconds to a
  /// deadline on the same clock and scale. Fractional ticks round up.
  /// @throws std::overflow_error if the delay or deadline is out of range.
  LUMEX_ATTRIBUTE_NODISCARD ("The timer needs the scaled deadline")
  timing::time_point_t at (std::uint64_t elapsed_us) const;

  /// @brief Creates the client stream.
  /// @throws std::logic_error on a second creation or a medium mismatch.
  LUMEX_ATTRIBUTE_NODISCARD ("The client must use this stream for replay")
  stream::byte_stream make_stream (executor_type const &executor);

  /// @brief Creates the client message transport.
  /// @throws std::logic_error on a second creation or a medium mismatch.
  LUMEX_ATTRIBUTE_NODISCARD ("The client must use this transport for replay")
  datagram::message_transport make_datagram (executor_type const &executor);

  /// @brief Returns the strict cursor snapshot. Check for complete after
  /// the final posted close runs.
  LUMEX_ATTRIBUTE_NODISCARD ("Only a complete replay verifies the exchange")
  exchange_replay_result_t result () const;

private:
  class state;
  std::shared_ptr<state> state_;
};
} // namespace testing
} // namespace transport
} // namespace applied
} // namespace lumex

#endif // !LUMEX_APPLIED_TRANSPORT_TESTING_PACED_REPLAY_HPP
