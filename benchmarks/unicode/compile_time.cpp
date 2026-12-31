#include <string>

#if defined(LUMEX_BENCH_LIBRARY)
#include "lumex/core/unicode/LumexUnicode"
namespace conversion = lumex::core::unicode::convert;
#else
#include "win32.hpp"
namespace conversion = win32;
#endif

std::wstring
decode (std::string const &text)
{
  return conversion::to_wide (text);
}

std::string
encode (std::wstring const &text)
{
  return conversion::to_utf8 (text);
}
