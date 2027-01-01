#include <algorithm>
#include <clocale>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <locale>
#include <stdexcept>
#include <string>
#include <vector>

#include "common/measure.hpp"
#include "lumex/core/time/LumexTime"
#include "strftime.hpp"

namespace
{
void
prepare_clock ()
{
  std::locale::global (std::locale::classic ());
  if (!std::setlocale (LC_ALL, "C"))
    throw std::runtime_error ("Cannot select C locale");
#if defined(_WIN32)
  if (_putenv_s ("TZ", "UTC0") != 0)
    throw std::runtime_error ("Cannot select UTC");
  _tzset ();
#else
  if (setenv ("TZ", "UTC0", 1) != 0)
    throw std::runtime_error ("Cannot select UTC");
  tzset ();
#endif
}

std::uint64_t
token (std::string const &text, std::size_t i)
{
  if (text.empty ())
    throw std::runtime_error ("Empty timestamp");
  return (static_cast<std::uint64_t> (text.size ()) << 8)
         | static_cast<unsigned char> (text.at (i % text.size ()));
}

void
run (char const *name, std::string const &format,
     std::vector<std::string> const &expected)
{
  std::vector<std::time_t> const times = { 946684800, 951827696, 978307200,
                                           1704153599 };
  std::size_t lumex_capacity = 0;
  std::size_t strftime_capacity = 0;
  for (std::size_t i = 0; i < times.size (); ++i)
    {
      auto const instant = times.at (i);
      std::tm snapshot{};
      if (!bench::local_time (instant, snapshot))
        throw std::runtime_error ("Cannot convert local time");
      auto const left = lumex_time::timestamp (instant, format);
      auto const right = bench::format_time (instant, format);
      if (left != expected.at (i) || right != expected.at (i))
        throw std::runtime_error ("Timestamp mismatch");
      lumex_capacity = (std::max) (lumex_capacity, left.capacity ());
      strftime_capacity = (std::max) (strftime_capacity, right.capacity ());
    }

  auto const from_lumex = [&] (std::size_t i) {
    return token (lumex_time::timestamp (times.at (i % times.size ()), format),
                  i / times.size ());
  };
  auto const from_strftime = [&] (std::size_t i) {
    return token (bench::format_time (times.at (i % times.size ()), format),
                  i / times.size ());
  };
  bench::compare (name, sizeof (std::time_t) + format.size (), 8192, "Lumex",
                  lumex_capacity, from_lumex, "Strftime", strftime_capacity,
                  from_strftime);
}
} // namespace

int
main ()
{
  prepare_clock ();
  run ("date", "%Y%m%d", { "20000101", "20000229", "20010101", "20240101" });
  run ("date-time", "%Y-%m-%d %H:%M:%S",
       { "2000-01-01 00:00:00", "2000-02-29 12:34:56",
         "2001-01-01 00:00:00", "2024-01-01 23:59:59" });
}
