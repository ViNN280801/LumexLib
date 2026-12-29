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

/**
 * @file LumexProtocolDefine.hpp
 * @brief The table macros: `LUMEX_PROTOCOL_DEFINE`, `LUMEX_PROTOCOL_EXTEND`,
 * `LUMEX_PROTOCOL_EXTEND_FRAMED` and `LUMEX_PROTOCOL_LAYOUT`.
 * @details A protocol is one X-macro list that takes two row macros:
 * @code
 * #define WIDGET_ROWS(X, X_AS) \
 *   X (PING, 0x01, "Liveness check", (), (), (), (idempotent)) \
 *   X (SET_RATE, 0x02, "Set the sample rate", \
 *      (u16_le_<scale<std::ratio<1, 100> > >), (rate), (state_t), \
 *      (timeout (500), retries (2))) \
 *   X_AS (ERASE_LOG, "DELETE", 0x03, "Erase the log", (), (), (state_t), \
 *         (dangerous))
 * LUMEX_PROTOCOL_DEFINE (widget_v1, my_codec, my_header, WIDGET_ROWS);
 * @endcode
 * `X (id, key, description, (fields...), (names...), (reply), (options...))`;
 * `X_AS` takes the specification name after `id`, for a name that is not a
 * valid identifier or that collides with a platform macro. Every group is
 * parenthesized and may hold any number of elements with any commas inside
 * them. The names are identifiers, one per field (a group holds up to 60):
 * the request of the row and the value of a layout read by them
 * (`request.rate ()`), and a name that is a keyword or a platform macro is
 * written `(identifier, "name")`.
 * A row of another shape (another number of parts, one to 62; a group
 * without parentheses) is reported by one message that names the row, on
 * every preprocessor but the traditional one of cl.exe. Each row gives a
 * command type `id_t` (fields, reply, key, options, names, description) and a
 * method `id (args...)` of the client mixin `lumex_methods<Client>`. The
 * macros only name things; the templates of `LumexProtocolRow.hpp` and
 * `LumexProtocolOptions.hpp` do the work. Every macro is used with a semicolon
 * after it.
 */
#ifndef LUMEX_CORE_PROTOCOL_DSL_DEFINE_HPP
#define LUMEX_CORE_PROTOCOL_DSL_DEFINE_HPP

#include <utility>

#include "lumex/core/protocol/dsl/LumexProtocolKey.hpp"
#include "lumex/core/protocol/dsl/LumexProtocolOptions.hpp"
#include "lumex/core/protocol/dsl/LumexProtocolPlatformMacros.hpp"
#include "lumex/core/protocol/dsl/LumexProtocolPreprocessor.hpp"
#include "lumex/core/protocol/dsl/LumexProtocolRow.hpp"
#include "lumex/core/protocol/dsl/LumexProtocolTypeList.hpp"
#include "lumex/core/protocol/dsl/LumexProtocolVocabulary.hpp"
#include "lumex/core/protocol/field/LumexProtocolFieldTraits.hpp"
#include "lumex/core/protocol/field/LumexProtocolRecord.hpp"
#include "lumex/core/utility/compiler/LumexCheckFeatures.hpp"
#include "lumex/core/utility/macros/LumexKeywords.hpp"

/// @cond LUMEX_INTERNAL
namespace lumex
{
namespace core
{
namespace protocol
{
namespace dsl
{
namespace detail
{
#if !LUMEX_HAS_INLINE_VARIABLES
// A row can be declared inside another class. Define storage at namespace
// scope for each row and owner. The initializer can be instantiated before
// the derived class is complete, so use the row's own lookup overloads.
template <typename Owner, typename Probe, typename Row>
struct name_free_value_t
{
private:
  struct both_t : Owner, Probe
  {
  };

public:
  static LUMEX_CONSTEXPR bool const value
      = sizeof (Row::template lumex_name_test<both_t> (nullptr)) == 1;
};

// Clang makes static constexpr members inline with the Microsoft ABI.
#if !(defined(__clang__) && defined(_WIN32) && defined(_MSC_VER)              \
      && !defined(__MINGW32__))
template <typename Owner, typename Probe, typename Row>
LUMEX_CONSTEXPR bool const name_free_value_t<Owner, Probe, Row>::value;
#endif
#endif
} // namespace detail
} // namespace dsl
} // namespace protocol
} // namespace core
} // namespace lumex

#define LUMEX_PROTOCOL_DETAIL_NAME_TEST(name_, test_)                         \
  template <typename LumexType>                                               \
  static char (&test_ (decltype (&LumexType::name_) *))[1];                   \
  template <typename LumexType> static char (&test_ (...))[2];

#if LUMEX_HAS_INLINE_VARIABLES
#define LUMEX_PROTOCOL_DETAIL_NAME_FREE_LOOKUP(name_)
#define LUMEX_PROTOCOL_DETAIL_NAME_FREE_BASE
#define LUMEX_PROTOCOL_DETAIL_NAME_FREE_VALUE                                 \
  static LUMEX_CONSTEXPR bool const value                                     \
      = sizeof (test<both_t> (nullptr)) == 1;
#else
#define LUMEX_PROTOCOL_DETAIL_NAME_FREE_LOOKUP(name_)                         \
  LUMEX_PROTOCOL_DETAIL_NAME_TEST (name_, lumex_name_test)
