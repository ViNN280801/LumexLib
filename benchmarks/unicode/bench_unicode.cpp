#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <type_traits>

#include "common/measure.hpp"
#include "lumex/core/unicode/LumexUnicode"
#include "win32.hpp"

namespace
{
namespace convert = lumex::core::unicode::convert;

template <class Text>
Text
repeat (Text const &block, std::size_t count)
{
  Text result;
  result.reserve (block.size () * count);
  for (std::size_t i = 0; i < count; ++i)
    result += block;
  return result;
}

template <class Text>
std::size_t
checked_bytes (Text const &result, Text const &expected)
{
  if (result != expected)
    throw std::runtime_error ("Unexpected Unicode conversion result");
  return (result.capacity () + 1) * sizeof (typename Text::value_type);
}

template <class Text>
std::uint64_t
token (Text const &result, std::size_t i)
{
  using Unit = typename std::make_unsigned<typename Text::value_type>::type;
  return (static_cast<std::uint64_t> (result.size ()) << 16)
         | static_cast<Unit> (result[i % result.size ()]);
}

template <class Input, class Output>
void
run_case (char const *name, Input const &input, Output const &expected,
          std::size_t iterations, Output (*library) (Input const &),
          Output (*windows) (Input const &))
{
  std::size_t const left = checked_bytes (library (input), expected);
  std::size_t const right = checked_bytes (windows (input), expected);
  bench::compare (
      name, input.size () * sizeof (typename Input::value_type), iterations,
      "Lumex", left, [&] (std::size_t i) { return token (library (input), i); },
      "Win32", right,
      [&] (std::size_t i) { return token (windows (input), i); });
}
} // namespace

int
main ()
{
  static_assert (sizeof (wchar_t) == 2, "The Win32 comparison needs UTF-16");
  // Independent spellings keep a dropped embedded zero or surrogate visible.
  std::string const mixed ("A\0\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80/1234", 16);
  std::wstring const wide (L"A\0\x00E9\x20AC\xD83D\xDE00/1234", 11);
  std::string const ascii = repeat (std::string ("log/42/item=1024"), 256);
  std::wstring const ascii_wide
      = repeat (std::wstring (L"log/42/item=1024"), 256);
  std::string const block = repeat (mixed, 256);
  std::wstring const block_wide = repeat (wide, 256);

  run_case ("to_wide short mixed", mixed, wide, 100000, convert::to_wide,
            win32::to_wide);
  run_case ("to_utf8 short mixed", wide, mixed, 100000, convert::to_utf8,
            win32::to_utf8);
  run_case ("to_wide ASCII", ascii, ascii_wide, 1024, convert::to_wide,
            win32::to_wide);
  run_case ("to_utf8 ASCII", ascii_wide, ascii, 1024, convert::to_utf8,
            win32::to_utf8);
  run_case ("to_wide mixed", block, block_wide, 1024, convert::to_wide,
            win32::to_wide);
  run_case ("to_utf8 mixed", block_wide, block, 1024, convert::to_utf8,
            win32::to_utf8);
}
