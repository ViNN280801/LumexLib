#include <string>

#if defined(LUMEX_BENCH_LIBRARY)
#include "lumex/core/interprocess/LumexInterprocess"
using lock_type = lumex::core::interprocess::lock::interprocess_lock;
using path_type = lock_type::path_t;
#else
#include "read_stream.hpp"
using path_type = std::string;
#endif

std::string
read_payload (path_type const &path)
{
#if defined(LUMEX_BENCH_LIBRARY)
  return lock_type::read_payload (path).value ();
#else
  return bench::read_stream (path.c_str ());
#endif
}