#define LUMEX_PROTOCOL_DETAIL_NAME_FREE_BASE                                  \
  : ::lumex::core::protocol::dsl::detail::name_free_value_t<                  \
        LumexOwner, lumex_name_probe_t, lumex_row>
#define LUMEX_PROTOCOL_DETAIL_NAME_FREE_VALUE
#endif

// The row identifier is never passed on to another macro as it is (a macro
// argument is expanded before it is substituted, and a platform macro of
// that name would be expanded): only id_##_t and #id_ are passed on.

// An element of a names group is an identifier or, for a name that is a
// platform macro or a keyword, (identifier, "specification name"): the
// identifier names the accessor, the string is the name in the descriptions.
#define LUMEX_PROTOCOL_DETAIL_ELEMENT_ID_0(x_) x_
// Traditional MSVC needs FIRST expanded here before the name check
// stringizes the identifier.
#define LUMEX_PROTOCOL_DETAIL_ELEMENT_ID_1(x_)                                \
  LUMEX_PROTOCOL_PP_EXPAND (LUMEX_PROTOCOL_PP_FIRST x_)
#define LUMEX_PROTOCOL_DETAIL_ELEMENT_ID(x_)                                  \
  LUMEX_PROTOCOL_PP_CAT (LUMEX_PROTOCOL_DETAIL_ELEMENT_ID_,                   \
                         LUMEX_PROTOCOL_PP_IS_PAREN (x_)) (x_)

// `, "name"` for an element of a names group (the leading comma is the one of
// the array the strings go into).
#define LUMEX_PROTOCOL_DETAIL_NAME_TEXT_0(x_) , #x_
#define LUMEX_PROTOCOL_DETAIL_NAME_TEXT_1(x_) , LUMEX_PROTOCOL_PP_SECOND x_
#define LUMEX_PROTOCOL_DETAIL_NAME_TEXT(owner_, i_, x_)                       \
  LUMEX_PROTOCOL_PP_CAT (LUMEX_PROTOCOL_DETAIL_NAME_TEXT_,                    \
                         LUMEX_PROTOCOL_PP_IS_PAREN (x_)) (x_)

// `+ 1` for an element: the number of names.
#define LUMEX_PROTOCOL_DETAIL_NAME_ONE(owner_, i_, x_) +1

// The names array starts with a null pointer, so that an empty name group
// gives a valid array; names_after_first skips it.
#define LUMEX_PROTOCOL_DETAIL_NAMES(names_)                                   \
  static ::lumex::core::protocol::dsl::names_t field_names () LUMEX_NOEXCEPT  \
  {                                                                           \
    static char const *const lumex_names[]                                    \
        = { nullptr LUMEX_PROTOCOL_PP_EACH (LUMEX_PROTOCOL_DETAIL_NAME_TEXT,  \
                                            ~, LUMEX_PP_UNWRAP names_) };     \
    return ::lumex::core::protocol::dsl::detail::names_after_first (          \
        lumex_names);                                                         \
  }

// The number of names of a group, as an unsigned constant expression.
#define LUMEX_PROTOCOL_DETAIL_NAME_COUNT(names_)                              \
  (0u LUMEX_PROTOCOL_PP_EACH (LUMEX_PROTOCOL_DETAIL_NAME_ONE, ~,              \
                              LUMEX_PP_UNWRAP names_))

// The checks of one name (its accessor is a member function of the value):
// written as an identifier (not in quotes), not a keyword, not the name of a
// platform macro, not a name the value types make for themselves; the
// message tells how to keep the name as the specification name.
#define LUMEX_PROTOCOL_DETAIL_NAME_CHECK_TEXT(owner_, id_text_)               \
  static_assert (                                                             \
      !::lumex::core::protocol::dsl::is_quoted_text (id_text_),               \
      "LUMEX_PROTOCOL: the field name " id_text_ " of the " owner_            \
      " is in quotes: the names are identifiers, write it without them "      \
      "(only a name that is a keyword or a platform macro is written "        \
      "(identifier, \"name\"))");                                             \
  static_assert (                                                             \
      !::lumex::core::protocol::dsl::is_cpp_keyword (id_text_),               \
      "LUMEX_PROTOCOL: the field name " id_text_ " of the " owner_            \
      " is a C++ keyword: write it as (another_identifier, \"" id_text_       \
      "\")");                                                                 \
  static_assert (                                                             \
      !::lumex::core::protocol::dsl::is_platform_macro_name (id_text_),       \
      "LUMEX_PROTOCOL: the field name " id_text_ " of the " owner_            \
      " is the name of a platform macro (windows.h, POSIX): write it as "     \
      "(another_identifier, \"" id_text_ "\")");                              \
  static_assert (                                                             \
      !::lumex::core::protocol::dsl::is_reserved_member_name (id_text_),      \
      "LUMEX_PROTOCOL: the field name " id_text_ " of the " owner_            \
      " is a name of the value type of the table itself (lumex_layout, "      \
      "lumex_value, lumex_command, lumex_request_value, LumexRecord): write " \
      "it as (another_identifier, \"" id_text_ "\")");

