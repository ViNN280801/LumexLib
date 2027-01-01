#include <ctime>
#include <string>

#if defined(LUMEX_BENCH_LIBRARY)
#include "lumex/core/time/LumexTime"
#else
#include "strftime.hpp"
#endif

std::string
display_timestamp (std::time_t instant, std::string const &format)
{
#if defined(LUMEX_BENCH_LIBRARY)
  return lumex_time::timestamp (instant, format);
#else
  return bench::format_time (instant, format);
#endif
}
