// The collision guard of the protocol tables (lumex/core/protocol/dsl/
// LumexProtocolPlatformMacros.hpp): the list of platform macro names is
// sorted (the binary search depends on it), every listed name is found, the
// names the design names are listed, and ordinary row identifiers pass. The
// failing side (a table row DELETE without X_AS) is in
// cmake.protocol_compile_checks.

#include <cstddef>
#include <cstring>
#include <string>

#include <gtest/gtest.h>

#include "lumex/core/protocol/LumexProtocol"
#include "lumex/tests/core/protocol/LumexProtocolTestTables.hpp"

namespace
{
namespace dsl = lumex::core::protocol::dsl;

// A valid list passes the standalone check, at namespace scope.
LUMEX_PROTOCOL_CHECK_IDENTIFIERS (WIDGET_ROWS);
LUMEX_PROTOCOL_CHECK_IDENTIFIERS (LARGE_ROWS);

struct holder
{
  // And at class scope.
  LUMEX_PROTOCOL_CHECK_IDENTIFIERS (WIDGET_V2_ROWS);
};
} // namespace

TEST (LumexProtocolPlatformMacrosTest,
      GivenTheList_WhenRead_ThenItIsStrictlySortedByByteValue)
{
  ASSERT_GT (dsl::platform_macro_count (), 100u);
  for (std::size_t index = 1; index < dsl::platform_macro_count (); ++index)
    EXPECT_LT (std::strcmp (dsl::platform_macro_name (index - 1),
                            dsl::platform_macro_name (index)),
               0)
        << dsl::platform_macro_name (index - 1) << " / "
        << dsl::platform_macro_name (index);
}

TEST (LumexProtocolPlatformMacrosTest,
      GivenEveryListedName_WhenChecked_ThenItIsFound)
{
  for (std::size_t index = 0; index < dsl::platform_macro_count (); ++index)
    EXPECT_TRUE (
        dsl::is_platform_macro_name (dsl::platform_macro_name (index)))
        << dsl::platform_macro_name (index);
}

TEST (LumexProtocolPlatformMacrosTest,
      GivenTheNamesOfTheDesign_WhenChecked_ThenEveryOneIsRejected)
{
  char const *const names[]
      = { "ERROR", "DELETE", "IN",    "OUT",   "OPTIONAL", "interface",
          "min",   "max",    "near",  "far",   "TRUE",     "FALSE",
          "ECHO",  "major",  "minor", "small", "VOID",     "CONST" };
  for (char const *name : names)
    EXPECT_TRUE (dsl::is_platform_macro_name (name)) << name;
}

TEST (LumexProtocolPlatformMacrosTest,
      GivenOrdinaryIdentifiers_WhenChecked_ThenTheyAreAccepted)
{
  char const *const names[]
      = { "PING",    "ERASE_LOG", "DELETE_RECORD", "DELET",
          "DELETEX", "Delete",    "delete_",       "MINIMUM",
          "error",   "",          "zzzzzzz",       "AAAAAAA",
          "_",       "CMD_099" };
  for (char const *name : names)
    EXPECT_FALSE (dsl::is_platform_macro_name (name)) << name;
}

TEST (LumexProtocolPlatformMacrosTest,
      GivenTheCheck_WhenUsedInAStaticAssert_ThenItIsAConstantExpression)
{
  static_assert (dsl::is_platform_macro_name ("DELETE"), "DELETE is listed");
  static_assert (!dsl::is_platform_macro_name ("ERASE_LOG"),
                 "ERASE_LOG is not");
  SUCCEED ();
}

