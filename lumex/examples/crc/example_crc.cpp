#include <cstdint>
#include <iomanip>
#include <iostream>
#include <vector>

#include "lumex/core/crc/LumexCrc"
#include "lumex/core/span/LumexSpan"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpadded"
#pragma clang diagnostic ignored "-Wunsafe-buffer-usage"
#pragma clang diagnostic ignored "-Wunsafe-buffer-usage-in-libc-call"
#pragma clang diagnostic ignored "-Wcovered-switch-default"
#pragma clang diagnostic ignored "-Wswitch-enum"
#pragma clang diagnostic ignored "-Wnrvo"
#pragma clang diagnostic ignored "-Wheader-hygiene"
#pragma clang diagnostic ignored "-Wused-but-marked-unused"
#pragma clang diagnostic ignored "-Wundefined-var-template"
#pragma clang diagnostic ignored "-Wdeprecated-redundant-constexpr-static-def"
#pragma clang diagnostic ignored "-Wvariadic-macro-arguments-omitted"
#pragma clang diagnostic ignored "-Wunused-result"
#pragma clang diagnostic ignored "-Wextra-semi-stmt"
#pragma clang diagnostic ignored "-Wexpansion-to-defined"
#pragma clang diagnostic ignored "-Wexit-time-destructors"
#pragma clang diagnostic ignored "-Wundefined-func-template"
#pragma clang diagnostic ignored "-Wfloat-equal"
#pragma clang diagnostic ignored "-Wglobal-constructors"
#endif

using namespace lumex::core::crc::catalog;
using namespace lumex::core::crc::parametric;
using lumex::core::span::view::span;

int
main ()
{
  std::cout << "=== CRC catalog and parametric engines ===\n\n";

  std::uint8_t const check_ascii[]
      = { 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39 };
  std::vector<std::uint8_t> const payload (check_ascii,
                                           check_ascii + sizeof (check_ascii));

  std::cout << "--- 1. Catalogue size and first few bit widths ---\n";
  std::uint32_t const count = get_crc_catalog_entry_count ();
  std::cout << "catalog_entries=" << count << '\n';
  std::uint32_t const preview = count < 8U ? count : 8U;
  for (std::uint32_t i = 0; i < preview; ++i)
    {
      std::cout << "  [" << i << "] width=" << get_crc_catalog_bit_width (i)
                << " crc=" << compute_crc_catalog (i, payload) << '\n';
    }

  std::cout << "\n--- 2. CRC-32/ISO-HDLC (Ethernet / ZIP / PNG) ---\n";
  std::uint32_t const crc32
      = Crc32IsoHdlc::calculate (check_ascii, sizeof (check_ascii));
  std::uint32_t const crc32_vec = Crc32IsoHdlc::calculate (payload);
  std::cout << "crc32=0x" << std::hex << crc32
            << " vector_match=" << (crc32 == crc32_vec ? "yes" : "no")
            << std::dec << '\n';

  std::cout << "\n--- 3. CRC-8/MAXIM-DOW (1-Wire) ---\n";
  std::uint8_t const crc8
      = Crc8MaximDow::calculate (check_ascii, sizeof (check_ascii));
  std::cout << "crc8=0x" << std::hex << static_cast<unsigned> (crc8)
            << std::dec << '\n';

  std::cout << "\n--- 4. Empty buffer is a defined check value ---\n";
  std::vector<std::uint8_t> const empty;
  std::cout << "crc32(empty)=0x" << std::hex << Crc32IsoHdlc::calculate (empty)
            << std::dec << '\n';

  std::cout << "\n--- 5. Out-of-range catalogue index ---\n";
  std::uint64_t const bogus
      = compute_crc_catalog (count + 100U, check_ascii, sizeof (check_ascii));
  std::cout << "crc[count+100]=" << bogus << '\n';

  std::cout << "\n--- 6. A span views the bytes without a copy ---\n";
  span<std::uint8_t const> const view (check_ascii);
  std::cout << "crc32(first 4 bytes)=0x" << std::hex
            << Crc32IsoHdlc::calculate (view.first (4)) << std::dec
            << " catalog[0](last 5 bytes)="
            << compute_crc_catalog (0, view.last (5)) << '\n';

  std::cout << "\n--- 7. A text is hashed as its bytes ---\n";
  // A literal, a char const * and a std::string convert to the text type of
  // the string overload: the lumex_string_view of lumex::string_view in every
  // standard (a std::string_view converts to it from C++17).
  std::cout << "catalog[0](\"123456789\")="
            << compute_crc_catalog (0, "123456789") << " same_as_bytes="
            << (compute_crc_catalog (0, "123456789")
                        == compute_crc_catalog (0, payload)
                    ? "yes"
                    : "no")
            << '\n';

  std::cout << "\n--- 8. CRC-82/DARC block parity ---\n";
  crc_value_t const darc = Crc82Darc::calculate (payload);
  std::cout << "crc82=0x" << std::hex << std::setfill ('0') << std::setw (5)
            << darc.high << std::setw (16) << darc.low << std::dec
            << std::setfill (' ') << '\n';
  std::uint32_t const darc_index = 112U;
  if (darc_index >= get_full_crc_catalog_entry_count ()
      || get_full_crc_catalog_bit_width (darc_index) != 82
      || compute_full_crc_catalog (darc_index, payload) != darc
      || darc != crc82_darc_spec_t::kCatalogCheck)
    return 1;

  std::cout << "\n=== CRC example finished ===\n";
  return 0;
}
