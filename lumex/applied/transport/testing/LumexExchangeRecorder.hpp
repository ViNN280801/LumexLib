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
 * @file LumexExchangeRecorder.hpp
 * @brief Bounded completion traces and their portable binary representation.
 * @details Link lumex::transport built with LUMEX_TRANSPORT_WITH_TESTING.
 * Supply one recorder per device and call record at the completion boundary.
 * Recording never replaces a log sink or a mock observer.
 */
#ifndef LUMEX_APPLIED_TRANSPORT_TESTING_EXCHANGE_RECORDER_HPP
#define LUMEX_APPLIED_TRANSPORT_TESTING_EXCHANGE_RECORDER_HPP

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <system_error>
#include <vector>

#include "lumex/core/span/LumexSpan"
#include "lumex/core/utility/attr/LumexAttributes.hpp"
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
/// @brief A borrowed view valid until the recording or decoding call returns.
using exchange_bytes_t = lumex::core::span::view::span<std::uint8_t const>;

/// @brief Each datagram transfer represents a single message.
enum class exchange_medium : std::uint8_t
{
  stream = 1,
  datagram = 2
};

/// @brief Read is incoming and write is outgoing from the caller's
/// perspective.
enum class exchange_kind : std::uint8_t
{
  open = 1,
  close = 2,
  read = 3,
  write = 4
};

/// @brief A copied empty message is distinct from absent bytes.
enum class exchange_payload : std::uint8_t
{
  omitted = 0,
  copied = 1,
  redacted = 2
};

/// @brief A completion with the original link generation and transferred byte
/// count.
struct exchange_event_t
{
  std::uint64_t sequence = 0;
  std::uint64_t elapsed_us = 0;
  std::uint64_t link = 0;
  std::uint64_t transferred = 0;
  std::error_code error;
  std::vector<std::uint8_t> bytes;
  exchange_kind kind = exchange_kind::open;
  exchange_payload payload = exchange_payload::omitted;
  std::uint8_t report_id = 0;
  bool has_report_id = false;
  bool partial = false;
};

/// @brief A retained prefix in sequence order. Any drop rules out exact
/// replay.
struct exchange_trace_t
{
  std::vector<exchange_event_t> events;
  std::uint64_t dropped = 0;
  exchange_medium medium = exchange_medium::stream;
};

/// @brief Zero this many bytes starting at offset in each transfer.
struct exchange_mask_t
{
  std::size_t offset;
  std::size_t length;
};

/// @brief Hard limits of the v1 representation.
LUMEX_CONSTEXPR std::size_t KEXCHANGE_MAX_EVENTS = 65536;
LUMEX_CONSTEXPR std::size_t KEXCHANGE_MAX_PAYLOAD_BYTES = 16 * 1024 * 1024;

/// @brief Limits bound event metadata and retained payload separately.
/// The recorder caps these limits at 65536 events and 16 MiB of bytes.
struct exchange_options_t
{
  std::vector<exchange_mask_t> masks;
  std::size_t max_events = 4096;
  std::size_t max_payload_bytes = 1024 * 1024;
  bool enabled = true;
  bool copy_payload = false;
};

/// @brief Collects a thread-safe prefix. A new recorder starts a new trace.
class exchange_recorder
{
public:
  /// @brief Captures options by value. At most 64 mask ranges are accepted.
  /// @throws std::invalid_argument for an unknown medium or too many masks.
  explicit exchange_recorder (exchange_medium medium,
                              exchange_options_t const &options = {});
  ~exchange_recorder () = default;
  exchange_recorder (exchange_recorder const &) = delete;
  exchange_recorder &operator= (exchange_recorder const &) = delete;
  exchange_recorder (exchange_recorder &&) = delete;
  exchange_recorder &operator= (exchange_recorder &&) = delete;

  /**
   * @brief Records the completion, copying only unmasked bytes when enabled.
   * @param elapsed_us Monotonic offset in microseconds from a common origin.
   * Equal offsets take sequence numbers in lock acquisition order.
   * @param link Nonzero generation captured when the operation started.
   * @param kind Lifecycle event or direction of the transfer.
   * @param transferred Actual transferred bytes, excluding any report ID.
   * @param error Completion status, including timeout or cancellation.
   * @param partial True for a short transfer.
   * @param report_id Datagram report ID from 0 through 255, or -1 if absent.
   * @return True if retained. A disabled recorder returns false without
   * counting drops. Otherwise a rejected event ends the prefix and increments
   * the saturating drop counter on this call and every subsequent call.
   */
  LUMEX_ATTRIBUTE_NODISCARD ("A rejected completion can prevent exact replay")
  bool record (std::uint64_t elapsed_us, std::uint64_t link,
               exchange_kind kind, exchange_bytes_t transferred = {},
               std::error_code error = {}, bool partial = false,
               int report_id = -1);

  /// @brief Returns an independent copy of the prefix and drop counter.
  LUMEX_ATTRIBUTE_NODISCARD ("The copy owns all captured payloads")
  exchange_trace_t snapshot () const;

private:
  friend class capture_state;
  // A send hands off its buffer before completion. Stage only the same
  // unmasked bytes that a completed transfer would have retained.
  void reject (bool const &attached);
  void stage_send (exchange_event_t &event, exchange_bytes_t data);
  bool store (exchange_event_t &event, exchange_bytes_t data,
              std::error_code error, int report_id, bool const *attached);

  exchange_options_t const options_;
  mutable std::mutex mutex_;
  exchange_trace_t trace_;
  std::size_t payload_bytes_ = 0;
};

/// @brief Checks v1 structure and bounds. Gaps and missing bytes are legal
/// for diagnostics. The caller checks lifecycle and exact replay requirements.
LUMEX_ATTRIBUTE_NODISCARD ("An invalid trace cannot be encoded")
bool valid_exchange (exchange_trace_t const &trace);

/// @brief Encodes a complete v1 buffer. False leaves output unchanged.
LUMEX_ATTRIBUTE_NODISCARD ("The buffer is unchanged if encoding fails")
bool encode_exchange (exchange_trace_t const &trace,
                      std::vector<std::uint8_t> &output);

/// @brief Decodes one v1 buffer. False leaves output unchanged.
LUMEX_ATTRIBUTE_NODISCARD ("The trace is unchanged if decoding fails")
bool decode_exchange (exchange_bytes_t input, exchange_trace_t &output);
} // namespace testing
} // namespace transport
} // namespace applied
} // namespace lumex

#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#endif // !LUMEX_APPLIED_TRANSPORT_TESTING_EXCHANGE_RECORDER_HPP
