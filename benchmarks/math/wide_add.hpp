/*
 * MIT License
 *
 * Copyright (c) 2026 Vladislav Semykin <vladislav.semykin@gmail.com>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#ifndef LUMEX_BENCHMARKS_MATH_WIDE_ADD_HPP
#define LUMEX_BENCHMARKS_MATH_WIDE_ADD_HPP

#include <cstdint>
#include <limits>

namespace bench
{
enum class add_status : std::int32_t
{
  success,
  overflow
};

struct sum_t
{
  std::int32_t value;
  add_status status;
};

inline sum_t
wide_add (std::int32_t a, std::int32_t b)
{
  using limits = std::numeric_limits<std::int32_t>;
  std::int64_t const sum = static_cast<std::int64_t> (a) + b;
  if (sum < (limits::min) () || sum > (limits::max) ())
    return { 0, add_status::overflow };
  return { static_cast<std::int32_t> (sum), add_status::success };
}
} // namespace bench

#endif // LUMEX_BENCHMARKS_MATH_WIDE_ADD_HPP
