#include <cstdint>
#include <vector>

#if defined(LUMEX_BENCH_LIBRARY)
#include "lumex/core/framing/LumexFraming"
#else
#include "slip_loop.hpp"
#endif

bool
append_slip (std::vector<std::uint8_t> const &input,
             std::vector<std::uint8_t> &output)
{
#if defined(LUMEX_BENCH_LIBRARY)
  namespace fr = lumex::core::framing;
  fr::slip::slip_codec const codec;
  return codec.encode (fr::codec::bytes_view_t (input), output).has_value ();
#else
  return bench::slip_loop (input, output);
#endif
}
