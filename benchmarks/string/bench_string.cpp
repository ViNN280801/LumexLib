#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>

#include "common/measure.hpp"
#include "lumex/core/string/LumexString"

namespace
{
std::string
label (std::string const &batch, int const vial)
{
  using lumex::core::string::utility::stringify;
  return stringify ("batch=", batch, " vial=", vial, " operator=lab");
}

std::string
stream_label (std::string const &batch, int const vial)
{
  std::ostringstream out;
  out << "batch=" << batch << " vial=" << vial << " operator=lab";
  return out.str ();
}

std::uint64_t
consume (std::string const &text)
{
  std::uint64_t token = text.size ();
  for (char c : text)
    token = token * 31 + static_cast<unsigned char> (c);
  return token;
}
} // namespace

int
main ()
{
  std::locale::global (std::locale::classic ());
  std::array<std::string, 4> const batches
      = { { "B-104", "A-003", "C-240", "D-801" } };
  std::array<int, 4> const vials = { { 12, 1, 105, 99 } };
  std::array<char const *, 4> const expected = { {
      "batch=B-104 vial=12 operator=lab",
      "batch=A-003 vial=1 operator=lab",
      "batch=C-240 vial=105 operator=lab",
      "batch=D-801 vial=99 operator=lab",
  } };
  std::size_t lumex_bytes = 0;
  std::size_t stream_bytes = 0;
  for (std::size_t i = 0; i < batches.size (); ++i)
    {
      auto const text = label (batches[i], vials[i]);
      auto const reference = stream_label (batches[i], vials[i]);
      if (text != expected[i] || reference != expected[i])
        throw std::runtime_error ("Run label mismatch");
      lumex_bytes = (std::max) (lumex_bytes, text.capacity ());
      stream_bytes = (std::max) (stream_bytes, reference.capacity ());
    }

  auto const stringify = [&batches, &vials] (std::size_t i) -> std::uint64_t {
    auto const index = i % batches.size ();
    return consume (label (batches[index], vials[index]));
  };
  auto const stream = [&batches, &vials] (std::size_t i) -> std::uint64_t {
    auto const index = i % batches.size ();
    return consume (stream_label (batches[index], vials[index]));
  };
  bench::compare ("run-label", batches.front ().size () + sizeof (int),
                  32768U, "Lumex", lumex_bytes, stringify, "Stream",
                  stream_bytes, stream);
}
