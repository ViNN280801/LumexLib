#include <cstdint>
#include <tuple>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/core/crc/LumexCrc"
#include "lumex/core/span/LumexSpan"

namespace
{
using namespace lumex::core::crc::catalog;
using namespace lumex::core::crc::parametric;
using lumex::core::span::view::span;

constexpr std::uint32_t darc_index = 112U;

static_assert (std::tuple_size<all_crc_specs_t>::value == 112U
                   && std::tuple_size<all_crc_algorithms_t>::value == 112U,
               "the original tuples retain the 112 single-word entries");
static_assert (std::tuple_size<full_crc_specs_t>::value == 113U
                   && std::tuple_size<full_crc_algorithms_t>::value == 113U,
               "the full catalogue adds one entry");
static_assert (std::is_same<std::tuple_element<0, full_crc_specs_t>::type,
                            crc3_gsm_spec_t>::value,
               "CRC-3/GSM stays first");
static_assert (
    std::is_same<std::tuple_element<111, full_crc_algorithms_t>::type,
                 Crc64Xz>::value,
    "CRC-64/XZ retains its index");
static_assert (
    std::is_same<std::tuple_element<darc_index, full_crc_specs_t>::type,
                 crc82_darc_spec_t>::value,
    "the new specification follows CRC-64/XZ");
static_assert (
    std::is_same<std::tuple_element<darc_index, full_crc_algorithms_t>::type,
                 Crc82Darc>::value,
    "CRC-82/DARC follows CRC-64/XZ");

TEST (CrcFullCatalogTest, EveryOriginalIndexKeepsItsWidthAndValue)
{
  ASSERT_EQ (get_crc_catalog_entry_count (), 112U);
  ASSERT_EQ (get_full_crc_catalog_entry_count (), 113U);
  for (std::uint32_t i = 0; i < darc_index; ++i)
    {
      SCOPED_TRACE (i);
      EXPECT_EQ (get_full_crc_catalog_bit_width (i),
                 get_crc_catalog_bit_width (i));
      auto const result = compute_full_crc_catalog (i, "123456789");
      EXPECT_EQ (result.high, 0U);
      EXPECT_EQ (result.low, compute_crc_catalog (i, "123456789"));
    }
  EXPECT_EQ (compute_full_crc_catalog (0U, "123456789").low, 0x4U);
  EXPECT_EQ (compute_full_crc_catalog (111U, "123456789").low,
             0x995DC9BBDF1939FAULL);
}

TEST (CrcFullCatalogTest, DarcFollowsTheSingleWordEntries)
{
  EXPECT_EQ (get_full_crc_catalog_bit_width (darc_index), 82);
  EXPECT_EQ (compute_full_crc_catalog (darc_index, "123456789"),
             crc82_darc_spec_t::kCatalogCheck);

  EXPECT_EQ (get_crc_catalog_bit_width (darc_index), -1);
  EXPECT_EQ (compute_crc_catalog (darc_index, "123456789"), 0U);
  crc_params_t params{};
  params.widthBits = 82;
  EXPECT_FALSE (validate_crc_rev_eng_params (params));
  EXPECT_FALSE (set_transport_crc_catalog_index (darc_index));
}

TEST (CrcFullCatalogTest, InputOverloadsPreserveEmbeddedZerosAndBothWords)
{
  std::vector<std::uint8_t> const bytes{ 0, 1, 0x80, 0xFF, 0, 0xFE };
  text_view_t const text ("\x00\x01\x80\xFF\x00\xFE", 6U);
  span<std::uint8_t const> const view (bytes);
  crc_value_t const expected{ 0x0B24DU, 0xF32E311B47D36C89ULL };

  EXPECT_EQ (
      compute_full_crc_catalog (darc_index, bytes.data (), bytes.size ()),
      expected);
  EXPECT_EQ (compute_full_crc_catalog (darc_index, bytes), expected);
  EXPECT_EQ (compute_full_crc_catalog (darc_index, text), expected);
  EXPECT_EQ (compute_full_crc_catalog (darc_index, view), expected);
  EXPECT_EQ (compute_full_crc_catalog (darc_index, view.subspan (1, 3)),
             Crc82Darc::calculate (bytes.data () + 1, 3));
}

TEST (CrcFullCatalogTest, EmptyAndNullInputsReturnZero)
{
  std::uint8_t const byte = 0xFFU;
  EXPECT_EQ (compute_full_crc_catalog (darc_index, nullptr, 1U),
             crc_value_t{});
  EXPECT_EQ (compute_full_crc_catalog (darc_index, &byte, 0U), crc_value_t{});
  EXPECT_EQ (
      compute_full_crc_catalog (darc_index, std::vector<std::uint8_t>{}),
      crc_value_t{});
  EXPECT_EQ (compute_full_crc_catalog (darc_index, text_view_t{}),
             crc_value_t{});
  EXPECT_EQ (compute_full_crc_catalog (darc_index, span<std::uint8_t const>{}),
             crc_value_t{});
}

TEST (CrcFullCatalogTest, RejectsInvalidIndicesAndTransportSentinels)
{
  std::uint32_t const invalid[]
      = { 113U, 114U, crc_catalog_legacy_index (),
          crc_transport_uses_custom_spec_sentinel () };
  for (auto i : invalid)
    {
      SCOPED_TRACE (i);
      EXPECT_EQ (get_full_crc_catalog_bit_width (i), -1);
      EXPECT_EQ (compute_full_crc_catalog (i, "123456789"), crc_value_t{});
    }
  EXPECT_EQ (get_crc_catalog_bit_width (crc_catalog_legacy_index ()), 8);
}
} // namespace
