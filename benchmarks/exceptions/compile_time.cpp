#include <cstdint>
#include <string>

#if defined(LUMEX_BENCH_LIBRARY)
#include "lumex/core/exceptions/LumexExceptionWrapper.hpp"
#else
#include "try_call.hpp"
#endif

std::uint32_t
lookup_channel (std::string const &known, std::string const &unknown,
                std::uint32_t (*fn) (std::uint32_t), std::uint32_t input)
{
#if defined(LUMEX_BENCH_LIBRARY)
  return lumex::core::exceptions::Wrapper::exception_wrapper (
      known, unknown, fn, input);
#else
  return bench::try_call (known, unknown, fn, input);
#endif
}