TEST (
    LumexProtocolPlatformMacrosTest,
    GivenTheNamesTheValueTypesMakeForThemselves_WhenChecked_ThenTheyAreReserved)
{
  static_assert (dsl::is_reserved_member_name ("lumex_layout"), "layout");
  static_assert (dsl::is_reserved_member_name ("lumex_value"), "value");
  static_assert (dsl::is_reserved_member_name ("lumex_command"), "command");
  static_assert (dsl::is_reserved_member_name ("lumex_request_value"),
                 "request value");
  static_assert (dsl::is_reserved_member_name ("LumexRecord"), "record");
  char const *const names[] = { "lumex_layouts", "lumex_", "LumexRecords",
                                "lumexrecord",   "layout", "value",
                                "command",       "",       "lumex_valu" };
  for (char const *name : names)
    EXPECT_FALSE (dsl::is_reserved_member_name (name)) << name;
}

TEST (LumexProtocolPlatformMacrosTest,
      GivenTheStringizedForms_WhenChecked_ThenOnlyAQuotedNameIsQuoted)
{
  static_assert (dsl::is_quoted_text ("\"mode\""), "a string");
  static_assert (!dsl::is_quoted_text ("mode"), "an identifier");
  static_assert (!dsl::is_quoted_text (""), "nothing");
  static_assert (!dsl::is_quoted_text ("(mode_, \"mode\")"), "an escape");
  SUCCEED ();
}

TEST (LumexProtocolPlatformMacrosTest,
      GivenTwoTexts_WhenComparedButForBlanks_ThenOnlyBlanksMayDiffer)
{
  static_assert (dsl::same_text_but_blanks ("(a, b)", "(a,b)"), "blanks");
  static_assert (dsl::same_text_but_blanks ("(a,  b )", "( a,b)"), "blanks");
  static_assert (!dsl::same_text_but_blanks ("(a, b)", "(a, c)"), "a letter");
  static_assert (!dsl::same_text_but_blanks ("(a, b)", "(ab)"),
                 "a comma is no blank");
  static_assert (!dsl::same_text_but_blanks ("(a, b)", "(a, b, c)"), "longer");
  static_assert (!dsl::same_text_but_blanks ("(5)", "(LEVEL)"), "expanded");
  SUCCEED ();
}

// The text of a row as the preprocessor stringizes it before any macro in it
// is expanded, and the part of it the guard of the names compares: found by
// the commas outside brackets, strings and character literals.
// The part of the raw text, `Parts` of them, is clean (the text has the shape)
// and is `expected` but for blanks. An unclean part is taken as the same by
// same_text_but_blanks, so the shape is asserted on its own.
#define LUMEX_TEST_PART(index, parts, raw, expected, what)                    \
  static_assert (dsl::raw_part<index, parts> (raw).clean, what ": clean");    \
  static_assert (dsl::same_text_but_blanks (                                  \
                     dsl::raw_part<index, parts> (raw), expected),            \
                 what ": text")
#define LUMEX_TEST_REPEAT_10(x) x x x x x x x x x x
#define LUMEX_TEST_REPEAT_100(x)                                              \
  LUMEX_TEST_REPEAT_10 (LUMEX_TEST_REPEAT_10 (x))

TEST (
    LumexProtocolPlatformMacrosTest,
    GivenTheRawTextOfARow_WhenThePartOfTheNamesIsAsked_ThenItIsTheGroupAtItsIndex)
{
  LUMEX_TEST_PART (3, 6, "0x01, \"Set\", (u8_<>), (a, b), (), ()", "(a, b)",
                   "plain");
  LUMEX_TEST_PART (4, 7, "\"SPEC\", 0x01, \"x\", (u8_<>), (c, d), (), ()",
                   "(c,d)", "X_AS");
  LUMEX_TEST_PART (0, 6, "(k), \"Set\", (u8_<>), (a, b), (), ()", "(k)",
                   "the first part");
  LUMEX_TEST_PART (5, 6, "(k), \"Set\", (u8_<>), (a, b), (), (idempotent)",
                   "(idempotent)", "the last part");
  SUCCEED ();
}

