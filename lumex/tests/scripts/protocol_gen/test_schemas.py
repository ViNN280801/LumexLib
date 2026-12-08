# The JSON Schema and the XSD that ship for editors accept the example
# descriptions, refuse a typo, and the generator's own lists match the C++ side.
import json
import os
import re
import unittest

import copy

from support import DATA, EXAMPLES, ROOT, gen, write

TOOLS = os.path.join(ROOT, "Scripts", "ProtocolTools")
GOOD_JSON = [os.path.join(EXAMPLES, "lamp.protocol.json"),
             os.path.join(DATA, "kiln.protocol.json")]
GOOD_XML = [os.path.join(EXAMPLES, "lamp.protocol.xml"),
            os.path.join(DATA, "kiln.protocol.xml")]

try:
    import jsonschema
except ImportError:  # the schema tests are for an interpreter that has it
    jsonschema = None
try:
    from lxml import etree
except ImportError:
    etree = None


@unittest.skipIf(jsonschema is None, "no jsonschema module")
class JsonSchema(unittest.TestCase):
    def validator(self):
        with open(os.path.join(TOOLS, "lumex-protocol-1.schema.json")) as s:
            schema = json.load(s)
        cls = getattr(jsonschema, "Draft7Validator", None) \
            or jsonschema.Draft4Validator
        cls.check_schema(schema)
        return cls(schema)

    def load(self, path):
        with open(path, encoding="utf-8") as stream:
            return json.load(stream)

    def test_the_examples_are_valid(self):
        for path in GOOD_JSON:
            self.assertEqual(list(self.validator().iter_errors(self.load(path))),
                             [], path)

    def test_a_typo_in_an_option_is_refused(self):
        d = self.load(GOOD_JSON[0])
        d["rows"][1]["options"]["retry"] = 2
        self.assertTrue(list(self.validator().iter_errors(d)))

    def test_a_wrong_version_is_refused(self):
        d = self.load(GOOD_JSON[0])
        d["lumex_protocol"] = 2
        self.assertTrue(list(self.validator().iter_errors(d)))

    def test_sixty_one_fields_are_refused(self):
        d = self.load(GOOD_JSON[0])
        d["layouts"][0]["fields"] = [{"name": "f%d" % i, "type": "u8"}
                                     for i in range(61)]
        self.assertTrue(list(self.validator().iter_errors(d)))

    def test_a_row_needs_a_key(self):
        d = self.load(GOOD_JSON[0])
        del d["rows"][0]["key"]
        self.assertTrue(list(self.validator().iter_errors(d)))

    def delimiter_errors(self, value, key="rx_delimiter"):
        d = self.load(GOOD_JSON[1])
        stage = d["layers"][0]["wire"]["pipeline"][0]["delimiter"]
        stage[key] = value
        return list(self.validator().iter_errors(d))

    def test_delimiter_bytes_are_numbers(self):
        self.assertEqual(self.delimiter_errors([2, 255, 0x80]), [])
        self.assertEqual(self.delimiter_errors([], "rx_start"), [])
        for bad in ("\r\n", [256], [-1], ["13"], [], list(range(17))):
            self.assertTrue(self.delimiter_errors(bad), bad)
        self.assertTrue(self.delimiter_errors([], "tx_suffix"))
        self.assertTrue(self.delimiter_errors("\r\n", "rx_start"))

    def agree(self, change, name):
        """The generator and the schema both accept, or both refuse."""
        d = copy.deepcopy(self.load(GOOD_JSON[0]))
        change(d)
        header, lines = gen.generate(write(json.dumps(d, indent=1)), None)
        valid = not list(self.validator().iter_errors(d))
        self.assertEqual(valid, not lines, (name, lines[:1]))
        return valid

    def test_the_schema_and_the_generator_agree(self):
        refused = (
            ("two wire kinds", lambda d: d["layers"][0]["wire"].update(slip={})),
            ("key and key_text", lambda d: d["rows"][0].update(key_text="AB")),
            ("cpp and type",
             lambda d: d["layouts"][0]["fields"][0].update(cpp="x")),
            ("a pipeline of the delimiter alone", lambda d: d["layers"][0][
                "wire"].update(pipeline=d["layers"][0]["wire"]["pipeline"][:1])),
            ("version 2", lambda d: d.update(lumex_protocol=2)))
        accepted = (
            ("the version as text", lambda d: d.update(lumex_protocol="1")),
            ("nothing changed", lambda d: None))
        for name, change in refused:
            self.assertFalse(self.agree(change, name), name)
        for name, change in accepted:
            self.assertTrue(self.agree(change, name), name)


