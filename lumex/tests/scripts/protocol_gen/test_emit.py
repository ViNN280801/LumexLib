# What the generator writes: the forms of the table, row by row, wire by wire,
# and the golden headers of the example descriptions.
import json
import os
import unittest

from support import DATA, EXAMPLES, base, gen, generate


def emitted(change):
    """The header of BASE after change (a function of the dict)."""
    description = base()
    change(description)
    header, lines = generate(json.dumps(description, indent=1))
    assert not lines, lines
    return header


def golden(test, source, name):
    header, lines = gen.generate(source)
    test.assertEqual(lines, [])
    path = os.path.join(DATA, "golden", name)
    if os.environ.get("LUMEX_UPDATE_GOLDEN"):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8", newline="") as stream:
            stream.write(header)
    with open(path, encoding="utf-8", newline="") as stream:
        test.assertEqual(header, stream.read())


class Golden(unittest.TestCase):
    def test_lamp_json(self):
        golden(self, os.path.join(EXAMPLES, "lamp.protocol.json"),
               "lamp_json.hpp.golden")

    def test_lamp_xml(self):
        golden(self, os.path.join(EXAMPLES, "lamp.protocol.xml"),
               "lamp_xml.hpp.golden")

    def test_coverage_json(self):
        golden(self, os.path.join(DATA, "kiln.protocol.json"), "kiln_json.hpp.golden")

    def test_coverage_xml(self):
        golden(self, os.path.join(DATA, "kiln.protocol.xml"), "kiln_xml.hpp.golden")

    def test_both_formats_of_the_coverage_device_agree(self):
        a, _ = gen.generate(os.path.join(DATA, "kiln.protocol.json"))
        b, _ = gen.generate(os.path.join(DATA, "kiln.protocol.xml"))
        self.assertEqual(a.replace("kiln.protocol.json", "F"),
                         b.replace("kiln.protocol.xml", "F"))


class Rows(unittest.TestCase):
    def test_a_row_has_seven_parts_and_x_as_eight(self):
        header = emitted(lambda d: d["rows"][2].update(name="HALT_VENT"))
        self.assertIn('  LUMEX_ROW_ (STATE, 0x01, "Read the state", (), (), '
                      '(state_t), (idempotent, retries (2))) \\\n', header)
        self.assertIn('  LUMEX_ROW_AS_ (SHUT, "HALT_VENT", 0x03, "Shut the vent", (), '
                      '(), (), ())\n', header)

    def test_a_request_names_its_fields(self):
        header = emitted(lambda d: None)
        self.assertIn('LUMEX_ROW_ (OPEN, 0x02, "Open the vent", (u8_), (angle), '
                      '(ack_nak<u8_, refusal_t>), (accepted_in (mode_code::'
                      'closed), timeout (500)))', header)

    def test_a_description_is_a_string_literal(self):
        header = emitted(lambda d: d["rows"][2].update(
            description='Say "hi"\\ é'))
        self.assertIn('"Say \\"hi\\"\\\\ \\303\\251"', header)

    def test_options(self):
        def change(d):
            d["rows"][2]["options"] = {
                "idempotent": True, "dangerous": False, "deprecated": True,
                "timeout": 100, "stream": 50, "min_interval": 5,
                "log_level": "debug", "firmware": [1, 9],
                "models": ["A1", "B2"], "correlate": "by_order",
                "cpp": ["my_option ()"]}
        header = emitted(change)
        self.assertIn('(idempotent, deprecated, timeout (100), stream (50), '
                      'min_interval (5), log_level (level::debug), firmware '
                      '(1u, 9u), model ("A1", "B2"), correlate (correlation::'
                      'by_order), my_option ())', header)

    def test_a_flag_that_is_false_is_not_written(self):
        header = emitted(lambda d: d["rows"][2].update(
            options={"dangerous": False}))
        self.assertIn("(), (), ())", header)

    def test_reply_kinds(self):
        kinds = {"two_phase": ["u8", "refusal_t"],
                 "echo_set": "u8", "echo_zero_on_error": "u8",
                 "state_instead_of_refusal": "state_t"}
        for kind, parts in kinds.items():
            header = emitted(lambda d: d["rows"][2].update(
                reply={kind: parts}))
            self.assertIn("(%s<" % kind, header)

    def test_reply_kind_parts_as_a_object(self):
        header = emitted(lambda d: d["rows"][2].update(
            reply={"ack_nak": {"ack": "u8", "nak": "refusal_t"}}))
        self.assertIn("(ack_nak<u8_, refusal_t>)", header)

    def test_a_reply_that_is_a_field(self):
        header = emitted(lambda d: d["rows"][2].update(
            reply={"type": "u16_be", "unit": "volt"}))
        self.assertIn("(u16_be_<unit::volt>)", header)

    def test_a_reply_row_names_an_earlier_row(self):
        header = emitted(lambda d: d["rows"][2].update(
            options={"reply_row": "STATE"}))
        self.assertIn("(reply_row<STATE_t> ())", header)

    def test_a_key_that_is_a_number(self):
        header = emitted(lambda d: d["rows"][2].update(key=200))
        self.assertIn("LUMEX_ROW_ (SHUT, 0xC8,", header)


