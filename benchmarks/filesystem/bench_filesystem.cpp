#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "common/measure.hpp"
#include "filename.hpp"
#include "lumex/core/filesystem/LumexFilesystem"

namespace
{
std::uint64_t
token (std::string const &text, std::size_t i)
{
  if (text.empty ())
    throw std::runtime_error ("Empty filename");
  return (static_cast<std::uint64_t> (text.size ()) << 8)
         | static_cast<unsigned char> (text.at (i % text.size ()));
}

void
run (char const *name, std::size_t length)
{
  std::vector<lumex::path> paths;
  std::vector<std::string> strings;
  std::size_t lumex_capacity = 0;
  std::size_t string_capacity = 0;
  for (char fill : std::string ("abcd"))
    {
      std::string const expected = std::string (length - 4, fill) + ".csv";
      strings.push_back ("data/" + expected);
      paths.emplace_back (strings.back ());
      auto const left = paths.back ().filename ().string ();
      auto const right = bench::filename (strings.back ());
      if (left != expected || right != expected)
        throw std::runtime_error ("Filename mismatch");
      lumex_capacity = (std::max) (lumex_capacity, left.capacity ());
      string_capacity = (std::max) (string_capacity, right.capacity ());
    }

  auto const from_path = [&paths] (std::size_t i) {
    auto const &input = paths.at (i % paths.size ());
    return token (input.filename ().string (), i / paths.size ());
  };
  auto const from_string = [&strings] (std::size_t i) {
    auto const &input = strings.at (i % strings.size ());
    return token (bench::filename (input), i / strings.size ());
  };
  bench::compare (name, strings.front ().size (), 32768, "Lumex",
                  lumex_capacity, from_path, "String", string_capacity,
                  from_string);
}
} // namespace

int
main ()
{
  run ("filename-8", 8);
  run ("filename-128", 128);
}
