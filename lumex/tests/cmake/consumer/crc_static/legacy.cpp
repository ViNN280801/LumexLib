#include <cstdint>

#include "lumex/core/crc/LumexCrc"

static_assert (__cplusplus < 201703L, "expected a pre-C++17 caller");

using namespace lumex::core::crc::parametric;

bool
crc_storage_matches (std::uint8_t const *gsm, crc_value_t const *darc)
{
  // Only this caller takes the polynomial's address. It pulls the storage
  // object out of the archive even when both check values are inline.
  auto const *volatile poly = &crc16_modbus_spec_t::kPoly;
  return *poly == 0x8005U && gsm == &crc3_gsm_spec_t::kCatalogCheck
         && darc == &crc82_darc_spec_t::kCatalogCheck;
}
