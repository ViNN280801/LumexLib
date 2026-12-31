"""Regenerate one comparison table and SVG from the raw samples."""
import argparse
import csv
from html import escape
from pathlib import Path
from statistics import median


def pairs(rows):
    cases = {}
    for row in rows:
        groups = cases.setdefault(row["case"], {})
        groups.setdefault(row["implementation"], []).append(row)
    for name, groups in cases.items():
        probe = name == "compile_time"
        if len(groups) != 2 or "Lumex" not in groups:
            raise ValueError(f"{name}: expected a pair")
        reference = next(label for label in groups if label != "Lumex")
        if len({(r["input_bytes"], r["iterations"], r["token"], r["compiler"])
                for group in groups.values() for r in group}) != 1:
            raise ValueError(f"{name}: inconsistent samples")
        values = []
        for label in ("Lumex", reference):
            group = groups[label]
            if [int(r["sample"]) for r in group] != list(range(1, 7 if probe else 9)):
                raise ValueError(f"{name}: missing or duplicate samples")
            times = [int(r["elapsed_ns"]) / int(r["iterations"]) for r in group]
            if min(times) <= 0 or len({r["workspace_bytes"] for r in group}) != 1:
                raise ValueError(f"{name}: invalid time or workspace")
            values.append((label, median(times) / (1e6 if probe else 1),
                           group[0]["workspace_bytes"] or "-"))
        yield name, "ms/build" if probe else "ns/call", values


def plot(path):
    with path.open(encoding="utf-8", newline="") as stream:
        rows = list(csv.DictReader(stream))
    if not rows or len({(r["module"], r["system"], r["compiler"]) for r in rows}) != 1:
        raise ValueError("Expected one module, system and compiler")
    module = rows[0]["module"]
    if module not in ("base64", "crc", "unicode"):
        raise ValueError("Unknown module")
    title = f"{module} | {rows[0]['compiler']} | {rows[0]['system']}"
    data = list(pairs(rows))
    table = [f"# {title}", "",
             "Medians. A ratio above 1 means Lumex took less time. See the module guide for the byte count.", "",
             "| Case | Unit | Lumex | Reference | Time | Reference / Lumex | Lumex bytes | Reference bytes |",
             "| --- | --- | ---: | --- | ---: | ---: | ---: | ---: |"]
    height = 82 + len(data) * 94
    svg = [f'<svg xmlns="http://www.w3.org/2000/svg" width="900" height="{height}" '
           f'viewBox="0 0 900 {height}" font-family="sans-serif" font-size="14" fill="#172a40">',
           f'<title>{escape(title)}</title>', '<rect width="100%" height="100%" fill="white"/>',
           f'<text x="20" y="27" font-size="18" font-weight="bold">{escape(title)}</text>',
           '<text x="20" y="54">Median time, lower is better. Each pair has its own scale.</text>',
           '<text x="870" y="54" text-anchor="end">Workspace (bytes)</text>']
    for i, (name, unit, values) in enumerate(data):
        (_, left, a), (reference, right, b) = values
        table.append(f"| {name} | {unit} | {left:.2f} | {reference} | {right:.2f} | "
                     f"{right / left:.3f} | {a} | {b} |")
        y = 86 + 94 * i
        svg.append(f'<text x="20" y="{y}" font-weight="bold">{escape(name)}</text>')
        for (label, time, workspace), color in zip(values, ("#176b85", "#ac501e")):
            y += 25
            width = 485 * time / max(left, right)
            svg += [f'<text x="20" y="{y}">{escape(label)}</text>',
                    f'<rect x="105" y="{y-13}" width="{width:.2f}" height="15" fill="{color}"/>',
                    f'<text x="610" y="{y}">{time:.2f} {unit}</text>',
                    f'<text x="870" y="{y}" text-anchor="end">{escape(workspace)}</text>']
    svg.append("</svg>")
    path.with_name("summary.md").write_text("\n".join(table) + "\n", encoding="utf-8")
    path.with_name(module + "_comparison.svg").write_text("\n".join(svg) + "\n", encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("samples", type=Path)
    plot(parser.parse_args().samples)