class Fields(unittest.TestCase):
    def layout(self, field):
        def change(d):
            d["layouts"][1]["fields"] = [field]
        return emitted(change)

    def test_scalars(self):
        for name, cpp in (("u8", "u8_"), ("i16_le", "i16_le_"),
                          ("u24_be", "u24_be_"), ("i64_be", "i64_be_"),
                          ("f32_le", "f32_le_"), ("f64_be", "f64_be_"),
                          ("char", "char_"), ("token", "token_")):
            self.assertIn("(%s)" % cpp,
                          self.layout({"name": "x", "type": name}))

    def test_modifiers(self):
        header = self.layout({"name": "x", "type": "u16_le", "scale": "5/100",
                              "unit": "hertz"})
        self.assertIn("u16_le_<scale<std::ratio<5, 100> >, unit::hertz>",
                      header)
        self.assertIn("#include <ratio>", header)

    def test_text_forms(self):
        self.assertIn("(text_<12>)", self.layout(
            {"name": "x", "type": "text", "size": 12}))
        self.assertIn("(ascii_hex_<4>)", self.layout(
            {"name": "x", "type": "ascii_hex", "width": 4}))
        self.assertIn("(dec_text_<3, 2>)", self.layout(
            {"name": "x", "type": "dec_text", "int_digits": 3,
             "frac_digits": 2}))

    def test_array_and_nested_layout(self):
        self.assertIn("(array_<u16_be_, 4>)", self.layout(
            {"name": "x", "type": "array", "of": "u16_be", "count": 4}))
        self.assertIn("(array_<state_t, 2>)", self.layout(
            {"name": "x", "type": "array", "of": "state_t", "count": 2}))

    def test_enum_field(self):
        self.assertIn("(enum_<u8_, mode>)", self.layout(
            {"name": "x", "type": "u8", "enum": "mode"}))


