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
#include <array>
#include <cstdint>
#include <limits>
#include <mutex>
#include <tuple>
#include <utility>

#include "lumex/core/crc/catalog/LumexCrcCatalog.hpp"
#include "lumex/core/crc/parametric/LumexCrcParametric.hpp"
#include "lumex/core/utility/macros/LumexConstantMacros.hpp"
#include "lumex/core/utility/macros/LumexKeywords.hpp"
#include "lumex/core/utility/sequence/LumexIndexSequence.hpp"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpadded"
#pragma clang diagnostic ignored "-Wunsafe-buffer-usage"
#if __has_warning("-Wunsafe-buffer-usage-in-libc-call")
#pragma clang diagnostic ignored "-Wunsafe-buffer-usage-in-libc-call"
#endif
#pragma clang diagnostic ignored "-Wcovered-switch-default"
#pragma clang diagnostic ignored "-Wswitch-enum"
#if __has_warning("-Wnrvo")
#pragma clang diagnostic ignored "-Wnrvo"
#endif
#pragma clang diagnostic ignored "-Wheader-hygiene"
#pragma clang diagnostic ignored "-Wused-but-marked-unused"
#pragma clang diagnostic ignored "-Wundefined-var-template"
#pragma clang diagnostic ignored "-Wdeprecated-redundant-constexpr-static-def"
#if __has_warning("-Wvariadic-macro-arguments-omitted")
#pragma clang diagnostic ignored "-Wvariadic-macro-arguments-omitted"
#endif
#pragma clang diagnostic ignored "-Wunused-result"
#pragma clang diagnostic ignored "-Wextra-semi-stmt"
#pragma clang diagnostic ignored "-Wexpansion-to-defined"
#pragma clang diagnostic ignored "-Wexit-time-destructors"
#pragma clang diagnostic ignored "-Wundefined-func-template"
#pragma clang diagnostic ignored "-Wfloat-equal"
#pragma clang diagnostic ignored "-Wglobal-constructors"
#endif

#if defined(__clang__)
#endif

