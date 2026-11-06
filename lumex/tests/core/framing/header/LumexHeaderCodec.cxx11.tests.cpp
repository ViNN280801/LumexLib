// header_codec (lumex/core/framing/header) with the frames of a binary
// device protocol (device M2): [PRE:2][VAR:2][SIZE:2][CMD:2][DATA][CRC32],
// little endian, one preamble to the device and another from it,
// CRC-32/MPEG-2 over PRE..DATA with every 4-byte word reversed, written
// little endian; a reply carries the code of its request. Six reference
// pairs of a command and its reply.
//
// The protocol below was intentionally altered (names, codes, constants,
// strings) for NDA reasons; it does not describe any real device.
// The field layout, the widths and the check algorithm are kept; the
// preambles, codes, strings and values are not those of a product, and
// the CRCs are recomputed.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/core/framing/header/LumexHeaderCodec.hpp"

#include "lumex/tests/core/framing/LumexFramingTestSupport.hpp"

namespace
{
using namespace lumex_framing_test;
using lumex::core::framing::codec::byte_order;
using lumex::core::framing::codec::framing_errc;
using lumex::core::framing::header::header_codec;
using lumex::core::framing::header::header_options_t;
using lumex::core::framing::header::length_counts;
using lumex::core::framing::header::no_check;
namespace st = lumex::core::framing::stage;

using word_crc = st::word_reversed<
    st::crc<lumex::core::crc::parametric::crc32_mpeg2_spec_t,
            byte_order::little>,
    4>;
using framed_codec = header_codec<word_crc>;

struct golden_t
{
  char const *command;
  char const *response;
};

golden_t const kGolden[] = {
  // 1
  { "A0E00000000059D1A127C942",
    "5E740000400059D151582D3533313042000000000000000052374B0051582D35333130420"
    "00000000000000039343457303331005100E3070911000000000000000000000000000093"
    "51CDAE" },
  // 2
  { "A0E00000000065914039E2BC",
    "5E740000140065913C424C414E4B3E20202020202020202020202000DA1B7490" },
  // 3
  { "A0E0000000003BF2103BD886",
    "5E74000014003BF23C424C414E4B3E0000000000000000000000000044E047FA" },
  // 4
  { "A0E000001400968E53544F524544204E4541522042454E434820340079171E56",
    "5E7400000000968E0139D117" },
  // 5
  { "A0E000000000B99A306F2FAB", "5E7400000400B99A0300000074078AB8" },
  // 6
  { "A0E000000400FA4400000000C1762DEB",
    "5E7400003C00FA4456455354412D303700000000000000003736373037393739373437333"
    "23636383434335834343038000000005100E30709111C00000000000000000036A08B6"
    "4" },
};

bytes_t
hex (std::string const &text)
{
  bytes_t out;
  for (std::size_t i = 0; i + 1 < text.size (); i += 2)
    out.push_back (
        static_cast<byte_t> (std::stoul (text.substr (i, 2), nullptr, 16)));
  return out;
}

// The payload of a frame: VAR, CMD and DATA (without PRE, SIZE and CRC).
bytes_t
payload_of (bytes_t const &frame)
{
  bytes_t payload (frame.begin () + 2, frame.begin () + 4);
  payload.insert (payload.end (), frame.begin () + 6, frame.end () - 4);
  return payload;
}

header_options_t
make_options (bytes_t const &tx, bytes_t const &rx,
              std::size_t max_frame_size = 65536)
{
  header_options_t options;
  options.tx_preamble = tx;
  options.rx_preamble = rx;
  options.header_size = 8;
  options.length_offset = 4;
  options.length_width = 2;
  options.length_order = byte_order::little;
  options.counts = length_counts::data;
  options.check_from = 0;
  options.max_frame_size = max_frame_size;
  return options;
}

header_options_t
host_options (std::size_t max_frame_size = 65536)
{
  return make_options (bytes_t{ 0xA0, 0xE0 }, bytes_t{ 0x5E, 0x74 },
                       max_frame_size);
}

header_options_t
device_options ()
{
  return make_options (bytes_t{ 0x5E, 0x74 }, bytes_t{ 0xA0, 0xE0 });
}
} // namespace

