#ifndef LUMEX_BENCHMARKS_UNICODE_WIN32_HPP
#define LUMEX_BENCHMARKS_UNICODE_WIN32_HPP

#include <climits>
#include <cstddef>
#include <stdexcept>
#include <string>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace win32
{
inline int
checked_length (std::size_t units)
{
  if (units > static_cast<std::size_t> (INT_MAX))
    throw std::length_error ("Input exceeds the Win32 length limit");
  return static_cast<int> (units);
}

inline std::wstring
to_wide (std::string const &text)
{
  if (text.empty ())
    return {};
  int const length = checked_length (text.size ());
  int const count
      = ::MultiByteToWideChar (CP_UTF8, 0, text.data (), length, nullptr, 0);
  if (count <= 0)
    throw std::runtime_error ("MultiByteToWideChar sizing failed");
  std::wstring result;
  result.resize (static_cast<std::size_t> (count));
  if (::MultiByteToWideChar (CP_UTF8, 0, text.data (), length, &result[0],
                             count)
      != count)
    throw std::runtime_error ("MultiByteToWideChar conversion failed");
  return result;
}

inline std::string
to_utf8 (std::wstring const &text)
{
  if (text.empty ())
    return {};
  int const length = checked_length (text.size ());
  int const count = ::WideCharToMultiByte (CP_UTF8, 0, text.data (), length,
                                          nullptr, 0, nullptr, nullptr);
  if (count <= 0)
    throw std::runtime_error ("WideCharToMultiByte sizing failed");
  std::string result;
  result.resize (static_cast<std::size_t> (count));
  if (::WideCharToMultiByte (CP_UTF8, 0, text.data (), length, &result[0],
                             count, nullptr, nullptr)
      != count)
    throw std::runtime_error ("WideCharToMultiByte conversion failed");
  return result;
}
} // namespace win32

#endif
