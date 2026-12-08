# The checks of a description: every rule with the line, column, path and
# message it reports (the spec's section 7.3).
import time
import unittest

from support import (BASE, errors, expect_error, expect_first, generate,
                     line_of, replaced)


class GoodDescription(unittest.TestCase):
    def test_base_description_is_clean(self):
        header, lines = generate(BASE)
        self.assertEqual(lines, [])
        self.assertIn("LUMEX_PROTOCOL_DEFINE (vent_v1,", header)


class SyntaxAndRoot(unittest.TestCase):
    def test_unsupported_version(self):
        text = replaced('"lumex_protocol": 1', '"lumex_protocol": 2')
        expect_error(self, text, "2", "lumex_protocol",
                     "unsupported schema version 2 (this generator reads "
                     "version 1)")

    def test_version_is_required(self):
        text = replaced('  "lumex_protocol": 1,\n', "")
        expect_error(self, text, "{", "", "'lumex_protocol' is missing")

    def test_unknown_root_member_has_a_suggestion(self):
        text = replaced('"dialogue":', '"dialog":')
        expect_first(self, text, '"dialog"', "",
                     "unknown member 'dialog' (did you mean 'dialogue'?)")

    def test_namespace_must_be_a_name(self):
        text = replaced('"namespace": "vent"', '"namespace": "a-b"')
        expect_error(self, text, '"a-b"', "namespace",
                     "'a-b' is no C++ namespace name (identifiers joined by "
                     "'::')")

    def test_nested_namespace_is_accepted(self):
        text = replaced('"namespace": "vent"', '"namespace": "my::vent"')
        self.assertEqual(errors(text), [])

    def test_a_layer_is_required(self):
        text = replaced('"layers": [', '"layers_": [')
        lines = errors(text)
        self.assertTrue(any("'layers' is missing" in e for e in lines), lines)


class Enums(unittest.TestCase):
    def test_unknown_enum_type(self):
        text = replaced('"type": "u8", "reflected"', '"type": "u166", "reflected"')
        expect_error(self, text, '"u166"', "enums[0].type",
                     "unknown enum type 'u166' (did you mean 'u16'?)")

    def test_value_out_of_range(self):
        text = replaced('"closed": 0, "open": 1, "stuck": 2',
                        '"closed": 0, "open": 256, "stuck": 2')
        expect_error(self, text, "256", "enums[0].values.open",
                     "256 is out of range (0 to 255)")

    def test_keyword_enumerator(self):
        text = replaced('"closed": 0, "open": 1, "stuck": 2',
                        '"closed": 0, "open": 1, "delete": 2')
        expect_error(self, text, '"delete"', "enums[0].values.delete",
                     "'delete' is a C++ keyword: an enumerator of that name "
                     "breaks in some translation units; rename it")

    def test_platform_macro_enumerator(self):
        text = replaced('"closed": 0, "open": 1, "stuck": 2',
                        '"closed": 0, "open": 1, "ERROR": 2')
        expect_error(self, text, '"ERROR"', "enums[0].values.ERROR",
                     "'ERROR' is the name of a platform macro (windows.h, "
                     "POSIX): an enumerator of that name breaks in some "
                     "translation units; rename it")

    def test_reflected_enum_has_one_name_per_value(self):
        text = replaced('"closed": 0, "open": 1, "stuck": 2',
                        '"closed": 0, "open": 1, "stuck": 1')
        expect_error(self, text, "1 }", "enums[0].values.stuck",
                     "the value 1 is also the value of 'open' (a reflected "
                     "enumeration has one name per value)")

    def test_name_used_twice(self):
        text = replaced('"name": "mode_code"', '"name": "mode"')
        expect_first(self, text, '"name": "mode"', "enums[1].name",
                     "the name 'mode' is already used (line %d)"
                     % line_of('"name": "mode"'), nth=1, shift=8)