class Wires(unittest.TestCase):
    def wire(self, wire):
        return emitted(lambda d: d["layers"][0].update(wire=wire))

    def test_length_prefix_options(self):
        header = self.wire({"length_prefix": {
            "width": 2, "order": "little", "length_includes_prefix": True,
            "max_frame_size": 100}, "report_id": 7})
        self.assertIn("options.width = 2;", header)
        self.assertIn("options.order = ::lumex::core::framing::codec::"
                      "byte_order::little;", header)
        self.assertIn("options.length_includes_prefix = true;", header)
        self.assertIn("options.max_frame_size = 100;", header)
        self.assertIn("static std::uint8_t\n  report_id ()\n  {\n    return "
                      "7;", header)

    def test_slip_cobs_modbus(self):
        self.assertIn("slip_codec", self.wire({"slip": {
            "lenient_escape": True}}))
        self.assertIn("options.delimiter = 1;", self.wire({"cobs": {
            "delimiter": 1, "leading_delimiter": True}}))
        self.assertIn("modbus_rtu_codec", self.wire({"modbus_rtu": {}}))

    def test_a_default_codec_needs_no_options(self):
        header = self.wire({"slip": {}})
        self.assertIn("return codec_type ();", header)
        self.assertNotIn("options", header.split("struct vent_v1_wire_t")[1]
                         .split("};")[0])

    def test_delimiter_bytes(self):
        header = self.wire({"delimiter": {"rx_delimiter": [13, 10],
                                          "tx_suffix": [10]}})
        self.assertIn("options.rx_delimiter = ::lumex::core::framing::codec::"
                      "bytes_t { 0x0D, 0x0A };", header)
        self.assertIn("options.tx_suffix = ::lumex::core::framing::codec::"
                      "bytes_t { 0x0A };", header)

    def test_pipeline(self):
        header = self.wire({"pipeline": [
            {"delimiter": {"rx_delimiter": [13]}}, {"prefix_char": "%"},
            {"checksum": {"algorithm": "sum8", "render": "binary",
                          "policy": "optional"}}, {"ascii_hex": {}}]})
        self.assertIn("pipeline<::lumex::core::framing::delimiter::"
                      "delimiter_codec, ::lumex::core::framing::stage::"
                      "prefix_char_stage<'%'>, ::lumex::core::framing::stage::"
                      "checksum_stage<::lumex::core::framing::stage::sum8, "
                      "::lumex::core::framing::stage::binary_render, "
                      "::lumex::core::framing::stage::checksum_optional>, "
                      "::lumex::core::framing::stage::ascii_hex_stage>",
                      header)

    def test_the_cpp_escape(self):
        header = self.wire({"cpp": {"codec_type": "my::codec",
                                    "make_codec": "my::make ()"}})
        self.assertIn("using codec_type = my::codec;", header)
        self.assertIn("return my::make ();", header)

    def test_a_layer_without_a_wire_names_none(self):
        header = emitted(lambda d: d["layers"][0].pop("wire"))
        self.assertIn("struct vent_v1_no_wire_t", header)
        self.assertIn("LUMEX_PROTOCOL_DEFINE (vent_v1, vent_v1_no_wire_t,",
                      header)
        self.assertNotIn("LumexFraming", header)

    def test_extending_layers(self):
        def change(d):
            d["layers"].append({"name": "v2", "extends": "vent_v1"})
            d["layers"].append({"name": "v3", "extends": "v2",
                                "header": {"key": {"at": [0, 1]}}})
            d["layers"].append({"name": "v4", "extends": "v3",
                                "wire": {"slip": {}}})
        header = emitted(change)
        self.assertIn("LUMEX_PROTOCOL_EXTEND (v2, vent_v1, VENT_V2_NO_ROWS);",
                      header)
        self.assertIn("LUMEX_PROTOCOL_EXTEND_FRAMED (v3, v2, v2::framing_type,"
                      " v3_header_t, VENT_V3_NO_ROWS);", header)
        self.assertIn("LUMEX_PROTOCOL_EXTEND_FRAMED (v4, v3, v4_wire_t, "
                      "v3::header_type, VENT_V4_NO_ROWS);", header)


class Headers(unittest.TestCase):
    def header(self, header):
        return emitted(lambda d: d["layers"][0].update(header=header))

    def test_layouts(self):
        self.assertIn("fixed_width_text_layout<10>", self.header(
            {"layout": {"fixed_width_text": 10}}))
        self.assertIn("tokenized_text_layout<';', ',', 16, false>", self.header(
            {"layout": {"tokenized_text": {"separator": ";",
                                           "key_separator": ",", "radix": 16,
                                           "trim": False}}}))
        self.assertNotIn("layout_type", self.header({"layout": {"binary": {}}}))

    def test_key_readers(self):
        self.assertIn("key_at<2, 2>", self.header({"key": {"at": [2, 2]}}))
        self.assertIn("key_at_digits<0, 3, 10>", self.header(
            {"key": {"at_digits": [0, 3, 10]}}))
        self.assertIn("using key_reader = my::reader;", self.header(
            {"key": {"cpp": "my::reader"}}))


