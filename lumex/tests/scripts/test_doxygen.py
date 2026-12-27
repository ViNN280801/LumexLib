"""Regression cases for literal Doxygen content and local file references."""

import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "Scripts" / "Doxygen"))
from check_documentation import check_links, check_units_markup
from cpp_raw_string_filter import filter_source
from literal_markup import escape_literals
from markdown_image_filter import filter_markdown


class DoxygenTests(unittest.TestCase):
    def test_throws_keeps_the_name_and_description(self):
        self.assertEqual(
            filter_source("/**\n * @throws `std::bad_alloc` if `size` is too large\n */"),
            "/**\n * @throws std::bad_alloc if `size` is too large\n */",
        )
        text = "// @throws `error`\n/// See @throws `error`."
        self.assertEqual(filter_source(text), text)

    def test_units_markup_requires_the_literal_factor_and_table(self):
        factor = r"$$10^{k} \cdot \frac{p}{q} \cdot \pi^{n}$$"
        escape = r"<code>\x</code>"
        table = (
            '<table class="markdownTable">\n'
            "<tr><td>LUMEX_UNITS_ROUTE_FUSED</td></tr>"
            "<tr><td>LUMEX_UNITS_ROUTE_TWO_PRODUCT</td></tr>"
            "<tr><td>LUMEX_UNITS_ROUTE_EXACT</td></tr></table>"
        )
        guide = factor + escape + factor + table
        check_units_markup(guide)
        with self.assertRaisesRegex(ValueError, "hex escape"):
            check_units_markup(guide.replace(escape, r"&lt;tt&gt;\\x&lt;/tt&gt;"))
        with self.assertRaisesRegex(ValueError, "conversion factor"):
            check_units_markup(guide.replace(r"\frac", r"\\frac", 1))
        with self.assertRaisesRegex(ValueError, "conversion table"):
            check_units_markup(guide.replace("<table", "&lt;table"))

    def test_scope_operator_in_a_code_span_is_not_a_link(self):
        self.assertEqual(
            filter_source("/// `Tag<T>::type`\nTag<T>::type value;"),
            "/// <tt>Tag\\<T\\>\\::type</tt>\nTag<T>::type value;",
        )

    def test_format_specifier_escapes_both_link_markers(self):
        self.assertEqual(
            filter_source("/** `{::#x}` */"),
            r"/** <tt>{\::\#x}</tt> */",
        )

    def test_versioning_guide_preserves_labels_and_repository_paths(self):
        text = (
            "[Unicode conversions](lumex/core/unicode/convert/LumexUnicodeConvert.hpp)\n"
            "[CMakeLists.txt](CMakeLists.txt) [CHANGELOG.md](CHANGELOG.md)\n"
            "[build rules](cmake/LibraryVersioning.cmake) [guide](guide.md)"
        )
        self.assertEqual(
            filter_markdown("VERSIONING.md", text),
            "Unicode conversions (`lumex/core/unicode/convert/LumexUnicodeConvert.hpp`)\n"
            "`CMakeLists.txt` `CHANGELOG.md`\n"
            "build rules (`cmake/LibraryVersioning.cmake`) [guide](guide.md)",
        )
        self.assertEqual(filter_markdown("README.md", text), text)

    def test_reference_titles_and_rendered_format_specifier(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            formatter = (
                "<title>LumexLib: lumex::core::fmt::formatter&lt; pipe_list_t &gt; "
                "Class Reference</title>"
            )
            index = root / "index.html"
            index.write_text(formatter + r"<code>{::\#x}</code>", encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "literal"):
                check_links(root, require_references=True)
            index.write_text(formatter + "<code>{::#x}</code>", encoding="utf-8")
            titles = (
                "protocol_index_t Class Reference",
                "frame_match_t Struct Reference",
                "registry_info_t Struct Reference",
                "index_error_t Struct Reference",
                "keys_unique&lt; P &gt; Struct Template Reference",
                "row_t Struct Reference",
            )
            for title in titles:
                page = root / (title.split()[0] + ".html")
                page.write_text(
                    f"<title>LumexLib: lumex::core::protocol::index::{title}</title>",
                    encoding="utf-8",
                )
            check_links(root, require_references=True)
            (root / "row_t.html").unlink()
            with self.assertRaisesRegex(ValueError, "row_t"):
                check_links(root, require_references=True)

    def test_literal_tex_and_hex_preserve_line_numbers(self):
        self.assertEqual(
            filter_source("/** $$\\pi\n * + \\frac{1}{2}$$ and `'\\xFF'` */"),
            "/** $$\\\\pi\n * \\+ \\\\frac{1}{2}$$ and <tt>'\\\\xFF'</tt> */",
        )

    def test_fenced_examples_and_single_quote_are_unchanged(self):
        text = "```cpp\nTag<T>::type value;\n```\nThe character `'`."
        self.assertEqual(escape_literals(text), text)

    def test_missing_local_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "index.html").write_text(
                '<a href="#local"></a><a href="https://example.org/"></a>'
                '<img src="plot%201.svg?version=2#axis">',
                encoding="utf-8",
            )
            with self.assertRaisesRegex(ValueError, "plot%201.svg"):
                check_links(root)
            (root / "plot 1.svg").touch()
            check_links(root)
