// delimiter_codec (lumex/core/framing/delimiter): the reference cases of an
// ASCII suite are ported (default CR, a custom multi-byte receive delimiter, a
// custom transmit suffix, split data, two frames in one chunk, a delimiter in
// the middle, a multi-byte delimiter fed byte by byte, reset); the old case
// "empty delimiters keep CR" is now a contract violation. The exchange of
// device M1 (LF out, CR LF ETB in) and the limits are added.
//
// The protocol below was intentionally altered (names, codes, constants,
// strings) for NDA reasons; it does not describe any real device.

#include <cstddef>
#include <string>
#include <system_error>

#include <gtest/gtest.h>

#include "lumex/core/framing/delimiter/LumexDelimiterCodec.hpp"

#include "lumex/tests/core/framing/LumexFramingTestSupport.hpp"

namespace
{
using namespace lumex_framing_test;
using lumex::core::framing::codec::framing_errc;
using lumex::core::framing::delimiter::delimiter_codec;
using lumex::core::framing::delimiter::delimiter_options_t;

byte_t const ACK = 0x06;
byte_t const ETB = 0x17;

delimiter_options_t
make_options (std::string const &rx, std::string const &tx,
              std::size_t max_frame_size = 65536)
{
  delimiter_options_t options;
  options.rx_delimiter = bytes_of (rx);
  options.tx_suffix = bytes_of (tx);
  options.max_frame_size = max_frame_size;
  return options;
}
} // namespace

TEST (LumexDelimiterCodecTest,
      GivenTheDefaultDelimiter_WhenACrTerminatedBufferIsFed_ThenTheCrIsCut)
{
  delimiter_codec codec;
  received_t const received = decode_all (codec, bytes_of ("PING\r"));
  ASSERT_EQ (received.frames.size (), 1u);
  EXPECT_EQ (received.frames[0], bytes_of ("PING"));
}

TEST (LumexDelimiterCodecTest,
      GivenTheDefaultSuffix_WhenEncoded_ThenCrIsAppended)
{
  delimiter_codec const codec;
  EXPECT_EQ (encode_ok (codec, bytes_of ("AB")), bytes_of ("AB\r"));
}

TEST (LumexDelimiterCodecTest,
      GivenACustomMultiByteRxDelimiter_WhenFed_ThenTheFrameEndsAtTheMatch)
{
  delimiter_codec codec (make_options ("\r\n", "\r\n"));
  received_t const received = decode_all (codec, bytes_of ("A\rB\r\n"));
  ASSERT_EQ (received.frames.size (), 1u);
  EXPECT_EQ (received.frames[0], bytes_of ("A\rB"));
}

TEST (LumexDelimiterCodecTest,
      GivenACustomTxSuffix_WhenEncoded_ThenItReplacesTheDefault)
{
  delimiter_codec const codec (make_options ("\r", "\n"));
  EXPECT_EQ (encode_ok (codec, bytes_of ("KI, 4")), bytes_of ("KI, 4\n"));
}

TEST (LumexDelimiterCodecTest,
      GivenDataSplitAcrossCalls_WhenFed_ThenTheFrameArrivesWithTheDelimiter)
{
  bytes_t const stream = bytes_of ("HELLO\r");
  for (std::size_t at = 0; at <= stream.size (); ++at)
    {
      delimiter_codec fresh;
      received_t const received = decode_split (fresh, stream, at);
      ASSERT_EQ (received.frames.size (), 1u) << "split at " << at;
      EXPECT_EQ (received.frames[0], bytes_of ("HELLO"));
    }
}

TEST (LumexDelimiterCodecTest,
      GivenTwoFramesInOneChunk_WhenFed_ThenTwoFramesArriveInOrder)
{
  delimiter_codec codec;
  received_t const received = decode_all (codec, bytes_of ("ONE\rTWO\r"));
  ASSERT_EQ (received.frames.size (), 2u);
  EXPECT_EQ (received.frames[0], bytes_of ("ONE"));
  EXPECT_EQ (received.frames[1], bytes_of ("TWO"));
}

TEST (LumexDelimiterCodecTest,
      GivenADelimiterInTheMiddle_WhenFed_ThenTheFrameEndsAtTheFirstOne)
{
  delimiter_codec codec;
  received_t const received = decode_all (codec, bytes_of ("AB\rCD"));
  ASSERT_EQ (received.frames.size (), 1u);
  EXPECT_EQ (received.frames[0], bytes_of ("AB"));
}

