#include <gtest/gtest.h>

#include "lumex/core/reflection/field_reflection/LumexAggregateFields.hpp"

#if defined(LUMEX_WITH_FIELD_REFLECTION)
// Keep an address even when optimization would fold a reference to a constant.
TEST (LumexAggregateTraitLinkage, CanReadFlagsByAddress)
{
  using lumex::core::reflection::field_reflection::detail::can_construct_n;
  using lumex::core::reflection::field_reflection::detail::count_fields_impl;
  struct pair_t
  {
    int x;
    int y;
  };
  bool const *volatile flag = &can_construct_n<pair_t, 2>::value;
  EXPECT_TRUE (*flag);
  flag = &can_construct_n<pair_t, 3>::value;
  EXPECT_FALSE (*flag);
  flag = &count_fields_impl<pair_t, 0, 4>::ok;
  EXPECT_TRUE (*flag);
}
#endif
