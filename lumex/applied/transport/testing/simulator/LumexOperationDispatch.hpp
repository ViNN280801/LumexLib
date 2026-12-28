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
 * @file LumexOperationDispatch.hpp
 * @brief Script operation phases on a caller-owned virtual clock.
 */
#ifndef LUMEX_APPLIED_TRANSPORT_TESTING_SIMULATOR_OPERATION_DISPATCH_HPP
#define LUMEX_APPLIED_TRANSPORT_TESTING_SIMULATOR_OPERATION_DISPATCH_HPP

#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "lumex/applied/transport/testing/simulator/LumexOperationModel.hpp"

namespace lumex
{
namespace applied
{
namespace transport
{
namespace testing
{

struct operation_options_t
{
  bool refuse = false;
  bool include_optional = false;
  bool drop_ack = false;
  std::uint64_t extra_delay_us = 0;
};

/// Encoders can capture a device-specific calculation. They are called
/// only on the first execution. A retry reuses the encoded responses.
/// Use one dispatcher per device on a serialized executor. Encoders must
/// not call back into it. Keep ids unique until reconnect clears the cache.
class operation_dispatch
{
public:
  using bytes_t = std::vector<std::uint8_t>;
  using encoder_t
      = std::function<bytes_t (indexed_operation_t const &, operation_phase)>;
  using sink_t = std::function<void (bytes_t const &)>;
  explicit operation_dispatch (operation_model_t model)
      : model_ (std::move (model))
  {
  }

  /// Reset the session and invalidate every queued delivery. A client-side
  /// cancellation alone does not undo a completed device action.
  void
  reconnect ()
  {
    check_encoder ();
    pending_.clear ();
    seen_.clear ();
  }

  std::size_t
  actions () const
  {
    return actions_;
  }
  std::size_t
  pending () const
  {
    return pending_.size ();
  }

  /// Use a distinct id per logical action on this connection. Keep it
  /// across retries, including a retry before the acknowledgement arrives.
  void
  submit (std::uint64_t now_us, std::uint64_t id, std::string const &name,
          encoder_t const &encode,
          operation_options_t const &options = operation_options_t ())
  {
    check_encoder ();
    auto const &op = model_.at (name);
    if (options.refuse && !op.rule.refuse)
      throw std::invalid_argument ("refusal unavailable: " + name);
    auto previous = seen_.find (id);
    if (previous != seen_.end ()
        && (previous->second.row != name || !op.rule.deduplicate
            || previous->second.refused != options.refuse))
      throw std::invalid_argument ("conflicting retry: " + name);
    std::vector<operation_step_t> steps = op.rule.steps;
    if (options.refuse)
      steps = { { operation_phase::refusal, 0, 0, false } };
    if (steps.empty ())
      throw std::invalid_argument ("no replies: " + name);
    auto const room = (std::numeric_limits<std::uint64_t>::max) () - now_us;
    if (options.extra_delay_us > room
        || steps.back ().latest_us > room - options.extra_delay_us)
      throw std::overflow_error ("operation delivery time");
    if (previous == seen_.end ())
      {
        cache_t cache{ name, options.refuse, {} };
        encoding_ = true;
        try
          {
            for (auto const &step : steps)
              cache.frames.push_back (encode (op, step.phase));
          }
        catch (...)
          {
            encoding_ = false;
            throw;
          }
        encoding_ = false;
        previous = seen_.emplace (id, std::move (cache)).first;
        if (!options.refuse)
          ++actions_;
      }
    // A retry replaces pending phases rather than scheduling two completions.
    erase (id);
    for (std::size_t i = 0; i < steps.size (); ++i)
      {
        auto const &step = steps[i];
        if ((step.optional && !options.include_optional)
            || (options.drop_ack
                && step.phase == operation_phase::acknowledgement))
          continue;
        auto const after_busy = options.include_optional && i > 0
                                && steps[i - 1].phase == operation_phase::busy
                                && steps[i - 1].optional;
        auto due = now_us + (after_busy ? step.latest_us : step.earliest_us);
        if (i + 1 == steps.size ())
          due += options.extra_delay_us;
        pending_.emplace (due, delivery_t{ id, previous->second.frames[i] });
      }
  }
  bool
  cancel (std::uint64_t id)
  {
    check_encoder ();
    auto entry = seen_.find (id);
    if (entry == seen_.end () || !model_.at (entry->second.row).rule.cancel)
      return false;
    return erase (id);
  }

  /// Deliver in deadline order. Erase before calling out so the receiver
  /// may close its connection, including between two simultaneous replies.
  void
  advance_to (std::uint64_t now_us, sink_t const &send)
  {
    check_encoder ();
    while (!pending_.empty () && pending_.begin ()->first <= now_us)
      {
        auto frame = std::move (pending_.begin ()->second.frame);
        pending_.erase (pending_.begin ());
        send (frame);
      }
  }

private:
  struct cache_t
  {
    std::string row;
    bool refused;
    std::vector<bytes_t> frames;
  };
  struct delivery_t
  {
    std::uint64_t id;
    bytes_t frame;
  };
  bool
  erase (std::uint64_t id)
  {
    auto before = pending_.size ();
    for (auto it = pending_.begin (); it != pending_.end ();)
      {
        if (it->second.id == id)
          it = pending_.erase (it);
        else
          ++it;
      }
    return pending_.size () != before;
  }
  void
  check_encoder () const
  {
    if (encoding_)
      throw std::logic_error ("recursive operation encoder");
  }
  bool encoding_ = false;
  operation_model_t model_;
  std::size_t actions_ = 0;
  std::map<std::uint64_t, cache_t> seen_;
  std::multimap<std::uint64_t, delivery_t> pending_;
};
}
}
}
}
#endif // !LUMEX_APPLIED_TRANSPORT_TESTING_SIMULATOR_OPERATION_DISPATCH_HPP