// An escaped name (identifier, "name"): two elements, the second a string.
#define LUMEX_PROTOCOL_DETAIL_ESCAPE_CHECK_0(owner_, x_)
#define LUMEX_PROTOCOL_DETAIL_ESCAPE_CHECK_1(owner_, x_)                      \
  static_assert (                                                             \
      LUMEX_PROTOCOL_PP_COUNT (~, LUMEX_PP_UNWRAP x_) == 3,                   \
      "LUMEX_PROTOCOL: the field name " #x_ " of the " owner_                 \
      " is not (identifier, \"name\"): an escaped name holds an identifier "  \
      "and the name as a string");                                            \
  static_assert (                                                             \
      ::lumex::core::protocol::dsl::is_quoted_text (                          \
          LUMEX_PROTOCOL_PP_STRINGIZE (LUMEX_PROTOCOL_PP_SECOND x_)),         \
      "LUMEX_PROTOCOL: the second element of the field name " #x_             \
      " of the " owner_ " is not a string: write (identifier, \"name\")");
#define LUMEX_PROTOCOL_DETAIL_NAME_CHECK(owner_, i_, x_)                      \
  LUMEX_PROTOCOL_PP_CAT (LUMEX_PROTOCOL_DETAIL_ESCAPE_CHECK_,                 \
                         LUMEX_PROTOCOL_PP_IS_PAREN (x_)) (owner_, x_)        \
      LUMEX_PROTOCOL_DETAIL_NAME_CHECK_TEXT (                                 \
          owner_, LUMEX_PROTOCOL_PP_STRINGIZE (                               \
                      LUMEX_PROTOCOL_DETAIL_ELEMENT_ID (x_)))

// A names group holds at most LUMEX_PROTOCOL_PP_LIMIT names: a longer group
// is counted once more, and its elements are not read (the overflow arm of
// the for-each), so this message comes first.
#define LUMEX_PROTOCOL_DETAIL_NAMES_LIMIT(owner_, names_)                     \
  static_assert (LUMEX_PROTOCOL_PP_COUNT (~, LUMEX_PP_UNWRAP names_)          \
                     <= LUMEX_PROTOCOL_PP_LIMIT + 1,                          \
                 "LUMEX_PROTOCOL: a names group holds at "                    \
                 "most " LUMEX_PROTOCOL_PP_STRINGIZE (                        \
                     LUMEX_PROTOCOL_PP_LIMIT) " names (the " owner_           \
                                              " has more)");

// The group of names as written against the group after macro expansion: a
// name that is a macro of this translation unit is not the name it was
// written as. Not on the traditional preprocessor of cl.exe (no shape check
// there).
#define LUMEX_PROTOCOL_DETAIL_KEEP(...) (__VA_ARGS__)
#if LUMEX_PROTOCOL_PP_TRADITIONAL
#define LUMEX_PROTOCOL_DETAIL_NAMES_EXPANDED(names_) ""
#define LUMEX_PROTOCOL_DETAIL_NAMES_GUARD(owner_, raw_, expanded_)            \
  static_assert (true, "LUMEX_PROTOCOL: the names group is not checked")
#else
#define LUMEX_PROTOCOL_DETAIL_NAMES_EXPANDED(names_)                          \
  LUMEX_PROTOCOL_DETAIL_EXPANDED (LUMEX_PROTOCOL_DETAIL_KEEP names_)
#define LUMEX_PROTOCOL_DETAIL_NAMES_GUARD(owner_, raw_, expanded_)            \
  static_assert (                                                             \
      ::lumex::core::protocol::dsl::same_text_but_blanks (raw_, expanded_),   \
      "LUMEX_PROTOCOL: a field name of the " owner_                           \
      " is a macro of this translation unit (the group expands to " expanded_ \
      "): write the name as (another_identifier, \"name\")")
#endif

// An accessor pair of the value of a layout or of the request of a row: the
// field `i_` by the name of its element. The record is the base, complete
// there, so that the return types need no deferral.
#define LUMEX_PROTOCOL_DETAIL_ACCESSOR_NAMED(i_, name_)                       \
  auto name_ () LUMEX_NOEXCEPT                                                \
      -> decltype (::lumex::core::protocol::field::get<i_> (                  \
          ::std::declval<LumexRecord &> ()))                                  \
  {                                                                           \
    return ::lumex::core::protocol::field::get<i_> (                          \
        static_cast<LumexRecord &> (*this));                                  \
  }                                                                           \
  auto name_ () const LUMEX_NOEXCEPT                                          \
      -> decltype (::lumex::core::protocol::field::get<i_> (                  \
          ::std::declval<LumexRecord const &> ()))                            \
  {                                                                           \
    return ::lumex::core::protocol::field::get<i_> (                          \
        static_cast<LumexRecord const &> (*this));                            \
  }
#define LUMEX_PROTOCOL_DETAIL_ACCESSOR(owner_, i_, x_)                        \
  LUMEX_PROTOCOL_DETAIL_ACCESSOR_NAMED (                                      \
      i_, LUMEX_PROTOCOL_DETAIL_ELEMENT_ID (x_))

