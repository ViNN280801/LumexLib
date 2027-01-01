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

#ifndef LUMEX_BENCHMARKS_FRAMING_SLIP_LOOP_HPP
#define LUMEX_BENCHMARKS_FRAMING_SLIP_LOOP_HPP

#include <cstdint>
#include <vector>

namespace bench
{
inline bool
slip_loop (std::vector<std::uint8_t> const &input,
           std::vector<std::uint8_t> &output)
{
  if (input.size () > 65536U)
    return false;

  output.push_back (0xC0);
  for (auto byte : input)
    {
      switch (byte)
        {
        case 0xC0:
          output.push_back (0xDB);
          output.push_back (0xDC);
          break;
        case 0xDB:
          output.push_back (0xDB);
          output.push_back (0xDD);
          break;
        default:
          output.push_back (byte);
          break;
        }
    }
  output.push_back (0xC0);
  return true;
}
} // namespace bench

#endif // LUMEX_BENCHMARKS_FRAMING_SLIP_LOOP_HPP
