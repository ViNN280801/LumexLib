# The readers: positions of values, syntax errors, both formats giving the
# same model, text encodings and line ends.
import os
import re
import unittest

from support import BASE, DATA, EXAMPLES, errors, gen, replaced, write


def parse_json(text):
    return gen.read_json(text)


class JsonReader(unittest.TestCase):
    def test_values_keep_their_position(self):
        root = parse_json('{\n  "a": [1,\n    2],\n  "b": "x"\n}')
        self.assertEqual((root.line, root.col), (1, 1))
        self.assertEqual(root.keys["a"], (2, 3))
        a = root.value["a"]
        self.assertEqual((a.line, a.col), (2, 8))
        self.assertEqual((a.value[1].line, a.value[1].col), (3, 5))
        self.assertEqual(root.keys["b"], (4, 3))

    def test_escapes_and_unicode(self):
        root = parse_json('{"a": "x\\n\\"\\u00e9\\\\"}')
        self.assertEqual(root.value["a"].value, 'x\n"é\\')

    def test_numbers(self):
        root = parse_json('[0, -3, 12, 1.5, 2e3, true, false, null]')
        self.assertEqual([n.value for n in root.value],
                         [0, -3, 12, 1.5, 2000.0, True, False, None])

    def check_syntax(self, text, line, col, message):
        with self.assertRaises(gen.DescriptionError) as raised:
            parse_json(text)
        self.assertEqual((raised.exception.line, raised.exception.col,
                          raised.exception.message), (line, col, message))

    def test_missing_comma(self):
        self.check_syntax('{\n  "a": 1\n  "b": 2\n}', 3, 3,
                          "',' or '}' expected")

    def test_trailing_text(self):
        self.check_syntax('{} x', 1, 4, "text after the end of the document")

    def test_unterminated_string(self):
        self.check_syntax('{"a": "x', 1, 9, "unterminated string")

    def test_member_name_without_quotes(self):
        self.check_syntax('{a: 1}', 1, 2, "a member name in quotes expected")

    def test_member_given_twice(self):
        self.check_syntax('{"a": 1,\n "a": 2}', 2, 2, "member 'a' given twice")

    def test_unknown_escape(self):
        self.check_syntax('{"a": "\\q"}', 1, 9, "unknown escape '\\q'")

    def test_syntax_error_line_of_a_file(self):
        text = '{\n  "lumex_protocol": 1,\n  "namespace": "x" "y"\n}'
        self.assertEqual(errors(text, "syntax.json"), [
            "syntax.json:3:20: error: ',' or '}' expected"])

    def test_a_byte_order_mark_and_crlf(self):
        header, lines = gen.generate(write("\ufeff" + BASE.replace("\n", "\r\n")))
        self.assertEqual(lines, [])

    def test_crlf_does_not_move_a_column(self):
        bad = BASE.replace('"retries": 2', '"retry": 2')
        self.assertEqual(errors(bad.replace("\n", "\r\n")), errors(bad))

    def test_not_utf8(self):
        path = write("")
        with open(path, "wb") as stream:
            stream.write(b'{"a": "\xff"}')
        header, lines = gen.generate(path)
        self.assertEqual(lines, ["vent.protocol.json: error: not UTF-8 text "
                                 "(invalid start byte)"])

    def test_unknown_extension(self):
        header, lines = gen.generate(write("{}", "vent.protocol.yaml"))
        self.assertEqual(len(lines), 1)
        self.assertIn("no reader for '.yaml' (known: .json, .xml)", lines[0])

    def test_missing_file(self):
        header, lines = gen.generate(os.path.join("no", "such.json"))
        self.assertEqual(len(lines), 1)
        self.assertIn("such.json: error:", lines[0])


