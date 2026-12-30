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
 * @file LumexReplyFault.hpp
 * @brief Drop or delay one response phase on one simulated device.
 * @details Include this header with transport testing and protocol enabled.
 * Count successful opens of the mock and recognized requests of the row on
 * that open from one. Retries count again. Resetting simulator statistics
 * does not rewind either number. Install before dispatch. A handler cannot
 * change the selection for its own request. Unsolicited traffic is excluded.
 *
 * The device processes the request and shapes its response as usual. The
 * fault applies to all remaining bytes of the selected phase, including its
 * fragments and repeats. An absent phase or one already lost to the device
 * behaviour leaves the fault unmatched. Delaying a phase frees the line for
 * other replies, including the next phase. Its original timing starts when
 * the delay expires and the line is free. Closing the connection or destroying
 * the simulator discards a pending delay. A delayed phase counts as a reply
 * when scheduled, a dropped phase does not.
 */
#ifndef LUMEX_APPLIED_TRANSPORT_TESTING_SIMULATOR_REPLY_FAULT_HPP
#define LUMEX_APPLIED_TRANSPORT_TESTING_SIMULATOR_REPLY_FAULT_HPP

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <system_error>

#include "lumex/applied/transport/testing/simulator/LumexDeviceSimulator.hpp"

namespace lumex
{
namespace applied
{
namespace transport
{
namespace testing
{
/// @brief Which message of one request to affect.
enum class reply_phase : std::uint8_t
{
  /// The only reply or the acknowledgement of a two-phase command.
  first,
  /// The second message of a two-phase command.
  completion
};

/// @brief Thread-safe observation of one rule. Copies share the result,
/// which remains available after the simulator is gone. Discarding this
/// handle leaves the rule installed.
class reply_fault
{
public:
  /// @brief The number of affected phases, zero or one.
  std::size_t matches () const;

  /// @brief Success for exactly one match, invalid_argument for an invalid
  /// or duplicate registration. An unused rule returns the generic error
  /// no_message_available (ENODATA on platforms that define it).
  std::error_code verify () const;

private:
  friend struct simulator_detail::fault_registration_t;
  explicit reply_fault (
      std::shared_ptr<simulator_detail::reply_fault_state_t> const &state)
      : state_ (state)
  {
  }

  std::shared_ptr<simulator_detail::reply_fault_state_t> state_;
};

namespace simulator_detail
{
struct fault_registration_t
{
  template <typename Row, typename P>
  static reply_fault
  install (device_simulator<P> &device, std::size_t connection,
           std::uint64_t occurrence, reply_phase phase, bool drop,
           std::chrono::microseconds delay)
  {
    device.template check_row<Row> ();
    if (phase != reply_phase::first && phase != reply_phase::completion)
      return reply_fault (nullptr);
    return reply_fault (device.api_->install_fault (
        device.template row_of<Row> (), connection, occurrence,
        phase == reply_phase::completion, drop, delay));
  }
};
} // namespace simulator_detail

/// @brief Lose the selected phase. Register each combination of device,
/// connection, row, occurrence and phase only once.
template <typename Row, typename P>
reply_fault
drop_reply (device_simulator<P> &device, std::size_t connection,
            std::uint64_t occurrence, reply_phase phase)
{
  return simulator_detail::fault_registration_t::install<Row> (
      device, connection, occurrence, phase, true,
      std::chrono::microseconds (0));
}

/// @brief Hold the selected phase for a positive delay on the virtual clock.
/// The same registration rules apply as for drop_reply.
template <typename Row, typename P>
reply_fault
delay_reply (device_simulator<P> &device, std::size_t connection,
             std::uint64_t occurrence, reply_phase phase,
             std::chrono::microseconds delay)
{
  return simulator_detail::fault_registration_t::install<Row> (
      device, connection, occurrence, phase, false, delay);
}
} // namespace testing
} // namespace transport
} // namespace applied
} // namespace lumex

#endif // !LUMEX_APPLIED_TRANSPORT_TESTING_SIMULATOR_REPLY_FAULT_HPP