class Fields(unittest.TestCase):
    def test_unknown_type_has_a_suggestion(self):
        text = replaced('"type": "u32_be"', '"type": "u32be"')
        expect_error(self, text, '"u32be"', "layouts[0].fields[2].type",
                     "unknown type 'u32be' (did you mean 'u32_be'?)")

    def test_unknown_unit(self):
        text = replaced('"unit": "percent"', '"unit": "percnt"')
        expect_error(self, text, '"percnt"', "layouts[0].fields[1].unit",
                     "unknown unit 'percnt' (did you mean 'percent'?)")

    def test_scale_is_a_ratio(self):
        text = replaced('"scale": "1/10"', '"scale": "0.1"')
        expect_error(self, text, '"0.1"', "layouts[0].fields[1].scale",
                     "'0.1' is no ratio (write 'numerator/denominator', for "
                     "example '1/10')")

    def test_scale_zero_denominator(self):
        text = replaced('"scale": "1/10"', '"scale": "1/0"')
        self.assertTrue(errors(text))

    def test_unknown_enum_of_a_field(self):
        text = replaced('"enum": "mode"', '"enum": "mod"')
        expect_error(self, text, '"mod"', "layouts[0].fields[0].enum",
                     "unknown enum 'mod' (did you mean 'mode'?)")

    def test_a_layout_is_declared_before_its_use(self):
        text = replaced('{ "name": "code", "type": "u8" }',
                        '{ "name": "code", "type": "later_t" }')
        lines = errors(text)
        self.assertEqual(len(lines), 1)
        self.assertIn("layouts[1].fields[0].type: unknown type 'later_t'",
                      lines[0])

    def test_a_field_name_is_used_once(self):
        text = replaced('{ "name": "cycles", "type": "u32_be" }',
                        '{ "name": "angle", "type": "u32_be" }')
        expect_error(self, text, '"angle", "type": "u32_be"',
                     "layouts[0].fields[2].name",
                     "the field name 'angle' is used twice in layout state_t")

    def test_type_or_cpp(self):
        text = replaced('{ "name": "cycles", "type": "u32_be" }',
                        '{ "name": "cycles" }')
        expect_error(self, text, '{ "name": "cycles" }', "layouts[0].fields[2]",
                     "'type' (or 'cpp') is missing")

    def test_the_cpp_escape_is_taken_as_written(self):
        text = replaced('{ "name": "cycles", "type": "u32_be" }',
                        '{ "name": "cycles", "cpp": "u32_be_<unit::count>" }')
        header, lines = generate(text)
        self.assertEqual(lines, [])
        self.assertIn("u32_be_<unit::count>", header)

    def test_type_and_cpp_exclude_each_other(self):
        text = replaced('{ "name": "code", "type": "u8" }',
                        '{ "name": "code", "type": "u8", "cpp": "u8_" }')
        expect_error(self, text, '"type": "u8", "cpp"', "layouts[1].fields[0]",
                     "'type' and 'cpp' exclude each other")
        text = replaced('{ "name": "code", "type": "u8" }',
                        '{ "name": "code", "cpp": "u8_", "unit": "volt" }')
        expect_error(self, text, '"unit": "volt"', "layouts[1].fields[0]",
                     "'unit' goes with 'type', not with 'cpp'")

    def test_a_modifier_that_does_not_apply(self):
        text = replaced('{ "name": "code", "type": "u8" }',
                        '{ "name": "code", "type": "char", "unit": "volt" }')
        expect_error(self, text, '"unit": "volt"', "layouts[1].fields[0]",
                     "'unit' does not apply to the type 'char'")


class Limits(unittest.TestCase):
    def fields(self, count):
        return ", ".join('{ "name": "f%d", "type": "u8" }' % i
                         for i in range(count))

    def test_sixty_names_are_accepted(self):
        text = replaced('{ "name": "code", "type": "u8" }', self.fields(60))
        self.assertEqual(errors(text), [])

    def test_sixty_one_names_are_refused_with_the_layout(self):
        text = replaced('{ "name": "code", "type": "u8" }', self.fields(61))
        lines = errors(text)
        self.assertEqual(len(lines), 1)
        self.assertIn("layouts[1].fields: 61 names in one group of layout "
                      "refusal_t: a table group holds at most 60 (the limit of "
                      "the traditional preprocessor of cl.exe); split it into "
                      "layouts", lines[0])
        self.assertTrue(lines[0].startswith("vent.protocol.json:"))

    def test_a_request_is_a_group_too(self):
        text = replaced('{ "name": "angle", "type": "u8" }', self.fields(61))
        lines = errors(text)
        self.assertEqual(len(lines), 1)
        self.assertIn("rows[1].request: 61 names in one group of the request "
                      "of OPEN: a table group holds at most 60", lines[0])


class Names(unittest.TestCase):
    def test_a_keyword_field_name_is_escaped(self):
        text = replaced('{ "name": "code", "type": "u8" }',
                        '{ "name": "delete", "type": "u8" }')
        header, lines = generate(text)
        self.assertEqual(lines, [])
        self.assertIn('LUMEX_PROTOCOL_LAYOUT (refusal_t, (u8_), '
                      '((delete_, "delete")));', header)

    def test_a_platform_macro_field_name_is_escaped(self):
        text = replaced('{ "name": "code", "type": "u8" }',
                        '{ "name": "ERROR", "type": "u8" }')
        header, lines = generate(text)
        self.assertEqual(lines, [])
        self.assertIn('((ERROR_, "ERROR"))', header)

    def test_an_escape_avoids_a_name_in_use(self):
        text = replaced('{ "name": "code", "type": "u8" }',
                        '{ "name": "delete", "type": "u8" }, '
                        '{ "name": "delete_", "type": "u8" }')
        header, lines = generate(text)
        self.assertEqual(lines, [])
        self.assertIn('((delete__, "delete"), delete_)', header)

    def test_a_reserved_identifier_is_refused(self):
        text = replaced('{ "name": "code", "type": "u8" }',
                        '{ "name": "_Code", "type": "u8" }')
        expect_error(self, text, '"_Code"', "layouts[1].fields[0].name",
                     "'_Code' is a reserved identifier of C++")

    def test_a_row_id_that_is_a_platform_macro(self):
        text = replaced('"id": "SHUT"', '"id": "DELETE"')
        expect_error(self, text, '"DELETE"', "rows[2].id",
                     "'DELETE' is the name of a platform macro (windows.h, "
                     "POSIX): give the row another id and keep 'DELETE' as "
                     "its \"name\"")

    def test_a_row_id_that_is_a_keyword(self):
        text = replaced('"id": "SHUT"', '"id": "switch"')
        lines = errors(text)
        self.assertEqual(len(lines), 2)  # the keyword rule and the row rule
        self.assertIn("'switch' is a C++ keyword", lines[0])

    def test_the_specification_name_may_be_anything(self):
        text = replaced('"id": "SHUT"', '"id": "SHUT_VENT", "name": "DELETE"')
        header, lines = generate(text)
        self.assertEqual(lines, [])
        self.assertIn('LUMEX_ROW_AS_ (SHUT_VENT, "DELETE", 0x03,', header)

    def test_a_layout_may_not_take_a_generated_name(self):
        text = replaced('"name": "refusal_t"', '"name": "dialogue_t"')
        expect_first(self, text, '"dialogue_t"', "layouts[1].name",
                     "the name 'dialogue_t' is already used (line 0)")

    def test_the_header_of_a_layer_is_a_generated_name(self):
        text = replaced('"name": "refusal_t"', '"name": "vent_v1_header_t"')
        lines = errors(text)
        self.assertTrue(any("the name 'vent_v1_header_t' is already used" in e
                            for e in lines), lines)


