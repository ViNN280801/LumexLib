// Exception specifications of observers and modifiers of expected.

#include <type_traits>
#include <utility>

#include <gtest/gtest.h>

#include "lumex/core/utility/macros/LumexKeywords.hpp"
#include "lumex/tests/core/expected/ExpectedMembersSupport.hpp"
#include "lumex/tests/core/expected/result/ExpectedStdDifferentialSupport.hpp"

#if defined(__cpp_lib_expected)

namespace
{
using namespace expected_differential;
using namespace expected_members;

template <typename World, typename T, typename E> struct noexcept_traits
{
  static answers_t
  answers ()
  {
    using X = typename World::template ex<T, E>;
    answers_t result;
    note (result, "has_value noexcept",
          noexcept (std::declval<X const &> ().has_value ()));
    note (result, "bool noexcept",
          noexcept (static_cast<bool> (std::declval<X const &> ())));
    note (result, "error& noexcept", noexcept (std::declval<X &> ().error ()));
    note (result, "error const& noexcept",
          noexcept (std::declval<X const &> ().error ()));
    note (result, "error&& noexcept",
          noexcept (std::declval<X &&> ().error ()));
    note (result, "error const&& noexcept",
          noexcept (std::declval<X const &&> ().error ()));
    LUMEX_CONSTEXPR_IF (!std::is_void_v<T>)
      {
        note (result, "* & noexcept", noexcept (*std::declval<X &> ()));
        note (result, "* const& noexcept",
              noexcept (*std::declval<X const &> ()));
        note (result, "* && noexcept", noexcept (*std::declval<X &&> ()));
        note (result, "* const&& noexcept",
              noexcept (*std::declval<X const &&> ()));
        note (result, "-> noexcept",
              noexcept (std::declval<X &> ().operator->()));
        note (result, "-> const noexcept",
              noexcept (std::declval<X const &> ().operator->()));
      }
    else
      note (result, "* noexcept", noexcept (*std::declval<X const &> ()));
    note (result, "value() noexcept",
          noexcept (std::declval<X &> ().value ()));
    note (result, "value() const& noexcept",
          noexcept (std::declval<X const &> ().value ()));
    note (result, "value() && noexcept",
          noexcept (std::declval<X &&> ().value ()));
    return result;
  }
};

/// The members that the standard declares `noexcept` must be, in lumex too.
template <typename World, typename T, typename E> struct modifier_noexcept
{
  static answers_t
  answers ()
  {
    using X = typename World::template ex<T, E>;
    answers_t result;
    LUMEX_CONSTEXPR_IF (has_member_swap<X>::value)
      note (result, "swap noexcept",
            noexcept (std::declval<X &> ().swap (std::declval<X &> ())));
    else
      note (result, "swap noexcept", false);
    LUMEX_CONSTEXPR_IF (std::is_void_v<T>)
      note (result, "emplace noexcept",
            noexcept (std::declval<X &> ().emplace ()));
    else LUMEX_CONSTEXPR_IF (
        std::is_nothrow_constructible_v<std::remove_cv_t<T>, int>)
      note (result, "emplace noexcept",
            noexcept (std::declval<X &> ().emplace (1)));
    return result;
  }
};
} // namespace

TEST (ExpectedStdDifferentialTest, ObserverSpecifications_AreNotWeakerThanStd)
{
  EXPECT_EQ (compare_over<noexcept_traits> (pair_zoo ()), "");
  EXPECT_EQ (compare_over_void<noexcept_traits> (void_zoo ()), "");
}

TEST (ExpectedStdDifferentialTest, ModifierSpecifications_AreNotWeakerThanStd)
{
  EXPECT_EQ (compare_over<modifier_noexcept> (pair_zoo ()), "");
  EXPECT_EQ (compare_over_void<modifier_noexcept> (void_zoo ()), "");
}

#endif
