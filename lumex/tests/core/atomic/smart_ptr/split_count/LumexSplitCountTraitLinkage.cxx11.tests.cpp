#include <gtest/gtest.h>

#include "lumex/core/atomic/smart_ptr/LumexAtomicSmartPtrConfig.hpp"

#if LUMEX_ATOMIC_SMART_PTR_HAS_SPLIT_COUNT
#include "lumex/core/atomic/smart_ptr/split_count/LumexSplitCountTraits.hpp"
#include "lumex/core/smart_ptr/shared/LumexSharedPtr.hpp"
#include "lumex/core/smart_ptr/weak/LumexWeakPtr.hpp"

// Keep an address even when optimization would fold a reference to a constant.
TEST (LumexSplitCountTraitLinkage, CanReadFlagsByAddress)
{
  using lumex::core::atomic::smart_ptr::Detail::split_pointer_traits_t;
  using lumex::core::smart_ptr::shared_ptr;
  using lumex::core::smart_ptr::weak_ptr;
  bool const *volatile flag
      = &split_pointer_traits_t<shared_ptr<int>>::mirror_holder;
  EXPECT_TRUE (*flag);
  flag = &split_pointer_traits_t<weak_ptr<int>>::mirror_holder;
  EXPECT_FALSE (*flag);
}
#endif
