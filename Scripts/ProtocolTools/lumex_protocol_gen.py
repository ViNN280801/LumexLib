#!/usr/bin/env python3
# lumex_protocol_gen.py - protocol tables of LumexLib from a JSON or XML description.
#
# Copyright (c) 2026 Vladislav Semykin <vladislav.semykin@gmail.com>
# SPDX-License-Identifier: MIT
"""Writes the C++ table of a protocol (LUMEX_PROTOCOL_DEFINE and friends)
from a description in JSON or XML (schema version 1).

    lumex_protocol_gen.py DESCRIPTION -o HEADER [--check] [--lumex-include DIR]

DESCRIPTION is read by its extension (.json, .xml). The header is written only
when its text changes, so that a build does not recompile what did not change.
With --check nothing is written: the exit code is 0 when HEADER is what the
description gives and 1 when it is not (or does not exist).

Every error of a description is a line a compiler could print, all of them at
once, exit code 1, nothing written:

    lamp.protocol.json:41:52: error: rows[1].options: unknown member 'retry'
    (did you mean 'retries'?)

--lumex-include names the include directory of LumexLib (the one that holds
lumex/core/protocol/dsl/LumexProtocolPlatformMacros.hpp); without it the
script looks next to itself (a checkout, or share/lumex/tools of an
installed package). Without the header the platform macro check is skipped
with a warning (the C++ compiler still refuses such a name, with its own
message).

Python 3.8 or later, standard library only. A new input format is one reader:
a function from a file to the neutral model (Node values with positions),
registered in READERS by extension.
"""
import argparse
import difflib
import os
import re
import sys
import xml.parsers.expat

SCHEMA_VERSION = 1

# The most names the preprocessor of cl.exe (traditional mode) lets one group
# of a table hold; a larger group is refused here, with the file and the
# layout, instead of by the C++ compiler.
MAX_GROUP_NAMES = 60

# Limits of a description (documented in the README of the transport module).
# They keep a number inside what the C++ side holds: a 64-bit key, std::ratio
# of std::intmax_t, the sizes the library's own static_asserts allow.
MAX_DEPTH = 64  # nesting of objects and lists (JSON), of elements (XML)
MAX_DIGITS = 40  # digits of an integer in a description
MAX_TEXT_SIZE = 65536  # text_<N>
MAX_ARRAY_COUNT = 65536  # array_<T, N>
MAX_HEX_WIDTH = 16  # ascii_hex_<W>
MAX_DECIMAL_DIGITS = 18  # dec_text_<I, F>: I + F
MAX_RATIO = 10 ** 18  # numerator and denominator of a scale
MAX_FRAME_SIZE = 1048576  # max_frame_size of a codec
MAX_KEY_OFFSET = 65535
MAX_KEY_DIGITS = 16  # key_at_digits<O, D, R>
MAX_DELIMITER_BYTES = 16  # rx_delimiter, tx_suffix, rx_start
INT_LOW, INT_HIGH = -9223372036854775808, 18446744073709551615

# --- the vocabulary of the schema --------------------------------------------

# C++ keywords, alternative tokens included (the list of the C++ side:
# lumex/core/protocol/dsl/LumexProtocolPlatformMacros.hpp, keyword_table).
KEYWORDS = frozenset("""
alignas alignof and and_eq asm auto bitand bitor bool break case catch char
char16_t char32_t char8_t class co_await co_return co_yield compl concept
const const_cast consteval constexpr constinit continue decltype default
delete do double dynamic_cast else enum explicit export extern false float
for friend goto if inline int long mutable namespace new noexcept not not_eq
nullptr operator or or_eq private protected public register reinterpret_cast
requires return short signed sizeof static static_assert static_cast struct
switch template this thread_local throw true try typedef typeid typename
union unsigned using virtual void volatile wchar_t while xor xor_eq
""".split())

# The units of lumex::core::protocol::field::unit (LumexProtocolModifiers.hpp).
UNITS = (
    "counts_per_second", "percent", "volt", "millivolt", "microvolt", "ampere",
    "milliampere", "second", "millisecond", "minute", "hertz", "kilohertz",
    "degree_celsius", "kelvin", "millimeter", "micrometer", "nanometer",
    "milliliter", "microliter", "milliliter_per_minute",
    "microliter_per_minute", "bar", "kilopascal", "megapascal", "psi", "rpm",
    "absorbance", "milli_absorbance", "riu", "micro_riu", "count", "step")

# name -> (C++ field type, bits, signed, floating).
SCALARS = {}
for _bits in (8, 16, 24, 32, 64):
    for _sign, _letter in ((False, "u"), (True, "i")):
        if _bits == 8:
            SCALARS["%s8" % _letter] = ("%s8_" % _letter, 8, _sign, False)
        else:
            for _order in ("le", "be"):
                SCALARS["%s%d_%s" % (_letter, _bits, _order)] = (
                    "%s%d_%s_" % (_letter, _bits, _order), _bits, _sign, False)
for _bits in (32, 64):
    for _order in ("le", "be"):
        SCALARS["f%d_%s" % (_bits, _order)] = (
            "f%d_%s_" % (_bits, _order), _bits, True, True)
SCALARS["char"] = ("char_", 8, False, False)
SCALARS["token"] = ("token_", 0, False, False)
NO_MODIFIER_SCALARS = ("char", "token")
OTHER_TYPES = ("text", "ascii_hex", "dec_text", "array")

# The storage types of an enumeration of the description.
ENUM_TYPES = {
    "u8": ("std::uint8_t", 0, 255), "u16": ("std::uint16_t", 0, 65535),
    "u32": ("std::uint32_t", 0, 4294967295),
    "u64": ("std::uint64_t", 0, 18446744073709551615),
    "i8": ("std::int8_t", -128, 127), "i16": ("std::int16_t", -32768, 32767),
    "i32": ("std::int32_t", -2147483648, 2147483647),
    "i64": ("std::int64_t", -9223372036854775808, 9223372036854775807),
    "int": ("int", -2147483648, 2147483647)}

LOG_LEVELS = ("trace", "debug", "info", "warning", "error", "off")
CORRELATIONS = ("by_key", "by_order", "by_reply_key", "custom")
REPLY_KINDS = {  # kind -> the names of its parts
    "ack_nak": ("ack", "nak"), "two_phase": ("ack", "completion"),
    "echo_set": ("type",), "echo_zero_on_error": ("type",),
    "state_instead_of_refusal": ("type",)}
WIRES = ("pipeline", "length_prefix", "slip", "cobs", "delimiter",
         "modbus_rtu", "cpp")
STAGES = ("prefix_char", "checksum", "ascii_hex")

# Names the generated table and the library use for themselves: the macros of
# LumexLib, the members of the value types (lumex_value, lumex_layout...) and
# the record base (LumexRecord).
RESERVED_LUMEX = ("reserved for LumexLib (a name starting with LUMEX_ or "
                  "lumex_, and LumexRecord)")
MACRO = "the name of a platform macro (windows.h, POSIX)"

IDENTIFIER = re.compile(r"[A-Za-z_][A-Za-z0-9_]*\Z")
INTEGER = re.compile(r"[+-]?(0[xX][0-9A-Fa-f]+|[0-9]+)\Z")
SCALE = re.compile(r"([0-9]{1,%d})/([0-9]{1,%d})\Z" % (MAX_DIGITS, MAX_DIGITS))


class DescriptionError(Exception):
    """A syntax error: (line, column, message); nothing else can be read."""

    def __init__(self, line, col, message):
        Exception.__init__(self, message)
        self.line = line
        self.col = col
        self.message = message


# --- the neutral model -------------------------------------------------------


class Node(object):
    """A value of the description and where it was written. value is a dict
    (member name -> Node), a list of Node, a str, an int, a float, a bool or
    None; keys maps the member names of a dict to their (line, col)."""

    __slots__ = ("value", "line", "col", "keys")

    def __init__(self, value, line, col, keys=None):
        self.value = value
        self.line = line
        self.col = col
        self.keys = keys if keys is not None else {}


# --- JSON reader -------------------------------------------------------------


class JsonReader(object):
    """A JSON parser that keeps the line and column of every value (the
    standard json module keeps none)."""

    NUMBER = re.compile(r"-?(0|[1-9][0-9]*)(\.[0-9]+)?([eE][+-]?[0-9]+)?")

    def __init__(self, text):
        self.text = text
        self.at = 0
        self.line = 1
        self.col = 1
        self.depth = 0

    def fail(self, message):
        raise DescriptionError(self.line, self.col, message)

    def peek(self):
        return self.text[self.at] if self.at < len(self.text) else ""

    def advance(self, count=1):
        for _ in range(count):
            if self.text[self.at] == "\n":
                self.line += 1
                self.col = 1
            else:
                self.col += 1
            self.at += 1

    def space(self):
        while self.peek() in (" ", "\t", "\r", "\n"):
            self.advance()

    def value(self):
        self.space()
        line, col = self.line, self.col
        c = self.peek()
        if c == "{" or c == "[":
            self.depth += 1
            if self.depth > MAX_DEPTH:
                raise DescriptionError(line, col, "nested more than %d levels"
                                       % MAX_DEPTH)
            node = self.object(line, col) if c == "{" else self.array(line, col)
            self.depth -= 1
            return node
        if c == '"':
            return Node(self.string(), line, col)
        for word, meaning in (("true", True), ("false", False), ("null", None)):
            if self.text.startswith(word, self.at):
                self.advance(len(word))
                return Node(meaning, line, col)
        match = self.NUMBER.match(self.text, self.at)
        if match:
            number = match.group(0)
            floating = match.group(2) or match.group(3)
            if not floating and len(number.lstrip("-")) > MAX_DIGITS:
                raise DescriptionError(line, col, "an integer of more than %d "
                                       "digits" % MAX_DIGITS)
            self.advance(len(number))
            return Node(float(number) if floating else int(number), line, col)
        self.fail("a value expected")

    def object(self, line, col):
        self.advance()
        out = {}
        keys = {}
        self.space()
        if self.peek() == "}":
            self.advance()
            return Node(out, line, col, keys)
        while True:
            self.space()
            if self.peek() != '"':
                self.fail("a member name in quotes expected")
            key_line, key_col = self.line, self.col
            key = self.string()
            self.space()
            if self.peek() != ":":
                self.fail("':' expected")
            self.advance()
            if key in out:
                raise DescriptionError(key_line, key_col,
                                       "member '%s' given twice" % key)
            keys[key] = (key_line, key_col)
            out[key] = self.value()
            self.space()
            if self.peek() == ",":
                self.advance()
                continue
            if self.peek() == "}":
                self.advance()
                return Node(out, line, col, keys)
            self.fail("',' or '}' expected")

    def array(self, line, col):
        self.advance()
        out = []
        self.space()
        if self.peek() == "]":
            self.advance()
            return Node(out, line, col)
        while True:
            out.append(self.value())
            self.space()
            if self.peek() == ",":
                self.advance()
                continue
            if self.peek() == "]":
                self.advance()
                return Node(out, line, col)
            self.fail("',' or ']' expected")

    def hex4(self, at):
        """The code unit of the \\uXXXX escape whose 'u' is at index at, or
        None."""
        digits = self.text[at + 1:at + 5]
        if re.match(r"[0-9A-Fa-f]{4}\Z", digits):
            return int(digits, 16)
        return None

    def unicode_escape(self, line, col):
        """The character of the \\uXXXX escape at the cursor (on the 'u'); a
        surrogate pair is one character, a lone surrogate an error."""
        unit = self.hex4(self.at)
        pair = None
        if 0xD800 <= unit <= 0xDBFF and self.text[self.at + 5:self.at + 7] \
                == "\\u":
            low = self.hex4(self.at + 6)
            if low is not None and 0xDC00 <= low <= 0xDFFF:
                pair = 0x10000 + ((unit - 0xD800) << 10) + (low - 0xDC00)
        if pair is None and 0xD800 <= unit <= 0xDFFF:
            raise DescriptionError(line, col, "a lone surrogate in a \\u "
                                   "escape (a character above U+FFFF is a "
                                   "pair of them)")
        self.advance(11 if pair is not None else 5)
        return chr(pair if pair is not None else unit)

    def string(self):
        self.advance()
        out = []
        simple = {'"': '"', "\\": "\\", "/": "/", "b": "\b", "f": "\f",
                  "n": "\n", "r": "\r", "t": "\t"}
        while True:
            c = self.peek()
            if c == "":
                self.fail("unterminated string")
            if c == '"':
                self.advance()
                return "".join(out)
            if c == "\n":
                self.fail("a line break inside a string")
            if c == "\\":
                line, col = self.line, self.col
                self.advance()
                e = self.peek()
                if e in simple:
                    out.append(simple[e])
                    self.advance()
                elif e == "u" and re.match(r"[0-9A-Fa-f]{4}\Z",
                                           self.text[self.at + 1:self.at + 5]):
                    out.append(self.unicode_escape(line, col))
                else:
                    self.fail("unknown escape '\\%s'" % e)
                continue
            out.append(c)
            self.advance()