class Dialogue(unittest.TestCase):
    def test_every_option(self):
        def change(d):
            d["dialogue"].update(
                identify_with="STATE", default_timeout_ms=100,
                default_retries=1, watchdog_ms=5000, min_interval_ms=10,
                late_reply_window_ms=20, max_in_flight=1,
                keepalive={"row": "STATE", "period_ms": 1000},
                layer_set=["vent_v1"])
        header = emitted(change)
        for want in ("identify_with<typename P::STATE_t>",
                     "state_from<typename P::STATE_t, 0>",
                     "default_timeout_ms<100>", "default_retries<1>",
                     "watchdog_ms<5000>", "min_interval_ms<10>",
                     "late_reply_window_ms<20>", "max_in_flight<1>",
                     "keepalive<typename P::STATE_t, 1000>",
                     "layer_set<vent_v1>"):
            self.assertIn(want, header)
        self.assertIn("struct vent_v1;\n", header)

    def test_the_state_index_is_the_position_of_the_field(self):
        header = emitted(lambda d: d["dialogue"]["state_from"].update(
            field="cycles"))
        self.assertIn("state_from<typename P::STATE_t, 2>", header)

    def test_a_table_without_dialogue_needs_no_transport(self):
        header = emitted(lambda d: (d.pop("dialogue"), d["rows"][1].pop(
            "options"), d["rows"][1].update(reply="state_t")))
        self.assertNotIn("LumexTransport", header)
        self.assertNotIn("dialogue_t", header)

    def test_an_identity_reader(self):
        def change(d):
            d["dialogue"]["identify_with"] = "STATE"
            d["identity"] = {
                "row": "STATE", "refuse_when": {"field": "cycles", "equals": 0},
                "model": "Vent-{cycles}-{{x}}", "firmware": "cycles",
                "serial_number": "{cycles}", "layer": "vent_v1"}
        header = emitted(change)
        self.assertIn("if (reply.cycles () == 0)", header)
        self.assertIn('identity.model = std::string ("Vent-") + std::to_string '
                      '(static_cast<unsigned long long> (reply.cycles ())) + '
                      '"-{x}";', header)
        self.assertIn("identity.firmware = static_cast<std::uint32_t> "
                      "(reply.cycles ());", header)
        self.assertIn('identity.layer = std::string ("vent_v1");', header)
        self.assertIn("identify_with<typename P::STATE_t, identity_reader_t>",
                      header)

    def test_an_identity_with_a_reader_of_your_own(self):
        def change(d):
            d["dialogue"]["identify_with"] = "STATE"
            d["identity"] = {"row": "STATE", "cpp": "my::reader_t"}
        header = emitted(change)
        self.assertIn("identify_with<typename P::STATE_t, my::reader_t>",
                      header)
        self.assertNotIn("struct identity_reader_t", header)

    def test_the_identity_names_a_field_that_was_escaped(self):
        def change(d):
            d["layouts"][0]["fields"][2]["name"] = "delete"
            d["identity"] = {"row": "STATE", "serial_number": "{delete}"}
        header = emitted(change)
        self.assertIn("reply.delete_ ()", header)


class Guard(unittest.TestCase):
    def test_the_guard_comes_from_the_namespace(self):
        header = emitted(lambda d: d.update(namespace="a::b"))
        self.assertIn("#ifndef LUMEX_GENERATED_1a_1b_HPP", header)
        self.assertIn("namespace a\n{\nnamespace b\n{\n", header)

    def test_row_macros_do_not_leak(self):
        header = emitted(lambda d: None)
        self.assertIn("#undef VENT_VENT_V1_ROWS", header)


class RowMacro(unittest.TestCase):
    """The parameters of the rows macro are names of LumexLib: no field of a
    description can be them."""

    def test_the_macro_parameters(self):
        header = emitted(lambda d: None)
        self.assertIn("#define VENT_VENT_V1_ROWS(LUMEX_ROW_, LUMEX_ROW_AS_) \\\n",
                      header)
        self.assertNotIn("(X, X_AS)", header)

    def test_a_field_named_x_is_written_as_it_is(self):
        def change(d):
            d["rows"][1]["request"] = [{"name": "X", "type": "u8"}]
            d["layouts"][1]["fields"] = [{"name": "X_AS", "type": "u8"}]
        header = emitted(change)
        self.assertIn('LUMEX_ROW_ (OPEN, 0x02, "Open the vent", (u8_), (X), ',
                      header)
        self.assertIn("LUMEX_PROTOCOL_LAYOUT (refusal_t, (u8_), (X_AS));",
                      header)


class Strings(unittest.TestCase):
    def test_a_question_mark_is_escaped_against_trigraphs(self):
        def change(d):
            d["rows"][2]["description"] = "Why??/ ??= ?"
            d["rows"][2]["name"] = "??("
            d["rows"][1]["options"]["models"] = ["??-"]
        header = emitted(change)
        self.assertIn('"Why\\?\\?/ \\?\\?= \\?"', header)
        self.assertIn('LUMEX_ROW_AS_ (SHUT, "\\?\\?(",', header)
        self.assertIn('model ("\\?\\?-")', header)
        self.assertNotIn("??", header.replace("\\?", ""))

    def test_a_text_key_with_question_marks(self):
        def change(d):
            d["rows"][2].pop("key")
            d["rows"][2]["key_text"] = "??="
        header = emitted(change)
        self.assertIn('LUMEX_ROW_ (SHUT, "\\?\\?=",', header)

    def test_cstr_writes_every_question_mark_escaped(self):
        self.assertEqual(gen.cstr("a?b??c"), '"a\\?b\\?\\?c"')