class Rows(unittest.TestCase):
    def test_the_id_of_a_row_is_used_once(self):
        text = replaced('"id": "SHUT"', '"id": "OPEN"')
        expect_error(self, text, '"OPEN"', "rows[2].id",
                     "the row 'OPEN' is declared twice in this layer (line "
                     "%d)" % line_of('"id": "OPEN"'), nth=1)

    def test_a_key_is_used_once(self):
        text = replaced('"key": "0x03"', '"key": "0x02"')
        expect_error(self, text, '"0x02"', "rows[2].key",
                     "the key 0x02 of 'SHUT' is also the key of 'OPEN' (line "
                     "%d)" % line_of('"id": "OPEN"'), nth=1)

    def test_a_key_is_an_integer(self):
        text = replaced('"key": "0x03"', '"key": "AB"')
        expect_error(self, text, '"AB"', "rows[2].key",
                     "'AB' is no integer (a text key is written with "
                     "'key_text')")

    def test_a_text_key(self):
        text = replaced('"key": "0x03",', '"key_text": "SH",')
        header, lines = generate(text)
        self.assertEqual(lines, [])
        self.assertIn('LUMEX_ROW_ (SHUT, "SH",', header)

    def test_a_key_wider_than_the_header(self):
        text = replaced('"key": "0x03"', '"key": "0x103"')
        expect_error(self, text, '"0x103"', "rows[2].key",
                     "key 0x103 of 'SHUT' does not fit the key width of layer "
                     "vent_v1 (1 byte)")

    def test_the_largest_key_of_the_width_is_accepted_and_the_next_is_not(self):
        self.assertEqual(errors(replaced('"key": "0x03"', '"key": "0xFF"')), [])
        text = replaced('"key": "0x03"', '"key": "0x100"')
        expect_error(self, text, '"0x100"', "rows[2].key",
                     "key 0x100 of 'SHUT' does not fit the key width of layer "
                     "vent_v1 (1 byte)")

    def test_a_key_in_a_digits_header(self):
        text = replaced('"key": { "at": [ 0, 1 ] }',
                        '"key": { "at_digits": [ 0, 1, 16 ] }').replace(
            '"key": "0x03"', '"key": "0x10"')
        expect_error(self, text, '"0x10"', "rows[2].key",
                     "key 0x10 of 'SHUT' does not fit 1 digit of radix 16 "
                     "(layer vent_v1)")

    def test_a_row_needs_a_key(self):
        text = replaced('"key": "0x03", ', "")
        expect_error(self, text, '{ "id": "SHUT"', "rows[2]",
                     "'key' (or 'key_text') is missing")

    def test_unknown_row_member(self):
        text = replaced('"description": "Shut the vent"',
                        '"descripton": "Shut the vent"')
        expect_error(self, text, '"descripton"', "rows[2]",
                     "unknown member 'descripton' (did you mean "
                     "'description'?)")

    def test_unknown_option_has_a_suggestion(self):
        text = replaced('"retries": 2', '"retry": 2')
        expect_error(self, text, '"retry"', "rows[0].options",
                     "unknown member 'retry' (did you mean 'retries'?)")

    def test_a_negative_option(self):
        text = replaced('"retries": 2', '"retries": -1')
        expect_error(self, text, "-1", "rows[0].options.retries",
                     "-1 is out of range (0 to 4294967295)")

    def test_a_state_that_is_no_value(self):
        text = replaced('"accepted_in": [ "closed" ]',
                        '"accepted_in": [ "close" ]')
        expect_error(self, text, '"close"', "rows[1].options.accepted_in",
                     "'close' is no value of enum mode_code (did you mean "
                     "'closed'?)")

    def test_unknown_reply_type(self):
        text = replaced('"ack_nak": [ "u8", "refusal_t" ]',
                        '"ack_nak": [ "u8", "refusal" ]')
        expect_error(self, text, '"refusal"', "rows[1].reply.ack_nak[1]",
                     "unknown type 'refusal' (did you mean 'refusal_t'?)")

    def test_reply_kind_part_count(self):
        text = replaced('"ack_nak": [ "u8", "refusal_t" ]',
                        '"ack_nak": [ "u8" ]')
        expect_error(self, text, '[ "u8" ]', "rows[1].reply.ack_nak",
                     "2 parts expected (ack, nak)")

    def test_reply_row_comes_after_its_row(self):
        text = replaced('"timeout": 500', '"reply_row": "SHUT"')
        expect_error(self, text, '"SHUT"', "rows[1].options.reply_row",
                     "'SHUT' is written after this row (a row that an option "
                     "names comes first, or from the base layer)")