def read_json(text):
    reader = JsonReader(text)
    root = reader.value()
    reader.space()
    if reader.peek():
        reader.fail("text after the end of the document")
    return root


# --- XML reader --------------------------------------------------------------

# The mapping of XML to the model is fixed here: an element is an object, its
# attributes are members (strings, typed by the checks), its child elements
# are members too, and the children listed below are lists.
XML_ARRAY_CHILDREN = {
    "protocol": {"enum": "enums", "layout": "layouts", "row": "rows",
                 "layer": "layers"},
    "layout": {"field": "fields"},
    "layer": {"row": "rows"},
    "options": {"cpp": "cpp", "model": "models"},
}
XML_ARRAY_ELEMENTS = ("request", "pipeline")  # the element is the list
XML_LIST_ATTRIBUTES = {("options", "firmware"), ("options", "accepted_in"),
                       ("options", "models"), ("key", "at"),
                       ("key", "at_digits"), ("dialogue", "layer_set"),
                       ("delimiter", "rx_delimiter"),
                       ("delimiter", "tx_suffix"), ("delimiter", "rx_start")}
XML_TEXT_ELEMENTS = ("cpp", "model")  # <cpp>text</cpp> is the string


class XmlElement(object):
    __slots__ = ("tag", "attrs", "children", "text", "line", "col")

    def __init__(self, tag, attrs, line, col):
        self.tag = tag
        self.attrs = attrs
        self.children = []
        self.text = []
        self.line = line
        self.col = col


def read_xml(text):
    stack = [XmlElement("#document", {}, 1, 1)]
    parser = xml.parsers.expat.ParserCreate()

    def start(tag, attrs):
        if len(stack) > MAX_DEPTH:
            raise DescriptionError(parser.CurrentLineNumber,
                                   parser.CurrentColumnNumber + 1,
                                   "nested more than %d levels" % MAX_DEPTH)
        stack.append(XmlElement(tag, attrs, parser.CurrentLineNumber,
                                parser.CurrentColumnNumber + 1))

    def doctype(*_ignored):
        # A DTD is no part of a description; entity declarations would let a
        # short file grow into gigabytes (expat of Python 3.7 has no limit).
        # The parser reports the end of the declaration: the report names its
        # start, found in the text.
        at = text.find("<!DOCTYPE")
        line = text.count("\n", 0, at) + 1
        raise DescriptionError(line, at - text.rfind("\n", 0, at),
                               "a DOCTYPE is not read (no entities, no DTD): "
                               "remove it")

    def end(_tag):
        done = stack.pop()
        stack[-1].children.append(done)

    def chars(data):
        stack[-1].text.append(data)

    parser.StartDoctypeDeclHandler = doctype
    parser.StartElementHandler = start
    parser.EndElementHandler = end
    parser.CharacterDataHandler = chars
    try:
        parser.Parse(text.encode("utf-8") if isinstance(text, str) else text,
                     True)
    except xml.parsers.expat.ExpatError as error:
        raise DescriptionError(error.lineno, error.offset + 1,
                               xml.parsers.expat.ErrorString(error.code))
    except LookupError:
        raise DescriptionError(1, 1, "the encoding of the XML declaration is "
                               "unknown (the description is UTF-8 text)")
    if not stack[0].children:
        raise DescriptionError(1, 1, "<protocol> expected")
    root = stack[0].children[0]
    if root.tag != "protocol":
        raise DescriptionError(root.line, root.col,
                               "<protocol> expected, not <%s>" % root.tag)
    return xml_node(root)


def xml_node(element):
    tag = element.tag
    line, col = element.line, element.col
    if tag in XML_ARRAY_ELEMENTS:
        return Node([xml_item(c) for c in element.children], line, col)
    text = "".join(element.text).strip()
    if tag in XML_TEXT_ELEMENTS and not element.attrs and not element.children:
        return Node(text, line, col)
    members = {}
    keys = {}
    for name, value in element.attrs.items():
        if (tag, name) in XML_LIST_ATTRIBUTES:
            members[name] = Node([Node(p, line, col) for p in value.split()],
                                 line, col)
        else:
            members[name] = Node(value, line, col)
        keys[name] = (line, col)
    arrays = XML_ARRAY_CHILDREN.get(tag, {})
    for child in element.children:
        if tag == "enum" and child.tag == "value":
            values = members.setdefault("values", Node({}, line, col))
            keys["values"] = (line, col)
            name = child.attrs.get("name", "")
            if name in values.value:
                raise DescriptionError(child.line, child.col,
                                       "value '%s' given twice" % name)
            values.value[name] = Node(child.attrs.get("value", ""),
                                      child.line, child.col)
            values.keys[name] = (child.line, child.col)
        elif child.tag in arrays:
            member = arrays[child.tag]
            members.setdefault(member, Node([], child.line, child.col))
            members[member].value.append(xml_node(child))
            keys.setdefault(member, (child.line, child.col))
        elif child.tag in members:
            raise DescriptionError(
                child.line, child.col,
                "<%s> given twice (or as an attribute too)" % child.tag)
        else:
            members[child.tag] = xml_node(child)
            keys[child.tag] = (child.line, child.col)
    return Node(members, line, col, keys)


def xml_item(element):
    """A stage of a pipeline: {name: members}, {name: value} for a single
    value="..." attribute, or a field of a request."""
    if element.tag == "field":
        return xml_node(element)
    if list(element.attrs) == ["value"] and not element.children:
        inner = Node(element.attrs["value"], element.line, element.col)
    else:
        inner = xml_node(element)
    return Node({element.tag: inner}, element.line, element.col,
                {element.tag: (element.line, element.col)})


READERS = {".json": read_json, ".xml": read_xml}


def read_description(path):
    extension = os.path.splitext(path)[1].lower()
    if extension not in READERS:
        raise DescriptionError(
            0, 0, "no reader for '%s' (known: %s)"
            % (extension or os.path.basename(path), ", ".join(sorted(READERS))))
    with open(path, "rb") as stream:
        raw = stream.read()
    try:
        text = raw.decode("utf-8-sig")
    except UnicodeDecodeError as error:
        raise DescriptionError(0, 0, "not UTF-8 text (%s)" % error.reason)
    return READERS[extension](text)


# --- the checks --------------------------------------------------------------


def close_match(word, choices):
    near = difflib.get_close_matches(word, list(choices), 1)
    return " (did you mean '%s'?)" % near[0] if near else ""


def cstr(text):
    """A C++ string literal of text (UTF-8 bytes above 0x7e as octal, a '?' as
    \\? so that no trigraph (??/ ??= ...) is formed)."""
    out = ['"']
    for byte in text.encode("utf-8"):
        c = chr(byte)
        if c == '"':
            out.append('\\"')
        elif c == "\\":
            out.append("\\\\")
        elif c == "\n":
            out.append("\\n")
        elif c == "\r":
            out.append("\\r")
        elif c == "\t":
            out.append("\\t")
        elif c == "?":
            out.append("\\?")
        elif 0x20 <= byte < 0x7f:
            out.append(c)
        else:
            out.append("\\%03o" % byte)
    out.append('"')
    return "".join(out)


def int_literal(value):
    """The C++ literal of an integer of 64 bits (or less): int where it fits,
    else ull, or (-Nll) for a negative one; the least 64-bit integer cannot be
    written as one literal."""
    if -2147483647 <= value <= 2147483647:
        return str(value)
    if value >= 0:
        return "%dull" % value
    if value == -9223372036854775808:
        return "(-9223372036854775807ll - 1)"
    return "(%dll)" % value


def comment_lines(text):
    """The lines of a // comment for text: a line that ends in a backslash (or
    its trigraph) would splice the next line into the comment, so a trailing
    backslash and blank are dropped; no line break of any kind stays inside a
    line."""
    out = []
    for line in text.splitlines():
        line = re.sub(r"[\x00-\x08\x0e-\x1b\x7f]", " ", line)
        line = re.sub(r"(\\|\?\?/|[ \t])+\Z", "", line)
        out.append(("// " + line).rstrip())
    return out


