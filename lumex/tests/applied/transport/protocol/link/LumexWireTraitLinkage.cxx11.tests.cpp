#include <gtest/gtest.h>

#include "lumex/applied/transport/protocol/link/LumexWire.hpp"
#include "lumex/core/framing/LumexFraming"

// Keep an address even when optimization would fold a reference to a constant.
TEST (LumexWireTraitLinkage, CanReadFlagsByAddress)
{
  using lumex::applied::transport::protocol::detail::wire_select_t;
  using codec_t = lumex::core::framing::slip::slip_codec;
  struct wire_t
  {
    using codec_type = codec_t;
    static codec_type
    make_codec ()
    {
      return codec_type ();
    }
  };
  bool const *volatile flag = &wire_select_t<int>::known;
  EXPECT_FALSE (*flag);
  flag = &wire_select_t<wire_t>::known;
  EXPECT_TRUE (*flag);
  flag = &wire_select_t<codec_t>::known;
  EXPECT_TRUE (*flag);
}
