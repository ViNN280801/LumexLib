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
 * @file LumexDbgHelp.hpp
 * @brief Serializes the Windows symbol handler and minidump writer.
 */
#ifndef LUMEX_CORE_UTILITY_DEBUG_DETAIL_HPP
#define LUMEX_CORE_UTILITY_DEBUG_DETAIL_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <new>
#include <string>

#if defined(_WIN32)
#include <windows.h>

#include <dbghelp.h>
#endif

#include "lumex/core/utility/macros/LumexKeywords.hpp"

#if defined(_MSC_VER)
#pragma comment(lib, "dbghelp.lib")
#endif

namespace lumex
{
namespace core
{
namespace utility
{
namespace debug
{
namespace detail
{
#if defined(_WIN32)
// Keep the executable's directory in UTF-16 for PDB lookup. The filesystem
// library itself depends on utility, so this header calls Win32 directly.
inline std::wstring
get_exe_directory () LUMEX_NOEXCEPT
{
  try
    {
      std::wstring path (MAX_PATH, L'\0');
      for (;;)
        {
          DWORD const len = GetModuleFileNameW (
              nullptr, &path[0], static_cast<DWORD> (path.size ()));
          if (len == 0)
            return {};
          if (len < path.size ())
            {
              path.resize (len);
              break;
            }
          // len == size: truncated (ERROR_INSUFFICIENT_BUFFER), try a larger
          // buffer up to the 32767 characters of a Windows path.
          if (path.size () >= 32768)
            return {};
          path.resize (path.size () * 2);
        }
      std::size_t const lastSlash = path.find_last_of (L"\\/");
      return (lastSlash != std::wstring::npos) ? path.substr (0, lastSlash + 1)
                                               : std::wstring{};
    }
  catch (...)
    {
      return {};
    }
}

// The crash handler needs these names without allocating. The prefix length
// includes the terminator, and a DWORD takes at most ten decimal digits.
template <std::size_t N>
inline std::array<wchar_t, N + 10>
dbghelp_object_name (wchar_t const (&prefix)[N], DWORD pid) LUMEX_NOEXCEPT
{
  std::array<wchar_t, N + 10> name{};
  std::copy_n (prefix, N - 1, name.begin ());
  std::size_t end = N;
  for (DWORD rest = pid; rest >= 10; rest /= 10)
    ++end;
  do
    {
      name[--end] = static_cast<wchar_t> (L'0' + pid % 10);
      pid /= 10;
    }
  while (pid != 0);
  return name;
}

/**
 * @brief Acquires exclusive, non-recursive access to DbgHelp.
 *
 * The logger can be built without the core libraries. A process-specific
 * kernel name lets independent DLLs, static libraries and header-only users
 * find the same mutex without sharing a C++ object or its destruction order.
 * The last caller closes the last handle. A crash handler uses a zero timeout
 * because the fault may have stopped a thread inside DbgHelp.
 */
class dbghelp_lock
{
public:
  explicit dbghelp_lock (DWORD timeout = 30000) LUMEX_NOEXCEPT
  {
    DWORD const pid = GetCurrentProcessId ();
    auto const mutexName = dbghelp_object_name (L"Local\\Lumex.DbgHelp.", pid);
    HANDLE const mutex = CreateMutexW (nullptr, FALSE, mutexName.data ());
    if (!mutex)
      return;
    DWORD const status = WaitForSingleObject (mutex, timeout);
    if (status != WAIT_OBJECT_0)
      {
        if (status == WAIT_ABANDONED)
          ReleaseMutex (mutex);
        CloseHandle (mutex);
        return;
      }
    m_mutex = mutex;

    // Win32 mutexes allow recursion. While the mutex is owned only a
    // callback on this thread can encounter an existing marker, even if
    // that callback came through another DLL.
    auto const markerName
        = dbghelp_object_name (L"Local\\Lumex.DbgHelp.Active.", pid);
    SetLastError (ERROR_SUCCESS);
    HANDLE const marker
        = CreateEventW (nullptr, TRUE, FALSE, markerName.data ());
    if (marker && GetLastError () == ERROR_ALREADY_EXISTS)
      CloseHandle (marker);
    else
      m_marker = marker;
  }

  ~dbghelp_lock ()
  {
    if (m_marker)
      CloseHandle (m_marker);
    if (m_mutex)
      {
        ReleaseMutex (m_mutex);
        CloseHandle (m_mutex);
      }
  }

  dbghelp_lock (dbghelp_lock const &) = delete;
  dbghelp_lock (dbghelp_lock &&) = delete;
  dbghelp_lock &operator= (dbghelp_lock const &) = delete;
  dbghelp_lock &operator= (dbghelp_lock &&) = delete;

  explicit
  operator bool () const LUMEX_NOEXCEPT
  {
    return m_marker != nullptr;
  }

  // DbgHelp holds the process session. Check it under the lock, including
  // after a DLL reload. Leave an existing search path alone and never tear
  // down the session while other modules may still need it.
  bool
  ensure_symbols () const LUMEX_NOEXCEPT
  {
    if (!m_marker)
      return false;
    HANDLE const process = GetCurrentProcess ();
    LUMEX_CONSTEXPR DWORD capacity = 32768;
    std::unique_ptr<wchar_t[]> path (new (std::nothrow) wchar_t[capacity]);
    if (!path)
      return false;
    if (SymGetSearchPathW (process, path.get (), capacity))
      return true;

    std::wstring const directory = get_exe_directory ();
    SymSetOptions (SymGetOptions () | SYMOPT_LOAD_LINES | SYMOPT_UNDNAME
                   | SYMOPT_DEFERRED_LOADS);
    return SymInitializeW (process,
                           directory.empty () ? nullptr : directory.c_str (),
                           TRUE)
           != FALSE;
  }

private:
  HANDLE m_mutex = nullptr;
  HANDLE m_marker = nullptr;
};
#endif
} // namespace detail
} // namespace debug
} // namespace utility
} // namespace core
} // namespace lumex

#endif // LUMEX_CORE_UTILITY_DEBUG_DETAIL_HPP
