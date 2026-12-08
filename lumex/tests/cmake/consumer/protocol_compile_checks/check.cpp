// Compile checks of the protocol table DSL, built by
// cmake.protocol_compile_checks. Exactly one of LUMEX_PROTOCOL_GOOD_CASE or
// LUMEX_PROTOCOL_BAD_CASE=<n> is defined; the fixture compiles with warnings
// as errors. Every bad case is a table that must be refused with the message
// of its own check (see CMakeLists.txt for the list). The tables are
// synthetic: an invented device, no real protocol.

#include <cstdint>
#include <ratio>
#include <string>
#include <system_error>
#include <type_traits>

#include "lumex/core/protocol/LumexProtocol"

namespace check_tables
{
enum class mode
{
  idle,
  busy
};

enum class other_mode
{
  off
};

struct codec
{
};

struct header
{
};

LUMEX_PROTOCOL_LAYOUT (state_t, (u8_<>, u16_le_<>), (mode, level));

// clang-format off
#define GOOD_ROWS(X, X_AS)                                                    \
  X (PING, 0x01, "Liveness", (), (), (), (idempotent))                        \
  X (SET_LEVEL, 0x02, "Set the level",                                        \
     (u16_le_<scale<std::ratio<1, 100> > >, u8_<>), (level, channel),     \
     (state_t), (timeout (100), retries (1), accepted_in (mode::idle)))       \
  X_AS (ERASE, "DELETE", 0x03, "Erase", (), (), (state_t), (dangerous))
// clang-format on

#if defined(LUMEX_PROTOCOL_GOOD_CASE)
LUMEX_PROTOCOL_DEFINE (good_protocol, codec, header, GOOD_ROWS);
LUMEX_PROTOCOL_CHECK_IDENTIFIERS (GOOD_ROWS);
// A name that is a platform macro takes the escape (identifier, "name"), and
// a value is read by the names of its fields.
LUMEX_PROTOCOL_LAYOUT (escaped_layout, (u8_<>, u8_<>),
                       ((major_, "major"), level));
// A group holds 60 names: the last one reads like the first.
LUMEX_PROTOCOL_LAYOUT (
    sixty_layout,
    (u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>,
     u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>,
     u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>,
     u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>,
     u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>,
     u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>),
    (n0, n1, n2, n3, n4, n5, n6, n7, n8, n9, n10, n11, n12, n13, n14, n15, n16,
     n17, n18, n19, n20, n21, n22, n23, n24, n25, n26, n27, n28, n29, n30, n31,
     n32, n33, n34, n35, n36, n37, n38, n39, n40, n41, n42, n43, n44, n45, n46,
     n47, n48, n49, n50, n51, n52, n53, n54, n55, n56, n57, n58, n59));
inline int
good_sixty_read ()
{
  ::lumex::core::protocol::field::layout_value_t<sixty_layout> value;
  value.n59 () = 3;
  return value.n0 () + value.n59 ();
}
// The text of a row keeps its commas, brackets and quotes in strings and
// character literals: the shape of the row and its names group are read right.
// clang-format off
#define TRICKY_ROWS(X, X_AS)                                                  \
  X (QUOTE, ',', "Set, (the \"level\"", (u8_<>), (level), (), ())             \
  X_AS (BRACKET, "A(B", 0x05, "One (", (u8_<>, u8_<>), (low, high), (), ())
// clang-format on
LUMEX_PROTOCOL_DEFINE (tricky_protocol, codec, header, TRICKY_ROWS);
inline int
good_named_read ()
{
  ::lumex::core::protocol::field::layout_value_t<escaped_layout> value;
  ::lumex::core::protocol::field::layout_value_t<state_t> state;
  return value.major_ () + value.level () + state.mode () + state.level ();
}
#define GOOD_LAYER_ROWS(X, X_AS)                                              \
  X_AS (MIN_LEVEL, "min", 0x04, "Lowest level", (), (), (state_t), ())
LUMEX_PROTOCOL_EXTEND (good_layer, good_protocol, GOOD_LAYER_ROWS);
static_assert (::lumex::core::protocol::dsl::command_count<good_layer>::value
                   == 4,
               "the good layer has four rows");
// The keys are different on a one-byte wire (the index needs them to be).
struct good_header
{
  static constexpr std::size_t key_width = 1;
};
LUMEX_PROTOCOL_DEFINE (good_wire, codec, good_header, GOOD_ROWS);
static_assert (::lumex::core::protocol::index::keys_unique<good_wire>::value,
               "the keys of the good table are different on the wire");
#define GOOD_PARAMS(P, P_AS)                                                  \
  P (SPEED, (1), "Speed", (u8_<>), RW, (limits (0, 9)))                       \
  P_AS (DELETE_ALL, "DELETE", ("AZ"), "Delete", (u8_<>), W, ())
LUMEX_PROTOCOL_REGISTRY (good_registry, GOOD_PARAMS);
static_assert (
    ::lumex::core::protocol::registry::is_registry<good_registry>::value,
    "the good registry is a registry");

#elif LUMEX_PROTOCOL_BAD_CASE == 1
// 1: a row with fewer field names than fields.
#define BAD_ROWS(X, X_AS)                                                     \
  X (SET_LEVEL, 0x02, "Set", (u16_le_<>, u8_<>), (level), (), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);

#elif LUMEX_PROTOCOL_BAD_CASE == 2
// 2: a row with more field names than fields.
#define BAD_ROWS(X, X_AS)                                                     \
  X (SET_LEVEL, 0x02, "Set", (u16_le_<>), (level, channel), (), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);

#elif LUMEX_PROTOCOL_BAD_CASE == 3
// 3: a layout with fewer names than fields.
LUMEX_PROTOCOL_LAYOUT (bad_layout, (u8_<>, u8_<>, u8_<>), (a, b));

#elif LUMEX_PROTOCOL_BAD_CASE == 4
// 4: a row identifier that is a platform macro name, without X_AS.
#define BAD_ROWS(X, X_AS) X (DELETE, 0x03, "Erase", (), (), (), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);

#elif LUMEX_PROTOCOL_BAD_CASE == 5
// 5: the same through the standalone check, without a protocol.
#define BAD_ROWS(X, X_AS)                                                     \
  X (PING, 0x01, "Liveness", (), (), (), ())                                  \
  X (ERROR, 0x02, "Last error", (), (), (), ())
LUMEX_PROTOCOL_CHECK_IDENTIFIERS (BAD_ROWS);

#elif LUMEX_PROTOCOL_BAD_CASE == 6
// 6: a layer row named after a platform macro.
LUMEX_PROTOCOL_DEFINE (good_protocol, codec, header, GOOD_ROWS);
#define BAD_LAYER_ROWS(X, X_AS) X (min, 0x04, "Lowest", (), (), (), ())
LUMEX_PROTOCOL_EXTEND (bad_layer, good_protocol, BAD_LAYER_ROWS);

#elif LUMEX_PROTOCOL_BAD_CASE == 7
// 7: two reply types.
#define BAD_ROWS(X, X_AS)                                                     \
  X (PING, 0x01, "Liveness", (), (), (state_t, state_t), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);

#elif LUMEX_PROTOCOL_BAD_CASE == 8
// 8: an option given twice.
#define BAD_ROWS(X, X_AS)                                                     \
  X (PING, 0x01, "Liveness", (), (), (), (timeout (10), timeout (20)))
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);