// The value of a group of fields with one accessor per name over the record.
#define LUMEX_PROTOCOL_DETAIL_NAMED_VALUE(value_, layout_using_, names_)      \
  template <typename LumexRecord> struct value_ : LumexRecord                 \
  {                                                                           \
    layout_using_ LUMEX_CONSTEXPR_CTOR                                        \
    value_ ()                                                                 \
        : LumexRecord ()                                                      \
    {                                                                         \
    }                                                                         \
    LUMEX_CONSTEXPR_CTOR                                                      \
    value_ (LumexRecord const &fields) : LumexRecord (fields) {}              \
    LUMEX_PROTOCOL_PP_EACH (LUMEX_PROTOCOL_DETAIL_ACCESSOR, ~,                \
                            LUMEX_PP_UNWRAP names_)                           \
  }

// The checks of a field group of an owner (a row or a layout); the messages
// name the owner.
#define LUMEX_PROTOCOL_DETAIL_GROUP_CHECKS(owner_text_, fields_check_)        \
  static_assert (fields_check_::no_owner::value,                              \
                 "LUMEX_PROTOCOL: a field of the " owner_text_                \
                 " names its own type (a layout of that name is hidden by "   \
                 "the type the row or layout makes): rename the layout or "   \
                 "write it with its namespace (::my_namespace::name_t)");     \
  static_assert (fields_check_::no_word::value,                               \
                 "LUMEX_PROTOCOL: a field group of the " owner_text_          \
                 " names a word of the table vocabulary (an option such as "  \
                 "stream or timeout, level, unit), which hides a type of "    \
                 "that name of your namespace: write the type with its "      \
                 "namespace (::my_namespace::stream) or rename it");          \
  static_assert (fields_check_::all_fields::value,                            \
                 "LUMEX_PROTOCOL: every element of a field group must be a "  \
                 "field type (u8_, u16_le_<...>, a LUMEX_PROTOCOL_LAYOUT, "   \
                 "...)")

#define LUMEX_PROTOCOL_DETAIL_ROW_BODY(                                       \
    type_, name_, id_text_, expanded_, spec_, key_, desc_, fields_, names_,   \
    names_raw_, names_expanded_, reply_, options_)                            \
  struct type_                                                                \
  {                                                                           \
    struct lumex_row : lumex_vocabulary                                       \
    {                                                                         \
      using raw_fields_type                                                   \
          = ::lumex::core::protocol::dsl::type_list<LUMEX_PP_UNWRAP fields_>; \
      using raw_reply_type                                                    \
          = ::lumex::core::protocol::dsl::type_list<LUMEX_PP_UNWRAP reply_>;  \
      using fields_type = ::lumex::core::protocol::dsl::canonical_of_list<    \
          raw_fields_type>::type;                                             \
      using reply_type = ::lumex::core::protocol::dsl::reply_of_list<         \
          raw_reply_type>::type;                                              \
      using key_type                                                          \
          = decltype (::lumex::core::protocol::dsl::make_key (key_));         \
      using options_type                                                      \
          = decltype (::lumex::core::protocol::dsl::make_options (            \
              LUMEX_PP_UNWRAP options_));                                     \
      static_assert (::lumex::core::protocol::dsl::make_options (             \
                         LUMEX_PP_UNWRAP options_)                            \
                         .numbers_fit (),                                     \
                     "LUMEX_PROTOCOL: the row " id_text_                      \
                     ": timeout, retries and stream take a value from 0 "     \
                     "to 4294967295 (a negative one is a mistake)");          \
      static LUMEX_CONSTEXPR key_type                                         \
      make_key_value () LUMEX_NOEXCEPT                                        \
      {                                                                       \
        return ::lumex::core::protocol::dsl::make_key (key_);                 \
      }                                                                       \
      static LUMEX_CONSTEXPR options_type                                     \
      make_options_value () LUMEX_NOEXCEPT                                    \
      {                                                                       \
        return ::lumex::core::protocol::dsl::make_options (                   \
            LUMEX_PP_UNWRAP options_);                                        \
      }                                                                       \
      LUMEX_PROTOCOL_DETAIL_NAME_FREE_LOOKUP (name_)                          \
    };                                                                        \
    using lumex_protocol_command = ::lumex::core::protocol::dsl::command_tag; \
    struct lumex_name_probe_t                                                 \
    {                                                                         \
      void name_ ();                                                          \
    };                                                                        \
    template <typename LumexOwner>                                            \
    struct lumex_name_free_in_t LUMEX_PROTOCOL_DETAIL_NAME_FREE_BASE          \
    {                                                                         \
      struct both_t : LumexOwner, lumex_name_probe_t                          \
      {                                                                       \
      };                                                                      \
      LUMEX_PROTOCOL_DETAIL_NAME_TEST (name_, test)                           \
      LUMEX_PROTOCOL_DETAIL_NAME_FREE_VALUE                                   \
    };                                                                        \
    using fields_type = typename lumex_row::fields_type;                      \
    using reply_type = typename lumex_row::reply_type;                        \
    using key_type = typename lumex_row::key_type;                            \
    using options_type = typename lumex_row::options_type;                    \
    static LUMEX_CONSTEXPR char const *                                       \
    identifier () LUMEX_NOEXCEPT                                              \
    {                                                                         \
      return id_text_;                                                        \
    }                                                                         \
    static LUMEX_CONSTEXPR char const *                                       \
    specification_name () LUMEX_NOEXCEPT                                      \
    {                                                                         \
      return spec_;                                                           \
    }                                                                         \
    static LUMEX_CONSTEXPR char const *                                       \
    description () LUMEX_NOEXCEPT                                             \
    {                                                                         \
      return desc_;                                                           \
    }                                                                         \
    static LUMEX_CONSTEXPR key_type                                           \
    key () LUMEX_NOEXCEPT                                                     \
    {                                                                         \
      return lumex_row::make_key_value ();                                    \
    }                                                                         \
    static LUMEX_CONSTEXPR options_type                                       \
    options () LUMEX_NOEXCEPT                                                 \
    {                                                                         \
      return lumex_row::make_options_value ();                                \
    }                                                                         \
    LUMEX_PROTOCOL_DETAIL_CHECK_TEXT (id_text_, expanded_);                   \
    LUMEX_PROTOCOL_DETAIL_NAMES_LIMIT ("row " id_text_, names_)               \
    LUMEX_PROTOCOL_DETAIL_NAMES_GUARD ("row " id_text_, names_raw_,           \
                                       names_expanded_);                      \
    LUMEX_PROTOCOL_PP_EACH (LUMEX_PROTOCOL_DETAIL_NAME_CHECK,                 \
                            "row " id_text_, LUMEX_PP_UNWRAP names_)          \
    LUMEX_PROTOCOL_DETAIL_NAMES (names_)                                      \
    LUMEX_PROTOCOL_DETAIL_NAMED_VALUE (lumex_request_value,                   \
                                       using lumex_command = type_;           \
                                       , names_);                             \
    using lumex_fields_check = ::lumex::core::protocol::dsl::group_check_of<  \
        type_, typename lumex_row::raw_fields_type>;                          \
    using lumex_reply_check = ::lumex::core::protocol::dsl::group_check_of<   \
        type_, typename lumex_row::raw_reply_type>;                           \
    LUMEX_PROTOCOL_DETAIL_GROUP_CHECKS ("row " id_text_, lumex_fields_check); \
    static_assert (                                                           \
        lumex_reply_check::no_owner::value,                                   \
        "LUMEX_PROTOCOL: the reply of the row " id_text_                      \
        " names the row's own type " id_text_ "_t (a layout of that name is " \
        "hidden inside the row): rename the layout or write it with its "     \
        "namespace (::my_namespace::" id_text_ "_t)");                        \
    static_assert (                                                           \
        lumex_reply_check::no_word::value,                                    \
        "LUMEX_PROTOCOL: the reply of the row " id_text_                      \
        " names a word of the table vocabulary (an option such as stream "    \
        "or timeout, level, unit), which hides a type of that name of your "  \
        "namespace: write the type with its namespace "                       \
        "(::my_namespace::stream) or rename it");                             \
    static_assert (                                                           \
        lumex_reply_check::all_replies::value,                                \
        "LUMEX_PROTOCOL: the reply of the row " id_text_                      \
        " is not a field, a layout or a reply kind (a type naming "           \
        "lumex_protocol_reply)");                                             \
    static_assert (LUMEX_PROTOCOL_DETAIL_NAME_COUNT (names_)                  \
                       == fields_type::count::value,                          \
                   "LUMEX_PROTOCOL: the row " id_text_                        \
                   " has a different number of field names than fields");     \
  };