TEST (LumexDelimiterCodecTest,
      GivenAMultiByteDelimiterFedByteByByte_WhenFed_ThenItIsStillFound)
{
  delimiter_codec codec (make_options ("\r\n\x17", "\n"));
  received_t const received = decode_bytewise (codec, bytes_of ("12,34\r\n\x17"
                                                                "56\r\n\x17"));
  ASSERT_EQ (received.frames.size (), 2u);
  EXPECT_EQ (received.frames[0], bytes_of ("12,34"));
  EXPECT_EQ (received.frames[1], bytes_of ("56"));
}

TEST (LumexDelimiterCodecTest,
      GivenAPartialDelimiterThatBreaks_WhenFed_ThenItsBytesStayInTheFrame)
{
  // "\r\r\n": the first CR starts a match that the second CR breaks; the
  // prefix function keeps the second CR as the start of the real delimiter.
  delimiter_codec codec (make_options ("\r\n", "\r\n"));
  received_t const received = decode_all (codec, bytes_of ("A\r\r\n"));
  ASSERT_EQ (received.frames.size (), 1u);
  EXPECT_EQ (received.frames[0], bytes_of ("A\r"));
}

TEST (LumexDelimiterCodecTest,
      GivenAPartialFrame_WhenResetThenFed_ThenTheStaleDataIsDiscarded)
{
  delimiter_codec codec (make_options ("\r\n", "\r\n"));
  received_t received;
  recording_sink sink{ &received };
  bytes_t const stale = bytes_of ("STALE\r");
  codec.decode (bytes_view_t (stale), sink);
  codec.reset ();
  bytes_t const fresh = bytes_of ("\nNEW\r\n");
  codec.decode (bytes_view_t (fresh), sink);
  ASSERT_EQ (received.frames.size (), 1u);
  EXPECT_EQ (received.frames[0], bytes_of ("\nNEW"));
}

TEST (LumexDelimiterCodecTest,
      GivenTheExchangeOfDeviceM1_WhenEncodedAndDecoded_ThenBytesMatch)
{
  // Request XX, data<LF>; replies <ACK><CR><LF><ETB> and XX,data<CR><LF><ETB>.
  delimiter_codec codec (make_options ("\r\n\x17", "\n"));
  EXPECT_EQ (encode_ok (codec, bytes_of ("KI, 4")), bytes_of ("KI, 4\n"));

  bytes_t stream{ ACK, '\r', '\n', ETB };
  stream = concat (stream, bytes_of ("VS,6\r\n\x17"));
  received_t const received = decode_all (codec, stream);
  ASSERT_EQ (received.frames.size (), 2u);
  EXPECT_EQ (received.frames[0], (bytes_t{ ACK }));
  EXPECT_EQ (received.frames[1], bytes_of ("VS,6"));
}

TEST (LumexDelimiterCodecTest, GivenEmptyFrames_WhenFed_ThenTheyAreSkipped)
{
  delimiter_codec codec;
  received_t const received = decode_all (codec, bytes_of ("\r\r\rX\r\r"));
  ASSERT_EQ (received.frames.size (), 1u);
  EXPECT_EQ (received.frames[0], bytes_of ("X"));
}

TEST (LumexDelimiterCodecTest,
      GivenAPayloadAtAndPastTheLimit_WhenEncoded_ThenOnlyTheLimitPasses)
{
  delimiter_codec const codec (make_options ("\r", "\r", 4));
  EXPECT_EQ (encode_ok (codec, bytes_of ("ABCD")), bytes_of ("ABCD\r"));
  bytes_t out;
  bytes_t const payload = bytes_of ("ABCDE");
  auto const result = codec.encode (bytes_view_t (payload), out);
  ASSERT_FALSE (result.has_value ());
  EXPECT_TRUE (result.error () == framing_errc::payload_too_large);
  EXPECT_TRUE (out.empty ());
}

