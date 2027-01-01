#include <string>

#if defined(LUMEX_BENCH_LIBRARY)
#include "lumex/core/filesystem/LumexFilesystem"
using input_path = lumex::path;
#else
#include "filename.hpp"
using input_path = std::string;
#endif

std::string
extract_filename (input_path const &input)
{
#if defined(LUMEX_BENCH_LIBRARY)
  return input.filename ().string ();
#else
  return bench::filename (input);
#endif
}