// One `, typename Layer::id_t` per row, after a leading void (list_of); one
// client method per row, named by the bare identifier (the only place where it
// is not pasted or stringified: the reason for X_AS and the check). They take
// the identifier and ignore the rest, whatever its length, so that a row of
// the wrong shape is reported once, by the row macro.
#define LUMEX_PROTOCOL_DETAIL_RESOLVE(id_, ...) , typename LumexLayer::id_##_t
#define LUMEX_PROTOCOL_DETAIL_RESOLVE_AS(id_, ...)                            \
  , typename LumexLayer::id_##_t

#define LUMEX_PROTOCOL_DETAIL_METHOD_DECLARATION(name_, type_)                \
  template <typename... LumexArgs>                                            \
  auto name_ (LumexArgs &&...lumex_args)                                      \
      -> decltype (::lumex::core::protocol::dsl::invoke_row<type_> (          \
          std::declval<LumexClient &> (),                                     \
          std::forward<LumexArgs> (lumex_args)...))                           \
  {                                                                           \
    return ::lumex::core::protocol::dsl::invoke_row<type_> (                  \
        static_cast<LumexClient &> (*this),                                   \
        std::forward<LumexArgs> (lumex_args)...);                             \
  }
#define LUMEX_PROTOCOL_DETAIL_METHOD(id_, ...)                                \
  LUMEX_PROTOCOL_DETAIL_METHOD_DECLARATION (id_, id_##_t)
#define LUMEX_PROTOCOL_DETAIL_METHOD_AS(id_, ...)                             \
  LUMEX_PROTOCOL_DETAIL_METHOD_DECLARATION (id_, id_##_t)

// The row macros X and X_AS of a table.
#if LUMEX_PROTOCOL_PP_TRADITIONAL
// The traditional preprocessor of cl.exe passes a forwarded __VA_ARGS__ on as
// one argument, so a row cannot be counted before it is read: X and X_AS take
// their seven and eight parts, and the shape of a row is not checked.
#define LUMEX_PROTOCOL_DETAIL_ROW(id_, key_, desc_, fields_, names_, reply_,  \
                                  options_)                                   \
  LUMEX_PROTOCOL_DETAIL_ROW_BODY (                                            \
      id_##_t, id_, #id_, LUMEX_PROTOCOL_DETAIL_EXPANDED (id_), #id_, key_,   \
      desc_, fields_, names_, #names_,                                        \
      LUMEX_PROTOCOL_DETAIL_NAMES_EXPANDED (names_), reply_, options_)
#define LUMEX_PROTOCOL_DETAIL_ROW_AS(id_, spec_, key_, desc_, fields_,        \
                                     names_, reply_, options_)                \
  LUMEX_PROTOCOL_DETAIL_ROW_BODY (                                            \
      id_##_t, id_, #id_, LUMEX_PROTOCOL_DETAIL_EXPANDED (id_), spec_, key_,  \
      desc_, fields_, names_, #names_,                                        \
      LUMEX_PROTOCOL_DETAIL_NAMES_EXPANDED (names_), reply_, options_)
