"""Regression cases for literal Doxygen content and local file references."""

import re
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[3]
GUIDE = ROOT / "lumex/applied/transport/README.md"
RECIPES = ROOT / "lumex/examples/transport"
sys.path.insert(0, str(ROOT / "Scripts" / "Doxygen"))
from check_documentation import check_links, check_units_markup
from cpp_raw_string_filter import filter_source
from literal_markup import escape_literals
from markdown_image_filter import filter_markdown


def doxyfile_paths(option):
    config = (ROOT / "Doxyfile.in").read_text(encoding="utf-8").replace("\\\n", " ")
    return re.search(rf"^{option}\s*=(.*)$", config, re.MULTILINE).group(1).split()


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
        for tagged in (escape, r"<tt>\x</tt>", r'<span class="tt">\x</span>'):
            with self.subTest(tagged=tagged):
                check_units_markup(guide.replace(escape, tagged))
        for invalid in (r"&lt;tt&gt;\\x&lt;/tt&gt;", r"<span>\x</span>",
                        r'<span class="tt">\x</tt>', r'<span class="tt">\\x</span>'):
            with self.subTest(invalid=invalid), self.assertRaisesRegex(ValueError, "hex escape"):
                check_units_markup(guide.replace(escape, invalid))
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

    def test_guide_file_names_stay_literal_in_the_manual(self):
        """Doxygen otherwise links these paths to empty or missing file reference pages."""
        cases = (
            ("core/atomic/README.md", "VERIFICATION.md", 1),
            ("core/atomic/README.md", "lumex/core/hazard_pointer/README.md", 2),
            ("core/atomic/VERIFICATION.md", "VERIFICATION.md", 1),
            ("core/smart_ptr/README.md", "lumex/core/atomic/README.md", 1),
            ("applied/logger/README.md", "lumex/applied/transport/README.md", 1),
            ("core/protocol/README.md", "lumex/applied/transport/README.md", 1),
            ("applied/transport/README.md", "lumex/core/protocol/README.md", 1),
        )
        for source, name, count in cases:
            with self.subTest(source=source, name=name):
                page = ROOT / "lumex" / source
                text = page.read_text(encoding="utf-8")
                self.assertEqual(text.count(f"`{name}`"), count)
                filtered = filter_markdown(page, text)
                self.assertEqual(filtered.count(f"<tt>%{name}</tt>"), count)
                self.assertNotIn(f"`{name}`", filtered)

    def test_guide_names_in_links_and_examples_are_unchanged(self):
        """Code samples and explicit link labels must keep their original Markdown."""
        page = ROOT / "lumex/core/atomic/README.md"
        literal = "`VERIFICATION.md`"
        report = "[guide](../../../benchmarks/atomic/README.md)"
        text = (f"[{literal}](VERIFICATION.md) [see {literal}][details]\n"
                f'[{literal}](VERIFICATION.md "Results") [VERIFICATION.md](VERIFICATION.md)\n'
                f"``{report}`` and ``see {literal} here``\n"
                "`benchmarks/atomic/README.md` `lumex/examples/README.md` `THIRD-PARTY-NOTICES.md`")
        self.assertEqual(filter_markdown(page, text), text)
        for opening, closing in (("```", "````"), ("~~~", "~~~~"), ("````", "`````")):
            with self.subTest(opening=opening):
                sample = f"{opening}md\n{report}\n{literal}\n{closing}\n"
                self.assertEqual(filter_markdown(page, sample + literal),
                                 sample + "<tt>%VERIFICATION.md</tt>")

    def test_core_guides_and_benchmark_images_are_in_the_manual(self):
        """Each module has one input page. Doxygen looks up local images by basename."""
        inputs = doxyfile_paths("INPUT")
        images = {}
        for directory in doxyfile_paths("IMAGE_PATH"):
            for file in (ROOT / directory).rglob("*"):
                if file.is_file():
                    images.setdefault(file.name, set()).add(file)
        components = sorted((ROOT / "lumex/core").glob("*/CMakeLists.txt"))
        self.assertTrue(components)
        for component in components:
            page = component.with_name("README.md")
            with self.subTest(page=page):
                self.assertEqual(inputs.count(page.relative_to(ROOT).as_posix()), 1)
                source = page.read_text(encoding="utf-8")
                for link in re.findall(r"!\[[^\]]*\]\((\.\./[^)\s]+)\)", source):
                    image = (page.parent / link).resolve()
                    self.assertTrue(image.is_file(), link)
                    self.assertEqual(images.get(image.name), {image}, link)

    def test_core_guides_link_to_their_extensionless_headers(self):
        """Turn each local umbrella link into a file reference for the offline manual."""
        cases = (
            ("base64", "LumexBase64"),
            ("crc", "LumexCrc"),
            ("exceptions", "LumexException"),
            ("generators", "LumexGenerators"),
            ("reflection", "LumexReflection"),
            ("utility", "LumexUtility"),
        )
        for module, header in cases:
            with self.subTest(module=module):
                page = ROOT / "lumex/core" / module / "README.md"
                source = page.read_text(encoding="utf-8")
                link = f"[{header}]({header})"
                self.assertTrue(page.with_name(header).is_file())
                self.assertEqual(source.count(link), 1)
                filtered = filter_markdown(page, source)
                self.assertEqual(filtered.count(f"[{header}](@ref {header})"), 1)
                self.assertNotIn(link, filtered)
                self.assertEqual(filtered.count("\n"), source.count("\n"))

    def test_umbrella_references_are_limited_to_exact_links_in_guide_prose(self):
        """Leave examples, other pages, labels and unrelated destinations unchanged."""
        page = ROOT / "lumex/core/base64/README.md"
        link = "[LumexBase64](LumexBase64)"
        sample = (
            f"`{link}` and ``{link}``\n"
            f"```md\n{link}\n````\n~~~md\n{link}\n~~~\n"
            f"!{link} [header](LumexBase64) [LumexBase64](./LumexBase64)\n"
            "[LumexCrc](LumexCrc) [LumexBase64](https://example.org/LumexBase64)\n"
        )
        self.assertEqual(filter_markdown(page, sample + link), sample + "[LumexBase64](@ref LumexBase64)")
        for other in (page.with_name("other.md"), ROOT / "lumex/core/crc/README.md",
                      ROOT / "benchmarks/base64/README.md"):
            with self.subTest(other=other):
                self.assertEqual(filter_markdown(other, link), link)

    def test_missing_umbrella_stops_the_guide_filter(self):
        """Fail before producing a reference to an absent header."""
        page = ROOT / "lumex/core/base64/README.md"
        with patch.object(Path, "is_file", return_value=False):
            with self.assertRaisesRegex(FileNotFoundError, "LumexBase64"):
                filter_markdown(page, "[LumexBase64](LumexBase64)")

    def test_benchmark_reports_link_to_the_published_snapshot(self):
        """The standalone manual has no benchmark tree. Check each source link and its public URL."""
        snapshot = "https://github.com/ViNN280801/LumexLib/blob/19c8b82d932880ce7eb03226eb42fe47adf6ff32/"
        core = "https://github.com/ViNN280801/LumexLib/blob/34d4a50676ddf2e7ed6bdc255832b564fbb107c4/"
        reports = re.compile(r"(?<!!)\[([^\]\n]+)\]\(\.\./\.\./\.\./(benchmarks/[^)\s]+)\)")
        cases = (("atomic", 4, snapshot), ("hazard_pointer", 1, snapshot),
                 ("circular_buffer", 2, core), ("expected", 2, core), ("optional", 2, core),
                 ("span", 6, core), ("string_view", 2, core))
        for module, count, revision in cases:
            page = ROOT / "lumex/core" / module / "README.md"
            source = page.read_text(encoding="utf-8")
            links = reports.findall(source)
            self.assertEqual(len(links), count, module)
            filtered = filter_markdown(page, source)
            self.assertEqual(filtered.count("\n"), source.count("\n"))
            self.assertEqual(filtered.count(revision + "benchmarks/"), count)
            for label, path in links:
                with self.subTest(module=module, path=path):
                    file, _, fragment = path.partition("#")
                    self.assertTrue((ROOT / file).is_file())
                    if fragment:
                        self.assertEqual(fragment, "windows-msvc-and-clang-cl")
                        self.assertIn("## Windows: MSVC and clang-cl",
                                      (ROOT / file).read_text(encoding="utf-8").splitlines())
                    self.assertIn(f"[{label}]({revision}{path})", filtered)

    def test_span_report_links_are_limited_to_cited_paths_in_prose(self):
        page = ROOT / "lumex/core/span/README.md"
        link = "[Windows](../../../benchmarks/span/README.md#windows-msvc-and-clang-cl)"
        sample = (f"~~~md\n{link}\n~~~\n" + link.replace("#windows-msvc-and-clang-cl", "#other") +
                  "\n[new](../../../benchmarks/span/results/summary.md)")
        self.assertEqual(filter_markdown(page, sample), sample)
        self.assertEqual(filter_markdown(ROOT / "lumex/core/expected/README.md", link), link)
        with patch.object(Path, "is_file", return_value=False):
            with self.assertRaisesRegex(FileNotFoundError, "benchmarks/span/README.md"):
                filter_markdown(page, link)

    def test_benchmark_filter_only_rewrites_known_links_in_prose(self):
        """Samples and other guides can use the same paths without referring to this snapshot."""
        atomic = ROOT / "lumex/core/atomic/README.md"
        link = "[guide](../../../benchmarks/atomic/README.md)"
        sample = (f"`{link}`\n~~~md\n{link}\n~~~\n[local](VERIFICATION.md) "
                  "[new](../../../benchmarks/atomic/new.md) [guide](https://example.org/README.md)")
        self.assertEqual(filter_markdown(atomic, sample), sample)
        for module in ("hazard_pointer", "fmt"):
            page = ROOT / "lumex/core" / module / "README.md"
            self.assertEqual(filter_markdown(page, link), link)
        with patch.object(Path, "is_file", return_value=False):
            with self.assertRaisesRegex(FileNotFoundError, "benchmarks/atomic/README.md"):
                filter_markdown(atomic, link)

    def test_atomic_retention_bound_links_to_the_hazard_pointer_section(self):
        """Doxygen copies GitHub fragments verbatim, but gives the heading a generated ID."""
        atomic = ROOT / "lumex/core/atomic/README.md"
        hazard = ROOT / "lumex/core/hazard_pointer/README.md"
        heading = "## Reclamation policy and the bound"
        link = "[retention bound](../hazard_pointer/README.md#reclamation-policy-and-the-bound)"
        source = atomic.read_text(encoding="utf-8")
        guide = hazard.read_text(encoding="utf-8")
        self.assertIn(link, source)
        self.assertIn(heading, guide)
        self.assertIn("[retention bound](#lumex_hazard_pointer_reclamation)", filter_markdown(atomic, source))
        self.assertIn(heading + " {#lumex_hazard_pointer_reclamation}", filter_markdown(hazard, guide))
        sample = f"```md\n{heading}\n{link}\n```\n"
        for page in (atomic, hazard):
            self.assertEqual(filter_markdown(page, sample), sample)

    def test_transport_first_run_from_guide_and_matrix(self):
        guide = GUIDE.read_text(encoding="utf-8")
        self.assertIn("\n## First run with an installed package\n", guide)
        self.assertIn("## First run with an installed package {#lumex_transport_first_run}",
                      filter_markdown(GUIDE, guide))
        for page, prefix in ((GUIDE, ""), (RECIPES / "matrix.md", "../../applied/transport/README.md")):
            with self.subTest(page=page):
                text = page.read_text(encoding="utf-8")
                self.assertIn(f"]({prefix}#first-run-with-an-installed-package)", text)
                self.assertIn("](#lumex_transport_first_run)", filter_markdown(page, text))

    def test_transport_heading_and_link_inside_fences_stay_literal(self):
        heading = "## First run with an installed package"
        link = "[sensor](#first-run-with-an-installed-package)"
        for fence in ("```", "````", "~~~"):
            with self.subTest(fence=fence):
                sample = f"{fence}md\n{heading}\n{link}\n{fence}\n"
                self.assertEqual(filter_markdown(GUIDE, sample), sample)

    def test_udev_link_uses_the_guide_title(self):
        page = RECIPES / "udev/README.md"
        text = page.read_text(encoding="utf-8")
        heading = text.splitlines()[0]
        self.assertTrue(heading.startswith("# "))
        self.assertEqual(filter_markdown(page, text).splitlines()[0],
                         r"\page lumex_transport_udev " + heading[2:])
        guide = filter_markdown(GUIDE, GUIDE.read_text(encoding="utf-8"))
        self.assertIn("](#lumex_transport_udev)", guide)

    def test_offline_transport_examples_bundle_their_local_headers(self):
        files = {ROOT / path for path in doxyfile_paths("HTML_EXTRA_FILES")}
        guide = filter_markdown(GUIDE, GUIDE.read_text(encoding="utf-8"))
        protocol = ROOT / "lumex/examples/protocol"
        for source in (RECIPES / "sensor/main.cpp", protocol / "example_protocol_simulator.cpp",
                       protocol / "example_protocol_lamp.hpp"):
            self.assertIn(source, files)
            self.assertIn(f"]({source.name})", guide)
            code = source.read_text(encoding="utf-8")
            for header in re.findall(r'^\s*#\s*include\s*"([^"]+)"', code, re.MULTILINE):
                if not header.startswith("lumex/"):
                    self.assertIn(source.parent / header, files, source.name)

    def test_transport_files_in_the_source_tree_and_offline_manual(self):
        inputs = doxyfile_paths("INPUT")
        extras = doxyfile_paths("HTML_EXTRA_FILES")
        links = re.compile(r"(?<!!)\[[^\]\n]+\]\(([\w./-]+)\)")
        guide = GUIDE.read_text(encoding="utf-8")
        pages = {(GUIDE.parent / link).resolve() for link in links.findall(guide)
                 if link.endswith(".md")}
        self.assertIn(RECIPES / "matrix.md", pages)
        for page in sorted(pages | {GUIDE}):
            text = page.read_text(encoding="utf-8")
            filtered = filter_markdown(page, text)
            self.assertIn(page.relative_to(ROOT).as_posix(), inputs)
            for link in links.findall(text):
                with self.subTest(page=page, link=link):
                    target = (page.parent / link).resolve()
                    self.assertTrue(target.is_file(), str(target))
                    source = target.relative_to(ROOT).as_posix()
                    if target.suffix == ".md":
                        self.assertIn(source, inputs)
                    elif source.startswith("lumex/tests/"):
                        self.assertIn(f"`{source}`", filtered)
                        self.assertNotIn(f"]({link})", filtered)
                    else:
                        self.assertEqual([p for p in extras if Path(p).name == target.name], [source])
                        self.assertIn(f"]({target.name})", filtered)

    def test_transport_filter_rejects_missing_tests_and_preserves_unrelated_links(self):
        matrix = RECIPES / "matrix.md"
        missing = "[test](../../tests/applied/transport/framed/NoSuchTest.cpp)"
        with self.assertRaisesRegex(FileNotFoundError, "NoSuchTest.cpp"):
            filter_markdown(matrix, missing)
        sample = f"`{missing}`\n```md\n{missing}\n```\n[sensor](unrelated/main.cpp)"
        self.assertEqual(filter_markdown(matrix, sample), sample)
        other = ROOT / "lumex/examples/protocol/matrix.md"
        links = f"{missing} [sensor](sensor/main.cpp)"
        self.assertEqual(filter_markdown(other, links), links)

    def test_reference_titles_and_rendered_format_specifier(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            formatter = (
                "<title>LumexLib: lumex::core::fmt::formatter&lt; pipe_list_t &gt; "
                "Class Reference</title>"
            )
            index = root / "index.html"
            for invalid in (r"<code>{::\#x}</code>", r'<span class="tt">{::\#x}</span>',
                            '<span class="other">{::#x}</span>', "<tt>{::#x}</code>"):
                index.write_text(formatter + invalid, encoding="utf-8")
                with self.subTest(invalid=invalid), self.assertRaisesRegex(ValueError, "literal"):
                    check_links(root, require_references=True)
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
            for tagged in ("<code>{::#x}</code>", "<tt>{::#x}</tt>",
                           '<span class="tt">{::#x}</span>'):
                index.write_text(formatter + tagged, encoding="utf-8")
                with self.subTest(tagged=tagged):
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