TEST (LumexHeaderCodecTest,
      GivenTheWordReversedCrc_WhenComputed_ThenItMatchesTheReference)
{
  EXPECT_EQ (word_crc::compute (bytes_view_t (bytes_of ("12345678"))),
             0xFEFC54F9u);
}

TEST (LumexHeaderCodecTest,
      GivenEveryReferenceCommand_WhenEncoded_ThenTheBytesMatch)
{
  framed_codec const host (host_options ());
  for (golden_t const &golden : kGolden)
    {
      bytes_t const frame = hex (golden.command);
      EXPECT_EQ (encode_ok (host, payload_of (frame)), frame)
          << golden.command;
    }
}

TEST (LumexHeaderCodecTest,
      GivenEveryReferenceResponse_WhenDecoded_ThenThePayloadArrives)
{
  framed_codec host (host_options ());
  for (golden_t const &golden : kGolden)
    {
      bytes_t const frame = hex (golden.response);
      received_t const received = decode_all (host, frame);
      ASSERT_EQ (received.frames.size (), 1u) << golden.response;
      EXPECT_EQ (received.frames[0], payload_of (frame));
      EXPECT_TRUE (received.errors.empty ());
    }
}

TEST (LumexHeaderCodecTest,
      GivenTheReferenceCommands_WhenTheDeviceDecodes_ThenEveryOneArrives)
{
  framed_codec device (device_options ());
  bytes_t stream;
  for (golden_t const &golden : kGolden)
    stream = concat (stream, hex (golden.command));
  received_t const received = decode_all (device, stream);
  ASSERT_EQ (received.frames.size (), sizeof (kGolden) / sizeof (kGolden[0]));
  EXPECT_EQ (received.frames[3], payload_of (hex (kGolden[3].command)));
}

TEST (LumexHeaderCodecTest,
      GivenAResponseSplitAtEveryPosition_WhenDecoded_ThenItArrivesOnce)
{
  bytes_t const frame = hex (kGolden[5].response);
  for (std::size_t at = 0; at <= frame.size (); ++at)
    {
      framed_codec host (host_options ());
      received_t const received = decode_split (host, frame, at);
      ASSERT_EQ (received.frames.size (), 1u) << "split at " << at;
      EXPECT_EQ (received.frames[0], payload_of (frame));
    }
}

TEST (
    LumexHeaderCodecTest,
    GivenNoiseBeforeAFrame_WhenDecoded_ThenItIsReportedOnceAndTheFrameArrives)
{
  framed_codec host (host_options ());
  bytes_t const stream = concat (bytes_t{ 0x00, 0x5E, 0x55, 0x74, 0x5E },
                                 hex (kGolden[4].response));
  received_t const received = decode_all (host, stream);
  ASSERT_EQ (received.frames.size (), 1u);
  EXPECT_EQ (received.frames[0], payload_of (hex (kGolden[4].response)));
  ASSERT_EQ (received.errors.size (), 1u);
  EXPECT_TRUE (received.errors[0] == framing_errc::noise);
  EXPECT_EQ (received.order, "EF");
}

