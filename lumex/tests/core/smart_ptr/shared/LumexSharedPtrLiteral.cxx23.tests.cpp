#include <memory>
#include <utility>

#include <gtest/gtest.h>

#include "lumex/core/smart_ptr/LumexSmartPtr"
#include "lumex/core/utility/compiler/LumexCheckFeatures.hpp"

TEST (LumexSharedPtrLiteralTest, EmptyUniquePointerDoesNotAllocate)
{
#if LUMEX_FEATURE_STD_CONSTEXPR_MEMORY >= 202202L
  using owner = lumex::core::smart_ptr::shared_ptr<int>;
  static_assert (
      []
        {
          std::unique_ptr<int> source;
          owner target (std::move (source));
          std::default_delete<int> deleter;
          std::unique_ptr<int, std::default_delete<int> &> other (nullptr,
                                                                  deleter);
          target = std::move (other);
          return !target && target.use_count () == 0;
        }(),
      "adoption of empty unique owners");
  owner target (std::unique_ptr<int>{});
  EXPECT_FALSE (target);
#else
  GTEST_SKIP () << "constexpr unique_ptr unavailable";
#endif
}
