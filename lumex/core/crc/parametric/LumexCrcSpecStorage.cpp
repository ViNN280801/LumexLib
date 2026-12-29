/*
 * Copyright (c) 2026 Vladislav Semykin <vladislav.semykin@gmail.com>
 *
 *
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of
 * charge, to any person obtaining a copy
 * of this software and associated
 * documentation files (the "Software"), to deal
 * in the Software without
 * restriction, including without limitation the rights
 * to use, copy,
 * modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the
 * Software, and to permit persons to whom the Software is
 * furnished to do
 * so, subject to the following conditions:
 *
 * The above copyright notice
 * and this permission notice shall be included in
 * all copies or substantial
 * portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT
 * WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO
 * THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND
 * NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE
 * LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF
 * CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH
 * THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#define LUMEX_IMPLEMENTATION
#include "lumex/LumexExport.hpp"

#include "lumex/core/crc/parametric/LumexCrcParametric.hpp"

#if __cplusplus < 201703L
namespace lumex
{
namespace core
{
namespace crc
{
namespace parametric
{
// Before C++17, binding a reference to a spec constant needs a definition
// outside the class. Keep this list in sync with LumexCrcParametric.hpp.
// clang-format off
#define LUMEX_CRC_SPEC_LIST(X) \
  X (crc3_gsm_spec_t) \
  X (crc5_usb_spec_t) \
  X (crc8_maxim_dow_spec_t) \
  X (crc6_cdma2000_a_spec_t) \
  X (crc6_cdma2000_b_spec_t) \
  X (crc8_cdma2000_spec_t) \
  X (crc10_cdma2000_spec_t) \
  X (crc12_cdma2000_spec_t) \
  X (crc16_cdma2000_spec_t) \
  X (crc30_cdma_spec_t) \
  X (crc16_ibm3740_spec_t) \
  X (crc16_kermit_spec_t) \
  X (crc16_modbus_spec_t) \
  X (crc24_open_pgp_spec_t) \
  X (crc32_iso_hdlc_spec_t) \
  X (crc32_iscsi_spec_t) \
  X (crc64_ecma182_spec_t) \
  X (crc3_rohc_spec_t) \
  X (crc4_g704_spec_t) \
  X (crc4_interlaken_spec_t) \
  X (crc5_epc_c1_g2_spec_t) \
  X (crc5_g704_spec_t) \
  X (crc6_darc_spec_t) \
  X (crc6_g704_spec_t) \
  X (crc6_gsm_spec_t) \
  X (crc7_mmc_spec_t) \
  X (crc7_rohc_spec_t) \
  X (crc7_umts_spec_t) \
  X (crc8_autosar_spec_t) \
  X (crc8_bluetooth_spec_t) \
  X (crc8_darc_spec_t) \
  X (crc8_dvb_s2_spec_t) \
  X (crc8_gsm_a_spec_t) \
  X (crc8_gsm_b_spec_t) \
  X (crc8_hitag_spec_t) \
  X (crc8_i4321_spec_t) \
  X (crc8_i_code_spec_t) \
  X (crc8_lte_spec_t) \
  X (crc8_mifare_mad_spec_t) \
  X (crc8_nrsc5_spec_t) \
  X (crc8_opensafety_spec_t) \
  X (crc8_rohc_spec_t) \
  X (crc8_sae_j1850_spec_t) \
  X (crc8_smbus_spec_t) \
  X (crc8_tech3250_spec_t) \
  X (crc8_wcdma_spec_t) \
  X (crc10_atm_spec_t) \
  X (crc10_gsm_spec_t) \
  X (crc11_flexray_spec_t) \
  X (crc11_umts_spec_t) \
  X (crc12_dect_spec_t) \
  X (crc12_gsm_spec_t) \
  X (crc12_umts_spec_t) \
  X (crc13_bbc_spec_t) \
  X (crc14_darc_spec_t) \
  X (crc14_gsm_spec_t) \
  X (crc15_can_spec_t) \
  X (crc15_mpt1327_spec_t) \
  X (crc16_arc_spec_t) \
  X (crc16_cms_spec_t) \
  X (crc16_dds110_spec_t) \
  X (crc16_dect_r_spec_t) \
  X (crc16_dect_x_spec_t) \
  X (crc16_dnp_spec_t) \
  X (crc16_en13757_spec_t) \
  X (crc16_genibus_spec_t) \
  X (crc16_gsm_spec_t) \
  X (crc16_ibm_sdlc_spec_t) \
  X (crc16_iso_iec14443_3_a_spec_t) \
  X (crc16_lj1200_spec_t) \
  X (crc16_m17_spec_t) \
  X (crc16_maxim_dow_spec_t) \
  X (crc16_mcrf4xx_spec_t) \
  X (crc16_nrsc5_spec_t) \
  X (crc16_opensafety_a_spec_t) \
  X (crc16_opensafety_b_spec_t) \
  X (crc16_profibus_spec_t) \
  X (crc16_riello_spec_t) \
  X (crc16_spi_fujitsu_spec_t) \
  X (crc16_t10_dif_spec_t) \
  X (crc16_teledisk_spec_t) \
  X (crc16_tms37157_spec_t) \
  X (crc16_umts_spec_t) \
  X (crc16_usb_spec_t) \
  X (crc16_xmodem_spec_t) \
  X (crc17_can_fd_spec_t) \
  X (crc21_can_fd_spec_t) \
  X (crc24_ble_spec_t) \
  X (crc24_flexray_a_spec_t) \
  X (crc24_flexray_b_spec_t) \
  X (crc24_interlaken_spec_t) \
  X (crc24_lte_a_spec_t) \
  X (crc24_lte_b_spec_t) \
  X (crc24_os9_spec_t) \
  X (crc31_philips_spec_t) \
  X (crc32_aixm_spec_t) \
  X (crc32_autosar_spec_t) \
  X (crc32_base91_d_spec_t) \
  X (crc32_bzip2_spec_t) \
  X (crc32_cd_rom_edc_spec_t) \
  X (crc32_cksum_spec_t) \
  X (crc32_jamcrc_spec_t) \
  X (crc32_mef_spec_t) \
  X (crc32_mpeg2_spec_t) \
  X (crc32_xfer_spec_t) \
  X (crc40_gsm_spec_t) \
  X (crc64_go_iso_spec_t) \
  X (crc64_ms_spec_t) \
  X (crc64_nvme_spec_t) \
  X (crc64_redis_spec_t) \
  X (crc64_we_spec_t) \
  X (crc64_xz_spec_t) \
  X (crc82_darc_spec_t)
// clang-format on

// MinGW needs the definitions exported from the DLL. An ELF archive can
// supply one constant to a C++11 caller while a C++17 caller defines another
// inline. Weak definitions let both callers use the same storage.
#if defined(__MINGW32__)
#define LUMEX_CRC_SPEC_STORAGE_API LUMEX_PUBLIC_API
#elif defined(LUMEX_CRC_STATIC) && defined(__ELF__)                           \
    && (defined(__GNUC__) || defined(__clang__))
#define LUMEX_CRC_SPEC_STORAGE_API __attribute__ ((weak))
#else
#define LUMEX_CRC_SPEC_STORAGE_API
#endif

#define LUMEX_CRC_DEFINE_SPEC_STORAGE(Spec)                                   \
  LUMEX_CRC_SPEC_STORAGE_API decltype (Spec::kWidth) Spec::kWidth;            \
  LUMEX_CRC_SPEC_STORAGE_API decltype (Spec::kPoly) Spec::kPoly;              \
  LUMEX_CRC_SPEC_STORAGE_API decltype (Spec::kInit) Spec::kInit;              \
  LUMEX_CRC_SPEC_STORAGE_API decltype (Spec::kRefIn) Spec::kRefIn;            \
  LUMEX_CRC_SPEC_STORAGE_API decltype (Spec::kRefOut) Spec::kRefOut;          \
  LUMEX_CRC_SPEC_STORAGE_API decltype (Spec::kXorOut) Spec::kXorOut;          \
  LUMEX_CRC_SPEC_STORAGE_API decltype (Spec::kCatalogCheck)                   \
      Spec::kCatalogCheck;

// clang-cl can diagnose the definitions as redundant in C++14. Callers
// that take a constant's address still need its out-of-line storage.
#if defined(__clang__) && defined(_MSC_VER)
#pragma clang diagnostic push
#if __has_warning("-Wdeprecated-redundant-constexpr-static-def")
#pragma clang diagnostic ignored "-Wdeprecated-redundant-constexpr-static-def"
#endif
#endif
LUMEX_CRC_SPEC_LIST (LUMEX_CRC_DEFINE_SPEC_STORAGE)
#if defined(__clang__) && defined(_MSC_VER)
#pragma clang diagnostic pop
#endif

#undef LUMEX_CRC_DEFINE_SPEC_STORAGE
#undef LUMEX_CRC_SPEC_STORAGE_API
#undef LUMEX_CRC_SPEC_LIST
} // namespace parametric
} // namespace crc
} // namespace core
} // namespace lumex
#endif
