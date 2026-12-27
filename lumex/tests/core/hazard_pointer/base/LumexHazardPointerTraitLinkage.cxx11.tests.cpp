#include <gtest/gtest.h>

#include "lumex/core/hazard_pointer/base/LumexHazardPointerObjBase.hpp"

// Keep an address even when optimization would fold a reference to a constant.
TEST (LumexHazardPointerTraitLinkage, CanReadFlagsByAddress)
{
  using lumex::core::hazard_pointer::detail::is_final_class;
  struct final_t final
  {
  };
  struct extensible_t
  {
  };
  bool const *volatile flag = &is_final_class<final_t>::value;
  EXPECT_TRUE (*flag);
  flag = &is_final_class<extensible_t>::value;
  EXPECT_FALSE (*flag);
}