#else
// The shape of a row is checked first: X takes 7 parts and X_AS 8, each of
// the four groups in parentheses. A row of another shape declares its type
// and says so once, whatever its number of parts (a group of several
// elements needs its parentheses, or a part is missing). Only the identifier
// is a named parameter, so that it reaches the row as written (the guard
// compares it with its expansion) and a row of one part is not a macro error;
// the other parts are counted and forwarded inside the expansion macro, and
// the text of the row as written (`#__VA_ARGS__`) goes with them: the guard
// of the names group compares the names group in it with the expanded one.
#define LUMEX_PROTOCOL_DETAIL_GROUP_SHAPE(id_text_, what_, group_)            \
  static_assert (LUMEX_PROTOCOL_PP_IS_PAREN (group_),                         \
                 "LUMEX_PROTOCOL: the row " id_text_ ": the " what_           \
                 " group is not in parentheses (written: " #group_            \
                 "): write ( ... ) around it, a group may hold any number "   \
                 "of elements");

// 7 parts: X (id, key, desc, (fields), (names), (reply), (options)); the names
// group is the 4th part (index 3) of the 6 that follow the identifier.
#define LUMEX_PROTOCOL_DETAIL_ROW_SHAPE_1(parts_, type_, id_text_, expanded_, \
                                          rest_text_, id_, key_, desc_,       \
                                          fields_, names_, reply_, options_)  \
  LUMEX_PROTOCOL_DETAIL_GROUP_SHAPE (id_text_, "field", fields_)              \
  LUMEX_PROTOCOL_DETAIL_GROUP_SHAPE (id_text_, "field name", names_)          \
  LUMEX_PROTOCOL_DETAIL_GROUP_SHAPE (id_text_, "reply", reply_)               \
  LUMEX_PROTOCOL_DETAIL_GROUP_SHAPE (id_text_, "option", options_)            \
  LUMEX_PROTOCOL_DETAIL_ROW_BODY (                                            \
      type_, id_, id_text_, expanded_, id_text_, key_, desc_, fields_,        \
      names_, (::lumex::core::protocol::dsl::raw_part<3, 6> (rest_text_)),    \
      LUMEX_PROTOCOL_DETAIL_NAMES_EXPANDED (names_), reply_, options_)
// 8 parts: X_AS (id, spec, key, desc, (fields), (names), (reply), (options)).
#define LUMEX_PROTOCOL_DETAIL_ROW_AS_SHAPE_1(                                 \
    parts_, type_, id_text_, expanded_, rest_text_, id_, spec_, key_, desc_,  \
    fields_, names_, reply_, options_)                                        \
  LUMEX_PROTOCOL_DETAIL_GROUP_SHAPE (id_text_, "field", fields_)              \
  LUMEX_PROTOCOL_DETAIL_GROUP_SHAPE (id_text_, "field name", names_)          \
  LUMEX_PROTOCOL_DETAIL_GROUP_SHAPE (id_text_, "reply", reply_)               \
  LUMEX_PROTOCOL_DETAIL_GROUP_SHAPE (id_text_, "option", options_)            \
  LUMEX_PROTOCOL_DETAIL_ROW_BODY (                                            \
      type_, id_, id_text_, expanded_, spec_, key_, desc_, fields_, names_,   \
      (::lumex::core::protocol::dsl::raw_part<4, 7> (rest_text_)),            \
      LUMEX_PROTOCOL_DETAIL_NAMES_EXPANDED (names_), reply_, options_)

#define LUMEX_PROTOCOL_DETAIL_ROW_BAD(parts_, type_, id_text_, form_)         \
  struct type_                                                                \
  {                                                                           \
  };                                                                          \
  static_assert (                                                             \
      sizeof (type_) == 0,                                                    \
      "LUMEX_PROTOCOL: the row " id_text_                                     \
      " has " LUMEX_PROTOCOL_PP_STRINGIZE (                                   \
          parts_) " part(s); " form_                                          \
                  ": a group of several elements needs its parentheses");
#define LUMEX_PROTOCOL_DETAIL_ROW_SHAPE_0(parts_, type_, id_text_, ...)       \
  LUMEX_PROTOCOL_DETAIL_ROW_BAD (                                             \
      parts_, type_, id_text_,                                                \
      "a row is X (id, key, \"description\", (fields), (names), (reply), "    \
      "(options)), seven parts")