TEST (LumexHeaderCodecTest,
      GivenNoiseSplitAtEveryPosition_WhenDecoded_ThenTheEventsAreTheSame)
{
  // A partial preamble in the noise (5E without 74) and noise between two
  // frames: one report per run of noise, wherever the chunks are cut.
  bytes_t const frame = hex (kGolden[4].response);
  bytes_t const stream = concat (
      concat (bytes_t{ 0x11, 0x5E }, frame),
      concat (bytes_t{ 0x5E, 0x5E, 0x00, 0x74 }, concat (frame, frame)));
  framed_codec whole_codec (host_options ());
  received_t const whole = decode_all (whole_codec, stream);
  EXPECT_EQ (whole.order, "EFEFF");
  for (std::size_t at = 0; at <= stream.size (); ++at)
    {
      framed_codec host (host_options ());
      received_t const split = decode_split (host, stream, at);
      EXPECT_EQ (split.order, whole.order) << "split at " << at;
      EXPECT_EQ (split.frames, whole.frames) << "split at " << at;
    }
  framed_codec bytewise_codec (host_options ());
  EXPECT_EQ (decode_bytewise (bytewise_codec, stream).order, whole.order);
}

TEST (LumexHeaderCodecTest,
      GivenNoiseWithoutAPreamble_WhenDecoded_ThenItIsReportedAtTheNextFrame)
{
  framed_codec host (host_options ());
  received_t received;
  recording_sink sink{ &received };
  bytes_t const noise (40, 0x33);
  host.decode (bytes_view_t (noise), sink);
  host.decode (bytes_view_t (noise), sink);
  EXPECT_TRUE (received.order.empty ());
  bytes_t const frame = hex (kGolden[1].response);
  host.decode (bytes_view_t (frame), sink);
  EXPECT_EQ (received.order, "EF");
  ASSERT_EQ (received.errors.size (), 1u);
  EXPECT_TRUE (received.errors[0] == framing_errc::noise);
}

TEST (LumexHeaderCodecTest,
      GivenNoiseThenReset_WhenAFrameFollows_ThenNothingIsReported)
{
  framed_codec host (host_options ());
  bytes_t const noise (5, 0x33);
  decode_all (host, noise);
  host.reset ();
  received_t const received = decode_all (host, hex (kGolden[1].response));
  EXPECT_EQ (received.order, "F");
}

TEST (LumexHeaderCodecTest,
      GivenABadFrameAndNoiseBeforeTheNext_WhenDecoded_ThenEachIsReportedOnce)
{
  // The search after a rejected frame skips the rest of it: those bytes are
  // part of the reported frame; the bytes after its end are noise.
  framed_codec host (host_options ());
  bytes_t broken = hex (kGolden[4].response);
  broken.back () ^= 0x01;
  bytes_t const stream = concat (concat (broken, bytes_t{ 0x00, 0x01 }),
                                 hex (kGolden[1].response));
  received_t const received = decode_all (host, stream);
  EXPECT_EQ (received.order, "EEF");
  ASSERT_EQ (received.errors.size (), 2u);
  EXPECT_TRUE (received.errors[0] == framing_errc::bad_checksum);
  EXPECT_TRUE (received.errors[1] == framing_errc::noise);
}

TEST (
    LumexHeaderCodecTest,
    GivenALengthAboveTheLimitThenNoise_WhenDecoded_ThenTheHeaderAndTheNoiseAreReported)
{
  // The rejected header (eight bytes, a data length of 255 above the limit
  // of 16) is skipped quietly after its first byte; the byte after it is
  // noise.
  bytes_t const header{ 0x5E, 0x74, 0x00, 0x00, 0xFF, 0x00, 0x00, 0x00 };
  bytes_t const frame = hex (kGolden[4].response);
  framed_codec quiet (host_options (16));
  EXPECT_EQ (decode_all (quiet, concat (header, frame)).order, "EF");
  framed_codec host (host_options (16));
  received_t const received
      = decode_all (host, concat (concat (header, bytes_t{ 0x33 }), frame));
  EXPECT_EQ (received.order, "EEF");
  ASSERT_EQ (received.errors.size (), 2u);
  EXPECT_TRUE (received.errors[0] == framing_errc::frame_too_large);
  EXPECT_TRUE (received.errors[1] == framing_errc::noise);
}

