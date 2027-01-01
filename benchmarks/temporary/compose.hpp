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

#ifndef LUMEX_BENCHMARKS_TEMPORARY_COMPOSE_HPP
#define LUMEX_BENCHMARKS_TEMPORARY_COMPOSE_HPP

#include <stdexcept>
#include <string>

#if !defined(_WIN32)
#include "lumex/core/environment/LumexEnvironment"
#endif
#include "lumex/core/filesystem/LumexFilesystem"

namespace bench
{
inline lumex::path
compose_directory ()
{
#if !defined(_WIN32)
  if (lumex_environment::get ("APPIMAGE").value.empty ())
    {
      std::string const home = lumex_environment::get ("HOME").value;
      if (home.empty ())
        throw std::runtime_error ("Missing home directory");
      auto directory = lumex::path (home) / "Lumex";
      directory += lumex::path::preferred_separator;
      return directory;
    }
#endif
  auto directory = lumex::filesystem::temp_directory_path ().value () / "Lumex";
  directory += lumex::path::preferred_separator;
  return directory;
}
} // namespace bench

#endif