TEST (LumexDelimiterCodecTest,
      GivenFramesAtAndPastTheLimit_WhenDecoded_ThenTheLongOneIsDroppedOnce)
{
  delimiter_codec codec (make_options ("\r\n", "\r\n", 4));
  received_t const received
      = decode_all (codec, bytes_of ("ABCD\r\nABCDEFGH\r\nOK\r\n"));
  ASSERT_EQ (received.frames.size (), 2u);
  EXPECT_EQ (received.frames[0], bytes_of ("ABCD"));
  EXPECT_EQ (received.frames[1], bytes_of ("OK"));
  ASSERT_EQ (received.errors.size (), 1u);
  EXPECT_TRUE (received.errors[0] == framing_errc::frame_too_large);
  EXPECT_EQ (received.order, "FEF");
}

TEST (LumexDelimiterCodecTest,
      GivenAFrameOneByteTooLong_WhenDecoded_ThenItIsDropped)
{
  delimiter_codec codec (make_options ("\r\n", "\r\n", 4));
  received_t const received = decode_all (codec, bytes_of ("ABCDE\r\nX\r\n"));
  ASSERT_EQ (received.frames.size (), 1u);
  EXPECT_EQ (received.frames[0], bytes_of ("X"));
  ASSERT_EQ (received.errors.size (), 1u);
}

TEST (LumexDelimiterCodecTest,
      GivenADroppedFrame_WhenItsDelimiterIsSplitAcrossCalls_ThenResyncHolds)
{
  delimiter_codec codec (make_options ("\r\n", "\r\n", 2));
  received_t received;
  recording_sink sink{ &received };
  bytes_t const first = bytes_of ("TOOLONG\r");
  bytes_t const second = bytes_of ("\nOK\r\n");
  codec.decode (bytes_view_t (first), sink);
  codec.decode (bytes_view_t (second), sink);
  ASSERT_EQ (received.frames.size (), 1u);
  EXPECT_EQ (received.frames[0], bytes_of ("OK"));
  EXPECT_EQ (received.order, "EF");
}

// --- resynchronization on a start marker (rx_start)

namespace
{
delimiter_options_t
start_options (std::string const &start, std::string const &rx = "\r",
               std::size_t max_frame_size = 65536)
{
  delimiter_options_t options = make_options (rx, rx, max_frame_size);
  options.rx_start = bytes_of (start);
  return options;
}

// Every byte value in turn, as a flooding device sends it: it holds the
// start character '#' and the delimiter CR.
bytes_t
counting_bytes ()
{
  bytes_t bytes;
  for (unsigned value = 0; value < 256; ++value)
    bytes.push_back (static_cast<byte_t> (value));
  return bytes;
}
} // namespace

TEST (LumexDelimiterCodecTest,
      GivenAStartMarker_WhenGarbageWithoutItPrecedesAFrame_ThenItIsReported)
{
  delimiter_codec codec (start_options ("#"));
  bytes_t const stream
      = concat (bytes_t{ 0x00, 0xFF, 0x7F, 'x' }, bytes_of ("#12\r"));
  received_t const received = decode_all (codec, stream);
  ASSERT_EQ (received.frames.size (), 1u);
  EXPECT_EQ (received.frames[0], bytes_of ("#12"));
  ASSERT_EQ (received.errors.size (), 1u);
  EXPECT_TRUE (received.errors[0] == framing_errc::noise);
  EXPECT_EQ (received.order, "EF");
}

TEST (
    LumexDelimiterCodecTest,
    GivenAStartMarker_WhenAFloodWithTheMarkerAndCrPrecedesAFrame_ThenItArrives)
{
  delimiter_codec codec (start_options ("#"));
  bytes_t const stream = concat (counting_bytes (), bytes_of ("#12\r"));
  received_t const received = decode_all (codec, stream);
  // 00..0C ends at the CR and is a frame of its own (no start marker in it);
  // 0E..22 is dropped at the '#' in the flood, '#' 24..FF at the frame's '#'.
  ASSERT_EQ (received.frames.size (), 2u);
  EXPECT_EQ (received.frames[0].size (), 0x0Du);
  EXPECT_EQ (received.frames[1], bytes_of ("#12"));
  ASSERT_EQ (received.errors.size (), 2u);
  EXPECT_TRUE (received.errors[0] == framing_errc::noise);
  EXPECT_TRUE (received.errors[1] == framing_errc::noise);
  EXPECT_EQ (received.order, "FEEF");
}