@unittest.skipIf(etree is None, "no lxml module")
class Xsd(unittest.TestCase):
    def schema(self):
        return etree.XMLSchema(etree.parse(os.path.join(
            TOOLS, "lumex-protocol-1.xsd")))

    def test_the_examples_are_valid(self):
        schema = self.schema()
        for path in GOOD_XML:
            self.assertTrue(schema.validate(etree.parse(path)),
                            "%s: %s" % (path, schema.error_log))

    def test_a_typo_in_an_option_is_refused(self):
        document = etree.parse(GOOD_XML[0])
        options = document.getroot().find("row/options")
        options.set("retry", "2")
        self.assertFalse(self.schema().validate(document))

    def test_an_unknown_unit_is_refused(self):
        document = etree.parse(GOOD_XML[0])
        document.getroot().find("layout/field[@unit]").set("unit", "percnt")
        self.assertFalse(self.schema().validate(document))

    def delimiter_valid(self, value, key="rx_delimiter"):
        document = etree.parse(GOOD_XML[1])
        document.getroot().find(".//delimiter").set(key, value)
        return self.schema().validate(document)

    def agree(self, path, old, new, name):
        """The generator and the XSD both accept, or both refuse."""
        with open(path, encoding="utf-8") as stream:
            text = stream.read()
        self.assertIn(old, text, name)
        text = text.replace(old, new, 1)
        header, lines = gen.generate(write(text, os.path.basename(path)), None)
        valid = self.schema().validate(etree.fromstring(text.encode("utf-8")))
        self.assertEqual(valid, not lines, (name, lines[:1]))
        return valid, header

    def test_the_parts_of_a_reply_are_fields(self):
        valid, header = self.agree(
            GOOD_XML[0], '<ack_nak ack="started_t" nak="refusal_t"/>',
            '<ack_nak><ack type="started_t"/><nak cpp="refusal_t"/></ack_nak>',
            "parts as elements")
        self.assertTrue(valid)
        self.assertIn("ack_nak<started_t, refusal_t>", header)
        valid, header = self.agree(
            GOOD_XML[1], '<two_phase ack="u8" completion="status_t"/>',
            '<two_phase><ack type="u16_be" scale="1/10" unit="percent"/>'
            '<completion type="status_t"/></two_phase>', "a scaled part")
        self.assertTrue(valid)
        self.assertIn("two_phase<u16_be_<scale<std::ratio<1, 10> >, "
                      "unit::percent>, status_t>", header)
        valid, header = self.agree(
            GOOD_XML[1], '<two_phase ack="u8" completion="status_t"/>',
            '<two_phase><ack type="u8" nonsense="1"/>'
            '<completion type="status_t"/></two_phase>', "an unknown part key")
        self.assertFalse(valid)

    def test_the_identity_may_be_a_cpp_element(self):
        with open(GOOD_XML[0], encoding="utf-8") as stream:
            text = stream.read()
        start = text.index("<identity")
        end = text.index("</identity>") + len("</identity>")
        valid, header = self.agree(
            GOOD_XML[0], text[start:end],
            "<identity><cpp>my::identity_reader</cpp></identity>", "cpp")
        self.assertTrue(valid)
        self.assertIn("my::identity_reader", header)

    def test_a_model_may_be_an_element(self):
        valid, header = self.agree(
            GOOD_XML[1],
            '<options idempotent="true" retries="3" firmware="1 9" '
            'models="K1 K2"/>',
            '<options idempotent="true"><model>Stage Kiln 1</model>'
            '<model>K2</model></options>', "model elements")
        self.assertTrue(valid)
        self.assertIn('model ("Stage Kiln 1", "K2")', header)

    def test_delimiter_bytes_are_numbers(self):
        for good in ("2", "13 10", "0x0D 0xff 255", "0"):
            self.assertTrue(self.delimiter_valid(good), good)
        self.assertTrue(self.delimiter_valid("", "rx_start"))
        for bad in ("\r\n", "256 1", "-1", "CR", "", " ", "0x100",
                    " ".join(["1"] * 17)):
            self.assertFalse(self.delimiter_valid(bad), bad)
        self.assertFalse(self.delimiter_valid("", "tx_suffix"))


class ListsOfTheCppSide(unittest.TestCase):
    """The generator's lists are copies of the C++ headers: a change there
    must come here."""

    def read(self, *parts):
        with open(os.path.join(ROOT, *parts), encoding="utf-8") as stream:
            return stream.read()

    def test_keywords(self):
        text = self.read("lumex", "core", "protocol", "dsl",
                         "LumexProtocolPlatformMacros.hpp")
        start = text.index("struct keyword_table")
        names = re.findall(r'"([^"]*)"', text[start:text.index("};", start)])
        self.assertEqual(sorted(gen.KEYWORDS), sorted(names))

    def test_units(self):
        text = self.read("lumex", "core", "protocol", "field",
                         "LumexProtocolModifiers.hpp")
        names = re.findall(r"LUMEX_PROTOCOL_UNIT \((\w+),", text)
        self.assertEqual(list(gen.UNITS), names)

    def test_the_platform_macros_are_found_in_a_checkout(self):
        header = gen.find_platform_header(None)
        self.assertTrue(header and os.path.isfile(header))
        names = gen.read_platform_macros(header)
        self.assertIn("DELETE", names)
        self.assertGreater(len(names), 3000)

    def test_the_schema_lists_the_units(self):
        with open(os.path.join(TOOLS, "lumex-protocol-1.schema.json")) as s:
            schema = json.load(s)
        enum = schema["definitions"]["field"]["properties"]["unit"]["enum"]
        self.assertEqual(list(gen.UNITS), enum)


class Python38(unittest.TestCase):
    def test_the_script_parses_as_python_3_8(self):
        import ast
        import sys
        with open(os.path.join(TOOLS, "lumex_protocol_gen.py"),
                  encoding="utf-8") as stream:
            source = stream.read()
        if sys.version_info >= (3, 8):
            ast.parse(source, feature_version=(3, 8))
        else:
            ast.parse(source)

    def test_only_the_standard_library_is_imported(self):
        import sys
        with open(os.path.join(TOOLS, "lumex_protocol_gen.py"),
                  encoding="utf-8") as stream:
            source = stream.read()
        imported = set(a or b for a, b in re.findall(
            r"^(?:import ([A-Za-z_][\w.]*)|from ([A-Za-z_][\w.]*) import)",
            source, re.M))
        standard = getattr(sys, "stdlib_module_names", None)
        if standard is None:
            self.skipTest("no sys.stdlib_module_names")
        self.assertEqual(sorted(i for i in imported
                                if i.split(".")[0] not in standard), [])


if __name__ == "__main__":
    unittest.main()