class Checker(object):
    """Collects the errors of a description; every accessor returns a usable
    value even after an error, so that the checks go on."""

    def __init__(self, path, platform_macros=None):
        self.path = path
        self.name = os.path.basename(path)
        self.platform_macros = platform_macros
        self.errors = []

    def error(self, where, path, message):
        """where: a Node, or a (line, col) pair."""
        if isinstance(where, Node):
            line, col = where.line, where.col
        else:
            line, col = where
        self.errors.append((line, col, len(self.errors), "%s:%d:%d: error: %s%s"
                            % (self.name, line, col,
                               path + ": " if path else "", message)))

    def lines(self):
        return [e[3] for e in sorted(self.errors)]

    # -- typed accessors --

    def members(self, node, path, allowed, required=()):
        if not isinstance(node.value, dict):
            self.error(node, path, "an object expected")
            return {}
        for key, value in node.value.items():
            if key not in allowed:
                self.error(node.keys.get(key, value), path,
                           "unknown member '%s'%s" % (key,
                                                      close_match(key, allowed)))
        for key in required:
            if key not in node.value:
                self.error(node, path, "'%s' is missing" % key)
        return node.value

    def text(self, node, path):
        if not isinstance(node.value, str):
            self.error(node, path, "a string expected")
            return ""
        return node.value

    def integer(self, node, path, low=None, high=None):
        v = node.value
        result = 0
        if isinstance(v, bool) or isinstance(v, float) or v is None \
                or isinstance(v, (dict, list)):
            self.error(node, path, "an integer expected")
            return 0
        if isinstance(v, int):
            result = v
        elif isinstance(v, str) and INTEGER.match(v.strip()):
            text = v.strip()
            if len(text) > MAX_DIGITS + 2:
                self.error(node, path, "an integer with too many digits (at "
                           "most %d)" % MAX_DIGITS)
                return 0
            result = int(text, 0) if "x" in text.lower() else int(text)
        else:
            self.error(node, path, "an integer expected, not '%s'"
                       % (v if len(v) < 60 else v[:57] + "..."))
            return 0
        low = INT_LOW if low is None else low
        high = INT_HIGH if high is None else high
        if result < low or result > high:
            self.error(node, path, "%d is out of range (%d to %d)"
                       % (result, low, high))
            return max(low, 0) if high >= 0 else high
        return result

    def boolean(self, node, path):
        v = node.value
        if v is True or v == "true":
            return True
        if v is False or v == "false":
            return False
        self.error(node, path, "true or false expected")
        return False

    def array(self, node, path):
        if not isinstance(node.value, list):
            self.error(node, path, "a list expected")
            return []
        return node.value

    def identifier(self, node, path, macros=True):
        """The name of an enumeration, layout, layer or row. A platform macro
        is refused unless macros is False (the row reports it in its own
        words)."""
        name = self.text(node, path)
        if not name:
            return "x"
        if not IDENTIFIER.match(name):
            self.error(node, path, "'%s' is no identifier (letters, digits and "
                       "'_', not starting with a digit)" % (
                           name if len(name) < 60 else name[:57] + "..."))
            return "x"
        if name in KEYWORDS:
            self.error(node, path, "'%s' is a C++ keyword" % name)
        elif is_reserved_identifier(name):
            self.error(node, path, "'%s' is a reserved identifier of C++ "
                       "(a double underscore, or '_' and a capital)" % name)
        elif is_lumex_name(name):
            self.error(node, path, "'%s' is %s" % (name, RESERVED_LUMEX))
        elif macros and self.is_macro(name):
            self.error(node, path, "'%s' is %s: a name of that kind breaks in "
                       "some translation units; rename it" % (name, MACRO))
        return name

    def is_macro(self, name):
        return self.platform_macros is not None and name in self.platform_macros

    def reserved(self, name):
        """Why name cannot be an identifier of the table, or ''."""
        if name in KEYWORDS:
            return "a C++ keyword"
        if self.is_macro(name):
            return MACRO
        return ""


def is_reserved_identifier(name):
    """Names C++ keeps for the implementation: a double underscore anywhere,
    or '_' and a capital at the start."""
    return name.startswith("__") or "__" in name or bool(
        re.match(r"_[A-Z]", name))


def is_lumex_name(name):
    return name.startswith(("LUMEX_", "lumex_")) or name == "LumexRecord"


def find_platform_header(hint):
    names = os.path.join("lumex", "core", "protocol", "dsl",
                         "LumexProtocolPlatformMacros.hpp")
    here = os.path.dirname(os.path.abspath(__file__))
    candidates = []
    if hint:
        candidates.append(os.path.join(hint, names))
    candidates.append(os.path.join(here, "..", "..", names))  # a checkout
    candidates.append(os.path.join(here, "..", "..", "..", "include", names))
    for candidate in candidates:
        if os.path.isfile(candidate):
            return candidate
    return None


def read_platform_macros(header):
    with open(header, encoding="utf-8") as stream:
        text = stream.read()
    start = text.index("struct platform_macro_table")
    first = text.index("= {", start)
    last = text.index("};", first)
    return frozenset(re.findall(r'"([^"]*)"', text[first:last]))


# --- the model ---------------------------------------------------------------


class FieldType(object):
    """A checked field: cpp is the spelling in the table; integer is set for
    an unscaled integer scalar (the identity reader may read it)."""

    __slots__ = ("name", "ident", "escaped", "cpp", "integer", "unsigned",
                 "bits", "type_name")

    def __init__(self, cpp, integer=False, unsigned=False, bits=0,
                 type_name=""):
        self.name = None
        self.ident = None
        self.escaped = False
        self.cpp = cpp
        self.integer = integer
        self.unsigned = unsigned
        self.bits = bits  # the width of an unscaled integer scalar
        self.type_name = type_name


class Layout(object):
    def __init__(self, name, fields, node):
        self.name = name
        self.fields = fields
        self.node = node


class Enum(object):
    def __init__(self, name, storage, reflected, values, node):
        self.name = name
        self.storage = storage
        self.reflected = reflected
        self.values = values
        self.node = node


class Reply(object):
    def __init__(self):
        self.text = "()"  # the reply group as it is written
        self.layout = None  # the layout when the reply is one layout


class Row(object):
    def __init__(self, ident, spec_name, key, description, request, reply,
                 options, node, path):
        self.path = path
        self.key_node = node.value.get("key", node.value.get("key_text", node)) \
            if isinstance(node.value, dict) else node
        self.ident = ident
        self.spec_name = spec_name
        self.key = key
        self.description = description
        self.request = request
        self.reply = reply
        self.options = options
        self.node = node


class Layer(object):
    def __init__(self, name, extends, node):
        self.name = name
        self.extends = extends
        self.node = node
        self.rows = []
        self.layout_cpp = None
        self.key_reader = None
        self.key_width_text = None
        self.key_bytes = None  # the width of the key in bytes, when known
        self.key_radix = None  # (digits, radix) for a digits key
        self.wire = None
        self.has_header = False
        self.named = set()  # the members of its own header


class Model(object):
    def __init__(self):
        self.namespace = []
        self.description = ""
        self.enums = []
        self.layouts = []
        self.layers = []
        self.dialogue = []  # option spellings for dialogue_options
        self.identity = None
        self.uses_transport = False
        self.uses_ratio = False
        self.uses_framing = False
        self.uses_reflected = False
        self.dialogue_identify = None
        self.dialogue_options = []
        self.state_enum = None


class Context(object):
    """What the checks of one description share."""

    def __init__(self, checker):
        self.check = checker
        self.model = Model()
        self.declared = {}  # name -> line of the declaration
        self.enums = {}
        self.layouts = {}
        self.root = None

    def declare(self, name, node, path):
        if name in self.declared:
            self.check.error(node, path, "the name '%s' is already used (line "
                             "%d)" % (name, self.declared[name]))
            return False
        self.declared[name] = node.line
        return True


def check_description(root, checker):
    """The Model of a description, or None; the errors are in checker."""
    context = Context(checker)
    context.root = root
    model = context.model
    if not isinstance(root.value, dict):
        checker.error(root, "", "an object expected")
        return None
    members = checker.members(
        root, "", ("lumex_protocol", "namespace", "description", "enums",
                   "layouts", "dialogue", "rows", "identity", "layers"),
        ("lumex_protocol", "namespace", "layers"))
    if "lumex_protocol" in members:
        version = checker.integer(members["lumex_protocol"], "lumex_protocol")
        if version != SCHEMA_VERSION:
            checker.error(members["lumex_protocol"], "lumex_protocol",
                          "unsupported schema version %d (this generator reads "
                          "version %d)" % (version, SCHEMA_VERSION))
            return None
    if "namespace" in members:
        node = members["namespace"]
        name = checker.text(node, "namespace")
        parts = name.split("::")
        if not name or not all(IDENTIFIER.match(p) for p in parts):
            checker.error(node, "namespace", "'%s' is no C++ namespace name "
                          "(identifiers joined by '::')" % (
                              name if len(name) < 60 else name[:57] + "..."))
        else:
            for part in parts:
                why = namespace_problem(checker, part)
                if why:
                    checker.error(node, "namespace", "the namespace part '%s' "
                                  "is %s" % (part, why))
                    break
            else:
                model.namespace = parts
    if "description" in members:
        model.description = checker.text(members["description"], "description")
    context.declared.update({"dialogue_t": 0, "identity_reader_t": 0})
    for index, node in enumerate(checker.array(members["enums"], "enums")
                                 if "enums" in members else []):
        check_enum(context, node, "enums[%d]" % index)
    for index, node in enumerate(checker.array(members["layouts"], "layouts")
                                 if "layouts" in members else []):
        check_layout(context, node, "layouts[%d]" % index)
    layers_node = members.get("layers")
    layer_nodes = checker.array(layers_node, "layers") if layers_node else []
    if layers_node and not layer_nodes:
        checker.error(layers_node, "layers", "at least one layer is needed")
    # The names of the layers first: a layer is named by the dialogue and by
    # the rows that follow it.
    for index, node in enumerate(layer_nodes):
        check_layer_head(context, node, "layers[%d]" % index, index)
    root_rows = members.get("rows")
    row_nodes = checker.array(root_rows, "rows") if root_rows else []
    if model.layers:
        collect_rows(context, model.layers[0], row_nodes, "rows", root_rows)
        for index, node in enumerate(layer_nodes):
            check_layer_body(context, model.layers[index], node,
                             "layers[%d]" % index)
    if "dialogue" in members:
        check_dialogue(context, members["dialogue"], "dialogue")
    if "identity" in members:
        check_identity(context, members["identity"], "identity")
    finish_layers(context)
    return model if not checker.errors else None


def namespace_problem(checker, part):
    """Why part cannot be a namespace of the generated header, or ''."""
    if part in KEYWORDS:
        return "a C++ keyword"
    if is_reserved_identifier(part):
        return "a reserved identifier of C++"
    if is_lumex_name(part):
        return RESERVED_LUMEX
    if part in ("std", "lumex"):
        return "a namespace of the C++ library or of LumexLib"
    if checker.is_macro(part):
        return MACRO
    return ""


def check_enum(context, node, path):
    c = context.check
    m = c.members(node, path, ("name", "type", "reflected", "values"),
                  ("name", "values"))
    name = c.identifier(m["name"], path + ".name") if "name" in m else "x"
    if "name" in m:
        context.declare(name, m["name"], path + ".name")
    storage = "int"
    if "type" in m:
        storage = c.text(m["type"], path + ".type")
        if storage not in ENUM_TYPES:
            c.error(m["type"], path + ".type", "unknown enum type '%s'%s"
                    % (storage, close_match(storage, ENUM_TYPES)))
            storage = "int"
    reflected = c.boolean(m["reflected"], path + ".reflected") \
        if "reflected" in m else False
    values = []
    seen = {}
    if "values" in m:
        vnode = m["values"]
        if not isinstance(vnode.value, dict) or not vnode.value:
            c.error(vnode, path + ".values", "an object with at least one "
                    "value expected")
        else:
            low, high = ENUM_TYPES[storage][1:]
            for key, item in vnode.value.items():
                where = path + ".values." + key
                if not IDENTIFIER.match(key) or is_reserved_identifier(key):
                    c.error(vnode.keys.get(key, item), where, "'%s' is no "
                            "enumerator name" % (
                                key if len(key) < 60 else key[:57] + "..."))
                elif is_lumex_name(key):
                    c.error(vnode.keys.get(key, item), where,
                            "'%s' is %s" % (key, RESERVED_LUMEX))
                reason = c.reserved(key)
                if reason:
                    c.error(vnode.keys.get(key, item), where,
                            "'%s' is %s: an enumerator of that name breaks in "
                            "some translation units; rename it" % (key, reason))
                before = len(c.errors)
                number = c.integer(item, where, low, high)
                if reflected and number in seen and len(c.errors) == before:
                    c.error(item, where, "the value %d is also the value of "
                            "'%s' (a reflected enumeration has one name per "
                            "value)" % (number, seen[number]))
                seen.setdefault(number, key)
                values.append((key, number))
    enum = Enum(name, storage, reflected, values, node)
    context.enums[name] = enum
    context.model.enums.append(enum)
    if reflected:
        context.model.uses_reflected = True