class Comments(unittest.TestCase):
    """The description lands in // comments: a line that ends in a backslash
    (or in its trigraph) would splice the next line into the comment."""

    def comment_lines(self, description):
        header = emitted(lambda d: d.update(description=description))
        banner = header.split("#ifndef")[0]
        return [l for l in banner.split("\n") if l.startswith("//")], header

    def check_no_splice(self, description):
        lines, header = self.comment_lines(description)
        for line in lines:
            self.assertFalse(line.rstrip(" \t").endswith("\\"), (description,
                                                                 line))
            self.assertFalse(line.rstrip(" \t").endswith("??/"), (description,
                                                                  line))
        self.assertIn("#ifndef LUMEX_GENERATED_", header)
        return lines

    def test_a_trailing_backslash_is_dropped(self):
        for text in ("A lamp\\", "A lamp\\\\", "A lamp\\   ", "A lamp??/",
                     "A lamp\\ ??/ \\", "A lamp \\\t", "A lamp\\\\??/\\"):
            lines = self.check_no_splice(text)
            self.assertEqual(lines[1], "// A lamp", text)

    def test_every_line_of_a_description_is_checked(self):
        lines = self.check_no_splice("one\\\ntwo??/\nthree")
        self.assertEqual(lines[1:], ["// one", "// two", "// three"])

    def test_a_backslash_inside_a_line_stays(self):
        lines = self.check_no_splice("a\\b")
        self.assertEqual(lines[1], "// a\\b")

    def test_a_description_of_backslashes_only(self):
        lines = self.check_no_splice("\\\\\\")
        self.assertEqual(lines[1:], ["//"])

    def test_control_characters_do_not_end_the_comment(self):
        lines, header = self.comment_lines("a\x0bb\x0cc\x1dd e\x85f")
        # The banner and one comment line for each of the five pieces.
        self.assertEqual(lines[1:], ["// a", "// b", "// c", "// d e", "// f"])
        banner = header.split("#ifndef")[0]
        self.assertEqual(len(banner.splitlines()), 6)

    def test_the_banner_names_the_file_without_a_splice(self):
        for name in ("odd\\", "odd\nname", "odd\r\nname", "odd\x0bname",
                     "odd\u2028name"):
            header = gen.header_text(gen.Model(), name)
            before = header.split("#ifndef")[0].split("\n")[:-1]
            self.assertEqual(len(before), 1, (name, before))
            self.assertTrue(before[0].startswith("// Generated by "), name)


class Literals(unittest.TestCase):
    def test_the_literal_writer(self):
        for number, text in ((0, "0"), (-5, "-5"), (2147483647, "2147483647"),
                             (2147483648, "2147483648ull"),
                             (4294967295, "4294967295ull"),
                             (18446744073709551615, "18446744073709551615ull"),
                             (-2147483647, "-2147483647"),
                             (-2147483648, "(-2147483648ll)"),
                             (-9223372036854775807, "(-9223372036854775807ll)"),
                             (-9223372036854775808,
                              "(-9223372036854775807ll - 1)")):
            self.assertEqual(gen.int_literal(number), text)

    def enum(self, storage, reflected, values):
        def change(d):
            d["enums"].append({"name": "wide", "type": storage,
                               "reflected": reflected, "values": values})
        return emitted(change)

    def test_enum_extremes(self):
        header = self.enum("u64", False, {"top": 18446744073709551615})
        self.assertIn("  top = 18446744073709551615ull\n", header)
        header = self.enum("i64", False, {"bottom": -9223372036854775808,
                                          "mid": -3000000000})
        self.assertIn("  bottom = (-9223372036854775807ll - 1),\n", header)
        self.assertIn("  mid = (-3000000000ll)\n", header)
        header = self.enum("u32", False, {"top": 4294967295})
        self.assertIn("  top = 4294967295ull\n", header)
        header = self.enum("int", False, {"bottom": -2147483648})
        self.assertIn("  bottom = (-2147483648ll)\n", header)

    def test_reflected_enum_extremes(self):
        header = self.enum("i64", True, {"bottom": -9223372036854775808,
                                         "top": 9223372036854775807})
        self.assertIn("LUMEX_DEFINE_REFLECTED_ENUM (wide, std::int64_t, "
                      "(bottom, (-9223372036854775807ll - 1)), "
                      "(top, 9223372036854775807ull))", header)

    def test_refuse_when_equals_uses_the_same_writer(self):
        def change(d):
            d["layouts"][0]["fields"][2] = {"name": "cycles", "type": "u32_be"}
            d["dialogue"]["identify_with"] = "STATE"
            d["identity"] = {"row": "STATE", "refuse_when": {
                "field": "cycles", "equals": 4294967295}}
        self.assertIn("if (reply.cycles () == 4294967295ull)", emitted(change))

    def test_equals_of_a_signed_field(self):
        def change(d):
            d["layouts"][0]["fields"][2] = {"name": "cycles", "type": "i64_be"}
            d["dialogue"]["identify_with"] = "STATE"
            d["identity"] = {"row": "STATE", "refuse_when": {
                "field": "cycles", "equals": -9223372036854775808}}
        self.assertIn("if (reply.cycles () == (-9223372036854775807ll - 1))",
                      emitted(change))

    def test_a_large_key(self):
        def change(d):
            d["rows"][2]["key"] = 3000000000
            d["layers"][0]["header"] = {"key": {"cpp": "my::reader"}}
        self.assertIn('LUMEX_ROW_ (SHUT, 3000000000ull,', emitted(change))