#elif LUMEX_PROTOCOL_BAD_CASE == 9
// 9: a value that is no option.
#define BAD_ROWS(X, X_AS) X (PING, 0x01, "Liveness", (), (), (), (42))
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);

#elif LUMEX_PROTOCOL_BAD_CASE == 10
// 10: a type that is no field in a field group.
#define BAD_ROWS(X, X_AS) X (PING, 0x01, "Liveness", (int), (n), (), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);

#elif LUMEX_PROTOCOL_BAD_CASE == 11
// 11: get_option of an option the row does not have.
LUMEX_PROTOCOL_DEFINE (good_protocol, codec, header, GOOD_ROWS);
static_assert (::lumex::core::protocol::dsl::get_option<
                   ::lumex::core::protocol::dsl::kind::stream> (
                   good_protocol::PING_t::options ())
                       .interval_ms
                   == 0,
               "unreachable");

#elif LUMEX_PROTOCOL_BAD_CASE == 12
// 12: accepted_in with enumerators of two enumerations.
#define BAD_ROWS(X, X_AS)                                                     \
  X (PING, 0x01, "Liveness", (), (), (),                                      \
     (accepted_in (mode::idle, other_mode::off)))
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);

#elif LUMEX_PROTOCOL_BAD_CASE == 13
// 13: a field with two scales.
#define BAD_ROWS(X, X_AS)                                                     \
  X (PING, 0x01, "Liveness",                                                  \
     (u16_le_<scale<std::ratio<1, 10>>, scale<std::ratio<1, 100>>>), (level), \
     (), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#elif LUMEX_PROTOCOL_BAD_CASE == 14
// 14: a row identifier that is a C++ keyword.
#define BAD_ROWS(X, X_AS) X (delete, 0x01, "Erase", (), (), (), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);

#elif LUMEX_PROTOCOL_BAD_CASE == 15
// 15: a row identifier that is a macro of this translation unit (not of a
// platform header).
#define WIDGET_CODE 5
#define BAD_ROWS(X, X_AS) X (WIDGET_CODE, 0x01, "Code", (), (), (), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);

#elif LUMEX_PROTOCOL_BAD_CASE == 16
// 16: a field group names a layout of the user's namespace that a word of
// the vocabulary hides (stream).
LUMEX_PROTOCOL_LAYOUT (stream, (u8_<>), (rate));
#define BAD_ROWS(X, X_AS) X (PING, 0x01, "Liveness", (stream), (s), (), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);

#elif LUMEX_PROTOCOL_BAD_CASE == 17
// 17: a reply names a word of the vocabulary (level).
#define BAD_ROWS(X, X_AS) X (PING, 0x01, "Liveness", (), (), (level), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);

#elif LUMEX_PROTOCOL_BAD_CASE == 18
// 18: a reply names a layout hidden by the row's own type (row status,
// layout status_t).
LUMEX_PROTOCOL_LAYOUT (status_t, (u8_<>), (mode));
#define BAD_ROWS(X, X_AS) X (status, 0x01, "Status", (), (), (status_t), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);

#elif LUMEX_PROTOCOL_BAD_CASE == 19
// 19: a reply that is no field, layout or reply kind.
#define BAD_ROWS(X, X_AS) X (PING, 0x01, "Liveness", (), (), (int), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);

#elif LUMEX_PROTOCOL_BAD_CASE == 20
// 20: a row of an aligned binary layout with a misplaced 2-byte field.
struct aligned_header
{
  using layout_type = ::lumex::core::protocol::layout::binary_layout<
      ::lumex::core::protocol::layout::natural_alignment<0>>;
};
#define BAD_ROWS(X, X_AS)                                                     \
  X (SET, 0x01, "Set", (u8_<>, u16_le_<>), (a, b), (), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, aligned_header, BAD_ROWS);
inline void
use_bad ()
{
  ::lumex::core::protocol::layout::bytes_t out;
  (void)::lumex::core::protocol::layout::encode_request<bad_protocol,
                                                        bad_protocol::SET_t> (
      out, 1, 2);
}

#elif LUMEX_PROTOCOL_BAD_CASE == 21
// 21: a floating field in a decimal fixed-width layout.
inline void
use_bad ()
{
  ::lumex::core::protocol::layout::bytes_t out;
  (void)::lumex::core::protocol::layout::encode<
      ::lumex::core::protocol::layout::fixed_width_text_layout<10>,
      ::lumex::core::protocol::field::f32_le_<>> (out, 1.0f);
}

#elif LUMEX_PROTOCOL_BAD_CASE == 22
// 22: an optional tail that is not the last field.
LUMEX_PROTOCOL_LAYOUT (bad_layout, (optional_tail_<u8_<>>, u8_<>),
                       (tail, after));
inline void
use_bad ()
{
  (void)::lumex::core::protocol::layout::decode<
      ::lumex::core::protocol::layout::binary_layout<>, bad_layout> (
      ::lumex::core::protocol::layout::bytes_view_t ());
}

#elif LUMEX_PROTOCOL_BAD_CASE == 23
// 23: the reply of a row that has none.
LUMEX_PROTOCOL_DEFINE (good_protocol, codec, header, GOOD_ROWS);
inline void
use_bad ()
{
  (void)::lumex::core::protocol::layout::decode_reply<good_protocol,
                                                      good_protocol::PING_t> (
      ::lumex::core::protocol::layout::bytes_view_t ());
}

#elif LUMEX_PROTOCOL_BAD_CASE == 24
// 24: decoding a reply kind of the dialogue with the core.
template <typename A, typename N> struct ack_nak
{
  using lumex_protocol_reply = ::lumex::core::protocol::dsl::reply_tag;
};
#define BAD_ROWS(X, X_AS)                                                     \
  X (PING, 0x01, "Liveness", (), (), (ack_nak<u8_<>, u8_<>>), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
inline void
use_bad ()
{
  (void)::lumex::core::protocol::layout::decode_reply<bad_protocol,
                                                      bad_protocol::PING_t> (
      ::lumex::core::protocol::layout::bytes_view_t ());
}

#elif LUMEX_PROTOCOL_BAD_CASE == 25
// 25: a request with fewer arguments than fields.
LUMEX_PROTOCOL_DEFINE (good_protocol, codec, header, GOOD_ROWS);
inline void
use_bad ()
{
  (void)::lumex::core::protocol::layout::make_request<
      good_protocol::SET_LEVEL_t> (1.5);
}

#elif LUMEX_PROTOCOL_BAD_CASE == 26
// 26: two parts of a split word that share a bit.
LUMEX_PROTOCOL_LAYOUT (bad_layout,
                       (split_<u8_<>, bits_<u8_<>, 0, 4>, bits_<u8_<>, 3, 2>>),
                       (word));
inline void
use_bad ()
{
  (void)::lumex::core::protocol::layout::decode<
      ::lumex::core::protocol::layout::binary_layout<>, bad_layout> (
      ::lumex::core::protocol::layout::bytes_view_t ());
}

#elif LUMEX_PROTOCOL_BAD_CASE == 27
// 27: a fractional argument for an integer field without a scale.
LUMEX_PROTOCOL_DEFINE (good_protocol, codec, header, GOOD_ROWS);
inline void
use_bad ()
{
  (void)::lumex::core::protocol::layout::make_request<
      good_protocol::SET_LEVEL_t> (1.5, 2.5);
}

#elif LUMEX_PROTOCOL_BAD_CASE == 28
// 28: a header naming a vocabulary that does not derive from the core one.
struct lone_vocabulary
{
};
struct lone_header
{
  using lumex_vocabulary = lone_vocabulary;
};
#define BAD_ROWS(X, X_AS) X (PING, 0x01, "Liveness", (), (), (), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, lone_header, BAD_ROWS);

#elif LUMEX_PROTOCOL_BAD_CASE == 29
// 29: a layout that names itself among its fields.
LUMEX_PROTOCOL_LAYOUT (node_t, (u8_<>, node_t), (value, next));

#elif LUMEX_PROTOCOL_BAD_CASE == 30
// 30: a registry key given an enumerator of another registry.
#define FIRST_PARAMS(P, P_AS) P (SPEED, (1), "Speed", (u8_<>), RW, ())
#define SECOND_PARAMS(P, P_AS) P (LEVEL, (1), "Level", (u8_<>), RW, ())
LUMEX_PROTOCOL_REGISTRY (first_registry, FIRST_PARAMS);
LUMEX_PROTOCOL_REGISTRY (second_registry, SECOND_PARAMS);
void
use_wrong_registry ()
{
  first_registry::id value = first_registry::SPEED;
  ::lumex::core::protocol::registry::registry_key_<
      first_registry,
      ::lumex::core::protocol::field::u8_<>>::assign (value,
                                                      second_registry::LEVEL);
}

#elif LUMEX_PROTOCOL_BAD_CASE == 31
// 31: two rows with one integer key on the wire, asked for the index.
struct narrow_header
{
  static constexpr std::size_t key_width = 1;
};
#define BAD_ROWS(X, X_AS)                                                     \
  X (ONE, 0x01, "One", (), (), (), ())                                        \
  X (TWO, 0x101, "Two", (), (), (), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, narrow_header, BAD_ROWS);
void
use_index ()
{
  (void)::lumex::core::protocol::index::protocol_index<bad_protocol> ();
}

#elif LUMEX_PROTOCOL_BAD_CASE == 32
// 32: a registry row with two types.
#define BAD_PARAMS(P, P_AS) P (SPEED, (1), "Speed", (u8_<>, u8_<>), RW, ())
LUMEX_PROTOCOL_REGISTRY (bad_registry, BAD_PARAMS);

#elif LUMEX_PROTOCOL_BAD_CASE == 33
// 33: a registry row named after a platform macro without P_AS.
#define BAD_PARAMS(P, P_AS) P (DELETE, (1), "Delete", (u8_<>), RW, ())
LUMEX_PROTOCOL_REGISTRY (bad_registry, BAD_PARAMS);

#elif LUMEX_PROTOCOL_BAD_CASE == 34
// 34: a registry value given a string.
#define VALUE_PARAMS(P, P_AS) P (SPEED, (1), "Speed", (u8_<>), RW, ())
LUMEX_PROTOCOL_REGISTRY (value_registry, VALUE_PARAMS);
void
use_string_value ()
{
  ::lumex::core::protocol::registry::parameter_value_t value
      = ::lumex::core::protocol::registry::parameter_value_t ();
  ::lumex::core::protocol::registry::registry_value_<
      value_registry, 0,
      ::lumex::core::protocol::field::u8_<>>::assign (value, "fast");
}

#elif LUMEX_PROTOCOL_BAD_CASE == 35
// 35: the index of a binary layer whose header names no key width and no
// key reader (0x01 is an int, not the width of the key on the wire).
#define BAD_ROWS(X, X_AS) X (ONE, 0x01, "One", (), (), (), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
void
use_unwidthed_index ()
{
  (void)::lumex::core::protocol::index::build_index<bad_protocol> ();
}

#elif LUMEX_PROTOCOL_BAD_CASE == 36
// 36: a registry with a floating entry used by registry_value_.
#define FLOAT_PARAMS(P, P_AS) P (RATIO, (1), "Ratio", (f32_le_<>), RW, ())
LUMEX_PROTOCOL_REGISTRY (float_registry, FLOAT_PARAMS);
void
use_float_registry ()
{
  ::lumex::core::protocol::registry::parameter_value_t value
      = ::lumex::core::protocol::registry::parameter_value_t ();
  ::lumex::core::protocol::registry::registry_value_<
      float_registry, 0,
      ::lumex::core::protocol::field::i32_le_<>>::assign (value, 1.5);
}

#elif LUMEX_PROTOCOL_BAD_CASE >= 37 && LUMEX_PROTOCOL_BAD_CASE <= 42
namespace layout = ::lumex::core::protocol::layout;
namespace dsl = ::lumex::core::protocol::dsl;
namespace index = ::lumex::core::protocol::index;
#if LUMEX_PROTOCOL_BAD_CASE == 37
// 37: a write_header the encoder cannot call (private).
struct bad_header
{
  static constexpr std::size_t key_width = 1;

private:
  static layout::encode_result_t
  write_header (layout::bytes_t &, dsl::key_value_t const &,
                layout::decode_context_t const *);
};
#elif LUMEX_PROTOCOL_BAD_CASE == 38
// 38: a write_header with the wrong parameters.
struct bad_header
{
  static constexpr std::size_t key_width = 1;
  static layout::encode_result_t write_header (layout::bytes_t &,
                                               dsl::key_value_t const &);
};
#elif LUMEX_PROTOCOL_BAD_CASE == 39
// 39: a write_header that is no static member.
struct bad_header
{
  static constexpr std::size_t key_width = 1;
  layout::encode_result_t write_header (layout::bytes_t &,
                                        dsl::key_value_t const &,
                                        layout::decode_context_t const *);
};
#elif LUMEX_PROTOCOL_BAD_CASE == 40
// 40: a tokenized layer whose header names write_header.
struct bad_header
{
  using layout_type = layout::tokenized_text_layout<','>;
  static layout::encode_result_t
  write_header (layout::bytes_t &, dsl::key_value_t const &,
                layout::decode_context_t const *);
};
#elif LUMEX_PROTOCOL_BAD_CASE == 41
// 41: a layer without a key reader (decimal digits, no reader named).
struct bad_header
{
  using layout_type = layout::fixed_width_text_layout<10>;
};
#else
// 42: a key reader without a writer twin and no write_header.
struct read_only_key
{
  static bool
  read (layout::bytes_view_t, index::key_read_t &)
  {
    return false;
  }
};
struct bad_header
{
  using key_reader = read_only_key;
};
#endif
#define BAD_ROWS(X, X_AS) X (ONE, 0x01, "One", (u8_<>), (value), (), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, bad_header, BAD_ROWS);
struct visitor
{
  template <typename Row, typename Value>
  void
  request (Value const &)
  {
  }

  template <typename Row, typename Value>
  void
  reply (Value const &)
  {
  }
};
void
use_messages ()
{
  layout::bytes_t out;
#if LUMEX_PROTOCOL_BAD_CASE == 41
  (void)layout::dispatch_message<bad_protocol> (
      layout::bytes_view_t (out.data (), out.size ()),
      index::frame_direction::rx, visitor ());
#else
  (void)layout::encode_message<bad_protocol, bad_protocol::ONE_t> (out, 1);
#endif
}

#elif LUMEX_PROTOCOL_BAD_CASE >= 43 && LUMEX_PROTOCOL_BAD_CASE <= 49
namespace layout = ::lumex::core::protocol::layout;
namespace dsl = ::lumex::core::protocol::dsl;
namespace field = ::lumex::core::protocol::field;
namespace index = ::lumex::core::protocol::index;
struct hook_reply
{
  using lumex_protocol_reply = dsl::reply_tag;
#if LUMEX_PROTOCOL_BAD_CASE == 43
  // 43: a describe hook of a reply kind with the wrong parameters.
  template <typename P, typename Row>
  static std::error_code
  lumex_describe_reply (layout::bytes_view_t, std::string &)
  {
    return std::error_code ();
  }
#elif LUMEX_PROTOCOL_BAD_CASE == 44
  // 44: the text of a reply kind that is no static function.
  int lumex_reply_text;
#endif
};
struct text_kind
{
};
struct text_option
{
  using option_kind = text_kind;
  static constexpr char const *
  option_name ()
  {
#if LUMEX_PROTOCOL_BAD_CASE == 48
    // 48: an option named like a key of the core options.
    return "firmware";
#else
    return "texted";
#endif
  }
  std::int64_t
  view_value () const
  {
    return 0;
  }
#if LUMEX_PROTOCOL_BAD_CASE == 45
  // 45: the text of an option that is no member function.
  static int view_text;
#elif LUMEX_PROTOCOL_BAD_CASE == 49
  // 49: option_repeats that is no type with a constant.
  static int option_repeats;
#endif
};
template <typename P> struct refuses : std::false_type
{
};
struct hook_vocabulary : ::lumex::core::protocol::dsl::vocabulary
{
  template <typename R> using hooked = hook_reply;
  static constexpr text_option
  texted ()
  {
    return text_option ();
  }
#if LUMEX_PROTOCOL_BAD_CASE == 46
  // 46: a check of the vocabulary that is no member template.
  static constexpr bool lumex_check_protocol = true;
#elif LUMEX_PROTOCOL_BAD_CASE == 47
  // 47: a check of the vocabulary that refuses the protocol.
  template <typename P> using lumex_check_protocol = refuses<P>;
#endif
};
struct hook_header
{
  using lumex_vocabulary = hook_vocabulary;
  static constexpr std::size_t key_width = 1;
};
#define BAD_ROWS(X, X_AS)                                                     \
  X (ONE, 0x01, "One", (), (), (hooked<int>), (texted ()))
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, hook_header, BAD_ROWS);
void
use_hooked_index ()
{
  (void)index::build_index<bad_protocol> ();
}
#endif

#if defined(LUMEX_PROTOCOL_BAD_CASE) && LUMEX_PROTOCOL_BAD_CASE >= 50         \
    && LUMEX_PROTOCOL_BAD_CASE <= 56
// 50 to 56: the words of a scenario.
template <typename A, typename N> struct scenario_kind_t
{
  using lumex_protocol_reply = ::lumex::core::protocol::dsl::reply_tag;
};
struct scenario_header_t
{
  static constexpr std::size_t key_width = 1;
};
#define SCENARIO_ROWS(X, X_AS)                                                \
  X (READ, 0x01, "Read", (), (), (u8_), ())                                   \
  X (ERASE, 0x02, "Erase", (), (), (u8_), (dangerous))                        \
  X (KIND, 0x03, "Kind", (), (), (scenario_kind_t<u8_<>, u8_<>>), ())
#define OTHER_SCENARIO_ROWS(X, X_AS) X (FOREIGN, 0x40, "F", (), (), (u8_), ())
LUMEX_PROTOCOL_DEFINE (scenario_protocol, codec, scenario_header_t,
                       SCENARIO_ROWS);
LUMEX_PROTOCOL_DEFINE (other_scenario_protocol, codec, scenario_header_t,
                       OTHER_SCENARIO_ROWS);
inline bool
any_value (std::uint8_t const &)
{
  return true;
}
#if LUMEX_PROTOCOL_BAD_CASE == 50
LUMEX_PROTOCOL_SCENARIO (bad_scenario, scenario_protocol,
                         (send<scenario_protocol::ERASE_t> ()));
#elif LUMEX_PROTOCOL_BAD_CASE == 51
LUMEX_PROTOCOL_SCENARIO (bad_scenario, scenario_protocol,
                         (send<scenario_protocol::READ_t> (confirm)));
#elif LUMEX_PROTOCOL_BAD_CASE == 52
LUMEX_PROTOCOL_SCENARIO (bad_scenario, scenario_protocol,
                         (send<other_scenario_protocol::FOREIGN_t> ()));
#elif LUMEX_PROTOCOL_BAD_CASE == 53
LUMEX_PROTOCOL_SCENARIO (bad_scenario, scenario_protocol,
                         (expect<other_scenario_protocol::FOREIGN_t> ()));
#elif LUMEX_PROTOCOL_BAD_CASE == 54
LUMEX_PROTOCOL_SCENARIO (
    bad_scenario, scenario_protocol,
    (branch_on_reply<other_scenario_protocol::FOREIGN_t> (&any_value, "end")),
    (label ("end")));
#elif LUMEX_PROTOCOL_BAD_CASE == 55
LUMEX_PROTOCOL_SCENARIO (
    bad_scenario, scenario_protocol,
    (branch_on_reply<scenario_protocol::KIND_t> (&any_value, "end")),
    (label ("end")));
#elif LUMEX_PROTOCOL_BAD_CASE == 56
LUMEX_PROTOCOL_SCENARIO (bad_scenario, scenario_protocol,
                         (wait_state (1.5, 100)));
#endif
inline void
use_scenario ()
{
  (void)bad_scenario::make ();
}
#elif defined(LUMEX_PROTOCOL_BAD_CASE) && LUMEX_PROTOCOL_BAD_CASE >= 57
// 57 to 93: the names of the fields, the shape of a row, the numbers of the
// options. Every message is the library's and the first error of the case.
#if LUMEX_PROTOCOL_BAD_CASE == 57
// 57: a field name that is a C++ keyword, in a layout.
LUMEX_PROTOCOL_LAYOUT (keyword_layout, (u8_<>, u8_<>), (delete, level));
#elif LUMEX_PROTOCOL_BAD_CASE == 58
// 58: a field name that is a platform macro name, in a row.
#define BAD_ROWS(X, X_AS) X (SET, 0x02, "Set", (u8_<>), (major), (), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#elif LUMEX_PROTOCOL_BAD_CASE == 59
// 59: field::get<I> past the last field of a value.
inline int
past_the_last ()
{
  ::lumex::core::protocol::field::record<::lumex::core::protocol::field::u8_<>,
                                         ::lumex::core::protocol::field::u8_<>,
                                         ::lumex::core::protocol::field::u8_<>>
      value;
  return ::lumex::core::protocol::field::get<5> (value);
}
#elif LUMEX_PROTOCOL_BAD_CASE == 60
// 60: a field name that is a macro of the translation unit.
#define LEVEL_MACRO 5
LUMEX_PROTOCOL_LAYOUT (macro_layout, (u8_<>), (LEVEL_MACRO));
#elif LUMEX_PROTOCOL_BAD_CASE == 61
// 61: a row of six parts (the options are missing).
#define BAD_ROWS(X, X_AS) X (SET, 0x02, "Set", (), (), (state_t))
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#elif LUMEX_PROTOCOL_BAD_CASE == 62
// 62: a row of eight parts (two fields, none of them in parentheses).
#define BAD_ROWS(X, X_AS)                                                     \
  X (SET, 0x02, "Set", u8_<>, u16_le_<>, (level, channel), (), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#elif LUMEX_PROTOCOL_BAD_CASE == 63
// 63: an X_AS row of seven parts.
#define BAD_ROWS(X, X_AS) X_AS (SET, "SET-ONE", 0x02, "Set", (), (), (state_t))
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#elif LUMEX_PROTOCOL_BAD_CASE == 64
// 64: a names group without parentheses.
#define BAD_ROWS(X, X_AS) X (SET, 0x02, "Set", (u8_<>), level, (), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#elif LUMEX_PROTOCOL_BAD_CASE == 65
// 65: a field group without parentheses.
#define BAD_ROWS(X, X_AS) X (SET, 0x02, "Set", u8_<>, (level), (), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#elif LUMEX_PROTOCOL_BAD_CASE == 66
// 66: a negative timeout.
#define BAD_ROWS(X, X_AS) X (PING, 0x01, "Ping", (), (), (), (timeout (-5)))
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#elif LUMEX_PROTOCOL_BAD_CASE == 67
// 67: a negative number of retries.
#define BAD_ROWS(X, X_AS)                                                     \
  X (PING, 0x01, "Ping", (), (), (), (retries (-1), timeout (20)))
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#elif LUMEX_PROTOCOL_BAD_CASE == 69
// 69: a named layout with a misplaced 2-byte field, in a row of an aligned
// binary layout (the layout is walked field by field, not taken as one word).
struct aligned_named_header
{
  using layout_type = ::lumex::core::protocol::layout::binary_layout<
      ::lumex::core::protocol::layout::natural_alignment<0>>;
};
LUMEX_PROTOCOL_LAYOUT (misplaced_layout, (u8_<>, u16_le_<>), (a, b));
#define BAD_ROWS(X, X_AS)                                                     \
  X (SET, 0x01, "Set", (u8_<>, u8_<>, misplaced_layout), (c, d, e), (), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, aligned_named_header, BAD_ROWS);
inline void
use_bad ()
{
  ::lumex::core::protocol::layout::bytes_t out;
  (void)::lumex::core::protocol::layout::encode_request<bad_protocol,
                                                        bad_protocol::SET_t> (
      out, 1, 2,
      ::lumex::core::protocol::field::layout_value_t<misplaced_layout> ());
}
#elif LUMEX_PROTOCOL_BAD_CASE == 68
// 68: an escaped field name whose identifier is a C++ keyword.
LUMEX_PROTOCOL_LAYOUT (escaped_keyword_layout, (u8_<>), ((delete, "delete")));
#elif LUMEX_PROTOCOL_BAD_CASE == 70
// 70: a name written in quotes (the way the tables wrote them before), in a
// layout.
LUMEX_PROTOCOL_LAYOUT (quoted_layout, (u8_<>), ("mode"));
#elif LUMEX_PROTOCOL_BAD_CASE == 71
// 71: a name written in quotes, in a row.
#define BAD_ROWS(X, X_AS) X (SET, 0x02, "Set", (u8_<>), ("mode"), (), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#elif LUMEX_PROTOCOL_BAD_CASE == 72
// 72: a field named like the layout alias of the value type.
LUMEX_PROTOCOL_LAYOUT (reserved_layout, (u8_<>, u8_<>), (level, lumex_layout));
#elif LUMEX_PROTOCOL_BAD_CASE == 73
// 73: a field named like the command alias of the request, in a row.
#define BAD_ROWS(X, X_AS)                                                     \
  X (SET, 0x02, "Set", (u8_<>, u8_<>), (level, lumex_command), (), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#elif LUMEX_PROTOCOL_BAD_CASE == 74
// 74: a field named like the value type of a layout.
LUMEX_PROTOCOL_LAYOUT (reserved_layout, (u8_<>), (lumex_value));
#elif LUMEX_PROTOCOL_BAD_CASE == 75
// 75: a field named like the template parameter of the value type.
LUMEX_PROTOCOL_LAYOUT (reserved_layout, (u8_<>), (LumexRecord));
#elif LUMEX_PROTOCOL_BAD_CASE == 76
// 76: a field named like the value type of a row.
#define BAD_ROWS(X, X_AS)                                                     \
  X (SET, 0x02, "Set", (u8_<>), (lumex_request_value), (), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#elif LUMEX_PROTOCOL_BAD_CASE == 77
// 77: an escape of one element.
LUMEX_PROTOCOL_LAYOUT (escape_layout, (u8_<>), ((major_)));
#elif LUMEX_PROTOCOL_BAD_CASE == 78
// 78: an escape of three elements.
LUMEX_PROTOCOL_LAYOUT (escape_layout, (u8_<>), ((major_, "major", level)));
#elif LUMEX_PROTOCOL_BAD_CASE == 79
// 79: an escape whose second element is not a string.
LUMEX_PROTOCOL_LAYOUT (escape_layout, (u8_<>), ((major_, major)));
#elif LUMEX_PROTOCOL_BAD_CASE == 80
// 80: a layout of 61 names (a group holds 60).
LUMEX_PROTOCOL_LAYOUT (
    long_layout,
    (u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>,
     u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>,
     u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>,
     u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>,
     u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>,
     u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>,
     u8_<>),
    (n0, n1, n2, n3, n4, n5, n6, n7, n8, n9, n10, n11, n12, n13, n14, n15, n16,
     n17, n18, n19, n20, n21, n22, n23, n24, n25, n26, n27, n28, n29, n30, n31,
     n32, n33, n34, n35, n36, n37, n38, n39, n40, n41, n42, n43, n44, n45, n46,
     n47, n48, n49, n50, n51, n52, n53, n54, n55, n56, n57, n58, n59, n60));
#elif LUMEX_PROTOCOL_BAD_CASE == 81
// 81: a row of 61 names.
#define BAD_ROWS(X, X_AS)                                                     \
  X (SET, 0x02, "Set",                                                        \
     (u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>,   \
      u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>,   \
      u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>,   \
      u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>,   \
      u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>,   \
      u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>, u8_<>,   \
      u8_<>),                                                                 \
     (n0, n1, n2, n3, n4, n5, n6, n7, n8, n9, n10, n11, n12, n13, n14, n15,   \
      n16, n17, n18, n19, n20, n21, n22, n23, n24, n25, n26, n27, n28, n29,   \
      n30, n31, n32, n33, n34, n35, n36, n37, n38, n39, n40, n41, n42, n43,   \
      n44, n45, n46, n47, n48, n49, n50, n51, n52, n53, n54, n55, n56, n57,   \
      n58, n59, n60),                                                         \
     (), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#elif LUMEX_PROTOCOL_BAD_CASE == 82
// 82: a field name that is a macro of the translation unit, in a row (a
// names group written as a macro is not the name it was written as).
#define ROW_LEVEL_MACRO 5
#define BAD_ROWS(X, X_AS)                                                     \
  X (SET, 0x02, "Set", (u8_<>), (ROW_LEVEL_MACRO), (), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#elif LUMEX_PROTOCOL_BAD_CASE == 83
// 83: a reply group without parentheses.
#define BAD_ROWS(X, X_AS) X (SET, 0x02, "Set", (u8_<>), (level), u8_<>, ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#elif LUMEX_PROTOCOL_BAD_CASE == 84
// 84: an options group without parentheses.
#define BAD_ROWS(X, X_AS)                                                     \
  X (SET, 0x02, "Set", (u8_<>), (level), (), idempotent)
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#elif LUMEX_PROTOCOL_BAD_CASE == 85
// 85: a timeout over 32 bits.
#define BAD_ROWS(X, X_AS)                                                     \
  X (PING, 0x01, "Ping", (), (), (), (timeout (4294967296)))
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#elif LUMEX_PROTOCOL_BAD_CASE == 86
// 86: a negative stream interval.
#define BAD_ROWS(X, X_AS) X (PING, 0x01, "Ping", (), (), (), (stream (-1)))
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#elif LUMEX_PROTOCOL_BAD_CASE == 87
// 87: a number of retries over 32 bits.
#define BAD_ROWS(X, X_AS)                                                     \
  X (PING, 0x01, "Ping", (), (), (), (retries (4294967296)))
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#elif LUMEX_PROTOCOL_BAD_CASE == 88
// 88: a row of five parts (the reply and the options are missing).
#define BAD_ROWS(X, X_AS) X (SET, 0x02, "Set", (u8_<>), (level))
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#elif LUMEX_PROTOCOL_BAD_CASE == 89
// 89: a row of four parts.
#define BAD_ROWS(X, X_AS) X (SET, 0x02, "Set", (u8_<>))
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#elif LUMEX_PROTOCOL_BAD_CASE == 90
// 90: a row of two parts.
#define BAD_ROWS(X, X_AS) X (SET, 0x02)
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#elif LUMEX_PROTOCOL_BAD_CASE == 91
// 91: a row of one part.
#define BAD_ROWS(X, X_AS) X (SET)
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#elif LUMEX_PROTOCOL_BAD_CASE == 92
// 92: an X_AS row of three parts.
#define BAD_ROWS(X, X_AS) X_AS (SET, "SET-ONE", 0x02)
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#elif LUMEX_PROTOCOL_BAD_CASE == 93
// 93: a row of seven parts holds a names group of macros, with commas in the
// text of the other parts: the guard still finds the names group.
#define ROW_LEVEL_MACRO 5
#define BAD_ROWS(X, X_AS)                                                     \
  X (SET, ',', "Set, (the \"level\"", (u8_<>), (ROW_LEVEL_MACRO), (), ())
LUMEX_PROTOCOL_DEFINE (bad_protocol, codec, header, BAD_ROWS);
#endif
#elif !defined(LUMEX_PROTOCOL_BAD_CASE)
// The valid form of the words of a scenario.
struct scenario_header_t
{
  static constexpr std::size_t key_width = 1;
};
#define SCENARIO_ROWS(X, X_AS)                                                \
  X (READ, 0x01, "Read", (), (), (u8_), ())                                   \
  X (ERASE, 0x02, "Erase", (), (), (u8_), (dangerous))
LUMEX_PROTOCOL_DEFINE (scenario_protocol, codec, scenario_header_t,
                       SCENARIO_ROWS);
LUMEX_PROTOCOL_SCENARIO (good_scenario, scenario_protocol,
                         (send<scenario_protocol::READ_t> ()),
                         (send<scenario_protocol::ERASE_t> (confirm)),
                         (expect<scenario_protocol::READ_t> (100)),
                         (wait_state (1, 100)), (label ("end")));
inline void
use_scenario ()
{
  (void)good_scenario::make ();
}
#endif
} // namespace check_tables

int
main ()
{
  return 0;
}
