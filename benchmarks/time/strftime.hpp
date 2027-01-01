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

#ifndef LUMEX_BENCHMARKS_TIME_STRFTIME_HPP
#define LUMEX_BENCHMARKS_TIME_STRFTIME_HPP

#include <ctime>
#include <stdexcept>
#include <string>

namespace bench
{
inline bool
local_time (std::time_t instant, std::tm &snapshot)
{
#if defined(_WIN32)
  return localtime_s (&snapshot, &instant) == 0;
#else
  return localtime_r (&instant, &snapshot) != nullptr;
#endif
}

inline std::string
format_time (std::time_t instant, std::string const &format)
{
  std::tm snapshot{};
  if (!local_time (instant, snapshot))
    {
#if defined(_WIN32)
      if (gmtime_s (&snapshot, &instant) != 0)
#else
      if (gmtime_r (&instant, &snapshot) == nullptr)
#endif
        return std::to_string (static_cast<long long> (instant));
    }
  char buffer[64];
  auto const size
      = std::strftime (buffer, sizeof (buffer), format.c_str (), &snapshot);
  if (size == 0)
    throw std::runtime_error ("Cannot format benchmark timestamp");
  return std::string (buffer, size);
}
} // namespace bench

#endif
