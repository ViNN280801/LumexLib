// Consumer of cmake.consumer_standard_mismatch_*: compiled at
// CONSUMER_STD against Lumex libraries compiled at LIB_STD. Each call uses the
// overload of the consumer's own standard: the string view (std::string_view
// from C++17, the lumex_string_view of lumex::string_view below), std::span
// from C++20, and the pointer and size functions. Returns the number of
// failed checks.
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#if __cplusplus >= 201703L
#include <string_view>
#endif
#if __cplusplus >= 202002L
#include <span>
#endif

#include "lumex/core/base64/LumexBase64"
#include "lumex/core/crc/LumexCrc"
#include "lumex/core/exceptions/LumexException"
#include "lumex/xml/LumexXml"

namespace
{
int
check (bool ok, char const *what)
{
  if (!ok)
    std::fprintf (stderr, "standard_mismatch: %s failed\n", what);
  return ok ? 0 : 1;
}

int
check_base64 ()
{
  using lumex::core::base64::codec::Types::byte_type;
  using lumex::core::base64::codec::Types::string_type_t;
  using lumex::core::base64::decode::decoder;
  using lumex::core::base64::encode::encoder;
  using lumex::core::base64::validate::validator;

  int failures = 0;
  std::string const encoded = "SGVsbG8=";
  std::vector<byte_type> bytes;
  failures += check (decoder::decode (encoded, bytes),
                     "Decoder::decode (text, out)");
  failures += check (std::string (bytes.begin (), bytes.end ()) == "Hello",
                     "decoded bytes");
  failures += check (decoder::decode (encoded).size () == 5u,
                     "Decoder::decode (text)");
  failures += check (validator::is_valid_base64 (encoded),
                     "Validator::is_valid_base64 (text)");
  failures += check (!validator::is_valid_base64 (nullptr, 0),
                     "Validator::is_valid_base64 (nullptr, 0)");
  failures += check (encoder::encode ("Hello", 5) == encoded,
                     "Encoder::encode (pointer, size)");
  failures += check (encoder::encode (bytes) == encoded,
                     "Encoder::encode (vector)");
  // The string overloads exist in every standard: a literal, a std::string
  // and the view of the consumer's standard.
  failures += check (encoder::encode ("Hello") == encoded,
                     "Encoder::encode (literal)");
  failures += check (encoder::encode (std::string ("Hello")) == encoded,
                     "Encoder::encode (std::string)");
  failures += check (encoder::encode (string_type_t ("Hello!", 5)) == encoded,
                     "Encoder::encode (string view)");
  failures += check (decoder::decode ("SGVsbG8=").size () == 5u,
                     "Decoder::decode (literal)");
  failures
      += check (decoder::decode (string_type_t ("SGVsbG8=!", 8)).size () == 5u,
                "Decoder::decode (string view)");
  failures += check (validator::is_valid_base64 ("SGVsbG8="),
                     "Validator::is_valid_base64 (literal)");
  failures
      += check (validator::is_valid_base64 (string_type_t ("SGVsbG8=!", 8)),
                "Validator::is_valid_base64 (string view)");
#if __cplusplus >= 202002L
  failures += check (encoder::encode (std::span<byte_type const> (bytes))
                         == encoded,
                     "Encoder::encode (span)");
#endif
  return failures;
}

int
check_crc ()
{
  using namespace lumex::core::crc::catalog;
  using namespace lumex::core::crc::parametric;

  int failures = 0;
  // The RevEng check message "123456789" through the pointer and size form
  // and through the text overloads of the consumer's standard.
  std::uint8_t const bytes[9]
      = { '1', '2', '3', '4', '5', '6', '7', '8', '9' };
  std::uint64_t const expected = compute_crc_catalog (0, bytes, 9);
  failures += check (expected != 0, "compute_crc_catalog (pointer, size)");
  // Keep the addresses observable even when the check values can be folded.
  auto const *volatile gsm = &crc3_gsm_spec_t::kCatalogCheck;
  auto const *volatile darc = &crc82_darc_spec_t::kCatalogCheck;
  failures += check (expected == *gsm, "CRC-3/GSM check value");
  failures += check (compute_full_crc_catalog (112, bytes, 9) == *darc,
                     "CRC-82/DARC check value");
  failures += check (compute_crc_catalog (0, "123456789") == expected,
                     "compute_crc_catalog (literal)");
  failures
      += check (compute_crc_catalog (0, std::string ("123456789")) == expected,
                "compute_crc_catalog (std::string)");
  failures += check (compute_crc_catalog (0, text_view_t ("123456789!", 9))
                         == expected,
                     "compute_crc_catalog (text view)");
  crc_params_t params = {};
  params.widthBits = 8;
  params.poly = 0x31U;
  params.init = 0U;
  params.refIn = true;
  params.refOut = true;
  params.xorOut = 0U;
  failures += check (compute_crc_with_rev_eng_params (params, "123456789")
                         == compute_crc_with_rev_eng_params (params, bytes, 9),
                     "compute_crc_with_rev_eng_params (literal)");
  std::vector<std::uint8_t> frame (bytes, bytes + 9);
  append_crc_least_significant_byte_first (params, frame);
  failures += check (frame.size () == 10u,
                     "append_crc_least_significant_byte_first");
  return failures;
}

int
check_xml ()
{
  using lumex::xml::attribute::XmlAttribute;
  using lumex::xml::document::XmlDocument;
  using lumex::xml::node::XmlNode;
  using lumex::xml::types::Types::string_view_t;

  int failures = 0;
  XmlDocument doc;
  XmlNode root = doc.append_child ("root");
  // "item" and "key" are ranges of one buffer without a NUL between them.
  char const names[] = "itemkey";
  XmlNode item = root.append_child (names, 4);
  XmlAttribute key = item.append_attribute (names + 4, 3);
  failures += check (key.set_value ("v"), "XmlAttribute::set_value");
  failures += check (root.child (names, 4) == item,
                     "XmlNode::child (pointer, size)");
  failures += check (!item.attribute (names + 4, 3).empty (),
                     "XmlNode::attribute (pointer, size)");
  // The view overloads exist in every standard: a std::string and the view
  // of the consumer's standard.
  failures += check (root.child (string_view_t (names, 4)) == item,
                     "XmlNode::child (string view)");
  failures += check (root.child (std::string ("item")) == item,
                     "XmlNode::child (std::string)");
  failures += check (!item.attribute (string_view_t (names + 4, 3)).empty (),
                     "XmlNode::attribute (string view)");
  failures += check (key.set_value (string_view_t ("value;", 5)),
                     "XmlAttribute::set_value (string view)");
  failures += check (std::string (key.value ()) == "value", "attribute value");
  failures += check (root.remove_child (string_view_t (names, 4)),
                     "XmlNode::remove_child (string view)");
  failures += check (root.child ("item").empty (), "child removed");
  return failures;
}

int
check_exceptions ()
{
  using lumex::core::exceptions::exception::lumex_base_exception;

  // The view of the consumer's standard is the type of the constructor in
  // every standard.
#if __cplusplus >= 201703L
  using message_view_t = std::string_view;
#else
  using message_view_t = lumex::core::string_view::view::lumex_string_view;
#endif

  int failures = 0;
  lumex_base_exception const ex (message_view_t ("boom!", 4));
  failures += check (std::string (ex.what ()) == "boom",
                     "LumexBaseException (string view)");
  lumex_base_exception const from_text (std::string ("boom"));
  failures += check (std::string (from_text.what ()) == "boom",
                     "LumexBaseException (std::string)");
  return failures;
}
} // namespace

int
main ()
{
  int const failures
      = check_base64 () + check_crc () + check_xml () + check_exceptions ();
  std::printf ("standard_mismatch: C++%ld consumer, %d failed checks\n",
               static_cast<long> (__cplusplus), failures);
  return failures == 0 ? 0 : 1;
}
