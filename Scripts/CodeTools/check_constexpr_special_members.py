#!/usr/bin/env python3
"""Check constexpr and consteval spellings on constructors and destructors.

LumexKeywords.hpp selects the specifier for each C++ standard. Constructors,
destructors, virtual destructors and their defaulted forms have distinct
macros. An immediate constructor uses `LUMEX_CONSTEVAL`. A constructor whose
body requires C++14 may use `LUMEX_CONSTEXPR_CXX14`.

The scanner blanks comments and literals and treats each preprocessor
directive separately. An unqualified member belongs to the enclosing class.
An out-of-line member repeats the class name, as in `box<T>::box`. In a
macro body the class name can be a parameter. The scanner recognizes
`= default` after the parameter list and exception specification, and
virtual destructors marked with `virtual`, `override` or `final`. It does
not resolve inherited virtual functions or expand macros.

Not scanned: lumex/tests, lumex/examples and any 3rdparty directory. The CMake
test covers all modules. Use --skip to narrow a local check.

Usage (from LumexLib/):
  python Scripts/CodeTools/check_constexpr_special_members.py
  python Scripts/CodeTools/check_constexpr_special_members.py --check \\
      --skip lumex/core/string --skip lumex/core/span
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path
from typing import Iterator, List, NamedTuple, Optional, Tuple

SUFFIXES = {".hpp", ".h", ".inl", ".cpp"}
SKIPPED_TOP_DIRS = {"tests", "examples"}
SKIPPED_DIR_NAMES = {"3rdparty"}

HEX_DIGITS = frozenset("0123456789abcdefABCDEF")
RAW = "constexpr"
FUNCTION_MACROS = {
    "LUMEX_CONSTEXPR",
    "LUMEX_CONSTEXPR_FUNCTION",
    "LUMEX_CONSTEXPR_VIRTUAL_FUNCTION",
    "LUMEX_CONSTEVAL_FUNCTION",
}
PLAIN_SPECIFIERS = {"explicit", "inline", "virtual", "friend", "__forceinline",
                    "__inline", "__inline__"}
MEMBER_MACROS = {
    "LUMEX_CONSTEXPR_CTOR",
    "LUMEX_CONSTEXPR_DEFAULTED_CTOR",
    "LUMEX_CONSTEXPR_DTOR",
    "LUMEX_CONSTEXPR_DEFAULTED_DTOR",
    "LUMEX_CONSTEXPR_VIRTUAL_DTOR",
    "LUMEX_CONSTEXPR_DEFAULTED_VIRTUAL_DTOR",
}
CTOR_ONLY = {"LUMEX_CONSTEXPR_CXX14", "LUMEX_CONSTEVAL"}
TRIGGERS = {RAW, "consteval"} | FUNCTION_MACROS | MEMBER_MACROS | CTOR_ONLY
NOT_A_NAME = {"operator", "decltype", "sizeof", "alignof", "alignas", "typeof",
              "int", "char", "short", "long", "unsigned", "signed", "float",
              "double", "bool", "void", "wchar_t", "char8_t", "char16_t",
              "char32_t", "auto"}
MACRO_NAME = re.compile(r"^[A-Z][A-Z0-9]*(_[A-Z0-9]+)+$")
IDENTIFIER = re.compile(r"[A-Za-z_]\w*")
TOKEN = re.compile(r"[A-Za-z_]\w*|::|\[\[|\]\]|\S")


def default_root() -> Path:
    return Path(__file__).resolve().parents[2] / "lumex"


def iter_sources(root: Path) -> Iterator[Path]:
    for path in sorted(root.rglob("*")):
        if not path.is_file() or path.suffix not in SUFFIXES:
            continue
        relative = path.relative_to(root)
        if relative.parts and relative.parts[0] in SKIPPED_TOP_DIRS:
            continue
        if SKIPPED_DIR_NAMES.intersection(relative.parts):
            continue
        yield path


def is_digit_separator(text: str, i: int) -> bool:
    """True for the quote in 1'000 or 0x1'F, not in u8'a' or x'a'."""
    if text[i + 1:i + 2] not in HEX_DIGITS or text[i - 1:i] not in HEX_DIGITS:
        return False
    start = i
    while start > 0 and (text[start - 1].isalnum() or text[start - 1] in "_'."):
        start -= 1
    return text[start].isdigit() or (text[start] == "." and start + 1 < i)


def blank_comments_and_literals(text: str) -> str:
    """Replace comments and literals by spaces, keeping every newline."""
    out: List[str] = []
    i = 0
    size = len(text)

    def blank(chunk: str) -> str:
        return "".join(c if c == "\n" else " " for c in chunk)

    while i < size:
        c = text[i]
        two = text[i:i + 2]
        if two == "//":
            j = i
            while j < size and text[j] != "\n":
                # a backslash before the newline continues the comment
                if text[j] == "\\" and text[j + 1:j + 2] == "\n":
                    j += 1
                elif text[j] == "\\" and text[j + 1:j + 3] == "\r\n":
                    j += 2
                j += 1
            out.append(blank(text[i:j]))
            i = j
        elif two == "/*":
            j = text.find("*/", i + 2)
            j = size if j < 0 else j + 2
            out.append(blank(text[i:j]))
            i = j
        elif c == '"' and i > 0 and text[i - 1] == "R":
            # raw string: R"delim( ... )delim" (the R is already in out)
            m = re.match(r'"([^()\ ]{0,16})\(', text[i:i + 20])
            if m:
                closing = ")" + m.group(1) + '"'
                j = text.find(closing, i + m.end())
                j = size if j < 0 else j + len(closing)
            else:
                j = i + 1
            out.append(blank(text[i:j]))
            i = j
        elif c == '"' or c == "'":
            if c == "'" and is_digit_separator(text, i):
                # a digit separator (1'000) is not a literal
                out.append(c)
                i += 1
                continue
            j = i + 1
            while j < size and text[j] != c and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            j = min(j + 1, size)
            out.append(blank(text[i:j]))
            i = j
        else:
            out.append(c)
            i += 1
    return "".join(out)


Token = Tuple[str, int]


def segments(text: str) -> List[List[Token]]:
    """Tokens of the code, and one more list per preprocessor directive."""
    code: List[Token] = []
    result: List[List[Token]] = [code]
    lines = text.split("\n")
    number = 0
    while number < len(lines):
        line = lines[number]
        first = number + 1
        if line.lstrip().startswith("#"):
            directive = line
            while directive.rstrip().endswith("\\") and number + 1 < len(lines):
                number += 1
                directive = directive.rstrip()[:-1] + "\n" + lines[number]
            tokens = [(m.group(0), first + directive.count("\n", 0, m.start()))
                      for m in TOKEN.finditer(directive)]
            if tokens and tokens[0][0] == "#":
                tokens = tokens[1:]
            result.append(tokens)
        else:
            code.extend((m.group(0), first) for m in TOKEN.finditer(line))
        number += 1
    return result


def skip_balanced(tokens: List[Token], i: int, open_: str, close: str) -> int:
    """tokens[i] is `open_`: the index after its matching `close`."""
    depth = 0
    while i < len(tokens):
        word = tokens[i][0]
        if word == open_:
            depth += 1
        elif word == close:
            depth -= 1
            if depth == 0:
                return i + 1
        i += 1
    return i


class ClassScope(NamedTuple):
    name: str
    derived: bool


def class_scope(tokens: List[Token], i: int) -> Optional[ClassScope]:
    """Read a class head, excluding template parameters and forward declarations."""
    n = len(tokens)
    while i < n:
        word = tokens[i][0]
        if word == "[[":
            i = skip_balanced(tokens, i, "[[", "]]")
        elif word in ("alignas", "__attribute__", "__declspec") or (
                MACRO_NAME.match(word) and i + 1 < n
                and tokens[i + 1][0] not in ("{", ":", "::", "<", "final")):
            i += 1
            if i < n and tokens[i][0] == "(":
                i = skip_balanced(tokens, i, "(", ")")
        else:
            break
    # A nested class can be defined as outer<T>::inner outside its parent.
    # Its constructors use just the final component of the class head.
    while True:
        if i >= n or not IDENTIFIER.fullmatch(tokens[i][0]):
            return None
        name = tokens[i][0]
        i += 1
        if i < n and tokens[i][0] == "<":
            i = skip_balanced(tokens, i, "<", ">")
        if i >= n or tokens[i][0] != "::":
            break
        i += 1
        if i < n and tokens[i][0] == "template":
            i += 1
    if i < n and tokens[i][0] == "final":
        i += 1
    if i < n and tokens[i][0] in ("{", ":"):
        return ClassScope(name, tokens[i][0] == ":")
    return None


def triggers(tokens: List[Token]) -> Iterator[Tuple[int, Optional[ClassScope]]]:
    """Keep a parenthesized variable of class type out of the constructor check."""
    stack: List[Optional[ClassScope]] = [None]
    pending = None
    for i, (word, _) in enumerate(tokens):
        if word in ("struct", "class", "union"):
            pending = class_scope(tokens, i + 1) or pending
        elif word == "{":
            stack.append(pending)
            pending = None
        elif word == "}" and len(stack) > 1:
            stack.pop()
        elif word in TRIGGERS:
            yield i, stack[-1]


class Member(NamedTuple):
    kind: str
    defaulted: bool
    virtual: Optional[bool]

    def macro(self) -> str:
        prefix = "LUMEX_CONSTEXPR_"
        if self.defaulted:
            prefix += "DEFAULTED_"
        if self.virtual:
            prefix += "VIRTUAL_"
        return prefix + ("DTOR" if self.kind == "destructor" else "CTOR")


def special_member_after(tokens: List[Token], index: int,
                         scope: Optional[ClassScope], directive: bool) -> Optional[Member]:
    """Identify the declarator and the suffix that selects its keyword macro."""
    n = len(tokens)
    i = index + 1
    virtual = False
    while i < n:
        word = tokens[i][0]
        if word in PLAIN_SPECIFIERS:
            virtual |= word == "virtual"
            i += 1
            if word == "explicit" and i < n and tokens[i][0] == "(":
                i = skip_balanced(tokens, i, "(", ")")
        elif word == "[[":
            i = skip_balanced(tokens, i, "[[", "]]")
        elif word in ("__attribute__", "__declspec", "alignas"):
            i += 1
            if i < n and tokens[i][0] == "(":
                i = skip_balanced(tokens, i, "(", ")")
        elif (MACRO_NAME.match(word) and not (scope and word == scope.name)
              and not (i + 1 < n and tokens[i + 1][0] == "::")):
            i += 1
            if i < n and tokens[i][0] == "(":
                i = skip_balanced(tokens, i, "(", ")")
        else:
            break
    destructor = i < n and tokens[i][0] == "~"
    if destructor:
        i += 1
    parts: List[str] = []
    while i < n:
        word = tokens[i][0]
        if not IDENTIFIER.fullmatch(word) or word in NOT_A_NAME:
            return None
        parts.append(word)
        i += 1
        if i < n and tokens[i][0] == "<":
            i = skip_balanced(tokens, i, "<", ">")
        if i < n and tokens[i][0] == "::":
            i += 1
            if i < n and tokens[i][0] == "~":
                destructor = True
                i += 1
            continue
        break
    if not parts or i >= n or tokens[i][0] != "(":
        return None
    if i + 1 < n and tokens[i + 1][0] in ("*", "&", "&&"):
        # `constexpr Type (*pointer) (int)`: a declarator, not a member
        return None
    if (i + 3 < n and IDENTIFIER.fullmatch(tokens[i + 1][0])
            and tokens[i + 2][0] == ")" and tokens[i + 3][0] == "("):
        # `constexpr int (max) ()`: a function name in parentheses
        return None
    qualified = len(parts) > 1
    if qualified:
        if parts[-1] != parts[-2]:
            return None
    elif not directive and (not scope or parts[0] != scope.name):
        return None

    # Parameter defaults and expressions inside noexcept(...) can themselves
    # contain assignments. Only an equals sign in the suffix selects a default.
    i = skip_balanced(tokens, i, "(", ")")
    while i < n and tokens[i][0] not in ("{", "}", ";", ":", "="):
        word = tokens[i][0]
        if word == "(":
            i = skip_balanced(tokens, i, "(", ")")
        else:
            virtual |= word in ("override", "final")
            i += 1
    defaulted = i + 1 < n and tokens[i][0] == "=" and tokens[i + 1][0] == "default"
    if not destructor:
        return Member("constructor", defaulted, False)

    # The virtual keyword may precede the macro. A derived class may also
    # override a virtual destructor without writing any virtual specifier.
    i = index - 1
    while i >= 0 and tokens[i][0] not in ("{", "}", ";", ":"):
        virtual |= tokens[i][0] == "virtual"
        i -= 1
    if virtual:
        return Member("destructor", defaulted, True)
    known = scope and not scope.derived and not qualified
    return Member("destructor", defaulted, False if known else None)


def findings(text: str) -> List[Tuple[int, str, Member]]:
    """Report each misspelled member at the line of its specifier."""
    found: List[Tuple[int, str, Member]] = []
    for number, tokens in enumerate(segments(blank_comments_and_literals(text))):
        for index, scope in triggers(tokens):
            word, line = tokens[index]
            member = special_member_after(tokens, index, scope, number != 0)
            if not member:
                continue
            if member.kind == "constructor" and word in CTOR_ONLY and not member.defaulted:
                continue
            if word == member.macro():
                continue
            if member.virtual is None and word == member._replace(virtual=True).macro():
                continue
            found.append((line, word, member))
    return found


def skipped(relative: str, skip: List[str]) -> bool:
    return any(relative == s or relative.startswith(s.rstrip("/") + "/")
               for s in skip)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--dir", type=Path, default=default_root())
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--skip", action="append", default=[],
                        help="directory to omit, relative to the "
                             "parent of --dir (lumex/core/string)")
    args = parser.parse_args()

    total = 0
    for path in iter_sources(args.dir):
        relative = path.relative_to(args.dir.parent).as_posix()
        if skipped(relative, args.skip):
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        for line, word, member in findings(text):
            total += 1
            kind = member.kind
            if word == "consteval" and kind == "constructor" and not member.defaulted:
                advice = "use LUMEX_CONSTEVAL to retain immediate evaluation"
            elif kind == "destructor" and word in ("LUMEX_CONSTEVAL", "consteval"):
                advice = "a destructor cannot be consteval"
            else:
                advice = "use " + member.macro()
            print("%s:%d: %s on a %s: %s" % (relative, line, word, kind,
                                             advice))
    print("%d hand-written constexpr special member(s)" % total)
    return 1 if args.check and total else 0


if __name__ == "__main__":
    sys.exit(main())
