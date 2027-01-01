#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Doxygen input filter for Markdown files.

A README keeps repository-relative image links, for example
`![Chart](../../../benchmarks/fmt/results/format_benchmark.svg)`, so it
renders in the repository web view. Doxygen copies an image into the HTML
output only when the link is a bare file name found in IMAGE_PATH, so this
filter rewrites every relative image link to its file name while Doxygen
reads the file. Absolute URLs (http, https, data) are left alone.
The versioning guide names repository files by path in the offline manual.
The transport guide links to bundled examples and names source-only tests.
Core guides link to published snapshots of their benchmark reports.

Wired in Doxyfile.in as FILTER_PATTERNS = *.md=<python> <this script>.

Usage (by Doxygen): markdown_image_filter.py <file.md>  -> filtered text
"""

import re
import sys
from pathlib import Path

from literal_markup import escape_literals

IMAGE_LINK = re.compile(r"(!\[[^\]]*\]\()([^)\s]+)((?:\s+\"[^\"]*\")?\))")
REPOSITORY_LINK = re.compile(
    r"(?<!!)\[([^\]\n]+)\]\("
    r"(CHANGELOG\.md|CMakeLists\.txt|cmake/LibraryVersioning\.cmake|"
    r"lumex/core/unicode/convert/LumexUnicodeConvert\.hpp)\)"
)
ROOT = Path(__file__).resolve().parents[2]
ATOMIC_GUIDE = ROOT / "lumex/core/atomic/README.md"
HAZARD_GUIDE = ROOT / "lumex/core/hazard_pointer/README.md"
# Doxygen leaves a bare, extensionless Markdown destination as visible markup.
# Only these guides link to their own umbrella by its exact file name.
UMBRELLA_LINKS = {
    ROOT / "lumex/core/base64/README.md": "LumexBase64",
    ROOT / "lumex/core/crc/README.md": "LumexCrc",
    ROOT / "lumex/core/exceptions/README.md": "LumexException",
    ROOT / "lumex/core/generators/README.md": "LumexGenerators",
    ROOT / "lumex/core/reflection/README.md": "LumexReflection",
    ROOT / "lumex/core/utility/README.md": "LumexUtility",
}


def report_links(snapshot, *paths):
    """Map only the cited reports to the revision that contains their results."""
    return {f"../../../benchmarks/{path}": f"{snapshot}benchmarks/{path}" for path in paths}


# The standalone HTML omits the benchmark tree. Keep these links pinned to
# the revision that contains the reports cited by the guides.
BENCHMARK_SNAPSHOT = "https://github.com/ViNN280801/LumexLib/blob/19c8b82d932880ce7eb03226eb42fe47adf6ff32/"
CORE_SNAPSHOT = "https://github.com/ViNN280801/LumexLib/blob/34d4a50676ddf2e7ed6bdc255832b564fbb107c4/"
BENCHMARK_REPORTS = {
    ATOMIC_GUIDE: report_links(
        BENCHMARK_SNAPSHOT,
        "atomic/results/box/box_benchmark.md",
        "atomic/README.md",
        "atomic/results/atomic_benchmark.md",
        "atomic/results/msvc/atomic_benchmark.md",
    ),
    HAZARD_GUIDE: report_links(BENCHMARK_SNAPSHOT, "hazard_pointer/folly/README.md"),
    ROOT / "lumex/core/span/README.md": report_links(
        CORE_SNAPSHOT,
        "span/README.md",
        "span/README.md#windows-msvc-and-clang-cl",
        "span/results/span_benchmark.md",
        "span/results/header_cost.csv",
        "span/results/windows/iterator_sums.md",
    ),
    **{
        ROOT / "lumex/core" / module / "README.md": report_links(
            CORE_SNAPSHOT, f"{module}/README.md", f"{module}/results/{module}_benchmark.md"
        )
        for module in ("circular_buffer", "expected", "optional", "string_view")
    },
}
TRANSPORT_GUIDE = ROOT / "lumex/applied/transport/README.md"
RECIPES = ROOT / "lumex/examples/transport"
DOWNLOADS = {
    TRANSPORT_GUIDE: (
        "../../examples/transport/sensor/CMakeLists.txt",
        "../../examples/transport/sensor/main.cpp",
        "../../examples/protocol/example_protocol_lamp.hpp",
        "../../examples/protocol/example_protocol_simulator.cpp",
    ),
    RECIPES / "matrix.md": ("sensor/main.cpp",),
}
# A closing fence can be longer than its opener. Inline delimiters must match
# exactly, even when the example contains a shorter run of backticks.
GUIDE_MARKUP = re.compile(
    r"^ {0,3}(?P<fence>(?P<mark>[`~])(?P=mark){2,})(?!(?P=mark))[^\n]*\n"
    r".*?^ {0,3}(?P=fence)(?P=mark)*[ \t]*$"
    r"|(?<!`)(?P<ticks>`+)(?!`)[^\n]*?(?<!`)(?P=ticks)(?!`)"
    r"|^(?P<heading>## First run with an installed package)$"
    r"|^(?P<reclamation>## Reclamation policy and the bound)$"
    r"|(?<!!)\[(?P<label>[^\]\n]+)\]\((?P<target>[^()\s]+)\)"
    r"|\[[^\]\n]+\](?=[(\[])",  # Keep labels of titled and reference links intact.
    re.MULTILINE | re.DOTALL,
)
GUIDE_FILENAME = re.compile(r"`(VERIFICATION\.md|lumex/(?:core|applied)/\w+/README\.md)`")
TEST_FILE = re.compile(r"\.\./\.\./tests/applied/transport/(?:\w+/)*[\w.-]+\.(?:cpp|hpp)")


def repository_path(match):
    label, path = match.groups()
    return f"`{path}`" if label == path else f"{label} (`{path}`)"


def rewrite(match):
    target = match.group(2)
    is_url = re.match(r"^[a-zA-Z][a-zA-Z0-9+.-]*:", target) is not None
    if is_url or target.startswith("/"):
        return match.group(0)
    name = target.replace("\\", "/").rsplit("/", 1)[-1]
    return match.group(1) + name + match.group(3)


def literal_guide_filename(match):
    # Doxygen autolinks these names to empty file references even in inline code.
    # A leading % inside <tt> keeps the name visible without creating a link.
    name = GUIDE_FILENAME.fullmatch(match.group(0))
    return f"<tt>%{name.group(1)}</tt>" if name else match.group(0)


def core_links(page, text):
    def replace(match):
        if page == HAZARD_GUIDE and match.group("reclamation"):
            return match.group(0) + " {#lumex_hazard_pointer_reclamation}"
        label, target = match.group("label", "target")
        if page == ATOMIC_GUIDE and target == "../hazard_pointer/README.md#reclamation-policy-and-the-bound":
            return f"[{label}](#lumex_hazard_pointer_reclamation)"
        if target and target == label == UMBRELLA_LINKS.get(page):
            if not (page.parent / target).is_file():
                raise FileNotFoundError(f"{page.name} links to missing header {target}")
            return f"[{label}](@ref {target})"
        url = BENCHMARK_REPORTS.get(page, {}).get(target)
        if url:
            report = page.parent / target.partition("#")[0]
            if not report.is_file():
                raise FileNotFoundError(f"{page.name} links to missing report {target}")
            return f"[{label}]({url})"
        return literal_guide_filename(match)

    return GUIDE_MARKUP.sub(replace, text)


def transport_links(page, text):
    # Older Doxygen versions number headings instead of using the GitHub slug.
    first_run = "#first-run-with-an-installed-package"
    if page != TRANSPORT_GUIDE:
        first_run = "../../applied/transport/README.md" + first_run

    def replace(match):
        if match.group("heading") and page == TRANSPORT_GUIDE:
            return match.group(0) + " {#lumex_transport_first_run}"
        label, target = match.group("label", "target")
        if not target:
            return literal_guide_filename(match)
        if target == first_run:
            return f"[{label}](#lumex_transport_first_run)"
        if page == TRANSPORT_GUIDE and target == "../../examples/transport/udev/README.md":
            return f"[{label}](#lumex_transport_udev)"
        if target in DOWNLOADS.get(page, ()):
            return f"[{label}]({Path(target).name})"
        if page.parent == RECIPES and TEST_FILE.fullmatch(target):
            fixture = (page.parent / target).resolve()
            if not fixture.is_file():
                raise FileNotFoundError(f"{page.name} links to missing test {target}")
            return f"{label} (`{fixture.relative_to(ROOT).as_posix()}`)"
        return match.group(0)

    return GUIDE_MARKUP.sub(replace, text)


def filter_markdown(path, text):
    page = Path(path).resolve()
    if page.name == "VERSIONING.md":
        text = REPOSITORY_LINK.sub(repository_path, text)
    elif page in BENCHMARK_REPORTS or page in UMBRELLA_LINKS:
        text = core_links(page, text)
    elif page == RECIPES / "udev/README.md":
        # A directory README otherwise gets an absolute source path as its link title.
        text = re.sub(r"\A# ([^\n]+)", r"\\page lumex_transport_udev \1", text)
    elif page == TRANSPORT_GUIDE or page.parent == RECIPES:
        text = transport_links(page, text)
    elif GUIDE_FILENAME.search(text):
        text = GUIDE_MARKUP.sub(literal_guide_filename, text)
    return IMAGE_LINK.sub(rewrite, escape_literals(text))


def main(argv):
    if len(argv) != 2:
        sys.stderr.write(__doc__)
        return 2
    with open(argv[1], encoding="utf-8") as stream:
        text = stream.read()
    output = getattr(sys.stdout, "buffer", None)
    filtered = filter_markdown(argv[1], text)
    if output is not None:
        output.write(filtered.encode("utf-8"))
    else:
        sys.stdout.write(filtered)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