TEST (LumexHeaderCodecTest,
      GivenAFrameOnlySink_WhenNoisePrecedesAFrame_ThenOnlyTheFrameArrives)
{
  framed_codec host (host_options ());
  std::size_t frames = 0;
  bytes_t const stream
      = concat (bytes_t{ 0x00, 0x01, 0x02 }, hex (kGolden[1].response));
  host.decode (bytes_view_t (stream), [&frames] (bytes_view_t) { ++frames; });
  EXPECT_EQ (frames, 1u);
}

TEST (LumexHeaderCodecTest,
      GivenABadCrc_WhenDecoded_ThenBadChecksumAndTheNextFrameArrives)
{
  framed_codec host (host_options ());
  bytes_t broken = hex (kGolden[4].response);
  broken.back () ^= 0x01;
  received_t const received
      = decode_all (host, concat (broken, hex (kGolden[1].response)));
  ASSERT_EQ (received.errors.size (), 1u);
  EXPECT_TRUE (received.errors[0] == framing_errc::bad_checksum);
  ASSERT_EQ (received.frames.size (), 1u);
  EXPECT_EQ (received.frames[0], payload_of (hex (kGolden[1].response)));
  EXPECT_EQ (received.order, "EF");
}

TEST (LumexHeaderCodecTest,
      GivenALengthAboveTheLimit_WhenDecoded_ThenFrameTooLargeAndResync)
{
  framed_codec host (host_options (16));
  received_t const received = decode_all (
      host, concat (hex (kGolden[0].response), hex (kGolden[4].response)));
  ASSERT_GE (received.errors.size (), 1u);
  EXPECT_TRUE (received.errors[0] == framing_errc::frame_too_large);
  ASSERT_EQ (received.frames.size (), 1u);
  EXPECT_EQ (received.frames[0], payload_of (hex (kGolden[4].response)));
}

TEST (LumexHeaderCodecTest,
      GivenDataAboveTheLimit_WhenEncoded_ThenPayloadTooLarge)
{
  framed_codec const host (host_options (4));
  bytes_t out;
  bytes_t const payload (4 + 8, 0x11);
  auto const result = host.encode (bytes_view_t (payload), out);
  ASSERT_FALSE (result.has_value ());
  EXPECT_TRUE (result.error () == framing_errc::payload_too_large);
  EXPECT_TRUE (out.empty ());
}

TEST (LumexHeaderCodecTest,
      GivenAPayloadShorterThanTheFields_WhenEncoded_ThenTruncated)
{
  framed_codec const host (host_options ());
  bytes_t out;
  bytes_t const payload{ 0x00, 0x00, 0x00 };
  auto const result = host.encode (bytes_view_t (payload), out);
  ASSERT_FALSE (result.has_value ());
  EXPECT_TRUE (result.error () == framing_errc::truncated);
}

TEST (LumexHeaderCodecTest,
      GivenAWholeFrameLength_WhenRoundTripped_ThenTheFieldCountsEverything)
{
  header_options_t options;
  options.tx_preamble = bytes_t{ 0x7E };
  options.rx_preamble = bytes_t{ 0x7E };
  options.header_size = 3;
  options.length_offset = 1;
  options.length_width = 1;
  options.counts = length_counts::frame;
  options.check_from = 1;
  header_codec<st::xor8> codec (options);
  bytes_t const frame = encode_ok (codec, bytes_t{ 0x05, 0xA1, 0xA2 });
  // 7E, length 6 (3 header + 2 data + 1 check), 05, A1 A2, XOR of 06 05 A1 A2.
  EXPECT_EQ (frame, (bytes_t{ 0x7E, 0x06, 0x05, 0xA1, 0xA2,
                              0x06 ^ 0x05 ^ 0xA1 ^ 0xA2 }));
  received_t const received = decode_all (codec, frame);
  ASSERT_EQ (received.frames.size (), 1u);
  EXPECT_EQ (received.frames[0], (bytes_t{ 0x05, 0xA1, 0xA2 }));
}