def field_group(context, nodes, path, owner):
    """The checked fields of a layout or a request: the names are unique and
    at most MAX_GROUP_NAMES."""
    c = context.check
    fields = []
    used = set()
    if len(nodes) > MAX_GROUP_NAMES:
        c.error(nodes[MAX_GROUP_NAMES], path, "%d names in one group of %s: a "
                "table group holds at most %d (the limit of the traditional "
                "preprocessor of cl.exe); split it into layouts"
                % (len(nodes), owner, MAX_GROUP_NAMES))
    for index, node in enumerate(nodes):
        field = check_field(context, node, "%s[%d]" % (path, index), True)
        if field.name in used:
            c.error(node.value["name"] if isinstance(node.value, dict)
                    and "name" in node.value else node,
                    "%s[%d].name" % (path, index),
                    "the field name '%s' is used twice in %s"
                    % (field.name, owner))
        used.add(field.name)
        fields.append(field)
    escaped = set(f.ident for f in fields if not f.escaped)
    for field in fields:
        if field.escaped:
            ident = field.name + "_"
            while ident in escaped or ident in KEYWORDS:
                ident += "_"
            escaped.add(ident)
            field.ident = ident
    return fields


def check_layout(context, node, path):
    c = context.check
    m = c.members(node, path, ("name", "fields"), ("name", "fields"))
    name = c.identifier(m["name"], path + ".name") if "name" in m else "x"
    if "name" in m:
        context.declare(name, m["name"], path + ".name")
    fields = []
    if "fields" in m:
        nodes = c.array(m["fields"], path + ".fields")
        if not nodes:
            c.error(m["fields"], path + ".fields", "a layout needs at least "
                    "one field")
        fields = field_group(context, nodes, path + ".fields",
                             "layout %s" % name)
    layout = Layout(name, fields, node)
    context.layouts[name] = layout
    context.model.layouts.append(layout)


FIELD_MEMBERS = ("name", "type", "cpp", "scale", "unit", "enum", "size",
                 "width", "int_digits", "frac_digits", "of", "count")


def check_field(context, node, path, named):
    """One field: a FieldType (name, ident and escaped set when named)."""
    c = context.check
    allowed = FIELD_MEMBERS if named else tuple(
        k for k in FIELD_MEMBERS if k != "name")
    m = c.members(node, path, allowed, ("name",) if named else ())
    name = None
    if named and "name" in m:
        name = c.text(m["name"], path + ".name")
        if not IDENTIFIER.match(name or ""):
            c.error(m["name"], path + ".name", "'%s' is no identifier" % (
                name if len(name) < 60 else name[:57] + "..."))
            name = "x"
        elif is_reserved_identifier(name):
            c.error(m["name"], path + ".name", "'%s' is a reserved identifier "
                    "of C++" % name)
        elif is_lumex_name(name):
            c.error(m["name"], path + ".name", "'%s' is %s"
                    % (name, RESERVED_LUMEX))
    field = type_of(context, node, m, path)
    field.name = name
    field.ident = name
    if name and c.reserved(name):
        field.escaped = True  # (identifier, "name") in the table
    return field


def type_of(context, node, m, path):
    c = context.check
    if "cpp" in m:
        for key in m:
            if key not in ("cpp", "name"):
                c.error(node.keys.get(key, m[key]), path, "'type' and 'cpp' "
                        "exclude each other" if key == "type" else
                        "'%s' goes with 'type', not with 'cpp'" % key)
        return FieldType(c.text(m["cpp"], path + ".cpp"))
    if "type" not in m:
        c.error(node, path, "'type' (or 'cpp') is missing")
        return FieldType("u8_")
    tnode = m["type"]
    tname = c.text(tnode, path + ".type")
    modifiers = []

    def only(*allowed):
        for key in m:
            if key not in ("name", "type") + allowed:
                c.error(node.keys.get(key, m[key]), path,
                        "'%s' does not apply to the type '%s'" % (key, tname))

    def need(key, high, low=1):
        if key not in m:
            c.error(node, path, "'%s' is missing (the type '%s' needs it)"
                    % (key, tname))
            return 1
        return c.integer(m[key], "%s.%s" % (path, key), low, high)

    if tname in SCALARS:
        cpp, bits, signed, floating = SCALARS[tname]
        if tname in NO_MODIFIER_SCALARS:
            only()
            return FieldType(cpp)
        only("scale", "unit", "enum")
        if "scale" in m:
            if floating:
                c.error(m["scale"], path + ".scale", "a floating field has no "
                        "scale")
            else:
                text = c.text(m["scale"], path + ".scale")
                match = SCALE.match(text)
                if not match or int(match.group(1)) == 0 or int(match.group(2)) == 0:
                    c.error(m["scale"], path + ".scale", "'%s' is no ratio "
                            "(write 'numerator/denominator', for example "
                            "'1/10')" % (text if len(text) < 60
                                         else text[:57] + "..."))
                elif int(match.group(1)) > MAX_RATIO \
                        or int(match.group(2)) > MAX_RATIO:
                    c.error(m["scale"], path + ".scale", "'%s' is no ratio: "
                            "the numerator and the denominator are at most %d"
                            % (text, MAX_RATIO))
                else:
                    context.model.uses_ratio = True
                    modifiers.append("scale<std::ratio<%s, %s> >"
                                     % (match.group(1), match.group(2)))
        if "unit" in m:
            unit = c.text(m["unit"], path + ".unit")
            if unit not in UNITS:
                c.error(m["unit"], path + ".unit", "unknown unit '%s'%s"
                        % (unit, close_match(unit, UNITS)))
            else:
                modifiers.append("unit::" + unit)
        if "enum" in m:
            ename = c.text(m["enum"], path + ".enum")
            if ename not in context.enums:
                c.error(m["enum"], path + ".enum", "unknown enum '%s'%s"
                        % (ename, close_match(ename, context.enums)))
            elif modifiers or floating:
                c.error(m["enum"], path + ".enum", "an enum field has no "
                        "scale or unit")
            else:
                return FieldType("enum_<%s, %s>" % (cpp, ename))
        spelled = cpp + ("<%s>" % ", ".join(modifiers) if modifiers else "")
        plain = not modifiers and not floating and "enum" not in m \
            and tname not in ("char", "token") and bits > 0
        return FieldType(spelled, integer=plain, unsigned=not signed, bits=bits,
                         type_name=tname)
    if tname == "text":
        only("size")
        return FieldType("text_<%d>" % need("size", MAX_TEXT_SIZE))
    if tname == "ascii_hex":
        only("width", "unit", "scale")
        return FieldType("ascii_hex_<%d>" % need("width", MAX_HEX_WIDTH))
    if tname == "dec_text":
        only("int_digits", "frac_digits")
        int_digits = need("int_digits", MAX_DECIMAL_DIGITS)
        frac_digits = need("frac_digits", MAX_DECIMAL_DIGITS - 1)
        if int_digits + frac_digits > MAX_DECIMAL_DIGITS \
                and "frac_digits" in m:
            c.error(m["frac_digits"], path + ".frac_digits", "%d digits in "
                    "all: a dec_text field holds at most %d (a 64-bit value)"
                    % (int_digits + frac_digits, MAX_DECIMAL_DIGITS))
        return FieldType("dec_text_<%d, %d>" % (int_digits, frac_digits))
    if tname == "array":
        only("of", "count")
        element = "u8_"
        if "of" not in m:
            c.error(node, path, "'of' is missing (the type 'array' needs it)")
        else:
            element = element_type(context, m["of"], path + ".of")
        return FieldType("array_<%s, %d>" % (element,
                                             need("count", MAX_ARRAY_COUNT)))
    if tname in context.layouts:
        only()
        return FieldType(tname)
    known = list(SCALARS) + list(OTHER_TYPES) + list(context.layouts)
    c.error(tnode, path + ".type", "unknown type '%s'%s%s" % (
        tname, close_match(tname, known),
        "" if tname not in context.declared else
        " (a layout is declared above the layouts and rows that use it)"))
    return FieldType("u8_")


def element_type(context, node, path):
    c = context.check
    name = c.text(node, path)
    if name in SCALARS:
        return SCALARS[name][0]
    if name in context.layouts:
        return name
    c.error(node, path, "unknown element type '%s'%s" % (
        name, close_match(name, list(SCALARS) + list(context.layouts))))
    return "u8_"


# -- the rows -----------------------------------------------------------------


def check_layer_head(context, node, path, index):
    c = context.check
    m = c.members(node, path, ("name", "extends", "header", "wire", "rows"),
                  ("name",))
    name = c.identifier(m["name"], path + ".name") if "name" in m else "x"
    if "name" in m:
        context.declare(name, m["name"], path + ".name")
        for suffix in ("_header_t", "_wire_t", "_no_wire_t"):
            context.declare(name + suffix, m["name"], path + ".name")
    extends = None
    if "extends" in m:
        base = c.text(m["extends"], path + ".extends")
        known = [layer.name for layer in context.model.layers]
        if index == 0:
            c.error(m["extends"], path + ".extends", "the first layer defines "
                    "the protocol: it extends nothing")
        elif base not in known:
            c.error(m["extends"], path + ".extends", "'%s' is no layer above "
                    "this one%s (a layer extends an earlier layer)"
                    % (base, close_match(base, known)))
        else:
            extends = base
    elif index > 0:
        c.error(node, path, "'extends' is missing (only the first layer "
                "stands alone)")
    context.model.layers.append(Layer(name, extends, node))


def check_layer_body(context, layer, node, path):
    c = context.check
    m = node.value if isinstance(node.value, dict) else {}
    if "header" in m:
        check_header(context, layer, m["header"], path + ".header")
    if "wire" in m:
        check_wire(context, layer, m["wire"], path + ".wire")
        context.model.uses_framing = True
    if "rows" in m:
        if layer is context.model.layers[0]:
            c.error(m["rows"], path + ".rows", "the rows of the first layer "
                    "are the 'rows' of the description")
        else:
            collect_rows(context, layer, c.array(m["rows"], path + ".rows"),
                         path + ".rows", m["rows"])


