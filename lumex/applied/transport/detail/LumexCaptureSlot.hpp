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
 * @file LumexCaptureSlot.hpp
 * @brief Optional observation of a device's counted operations.
 * @details The base transports depend only on this interface. A build
 * without the testing module uses the same layout and needs no recorder.
 */
#ifndef LUMEX_APPLIED_TRANSPORT_DETAIL_CAPTURE_SLOT_HPP
#define LUMEX_APPLIED_TRANSPORT_DETAIL_CAPTURE_SLOT_HPP

#include <atomic>
#include <cstddef>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <system_error>
#include <utility>

#include "lumex/applied/transport/stream/LumexStreamTypes.hpp"
#include "lumex/core/utility/macros/LumexKeywords.hpp"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpadded"
#if __has_warning("-Wthread-safety-negative")
#pragma clang diagnostic ignored "-Wthread-safety-negative"
#endif
#endif

namespace lumex
{
namespace applied
{
namespace transport
{
namespace testing
{
class exchange_capture;
}

namespace detail
{
enum class capture_kind
{
  open,
  close,
  read,
  write,
  receive,
  send
};

struct capture_operation_t
{
  virtual ~capture_operation_t () = default;
  virtual void finish (std::error_code error, std::size_t count,
                       const_bytes_t payload, int report_id) LUMEX_NOEXCEPT
      = 0;
};

using capture_ptr = std::shared_ptr<capture_operation_t>;

struct capture_source_t
{
  virtual ~capture_source_t () = default;
  virtual capture_ptr start (capture_kind kind, const_bytes_t buffer,
                             int report_id) LUMEX_NOEXCEPT = 0;
};

// The send takes ownership of the message. Its completion has only a
// status. The receive delivers the message itself, before the user moves it.
inline void
finish_capture (capture_ptr const &op, std::error_code error,
                std::size_t count = 0) LUMEX_NOEXCEPT
{
  if (op)
    op->finish (error, count, {}, -1);
}

template <typename Message>
auto
finish_capture (capture_ptr const &op, std::error_code error,
                Message const &message) LUMEX_NOEXCEPT
    -> decltype (void (message.payload.size ()))
{
  if (op)
    op->finish (error, message.payload.size (), message.payload,
                message.report_id);
}

class capture_slot
{
public:
  // Synchronous calls keep the operation until wait has resolved the
  // deadline. Asynchronous calls finish it in the counting handler.
  capture_ptr
  start (capture_kind kind, capture_ptr *sync = nullptr,
         const_bytes_t buffer = {}, int report_id = -1)
  {
    if (!active_.load (std::memory_order_acquire))
      return {};
    std::lock_guard<std::mutex> guard (mutex_);
    if (!source_)
      return {};
    auto op = source_->start (kind, buffer, report_id);
    if (!sync)
      return op;
    *sync = std::move (op);
    return {};
  }

private:
  friend class testing::exchange_capture;

  void
  attach (std::shared_ptr<capture_source_t> const &source)
  {
    std::lock_guard<std::mutex> guard (mutex_);
    if (source_)
      throw std::logic_error ("Device already has an exchange capture");
    source_ = source;
    active_.store (true, std::memory_order_release);
  }

  void
  detach (std::shared_ptr<capture_source_t> const &source)
  {
    std::lock_guard<std::mutex> guard (mutex_);
    if (source_ != source)
      return;
    active_.store (false, std::memory_order_release);
    source_.reset ();
  }

  std::atomic<bool> active_{ false };
  std::mutex mutex_;
  std::shared_ptr<capture_source_t> source_;
};
} // namespace detail
} // namespace transport
} // namespace applied
} // namespace lumex

#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#endif // !LUMEX_APPLIED_TRANSPORT_DETAIL_CAPTURE_SLOT_HPP