class Dialogue(unittest.TestCase):
    def test_state_field_must_be_a_field_of_the_reply(self):
        text = replaced('"field": "mode"', '"field": "mod"')
        expect_error(self, text, '"mod"', "dialogue.state_from.field",
                     "'mod' is no field of the reply of STATE (did you mean "
                     "'mode'?)")

    def test_state_row_must_exist(self):
        text = replaced('"row": "STATE"', '"row": "STAT"')
        expect_error(self, text, '"STAT"', "dialogue.state_from.row",
                     "'STAT' is no row (did you mean 'STATE'?)")

    def test_unknown_dialogue_member(self):
        text = replaced('"state_enum"', '"state_enm"')
        expect_first(self, text, '"state_enm"', "dialogue",
                     "unknown member 'state_enm' (did you mean "
                     "'state_enum'?)")

    def test_unknown_state_enum(self):
        text = replaced('"state_enum": "mode_code"', '"state_enum": "mode_cod"')
        expect_error(self, text, '"mode_cod"', "dialogue.state_enum",
                     "unknown enum 'mode_cod' (did you mean 'mode_code'?)")

    def test_accepted_in_without_an_enumeration(self):
        text = replaced(', "state_enum": "mode_code"', "").replace(
            '"name": "mode_code"', '"name": "mode_two"')
        lines = errors(text)
        self.assertTrue(any("accepted_in needs an enumeration of states" in e
                            for e in lines), lines)


class Identity(unittest.TestCase):
    WITH_IDENTITY = replaced(
        '"dialogue": {',
        '"identity": { "row": "STATE", "model": "Vent-{cycles}" },\n'
        '  "dialogue": { "identify_with": "STATE", ')

    def test_identity_reads_integer_fields(self):
        self.assertEqual(errors(self.WITH_IDENTITY), [])

    def test_identity_field_must_exist(self):
        text = self.WITH_IDENTITY.replace("{cycles}", "{cycle}")
        expect_error(self, text, '"Vent-{cycle}"', "identity.model",
                     "'cycle' is no field of the reply of STATE (did you mean "
                     "'cycles'?)")

    def test_identity_field_must_be_a_plain_integer(self):
        text = self.WITH_IDENTITY.replace("{cycles}", "{angle}")
        lines = errors(text)
        self.assertEqual(len(lines), 1)
        self.assertIn("'angle' is no plain integer field", lines[0])

    def test_identity_row_must_match_the_dialogue(self):
        text = self.WITH_IDENTITY.replace('"row": "STATE", "model"',
                                          '"row": "OPEN", "model"')
        lines = errors(text)
        self.assertEqual(len(lines), 1)
        self.assertIn("'OPEN' is not the row of dialogue.identify_with "
                      "('STATE')", lines[0])

    def test_a_brace_must_be_closed(self):
        text = self.WITH_IDENTITY.replace("{cycles}", "{cycles")
        lines = errors(text)
        self.assertEqual(len(lines), 1)
        self.assertIn("a '{' is not closed", lines[0])