TEST (
    LumexProtocolPlatformMacrosTest,
    GivenCommasInStringsCharactersAndBrackets_WhenThePartIsAsked_ThenTheyDoNotSplit)
{
  // A comma and a bracket in the description.
  LUMEX_TEST_PART (3, 6, "0x01, \"Set, (the\", (u8_<>), (a, b), (), ()",
                   "(a, b)", "string");
  // An escaped quote and a backslash in it.
  LUMEX_TEST_PART (3, 6, "0x01, \"a \\\" , (\", (u8_<>), (a), (), ()", "(a)",
                   "escaped quote");
  LUMEX_TEST_PART (3, 6, "0x01, \"a\\\\\", (u8_<>), (a), (), ()", "(a)",
                   "escaped backslash");
  // A character literal that is a comma or a quote.
  LUMEX_TEST_PART (3, 6, "',', \"x\", (u8_<>), (a), (), ()", "(a)",
                   "comma literal");
  LUMEX_TEST_PART (3, 6, "'\\'', \"x\", (u8_<>), (a), (), ()", "(a)",
                   "quote literal");
  LUMEX_TEST_PART (3, 6, "'\"', \"x\", (u8_<>), (a), (), ()", "(a)",
                   "double quote literal");
  // A digit separator is no literal.
  LUMEX_TEST_PART (3, 6, "0x1'00, \"x\", (u8_<>), (a), (), ()", "(a)",
                   "digit separator");
  // Commas and brackets of any kind in the groups.
  LUMEX_TEST_PART (3, 6,
                   "0x01, \"x\", (std::pair<int, int>, u8_<>), "
                   "((major_, \"major\"), [b]), (), ()",
                   "((major_, \"major\"), [b])", "nested");
  SUCCEED ();
}

TEST (LumexProtocolPlatformMacrosTest,
      GivenARowThatIsNotOfTheShape_WhenThePartIsAsked_ThenItIsNotClean)
{
  // Too few and too many parts.
  static_assert (!dsl::raw_part<3, 6> ("0x01, \"x\", (u8_<>), (a), ()").clean,
                 "five");
  static_assert (
      !dsl::raw_part<3, 6> ("0x01, \"x\", (u8_<>), (a), (), (), ()").clean,
      "seven");
  // The part is no group.
  static_assert (
      !dsl::raw_part<3, 6> ("0x01, \"x\", (u8_<>), a, (), ()").clean,
      "no parentheses");
  // A bracket or a string that is not closed.
  static_assert (
      !dsl::raw_part<3, 6> ("0x01, \"x\", (u8_<>), (a, (), ()").clean,
      "open bracket");
  static_assert (
      !dsl::raw_part<3, 6> ("0x01, \"x, (u8_<>), (a), (), ()").clean,
      "open string");
  // Nothing at all.
  static_assert (!dsl::raw_part<3, 6> ("").clean, "empty");
  // An unclean part is taken as the same (the shape check reports the row).
  static_assert (
      dsl::same_text_but_blanks (dsl::raw_part<3, 6> ("0x01, 5"), "(other)"),
      "unclean is not compared");
  // A clean part that differs is not the same.
  static_assert (
      !dsl::same_text_but_blanks (
          dsl::raw_part<3, 6> ("0x01, \"x\", (u8_<>), (a, b), (), ()"),
          "(a, 5)"),
      "differs");
  SUCCEED ();
}

TEST (LumexProtocolPlatformMacrosTest,
      GivenALongRow_WhenThePartIsAsked_ThenTheConstantExpressionDoesNotRunOut)
{
  // About 1200 and 6000 characters before the names group.
  LUMEX_TEST_PART (
      3, 6,
      "0x01, \"x\", (" LUMEX_TEST_REPEAT_100 ("u8_<>, ") "u8_<>), "
                                                         "(a, b), (), ()",
      "(a, b)", "long");
  LUMEX_TEST_PART (
      3, 6,
      "0x01, \"x\", (" LUMEX_TEST_REPEAT_100 (
          LUMEX_TEST_REPEAT_10 ("u8_<>, ")) "u8_<>), (a, b), (), ()",
      "(a, b)", "very long");
  SUCCEED ();
}
