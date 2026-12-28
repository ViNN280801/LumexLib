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

// Sensor framing and phase recognition for the offline tests.
#ifndef LUMEX_TESTS_APPLIED_TRANSPORT_TESTING_SIMULATOR_SENSOR_RECOGNITION_HPP
#define LUMEX_TESTS_APPLIED_TRANSPORT_TESTING_SIMULATOR_SENSOR_RECOGNITION_HPP
#include "LumexProfileReference.hpp"
#include "LumexSensor.hpp"
#include "lumex/applied/transport/testing/simulator/LumexOperationAnalysis.hpp"

namespace lumex_sensor_test
{
using kind = tt::exchange_kind;
using status = tt::operation_frame_status;
inline tt::operation_frame_t
sensor (kind direction, tt::exchange_bytes_t prefix)
{
  tt::operation_frame_t const bad{ status::invalid, nullptr, phase::reply };
  if (prefix.empty () || prefix.size () < 1u + prefix.front ())
    return { status::more, nullptr, phase::reply };
  if (prefix.size () < 3u)
    return bad;
  auto const sum = lumex::core::framing::stage::sum8::compute (
      { prefix.data () + 1, prefix.size () - 2 });
  if (prefix.back () != sum)
    return bad;
  auto const *row = table ().find_integer (prefix[1]);
  if (direction == kind::write)
    return prefix.size () == 3
               ? tt::operation_frame_t{ status::ready, row, phase::reply }
               : bad;
  if (prefix.size () < 5)
    return bad;
  if (!row)
    return { status::ready, nullptr, phase::reply };
  if (prefix.size () == 5 && prefix[2] == 1 && prefix[3] == 1)
    return { status::ready, row, phase::refusal };
  if (prefix[3] != 0)
    return bad;
  if (prefix[2] == 4 && prefix[1] == 3 && prefix.size () == 5)
    return { status::ready, row, phase::busy };
  std::size_t const index
      = prefix[1] == 3 && prefix[2] == 3 ? 3u : prefix[1] - 1u;
  if (!lumex_profile_test::reply_issue (
           bytes_t (prefix.begin (), prefix.end ()), index)
           .empty ())
    return bad;
  return { status::ready, row,
           index == 3   ? phase::completion
           : index == 2 ? phase::acknowledgement
                        : phase::reply };
}

} // namespace lumex_sensor_test
#endif