class Layers(unittest.TestCase):
    def test_the_first_layer_extends_nothing(self):
        text = replaced('{ "name": "vent_v1",',
                        '{ "name": "vent_v1", "extends": "vent_v1",')
        expect_error(self, text, '"vent_v1"', "layers[0].extends",
                     "the first layer defines the protocol: it extends "
                     "nothing", nth=1)

    def test_a_later_layer_extends_an_earlier_one(self):
        text = replaced(
            '"wire": { "length_prefix": { "width": 1 } } }\n  ]',
            '"wire": { "length_prefix": { "width": 1 } } },\n'
            '    { "name": "vent_v2", "extends": "vent_v3" }\n  ]')
        expect_error(self, text, '"vent_v3"', "layers[1].extends",
                     "'vent_v3' is no layer above this one (did you mean "
                     "'vent_v1'?) (a layer extends an earlier layer)")

    def test_a_layer_without_extends(self):
        text = replaced(
            '"wire": { "length_prefix": { "width": 1 } } }\n  ]',
            '"wire": { "length_prefix": { "width": 1 } } },\n'
            '    { "name": "vent_v2" }\n  ]')
        expect_error(self, text, '{ "name": "vent_v2" }', "layers[1]",
                     "'extends' is missing (only the first layer stands "
                     "alone)")

    def test_a_layer_replaces_a_row_of_its_base(self):
        text = replaced(
            '"wire": { "length_prefix": { "width": 1 } } }\n  ]',
            '"wire": { "length_prefix": { "width": 1 } } },\n'
            '    { "name": "vent_v2", "extends": "vent_v1", "rows": [\n'
            '      { "id": "SHUT", "key": "0x03", "description": "Shut" }\n'
            '    ] }\n  ]')
        self.assertEqual(errors(text), [])

    def test_a_layer_may_not_take_a_key_of_its_base(self):
        text = replaced(
            '"wire": { "length_prefix": { "width": 1 } } }\n  ]',
            '"wire": { "length_prefix": { "width": 1 } } },\n'
            '    { "name": "vent_v2", "extends": "vent_v1", "rows": [\n'
            '      { "id": "HALT", "key": "0x03", "description": "Halt" }\n'
            '    ] }\n  ]')
        expect_error(self, text, '"0x03"', "layers[1].rows[0].key",
                     "the key 0x03 of 'HALT' is also the key of 'SHUT' of an "
                     "earlier layer", nth=1)

    def test_the_first_layer_has_no_rows_of_its_own(self):
        text = replaced('{ "name": "vent_v1",',
                        '{ "name": "vent_v1", "rows": [],')
        expect_error(self, text, "[]", "layers[0].rows",
                     "the rows of the first layer are the 'rows' of the "
                     "description")

    def test_one_wire_kind(self):
        text = replaced('"wire": { "length_prefix": { "width": 1 } }',
                        '"wire": { "length_prefix": {}, "slip": {} }')
        expect_error(self, text, '{ "length_prefix": {}, "slip": {} }',
                     "layers[0].wire",
                     "exactly one of pipeline, length_prefix, slip, cobs, "
                     "delimiter, modbus_rtu, cpp expected")

    def test_a_wire_option_value(self):
        text = replaced('"width": 1', '"width": 3')
        expect_error(self, text, "3 }", "layers[0].wire.length_prefix.width",
                     "1, 2 or 4 expected")

    def test_unknown_wire_option(self):
        text = replaced('"width": 1 }', '"widht": 1 }')
        expect_error(self, text, '"widht"', "layers[0].wire.length_prefix",
                     "unknown member 'widht' (did you mean 'width'?)")

    def test_unknown_stage(self):
        text = replaced('"wire": { "length_prefix": { "width": 1 } }',
                        '"wire": { "pipeline": [ { "delimiter": {} }, '
                        '{ "chksum": {} } ] }')
        lines = errors(text)
        self.assertEqual(len(lines), 1)
        self.assertIn("layers[0].wire.pipeline[1]: unknown member 'chksum' "
                      "(did you mean 'checksum'?)", lines[0])

    def test_key_reader_arity(self):
        text = replaced('"at": [ 0, 1 ]', '"at": [ 0 ]')
        expect_error(self, text, "[ 0 ]", "layers[0].header.key.at",
                     "[offset, width] expected")


class Readers(unittest.TestCase):
    def test_error_in_xml_names_the_element(self):
        xml = ('<?xml version="1.0"?>\n'
               '<protocol lumex_protocol="1" namespace="vent">\n'
               '  <layout name="state_t">\n'
               '    <field name="mode" type="u8"/>\n'
               '  </layout>\n'
               '  <dialogue>\n'
               '    <state_from row="STATE" field="status"/>\n'
               '  </dialogue>\n'
               '  <row id="STATE" key="1" description="x" reply="state_t"/>\n'
               '  <layer name="v1"><header key_width="1"><key at="0 1"/>'
               '</header></layer>\n'
               '</protocol>\n')
        self.assertEqual(errors(xml, "vent.protocol.xml"), [
            "vent.protocol.xml:7:5: error: dialogue.state_from.field: "
            "'status' is no field of the reply of STATE"])


LUMEX_RESERVED = ("reserved for LumexLib (a name starting with LUMEX_ or "
                  "lumex_, and LumexRecord)")