def check_header(context, layer, node, path):
    c = context.check
    layer.has_header = True
    m = c.members(node, path, ("layout", "key", "key_width"))
    layer.named = set(m)
    if "layout" in m:
        lm = m["layout"]
        kinds = ("binary", "fixed_width_text", "tokenized_text", "cpp")
        sub = c.members(lm, path + ".layout", kinds)
        if len(sub) != 1:
            c.error(lm, path + ".layout", "exactly one of %s expected"
                    % ", ".join(kinds))
        for kind, value in sub.items():
            where = path + ".layout." + kind
            if kind == "binary":
                layer.layout_cpp = None
            elif kind == "fixed_width_text":
                radix = c.integer(value, where)
                if radix not in (10, 16):
                    c.error(value, where, "10 or 16 expected")
                layer.layout_cpp = ("::lumex::core::protocol::layout::"
                                    "fixed_width_text_layout<%d>" % radix)
            elif kind == "tokenized_text":
                t = c.members(value, where, ("separator", "key_separator",
                                             "radix", "trim"))
                separator = c.text(t["separator"], where + ".separator") \
                    if "separator" in t else ","
                key_separator = c.text(t["key_separator"],
                                       where + ".key_separator") \
                    if "key_separator" in t else separator
                for key, char in (("separator", separator),
                                  ("key_separator", key_separator)):
                    if len(char) != 1 or ord(char) > 126 or ord(char) < 32:
                        c.error(t.get(key, value), where + "." + key,
                                "one printable ASCII character expected")
                radix = c.integer(t["radix"], where + ".radix") \
                    if "radix" in t else 10
                if radix not in (10, 16):
                    c.error(t.get("radix", value), where + ".radix",
                            "10 or 16 expected")
                trim = c.boolean(t["trim"], where + ".trim") \
                    if "trim" in t else True
                layer.layout_cpp = (
                    "::lumex::core::protocol::layout::tokenized_text_layout"
                    "<%s, %s, %d, %s>" % (
                        char_literal(separator), char_literal(key_separator),
                        radix, "true" if trim else "false"))
            else:
                layer.layout_cpp = c.text(value, where)
    if "key" in m:
        km = m["key"]
        kinds = ("at", "at_digits", "cpp")
        sub = c.members(km, path + ".key", kinds)
        if len(sub) != 1:
            c.error(km, path + ".key", "exactly one of %s expected"
                    % ", ".join(kinds))
        for kind, value in sub.items():
            where = path + ".key." + kind
            prefix = "::lumex::core::protocol::index::"
            if kind == "at":
                items = c.array(value, where)
                if len(items) != 2:
                    c.error(value, where, "[offset, width] expected")
                else:
                    offset = c.integer(items[0], where + "[0]", 0,
                                       MAX_KEY_OFFSET)
                    width = c.integer(items[1], where + "[1]", 1, 8)
                    layer.key_reader = "%skey_at<%d, %d>" % (prefix, offset,
                                                             width)
                    layer.key_bytes = width
            elif kind == "at_digits":
                items = c.array(value, where)
                if len(items) != 3:
                    c.error(value, where, "[offset, digits, radix] expected")
                else:
                    offset = c.integer(items[0], where + "[0]", 0,
                                       MAX_KEY_OFFSET)
                    digits = c.integer(items[1], where + "[1]", 1,
                                       MAX_KEY_DIGITS)
                    radix = c.integer(items[2], where + "[2]")
                    if radix not in (10, 16):
                        c.error(items[2], where + "[2]", "10 or 16 expected")
                    layer.key_reader = "%skey_at_digits<%d, %d, %d>" % (
                        prefix, offset, digits, radix)
                    layer.key_radix = (digits, radix)
            else:
                layer.key_reader = c.text(value, where)
    if "key_width" in m:
        layer.key_width_text = str(c.integer(m["key_width"],
                                             path + ".key_width", 1, 8))
        layer.key_bytes = int(layer.key_width_text)


def char_literal(char):
    return "'\\\\'" if char == "\\" else "'\\''" if char == "'" else "'%s'" % char


def check_wire(context, layer, node, path):
    c = context.check
    m = c.members(node, path, WIRES + ("report_id",))
    kinds = [k for k in m if k in WIRES]
    if len(kinds) != 1:
        c.error(node, path, "exactly one of %s expected" % ", ".join(WIRES))
        return
    wire = {"report_id": None, "codec": None, "options": [], "kind": kinds[0]}
    if "report_id" in m:
        wire["report_id"] = c.integer(m["report_id"], path + ".report_id", 0,
                                      255)
    kind = kinds[0]
    value = m[kind]
    where = path + "." + kind
    framing = "::lumex::core::framing::"
    if kind == "cpp":
        t = c.members(value, where, ("codec_type", "make_codec"),
                      ("codec_type",))
        wire["codec"] = c.text(t["codec_type"], where + ".codec_type") \
            if "codec_type" in t else "void"
        wire["make"] = c.text(t["make_codec"], where + ".make_codec") \
            if "make_codec" in t else None
    elif kind == "length_prefix":
        t = c.members(value, where, ("width", "order", "length_includes_prefix",
                                     "max_frame_size"))
        wire["codec"] = framing + "length::length_prefix_codec"
        if "width" in t:
            width = c.integer(t["width"], where + ".width")
            if width not in (1, 2, 4):
                c.error(t["width"], where + ".width", "1, 2 or 4 expected")
            wire["options"].append("options.width = %d;" % width)
        if "order" in t:
            wire["options"].append("options.order = %s;"
                                   % byte_order(c, t["order"], where + ".order"))
        if "length_includes_prefix" in t:
            wire["options"].append("options.length_includes_prefix = %s;"
                                   % c_bool(c.boolean(
                                       t["length_includes_prefix"],
                                       where + ".length_includes_prefix")))
        max_frame(c, t, where, wire)
        wire["options_type"] = framing + "length::length_prefix_options_t"
    elif kind == "slip":
        t = c.members(value, where, ("lenient_escape", "max_frame_size"))
        wire["codec"] = framing + "slip::slip_codec"
        if "lenient_escape" in t:
            wire["options"].append("options.lenient_escape = %s;" % c_bool(
                c.boolean(t["lenient_escape"], where + ".lenient_escape")))
        max_frame(c, t, where, wire)
        wire["options_type"] = framing + "slip::slip_options_t"
    elif kind == "cobs":
        t = c.members(value, where, ("delimiter", "leading_delimiter",
                                     "max_frame_size"))
        wire["codec"] = framing + "cobs::cobs_codec"
        if "delimiter" in t:
            wire["options"].append("options.delimiter = %d;"
                                   % c.integer(t["delimiter"],
                                               where + ".delimiter", 0, 255))
        if "leading_delimiter" in t:
            wire["options"].append("options.leading_delimiter = %s;" % c_bool(
                c.boolean(t["leading_delimiter"], where + ".leading_delimiter")))
        max_frame(c, t, where, wire)
        wire["options_type"] = framing + "cobs::cobs_options_t"
    elif kind == "modbus_rtu":
        t = c.members(value, where, ("max_frame_size",))
        wire["codec"] = framing + "modbus_rtu::modbus_rtu_codec"
        max_frame(c, t, where, wire)
        wire["options_type"] = framing + "modbus_rtu::modbus_rtu_options_t"
    elif kind == "delimiter":
        wire["codec"] = framing + "delimiter::delimiter_codec"
        wire["options_type"] = framing + "delimiter::delimiter_options_t"
        delimiter_options(c, value, where, wire)
    else:  # pipeline
        stages = c.array(value, where)
        if not stages:
            c.error(value, where, "a pipeline needs a first stage that finds "
                    "the frames and at least one stage after it")
        names = []
        failed = len(c.errors)
        outer = framing + "delimiter::delimiter_codec"
        wire["options_type"] = framing + "delimiter::delimiter_options_t"
        for index, stage in enumerate(stages):
            swhere = "%s[%d]" % (where, index)
            sm = c.members(stage, swhere, ("delimiter",) + STAGES) \
                if isinstance(stage.value, dict) else {}
            if not isinstance(stage.value, dict):
                c.error(stage, swhere, "an object with one stage expected")
                continue
            if len(sm) != 1:
                c.error(stage, swhere, "exactly one stage expected")
                continue
            (skind, svalue), = sm.items()
            if skind not in ("delimiter",) + STAGES:
                continue
            sw = swhere + "." + skind
            if skind == "delimiter":
                if index != 0:
                    c.error(stage, swhere, "the delimiter finds the frames: "
                            "it is the first stage of the pipeline")
                delimiter_options(c, svalue, sw, wire)
            elif skind == "prefix_char":
                text = c.text(svalue, sw)
                if len(text) != 1 or ord(text) > 126 or ord(text) < 32:
                    c.error(svalue, sw, "one printable ASCII character "
                            "expected")
                    text = "#"
                names.append("%sstage::prefix_char_stage<%s>"
                             % (framing, char_literal(text)))
            elif skind == "ascii_hex":
                names.append(framing + "stage::ascii_hex_stage")
            else:
                cm = c.members(svalue, sw, ("algorithm", "render", "policy"),
                               ("algorithm",))
                algorithm = c.text(cm["algorithm"], sw + ".algorithm") \
                    if "algorithm" in cm else "xor8"
                if algorithm not in ("xor8", "sum8"):
                    c.error(cm.get("algorithm", svalue), sw + ".algorithm",
                            "unknown algorithm '%s'%s" % (
                                algorithm, close_match(algorithm,
                                                       ("xor8", "sum8"))))
                render = c.text(cm["render"], sw + ".render") \
                    if "render" in cm else "binary"
                if render not in ("binary", "ascii_hex"):
                    c.error(cm.get("render", svalue), sw + ".render",
                            "unknown render '%s'%s" % (
                                render, close_match(render,
                                                    ("binary", "ascii_hex"))))
                policy = c.text(cm["policy"], sw + ".policy") \
                    if "policy" in cm else "required"
                if policy not in ("required", "optional"):
                    c.error(cm.get("policy", svalue), sw + ".policy",
                            "required or optional expected")
                names.append("%sstage::checksum_stage<%sstage::%s, "
                             "%sstage::%s_render, %sstage::checksum_%s>" % (
                                 framing, framing, algorithm, framing, render,
                                 framing, policy))
        if not names and len(c.errors) == failed:
            c.error(value, where, "a pipeline needs at least one stage after "
                    "the delimiter")
        wire["codec"] = "%sstage::pipeline<%s%s>" % (
            framing, outer, "".join(", " + n for n in names))
    layer.wire = wire


def max_frame(c, t, where, wire):
    if "max_frame_size" in t:
        size = c.integer(t["max_frame_size"], where + ".max_frame_size", 1,
                         MAX_FRAME_SIZE)
        wire["options"].append("options.max_frame_size = %d;" % size)


def byte_order(c, node, where):
    name = c.text(node, where)
    if name not in ("big", "little"):
        c.error(node, where, "big or little expected")
    return "::lumex::core::framing::codec::byte_order::%s" % (
        "little" if name == "little" else "big")


def c_bool(value):
    return "true" if value else "false"


def byte_list(c, node, where, not_empty):
    """The bytes of a list of numbers 0 to 255 (a text would hide what a
    byte above 127 is on the wire)."""
    if not isinstance(node.value, list):
        c.error(node, where, "a list of bytes (numbers 0 to 255) expected, "
                "for example [13, 10]")
        return []
    if not node.value and not_empty:
        c.error(node, where, "not empty")
    if len(node.value) > MAX_DELIMITER_BYTES:
        c.error(node, where, "%d bytes: at most %d"
                % (len(node.value), MAX_DELIMITER_BYTES))
        return []
    return [c.integer(item, "%s[%d]" % (where, index), 0, 255)
            for index, item in enumerate(node.value)]


def delimiter_options(c, value, where, wire):
    t = c.members(value, where, ("rx_delimiter", "tx_suffix", "rx_start",
                                 "max_frame_size"))
    for key in ("rx_delimiter", "tx_suffix", "rx_start"):
        if key in t:
            data = byte_list(c, t[key], where + "." + key, key != "rx_start")
            wire["options"].append(
                "options.%s = ::lumex::core::framing::codec::bytes_t { %s };"
                % (key, ", ".join("0x%02X" % b for b in data)))
    max_frame(c, t, where, wire)


