#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>
#include <string>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "common/measure.hpp"
#include "compose.hpp"
#include "lumex/core/temporary/LumexTemporary"

namespace
{
std::uint64_t
token (lumex::path const &directory, std::size_t i)
{
  auto const &text = directory.native ();
  if (text.empty ())
    throw std::runtime_error ("Empty temporary path");
  return (static_cast<std::uint64_t> (text.size ()) << 8)
         | static_cast<unsigned char> (text.at (i % text.size ()));
}

void
run (char const *name, std::string const &base, std::string const &expected)
{
  auto const left = lumex_temporary::get_temp_directory_path ();
  auto const right = bench::compose_directory ();
  if (!left.is_absolute () || !right.is_absolute ()
      || left.native () != expected || right.native () != expected)
    throw std::runtime_error ("Temporary directory mismatch");

  auto const from_temporary = [] (std::size_t i) {
    return token (lumex_temporary::get_temp_directory_path (), i);
  };
  auto const from_components = [] (std::size_t i) {
    return token (bench::compose_directory (), i);
  };
  bench::compare (name, base.size (), 16384, "Lumex", sizeof (lumex::path),
                  from_temporary, "Composed", sizeof (lumex::path),
                  from_components);
}
} // namespace

int
main ()
{
#if defined(_WIN32)
  if (!SetEnvironmentVariableW (L"TMP", L"C:\\LumexBench\\")
      || !SetEnvironmentVariableW (L"TEMP", L"C:\\LumexBench\\"))
    throw std::runtime_error ("Cannot prepare temporary directory settings");
  run ("system", "C:\\LumexBench\\", "C:\\LumexBench\\Lumex\\");
#else
  if (setenv ("HOME", "/lumex-home", 1) != 0
      || setenv ("TMPDIR", "/lumex-tmp", 1) != 0 || unsetenv ("APPIMAGE") != 0)
    throw std::runtime_error ("Cannot prepare temporary directory settings");
  run ("home", "/lumex-home", "/lumex-home/Lumex/");
  if (setenv ("APPIMAGE", "1", 1) != 0)
    throw std::runtime_error ("Cannot prepare AppImage setting");
  run ("appimage", "/lumex-tmp", "/lumex-tmp/Lumex/");
#endif
}