class ReservedNames(unittest.TestCase):
    """Names the generated table or the library already uses."""

    def test_the_names_x_and_x_as_are_ordinary_field_names(self):
        for name in ("X", "X_AS"):
            text = replaced('{ "name": "code", "type": "u8" }',
                            '{ "name": "%s", "type": "u8" }' % name)
            header, lines = generate(text)
            self.assertEqual(lines, [])
            self.assertIn("(%s)" % name, header)

    def test_a_row_may_be_called_x(self):
        header, lines = generate(replaced('"id": "SHUT"', '"id": "X"'))
        self.assertEqual(lines, [])
        self.assertIn("LUMEX_ROW_ (X, 0x03,", header)

    def test_a_field_name_of_lumex(self):
        for name in ("LUMEX_ROW_", "LUMEX_ROW_AS_", "lumex_value", "lumex_x",
                     "LumexRecord"):
            text = replaced('"name": "code"', '"name": "%s"' % name)
            expect_error(self, text, '"%s"' % name, "layouts[1].fields[0].name",
                         "'%s' is %s" % (name, LUMEX_RESERVED))

    def test_names_that_only_look_alike_are_free(self):
        for name in ("lumex", "LUMEX", "Lumex_x", "lumexical", "LUMEXX"):
            text = replaced('"name": "code"', '"name": "%s"' % name)
            self.assertEqual(errors(text), [], name)

    def test_an_inner_double_underscore_is_refused_in_a_field(self):
        text = replaced('"name": "code"', '"name": "a__b"')
        expect_error(self, text, '"a__b"', "layouts[1].fields[0].name",
                     "'a__b' is a reserved identifier of C++")

    def test_an_inner_double_underscore_is_refused_in_an_enumerator(self):
        text = replaced('"stuck": 2 } },\n    { "name": "mode_code"',
                        '"a__b": 2 } },\n    { "name": "mode_code"')
        expect_error(self, text, '"a__b"', "enums[0].values.a__b",
                     "'a__b' is no enumerator name")

    def test_an_enumerator_of_lumex(self):
        text = replaced('"stuck": 2 } },\n    { "name": "mode_code"',
                        '"lumex_a": 2 } },\n    { "name": "mode_code"')
        expect_error(self, text, '"lumex_a"', "enums[0].values.lumex_a",
                     "'lumex_a' is %s" % LUMEX_RESERVED)

    def test_every_declared_name_refuses_the_prefix(self):
        for old, path in (('"name": "mode"', "enums[0].name"),
                          ('"name": "refusal_t"', "layouts[1].name"),
                          ('"name": "vent_v1"', "layers[0].name"),
                          ('"id": "SHUT"', "rows[2].id")):
            text = replaced(old, old.replace('"name": "', '"name": "LUMEX_')
                            .replace('"id": "', '"id": "LUMEX_'))
            lines = errors(text)
            self.assertTrue(any(("%s: 'LUMEX_" % path) in e and LUMEX_RESERVED
                                in e for e in lines), (path, lines))

    def test_enum_layout_and_layer_names_that_are_platform_macros(self):
        for old, path, name in (
                ('"name": "mode_code"', "enums[1].name", "errno"),
                ('"name": "refusal_t"', "layouts[1].name", "EOF"),
                ('"name": "vent_v1"', "layers[0].name", "linux")):
            text = replaced(old, '"name": "%s"' % name)
            expect_first(self, text, '"%s"' % name, path,
                         "'%s' is the name of a platform macro (windows.h, "
                         "POSIX): a name of that kind breaks in some "
                         "translation units; rename it" % name)

    def test_a_namespace_part_must_be_a_free_name(self):
        for name, why in (
                ("linux", "the name of a platform macro (windows.h, POSIX)"),
                ("std", "a namespace of the C++ library or of LumexLib"),
                ("lumex", "a namespace of the C++ library or of LumexLib"),
                ("a::__x", "a reserved identifier of C++"),
                ("a::b__c", "a reserved identifier of C++"),
                ("a::_B", "a reserved identifier of C++"),
                ("a::delete", "a C++ keyword"),
                ("a::lumex_x", LUMEX_RESERVED),
                ("a::LUMEX_X", LUMEX_RESERVED)):
            text = replaced('"namespace": "vent"', '"namespace": "%s"' % name)
            part = name.split("::")[-1]
            expect_error(self, text, '"%s"' % name, "namespace",
                         "the namespace part '%s' is %s" % (part, why))

    def test_a_row_type_may_not_take_the_name_of_a_layout(self):
        text = replaced('"layouts": [', '"layouts": [\n    { "name": "SHUT_t", '
                        '"fields": [ { "name": "a", "type": "u8" } ] },')
        expect_error(self, text, '"SHUT"', "rows[2].id",
                     "the row 'SHUT' makes the type 'SHUT_t', which is "
                     "already used (line %d)" % line_of('"name": "SHUT_t"',
                                                       text=text))