namespace lumex
{
namespace core
{
namespace crc
{
namespace catalog
{
using namespace lumex::core::crc::parametric;

namespace
{
using CatalogTuple = all_crc_specs_t;
LUMEX_CONST_NUM std::size_t kCatalogSize
    = std::tuple_size<CatalogTuple>::value;
LUMEX_CONST_NUM std::size_t kFullCatalogSize
    = std::tuple_size<full_crc_specs_t>::value;
static_assert (kFullCatalogSize == kCatalogSize + 1U,
               "CRC-82/DARC is the only entry wider than 64 bits");

LUMEX_CONST_NUM int kTransportFrameCrcBitWidth
    = 8; ///< One checksum byte per transport frame
LUMEX_CONST_NUM int kBitsPerByte = 8;

using ComputeFn = std::uint64_t (*) (std::uint8_t const *, std::size_t);

template <std::size_t I>
std::uint64_t
compute_entry (std::uint8_t const *data, std::size_t size) LUMEX_NOEXCEPT
{
  using Spec = typename std::tuple_element<I, CatalogTuple>::type;
  return static_cast<std::uint64_t> (
      crc_parametric<Spec>::calculate (data, size));
}

// The library is compiled as C++11, which has no std::index_sequence (C++14):
// the index sequence of utility is the own class here.
using utility::sequence::index_sequence;

using CatalogIndexList = utility::sequence::make_index_sequence<kCatalogSize>;

template <std::size_t... I>
std::array<ComputeFn, sizeof...(I)>
make_compute_table (index_sequence<I...> /*unusedIndexSequence*/)
    LUMEX_NOEXCEPT
{
  return std::array<ComputeFn, sizeof...(I)>{ { &compute_entry<I>... } };
}

std::array<ComputeFn, kCatalogSize> const kComputeTable
    = make_compute_table (CatalogIndexList{});

template <std::size_t I>
LUMEX_CONSTEXPR_FUNCTION int
width_entry () LUMEX_NOEXCEPT
{
  using Spec = typename std::tuple_element<I, CatalogTuple>::type;
  return Spec::kWidth;
}

template <std::size_t... I>
LUMEX_CONSTEXPR_FUNCTION std::array<int, sizeof...(I)>
make_width_table (index_sequence<I...> /*unusedIndexSequence*/) LUMEX_NOEXCEPT
{
  return std::array<int, sizeof...(I)>{ { width_entry<I> ()... } };
}

LUMEX_CONST_NUM std::array<int, kCatalogSize> kWidthTable
    = make_width_table (CatalogIndexList{});

std::uint64_t
mask_for_width (int widthBits) LUMEX_NOEXCEPT
{
  if (widthBits <= 0 || widthBits > Detail::kMaxCrcBitWidth)
    return 0;
  if (widthBits == std::numeric_limits<std::uint64_t>::digits)
    return ~std::uint64_t{};
  return (std::uint64_t{ 1ULL } << static_cast<unsigned> (widthBits))
         - std::uint64_t{ 1 };
}

// NOLINTNEXTLINE(altera-struct-pack-align)
struct transport_state_t
{
  TransportCrcMode mode{ TransportCrcMode::Default };
  std::uint32_t catalogIndex{
    0xFFFFFFFFU
  }; // NOLINT(*-magic-numbers) - crc_catalog_legacy_index()
  crc_params_t custom{};
};

std::mutex &
transport_mutex () LUMEX_NOEXCEPT
{
  static std::mutex transport_mutex;
  return transport_mutex;
}

transport_state_t &
transport () LUMEX_NOEXCEPT
{
  static transport_state_t transport_state;
  return transport_state;
}

} // namespace

bool
validate_crc_rev_eng_params (crc_params_t const &params) LUMEX_NOEXCEPT
{
  return params.widthBits >= 1 && params.widthBits <= Detail::kMaxCrcBitWidth;
}

std::uint64_t
compute_crc_with_rev_eng_params (crc_params_t const &params,
                                 std::uint8_t const *data,
                                 std::size_t byteCount) LUMEX_NOEXCEPT
{
  if (!validate_crc_rev_eng_params (params))
    return 0;
  if (data == nullptr || byteCount == 0U)
    return 0;

  int const widthBits = params.widthBits;
  std::uint64_t const mask = mask_for_width (widthBits);
  std::uint64_t const polyMasked = params.poly & mask;
  std::uint64_t const polyReflected
      = Detail::reflect (polyMasked, widthBits) & mask;
  std::uint64_t crcRegister
      = (params.refIn ? Detail::reflect (params.init, widthBits) : params.init)
        & mask;

  for (std::size_t offset = 0; offset < byteCount; ++offset)
    {
      std::uint8_t const messageByte = data
          [offset]; // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
      if (params.refIn)
        {
          for (int bitIndex = 0; bitIndex < kBitsPerByte; ++bitIndex)
            {
              auto const dataBit = static_cast<std::uint8_t> (
                  (static_cast<unsigned> (messageByte) >> bitIndex) & 1U);
              crcRegister ^= static_cast<std::uint64_t> (dataBit);
              if ((crcRegister & 1U) != 0U)
                crcRegister = (crcRegister >> 1) ^ polyReflected;
              else
                crcRegister >>= 1;
              crcRegister &= mask;
            }
        }
      else
        {
          int const msbShiftIndex = widthBits - 1;
          for (int bitIndex = 0; bitIndex < kBitsPerByte; ++bitIndex)
            {
              std::uint8_t const dataBit = static_cast<std::uint8_t> (
                  (static_cast<unsigned> (messageByte)
                   >> (kBitsPerByte - 1 - bitIndex))
                  & 1U);
              std::uint64_t const topBit = (crcRegister >> msbShiftIndex) & 1U;
              crcRegister = (crcRegister << 1) & mask;
              if ((topBit ^ static_cast<std::uint64_t> (dataBit)) != 0U)
                crcRegister ^= polyMasked;
            }
        }
    }
  if (!params.refIn && params.refOut)
    crcRegister = Detail::reflect (crcRegister, widthBits) & mask;
  crcRegister = (crcRegister ^ params.xorOut) & mask;
  return crcRegister;
}

std::uint32_t
get_crc_catalog_entry_count () LUMEX_NOEXCEPT
{
  return static_cast<std::uint32_t> (kCatalogSize);
}

int
get_crc_catalog_bit_width (std::uint32_t catalogIndex) LUMEX_NOEXCEPT
{
  if (catalogIndex == crc_catalog_legacy_index ())
    return kTransportFrameCrcBitWidth;
  if (catalogIndex >= kCatalogSize)
    return -1;
  return kWidthTable.at (catalogIndex);
}

std::uint64_t
compute_crc_catalog (std::uint32_t catalogIndex, std::uint8_t const *data,
                     std::size_t byteCount) LUMEX_NOEXCEPT
{
  if (data == nullptr || byteCount == 0U)
    return 0;
  if (catalogIndex >= kCatalogSize)
    return 0;
  return kComputeTable.at (catalogIndex) (data, byteCount);
}

std::uint32_t
get_full_crc_catalog_entry_count () LUMEX_NOEXCEPT
{
  return static_cast<std::uint32_t> (kFullCatalogSize);
}

int
get_full_crc_catalog_bit_width (std::uint32_t catalogIndex) LUMEX_NOEXCEPT
{
  if (catalogIndex >= kFullCatalogSize)
    return -1;
  if (catalogIndex == kCatalogSize)
    return crc82_darc_spec_t::kWidth;
  return get_crc_catalog_bit_width (catalogIndex);
}

parametric::crc_value_t
compute_full_crc_catalog (std::uint32_t catalogIndex, std::uint8_t const *data,
                          std::size_t byteCount) LUMEX_NOEXCEPT
{
  if (catalogIndex == kCatalogSize)
    return Crc82Darc::calculate (data, byteCount);
  return { 0U, compute_crc_catalog (catalogIndex, data, byteCount) };
}

void
set_transport_crc_default () LUMEX_NOEXCEPT
{
  std::lock_guard<std::mutex> lock (transport_mutex ());
  transport ().mode = TransportCrcMode::Default;
  transport ().catalogIndex = crc_catalog_legacy_index ();
}

bool
set_transport_crc_catalog_index (std::uint32_t catalogIndex) LUMEX_NOEXCEPT
{
  if (catalogIndex == crc_catalog_legacy_index ())
    {
      set_transport_crc_default ();
      return true;
    }
  if (catalogIndex >= kCatalogSize)
    return false;
  if (kWidthTable.at (catalogIndex) != kTransportFrameCrcBitWidth)
    return false;
  std::lock_guard<std::mutex> lock (transport_mutex ());
  transport ().mode = TransportCrcMode::Catalog;
  transport ().catalogIndex = catalogIndex;
  return true;
}

bool
set_transport_crc_rev_eng_params (crc_params_t const &params) LUMEX_NOEXCEPT
{
  if (!validate_crc_rev_eng_params (params))
    return false;
  if (params.widthBits != kTransportFrameCrcBitWidth)
    return false;
  std::lock_guard<std::mutex> lock (transport_mutex ());
  transport ().mode = TransportCrcMode::Custom;
  transport ().custom = params;
  return true;
}

TransportCrcMode
get_transport_crc_mode () LUMEX_NOEXCEPT
{
  std::lock_guard<std::mutex> lock (transport_mutex ());
  return transport ().mode;
}

std::uint32_t
get_transport_crc_catalog_index () LUMEX_NOEXCEPT
{
  std::lock_guard<std::mutex> lock (transport_mutex ());
  if (transport ().mode == TransportCrcMode::Default)
    return crc_catalog_legacy_index ();
  if (transport ().mode == TransportCrcMode::Custom)
    return crc_transport_uses_custom_spec_sentinel ();
  return transport ().catalogIndex;
}

bool
try_get_transport_crc_rev_eng_params (crc_params_t &out) LUMEX_NOEXCEPT
{
  std::lock_guard<std::mutex> lock (transport_mutex ());
  if (transport ().mode != TransportCrcMode::Custom)
    return false;
  out = transport ().custom;
  return true;
}

std::uint8_t
compute_transport_checksum (std::uint8_t const *data,
                            std::size_t byteCount) LUMEX_NOEXCEPT
{
  if (data == nullptr || byteCount == 0U)
    return 0;
  transport_state_t local;
  {
    std::lock_guard<std::mutex> lock (transport_mutex ());
    local = transport ();
  }
  switch (local.mode)
    {
    case TransportCrcMode::Default:
      return Crc8MaximDow::calculate (data, byteCount);
    case TransportCrcMode::Catalog:
      {
        if (local.catalogIndex >= kCatalogSize)
          return Crc8MaximDow::calculate (data, byteCount);
        if (kWidthTable.at (local.catalogIndex) != kTransportFrameCrcBitWidth)
          return Crc8MaximDow::calculate (data, byteCount);
        return static_cast<std::uint8_t> (
            kComputeTable.at (local.catalogIndex) (data, byteCount)
            & static_cast<std::uint64_t> (
                std::numeric_limits<std::uint8_t>::max ()));
      }
    case TransportCrcMode::Custom:
      return static_cast<std::uint8_t> (
          compute_crc_with_rev_eng_params (local.custom, data, byteCount)
          & static_cast<std::uint64_t> (
              std::numeric_limits<std::uint8_t>::max ()));
    default:
      break;
    }
  return Crc8MaximDow::calculate (data, byteCount);
}
} // namespace catalog
} // namespace crc
} // namespace core
} // namespace lumex