class GuardsAreDistinct(unittest.TestCase):
    def guard(self, namespace):
        header = emitted(lambda d: d.update(namespace=namespace))
        return [l for l in header.split("\n") if l.startswith("#ifndef")][0]

    def test_the_guard_tells_the_namespace_parts_apart(self):
        names = ["a::b_c", "a_b::c", "a_b_c", "a::b::c", "lamp", "Lamp",
                 "a_::b", "a::_b", "a", "A"]
        guards = [self.guard(n) for n in names]
        self.assertEqual(len(set(guards)), len(names), guards)

    def test_the_guard_is_a_macro_name(self):
        guard = self.guard("my::vent")
        self.assertEqual(guard, "#ifndef LUMEX_GENERATED_2my_4vent_HPP")


class DerivedHeaders(unittest.TestCase):
    """A layer that extends another and names part of the header keeps what
    it does not name (the key reader, the key width, the layout)."""

    def layers(self, header):
        def change(d):
            d["layers"][0]["header"]["layout"] = {"fixed_width_text": 16}
            d["layers"].append({"name": "vent_v2", "extends": "vent_v1",
                                "header": header})
        return emitted(change)

    def body(self, header, name="vent_v2_header_t"):
        return header.split("struct %s" % name)[1].split("};")[0]

    def test_a_layout_only_header_keeps_the_key(self):
        body = self.body(self.layers({"layout": {"tokenized_text": {}}}))
        self.assertIn("using layout_type = ::lumex::core::protocol::layout::"
                      "tokenized_text_layout", body)
        self.assertIn("using key_reader = ::lumex::core::protocol::index::"
                      "key_at<0, 1>;", body)
        self.assertIn("key_width = 1;", body)

    def test_a_key_only_header_keeps_the_layout_and_drops_the_old_width(self):
        body = self.body(self.layers({"key": {"at": [0, 2]}}))
        self.assertIn("fixed_width_text_layout<16>", body)
        self.assertIn("key_at<0, 2>", body)
        self.assertNotIn("key_width", body)

    def test_a_width_only_header_keeps_the_reader(self):
        body = self.body(self.layers({"key_width": 2}))
        self.assertIn("key_at<0, 1>", body)
        self.assertIn("key_width = 2;", body)

    def test_a_header_of_its_own_in_every_member_keeps_nothing(self):
        body = self.body(self.layers({"layout": {"binary": {}},
                                      "key": {"cpp": "my::reader"},
                                      "key_width": 3}))
        self.assertNotIn("layout_type", body)
        self.assertIn("using key_reader = my::reader;", body)
        self.assertIn("key_width = 3;", body)

    def test_the_inherited_width_limits_the_keys_of_the_layer(self):
        def change(d):
            d["layers"].append({
                "name": "vent_v2", "extends": "vent_v1",
                "header": {"layout": {"fixed_width_text": 16}},
                "rows": [{"id": "WIDE", "key": 256, "description": "x"}]})
        header, lines = generate(json.dumps(self.changed(change)))
        self.assertEqual(len(lines), 1, lines)
        self.assertIn("layers[1].rows[0].key: key 256 of 'WIDE' does not fit the key "
                      "width of layer vent_v2 (1 byte)", lines[0])

    def changed(self, change):
        d = base()
        change(d)
        return d


if __name__ == "__main__":
    unittest.main()