class Bounds(unittest.TestCase):
    """The limits of every number: a number past them is an error of the
    file, not a hang of the script or a compiler message."""

    LAYOUT_FIELD = '{ "name": "code", "type": "u8" }'

    def field(self, member):
        return replaced(self.LAYOUT_FIELD, '{ "name": "code", %s }' % member)

    def test_text_size(self):
        self.assertEqual(errors(self.field('"type": "text", "size": 65536')), [])
        expect_error(self, self.field('"type": "text", "size": 65537'), "65537",
                     "layouts[1].fields[0].size",
                     "65537 is out of range (1 to 65536)")

    def test_a_text_size_of_zero(self):
        expect_error(self, self.field('"type": "text", "size": 0'), "0 }",
                     "layouts[1].fields[0].size",
                     "0 is out of range (1 to 65536)")

    def test_ascii_hex_width(self):
        self.assertEqual(errors(self.field('"type": "ascii_hex", "width": 16')),
                         [])
        expect_error(self, self.field('"type": "ascii_hex", "width": 17'), "17",
                     "layouts[1].fields[0].width",
                     "17 is out of range (1 to 16)")

    def test_dec_text_digits(self):
        ok = '"type": "dec_text", "int_digits": 17, "frac_digits": 1'
        self.assertEqual(errors(self.field(ok)), [])
        text = self.field('"type": "dec_text", "int_digits": 17, '
                          '"frac_digits": 2')
        expect_error(self, text, '"frac_digits": 2', "layouts[1].fields[0]."
                     "frac_digits", "19 digits in all: a dec_text field holds "
                     "at most 18 (a 64-bit value)", shift=15)
        expect_error(self, self.field('"type": "dec_text", "int_digits": 19, '
                                      '"frac_digits": 1'), "19",
                     "layouts[1].fields[0].int_digits",
                     "19 is out of range (1 to 18)")

    def test_array_count(self):
        ok = '"type": "array", "of": "u8", "count": 65536'
        self.assertEqual(errors(self.field(ok)), [])
        expect_error(self, self.field(ok.replace("65536", "65537")), "65537",
                     "layouts[1].fields[0].count",
                     "65537 is out of range (1 to 65536)")

    def test_a_count_of_a_billion_digits_is_refused_at_once(self):
        text = self.field('"type": "array", "of": "u8", "count": 1%s'
                          % ("0" * 30))
        self.assertEqual(len(errors(text)), 1)

    def test_scale(self):
        big = "1000000000000000000"
        text = self.field('"type": "u16_be", "scale": "1/%s"' % big)
        self.assertEqual(errors(text), [])
        text = self.field('"type": "u16_be", "scale": "1/%s0"' % big)
        expect_error(self, text, '"1/%s0"' % big, "layouts[1].fields[0].scale",
                     "'1/%s0' is no ratio: the numerator and the denominator "
                     "are at most %s" % (big, big))
        text = self.field('"type": "u16_be", "scale": "%s0/3"' % big)
        self.assertEqual(len(errors(text)), 1)

    def test_a_scale_of_thousands_of_digits(self):
        text = self.field('"type": "u16_be", "scale": "%s/3"' % ("9" * 6000))
        lines = errors(text)
        self.assertEqual(len(lines), 1)
        self.assertIn("is no ratio", lines[0])

    def test_max_frame_size(self):
        text = replaced('"length_prefix": { "width": 1 }',
                        '"length_prefix": { "width": 1, "max_frame_size": '
                        '1048576 }')
        self.assertEqual(errors(text), [])
        text = text.replace("1048576", "1048577")
        expect_error(self, text, "1048577", "layers[0].wire.length_prefix."
                     "max_frame_size", "1048577 is out of range (1 to 1048576)")

    def test_key_offset_and_width(self):
        text = replaced('"at": [ 0, 1 ]', '"at": [ 65536, 1 ]')
        expect_error(self, text, "65536", "layers[0].header.key.at[0]",
                     "65536 is out of range (0 to 65535)")
        text = replaced('"at": [ 0, 1 ]', '"at": [ 0, 9 ]')
        expect_error(self, text, "9", "layers[0].header.key.at[1]",
                     "9 is out of range (1 to 8)")

    def test_digits_of_a_key(self):
        text = replaced('"at": [ 0, 1 ]', '"at_digits": [ 0, 17, 16 ]')
        expect_error(self, text, "17", "layers[0].header.key.at_digits[1]",
                     "17 is out of range (1 to 16)")

    def test_a_billion_digits_of_a_key_do_not_hang(self):
        text = replaced('"at": [ 0, 1 ]',
                        '"at_digits": [ 0, 1000000000, 36 ]')
        started = time.time()
        lines = errors(text)
        self.assertLess(time.time() - started, 5)
        self.assertEqual(len(lines), 2)  # the digits and the radix
        self.assertIn("at_digits[1]: 1000000000 is out of range (1 to 16)",
                      lines[0])

    def test_the_radix_of_a_key_is_10_or_16(self):
        text = replaced('"at": [ 0, 1 ]', '"at_digits": [ 0, 2, 8 ]')
        expect_error(self, text, "8 ]", "layers[0].header.key.at_digits[2]",
                     "10 or 16 expected")

    def test_the_radix_of_a_fixed_width_text_layout_is_10_or_16(self):
        text = replaced('"header": {', '"header": { "layout": { '
                        '"fixed_width_text": 8 }, ')
        expect_error(self, text, "8 }", "layers[0].header.layout."
                     "fixed_width_text", "10 or 16 expected")
        text = replaced('"header": {', '"header": { "layout": { '
                        '"fixed_width_text": 16 }, ')
        self.assertEqual(errors(text), [])

    def test_a_value_beyond_64_bits_is_an_error(self):
        text = replaced('"key": "0x03"', '"key": "0x1%s"' % ("0" * 16))
        lines = errors(text)
        self.assertEqual(len(lines), 1)
        self.assertIn("rows[2].key: 18446744073709551616 is out of range "
                      "(-9223372036854775808 to 18446744073709551615)",
                      lines[0])

    def test_the_value_of_an_enumerator_has_the_range_of_its_type(self):
        text = replaced('"closed": 0, "open": 1, "stuck": 2',
                        '"closed": 0, "open": 1, "stuck": 18446744073709551616')
        self.assertEqual(len(errors(text)), 1)


class Equals(unittest.TestCase):
    """identity.refuse_when.equals against the width of its field."""

    TEXT = replaced(
        '"dialogue": {',
        '"identity": { "row": "STATE", "model": "Vent-{cycles}", '
        '"refuse_when": { "field": "cycles", "equals": 0 } },\n'
        '  "dialogue": { "identify_with": "STATE", ')

    def with_equals(self, number, field="cycles"):
        return self.TEXT.replace('"field": "cycles", "equals": 0',
                                 '"field": "%s", "equals": %s'
                                 % (field, number))

    def test_the_largest_value_of_the_field_is_accepted(self):
        self.assertEqual(errors(self.with_equals(4294967295)), [])

    def test_a_value_above_the_field_is_refused(self):
        expect_error(self, self.with_equals(4294967296), "4294967296",
                     "identity.refuse_when.equals",
                     "4294967296 does not fit the field 'cycles' (u32_be: 0 to "
                     "4294967295)")

    def test_a_negative_value_on_an_unsigned_field(self):
        expect_error(self, self.with_equals(-1), "-1",
                     "identity.refuse_when.equals",
                     "the field 'cycles' is unsigned")

    def test_the_range_of_a_signed_field(self):
        text = replaced('{ "name": "cycles", "type": "u32_be" }',
                        '{ "name": "cycles", "type": "i16_be" }')
        text = text.replace('"field": "cycles", "equals": 0',
                            '"field": "cycles", "equals": -32768')
        self.assertEqual(errors(text.replace(
            '"dialogue": {', '"identity": { "row": "STATE", "refuse_when": '
            '{ "field": "cycles", "equals": -32768 } },\n  "dialogue": { '
            '"identify_with": "STATE", ', 1)), [])
        text = text.replace("-32768", "-32769")
        lines = errors(text.replace(
            '"dialogue": {', '"identity": { "row": "STATE", "refuse_when": '
            '{ "field": "cycles", "equals": -32769 } },\n  "dialogue": { '
            '"identify_with": "STATE", ', 1))
        self.assertTrue(any("does not fit the field 'cycles' (i16_be: -32768 "
                            "to 32767)" in e for e in lines), lines)


