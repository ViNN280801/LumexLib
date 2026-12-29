/*
 * Copyright (c) 2026 Vladislav Semykin <vladislav.semykin@gmail.com>
 *
 *
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of
 * charge, to any person obtaining a copy
 * of this software and associated
 * documentation files (the "Software"), to deal
 * in the Software without
 * restriction, including without limitation the rights
 * to use, copy,
 * modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the
 * Software, and to permit persons to whom the Software is
 * furnished to do
 * so, subject to the following conditions:
 *
 * The above copyright notice
 * and this permission notice shall be included in
 * all copies or substantial
 * portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT
 * WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO
 * THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND
 * NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE
 * LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF
 * CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH
 * THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

// Common vocabulary and comparisons for the C++23 differential tests.
#ifndef LUMEX_TESTS_CORE_EXPECTED_RESULT_EXPECTED_STD_DIFFERENTIAL_SUPPORT_HPP
#define LUMEX_TESTS_CORE_EXPECTED_RESULT_EXPECTED_STD_DIFFERENTIAL_SUPPORT_HPP

#include <cstddef>
#include <string>
#include <utility>
#include <vector>
#include <version>

#if __has_include(<expected>)
#include <expected>
#endif

#include "lumex/core/expected/Expected"
#include "lumex/tests/core/expected/ExpectedMembersSupport.hpp"

#if defined(__cpp_lib_expected)

namespace expected_differential
{
namespace lx = lumex::core::expected;

// ---------------------------------------------------------------------
// The two worlds: the same code runs on std::expected and on lumex::expected.
// ---------------------------------------------------------------------

struct std_world
{
  template <typename T, typename E> using ex = std::expected<T, E>;
  template <typename E> using un = std::unexpected<E>;
  template <typename E> using bad_access = std::bad_expected_access<E>;
  using bad_access_void = std::bad_expected_access<void>;
  using in_place_type = std::in_place_t;
  using unexpect_type = std::unexpect_t;
  /// Not an expected, but converts to one; only the declaration is needed. A
  /// member of the world, not a template over the expected: an expected among
  /// the template arguments would make its friends candidates of the
  /// comparison that decides whether the friends apply.
  struct convertible_t
  {
    operator std::expected<int, int> () const;
  };
  static in_place_type
  in_place ()
  {
    return std::in_place;
  }
  static unexpect_type
  unexpect ()
  {
    return std::unexpect;
  }
};

struct lumex_world
{
  template <typename T, typename E> using ex = lx::result::expected<T, E>;
  template <typename E> using un = lx::error::unexpected<E>;
  template <typename E> using bad_access = lx::error::bad_expected_access<E>;
  using bad_access_void = lx::error::bad_expected_access<void>;
  using in_place_type = lx::result::in_place_tag;
  using unexpect_type = lx::result::unexpect_t;
  /// See `std_world::convertible_t`.
  struct convertible_t
  {
    operator lx::result::expected<int, int> () const;
  };
  static in_place_type
  in_place ()
  {
    return lx::result::in_place;
  }
  static unexpect_type
  unexpect ()
  {
    return lx::result::unexpect;
  }
};

// ---------------------------------------------------------------------
// Answers: a list of named yes/no questions, the same in both worlds
// ---------------------------------------------------------------------

using answers_t = std::vector<std::pair<std::string, bool>>;

inline void
note (answers_t &answers, std::string name, bool answer)
{
  answers.emplace_back (std::move (name), answer);
}

inline bool
ends_with (std::string const &text, std::string const &suffix)
{
  return text.size () >= suffix.size ()
         && text.compare (text.size () - suffix.size (), suffix.size (),
                          suffix)
                == 0;
}

/// A difference that is known and explained: the answer in the standard
/// library and the answer in lumex.
struct known_difference
{
  std::string name;
  bool in_std;
  bool in_lumex;
};

/// The questions on which the worlds differ. A "nothrow" answer may be
/// stronger in lumex (see ExpectedStdDifferential), a difference in `known`
/// is explained there, everything else must agree.
inline std::string
differences (answers_t const &std_answers, answers_t const &lumex_answers,
             std::vector<known_difference> const &known = {})
{
  if (std_answers.size () != lumex_answers.size ())
    return "lists of different length; ";
  std::string report;
  for (std::size_t i = 0; i < std_answers.size (); ++i)
    {
      bool const in_std = std_answers[i].second;
      bool const in_lumex = lumex_answers[i].second;
      bool const nothrow = ends_with (std_answers[i].first, "nothrow")
                           || ends_with (std_answers[i].first, "noexcept");
      bool differs = nothrow ? (in_std && !in_lumex) : (in_std != in_lumex);
      for (known_difference const &entry : known)
        if (entry.name == std_answers[i].first && entry.in_std == in_std
            && entry.in_lumex == in_lumex)
          differs = false;
      if (differs)
        report += std_answers[i].first + " [std " + (in_std ? "yes" : "no")
                  + ", lumex " + (in_lumex ? "yes" : "no") + "]; ";
    }
  return report;
}

/// `expected` in libstdc++ 13 (and in C++23 as published) leaves the copy and
/// the move assignment non-trivial; LWG 4026 (C++26) makes them trivial when
/// the operations of `T` and `E` are, which lumex follows
/// ([expected.object.assign]/5 and /10, [expected.void.assign]/4 and /9), and
/// `is_trivially_copyable` follows from them. The entries match only a
/// standard library that has not made the change; once it has, the answers
/// agree and the entries do nothing.
inline std::vector<known_difference>
lwg_4026_differences ()
{
  return { { "is_trivially_copy_assignable", false, true },
           { "is_trivially_move_assignable", false, true },
           { "is_trivially_copyable", false, true } };
}

// A table keeps the reporting loop small even for the full Cartesian
// product. Every entry runs the same check on both implementations.
struct comparison_t
{
  answers_t (*standard) ();
  answers_t (*lumex) ();
  std::string (*name) ();
};

template <std::size_t Count>
std::string
compare_traits (comparison_t const (&checks)[Count])
{
  std::vector<known_difference> const known = lwg_4026_differences ();
  std::string report;
  for (comparison_t const &check : checks)
    {
      std::string const diff
          = differences (check.standard (), check.lumex (), known);
      if (!diff.empty ())
        report += check.name () + ": " + diff + "\n";
    }
  return report;
}

template <template <typename, typename, typename> class Check,
          typename... Pairs>
std::string
compare_over (expected_members::type_list<Pairs...>)
{
  comparison_t const checks[]
      = { { &Check<std_world, typename Pairs::value_type,
                   typename Pairs::error_type>::answers,
            &Check<lumex_world, typename Pairs::value_type,
                   typename Pairs::error_type>::answers,
            &expected_members::pair_name<typename Pairs::value_type,
                                         typename Pairs::error_type> }... };
  return compare_traits (checks);
}

template <template <typename, typename, typename> class Check,
          typename... Errors>
std::string
compare_over_void (expected_members::type_list<Errors...>)
{
  comparison_t const checks[]
      = { { &Check<std_world, void, Errors>::answers,
            &Check<lumex_world, void, Errors>::answers,
            &expected_members::error_name<Errors> }... };
  return compare_traits (checks);
}
} // namespace expected_differential

#endif // defined(__cpp_lib_expected)

#endif // !LUMEX_TESTS_CORE_EXPECTED_RESULT_EXPECTED_STD_DIFFERENTIAL_SUPPORT_HPP