#define LUMEX_PROTOCOL_DETAIL_ROW_AS_SHAPE_0(parts_, type_, id_text_, ...)    \
  LUMEX_PROTOCOL_DETAIL_ROW_BAD (                                             \
      parts_, type_, id_text_,                                                \
      "a row is X_AS (id, \"specification name\", key, \"description\", "     \
      "(fields), (names), (reply), (options)), eight parts")

#define LUMEX_PROTOCOL_DETAIL_ROW(id_, ...)                                   \
  LUMEX_PROTOCOL_PP_EXPAND (LUMEX_PROTOCOL_PP_CAT (                           \
      LUMEX_PROTOCOL_DETAIL_ROW_SHAPE_,                                       \
      LUMEX_PROTOCOL_PP_CAT (LUMEX_PROTOCOL_PP_X_SHAPE_,                      \
                             LUMEX_PROTOCOL_PP_PARTS (id_, __VA_ARGS__))) (   \
      LUMEX_PROTOCOL_PP_PARTS (id_, __VA_ARGS__), id_##_t, #id_,              \
      LUMEX_PROTOCOL_DETAIL_EXPANDED (id_), #__VA_ARGS__, id_, __VA_ARGS__))
#define LUMEX_PROTOCOL_DETAIL_ROW_AS(id_, ...)                                \
  LUMEX_PROTOCOL_PP_EXPAND (LUMEX_PROTOCOL_PP_CAT (                           \
      LUMEX_PROTOCOL_DETAIL_ROW_AS_SHAPE_,                                    \
      LUMEX_PROTOCOL_PP_CAT (LUMEX_PROTOCOL_PP_XAS_SHAPE_,                    \
                             LUMEX_PROTOCOL_PP_PARTS (id_, __VA_ARGS__))) (   \
      LUMEX_PROTOCOL_PP_PARTS (id_, __VA_ARGS__), id_##_t, #id_,              \
      LUMEX_PROTOCOL_DETAIL_EXPANDED (id_), #__VA_ARGS__, id_, __VA_ARGS__))
#endif

#define LUMEX_PROTOCOL_DETAIL_LAYER(name_text_, type_, base_, framing_,       \
                                    header_, LIST_)                           \
  struct type_ : base_                                                        \
  {                                                                           \
    using framing_type = framing_;                                            \
    using header_type = header_;                                              \
    using base_protocol = base_;                                              \
    using lumex_vocabulary                                                    \
        = ::lumex::core::protocol::dsl::vocabulary_of<header_>::type;         \
    static LUMEX_CONSTEXPR char const *                                       \
    protocol_name () LUMEX_NOEXCEPT                                           \
    {                                                                         \
      return name_text_;                                                      \
    }                                                                         \
    LIST_ (LUMEX_PROTOCOL_DETAIL_ROW, LUMEX_PROTOCOL_DETAIL_ROW_AS)           \
    template <typename LumexLayer> struct lumex_resolve                       \
    {                                                                         \
      using type = typename ::lumex::core::protocol::dsl::append_unique<      \
          typename base_::template lumex_resolve<LumexLayer>::type,           \
          typename ::lumex::core::protocol::dsl::list_of<void LIST_ (         \
              LUMEX_PROTOCOL_DETAIL_RESOLVE,                                  \
              LUMEX_PROTOCOL_DETAIL_RESOLVE_AS)>::type>::type;                \
    };                                                                        \
    template <typename LumexClient>                                           \
    struct lumex_methods : base_::template lumex_methods<LumexClient>         \
    {                                                                         \
      LIST_ (LUMEX_PROTOCOL_DETAIL_METHOD, LUMEX_PROTOCOL_DETAIL_METHOD_AS)   \
    };                                                                        \
  }
/// @endcond

/**
 * @brief Defines protocol `name_`: a struct with the command type of every
 * row of `LIST_`, the codec and header types, and the client mixin.
 * @param name_ The protocol type (`protocol_name ()` is its spelling).
 * @param framing_ The wire of the layer, stored as `framing_type`: a codec of
 * `core/framing` that its default options construct, or a wire struct
 * (`using codec_type`, `static make_codec ()`, optionally `report_id ()` and
 * `out_of_band (endpoint)`), which `connect<P>`, `async_discover<P>` and the
 * device simulator of the transport read; any other type (a tag) names no
 * wire. This module does not read it.
 * @param header_ The message header type (stored as `header_type`).
 * @param LIST_ The row list macro `LIST_ (X, X_AS)`.
 */
#define LUMEX_PROTOCOL_DEFINE(name_, framing_, header_, LIST_)                \
  struct name_                                                                \
  {                                                                           \
    using lumex_protocol_kind = ::lumex::core::protocol::dsl::protocol_tag;   \
    using framing_type = framing_;                                            \
    using header_type = header_;                                              \
    using base_protocol = void;                                               \
    using lumex_vocabulary                                                    \
        = ::lumex::core::protocol::dsl::vocabulary_of<header_>::type;         \
    static LUMEX_CONSTEXPR char const *                                       \
    protocol_name () LUMEX_NOEXCEPT                                           \
    {                                                                         \
      return #name_;                                                          \
    }                                                                         \
    LIST_ (LUMEX_PROTOCOL_DETAIL_ROW, LUMEX_PROTOCOL_DETAIL_ROW_AS)           \
    template <typename LumexLayer> struct lumex_resolve                       \
    {                                                                         \
      using type =                                                            \
          typename ::lumex::core::protocol::dsl::list_of<void LIST_ (         \
              LUMEX_PROTOCOL_DETAIL_RESOLVE,                                  \
              LUMEX_PROTOCOL_DETAIL_RESOLVE_AS)>::type;                       \
    };                                                                        \
    template <typename LumexClient> struct lumex_methods                      \
    {                                                                         \
      LIST_ (LUMEX_PROTOCOL_DETAIL_METHOD, LUMEX_PROTOCOL_DETAIL_METHOD_AS)   \
    };                                                                        \
  }

/**
 * @brief Defines layer `name_` of protocol `base_` (family, device, model,
 * firmware range): the rows of `LIST_` replace the rows of the base with the
 * same identifier and add the others.
 * @details The layer derives from `base_`, so a row it does not override is
 * the base's type (`name_::PING_t` is `base_::PING_t`). The codec and header
 * types are those of the base.
 */
#define LUMEX_PROTOCOL_EXTEND(name_, base_, LIST_)                            \
  LUMEX_PROTOCOL_DETAIL_LAYER (#name_, name_, base_, base_::framing_type,     \
                               base_::header_type, LIST_)

/// @brief `LUMEX_PROTOCOL_EXTEND` with another wire (see
/// `LUMEX_PROTOCOL_DEFINE`) and header type (the same commands over another
/// encoding).
#define LUMEX_PROTOCOL_EXTEND_FRAMED(name_, base_, framing_, header_, LIST_)  \
  LUMEX_PROTOCOL_DETAIL_LAYER (#name_, name_, base_, framing_, header_, LIST_)

/**
 * @brief Declares layout `name_`: a named group of fields, written once and
 * used as a field or a reply in any row (`(name_)`).
 * @param name_ The layout type.
 * @param fields_ `(field, ...)`: any number of fields.
 * @param names_ `(name, ...)`: one name per field, each an identifier, or
 * `(identifier, "specification name")` for a name that is a platform macro or
 * a C++ keyword (`major`, `IN`, `delete`): the accessor is the identifier,
 * `field_names ()` and the descriptions say the string.
 * @details The value of the layout (`field::layout_value_t<name_>`, the
 * value of a field, a reply or a row that names the layout) is the record of
 * its fields with one accessor pair per name: `value.name ()`, which is the
 * same object as `field::get<I> (value)`. The record converts to the value
 * implicitly, and `==`, `visit_fields` and `describe` work on it as on the
 * record. A name that is a member of the record (`size`) hides it in the
 * value; the library reads the field count through `field::record_size`. A
 * group holds up to 60 names.
 */
#define LUMEX_PROTOCOL_LAYOUT(name_, fields_, names_)                         \
  struct name_                                                                \
  {                                                                           \
    struct lumex_row : ::lumex::core::protocol::dsl::vocabulary               \
    {                                                                         \
      using raw_fields_type                                                   \
          = ::lumex::core::protocol::dsl::type_list<LUMEX_PP_UNWRAP fields_>; \
      using fields_type = ::lumex::core::protocol::dsl::canonical_of_list<    \
          raw_fields_type>::type;                                             \
    };                                                                        \
    using lumex_protocol_field = ::lumex::core::protocol::field::field_tag;   \
    using lumex_protocol_layout = ::lumex::core::protocol::dsl::layout_tag;   \
    using fields_type = lumex_row::fields_type;                               \
    using lumex_field_impl                                                    \
        = ::lumex::core::protocol::field::layout_impl_t<name_>;               \
    static LUMEX_CONSTEXPR char const *                                       \
    layout_name () LUMEX_NOEXCEPT                                             \
    {                                                                         \
      return #name_;                                                          \
    }                                                                         \
    LUMEX_PROTOCOL_DETAIL_NAMES_LIMIT ("layout " #name_, names_)              \
    LUMEX_PROTOCOL_DETAIL_NAMES_GUARD (                                       \
        "layout " #name_, #names_,                                            \
        LUMEX_PROTOCOL_DETAIL_NAMES_EXPANDED (names_));                       \
    LUMEX_PROTOCOL_PP_EACH (LUMEX_PROTOCOL_DETAIL_NAME_CHECK,                 \
                            "layout " #name_, LUMEX_PP_UNWRAP names_)         \
    LUMEX_PROTOCOL_DETAIL_NAMES (names_)                                      \
    LUMEX_PROTOCOL_DETAIL_NAMED_VALUE (lumex_value,                           \
                                       using lumex_layout = name_;            \
                                       , names_);                             \
    using lumex_fields_check = ::lumex::core::protocol::dsl::group_check_of<  \
        name_, lumex_row::raw_fields_type>;                                   \
    LUMEX_PROTOCOL_DETAIL_GROUP_CHECKS ("layout " #name_,                     \
                                        lumex_fields_check);                  \
    static_assert (LUMEX_PROTOCOL_DETAIL_NAME_COUNT (names_)                  \
                       == fields_type::count::value,                          \
                   "LUMEX_PROTOCOL: the layout " #name_                       \
                   " has a different number of field names than fields");     \
  }

#endif // !LUMEX_CORE_PROTOCOL_DSL_DEFINE_HPP
