#include <vector>

#include <gtest/gtest.h>

#include "lumex/core/framing/LumexFraming"

namespace fr = lumex::core::framing;

TEST (LumexFramingLiteralTest, BoundedBuffersAndPipelines)
{
#if defined(__cpp_lib_constexpr_vector)                                       \
    && __cpp_lib_constexpr_vector >= 201907L
  constexpr fr::codec::detail::frame_buffer frame (13);
  constexpr fr::slip::slip_codec slip;
  constexpr fr::cobs::cobs_codec cobs;
  constexpr fr::length::length_prefix_codec length;
  using pipeline
      = fr::stage::pipeline<fr::slip::slip_codec, fr::stage::ascii_hex_stage>;
  constexpr pipeline defaults;
  constexpr pipeline explicit_stage (fr::slip::slip_options_t{},
                                     fr::stage::ascii_hex_stage{});
  static_assert (frame.max_size () == 13, "buffer bound");
  EXPECT_EQ (frame.size (), 0u);
  EXPECT_FALSE (frame.dropping ());
#else
  GTEST_SKIP () << "constexpr vector unavailable";
#endif
}

TEST (LumexFramingLiteralTest, DecoderTablesHaveTemporaryStorage)
{
#if defined(__cpp_lib_constexpr_vector)                                       \
    && __cpp_lib_constexpr_vector >= 201907L
  static_assert (
      []
        {
          fr::delimiter::delimiter_options_t delimiters;
          delimiters.rx_delimiter = { 1, 2, 1, 2 };
          fr::delimiter::delimiter_codec delimiter (delimiters);
          fr::header::header_options_t options;
          options.tx_preamble = { 0xAA };
          options.rx_preamble = options.tx_preamble;
          options.length_offset = 1;
          options.header_size = 3;
          fr::header::header_codec<> header (options);
          fr::modbus_rtu::modbus_rtu_options_t rtu;
          fr::modbus_rtu::modbus_rtu_codec codec (rtu);
          return rtu.functions.size () == 8
                 && rtu.functions.front ().code == 1;
        }(),
      "decoder tables must be released before constant evaluation ends");
  EXPECT_EQ (fr::modbus_rtu::modbus_rtu_options_t ().functions.size (), 8u);
#else
  GTEST_SKIP () << "constexpr vector unavailable";
#endif
}
