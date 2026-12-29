// Construction and conversions of expected against the C++23 library.

#include <initializer_list>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "lumex/core/utility/macros/LumexKeywords.hpp"
#include "lumex/tests/core/expected/ExpectedMembersSupport.hpp"
#include "lumex/tests/core/expected/result/ExpectedStdDifferentialSupport.hpp"

#if defined(__cpp_lib_expected)

namespace
{
using namespace expected_differential;
using namespace expected_members;

// Keep strings and reporting out of the instantiations for each argument
// list. The full matrix supplies the names and trait values at compile time.
struct constructor_t
{
  char const *name;
  bool constructible;
  bool nothrow;
};

template <typename X, typename... Args>
LUMEX_CONSTEXPR constructor_t
constructor (char const *name)
{
  return { name, std::is_constructible_v<X, Args...>,
           std::is_nothrow_constructible_v<X, Args...> };
}

struct conversion_t
{
  char const *name;
  bool convertible;
};

template <typename X, typename Arg>
LUMEX_CONSTEXPR conversion_t
conversion (char const *name)
{
  return { name, std::is_convertible_v<Arg, X> };
}

void
note_arguments (answers_t &answers, std::string const &prefix,
                std::initializer_list<constructor_t> constructors,
                std::initializer_list<conversion_t> conversions)
{
  for (auto const &entry : constructors)
    {
      note (answers, prefix + entry.name + " constructible",
            entry.constructible);
      note (answers, prefix + entry.name + " nothrow", entry.nothrow);
    }
  for (auto const &entry : conversions)
    note (answers, prefix + entry.name + " convertible", entry.convertible);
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
    note_arguments (
        result, "",
        { constructor<X, V> ("V"),
          constructor<X, V const &> ("V const&"),
          constructor<X, V &> ("V&"),
          constructor<X, V &&> ("V&&"),
          constructor<X, int> ("int"),
          constructor<X, Un> ("unexpected"),
          constructor<X, Un const &> ("unexpected const&"),
          constructor<X, Un &> ("unexpected&"),
          constructor<X, Tag> ("in_place"),
          constructor<X, Tag, int> ("in_place, int"),
          constructor<X, Tag, V> ("in_place, V"),
          constructor<X, Tag, std::initializer_list<int>> ("in_place, list"),
          constructor<X, Tag, std::initializer_list<int>, int> (
              "in_place, list, int"),
          constructor<X, Unex> ("unexpect"),
          constructor<X, Unex, int> ("unexpect, int"),
          constructor<X, Unex, E> ("unexpect, E"),
          constructor<X, Unex, E const &> ("unexpect, E const&"),
          constructor<X, Unex, std::initializer_list<int>> ("unexpect, list"),
          constructor<X, Unex, std::initializer_list<int>, int> (
              "unexpect, list, int"),
          constructor<X, X &> ("X&"),
          constructor<X, X const &> ("X const&"),
          constructor<X, X &&> ("X&&"),
          constructor<X, X const &&> ("X const&&") },
        { conversion<X, V> ("V"), conversion<X, V const &> ("V const&"),
          conversion<X, Un> ("unexpected"),
          conversion<X, Un const &> ("unexpected const&"),
          conversion<X, int> ("int"), conversion<X, X> ("X") });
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
  note_arguments (answers, name,
                  { constructor<Target, Source &> (" from &"),
                    constructor<Target, Source const &> (" from const&"),
                    constructor<Target, Source> (" from &&"),
                    constructor<Target, Source const> (" from const&&") },
                  { conversion<Target, Source const &> (" from const&"),
                    conversion<Target, Source> (" from &&") });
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