TEST (LumexHeaderCodecTest,
      GivenAWholeFrameLengthBelowTheHeader_WhenDecoded_ThenBadHeader)
{
  header_options_t options;
  options.tx_preamble = bytes_t{ 0x7E };
  options.rx_preamble = bytes_t{ 0x7E };
  options.header_size = 2;
  options.length_offset = 1;
  options.length_width = 1;
  options.counts = length_counts::frame;
  header_codec<> codec (options);
  received_t const received
      = decode_all (codec, bytes_t{ 0x7E, 0x01, 0x7E, 0x03, 0x42 });
  ASSERT_EQ (received.errors.size (), 1u);
  EXPECT_TRUE (received.errors[0] == framing_errc::bad_header);
  ASSERT_EQ (received.frames.size (), 1u);
  EXPECT_EQ (received.frames[0], (bytes_t{ 0x42 }));
}

TEST (LumexHeaderCodecTest, GivenAPartialFrame_WhenReset_ThenItIsForgotten)
{
  framed_codec host (host_options ());
  received_t received;
  recording_sink sink{ &received };
  bytes_t const frame = hex (kGolden[1].response);
  host.decode (bytes_view_t (frame.data (), 10), sink);
  host.reset ();
  host.decode (bytes_view_t (frame), sink);
  ASSERT_EQ (received.frames.size (), 1u);
  EXPECT_TRUE (received.errors.empty ());
}

// --- noise against an oracle: small formats, every split point

namespace
{
using sum_codec = header_codec<st::sum8>;
using plain_codec = header_codec<>;

// Preamble AB, a one-byte data length at 2, one field, a sum, data up to 5.
header_options_t
small_data_options ()
{
  header_options_t options;
  options.tx_preamble = bytes_of ("AB");
  options.rx_preamble = options.tx_preamble;
  options.header_size = 4;
  options.length_offset = 2;
  options.length_width = 1;
  options.counts = length_counts::data;
  options.max_frame_size = 5;
  return options;
}

// Preamble AB and a one-byte whole-frame length, no field.
header_options_t
small_frame_options ()
{
  header_options_t options = small_data_options ();
  options.header_size = 3;
  options.counts = length_counts::frame;
  return options;
}

// Preamble ABA (it overlaps itself), the length at 3, one field.
header_options_t
overlapping_options ()
{
  header_options_t options = small_data_options ();
  options.tx_preamble = bytes_of ("ABA");
  options.rx_preamble = options.tx_preamble;
  options.header_size = 5;
  options.length_offset = 3;
  return options;
}

// One event per sink call: "N" for noise, "E<code>" for another error,
// "F:<hex>" for a frame.
using events_t = std::vector<std::string>;

std::string
hex_of (byte_t const *data, std::size_t size)
{
  static char const digits[] = "0123456789abcdef";
  std::string out;
  for (std::size_t i = 0; i < size; ++i)
    {
      out += digits[data[i] >> 4];
      out += digits[data[i] & 0x0F];
    }
  return out;
}

struct event_sink
{
  events_t *events;

