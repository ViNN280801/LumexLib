#include <gtest/gtest.h>

#include "lumex/core/utility/macros/LumexKeywords.hpp"

namespace
{
LUMEX_CONSTEXPR_CXX14 int
sum_through (int n)
{
  int total = 0;
  for (int i = 1; i <= n; ++i)
    total += i;
  return total;
}
} // namespace

TEST (LumexKeywordsConstexprTest,
      GivenALoop_WhenEvaluatedAtCompileTime_ThenItSumsTheTerms)
{
  static_assert (sum_through (4) == 10, "a loop is constexpr from C++14");
  EXPECT_EQ (0, sum_through (0));
}
