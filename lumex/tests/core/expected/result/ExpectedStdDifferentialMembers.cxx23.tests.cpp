// Special members of expected compared with the C++23 standard library.

#include <type_traits>

#include <gtest/gtest.h>

#include "lumex/tests/core/expected/ExpectedMembersSupport.hpp"
#include "lumex/tests/core/expected/result/ExpectedStdDifferentialSupport.hpp"

#if defined(__cpp_lib_expected)

namespace
{
using namespace expected_differential;
using namespace expected_members;

template <typename World, typename T, typename E> struct special_member_traits
{
  static answers_t
  answers ()
  {
    using X = typename World::template ex<T, E>;
    answers_t result;
#define LUMEX_DIFF_TRAIT(trait) note (result, #trait, std::trait<X>::value)
    LUMEX_DIFF_TRAIT (is_copy_constructible);
    LUMEX_DIFF_TRAIT (is_trivially_copy_constructible);
    LUMEX_DIFF_TRAIT (is_nothrow_copy_constructible);
    LUMEX_DIFF_TRAIT (is_move_constructible);
    LUMEX_DIFF_TRAIT (is_trivially_move_constructible);
    LUMEX_DIFF_TRAIT (is_nothrow_move_constructible);
    LUMEX_DIFF_TRAIT (is_copy_assignable);
    LUMEX_DIFF_TRAIT (is_trivially_copy_assignable);
    LUMEX_DIFF_TRAIT (is_nothrow_copy_assignable);
    LUMEX_DIFF_TRAIT (is_move_assignable);
    LUMEX_DIFF_TRAIT (is_trivially_move_assignable);
    LUMEX_DIFF_TRAIT (is_nothrow_move_assignable);
    LUMEX_DIFF_TRAIT (is_destructible);
    LUMEX_DIFF_TRAIT (is_trivially_destructible);
    LUMEX_DIFF_TRAIT (is_nothrow_destructible);
    LUMEX_DIFF_TRAIT (is_trivially_copyable);
    LUMEX_DIFF_TRAIT (is_swappable);
    LUMEX_DIFF_TRAIT (is_nothrow_swappable);
#undef LUMEX_DIFF_TRAIT
    note (result, "is_default_constructible",
          std::is_default_constructible_v<X>);
    note (result, "default constructor nothrow",
          std::is_nothrow_default_constructible_v<X>);
    note (result, "member swap", has_member_swap<X>::value);
    note (result, "member swap noexcept", member_swap_nothrow<X>::value);
    return result;
  }
};
} // namespace

TEST (ExpectedStdDifferentialTest, SpecialMemberTraits_EqualThoseOfStdExpected)
{
  EXPECT_EQ (compare_over<special_member_traits> (pair_zoo ()), "");
}

TEST (ExpectedStdDifferentialTest,
      SpecialMemberTraitsOfVoid_EqualThoseOfStdExpected)
{
  EXPECT_EQ (compare_over_void<special_member_traits> (void_zoo ()), "");
}

#endif
