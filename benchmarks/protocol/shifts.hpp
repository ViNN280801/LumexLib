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

#ifndef LUMEX_BENCHMARKS_PROTOCOL_SHIFTS_HPP
#define LUMEX_BENCHMARKS_PROTOCOL_SHIFTS_HPP

#include <cstddef>
#include <cstdint>
#include <vector>

namespace bench
{
enum class status : std::uint16_t
{
  success,
  truncated,
  trailing_bytes
};

struct shift_result_t
{
  std::uint32_t ticks;
  std::uint16_t level;
  status state;
};

inline shift_result_t
decode_shifts (std::vector<std::uint8_t> const &input)
{
  if (input.size () < 6)
    return { 0, 0, status::truncated };
  if (input.size () > 6)
    return { 0, 0, status::trailing_bytes };
  auto const byte = [&] (std::size_t i) -> std::uint32_t { return input[i]; };
  return { byte (0) | (byte (1) << 8) | (byte (2) << 16) | (byte (3) << 24),
           static_cast<std::uint16_t> ((byte (4) << 8) | byte (5)),
           status::success };
}
} // namespace bench

#endif
