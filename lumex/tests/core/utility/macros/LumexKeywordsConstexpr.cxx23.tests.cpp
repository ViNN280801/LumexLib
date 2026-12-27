#include <gtest/gtest.h>

#include "lumex/core/utility/macros/LumexKeywords.hpp"

namespace
{
struct base_t
{
  LUMEX_CONSTEXPR_DEFAULTED_CTOR base_t () = default;
  virtual LUMEX_CONSTEXPR_DEFAULTED_VIRTUAL_DTOR ~base_t () = default;
};

struct counter_t final : base_t
{
  LUMEX_CONSTEXPR_CTOR explicit counter_t (int &count) : count_ (count) {}
  LUMEX_CONSTEXPR_VIRTUAL_DTOR ~counter_t () override { ++count_; }

  int &count_;
};
} // namespace

TEST (LumexKeywordsConstexprTest,
      GivenAVirtualDestructor_WhenTheScopeEnds_ThenItRunsAtCompileTime)
{
#if __cplusplus >= 202302L
  constexpr int destroyed = []
    {
      int count = 0;
      {
        counter_t counter (count);
      }
      return count;
    }();
  static_assert (destroyed == 1, "constexpr virtual destructor");
  EXPECT_EQ (1, destroyed);
#else
  GTEST_SKIP () << "the compiler reports a draft C++23 language version";
#endif
}
