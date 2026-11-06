// The wire and the identity in the table (todo 186): wire_of_t<P> over the
// framing_ argument (a codec of core/framing, a wire struct, a tag; inherited
// by LUMEX_PROTOCOL_EXTEND, replaced by LUMEX_PROTOCOL_EXTEND_FRAMED),
// identify_with<Row, Reader> with identity_of_t as the fallback, the default
// wire of async_discover and the device simulator without a codec.

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/tests/applied/transport/protocol/client/LumexClientWireBench.hpp"

namespace
{
using namespace lumex_wire_test;
using tables::tower_t;

/// Whether a wire has the optional out-of-band member.
template <typename W, typename = void>
struct has_out_of_band_t : std::false_type
{
};

template <typename W>
struct has_out_of_band_t<
    W, typename pr::dialogue::detail::voider_t<decltype (W::out_of_band (
           std::declval<pr::endpoint_t const &> ()))>::type> : std::true_type
{
};

std::vector<std::uint8_t>
encoded_by (fr::cobs::cobs_codec codec)
{
  std::vector<std::uint8_t> out;
  std::vector<std::uint8_t> const payload ({ 1, 2, 3 });
  EXPECT_TRUE (codec
                   .encode (lumex::core::protocol::layout::bytes_view_t (
                                payload.data (), payload.size ()),
                            out)
                   .has_value ());
  return out;
}

TEST (LumexClientWire,
      Codec_WhenTheTableNamesIt_ThenTheWireIsThatCodecWithDefaultOptions)
{
  // Falsified by a wire that is not the framing_ argument, or by options other
  // than the defaults.
  using wire = pr::wire_of_t<tables::codec_tower_t>;
  EXPECT_TRUE ((std::is_same<wire::codec_type, fr::slip::slip_codec>::value));
  std::vector<std::uint8_t> const payload ({ 0xC0, 1 });
  std::vector<std::uint8_t> made;
  std::vector<std::uint8_t> expected;
  lumex::core::protocol::layout::bytes_view_t const view (payload.data (),
                                                          payload.size ());
  ASSERT_TRUE (wire::make_codec ().encode (view, made).has_value ());
  ASSERT_TRUE (fr::slip::slip_codec ().encode (view, expected).has_value ());
  EXPECT_EQ (made, expected);
  EXPECT_EQ (wire::report_id (), 0);
}

TEST (LumexClientWire, WireStruct_WhenTheTableNamesIt_ThenItsMakeCodecIsUsed)
{
  // Falsified by a codec made with default options instead of make_codec ().
  using wire = pr::wire_of_t<tables::cobs_tower_t>;
  EXPECT_TRUE ((std::is_same<wire::codec_type, fr::cobs::cobs_codec>::value));
  std::vector<std::uint8_t> const made = encoded_by (wire::make_codec ());
  ASSERT_FALSE (made.empty ());
  EXPECT_EQ (made.back (), 0x0A);
  std::vector<std::uint8_t> const plain = encoded_by (fr::cobs::cobs_codec ());
  EXPECT_EQ (plain.back (), 0x00);
}

TEST (LumexClientWire, ReportId_WhenTheWireHasOneOrNot_ThenItIsThatOrZero)
{
  EXPECT_EQ (pr::wire_of_t<tower_t>::report_id (), 3);
  EXPECT_EQ (pr::wire_of_t<tables::cobs_tower_t>::report_id (), 0);
  EXPECT_EQ (pr::wire_of_t<tables::codec_tower_t>::report_id (), 0);
}

TEST (LumexClientWire, Tag_WhenTheTableNamesNoWire_ThenThereIsNoWire)
{
  // The detection that the checks of connect and of the default discovery
  // read: they do not compile for a tag (compile checks of dialogue).
  EXPECT_TRUE (pr::has_wire_t<tower_t>::value);
  EXPECT_TRUE (pr::has_wire_t<tables::codec_tower_t>::value);
  EXPECT_TRUE (pr::has_wire_t<tables::cobs_tower_t>::value);
  EXPECT_FALSE (pr::has_wire_t<tables::tag_tower_t>::value);
}

TEST (LumexClientWire,
      Layers_WhenExtendedOrFramed_ThenTheWireIsInheritedOrReplaced)
{
  // Falsified by EXTEND_FRAMED keeping the base's wire, or EXTEND losing it.
  EXPECT_TRUE (
      (std::is_same<pr::wire_of_t<tables::inheriting_tower_t>::codec_type,
                    fr::slip::slip_codec>::value));
  EXPECT_EQ (pr::wire_of_t<tables::inheriting_tower_t>::report_id (), 3);
  EXPECT_TRUE ((std::is_same<pr::wire_of_t<tables::framed_tower_t>::codec_type,
                             fr::cobs::cobs_codec>::value));
  EXPECT_EQ (pr::wire_of_t<tables::framed_tower_t>::report_id (), 0);
  EXPECT_TRUE ((std::is_same<pr::wire_of_t<tables::codec_layer_t>::codec_type,
                             fr::cobs::cobs_codec>::value));
  EXPECT_TRUE (pr::has_wire_t<tables::codec_layer_t>::value);
}

TEST (LumexClientWire,
      OutOfBand_WhenTheWireStructHasIt_ThenTheWireOfTheTableHasIt)
{
  // The member of the discovery's wire passes through the wire of the table.
  EXPECT_TRUE (has_out_of_band_t<pr::wire_of_t<tower_t>>::value);
  EXPECT_FALSE (has_out_of_band_t<pr::wire_of_t<tables::cobs_tower_t>>::value);
  EXPECT_FALSE (
      has_out_of_band_t<pr::wire_of_t<tables::codec_tower_t>>::value);
  EXPECT_EQ (pr::wire_of_t<tower_t>::out_of_band (pr::endpoint_t ()),
             (std::vector<std::uint8_t>{ 0xAA, 0x55 }));
}

TEST (LumexClientWire, Link_WhenOverAStreamOrMessages_ThenItIsALinkOverThem)
{
  stream_device_t<tower_t> stream;
  pr::frame_link const over_stream = pr::wire_of_t<tower_t>::link (
      pr::endpoint_t (), tr::stream::byte_stream (stream.impl));
  EXPECT_FALSE (over_stream.empty ());
  datagram_device_t<tower_t> datagram;
  pr::frame_link const over_messages = pr::wire_of_t<tower_t>::link (
      pr::endpoint_t (), tr::datagram::message_transport (datagram.impl));
  EXPECT_FALSE (over_messages.empty ());
}

/// Identifies a client over the link the table's wire makes.
template <typename P>
identified_t
identify_table (stream_device_t<P> &bench)
{
  tr::stream::byte_stream stream (bench.impl);
  stream.async_open ([] (std::error_code) {});
  bench.settle ();
  pr::client_options_t options = pr::client_options_for<P> ();
  options.dialogue.timers = bench.clock.source ();
  pr::client<P> client (
      pr::wire_of_t<P>::link (pr::endpoint_t (), std::move (stream)), options);
  return identify_on (bench, client);
}

TEST (LumexClientWire, Reader_WhenTheTableNamesOne_ThenIdentifyReadsThroughIt)
{
  // Falsified by the reader being ignored (the identity stays empty).
  stream_device_t<tower_t> bench;
  identified_t const out = identify_table (bench);
  EXPECT_FALSE (out.error) << out.error.message ();
  EXPECT_EQ (out.identity.model, "Tower-7");
  EXPECT_EQ (out.identity.firmware, 12u);
  EXPECT_EQ (out.identity.serial_number, "345");
}

TEST (LumexClientWire,
      ReaderRefuses_WhenTheReplyIsNoDevice_ThenIdentifyEndsWithItsError)
{
  stream_device_t<tower_t> bench;
  bench.device->set_reply<tower_t::WHO_t> (tower_who<tower_t> (0, 1, 1));
  identified_t const out = identify_table (bench);
  EXPECT_EQ (out.error, protocol_errc::invalid_value);
}

TEST (LumexClientWire,
      NoReader_WhenIdentityOfTIsSpecialized_ThenItIsTheFallback)
{
  // Falsified by identify_with<Row> without a reader no longer reading
  // identity_of_t<P>.
  stream_device_t<tables::hook_tower_t> bench;
  identified_t const out = identify_table (bench);
  EXPECT_FALSE (out.error) << out.error.message ();
  EXPECT_EQ (out.identity.model, "Hook-7");
}

TEST (LumexClientWire, ReaderAndHook_WhenTheTableHasBoth_ThenTheReaderWins)
{
  // Falsified by the hook taking the place of the reader of the table.
  stream_device_t<tables::both_tower_t> bench;
  identified_t const out = identify_table (bench);
  EXPECT_FALSE (out.error) << out.error.message ();
  EXPECT_EQ (out.identity.model, "Tower-7");
}

TEST (LumexClientWire,
      ReaderOfLayers_WhenInheritedOrReplaced_ThenTheLayerReadsWithItsOwn)
{
  // EXTEND inherits the options and so the reader; a layer of other options
  // (EXTEND_FRAMED with its header) names its own.
  stream_device_t<tables::inheriting_tower_t> inherited;
  EXPECT_EQ (identify_table (inherited).identity.model, "Tower-7");
  stream_device_t<tables::framed_tower_t> replaced;
  identified_t const out = identify_table (replaced);
  EXPECT_FALSE (out.error) << out.error.message ();
  EXPECT_EQ (out.identity.model, "Cobs-7");
}

TEST (LumexClientWire,
      ReaderTraits_WhenTheTableNamesOneOrNot_ThenTheTraitsSayWhich)
{
  using hook_traits = pr::dialogue::protocol_traits_t<tables::hook_tower_t>;
  using traits = pr::dialogue::protocol_traits_t<tower_t>;
  EXPECT_TRUE ((
      std::is_same<traits::identity_reader, tables::tower_identity_t>::value));
  EXPECT_TRUE ((std::is_void<hook_traits::identity_reader>::value));
  EXPECT_TRUE ((std::is_void<pr::dialogue::protocol_traits_t<
                    tables::plain_tower_t>::identity_reader>::value));
  // The layer that names options of its own names its own reader.
  EXPECT_TRUE ((std::is_same<pr::dialogue::protocol_traits_t<
                                 tables::framed_tower_t>::identity_reader,
                             tables::cobs_tower_identity_t>::value));
}

/// One discovery of one candidate with the default wire.
template <typename P, typename Bench>
pr::discovery_result_t
discover_one (Bench &bench)
{
  std::vector<pr::endpoint_t> candidates;
  candidates.push_back (bench.endpoint ());
  pr::discovery_options_t options;
  options.timers = bench.clock.source ();
  options.per_candidate = ms (500);
  int calls = 0;
  std::vector<pr::discovery_result_t> results;
  pr::async_discover<P> (
      bench.context.get_executor (), candidates, options,
      [&] (std::error_code, std::vector<pr::discovery_result_t> got)
        {
          ++calls;
          results = std::move (got);
        });
  EXPECT_EQ (calls, 0);
  EXPECT_TRUE (bench.run_until ([&] () { return calls != 0; }));
  bench.settle ();
  EXPECT_EQ (calls, 1);
  EXPECT_EQ (results.size (), 1u);
  return results.empty () ? pr::discovery_result_t () : results[0];
}

TEST (LumexClientWire, Discovery_WhenNoWireIsGiven_ThenTheWireOfTheTableIsUsed)
{
  // Falsified by a default other than wire_of_t<P>: the device would not
  // answer (the simulator talks the table's codec) or the out-of-band
  // sequence would not be written.
  stream_device_t<tower_t> bench;
  pr::discovery_result_t const found = discover_one<tower_t> (bench);
  EXPECT_TRUE (found.found) << found.reason.message ();
  EXPECT_EQ (found.identity.model, "Tower-7");
  std::vector<std::uint8_t> const written = bench.mock->control.written ();
  ASSERT_GE (written.size (), 3u);
  EXPECT_EQ (written[0], 0xAA);
  EXPECT_EQ (written[1], 0x55);
}

TEST (LumexClientWire,
      Discovery_WhenTheWireHasOutOfBand_ThenItIsWrittenOnceBeforeTheFrames)
{
  // The discovery probes a candidate once: one sequence, then the frames.
  stream_device_t<tower_t> bench;
  pr::discovery_result_t const found = discover_one<tower_t> (bench);
  EXPECT_TRUE (found.found) << found.reason.message ();
  std::vector<std::uint8_t> const written = bench.mock->control.written ();
  std::vector<std::uint8_t> const oob ({ 0xAA, 0x55 });
  ASSERT_GE (written.size (), oob.size ());
  EXPECT_EQ (
      std::vector<std::uint8_t> (written.begin (), written.begin () + 2), oob);
  std::size_t again = 0;
  for (std::size_t i = 2; i + 1 < written.size (); ++i)
    if (written[i] == 0xAA && written[i + 1] == 0x55)
      ++again;
  EXPECT_EQ (again, 0u);
}

TEST (LumexClientWire, Discovery_WhenOverMessages_ThenTheReportIdIsTheWires)
{
  // Falsified by report 0 instead of the wire's: the simulator listens to
  // report 3 only.
  datagram_device_t<tower_t> bench;
  pr::discovery_result_t const found = discover_one<tower_t> (bench);
  EXPECT_TRUE (found.found) << found.reason.message ();
  std::vector<tr::datagram::message_t> const sent
      = bench.mock->control.sent ();
  // The first message is the out-of-band sequence of the wire, as it is; the
  // requests that follow are reports of the wire.
  ASSERT_GE (sent.size (), 2u);
  EXPECT_EQ (sent[0].payload, (std::vector<std::uint8_t>{ 0xAA, 0x55 }));
  for (std::size_t i = 1; i < sent.size (); ++i)
    EXPECT_EQ (sent[i].report_id, 3);
}

TEST (LumexClientWire, Discovery_WhenAWireIsGiven_ThenItWinsOverTheTable)
{
  // A layer that speaks two wires on two transports passes its Wire.
  struct sibling_wire_t
  {
    static pr::frame_link
    link (pr::endpoint_t const &, tr::stream::byte_stream opened)
    {
      return pr::frame_link (tr::framed::framed_stream<fr::slip::slip_codec> (
          std::move (opened), fr::slip::slip_codec ()));
    }
  };
  stream_device_t<tower_t> bench;
  std::vector<pr::endpoint_t> candidates;
  candidates.push_back (bench.endpoint ());
  pr::discovery_options_t options;
  options.timers = bench.clock.source ();
  options.per_candidate = ms (500);
  int calls = 0;
  std::vector<pr::discovery_result_t> results;
  pr::async_discover<tower_t, sibling_wire_t> (
      bench.context.get_executor (), candidates, options,
      [&] (std::error_code, std::vector<pr::discovery_result_t> got)
        {
          ++calls;
          results = std::move (got);
        });
  EXPECT_TRUE (bench.run_until ([&] () { return calls != 0; }));
  bench.settle ();
  ASSERT_EQ (results.size (), 1u);
  EXPECT_TRUE (results[0].found) << results[0].reason.message ();
  // Not the table's out-of-band sequence: this wire has none.
  std::vector<std::uint8_t> const written = bench.mock->control.written ();
  ASSERT_FALSE (written.empty ());
  EXPECT_NE (written[0], 0xAA);
}

/// Connects to the mock stream of `bench` with `Wire` given as it is.
template <typename Wire, typename Bench, typename P>
std::error_code
connect_with (Bench &bench, P *)
{
  int calls = 0;
  std::error_code error;
  pr::connect_options_t options = pr::connect_options_for<P> ();
  options.client.dialogue.timers = bench.clock.source ();
  pr::async_connect<P, Wire> (bench.context.get_executor (), bench.endpoint (),
                              options,
                              [&] (std::error_code ended, pr::client<P>)
                                {
                                  ++calls;
                                  error = ended;
                                });
  EXPECT_TRUE (bench.run_until ([&] () { return calls != 0; }));
  bench.settle ();
  EXPECT_EQ (calls, 1);
  return error;
}

TEST (LumexClientWire,
      ExplicitWire_WhenItIsTheWireStructOfTheTable_ThenItConnects)
{
  // Falsified by a wire struct taken as a Wire as it is: it has no link, and
  // every endpoint would end with not_supported.
  stream_device_t<tower_t> bench;
  std::error_code const error = connect_with<tables::tower_wire_t> (
      bench, static_cast<tower_t *> (nullptr));
  EXPECT_FALSE (error) << error.message ();
  EXPECT_GT (bench.mock->control.written ().size (), 2u);
}

TEST (LumexClientWire, ExplicitWire_WhenItIsACodec_ThenItConnects)
{
  stream_device_t<tables::codec_tower_t> bench;
  std::error_code const error = connect_with<fr::slip::slip_codec> (
      bench, static_cast<tables::codec_tower_t *> (nullptr));
  EXPECT_FALSE (error) << error.message ();
}

TEST (LumexClientWire,
      ExplicitWire_WhenItLinksStreamsOnly_ThenMessagesAreNotSupported)
{
  // The endpoint is of a kind the wire has no link for: not_supported (and a
  // line in the log that says why).
  struct stream_only_wire_t
  {
    static pr::frame_link
    link (pr::endpoint_t const &, tr::stream::byte_stream opened)
    {
      return pr::frame_link (tr::framed::framed_stream<fr::slip::slip_codec> (
          std::move (opened), fr::slip::slip_codec ()));
    }
  };
  datagram_device_t<tower_t> bench;
  std::error_code const error = connect_with<stream_only_wire_t> (
      bench, static_cast<tower_t *> (nullptr));
  EXPECT_EQ (error, protocol_errc::not_supported);
}

TEST (LumexClientWire,
      ExplicitWire_WhenDiscoveryIsGivenTheWireStruct_ThenItFindsTheDevice)
{
  stream_device_t<tower_t> bench;
  std::vector<pr::endpoint_t> candidates;
  candidates.push_back (bench.endpoint ());
  pr::discovery_options_t options;
  options.timers = bench.clock.source ();
  options.per_candidate = ms (500);
  int calls = 0;
  std::vector<pr::discovery_result_t> results;
  pr::async_discover<tower_t, tables::tower_wire_t> (
      bench.context.get_executor (), candidates, options,
      [&] (std::error_code, std::vector<pr::discovery_result_t> got)
        {
          ++calls;
          results = std::move (got);
        });
  EXPECT_TRUE (bench.run_until ([&] () { return calls != 0; }));
  bench.settle ();
  ASSERT_EQ (results.size (), 1u);
  EXPECT_TRUE (results[0].found) << results[0].reason.message ();
}

TEST (LumexClientWire,
      Simulator_WhenGivenNoCodec_ThenItTalksTheCodecOfTheTable)
{
  // Falsified by a simulator that frames with another codec: the client of
  // the table's wire would get nothing it can read.
  stream_device_t<tables::cobs_tower_t> bench;
  tr::stream::byte_stream stream (bench.impl);
  stream.async_open ([] (std::error_code) {});
  bench.settle ();
  pr::client_options_t options
      = pr::client_options_for<tables::cobs_tower_t> ();
  options.dialogue.timers = bench.clock.source ();
  pr::client<tables::cobs_tower_t> client (
      pr::wire_of_t<tables::cobs_tower_t>::link (pr::endpoint_t (),
                                                 std::move (stream)),
      options);
  pr::reply_of<tables::cobs_tower_t::STATUS_t> status;
  field::get<0> (status) = 2;
  field::get<1> (status) = 900;
  bench.device->set_reply<tables::cobs_tower_t::STATUS_t> (status);
  int calls = 0;
  std::error_code error;
  pr::reply_of<tables::cobs_tower_t::STATUS_t> got;
  client.STATUS (
      [&] (std::error_code ended,
           pr::reply_of<tables::cobs_tower_t::STATUS_t> value)
        {
          ++calls;
          error = ended;
          got = value;
        });
  EXPECT_TRUE (bench.run_until ([&] () { return calls != 0; }));
  bench.settle ();
  EXPECT_FALSE (error) << error.message ();
  EXPECT_EQ (field::get<0> (got), 2);
  EXPECT_EQ (field::get<1> (got), 900);
  // The wire carried the table's frames: the delimiter of the COBS wire.
  std::vector<std::uint8_t> const written = bench.mock->control.written ();
  ASSERT_FALSE (written.empty ());
  EXPECT_EQ (written.back (), 0x0A);
}

TEST (
    LumexClientWire,
    Simulator_WhenOverMessagesWithoutACodec_ThenItListensToTheReportOfTheWire)
{
  // The datagram constructor takes the codec and the report ID of the wire.
  datagram_device_t<tower_t> bench;
  tr::datagram::message_transport transport (bench.impl);
  transport.async_open ([] (std::error_code) {});
  bench.settle ();
  pr::client_options_t options = pr::client_options_for<tower_t> ();
  options.dialogue.timers = bench.clock.source ();
  pr::client<tower_t> client (
      pr::wire_of_t<tower_t>::link (pr::endpoint_t (), std::move (transport)),
      options);
  identified_t const out = identify_on (bench, client);
  EXPECT_FALSE (out.error) << out.error.message ();
  EXPECT_EQ (out.identity.model, "Tower-7");
  std::vector<tr::datagram::message_t> const sent
      = bench.mock->control.sent ();
  ASSERT_FALSE (sent.empty ());
  EXPECT_EQ (sent[0].report_id, 3);
}
} // namespace
