// Check the spelling even when a defaulted member is implicitly constexpr.
// Draft modes use the latest completed standard reported by the compiler.
#include <gtest/gtest.h>

#include "lumex/core/utility/macros/LumexKeywords.hpp"
#include "lumex/core/utility/macros/LumexMacros.hpp"

TEST (LumexKeywordsConstexprTest,
      GivenTheLanguageVersion_WhenExpanded_ThenEachSpecifierMatches)
{
  char const *const from14 = __cplusplus >= 201402L ? "constexpr" : "";
  char const *const from20 = __cplusplus >= 202002L ? "constexpr" : "";
  char const *const from23 = __cplusplus >= 202302L ? "constexpr" : "";

  EXPECT_STREQ ("constexpr", LUMEX_STRINGIZE (LUMEX_CONSTEXPR));
  EXPECT_STREQ ("constexpr", LUMEX_STRINGIZE (LUMEX_CONSTEXPR_FUNCTION));
  EXPECT_STREQ ("constexpr", LUMEX_STRINGIZE (LUMEX_CONSTEXPR_CTOR));
  EXPECT_STREQ (from14, LUMEX_STRINGIZE (LUMEX_CONSTEXPR_CXX14));
  EXPECT_STREQ (__cplusplus >= 201703L ? "if constexpr" : "if",
                LUMEX_STRINGIZE (LUMEX_CONSTEXPR_IF));
  EXPECT_STREQ (from20, LUMEX_STRINGIZE (LUMEX_CONSTEXPR_VIRTUAL_FUNCTION));
  EXPECT_STREQ (from20, LUMEX_STRINGIZE (LUMEX_CONSTEXPR_DTOR));
  EXPECT_STREQ (from23, LUMEX_STRINGIZE (LUMEX_CONSTEXPR_DEFAULTED_CTOR));
  EXPECT_STREQ (from23, LUMEX_STRINGIZE (LUMEX_CONSTEXPR_DEFAULTED_DTOR));
  EXPECT_STREQ (from23, LUMEX_STRINGIZE (LUMEX_CONSTEXPR_VIRTUAL_DTOR));
  EXPECT_STREQ (from23,
                LUMEX_STRINGIZE (LUMEX_CONSTEXPR_DEFAULTED_VIRTUAL_DTOR));
}