class JsonReaderLimits(unittest.TestCase):
    """What a hostile or careless file may hold: no input ends in a Python
    traceback."""

    def check_syntax(self, text, line, col, message):
        with self.assertRaises(gen.DescriptionError) as raised:
            parse_json(text)
        self.assertEqual((raised.exception.line, raised.exception.col,
                          raised.exception.message), (line, col, message))

    def test_a_surrogate_pair_is_one_character(self):
        root = parse_json('{"a": "x\\ud83d\\ude00y"}')
        self.assertEqual(root.value["a"].value, "x\U0001F600y")

    def test_a_lone_high_surrogate_is_an_error(self):
        self.check_syntax('{"a": "x\\ud83dy"}', 1, 9,
                          "a lone surrogate in a \\u escape (a character "
                          "above U+FFFF is a pair of them)")

    def test_a_high_surrogate_before_another_escape_is_an_error(self):
        self.check_syntax('{"a": "\\ud83d\\u0041"}', 1, 8,
                          "a lone surrogate in a \\u escape (a character "
                          "above U+FFFF is a pair of them)")

    def test_a_lone_low_surrogate_is_an_error(self):
        self.check_syntax('{"a": "\\ude00"}', 1, 8,
                          "a lone surrogate in a \\u escape (a character "
                          "above U+FFFF is a pair of them)")

    def test_a_description_with_an_emoji_is_read(self):
        text = BASE.replace('"namespace": "vent",',
                            '"namespace": "vent", "description": "hi \\ud83d\\ude00",')
        header, lines = gen.generate(write(text))
        self.assertEqual(lines, [])
        self.assertIn("// hi \U0001F600\n", header)

    def test_nesting_has_a_limit(self):
        for text in ("[" * 70, '{"a":' * 70, "[" * 100000):
            with self.assertRaises(gen.DescriptionError) as raised:
                parse_json(text)
            self.assertEqual(raised.exception.line, 1)
            self.assertEqual(raised.exception.message,
                             "nested more than %d levels" % gen.MAX_DEPTH)

    def test_the_nesting_limit_is_exact(self):
        parse_json("[" * gen.MAX_DEPTH + "]" * gen.MAX_DEPTH)
        with self.assertRaises(gen.DescriptionError):
            parse_json("[" * (gen.MAX_DEPTH + 1) + "]" * (gen.MAX_DEPTH + 1))

    def test_an_integer_of_many_digits_is_an_error_not_a_crash(self):
        self.check_syntax('{"a": %s}' % ("9" * 5000), 1, 7,
                          "an integer of more than %d digits" % gen.MAX_DIGITS)

    def test_an_integer_text_of_many_digits_is_an_error(self):
        text = replaced('"key": "0x03"', '"key": "%s"' % ("9" * 5000))
        lines = errors(text)
        self.assertEqual(len(lines), 1)
        self.assertIn("rows[2].key: ", lines[0])
        self.assertIn("too many digits", lines[0])


