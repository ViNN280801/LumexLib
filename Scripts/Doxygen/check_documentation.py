#!/usr/bin/env python3
"""Check a configured Doxyfile in a fresh output directory.

Configure with LUMEX_BUILD_DOCUMENTATION=ON, then run from the source root:
python3 Scripts/Doxygen/check_documentation.py build/Doxyfile
"""

import argparse
import html
import re
import subprocess
import tempfile
from pathlib import Path
from urllib.parse import unquote, urlsplit

# Doxygen emits quoted attributes. Cache file lookups across pages because
# the same navigation, style sheets and scripts occur in every page.
LINK = re.compile(r"""\s(?:href|src)\s*=\s*(["'])(.*?)\1""", re.IGNORECASE)

# Nested backticks in a member comment can silently hide the rest of a header.
# SHORT_NAMES renumbers the HTML files, so identify these pages by title.
PROTOCOL_TITLES = {
    "lumex::core::protocol::index::" + suffix
    for suffix in (
        "row_t Struct Reference",
        "protocol_index_t Class Reference",
        "frame_match_t Struct Reference",
        "registry_info_t Struct Reference",
        "index_error_t Struct Reference",
        "keys_unique< P > Struct Template Reference",
    )
}
FORMATTER_TITLE = "lumex::core::fmt::formatter< pipe_list_t > Class Reference"


def has_inline_literal(content, literal):
    # Doxygen 1.16 renders inline code as a span. Require the complete element
    # so escaped markup and malformed closing tags still fail the check.
    return (f"<code>{literal}</code>" in content
            or f"<tt>{literal}</tt>" in content
            or f'<span class="tt">{literal}</span>' in content)


def check_units_markup(content):
    # A misparsed quote in the list of aliases can turn the rest of the
    # list and the conversion table into literal HTML without a warning.
    if not has_inline_literal(content, r"\x"):
        raise ValueError("Missing inline hex escape in the units guide")
    factor = r"$$10^{k} \cdot \frac{p}{q} \cdot \pi^{n}$$"
    if content.count(factor) < 2:
        raise ValueError("Missing or malformed conversion factor in the units guide")
    routes = ("FUSED", "TWO_PRODUCT", "EXACT")
    tables = re.findall(r"<table\b[^>]*>(.*?)</table>", content, re.DOTALL)
    if not any(all("LUMEX_UNITS_ROUTE_" + route in table for route in routes)
               for table in tables):
        raise ValueError("Missing conversion table in the units guide")


def check_links(root, *, require_units=False, require_references=False):
    if not (root / "index.html").is_file():
        raise ValueError("Doxygen did not produce html/index.html")
    checked = set()
    pages = 0
    units_found = False
    missing = PROTOCOL_TITLES | {FORMATTER_TITLE} if require_references else set()
    for page in root.rglob("*.html"):
        pages += 1
        content = page.read_text(encoding="utf-8")
        if missing:
            title = re.search(r"<title>LumexLib: ([^<]+)</title>", content)
            if title:
                name = html.unescape(title.group(1))
                if name == FORMATTER_TITLE and not has_inline_literal(content, "{::#x}"):
                    raise ValueError("Missing literal {::#x} in the range formatter")
                missing.discard(name)
        # Doxygen versions assign different file names to the guide.
        if require_units and "lint.units_ascii" in content:
            check_units_markup(content)
            units_found = True
        for _, value in LINK.findall(content):
            url = urlsplit(html.unescape(value))
            if url.scheme or url.netloc or not url.path:
                continue
            path = page.parent / unquote(url.path)
            if path not in checked:
                if not path.is_file():
                    raise ValueError(f"{page.name} links to missing file {value}")
                checked.add(path)
    if require_units and not units_found:
        raise ValueError("Doxygen did not produce the units guide")
    if missing:
        raise ValueError("Missing reference pages: " + ", ".join(sorted(missing)))
    print(f"Checked {pages} pages and {len(checked)} local files")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("doxyfile", type=Path)
    parser.add_argument("--doxygen", default="doxygen")
    args = parser.parse_args()
    config = args.doxyfile.read_text(encoding="utf-8")
    with tempfile.TemporaryDirectory(dir=args.doxyfile.resolve().parent) as out:
        config += f'\nOUTPUT_DIRECTORY = "{Path(out).as_posix()}"\n'
        config += "QUIET = YES\nDOT_NUM_THREADS = 1\nWARN_AS_ERROR = YES\n"
        subprocess.run(
            [args.doxygen, "-"], input=config.encode("utf-8"), check=True,
            cwd=Path(__file__).resolve().parents[2],
        )
        check_links(Path(out) / "html", require_units=True, require_references=True)


if __name__ == "__main__":
    main()
