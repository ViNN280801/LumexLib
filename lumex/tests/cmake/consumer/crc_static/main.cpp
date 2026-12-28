#include <cstdint>

#include "lumex/core/crc/LumexCrc"

static_assert (__cplusplus >= 201703L, "expected inline CRC constants");

using namespace lumex::core::crc::parametric;

bool crc_storage_matches (std::uint8_t const *gsm, crc_value_t const *darc);

int
main ()
{
  using namespace lumex::core::crc::catalog;
  auto const *gsm = &crc3_gsm_spec_t::kCatalogCheck;
  auto const *darc = &crc82_darc_spec_t::kCatalogCheck;
  if (!crc_storage_matches (gsm, darc))
    return 1;

  std::uint8_t const bytes[] = { '1', '2', '3', '4', '5', '6', '7', '8', '9' };
  if (compute_crc_catalog (0, bytes, sizeof (bytes)) != *gsm)
    return 2;
  if (compute_full_crc_catalog (112, bytes, sizeof (bytes)) != *darc)
    return 3;
  return 0;
}