  void
  operator() (bytes_view_t frame, std::error_code error) const
  {
    if (error == framing_errc::noise)
      events->push_back ("N");
    else if (error)
      events->push_back ("E" + std::to_string (error.value ()));
    else
      events->push_back ("F:" + hex_of (frame.data (), frame.size ()));
  }
};

std::string
joined (events_t const &events)
{
  std::string out;
  for (std::size_t i = 0; i < events.size (); ++i)
    out += (i == 0 ? "" : " ") + events[i];
  return out;
}

// Decodes the stream cut at `cuts` (ascending) with a fresh decoder.
template <typename Codec>
events_t
decode_cut (header_options_t const &options, bytes_t const &stream,
            std::vector<std::size_t> cuts)
{
  Codec codec (options);
  events_t events;
  event_sink sink{ &events };
  cuts.push_back (stream.size ());
  std::size_t from = 0;
  for (std::size_t at : cuts)
    {
      codec.decode (bytes_view_t (stream.data () + from, at - from), sink);
      from = at;
    }
  return events;
}

// What the decoder must report, read off the whole stream at once: noise is
// a run of bytes before a whole preamble that is not part of a rejected
// frame (its header, or the whole frame for a bad check value).
template <typename Check>
events_t
oracle (header_options_t const &options, bytes_t const &stream)
{
  events_t out;
  std::size_t const size = stream.size ();
  std::size_t const preamble = options.rx_preamble.size ();
  std::size_t const check = Check::width ();
  std::size_t from = 0;
  std::size_t quiet_end = 0;
  for (;;)
    {
      std::size_t at = from;
      for (; at < size; ++at)
        {
          std::size_t const available = std::min (preamble, size - at);
          if (std::equal (options.rx_preamble.begin (),
                          options.rx_preamble.begin ()
                              + static_cast<std::ptrdiff_t> (available),
                          stream.begin () + static_cast<std::ptrdiff_t> (at)))
            break;
        }
      if (size - at < preamble)
        return out;
      if (at > std::max (from, quiet_end))
        out.push_back ("N");
      quiet_end = 0;
      if (size - at < options.header_size)
        return out;
      std::uint64_t const declared
          = lumex::core::framing::codec::detail::get_uint (
              stream.data () + at + options.length_offset,
              options.length_width, options.length_order);
      std::uint64_t data = declared;
      if (options.counts == length_counts::frame)
        {
          if (declared < options.header_size + check)
            {
              out.push_back ("E4");
              from = at + 1;
              quiet_end = at + options.header_size;
              continue;
            }
          data = declared - options.header_size - check;
        }
      if (data > options.max_frame_size)
        {
          out.push_back ("E1");
          from = at + 1;
          quiet_end = at + options.header_size;
          continue;
        }
      std::size_t const data_end
          = options.header_size + static_cast<std::size_t> (data);
      if (size - at < data_end + check)
        return out;
      if (check > 0
          && lumex::core::framing::codec::detail::get_uint (
                 stream.data () + at + data_end, check, Check::order ())
                 != Check::compute (
                     bytes_view_t (stream.data () + at + options.check_from,
                                   data_end - options.check_from)))
        {
          out.push_back ("E2");
          from = at + 1;
          quiet_end = at + data_end + check;
          continue;
        }
      bytes_t payload (
          stream.begin () + static_cast<std::ptrdiff_t> (at + preamble),
          stream.begin ()
              + static_cast<std::ptrdiff_t> (at + options.length_offset));
      payload.insert (
          payload.end (),
          stream.begin ()
              + static_cast<std::ptrdiff_t> (at + options.length_offset
                                             + options.length_width),
          stream.begin () + static_cast<std::ptrdiff_t> (at + data_end));
      out.push_back ("F:" + hex_of (payload.data (), payload.size ()));
      from = at + data_end + check;
    }
}

// Every single split point and byte by byte give `expected`.
template <typename Codec>
::testing::AssertionResult
splits_give (header_options_t const &options, bytes_t const &stream,
             std::string const &expected)
{
  std::vector<std::size_t> bytewise;
  for (std::size_t at = 1; at < stream.size (); ++at)
    bytewise.push_back (at);
  std::string const by_byte
      = joined (decode_cut<Codec> (options, stream, bytewise));
  if (by_byte != expected)
    return ::testing::AssertionFailure ()
           << "byte by byte: " << by_byte << ", expected " << expected;
  for (std::size_t at = 0; at <= stream.size (); ++at)
    {
      std::string const seen = joined (decode_cut<Codec> (
          options, stream, std::vector<std::size_t> (1, at)));
      if (seen != expected)
        return ::testing::AssertionFailure ()
               << "split at " << at << ": " << seen << ", expected "
               << expected;
    }
  return ::testing::AssertionSuccess ();
}

struct noise_case_t
{
  char const *name;
  bool frame_counts;
  char const *stream;
  char const *expected;
};

noise_case_t const kNoiseCases[] = {
  // A header above the limit whose last byte starts a preamble: the bytes
  // of the header are quiet however the stream is cut.
  { "header above the limit, then a partial preamble", false,
    "41 42 41 41 41 42 00 03", "E1" },
  { "header above the limit, frames, then noise", false,
    "41 42 41 41 41 42 03 00 00 00 01 87 41 42 00 01 84 41 41 42 00 02 85",
    "E1 F:00000001 F:01 N F:02" },
  // A rejected frame that holds a preamble, then noise before a preamble.
  { "rejected frame holding a preamble, then noise", false,
    "41 42 41 42 00 00 83 41 42 41 42 01 02 01 87 41 41 42",
    "E1 F:00 E1 F:0201 N" },
  // A whole-frame length below the header (bad_header): its header is
  // quiet, a byte after it is noise.
  { "bad header, then a frame", true, "41 42 01 41 42 04 07", "E4 F:07" },
  { "bad header, noise, then a frame", true, "41 42 01 78 41 42 04 07",
    "E4 N F:07" },
  { "frame, noise, bad header at the end", true,
    "41 42 04 02 41 41 42 01 41 42", "F:02 N E4" },
};

bytes_t
spaced_hex (std::string const &text)
{
  bytes_t out;
  for (std::size_t i = 0; i + 1 < text.size (); i += 3)
    out.push_back (
        static_cast<byte_t> (std::stoul (text.substr (i, 2), nullptr, 16)));
  return out;
}
} // namespace

