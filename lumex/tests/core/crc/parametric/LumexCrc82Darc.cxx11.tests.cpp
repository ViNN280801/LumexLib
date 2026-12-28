#include <bitset>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/core/crc/LumexCrc"
#include "lumex/core/span/LumexSpan"

namespace
{
using namespace lumex::core::crc::parametric;
using lumex::core::span::view::span;

static_assert (
    std::is_same<Crc82Darc, crc_parametric<crc82_darc_spec_t>>::value,
    "the named engine uses the catalogue specification");
static_assert (std::is_trivially_copyable<crc_value_t>::value,
               "a CRC is a pair of words");
static_assert (!std::is_convertible<crc_value_t, std::uint64_t>::value,
               "a CRC must not lose its upper bits");

// Use the generator exponents in ETSI EN 300 751 V1.2.1, clause 11.1.
// Divide most significant bit first, then reverse the remainder for RefOut.
crc_value_t
reference_darc (std::vector<std::uint8_t> const &bytes)
{
  std::size_t const exponents[]
      = { 77U, 76U, 71U, 67U, 66U, 56U, 52U, 48U, 40U,
          36U, 34U, 24U, 22U, 18U, 10U, 4U,  0U };
  std::bitset<82> generator;
  for (auto exponent : exponents)
    generator.set (exponent);

  std::bitset<82> remainder;
  for (auto byte : bytes)
    for (unsigned bit = 0; bit < 8U; ++bit)
      {
        bool const input = ((static_cast<unsigned> (byte) >> bit) & 1U) != 0U;
        bool const reduce = remainder.test (81U) != input;
        remainder <<= 1U;
        if (reduce)
          remainder ^= generator;
      }

  crc_value_t result{};
  for (std::size_t i = 0; i < 64U; ++i)
    result.low = (result.low << 1U) | remainder.test (18U + i);
  for (std::size_t i = 0; i < 18U; ++i)
    result.high = (result.high << 1U) | remainder.test (i);
  return result;
}

TEST (Crc82DarcTest, RevEngParametersAndCheck)
{
  using Spec = crc82_darc_spec_t;
  crc_value_t const polynomial{ 0x0308CU, 0x0111011401440411ULL };
  crc_value_t const check{ 0x09EA8U, 0x3F625023801FD612ULL };
  std::uint8_t const digits[]
      = { '1', '2', '3', '4', '5', '6', '7', '8', '9' };

  EXPECT_EQ (Spec::kWidth, 82);
  EXPECT_EQ (Spec::kPoly, polynomial);
  EXPECT_EQ (Spec::kInit, crc_value_t{});
  EXPECT_EQ (Spec::kRefIn, true);
  EXPECT_EQ (Spec::kRefOut, true);
  EXPECT_EQ (Spec::kXorOut, crc_value_t{});
  EXPECT_EQ (Spec::kCatalogCheck, check);
  EXPECT_EQ (Crc82Darc::calculate (digits, sizeof (digits)), check);
  EXPECT_EQ (Crc82Darc::calculate (span<std::uint8_t const> (digits)), check);
}

TEST (Crc82DarcTest, EtsiCodewordHasZeroResidue)
{
  // The example in clause 11.1 in RevEng byte order. The 190 message bits
  // and 82 parity bits share a byte at their boundary.
  std::vector<std::uint8_t> block{ 0x02, 0x00, 0x01, 0x02, 0x37, 0x20, 0x50,
                                   0x52, 0x4F, 0x4A, 0x45, 0x43, 0x54, 0x20,
                                   0x4D, 0x41, 0x49, 0x4E, 0x4D, 0x45, 0x4E,
                                   0x55, 0x3B, 0x48, 0x42, 0x40, 0x65, 0x00,
                                   0x10, 0x49, 0xB5, 0xFB, 0x9A, 0xDE };

  EXPECT_EQ (Crc82Darc::calculate (block), crc_value_t{});
  block.back () ^= 0x80U;
  crc_value_t const reflected{ 0x22080U, 0x8A00A2022200C430ULL };
  EXPECT_EQ (Crc82Darc::calculate (block), reflected);
}

TEST (Crc82DarcTest, EveryByteAndIncreasingLengthsMatchDivision)
{
  std::vector<std::uint8_t> bytes;
  for (unsigned value = 0; value < 256U; ++value)
    {
      auto const byte = static_cast<std::uint8_t> (value);
      SCOPED_TRACE (value);
      EXPECT_EQ (Crc82Darc::calculate (&byte, 1U), reference_darc ({ byte }));
      bytes.push_back (byte);
      EXPECT_EQ (Crc82Darc::calculate (bytes), reference_darc (bytes));
    }
}

TEST (Crc82DarcTest, NullAndEmptyInputsClearBothWords)
{
  std::uint8_t const byte = 0xFFU;
  EXPECT_EQ (Crc82Darc::calculate (nullptr, 1U), crc_value_t{});
  EXPECT_EQ (Crc82Darc::calculate (&byte, 0U), crc_value_t{});
  EXPECT_EQ (Crc82Darc::calculate (std::vector<std::uint8_t>{}),
             crc_value_t{});
  EXPECT_EQ (Crc82Darc::calculate (span<std::uint8_t const>{}), crc_value_t{});
}

TEST (Crc82DarcTest, ComparisonsIncludeEachWord)
{
  crc_value_t const value{ 1U, 2U };
  crc_value_t const other_high{ 0U, 2U };
  crc_value_t const other_low{ 1U, 0U };
  EXPECT_NE (value, other_high);
  EXPECT_NE (value, other_low);
  crc_value_t const copy = value;
  EXPECT_FALSE (value != copy);
}
} // namespace
