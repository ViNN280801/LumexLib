#if defined(LUMEX_BENCH_LIBRARY)
#include "lumex/core/temporary/LumexTemporary"
#else
#include "compose.hpp"
#endif

lumex::path
scratch_directory ()
{
#if defined(LUMEX_BENCH_LIBRARY)
  return lumex_temporary::get_temp_directory_path ();
#else
  return bench::compose_directory ();
#endif
}