TEST (LumexDelimiterCodecTest,
      GivenAStartMarker_WhenTheNoiseHoldsTheMarker_ThenTheLastMarkerWins)
{
  delimiter_codec codec (start_options ("#"));
  received_t const received = decode_all (codec, bytes_of ("a#b##c#OK\r"));
  ASSERT_EQ (received.frames.size (), 1u);
  EXPECT_EQ (received.frames[0], bytes_of ("#OK"));
  // One report per marker that ends a run of bytes: a, #b, #, #c.
  EXPECT_EQ (received.order, "EEEEF");
}

TEST (LumexDelimiterCodecTest,
      GivenAStartMarker_WhenNoiseIsBetweenFrames_ThenBothFramesArrive)
{
  delimiter_codec codec (start_options ("#"));
  received_t const received
      = decode_all (codec, bytes_of ("#1\r\x01\x02zz#2\r"));
  ASSERT_EQ (received.frames.size (), 2u);
  EXPECT_EQ (received.frames[0], bytes_of ("#1"));
  EXPECT_EQ (received.frames[1], bytes_of ("#2"));
  EXPECT_EQ (received.order, "FEF");
  ASSERT_EQ (received.errors.size (), 1u);
  EXPECT_TRUE (received.errors[0] == framing_errc::noise);
}

TEST (LumexDelimiterCodecTest,
      GivenAStartMarker_WhenACutFrameIsFollowedByAWholeOne_ThenTheWholeArrives)
{
  delimiter_codec codec (start_options ("#"));
  received_t received;
  recording_sink sink{ &received };
  bytes_t const cut = bytes_of ("#12");
  bytes_t const whole = bytes_of ("#34\r");
  codec.decode (bytes_view_t (cut), sink);
  EXPECT_TRUE (received.order.empty ());
  codec.decode (bytes_view_t (whole), sink);
  ASSERT_EQ (received.frames.size (), 1u);
  EXPECT_EQ (received.frames[0], bytes_of ("#34"));
  EXPECT_EQ (received.order, "EF");
}

TEST (LumexDelimiterCodecTest,
      GivenAStartMarker_WhenTheStreamIsSplitAnywhere_ThenTheEventsAreTheSame)
{
  bytes_t const stream = bytes_of ("ab#1\r#cut#2\r\r#3");
  delimiter_codec whole_codec (start_options ("#"));
  received_t const whole = decode_all (whole_codec, stream);
  EXPECT_EQ (whole.order, "EFEF");
  for (std::size_t at = 0; at <= stream.size (); ++at)
    {
      delimiter_codec codec (start_options ("#"));
      received_t const split = decode_split (codec, stream, at);
      EXPECT_EQ (split.order, whole.order) << "split at " << at;
      EXPECT_EQ (split.frames, whole.frames) << "split at " << at;
    }
  delimiter_codec bytewise_codec (start_options ("#"));
  EXPECT_EQ (decode_bytewise (bytewise_codec, stream).order, whole.order);
}

TEST (LumexDelimiterCodecTest,
      GivenAMultiByteStartMarker_WhenItOverlapsItself_ThenTheLastOneStarts)
{
  delimiter_codec codec (start_options ("$$"));
  received_t const received = decode_all (codec, bytes_of ("x$y$$$12\r"));
  ASSERT_EQ (received.frames.size (), 1u);
  EXPECT_EQ (received.frames[0], bytes_of ("$$12"));
  // "x$y" before the first "$$", then the "$" before the last one.
  EXPECT_EQ (received.order, "EEF");
}

TEST (
    LumexDelimiterCodecTest,
    GivenAStartMarker_WhenATooLongFrameEndsAtAMarker_ThenOnlyTheLimitIsReported)
{
  delimiter_codec codec (start_options ("#", "\r", 4));
  received_t const received = decode_all (codec, bytes_of ("#123456789#12\r"));
  ASSERT_EQ (received.frames.size (), 1u);
  EXPECT_EQ (received.frames[0], bytes_of ("#12"));
  ASSERT_EQ (received.errors.size (), 1u);
  EXPECT_TRUE (received.errors[0] == framing_errc::frame_too_large);
}

TEST (LumexDelimiterCodecTest,
      GivenAStartMarker_WhenResetAfterNoise_ThenNothingIsReported)
{
  delimiter_codec codec (start_options ("#"));
  received_t first = decode_all (codec, bytes_of ("noise"));
  codec.reset ();
  received_t const second = decode_all (codec, bytes_of ("#1\r"));
  EXPECT_TRUE (first.order.empty ());
  EXPECT_EQ (second.order, "F");
}