def collect_rows(context, layer, nodes, path, owner_node):
    c = context.check
    if not nodes and layer is context.model.layers[0]:
        c.error(owner_node if owner_node is not None else context.root,
                "rows", "a protocol needs at least one row")
    for index, node in enumerate(nodes):
        row = check_row(context, layer, node, "%s[%d]" % (path, index))
        if row is not None:
            layer.rows.append(row)


ROW_MEMBERS = ("id", "name", "key", "key_text", "description", "request",
               "reply", "options")
OPTION_MEMBERS = ("idempotent", "dangerous", "deprecated", "retries", "timeout",
                  "stream", "min_interval", "log_level", "firmware", "models",
                  "accepted_in", "correlate", "reply_row", "enables_stream",
                  "cpp")


def check_row(context, layer, node, path):
    c = context.check
    m = c.members(node, path, ROW_MEMBERS, ("id",))
    if not isinstance(node.value, dict):
        return None
    ident = "X"
    if "id" in m:
        ident = c.identifier(m["id"], path + ".id", macros=False)
        reason = c.reserved(ident)
        if reason:
            c.error(m["id"], path + ".id", "'%s' is %s: give the row another "
                    "id and keep '%s' as its \"name\"" % (ident, reason, ident))
        if ident + "_t" in context.declared:
            c.error(m["id"], path + ".id", "the row '%s' makes the type "
                    "'%s_t', which is already used (line %d)"
                    % (ident, ident, context.declared[ident + "_t"]))
    spec_name = None
    if "name" in m:
        spec_name = c.text(m["name"], path + ".name")
        if not spec_name:
            c.error(m["name"], path + ".name", "not empty")
    key = None
    if "key" in m and "key_text" in m:
        c.error(m["key_text"], path, "'key' or 'key_text', not both")
    elif "key" in m:
        key = row_key(c, m["key"], path + ".key", layer)
    elif "key_text" in m:
        text = c.text(m["key_text"], path + ".key_text")
        key = ("text", text, cstr(text))
    else:
        c.error(node, path, "'key' (or 'key_text') is missing")
        key = ("int", 0, "0")
    description = c.text(m["description"], path + ".description") \
        if "description" in m else ""
    request = []
    if "request" in m:
        request = field_group(context, c.array(m["request"], path + ".request"),
                              path + ".request", "the request of %s" % ident)
    reply = check_reply(context, m["reply"], path + ".reply", ident) \
        if "reply" in m else Reply()
    options = check_row_options(context, m["options"], path + ".options") \
        if "options" in m else []
    # Names of a layer: one id once; a later layer may replace a row of an
    # earlier one.
    for other in layer.rows:
        if other.ident == ident:
            c.error(m.get("id", node), path + ".id", "the row '%s' is "
                    "declared twice in this layer (line %d)"
                    % (ident, other.node.line))
        if key is not None and other.key is not None and other.key[:2] == key[:2]:
            c.error(m.get("key", m.get("key_text", node)),
                    path + (".key" if "key" in m else ".key_text"),
                    "the key %s of '%s' is also the key of '%s' (line %d)"
                    % (key[2], ident, other.ident, other.node.line))
    return Row(ident, spec_name, key, description, request, reply, options,
               node, path)


def row_key(c, node, path, layer):
    v = node.value
    if isinstance(v, bool) or isinstance(v, float) or v is None \
            or isinstance(v, (dict, list)):
        c.error(node, path, "an integer expected (a text key is written with "
                "'key_text')")
        return ("int", 0, "0")
    if isinstance(v, str) and not INTEGER.match(v.strip()):
        c.error(node, path, "'%s' is no integer (a text key is written with "
                "'key_text')" % v)
        return ("int", 0, "0")
    number = c.integer(node, path)
    if number < 0:
        c.error(node, path, "a key is not negative")
    spelled = v.strip() if isinstance(v, str) else (
        "0x%02X" % number if 9 < number < 256 else str(number))
    if re.match(r"[+]?0[0-9]", spelled) or number > 2147483647:
        spelled = int_literal(number)
    return ("int", number, spelled.lstrip("+"))


def check_reply(context, node, path, ident):
    c = context.check
    reply = Reply()
    v = node.value
    if isinstance(v, str):
        spelled = part_type(context, node, path)
        reply.text = "(%s)" % spelled
        reply.layout = context.layouts.get(v)
        return reply
    if not isinstance(v, dict):
        c.error(node, path, "a layout name, a field or one of %s expected"
                % ", ".join(REPLY_KINDS))
        return reply
    kinds = [k for k in v if k in REPLY_KINDS]
    if kinds:
        if len(v) != 1:
            c.error(node, path, "one reply kind expected")
            return reply
        kind = kinds[0]
        parts = REPLY_KINDS[kind]
        value = v[kind]
        where = path + "." + kind
        context.model.uses_transport = True
        spelled = []
        if isinstance(value.value, list):
            items = value.value
            if len(items) != len(parts):
                c.error(value, where, "%d parts expected (%s)"
                        % (len(parts), ", ".join(parts)))
            spelled = [part_type(context, item, "%s[%d]" % (where, i))
                       for i, item in enumerate(items)]
        elif isinstance(value.value, dict):
            sub = c.members(value, where, parts, parts)
            spelled = [part_type(context, sub[p], where + "." + p)
                       for p in parts if p in sub]
        elif isinstance(value.value, str) and len(parts) == 1:
            spelled = [part_type(context, value, where)]
        else:
            c.error(value, where, "%d parts expected (%s)"
                    % (len(parts), ", ".join(parts)))
        reply.text = "(%s<%s>)" % (kind, ", ".join(spelled))
        return reply
    # A field of its own: {"type": "u8"} or {"cpp": "..."}.
    field = check_field(context, node, path, False)
    reply.text = "(%s)" % field.cpp
    return reply


def part_type(context, node, path):
    c = context.check
    v = node.value
    if isinstance(v, str):
        if v in SCALARS:
            return SCALARS[v][0]
        if v in context.layouts:
            return v
        c.error(node, path, "unknown type '%s'%s" % (
            v, close_match(v, list(SCALARS) + list(context.layouts))))
        return "u8_"
    if isinstance(v, dict):
        return check_field(context, node, path, False).cpp
    c.error(node, path, "a type name or a field expected")
    return "u8_"


def check_row_options(context, node, path):
    c = context.check
    m = c.members(node, path, OPTION_MEMBERS)
    out = []
    for key, value in m.items():
        where = path + "." + key
        if key not in OPTION_MEMBERS:
            continue
        if key in ("idempotent", "dangerous", "deprecated"):
            if c.boolean(value, where):
                out.append(("flag", key, key))
        elif key in ("retries", "timeout", "stream", "min_interval"):
            out.append(("int", key, "%s (%d)" % (
                key, c.integer(value, where, 0, 4294967295))))
        elif key == "log_level":
            name = c.text(value, where)
            if name not in LOG_LEVELS:
                c.error(value, where, "unknown level '%s'%s" % (
                    name, close_match(name, LOG_LEVELS)))
            out.append(("text", key, "log_level (level::%s)" % name))
        elif key == "firmware":
            pair = c.array(value, where)
            if len(pair) != 2:
                c.error(value, where, "[from, to] expected")
            else:
                low = c.integer(pair[0], where + "[0]", 0, 4294967295)
                high = c.integer(pair[1], where + "[1]", 0, 4294967295)
                if low > high:
                    c.error(value, where, "from is above to")
                out.append(("int", key, "firmware (%du, %du)" % (low, high)))
        elif key == "models":
            names = [c.text(n, "%s[%d]" % (where, i))
                     for i, n in enumerate(c.array(value, where))]
            if not names:
                c.error(value, where, "at least one model name expected")
            else:
                out.append(("text", key, "model (%s)" % ", ".join(
                    cstr(n) for n in names)))
        elif key == "accepted_in":
            out.append(("state", key, [
                (item, c.text(item, "%s[%d]" % (where, i)))
                for i, item in enumerate(c.array(value, where))], where))
        elif key == "correlate":
            name = c.text(value, where)
            if name not in CORRELATIONS:
                c.error(value, where, "unknown correlation '%s'%s" % (
                    name, close_match(name, CORRELATIONS)))
            out.append(("text", key, "correlate (correlation::%s)" % name))
            context.model.uses_transport = True
        elif key in ("reply_row", "enables_stream"):
            out.append(("row", key, value, where))
            context.model.uses_transport = True
        else:  # cpp
            for i, item in enumerate(c.array(value, where)):
                out.append(("text", "cpp", c.text(item, "%s[%d]" % (where, i))))
            context.model.uses_transport = True
    return out


# -- dialogue, identity, layers ------------------------------------------------


def row_by_id(context, ident):
    for layer in context.model.layers:
        for row in layer.rows:
            if row.ident == ident:
                return row
    return None


def check_dialogue(context, node, path):
    c = context.check
    model = context.model
    m = c.members(node, path, (
        "identify_with", "state_from", "state_enum", "default_timeout_ms",
        "default_retries", "watchdog_ms", "min_interval_ms",
        "late_reply_window_ms", "max_in_flight", "keepalive", "layer_set"))
    model.uses_transport = True
    options = []
    row_names = [r.ident for layer in model.layers for r in layer.rows]

    def row_ref(item, where):
        name = c.text(item, where)
        if name not in row_names:
            c.error(item, where, "'%s' is no row%s" % (
                name, close_match(name, row_names)))
        return name

    if "identify_with" in m:
        model.dialogue_identify = row_ref(m["identify_with"],
                                          path + ".identify_with")
    if "state_enum" in m:
        name = c.text(m["state_enum"], path + ".state_enum")
        if name not in context.enums:
            c.error(m["state_enum"], path + ".state_enum",
                    "unknown enum '%s'%s" % (name, close_match(
                        name, context.enums)))
        model.state_enum = name
    if "state_from" in m:
        sm = c.members(m["state_from"], path + ".state_from",
                       ("row", "field"), ("row", "field"))
        if "row" in sm and "field" in sm:
            name = row_ref(sm["row"], path + ".state_from.row")
            field = c.text(sm["field"], path + ".state_from.field")
            row = row_by_id(context, name)
            if row is not None:
                if row.reply.layout is None:
                    c.error(sm["row"], path + ".state_from.row",
                            "the reply of %s is no layout (the state is a "
                            "field of a layout)" % name)
                else:
                    names = [f.name for f in row.reply.layout.fields]
                    if field not in names:
                        c.error(sm["field"], path + ".state_from.field",
                                "'%s' is no field of the reply of %s%s"
                                % (field, name, close_match(field, names)))
                    else:
                        options.append((
                            100, "state_from<typename P::%s_t, %d>"
                            % (name, names.index(field))))
    simple = (("default_timeout_ms", "default_timeout_ms"),
              ("default_retries", "default_retries"),
              ("watchdog_ms", "watchdog_ms"),
              ("min_interval_ms", "min_interval_ms"),
              ("late_reply_window_ms", "late_reply_window_ms"),
              ("max_in_flight", "max_in_flight"))
    for key, spelled in simple:
        if key in m:
            options.append((200 + [k for k, _ in simple].index(key),
                            "%s<%d>" % (spelled, c.integer(
                                m[key], path + "." + key, 0, 4294967295))))
    if "keepalive" in m:
        km = c.members(m["keepalive"], path + ".keepalive",
                       ("row", "period_ms"), ("row", "period_ms"))
        if "row" in km and "period_ms" in km:
            name = row_ref(km["row"], path + ".keepalive.row")
            options.append((300, "keepalive<typename P::%s_t, %d>" % (
                name, c.integer(km["period_ms"], path + ".keepalive.period_ms",
                                1, 4294967295))))
    if "layer_set" in m:
        names = [layer.name for layer in model.layers]
        chosen = []
        for i, item in enumerate(c.array(m["layer_set"], path + ".layer_set")):
            name = c.text(item, "%s.layer_set[%d]" % (path, i))
            if name not in names:
                c.error(item, "%s.layer_set[%d]" % (path, i),
                        "'%s' is no layer%s" % (name, close_match(name, names)))
            chosen.append(name)
        options.append((400, "layer_set<%s>" % ", ".join(chosen)))
    model.dialogue_options = options


