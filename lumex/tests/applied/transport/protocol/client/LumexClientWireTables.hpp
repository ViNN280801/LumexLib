// The tables of the tests of the wire in the table and of connect<P>
// (LumexClientWire, LumexClientConnect): an invented signal tower with the
// forms of the framing_ argument (a codec of core/framing, a wire struct, a
// tag), an identity reader named by the table, a table that falls back to
// identity_of_t, and layers that inherit or replace the wire. No real device,
// its names, codes or values are in them.
#ifndef LUMEX_TESTS_APPLIED_TRANSPORT_PROTOCOL_CLIENT_WIRE_TABLES_HPP
#define LUMEX_TESTS_APPLIED_TRANSPORT_PROTOCOL_CLIENT_WIRE_TABLES_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include <system_error>
#include <vector>

#include "lumex/applied/transport/LumexTransport"
#include "lumex/core/framing/LumexFraming"
#include "lumex/core/protocol/LumexProtocol"

namespace lumex_tests
{
namespace wire_tables
{
namespace tr = lumex::applied::transport;
namespace pr = lumex::applied::transport::protocol;
namespace dialogue = lumex::applied::transport::protocol::dialogue;
namespace fr = lumex::core::framing;
namespace field = lumex::core::protocol::field;

/// A framing_ argument that names no wire.
struct no_wire_t
{
};

/// The wire of the tower: SLIP, report 3 on a message transport, and a
/// sequence that switches the device to the protocol first.
struct tower_wire_t
{
  using codec_type = fr::slip::slip_codec;

  static codec_type
  make_codec ()
  {
    return codec_type ();
  }

  static std::uint8_t
  report_id ()
  {
    return 3;
  }

  static std::vector<std::uint8_t>
  out_of_band (pr::endpoint_t const &)
  {
    return std::vector<std::uint8_t> ({ 0xAA, 0x55 });
  }
};

/// A wire whose codec has options of its own: COBS ending a frame with 0x0A.
struct cobs_wire_t
{
  using codec_type = fr::cobs::cobs_codec;

  static codec_type
  make_codec ()
  {
    fr::cobs::cobs_options_t options;
    options.delimiter = 0x0A;
    return codec_type (options);
  }
};

/// How WHO reads as an identity, named next to the row that tells.
struct tower_identity_t
{
  template <typename Reply>
  static std::error_code
  read (Reply const &who, pr::identity_t &identity)
  {
    if (field::get<0> (who) == 0)
      return lumex::core::protocol::error::make_error_code (
          lumex::core::protocol::error::protocol_errc::invalid_value);
    identity.model = "Tower-" + std::to_string (int (field::get<0> (who)));
    identity.firmware = field::get<1> (who);
    identity.serial_number = std::to_string (int (field::get<2> (who)));
    return std::error_code ();
  }
};

/// The reader of the layer that replaces the options.
struct cobs_tower_identity_t
{
  template <typename Reply>
  static std::error_code
  read (Reply const &who, pr::identity_t &identity)
  {
    identity.model = "Cobs-" + std::to_string (int (field::get<0> (who)));
    identity.firmware = field::get<1> (who);
    return std::error_code ();
  }
};

/// A reader that emits a cancellation while it reads the reply (the reply is
/// good): the cancel then comes just before the identification ends. The test
/// sets the signal; the read runs on the thread that polls the context.
struct cancelling_identity_t
{
  static asio::cancellation_signal *&
  signal ()
  {
    static asio::cancellation_signal *made = nullptr;
    return made;
  }

  template <typename Reply>
  static std::error_code
  read (Reply const &who, pr::identity_t &identity)
  {
    if (signal () != nullptr)
      signal ()->emit (asio::cancellation_type::terminal);
    return tower_identity_t::read (who, identity);
  }
};

/// A reader that is no reader: its read takes something else.
struct bad_identity_t
{
  static std::error_code
  read (int, pr::identity_t &)
  {
    return std::error_code ();
  }
};

struct tower_header_t
{
  using lumex_vocabulary = dialogue::vocabulary_t;
  static LUMEX_CONSTEXPR std::size_t key_width = 1;

  template <typename P>
  using dialogue_options = dialogue::options<
      dialogue::identify_with<typename P::WHO_t, tower_identity_t>,
      dialogue::default_timeout_ms<150>>;
};

struct cobs_header_t
{
  using lumex_vocabulary = dialogue::vocabulary_t;
  static LUMEX_CONSTEXPR std::size_t key_width = 1;

  template <typename P>
  using dialogue_options = dialogue::options<
      dialogue::identify_with<typename P::WHO_t, cobs_tower_identity_t>,
      dialogue::default_timeout_ms<150>>;
};

struct cancelling_header_t
{
  using lumex_vocabulary = dialogue::vocabulary_t;
  static LUMEX_CONSTEXPR std::size_t key_width = 1;

  template <typename P>
  using dialogue_options = dialogue::options<
      dialogue::identify_with<typename P::WHO_t, cancelling_identity_t>,
      dialogue::default_timeout_ms<150>>;
};

/// identify_with without a reader: the hook identity_of_t reads.
struct hook_header_t
{
  using lumex_vocabulary = dialogue::vocabulary_t;
  static LUMEX_CONSTEXPR std::size_t key_width = 1;

