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

#ifndef LUMEX_BENCHMARKS_ENVIRONMENT_NATIVE_ENVIRONMENT_HPP
#define LUMEX_BENCHMARKS_ENVIRONMENT_NATIVE_ENVIRONMENT_HPP

#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace bench
{
static std::string
native_get_or (char const *key, std::string const &fallback)
{
  static std::mutex mutex;
  std::lock_guard<std::mutex> guard (mutex);
#if defined(_WIN32)
  int const units = MultiByteToWideChar (CP_UTF8, MB_ERR_INVALID_CHARS, key,
                                         -1, nullptr, 0);
  if (units <= 1)
    return fallback;
  std::wstring name (static_cast<std::size_t> (units), L'\0');
  if (MultiByteToWideChar (CP_UTF8, MB_ERR_INVALID_CHARS, key, -1, &name[0],
                           units) != units)
    return fallback;
  SetLastError (ERROR_SUCCESS);
  DWORD const size = GetEnvironmentVariableW (name.c_str (), nullptr, 0);
  if (size == 0)
    return GetLastError () == ERROR_SUCCESS ? std::string () : fallback;
  if (size > 32767)
    return fallback;

  std::unique_ptr<wchar_t[]> buffer (new wchar_t[size]);
  SetLastError (ERROR_SUCCESS);
  DWORD const read
      = GetEnvironmentVariableW (name.c_str (), buffer.get (), size);
  if (read == 0)
    return GetLastError () == ERROR_SUCCESS ? std::string () : fallback;
  if (read >= size)
    return fallback;
  int const count = static_cast<int> (read);
  int const bytes = WideCharToMultiByte (CP_UTF8, WC_ERR_INVALID_CHARS,
                                         buffer.get (), count, nullptr, 0,
                                         nullptr, nullptr);
  if (bytes <= 0)
    return fallback;
  std::string result (static_cast<std::size_t> (bytes), '\0');
  if (WideCharToMultiByte (CP_UTF8, WC_ERR_INVALID_CHARS, buffer.get (), count,
                           &result[0], bytes, nullptr, nullptr) != bytes)
    result = fallback;
  return result;
#else
  char const *value = std::getenv (key);
  if (!value)
    return fallback;
  auto const length = std::strlen (value);
  if (length > 32767)
    return fallback;
  return std::string (value, length);
#endif
}
} // namespace bench

#endif