class KeysAndBytes(unittest.TestCase):
    def test_a_negative_key(self):
        text = replaced('"key": "0x03"', '"key": -1')
        expect_error(self, text, "-1", "rows[2].key", "a key is not negative")

    def test_a_negative_key_as_text(self):
        text = replaced('"key": "0x03"', '"key": "-0x01"')
        expect_error(self, text, '"-0x01"', "rows[2].key",
                     "a key is not negative")

    def test_a_text_key_is_used_once(self):
        text = replaced('"key": "0x03"', '"key_text": "A"').replace(
            '"key": "0x02"', '"key_text": "A"')
        expect_error(self, text, '"A"', "rows[2].key_text",
                     'the key "A" of \'SHUT\' is also the key of \'OPEN\' '
                     "(line %d)" % line_of('"id": "OPEN"'), nth=1)

    DELIMITER = ('"wire": { "length_prefix": { "width": 1 } }',
                 '"wire": { "delimiter": { %s } }')

    def delimiter(self, members):
        return replaced(self.DELIMITER[0], self.DELIMITER[1] % members)

    def test_delimiter_bytes_are_numbers(self):
        text = self.delimiter('"rx_delimiter": [ 13, 10 ], "tx_suffix": '
                              '[ 10 ], "rx_start": [ 2 ]')
        header, lines = generate(text)
        self.assertEqual(lines, [])
        self.assertIn("options.rx_delimiter = ::lumex::core::framing::codec::"
                      "bytes_t { 0x0D, 0x0A };", header)
        self.assertIn("options.tx_suffix = ::lumex::core::framing::codec::"
                      "bytes_t { 0x0A };", header)
        self.assertIn("options.rx_start = ::lumex::core::framing::codec::"
                      "bytes_t { 0x02 };", header)

    def test_a_byte_above_127_is_one_byte(self):
        header, lines = generate(self.delimiter(
            '"rx_delimiter": [ 128, 255, 0 ]'))
        self.assertEqual(lines, [])
        self.assertIn("bytes_t { 0x80, 0xFF, 0x00 };", header)

    def test_a_byte_is_0_to_255(self):
        text = self.delimiter('"rx_delimiter": [ 13, 256 ]')
        expect_error(self, text, "256", "layers[0].wire.delimiter."
                     "rx_delimiter[1]", "256 is out of range (0 to 255)")
        text = self.delimiter('"rx_delimiter": [ -1 ]')
        expect_error(self, text, "-1", "layers[0].wire.delimiter."
                     "rx_delimiter[0]", "-1 is out of range (0 to 255)")

    def test_a_text_is_no_longer_a_list_of_bytes(self):
        text = self.delimiter('"tx_suffix": "\\r\\n"')
        expect_error(self, text, '"\\r\\n"', "layers[0].wire.delimiter."
                     "tx_suffix", "a list of bytes (numbers 0 to 255) "
                     "expected, for example [13, 10]")

    def test_the_delimiter_may_not_be_empty_but_the_start_may(self):
        text = self.delimiter('"rx_delimiter": [ ]')
        expect_error(self, text, "[ ]", "layers[0].wire.delimiter."
                     "rx_delimiter", "not empty")
        self.assertEqual(errors(self.delimiter('"rx_start": [ ]')), [])

    def test_at_most_sixteen_bytes(self):
        text = self.delimiter('"rx_delimiter": [ %s ]' % ", ".join(["1"] * 17))
        lines = errors(text)
        self.assertEqual(len(lines), 1)
        self.assertIn("rx_delimiter: 17 bytes: at most 16", lines[0])

    def test_xml_bytes_are_a_list_in_an_attribute(self):
        xml = ('<protocol lumex_protocol="1" namespace="x">\n'
               '  <row id="A" key="1" description="x"/>\n'
               '  <layer name="v1"><wire><delimiter rx_delimiter="13 10" '
               'tx_suffix="0x0A" rx_start="2"/></wire></layer>\n'
               '</protocol>\n')
        header, lines = generate(xml, "x.xml")
        self.assertEqual(lines, [])
        self.assertIn("rx_delimiter = ::lumex::core::framing::codec::bytes_t "
                      "{ 0x0D, 0x0A };", header)
        self.assertIn("tx_suffix = ::lumex::core::framing::codec::bytes_t "
                      "{ 0x0A };", header)


if __name__ == "__main__":
    unittest.main()
