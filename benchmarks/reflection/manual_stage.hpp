/*
 * Copyright (c) 2026 Vladislav Semykin <vladislav.semykin@gmail.com>
 *
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to
 * deal in the Software without restriction, including without limitation the
 * rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
 * sell copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
 * IN THE SOFTWARE.
 */

#ifndef LUMEX_BENCHMARKS_REFLECTION_MANUAL_STAGE_HPP
#define LUMEX_BENCHMARKS_REFLECTION_MANUAL_STAGE_HPP

#include <cstdint>

namespace bench
{
namespace manual
{
enum class Stage : std::uint8_t
{
  Idle,
  Busy = 5,
  Done
};

inline char const *
to_string (Stage stage)
{
  // The input domain includes byte codes with no named enumerator.
  switch (static_cast<std::uint8_t> (stage))
    {
    case static_cast<std::uint8_t> (Stage::Idle):
      return "Idle";
    case static_cast<std::uint8_t> (Stage::Busy):
      return "Busy";
    case static_cast<std::uint8_t> (Stage::Done):
      return "Done";
    default:
      return "<Unknown>";
    }
}
} // namespace manual
} // namespace bench

#endif
