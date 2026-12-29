// Construction and conversions of expected against the C++23 library.

#include <initializer_list>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/tests/core/expected/ExpectedMembersSupport.hpp"
#include "lumex/tests/core/expected/result/ExpectedStdDifferentialSupport.hpp"

#if defined(__cpp_lib_expected)

namespace
{
using namespace expected_differential;
using namespace expected_members;

template <typename X, typename... Args>
void
note_constructible (answers_t &answers, std::string const &name)
{
  note (answers, name + " constructible", std::is_constructible_v<X, Args...>);
  note (answers, name + " nothrow",
        std::is_nothrow_constructible_v<X, Args...>);
}

template <typename X, typename Arg>
void
note_convertible (answers_t &answers, std::string const &name)
{
  note (answers, name + " convertible", std::is_convertible_v<Arg, X>);
}

template <typename World, typename T, typename E> struct construction_traits
{
  static answers_t
  answers ()
  {
    using X = typename World::template ex<T, E>;
    using Un = typename World::template un<E>;
    using Tag = typename World::in_place_type;
    using Unex = typename World::unexpect_type;
    using V = std::conditional_t<std::is_void_v<T>, int, std::remove_cv_t<T>>;
    answers_t result;
    note_constructible<X, V> (result, "V");
    note_constructible<X, V const &> (result, "V const&");
    note_constructible<X, V &> (result, "V&");
    note_constructible<X, V &&> (result, "V&&");
    note_constructible<X, int> (result, "int");
    note_constructible<X, Un> (result, "unexpected");
    note_constructible<X, Un const &> (result, "unexpected const&");
    note_constructible<X, Un &> (result, "unexpected&");
    note_constructible<X, Tag> (result, "in_place");
    note_constructible<X, Tag, int> (result, "in_place, int");
    note_constructible<X, Tag, V> (result, "in_place, V");
    note_constructible<X, Tag, std::initializer_list<int>> (result,
                                                            "in_place, list");
    note_constructible<X, Tag, std::initializer_list<int>, int> (
        result, "in_place, list, int");
    note_constructible<X, Unex> (result, "unexpect");
    note_constructible<X, Unex, int> (result, "unexpect, int");
    note_constructible<X, Unex, E> (result, "unexpect, E");
    note_constructible<X, Unex, E const &> (result, "unexpect, E const&");
    note_constructible<X, Unex, std::initializer_list<int>> (result,
                                                             "unexpect, list");
    note_constructible<X, Unex, std::initializer_list<int>, int> (
        result, "unexpect, list, int");
    note_constructible<X, X &> (result, "X&");
    note_constructible<X, X const &> (result, "X const&");
    note_constructible<X, X &&> (result, "X&&");
    note_constructible<X, X const &&> (result, "X const&&");
    note_convertible<X, V> (result, "V");
    note_convertible<X, V const &> (result, "V const&");
    note_convertible<X, Un> (result, "unexpected");
    note_convertible<X, Un const &> (result, "unexpected const&");
    note_convertible<X, int> (result, "int");
    note_convertible<X, X> (result, "X");
    return result;
  }
};

struct explicit_from_int_t
{
  int value;
  explicit explicit_from_int_t (int v) : value (v) {}
};

struct narrowing_t
{
  long value;
  narrowing_t (int v) : value (v) {}
};

/// One converting case: the target and the source, in the four categories of
/// the source.
template <typename World, typename TargetValue, typename TargetError,
          typename SourceValue, typename SourceError>
void
note_conversion (answers_t &answers, std::string const &name)
{
  using Target = typename World::template ex<TargetValue, TargetError>;
  using Source = typename World::template ex<SourceValue, SourceError>;
  note_constructible<Target, Source &> (answers, name + " from &");
  note_constructible<Target, Source const &> (answers, name + " from const&");
  note_constructible<Target, Source> (answers, name + " from &&");
  note_constructible<Target, Source const> (answers, name + " from const&&");
  note_convertible<Target, Source const &> (answers, name + " from const&");
  note_convertible<Target, Source> (answers, name + " from &&");
}

template <typename World>
answers_t
conversion_answers ()
{
  answers_t result;
  note_conversion<World, long, long, int, int> (
      result, "ex<long,long> <- ex<int,int>");
  note_conversion<World, int, int, long, long> (
      result, "ex<int,int> <- ex<long,long>");
  note_conversion<World, std::string, std::string, char const *,
                  char const *> (result,
                                 "ex<string,string> <- ex<char const*,...>");
  note_conversion<World, bool, int, int, int> (result,
                                               "ex<bool,int> <- ex<int,int>");
  note_conversion<World, bool, int, bool, int> (
      result, "ex<bool,int> <- ex<bool,int>");
  note_conversion<World, int, int, bool, int> (result,
                                               "ex<int,int> <- ex<bool,int>");
  note_conversion<World, explicit_from_int_t, int, int, int> (
      result, "ex<explicit,int> <- ex<int,int>");
  note_conversion<World, narrowing_t, long, int, int> (
      result, "ex<narrowing,long> <- ex<int,int>");
  note_conversion<World, std::unique_ptr<int>, int, std::unique_ptr<int>,
                  int> (result, "ex<unique_ptr> <- ex<unique_ptr>");
  note_conversion<World, void, long, void, int> (
      result, "ex<void,long> <- ex<void,int>");
  note_conversion<World, void, int, int, int> (result,
                                               "ex<void,int> <- ex<int,int>");
  note_conversion<World, int, int, void, int> (result,
                                               "ex<int,int> <- ex<void,int>");
  note_conversion<World, copy_only_t, int, copy_only_t, int> (
      result, "ex<copy_only> <- ex<copy_only>");
  note_conversion<World, std::string, int, std::string, long> (
      result, "ex<string,int> <- ex<string,long>");
  note_conversion<World, int const, int, int, int> (
      result, "ex<const int,int> <- ex<int,int>");
  return result;
}
} // namespace

TEST (ExpectedStdDifferentialTest, Constructibility_EqualsThatOfStdExpected)
{
  EXPECT_EQ (compare_over<construction_traits> (pair_zoo ()), "");
}

TEST (ExpectedStdDifferentialTest,
      ConstructibilityOfVoid_EqualsThatOfStdExpected)
{
  EXPECT_EQ (compare_over_void<construction_traits> (void_zoo ()), "");
}

TEST (ExpectedStdDifferentialTest, ConvertingConstructors_AcceptWhatStdAccepts)
{
  // expected<bool, int> built from an expected<int, int>: libstdc++ 13 comes
  // before the resolution of LWG 3836 and builds the bool from the
  // expected<int, int> as a whole (through its operator bool), so the
  // conversion is explicit there; the resolution converts the value inside
  // and the conversion is implicit, as lumex does.
  std::vector<known_difference> const known
      = { { "ex<bool,int> <- ex<int,int> from const& convertible", false,
            true },
          { "ex<bool,int> <- ex<int,int> from && convertible", false, true } };
  EXPECT_EQ (differences (conversion_answers<std_world> (),
                          conversion_answers<lumex_world> (), known),
             "");
}

#endif