TEST (
    LumexDelimiterCodecTest,
    GivenADelimiterWithABorder_WhenAPartialMatchBreaks_ThenTheShorterMatchGoesOn)
{
  // "AAB" fed "AAAB": the third A breaks "AA" + B but keeps "AA".
  delimiter_codec codec (make_options ("AAB", "AAB"));
  received_t const received = decode_all (codec, bytes_of ("xAAAByAAAAB"));
  ASSERT_EQ (received.frames.size (), 2u);
  EXPECT_EQ (received.frames[0], bytes_of ("xA"));
  EXPECT_EQ (received.frames[1], bytes_of ("yAA"));
}

TEST (
    LumexDelimiterCodecTest,
    GivenAStartMarkerWithABorder_WhenAPartialMatchBreaks_ThenTheMarkerIsFound)
{
  delimiter_codec codec (start_options ("AAB"));
  received_t const received = decode_all (codec, bytes_of ("zAAAB12\r"));
  ASSERT_EQ (received.frames.size (), 1u);
  EXPECT_EQ (received.frames[0], bytes_of ("AAB12"));
  ASSERT_EQ (received.errors.size (), 1u);
  EXPECT_TRUE (received.errors[0] == framing_errc::noise);
  EXPECT_EQ (received.order, "EF");
}

TEST (LumexDelimiterCodecTest,
      GivenAPartialStartMarker_WhenReset_ThenTheNextBytesStartAfresh)
{
  delimiter_codec codec (start_options ("$$"));
  decode_all (codec, bytes_of ("x$"));
  codec.reset ();
  // A '$' after the reset is no second half of a marker.
  received_t const received = decode_all (codec, bytes_of ("$12\r"));
  ASSERT_EQ (received.frames.size (), 1u);
  EXPECT_EQ (received.frames[0], bytes_of ("$12"));
  EXPECT_EQ (received.order, "F");
}

TEST (
    LumexDelimiterCodecTest,
    GivenNoStartMarker_WhenNoiseWithAHashPrecedesAFrame_ThenItStaysInTheFrame)
{
  delimiter_codec codec (make_options ("\r", "\r"));
  received_t const received = decode_all (codec, bytes_of ("ab#1#2\r"));
  ASSERT_EQ (received.frames.size (), 1u);
  EXPECT_EQ (received.frames[0], bytes_of ("ab#1#2"));
  EXPECT_TRUE (received.errors.empty ());
}

TEST (LumexDelimiterCodecTest,
      GivenAStartMarker_WhenEncoded_ThenOnlyThePayloadAndTheSuffixAreWritten)
{
  delimiter_codec const codec (start_options ("#"));
  EXPECT_EQ (encode_ok (codec, bytes_of ("#AB")), bytes_of ("#AB\r"));
}

#if GTEST_HAS_DEATH_TEST && LUMEX_CONTRACTS_EFFECTIVE_SEMANTIC >= 3
TEST (LumexDelimiterCodecDeathTest,
      GivenAnEmptyRxDelimiter_WhenConstructed_ThenTheContractStops)
{
  EXPECT_DEATH (delimiter_codec codec (make_options ("", "\r")), "");
}

TEST (LumexDelimiterCodecDeathTest,
      GivenAnEmptyTxSuffix_WhenConstructed_ThenTheContractStops)
{
  EXPECT_DEATH (delimiter_codec codec (make_options ("\r", "")), "");
}

TEST (LumexDelimiterCodecDeathTest,
      GivenAZeroLimit_WhenConstructed_ThenTheContractStops)
{
  EXPECT_DEATH (delimiter_codec codec (make_options ("\r", "\r", 0)), "");
}

TEST (
    LumexDelimiterCodecDeathTest,
    GivenAStartMarkerThatSharesAByteWithTheDelimiter_WhenConstructed_ThenTheContractStops)
{
  EXPECT_DEATH (delimiter_codec codec (start_options ("\n#", "\r\n")), "");
}

TEST (LumexDelimiterCodecDeathTest,
      GivenAStartMarkerLongerThanTheLimit_WhenConstructed_ThenTheContractStops)
{
  EXPECT_DEATH (delimiter_codec codec (start_options ("###", "\r", 2)), "");
}
#endif
