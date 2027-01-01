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

#ifndef LUMEX_BENCHMARKS_INTERPROCESS_READ_STREAM_HPP
#define LUMEX_BENCHMARKS_INTERPROCESS_READ_STREAM_HPP

#include <array>
#include <cstddef>
#include <fstream>
#include <stdexcept>
#include <string>

namespace bench
{
inline std::string
read_stream (char const *path)
{
  std::ifstream file (path, std::ios::binary);
  if (!file)
    throw std::runtime_error ("Cannot open payload");

  std::string text;
  std::array<char, 4096> block;
  while (text.size () < 65536U)
    {
      file.read (block.data (), static_cast<std::streamsize> (block.size ()));
      if (file.bad () || (file.fail () && !file.eof ()))
        throw std::runtime_error ("Cannot read payload");
      text.append (block.data (), static_cast<std::size_t> (file.gcount ()));
      if (file.eof ())
        break;
    }
  return text;
}
} // namespace bench

#endif // LUMEX_BENCHMARKS_INTERPROCESS_READ_STREAM_HPP
