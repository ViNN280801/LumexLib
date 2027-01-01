#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "common/measure.hpp"
#include "lumex/core/environment/LumexEnvironment"
#include "native_environment.hpp"

namespace
{
std::uint64_t
token (std::string const &value, std::size_t i)
{
  if (value.empty ())
    throw std::runtime_error ("Empty environment result");
  return (static_cast<std::uint64_t> (value.size ()) << 8)
         | static_cast<unsigned char> (value.at (i % value.size ()));
}

void
run (char const *name, char const *value)
{
  char const key[] = "LUMEX_BENCH_READ";
  std::string const fallback = "fallback";
  if (!lumex_environment::set (key, value))
    throw std::runtime_error ("Cannot prepare environment");
  auto const saved = lumex_environment::get (key);
  if (value)
    {
      if (!saved || saved.value != value || saved.value == fallback)
        throw std::runtime_error ("Environment value mismatch");
    }
  else
    {
#if defined(_WIN32)
      int const missing = ERROR_ENVVAR_NOT_FOUND;
#else
      int const missing = -2;
#endif
      if (saved || saved.error_code != missing)
        throw std::runtime_error ("Expected a missing variable");
    }

  std::string const expected = value ? std::string (value) : fallback;
  auto const left = lumex_environment::get_or (key, fallback);
  auto const right = bench::native_get_or (key, fallback);
  if (left != expected || right != expected)
    throw std::runtime_error ("Environment lookup mismatch");

  auto const lumex_read = [&] (std::size_t i) {
    return token (lumex_environment::get_or (key, fallback), i);
  };
  auto const native_read = [&] (std::size_t i) {
    return token (bench::native_get_or (key, fallback), i);
  };
  bench::compare (name, sizeof (key) - 1, 16384, "Lumex", left.capacity (),
                  lumex_read, "Native", right.capacity (), native_read);
}
} // namespace

int
main ()
{
  std::string const long_value (128, 'a');
  run ("hit-8", "run-0123");
  run ("hit-128", long_value.c_str ());
  run ("absent", nullptr);
}