def check_identity(context, node, path):
    c = context.check
    model = context.model
    m = c.members(node, path, ("row", "refuse_when", "model", "firmware",
                               "serial_number", "layer", "cpp"))
    model.uses_transport = True
    row_name = model.dialogue_identify
    if "row" in m:
        name = c.text(m["row"], path + ".row")
        if row_name is not None and name != row_name:
            c.error(m["row"], path + ".row", "'%s' is not the row of "
                    "dialogue.identify_with ('%s')" % (name, row_name))
        else:
            row_name = name
    if row_name is None:
        c.error(node, path, "the row of the identity is missing (name it in "
                "'row' or in 'dialogue.identify_with')")
        return
    row = row_by_id(context, row_name)
    if row is None:
        c.error(m.get("row", node), path + ".row", "'%s' is no row%s" % (
            row_name, close_match(row_name, [r.ident for layer in
                                             model.layers for r in
                                             layer.rows])))
        return
    model.identity = {"row": row_name, "lines": [], "cpp": None}
    if model.dialogue_identify is None:
        model.dialogue_identify = row_name
    if "cpp" in m:
        for key in m:
            if key not in ("cpp", "row"):
                c.error(node.keys.get(key, m[key]), path,
                        "'%s' is read by the generated reader; with 'cpp' "
                        "the reader is yours" % key)
        model.identity["cpp"] = c.text(m["cpp"], path + ".cpp")
        return
    if row.reply.layout is None:
        c.error(m.get("row", node), path + ".row",
                "the reply of %s is no layout (the identity is read from its "
                "fields)" % row_name)
        return
    fields = dict((f.name, f) for f in row.reply.layout.fields)

    def field_of(item, where, integer_only=True):
        name = c.text(item, where)
        field = fields.get(name)
        if field is None:
            c.error(item, where, "'%s' is no field of the reply of %s%s" % (
                name, row_name, close_match(name, fields)))
            return None
        if integer_only and not field.integer:
            c.error(item, where, "'%s' is no plain integer field (scaled, "
                    "enumerated and text fields are read with a 'cpp' "
                    "reader)" % name)
            return None
        return field

    lines = model.identity["lines"]
    if "refuse_when" in m:
        rm = c.members(m["refuse_when"], path + ".refuse_when",
                       ("field", "equals"), ("field", "equals"))
        if "field" in rm and "equals" in rm:
            field = field_of(rm["field"], path + ".refuse_when.field")
            number = c.integer(rm["equals"], path + ".refuse_when.equals")
            if field is not None:
                bound = 1 << (field.bits - (0 if field.unsigned else 1))
                low, high = (0 if field.unsigned else -bound), bound - 1
                if number < 0 and field.unsigned:
                    c.error(rm["equals"], path + ".refuse_when.equals",
                            "the field '%s' is unsigned" % field.name)
                elif not low <= number <= high:
                    c.error(rm["equals"], path + ".refuse_when.equals",
                            "%d does not fit the field '%s' (%s: %d to %d)"
                            % (number, field.name, field.type_name, low, high))
                lines.append((
                    "if (reply.%s () == %s)\n  return "
                    "::lumex::core::protocol::error::make_error_code (\n"
                    "      ::lumex::core::protocol::error::protocol_errc::"
                    "invalid_value);" % (field.ident, int_literal(number))))
    for key in ("model", "serial_number", "layer"):
        if key in m:
            template = c.text(m[key], path + "." + key)
            expression = template_expression(c, m[key], path + "." + key,
                                             template, field_of)
            if expression is not None:
                lines.append("identity.%s = %s;" % (key, expression))
    if "firmware" in m:
        item = m["firmware"]
        if isinstance(item.value, int) and not isinstance(item.value, bool) \
                or isinstance(item.value, str) and INTEGER.match(item.value):
            lines.append("identity.firmware = %su;" % c.integer(
                item, path + ".firmware", 0, 4294967295))
        else:
            field = field_of(item, path + ".firmware")
            if field is not None:
                lines.append("identity.firmware = static_cast<std::uint32_t> "
                             "(reply.%s ());" % field.ident)


def template_expression(c, node, where, template, field_of):
    """The C++ expression of a template string: text with {field} holes."""
    pieces = []
    literal = []
    i = 0
    while i < len(template):
        ch = template[i]
        if ch == "{" and template[i:i + 2] == "{{":
            literal.append("{")
            i += 2
        elif ch == "}" and template[i:i + 2] == "}}":
            literal.append("}")
            i += 2
        elif ch == "{":
            end = template.find("}", i)
            if end < 0:
                c.error(node, where, "a '{' is not closed (write '{{' for a "
                        "brace)")
                return None
            if literal:
                pieces.append(("text", "".join(literal)))
                literal = []
            field = field_of(Node(template[i + 1:end], node.line, node.col),
                             where)
            if field is None:
                return None
            pieces.append(("field", field))
            i = end + 1
        elif ch == "}":
            c.error(node, where, "a '}' without a '{' (write '}}' for a brace)")
            return None
        else:
            literal.append(ch)
            i += 1
    if literal:
        pieces.append(("text", "".join(literal)))
    parts = []
    for kind, value in pieces:
        if kind == "text":
            parts.append("std::string (%s)" % cstr(value) if not parts
                         else cstr(value))
        else:
            cast = "unsigned long long" if value.unsigned else "long long"
            text = "std::to_string (static_cast<%s> (reply.%s ()))" % (
                cast, value.ident)
            parts.append(text)
    if not parts:
        return "std::string ()"
    if pieces[0][0] == "field":
        return " + ".join(parts) if len(parts) > 1 else parts[0]
    return " + ".join(parts)


def inherit_header(layer, base):
    """The header of a derived layer names only what it changes: the layout,
    the key reader and the key width it does not name are those of the layer it
    extends. A key reader of its own drops the old width (the width belongs to
    the old reader) unless the layer names a width too."""
    if "layout" not in layer.named:
        layer.layout_cpp = base.layout_cpp
    if "key" not in layer.named:
        layer.key_reader = base.key_reader
        layer.key_radix = base.key_radix
        if "key_width" not in layer.named:
            layer.key_width_text = base.key_width_text
            layer.key_bytes = base.key_bytes


def finish_layers(context):
    c = context.check
    model = context.model
    state_enum = model.state_enum
    if state_enum is None:
        if "state" in context.enums:
            state_enum = "state"
        elif len(context.enums) == 1:
            state_enum = list(context.enums)[0]
    seen_rows = {}
    effective = {}  # layer name -> the layer whose header it speaks
    for layer in model.layers:
        if layer.has_header and layer.extends is not None:
            inherit_header(layer, effective[layer.extends])
        head = layer if (layer.has_header or layer.extends is None) \
            else effective[layer.extends]
        effective[layer.name] = head
        inherited = dict(seen_rows.get(layer.extends, {}))
        visible = dict(inherited)
        for row in layer.rows:
            resolve_row_options(context, layer, row, state_enum, visible)
            if row.key is not None and row.key[0] == "int":
                key_at = row.key_node
                if head.key_radix is not None:
                    digits, radix = head.key_radix
                    if row.key[1] >= radix ** digits:
                        c.error(key_at, row.path + ".key",
                                "key %s of '%s' does not fit %d digit%s of "
                                "radix %d (layer %s)" % (
                                    row.key[2], row.ident, digits,
                                    "" if digits == 1 else "s", radix,
                                    head.name))
                elif head.key_bytes is not None \
                        and row.key[1] >= 256 ** head.key_bytes:
                    c.error(key_at, row.path + ".key",
                            "key %s of '%s' does not fit the key width of "
                            "layer %s (%d byte%s)" % (
                                row.key[2], row.ident, head.name,
                                head.key_bytes,
                                "" if head.key_bytes == 1 else "s"))
            # A key is also taken by a row of the base that this layer does
            # not replace.
            for other_id, other in inherited.items():
                if other_id != row.ident and row.key is not None \
                        and other.key is not None \
                        and other.key[:2] == row.key[:2]:
                    c.error(row.key_node, row.path + ".key",
                            "the key %s of '%s' is also the key of '%s' of an "
                            "earlier layer" % (row.key[2], row.ident,
                                               other_id))
            visible[row.ident] = row
        seen_rows[layer.name] = visible


def resolve_row_options(context, layer, row, state_enum, visible):
    c = context.check
    resolved = []
    known = [r.ident for lay in context.model.layers
             for r in lay.rows]
    before = layer.rows[:layer.rows.index(row)]
    earlier = set(visible) | set(r.ident for r in before)
    for option in row.options:
        kind = option[0]
        if kind == "state":
            node_items, where = option[2], option[3]
            if state_enum is not None and state_enum not in context.enums:
                continue  # reported where dialogue.state_enum names it
            if state_enum is None:
                c.error(row.node, where, "accepted_in needs an enumeration of "
                        "states: name it in dialogue.state_enum")
                continue
            enum = context.enums[state_enum]
            names = [n for n, _ in enum.values]
            spelled = []
            for item, name in node_items:
                if name not in names:
                    c.error(item, where, "'%s' is no value of enum %s%s"
                            % (name, state_enum, close_match(name, names)))
                spelled.append("%s::%s" % (state_enum, name))
            if spelled:
                resolved.append("accepted_in (%s)" % ", ".join(spelled))
            else:
                c.error(row.node, where, "at least one state expected")
        elif kind == "row":
            value, where = option[2], option[3]
            name = c.text(value, where)
            if name not in known:
                c.error(value, where, "'%s' is no row%s"
                        % (name, close_match(name, known)))
            elif name not in earlier:
                c.error(value, where, "'%s' is written after this row (a row "
                        "that an option names comes first, or from the base "
                        "layer)" % name)
            resolved.append("%s<%s_t> ()" % (option[1], name))
        else:
            resolved.append(option[2])
    row.options = resolved


# --- the emitter -------------------------------------------------------------