class XmlReader(unittest.TestCase):
    def test_syntax_error_position(self):
        xml = '<protocol>\n  <layout name="a">\n</protocol>\n'
        lines = errors(xml, "bad.xml")
        self.assertEqual(lines, ["bad.xml:3:3: error: mismatched tag"])

    def test_syntax_error_column_is_one_based(self):
        self.assertEqual(errors("<protocol>\n<<", "bad.xml"),
                         ["bad.xml:2:2: error: not well-formed (invalid token)"])
        self.assertEqual(errors("<protocol", "bad.xml"),
                         ["bad.xml:1:1: error: unclosed token"])

    def test_a_doctype_is_refused(self):
        xml = '<!DOCTYPE protocol>\n<protocol lumex_protocol="1"/>\n'
        self.assertEqual(errors(xml, "bad.xml"), [
            "bad.xml:1:1: error: a DOCTYPE is not read (no entities, no "
            "DTD): remove it"])

    def test_an_unknown_encoding_is_a_positioned_error(self):
        xml = '<?xml version="1.0" encoding="nope"?><protocol/>'
        self.assertEqual(errors(xml, "bad.xml"), [
            "bad.xml:1:1: error: the encoding of the XML declaration is "
            "unknown (the description is UTF-8 text)"])

    def test_entity_declarations_are_refused_before_they_grow(self):
        laughs = ['<!ENTITY a0 "lol">']
        for n in range(1, 10):
            laughs.append('<!ENTITY a%d "%s">' % (n, ("&a%d;" % (n - 1)) * 10))
        xml = ('<?xml version="1.0"?>\n<!DOCTYPE protocol [\n%s\n]>\n'
               '<protocol namespace="&a9;"/>\n' % "\n".join(laughs))
        lines = errors(xml, "bad.xml")
        self.assertEqual(len(lines), 1)
        self.assertTrue(lines[0].startswith("bad.xml:2:1: error: a DOCTYPE is "
                                            "not read"), lines)

    def test_an_element_nested_too_deep_is_an_error(self):
        xml = "<protocol>" + "<a>" * 200 + "</a>" * 200 + "</protocol>"
        lines = errors(xml, "bad.xml")
        self.assertEqual(len(lines), 1)
        self.assertIn("nested more than %d levels" % gen.MAX_DEPTH, lines[0])
        deep = "<protocol>" + "<a>" * 100000
        lines = errors(deep, "bad.xml")
        self.assertEqual(len(lines), 1)
        self.assertIn("nested more than", lines[0])

    def test_the_root_is_protocol(self):
        self.assertEqual(errors("<proto/>", "bad.xml"), [
            "bad.xml:1:1: error: <protocol> expected, not <proto>"])

    def test_a_member_given_twice(self):
        xml = ('<protocol lumex_protocol="1" namespace="x">\n'
               '  <dialogue/>\n  <dialogue/>\n</protocol>\n')
        self.assertEqual(errors(xml, "bad.xml"), [
            "bad.xml:3:3: error: <dialogue> given twice (or as an attribute "
            "too)"])

    def test_an_element_has_the_position_of_its_tag(self):
        root = gen.read_xml('<protocol>\n  <enum name="e">\n    <value '
                            'name="a" value="1"/>\n  </enum>\n</protocol>')
        enum = root.value["enums"].value[0]
        self.assertEqual((enum.line, enum.col), (2, 3))
        value = enum.value["values"].value["a"]
        self.assertEqual((value.line, value.col), (3, 5))

    def test_space_separated_lists(self):
        root = gen.read_xml('<protocol><row><options accepted_in="a b"/>'
                            '</row></protocol>')
        options = root.value["rows"].value[0].value["options"]
        self.assertEqual([n.value for n in options.value["accepted_in"].value],
                         ["a", "b"])


class XmlModels(unittest.TestCase):
    """A model name with a space cannot be one word of the attribute: the
    elements <model> are the other way to write the list."""

    def kiln(self, options):
        with open(os.path.join(DATA, "kiln.protocol.xml"),
                  encoding="utf-8") as stream:
            text = stream.read()
        old = '<options idempotent="true" retries="3" firmware="1 9" models="K1 K2"/>'
        self.assertIn(old, text)
        return gen.generate(write(text.replace(old, options, 1),
                                  "kiln.protocol.xml"), None)

    def test_a_model_with_a_space(self):
        header, lines = self.kiln(
            '<options idempotent="true"><model>Stage Kiln 1</model>'
            '<model>K2</model></options>')
        self.assertEqual(lines, [])
        self.assertIn('model ("Stage Kiln 1", "K2")', header)

    def test_the_attribute_still_works(self):
        header, lines = self.kiln('<options models="K1 K2"/>')
        self.assertEqual(lines, [])
        self.assertIn('model ("K1", "K2")', header)

    def test_an_element_may_not_have_attributes(self):
        header, lines = self.kiln('<options><model name="K1"/></options>')
        self.assertTrue(lines)


class BothFormats(unittest.TestCase):
    """The same device in JSON and in XML gives the same header (but for the
    namespace and the name of the file)."""

    def normalised(self, name, fmt):
        header, lines = gen.generate(os.path.join(EXAMPLES, name))
        self.assertEqual(lines, [])
        header = header.replace("LAMP_" + fmt.upper(), "LAMP_X").replace(
            "%dlamp_%s" % (5 + len(fmt), fmt), "9lamp_x").replace(
            "lamp_" + fmt, "lamp_x").replace(
            "lamp.protocol." + fmt, "lamp.protocol.F").replace(
            fmt.upper() + " instead", "F instead").replace(
            " in %s instead" % fmt.upper(), " in F instead")
        return re.sub(r"described in \w+ instead", "described in F instead",
                      header)

    def test_the_lamp_in_both_formats(self):
        self.assertEqual(self.normalised("lamp.protocol.json", "json"),
                         self.normalised("lamp.protocol.xml", "xml"))


if __name__ == "__main__":
    unittest.main()
