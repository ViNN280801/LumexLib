#include <string>

#if defined(LUMEX_BENCH_LIBRARY)
#include "lumex/core/environment/LumexEnvironment"
#else
#include "native_environment.hpp"
#endif

std::string
read_setting (char const *key, std::string const &fallback)
{
#if defined(LUMEX_BENCH_LIBRARY)
  return lumex_environment::get_or (key, fallback);
#else
  return bench::native_get_or (key, fallback);
#endif
}
