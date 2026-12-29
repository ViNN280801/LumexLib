#include <algorithm>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include <windows.h>

#include "lumex/applied/serial/resolver/detail/LumexProcessImage.hpp"
#include "lumex/tests/support/LumexTestCyrillicCopy.hpp"

namespace
{
using lumex::applied::serial::resolver::port_holder_info_t;
using lumex::applied::serial::resolver::detail::query_process_image;

// Model one Win32 call at a time. The resolver owns the retry policy.
port_holder_info_t
lookup (std::wstring const &path, std::vector<DWORD> &capacities)
{
  return query_process_image (
      GetCurrentProcess (), 317,
      [&] (HANDLE process, DWORD flags, wchar_t *buffer, DWORD *size) -> BOOL
        {
          EXPECT_EQ (process, GetCurrentProcess ());
          EXPECT_EQ (flags, 0u);
          capacities.push_back (*size);
          if (capacities.size () > 7)
            {
              ADD_FAILURE () << "exceeded the path length limit";
              SetLastError (ERROR_INVALID_PARAMETER);
              return FALSE;
            }
          if (*size <= path.size ())
            {
              *size = 0;
              SetLastError (ERROR_INSUFFICIENT_BUFFER);
              return FALSE;
            }
          std::copy_n (path.c_str (), path.size () + 1, buffer);
          *size = static_cast<DWORD> (path.size ());
          return TRUE;
        });
}

void
expect_pid_only (port_holder_info_t const &result)
{
  EXPECT_EQ (result.pid, 317u);
  EXPECT_EQ (result.exe_name, "PID 317");
  EXPECT_TRUE (result.exe_path.empty ());
}

TEST (LumexProcessImageTest, ReadsTheCurrentProcessImage)
{
  namespace copy = lumex_test::cyrillic_copy;
  auto const result
      = query_process_image (GetCurrentProcess (), GetCurrentProcessId (),
                             QueryFullProcessImageNameW);
  std::string const path = copy::to_utf8 (copy::self_path ());
  ASSERT_FALSE (path.empty ());
  EXPECT_EQ (result.pid, GetCurrentProcessId ());
  EXPECT_EQ (result.exe_path, path);
  EXPECT_EQ (result.exe_name, path.substr (path.find_last_of ("\\/") + 1));
}

TEST (LumexProcessImageTest, GrowsForTheTerminatorAndPreservesTheUtf8Name)
{
  std::wstring const path
      = L"C:\\" + std::wstring (503, L'a') + L"\\\u0416.exe";
  ASSERT_EQ (path.size (), 512u);
  std::vector<DWORD> sizes;
  auto const result = lookup (path, sizes);
  EXPECT_EQ (sizes, (std::vector<DWORD>{ 512, 1024 }));
  EXPECT_EQ (result.pid, 317u);
  EXPECT_EQ (result.exe_path, lumex_test::cyrillic_copy::to_utf8 (path));
  EXPECT_EQ (result.exe_name, "\xD0\x96.exe");
}

TEST (LumexProcessImageTest, AcceptsTheLastPathThatFits)
{
  std::wstring const path = std::wstring (32761, L'a') + L"/x.exe";
  std::vector<DWORD> sizes;
  auto const result = lookup (path, sizes);
  EXPECT_EQ (sizes, (std::vector<DWORD>{ 512, 1024, 2048, 4096, 8192, 16384,
                                         32768 }));
  EXPECT_EQ (result.exe_path.size (), 32767u);
  EXPECT_EQ (result.exe_name, "x.exe");
}

TEST (LumexProcessImageTest, StopsAtTheWindowsPathLimit)
{
  std::vector<DWORD> sizes;
  expect_pid_only (lookup (std::wstring (32768, L'a'), sizes));
  ASSERT_EQ (sizes.size (), 7u);
  EXPECT_EQ (sizes.back (), 32768u);
}

TEST (LumexProcessImageTest, DoesNotRetryAccessDeniedOrQueryANullHandle)
{
  unsigned calls = 0;
  auto const denied = [&] (HANDLE, DWORD, wchar_t *, DWORD *) -> BOOL
    {
      ++calls;
      SetLastError (ERROR_ACCESS_DENIED);
      return FALSE;
    };
  expect_pid_only (query_process_image (nullptr, 317, denied));
  EXPECT_EQ (calls, 0u);
  expect_pid_only (query_process_image (GetCurrentProcess (), 317, denied));
  EXPECT_EQ (calls, 1u);
}

TEST (LumexProcessImageTest, RefusesAnUnpairedSurrogateOrEmptyImage)
{
  std::vector<DWORD> sizes;
  std::wstring path = L"C:\\odd";
  path.push_back (static_cast<wchar_t> (0xD800));
  path += L"\\x.exe";
  expect_pid_only (lookup (path, sizes));
  expect_pid_only (lookup (L"", sizes));
  EXPECT_EQ (sizes, (std::vector<DWORD>{ 512, 512 }));
}
} // namespace