  template <typename P>
  using dialogue_options
      = dialogue::options<dialogue::identify_with<typename P::WHO_t>,
                          dialogue::default_timeout_ms<150>>;
};

/// A reader and a hook for the same table: the reader wins.
struct both_header_t
{
  using lumex_vocabulary = dialogue::vocabulary_t;
  static LUMEX_CONSTEXPR std::size_t key_width = 1;

  template <typename P>
  using dialogue_options = dialogue::options<
      dialogue::identify_with<typename P::WHO_t, tower_identity_t>,
      dialogue::default_timeout_ms<150>>;
};

/// No identify_with at all.
struct plain_header_t
{
  using lumex_vocabulary = dialogue::vocabulary_t;
  static LUMEX_CONSTEXPR std::size_t key_width = 1;

  template <typename P>
  using dialogue_options
      = dialogue::options<dialogue::default_timeout_ms<150>>;
};

LUMEX_PROTOCOL_LAYOUT (who_t, (u8_, u16_be_, u16_be_),
                       ("model", "firmware", "serial"));
LUMEX_PROTOCOL_LAYOUT (status_t, (u8_, u16_be_), ("lit", "hours"));

// clang-format off
#define TOWER_ROWS(X, X_AS) \
  X (WHO, 0x01, "Identify", (), (), (who_t), (idempotent)) \
  X (STATUS, 0x10, "Read the status", (), (), (status_t), (idempotent)) \
  X (SET_LIGHT, 0x11, "Switch a light", (u8_), ("light"), (u8_), ())
#define NO_TOWER_ROWS(X, X_AS)
// clang-format on

/// The wire is a wire struct (the main table).
LUMEX_PROTOCOL_DEFINE (tower_t, tower_wire_t, tower_header_t, TOWER_ROWS);
/// The wire is a codec of core/framing used as it is.
LUMEX_PROTOCOL_DEFINE (codec_tower_t, fr::slip::slip_codec, tower_header_t,
                       TOWER_ROWS);
/// The wire is a codec with options of its own, named by a wire struct.
LUMEX_PROTOCOL_DEFINE (cobs_tower_t, cobs_wire_t, tower_header_t, TOWER_ROWS);
/// The table names no wire.
LUMEX_PROTOCOL_DEFINE (tag_tower_t, no_wire_t, tower_header_t, TOWER_ROWS);
/// A layer of the same wire.
LUMEX_PROTOCOL_EXTEND (inheriting_tower_t, tower_t, NO_TOWER_ROWS);
/// A layer with a wire and a reader of its own.
LUMEX_PROTOCOL_EXTEND_FRAMED (framed_tower_t, tower_t, cobs_wire_t,
                              cobs_header_t, NO_TOWER_ROWS);
/// A layer with a codec as it is, and the options of its base.
LUMEX_PROTOCOL_EXTEND_FRAMED (codec_layer_t, tower_t, fr::cobs::cobs_codec,
                              tower_header_t, NO_TOWER_ROWS);
/// identify_with, no reader: identity_of_t reads it.
LUMEX_PROTOCOL_DEFINE (hook_tower_t, tower_wire_t, hook_header_t, TOWER_ROWS);
/// A reader and identity_of_t.
LUMEX_PROTOCOL_DEFINE (both_tower_t, tower_wire_t, both_header_t, TOWER_ROWS);
/// The reader emits a cancellation.
LUMEX_PROTOCOL_DEFINE (cancelling_tower_t, tower_wire_t, cancelling_header_t,
                       TOWER_ROWS);
/// identify_with, no reader and no hook.
LUMEX_PROTOCOL_DEFINE (unread_tower_t, tower_wire_t, hook_header_t,
                       TOWER_ROWS);
/// No identify_with.
LUMEX_PROTOCOL_DEFINE (plain_tower_t, tower_wire_t, plain_header_t,
                       TOWER_ROWS);
} // namespace wire_tables
} // namespace lumex_tests

namespace lumex
{
namespace applied
{
namespace transport
{
namespace protocol
{
/// The hook for the table that names no reader.
template <> struct identity_of_t<lumex_tests::wire_tables::hook_tower_t>
{
  static std::error_code
  read (reply_of<lumex_tests::wire_tables::hook_tower_t::WHO_t> const &who,
        identity_t &identity)
  {
    namespace fl = lumex::core::protocol::field;
    identity.model = "Hook-" + std::to_string (int (fl::get<0> (who)));
    identity.firmware = fl::get<1> (who);
    return std::error_code ();
  }
};

/// The hook the reader of the same table must win over.
template <> struct identity_of_t<lumex_tests::wire_tables::both_tower_t>
{
  static std::error_code
  read (reply_of<lumex_tests::wire_tables::both_tower_t::WHO_t> const &who,
        identity_t &identity)
  {
    namespace fl = lumex::core::protocol::field;
    identity.model = "Hook-" + std::to_string (int (fl::get<0> (who)));
    return std::error_code ();
  }
};
} // namespace protocol
} // namespace transport
} // namespace applied
} // namespace lumex

#endif // !LUMEX_TESTS_APPLIED_TRANSPORT_PROTOCOL_CLIENT_WIRE_TABLES_HPP
