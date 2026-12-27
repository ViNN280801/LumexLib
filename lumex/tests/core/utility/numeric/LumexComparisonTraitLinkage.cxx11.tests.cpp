#include <gtest/gtest.h>

#include "lumex/core/utility/numeric/LumexSafeNumericComparator.hpp"

// Keep an address even when optimization would fold a reference to a constant.
TEST (LumexComparisonTraitLinkage, CanReadFlagsByAddress)
{
  using lumex::core::utility::numeric::comparison_traits;
  using mixed_t = comparison_traits<int, double>;
  bool const *volatile flag = &mixed_t::mixed_types;
  EXPECT_TRUE (*flag);
  flag = &mixed_t::same_type;
  EXPECT_FALSE (*flag);
  flag = &comparison_traits<int, long>::both_integral;
  EXPECT_TRUE (*flag);
  flag = &comparison_traits<float, double>::both_floating;
  EXPECT_TRUE (*flag);
}