def header_text(model, source_name):
    out = []
    w = out.append
    ns = model.namespace
    # The length of every part comes first: a::b_c and a_b::c, lamp and Lamp
    # are different guards.
    guard = "LUMEX_GENERATED_%s_HPP" % "_".join("%d%s" % (len(p), p)
                                                for p in ns)
    out.extend(comment_lines("Generated by lumex_protocol_gen.py from %s: do "
                             "not edit." % " ".join(source_name.splitlines())))
    if model.description:
        out.extend(comment_lines(model.description))
    w("#ifndef %s" % guard)
    w("#define %s" % guard)
    w("")
    std = ["<cstddef>", "<cstdint>"]
    if model.uses_ratio:
        std.append("<ratio>")
    if model.identity and not model.identity["cpp"]:
        std += ["<string>", "<system_error>"]
    for header in sorted(std):
        w("#include " + header)
    w("")
    if model.uses_transport:
        w('#include "lumex/applied/transport/LumexTransport"')
    if model.uses_framing:
        w('#include "lumex/core/framing/LumexFraming"')
    w('#include "lumex/core/protocol/LumexProtocol"')
    if model.uses_reflected:
        w('#include "lumex/core/reflection/reflected_enum/LumexReflectedEnum.hpp"')
    w("")
    for part in ns:
        w("namespace %s" % part)
        w("{")
    for enum in model.enums:
        emit_enum(w, enum)
    for layout in model.layouts:
        names = ", ".join(
            f.ident if not f.escaped else "(%s, %s)" % (f.ident, cstr(f.name))
            for f in layout.fields)
        w("LUMEX_PROTOCOL_LAYOUT (%s, (%s), (%s));" % (
            layout.name, ", ".join(f.cpp for f in layout.fields), names))
        w("")
    dialogue = emit_dialogue(w, model)
    for layer in model.layers:
        emit_layer(w, model, layer, dialogue)
    for _ in ns:
        w("} // namespace")
    w("")
    w("#endif // !%s" % guard)
    return "\n".join(out) + "\n"


def emit_enum(w, enum):
    storage = ENUM_TYPES[enum.storage][0]
    if enum.reflected:
        w("LUMEX_DEFINE_REFLECTED_ENUM (%s, %s, %s)" % (
            enum.name, storage, ", ".join("(%s, %s)" % (name, int_literal(number))
                                          for name, number in enum.values)))
    else:
        w("enum class %s : %s" % (enum.name, storage))
        w("{")
        for index, (name, number) in enumerate(enum.values):
            w("  %s = %s%s" % (name, int_literal(number),
                               "," if index + 1 < len(enum.values) else ""))
        w("};")
    w("")


def emit_dialogue(w, model):
    """The struct both layers' headers derive from; returns its name or None."""
    if not model.uses_transport:
        return None
    prefix = "::lumex::applied::transport::protocol::"
    reader = None
    if model.identity and model.identity["cpp"]:
        reader = model.identity["cpp"]
    elif model.identity:
        reader = "identity_reader_t"
        w("struct identity_reader_t")
        w("{")
        w("  template <typename Reply>")
        w("  static std::error_code")
        w("  read (Reply const &reply, %sidentity_t &identity)" % prefix)
        w("  {")
        for line in model.identity["lines"]:
            w("    " + line.replace("\n", "\n    "))
        w("    return std::error_code ();")
        w("  }")
        w("};")
        w("")
    options = list(model.dialogue_options)
    identify = model.dialogue_identify
    if identify is not None:
        options.insert(0, (0, "identify_with<typename P::%s_t%s>" % (
            identify, ", " + reader if reader else "")))
    options.sort(key=lambda o: o[0])
    # Forward declarations of the layers a layer_set names.
    if any(o[1].startswith("layer_set") for o in options):
        for layer in model.layers:
            w("struct %s;" % layer.name)
        w("")
    w("struct dialogue_t")
    w("{")
    w("  using lumex_vocabulary = %sdialogue::vocabulary_t;" % prefix)
    if options:
        w("  template <typename P>")
        w("  using dialogue_options = %sdialogue::options<%s>;" % (
            prefix, ", ".join("%sdialogue::%s" % (prefix, o[1])
                              for o in options)))
    w("};")
    w("")
    return "dialogue_t"


def macro_name(model, layer, suffix):
    return "_".join([p.upper() for p in model.namespace]
                    + [layer.name.upper(), suffix])


def emit_layer(w, model, layer, dialogue):
    base = layer.extends
    rows_macro = macro_name(model, layer, "ROWS" if layer.rows else "NO_ROWS")
    w("// clang-format off")
    w("#define %s(LUMEX_ROW_, LUMEX_ROW_AS_)%s" % (
        rows_macro, " \\" if layer.rows else ""))
    for index, row in enumerate(layer.rows):
        w("  %s%s" % (row_text(row), " \\" if index + 1 < len(layer.rows)
                      else ""))
    w("// clang-format on")
    w("")
    header = None
    if layer.has_header or base is None:
        header = "%s_header_t" % layer.name
        parent = " : %s" % dialogue if dialogue else ""
        w("struct %s%s" % (header, parent))
        w("{")
        if layer.layout_cpp:
            w("  using layout_type = %s;" % layer.layout_cpp)
        if layer.key_reader:
            w("  using key_reader = %s;" % layer.key_reader)
        if layer.key_width_text:
            w("  static LUMEX_CONSTEXPR std::size_t key_width = %s;"
              % layer.key_width_text)
        w("};")
        w("")
    wire = None
    if layer.wire is not None:
        wire = "%s_wire_t" % layer.name
        emit_wire(w, wire, layer.wire)
    elif base is None:
        wire = "%s_no_wire_t" % layer.name
        w("struct %s" % wire)
        w("{")
        w("};")
        w("")
    if base is None:
        w("LUMEX_PROTOCOL_DEFINE (%s, %s, %s, %s);" % (layer.name, wire, header,
                                                       rows_macro))
    elif wire is None and header is None:
        w("LUMEX_PROTOCOL_EXTEND (%s, %s, %s);" % (layer.name, base, rows_macro))
    else:
        w("LUMEX_PROTOCOL_EXTEND_FRAMED (%s, %s, %s, %s, %s);" % (
            layer.name, base, wire or "%s::framing_type" % base,
            header or "%s::header_type" % base, rows_macro))
    w("#undef %s" % rows_macro)
    w("")


def row_text(row):
    fields = "(%s)" % ", ".join(f.cpp for f in row.request)
    names = "(%s)" % ", ".join(
        f.ident if not f.escaped else "(%s, %s)" % (f.ident, cstr(f.name))
        for f in row.request)
    parts = [row.key[2], cstr(row.description), fields, names, row.reply.text,
             "(%s)" % ", ".join(row.options)]
    if row.spec_name is None:
        return "LUMEX_ROW_ (%s, %s)" % (row.ident, ", ".join(parts))
    return "LUMEX_ROW_AS_ (%s, %s, %s)" % (row.ident, cstr(row.spec_name),
                                           ", ".join(parts))


def emit_wire(w, name, wire):
    w("struct %s" % name)
    w("{")
    if wire["kind"] == "cpp":
        w("  using codec_type = %s;" % wire["codec"])
        w("")
        w("  static codec_type")
        w("  make_codec ()")
        w("  {")
        w("    %s" % (wire["make"] if wire["make"] and
                      wire["make"].lstrip().startswith("return")
                      else "return %s;" % (wire["make"] or "codec_type ()")))
        w("  }")
    else:
        w("  using codec_type = %s;" % wire["codec"])
        w("")
        w("  static codec_type")
        w("  make_codec ()")
        w("  {")
        if wire["options"]:
            w("    %s options;" % wire["options_type"])
            for line in wire["options"]:
                w("    " + line)
            w("    return codec_type (options);")
        else:
            w("    return codec_type ();")
        w("  }")
    if wire["report_id"] is not None:
        w("")
        w("  static std::uint8_t")
        w("  report_id ()")
        w("  {")
        w("    return %d;" % wire["report_id"])
        w("  }")
    w("};")
    w("")


# --- the command line --------------------------------------------------------


def generate(path, lumex_include=None, warn=None):
    """(header text, error lines): the text is None when there are errors."""
    header = find_platform_header(lumex_include)
    platform_macros = read_platform_macros(header) if header else None
    if header is None and warn is not None:
        warn("warning: LumexProtocolPlatformMacros.hpp not found (give "
             "--lumex-include): the platform macro names are not checked here")
    checker = Checker(path, platform_macros)
    try:
        root = read_description(path)
    except DescriptionError as error:
        if error.line == 0:
            return None, ["%s: error: %s" % (os.path.basename(path),
                                             error.message)]
        return None, ["%s:%d:%d: error: %s" % (os.path.basename(path),
                                               error.line, error.col,
                                               error.message)]
    except OSError as error:
        return None, ["%s: error: %s" % (os.path.basename(path),
                                         error.strerror or error)]
    model = check_description(root, checker)
    if model is None:
        return None, checker.lines()
    return header_text(model, os.path.basename(path)), []


def run(argv=None):
    parser = argparse.ArgumentParser(
        prog="lumex_protocol_gen.py",
        description="Writes the C++ table of a protocol from a JSON or XML "
        "description (schema version %d)." % SCHEMA_VERSION)
    parser.add_argument("description", help="the description (.json or .xml)")
    parser.add_argument("-o", "--output", required=True, metavar="HEADER",
                        help="the header to write")
    parser.add_argument("--check", action="store_true",
                        help="write nothing: exit 1 when HEADER is not what "
                        "the description gives")
    parser.add_argument("--lumex-include", metavar="DIR",
                        help="the include directory of LumexLib (for the "
                        "list of platform macro names)")
    args = parser.parse_args(argv)

    def warn(message):
        sys.stderr.write(os.path.basename(args.description) + ": " + message
                         + "\n")

    text, errors = generate(args.description, args.lumex_include, warn)
    if errors:
        for line in errors:
            sys.stderr.write(line + "\n")
        return 1
    current = None
    if os.path.isfile(args.output):
        with open(args.output, "rb") as stream:
            # A checkout may have changed the line ends of a header kept in
            # the source tree (core.autocrlf): they are not a difference.
            current = stream.read().replace(b"\r\n", b"\n")
    wanted = text.encode("utf-8")
    if args.check:
        if current == wanted:
            return 0
        sys.stderr.write("%s: error: %s is %s the description\n" % (
            os.path.basename(args.description), args.output,
            "not what" if current is not None else "missing for"))
        return 1
    if current != wanted:
        directory = os.path.dirname(os.path.abspath(args.output))
        try:
            if not os.path.isdir(directory):
                os.makedirs(directory)
            with open(args.output, "wb") as stream:
                stream.write(wanted)
        except OSError as error:
            sys.stderr.write("%s: error: cannot write %s: %s\n" % (
                os.path.basename(args.description), args.output,
                error.strerror or error))
            return 1
    return 0


def main(argv=None):
    """run, with a last guard: a defect of this script is one line and exit
    code 1, never a traceback (the tests look for every input that makes the
    guard work, and fix the defect)."""
    arguments = sys.argv[1:] if argv is None else list(argv)
    try:
        return run(arguments)
    except SystemExit:
        raise
    except Exception as error:  # pylint: disable=broad-except
        names = [a for a in arguments if not a.startswith("-")]
        sys.stderr.write(
            "%s: error: internal error (%s%s): the generator has a defect, "
            "please report the description\n" % (
                os.path.basename(names[0]) if names
                else "lumex_protocol_gen.py", type(error).__name__,
                ": " + str(error).splitlines()[0] if str(error) else ""))
        return 1


if __name__ == "__main__":
    sys.exit(main())
