#include <string>

#if defined(LUMEX_BENCH_LIBRARY)
#include "lumex/core/string/LumexString"
#else
#include <sstream>
#endif

std::string
label (std::string const &batch, int const vial)
{
#if defined(LUMEX_BENCH_LIBRARY)
  using lumex::core::string::utility::stringify;
  return stringify ("batch=", batch, " vial=", vial, " operator=lab");
#else
  std::ostringstream out;
  out << "batch=" << batch << " vial=" << vial << " operator=lab";
  return out.str ();
#endif
}
