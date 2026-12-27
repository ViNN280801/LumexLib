#include <memory>

#include <gtest/gtest.h>

#include "lumex/core/smart_ptr/detail/LumexSmartPtrAccess.hpp"
#include "lumex/core/smart_ptr/detail/LumexSmartPtrTraits.hpp"

// Keep an address even when optimization would fold a reference to a constant.
TEST (LumexSmartPtrTraitLinkage, CanReadFlagsByAddress)
{
  using lumex::core::smart_ptr::detail::is_final_class;
  using lumex::core::smart_ptr::detail::is_std_esft_only;
  struct shared_t : std::enable_shared_from_this<shared_t>
  {
  };
  struct plain_t final
  {
  };
  bool const *volatile flag = &is_final_class<plain_t>::value;
  EXPECT_TRUE (*flag);
  flag = &is_final_class<shared_t>::value;
  EXPECT_FALSE (*flag);
  flag = &is_std_esft_only<shared_t>::value;
  EXPECT_TRUE (*flag);
  flag = &is_std_esft_only<plain_t>::value;
  EXPECT_FALSE (*flag);
}