TEST (LumexHeaderCodecTest,
      GivenTheNoiseCases_WhenSplitAnywhere_ThenTheEventsMatchTheTable)
{
  for (noise_case_t const &item : kNoiseCases)
    {
      bytes_t const stream = spaced_hex (item.stream);
      if (item.frame_counts)
        {
          EXPECT_EQ (
              joined (oracle<no_check> (small_frame_options (), stream)),
              item.expected)
              << item.name;
          EXPECT_TRUE (splits_give<plain_codec> (small_frame_options (),
                                                 stream, item.expected))
              << item.name;
        }
      else
        {
          EXPECT_EQ (joined (oracle<st::sum8> (small_data_options (), stream)),
                     item.expected)
              << item.name;
          EXPECT_TRUE (splits_give<sum_codec> (small_data_options (), stream,
                                               item.expected))
              << item.name;
        }
    }
}

TEST (LumexHeaderCodecTest,
      GivenAResetBetweenARejectAndNoise_WhenDecoded_ThenTheNoiseIsReported)
{
  sum_codec codec (small_data_options ());
  events_t events;
  event_sink sink{ &events };
  bytes_t const rejected = spaced_hex ("41 42 41 41");
  codec.decode (bytes_view_t (rejected), sink);
  EXPECT_EQ (joined (events), "E1");
  codec.reset ();
  events.clear ();
  // One byte of noise: a quiet span the reset kept would still cover it.
  bytes_t const next = spaced_hex ("78 41 42 00 05 88");
  codec.decode (bytes_view_t (next), sink);
  EXPECT_EQ (joined (events), "N F:05");
}

