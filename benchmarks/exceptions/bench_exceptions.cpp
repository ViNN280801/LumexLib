#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>

#include "common/measure.hpp"
#include "lumex/core/exceptions/LumexExceptionWrapper.hpp"
#include "try_call.hpp"

namespace
{
using lookup = std::uint32_t (*) (std::uint32_t);

std::uint32_t
channel (std::uint32_t index)
{
  if (index >= 256U)
    throw std::out_of_range ("no such channel");
  return index + 1U;
}
} // namespace

int
main ()
{
  using lumex::core::exceptions::Wrapper::exception_wrapper;

  std::string const known = "Lookup";
  std::string const unknown = "Unknown failure";
  // Both paths must allow for a throwing callee even on valid inputs.
  lookup volatile target = channel;
  auto const wrapped = [&] (std::size_t i) -> std::uint64_t {
    lookup const fn = target;
    return exception_wrapper (known, unknown, fn,
                              static_cast<std::uint32_t> (i % 256U));
  };
  auto const direct = [&] (std::size_t i) -> std::uint64_t {
    lookup const fn = target;
    return bench::try_call (known, unknown, fn,
                            static_cast<std::uint32_t> (i % 256U));
  };

  for (std::size_t i = 0; i < 256U; ++i)
    if (wrapped (i) != i + 1U || direct (i) != i + 1U)
      throw std::runtime_error ("Channel lookup mismatch");

  std::size_t const bytes = sizeof (known) + sizeof (unknown);
  bench::compare ("lookup-ok", sizeof (std::uint32_t), 1048576U, "Lumex",
                  bytes, wrapped, "TryCatch", bytes, direct);
}
