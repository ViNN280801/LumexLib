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

#ifndef LUMEX_BENCHMARKS_EXCEPTIONS_TRY_CALL_HPP
#define LUMEX_BENCHMARKS_EXCEPTIONS_TRY_CALL_HPP

#include <cstdint>
#include <exception>
#include <iostream>
#include <string>

namespace bench
{
inline std::uint32_t
try_call (std::string const &known, std::string const &unknown,
          std::uint32_t (*fn) (std::uint32_t), std::uint32_t input)
{
  try
    {
      return fn (input);
    }
  catch (std::exception const &error)
    {
      std::cerr << known << ". Reason: " << error.what () << '\n';
    }
  catch (...)
    {
      std::cerr << unknown << '\n';
    }
  return 0;
}
} // namespace bench

#endif