TEST (LumexHeaderCodecTest,
      GivenSeededStreams_WhenDecodedWholeAndInPieces_ThenTheyMatchTheOracle)
{
  std::mt19937 random (20261107u);
  header_options_t const formats[]
      = { small_data_options (), small_frame_options (),
          overlapping_options () };
  for (std::size_t which = 0; which < 3; ++which)
    {
      header_options_t const &options = formats[which];
      bool const plain = which == 1;
      sum_codec const sum_encoder (options);
      plain_codec const plain_encoder (options);
      std::size_t const fields = options.header_size
                                 - options.rx_preamble.size ()
                                 - options.length_width;
      for (int round = 0; round < 1500; ++round)
        {
          bytes_t stream;
          std::size_t const pieces = 1 + random () % 6;
          for (std::size_t piece = 0; piece < pieces; ++piece)
            {
              switch (random () % 6)
                {
                case 0:
                  {
                    std::size_t const count = random () % 5;
                    for (std::size_t i = 0; i < count; ++i)
                      stream.push_back (
                          static_cast<byte_t> ("xAB\x01\x02"[random () % 5]));
                    break;
                  }
                case 1:
                case 2:
                  {
                    bytes_t payload (fields + random () % 4);
                    for (byte_t &value : payload)
                      value = static_cast<byte_t> (random () % 4);
                    bytes_t frame;
                    if (plain)
                      plain_encoder.encode (bytes_view_t (payload), frame);
                    else
                      sum_encoder.encode (bytes_view_t (payload), frame);
                    if (random () % 3 == 0 && !frame.empty ())
                      {
                        std::size_t const at = random () % frame.size ();
                        frame[at] = static_cast<byte_t> (
                            frame[at] ^ (1 + random () % 3));
                      }
                    stream.insert (stream.end (), frame.begin (),
                                   frame.end ());
                    break;
                  }
                case 3:
                  {
                    bytes_t header (options.rx_preamble);
                    while (header.size () < options.header_size)
                      header.push_back (static_cast<byte_t> (random () % 12));
                    stream.insert (stream.end (), header.begin (),
                                   header.end ());
                    break;
                  }
                case 4:
                  stream.push_back ('A');
                  break;
                default:
                  stream.insert (stream.end (), options.rx_preamble.begin (),
                                 options.rx_preamble.end ());
                  break;
                }
            }
          std::string const expected
              = joined (plain ? oracle<no_check> (options, stream)
                              : oracle<st::sum8> (options, stream));
          std::vector<std::size_t> cuts;
          std::size_t const count = random () % 4;
          for (std::size_t i = 0; i < count; ++i)
            cuts.push_back (random () % (stream.size () + 1));
          std::sort (cuts.begin (), cuts.end ());
          std::vector<std::size_t> bytewise;
          for (std::size_t at = 1; at < stream.size (); ++at)
            bytewise.push_back (at);
          std::string const whole = joined (
              plain ? decode_cut<plain_codec> (options, stream,
                                               std::vector<std::size_t> ())
                    : decode_cut<sum_codec> (options, stream,
                                             std::vector<std::size_t> ()));
          std::string const pieces_seen
              = joined (plain ? decode_cut<plain_codec> (options, stream, cuts)
                              : decode_cut<sum_codec> (options, stream, cuts));
          std::string const by_byte = joined (
              plain ? decode_cut<plain_codec> (options, stream, bytewise)
                    : decode_cut<sum_codec> (options, stream, bytewise));
          ASSERT_EQ (whole, expected)
              << "format " << which << " round " << round << ": "
              << hex_of (stream.data (), stream.size ());
          ASSERT_EQ (pieces_seen, expected)
              << "format " << which << " round " << round;
          ASSERT_EQ (by_byte, expected)
              << "format " << which << " round " << round;
        }
    }
}

#if GTEST_HAS_DEATH_TEST && LUMEX_CONTRACTS_EFFECTIVE_SEMANTIC >= 3
TEST (LumexHeaderCodecDeathTest,
      GivenPreamblesOfDifferentLength_WhenConstructed_ThenTheContractStops)
{
  header_options_t options = host_options ();
  options.rx_preamble = bytes_t{ 0x5E };
  EXPECT_DEATH (framed_codec codec (options), "");
}

TEST (LumexHeaderCodecDeathTest,
      GivenALengthFieldOutsideTheHeader_WhenConstructed_ThenTheContractStops)
{
  header_options_t options = host_options ();
  options.length_offset = 7;
  EXPECT_DEATH (framed_codec codec (options), "");
}
#endif
