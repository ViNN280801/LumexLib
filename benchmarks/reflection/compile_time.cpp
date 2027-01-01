#include <cstdint>

#if defined(LUMEX_BENCH_LIBRARY)
#include "generated_stage.hpp"
#else
#include "manual_stage.hpp"
#endif

char const *
stage_label (std::uint8_t code)
{
#if defined(LUMEX_BENCH_LIBRARY)
  return bench::generated::to_string (
      static_cast<bench::generated::Stage> (code));
#else
  return bench::manual::to_string (static_cast<bench::manual::Stage> (code));
#endif
}
