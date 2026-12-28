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
 * @file LumexExchangeReplay.hpp
 * @brief Strict offline replay on a private mock. Link lumex::transport
 * built with LUMEX_TRANSPORT_WITH_TESTING.
 */
#ifndef LUMEX_APPLIED_TRANSPORT_TESTING_EXCHANGE_REPLAY_HPP
#define LUMEX_APPLIED_TRANSPORT_TESTING_EXCHANGE_REPLAY_HPP

#include <cstddef>
#include <cstdint>
#include <memory>
#include <system_error>
#include <vector>

#include "lumex/applied/transport/datagram/LumexMessageTransport.hpp"
#include "lumex/applied/transport/stream/LumexByteStream.hpp"
#include "lumex/applied/transport/stream/LumexStreamTypes.hpp"
#include "lumex/applied/transport/testing/LumexExchangeRecorder.hpp"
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
/// @brief Only complete indicates a match. A mismatch persists.
enum class exchange_replay_status : std::uint8_t
{
  pending,
  complete,
  unexpected_event,
  byte_mismatch,
  length_mismatch,
  report_mismatch
};

/// @brief Next required event or first divergence. Sequence numbers start
/// at one, offsets at zero within the event. At the end, sequence is one
/// past the last event and link and elapsed_us identify the last event.
/// The actual operation is meaningful only for a mismatch.
struct exchange_replay_result_t
{
  std::uint64_t sequence = 0;
  std::uint64_t link = 0;
  std::uint64_t elapsed_us = 0;
  std::size_t offset = 0;
  exchange_kind expected = exchange_kind::open;
  exchange_kind actual = exchange_kind::open;
  exchange_replay_status status = exchange_replay_status::pending;
};

/**
 * @brief Checks a single sequence of completed operations on a fresh mock.
 * @details Operations consume events in the order they reach the mock's
 * strand. A read must reach the strand to consume input. Every operation
 * settles there immediately, including recorded timeouts. No wall time
 * elapses on behalf of the trace. A mismatch fails this and subsequent
 * transfers with std::errc::protocol_error.
 *
 * The transport owns the replay state independently of this handle.
 * Destroy it before its executor's context. Call result after all handlers
 * and the final posted close have run. A premature close also counts as a
 * mismatch. A close of an already closed transport is harmless.
 */
class exchange_replay
{
public:
  /// @brief Validates the entire trace before copying it.
  /// @throws std::invalid_argument for a malformed, incomplete or ambiguous
  /// trace, including missing bytes, a stale link or a partial datagram.
  /// For an invalid event, what() identifies its one-based position,
  /// link, time, direction and transfer count without printing data.
  explicit exchange_replay (exchange_trace_t const &trace);
  ~exchange_replay () = default;
  exchange_replay &operator= (exchange_replay const &) = delete;
  exchange_replay (exchange_replay &&) = delete;
  exchange_replay &operator= (exchange_replay &&) = delete;

  /// @brief Creates the stream for a stream trace.
  /// @throws std::logic_error on a second creation or a medium mismatch.
  LUMEX_ATTRIBUTE_NODISCARD ("The client must use this stream for replay")
  stream::byte_stream make_stream (executor_type const &executor);

  /// @brief Creates the message transport for a datagram trace.
  /// @throws std::logic_error on a second creation or a medium mismatch.
  LUMEX_ATTRIBUTE_NODISCARD ("The client must use this transport for replay")
  datagram::message_transport make_datagram (executor_type const &executor);

  /// @brief Takes a thread-safe snapshot without exposing payload bytes.
  LUMEX_ATTRIBUTE_NODISCARD ("Only a complete replay verifies the exchange")
  exchange_replay_result_t result () const;

private:
  class stream_mock;
  class datagram_mock;
  class cursor;

  struct step_t
  {
    std::vector<std::uint8_t> bytes;
    std::size_t count = 0;
    std::error_code error;
    std::uint8_t report_id = 0;
  };

  exchange_replay (exchange_replay const &) = default;
  void attach (exchange_medium medium);
  step_t next (exchange_kind kind, std::size_t size = 0,
               exchange_bytes_t data = {}, std::uint8_t report_id = 0);
  std::shared_ptr<cursor> cursor_;
};
} // namespace testing
} // namespace transport
} // namespace applied
} // namespace lumex

#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#endif // !LUMEX_APPLIED_TRANSPORT_TESTING_EXCHANGE_REPLAY_HPP
