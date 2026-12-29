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

/**
 * @file LumexProcessImage.hpp
 * @brief Internal Windows executable lookup for a serial port holder.
 */
#ifndef LUMEX_APPLIED_SERIAL_RESOLVER_DETAIL_HPP
#define LUMEX_APPLIED_SERIAL_RESOLVER_DETAIL_HPP

#if defined(_WIN32)
#include <cstddef>
#include <string>

#include <windows.h>

#include "lumex/applied/serial/resolver/LumexPortProcessResolver.hpp"
#include "lumex/core/utility/util/LumexUtf8FileName.hpp"

namespace lumex
{
namespace applied
{
namespace serial
{
namespace resolver
{
namespace detail
{
/**
 * @brief Read the executable path and basename of a port holder.
 * @param process Borrowed process handle, or null if the open failed.
 * @param pid Process identifier from the handle table.
 * @param query QueryFullProcessImageNameW or a callable with its contract.
 * @return The PID alone identifies the holder if the path is unavailable
 * or contains an unpaired surrogate. Repairing it could name another file.
 */
template <typename Query>
port_holder_info_t
query_process_image (HANDLE process, DWORD pid, Query query)
{
  port_holder_info_t result{};
  result.pid = pid;
  if (process != nullptr)
    {
      // Capacity includes the terminator. The returned length excludes it.
      std::wstring path (512, L'\0');
      for (;;)
        {
          DWORD size = static_cast<DWORD> (path.size ());
          if (query (process, 0, &path[0], &size) == 0)
            {
              if (::GetLastError () != ERROR_INSUFFICIENT_BUFFER
                  || path.size () >= 32768)
                break;
              path.resize (path.size () * 2);
              continue;
            }
          if (size == 0 || size >= path.size ())
            break;
          path.resize (size);
          if (!::lumex::core::utility::utf8_file_name::from_wide (
                  path, result.exe_path))
            break;
          std::size_t const last = result.exe_path.find_last_of ("/\\");
          result.exe_name
              = last != std::string::npos && last + 1 < result.exe_path.size ()
                    ? result.exe_path.substr (last + 1)
                    : result.exe_path;
          return result;
        }
    }
  result.exe_name = "PID " + std::to_string (pid);
  return result;
}
} // namespace detail
} // namespace resolver
} // namespace serial
} // namespace applied
} // namespace lumex
#endif // defined(_WIN32)

#endif // !LUMEX_APPLIED_SERIAL_RESOLVER_DETAIL_HPP
