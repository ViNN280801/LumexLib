#!/usr/bin/env python3
"""Run paired LumexLib and Folly measurements or regenerate a report from CSV."""

import argparse
import csv
import datetime
import os
import re
import statistics
import subprocess
import sys
from pathlib import Path

from run_benchmark import load_average, machine_info, percentile, read_file


READS = ("protect_reset", "make_protect_destroy")
SERIAL = ("retire", "retire_latency", "retention", "retention_pinned")
ENGINES = ("lumex", "folly")
KEY = ("round", "workload", "readers", "writer_hz", "engine")
TAILS = ("p50_ns", "p99_ns", "p999_ns", "p9999_ns", "max_ns")
MEMORY = ("peak_bytes", "returned_peak_bytes", "pending_bytes")
FIELDS = KEY + ("operations", "elapsed_ns", "writes", "checksum", "cleanup_ns",
                "clock_p50_ns") + TAILS + MEMORY


def require(condition, message):
    if not condition:
        raise ValueError(message)


def workloads(header):
    for name in READS:
        for hz in (0, int(header["writer_hz"])):
            for readers in header["threads"].split(","):
                yield name, int(readers), hz
    for name in SERIAL:
        yield name, 0, 0


def schedule(header):
    """Keep each pair adjacent. Rotate workloads and alternate the first engine."""
    cases = list(workloads(header))
    for rep in range(int(header["repetitions"])):
        for step in range(len(cases)):
            index = (step + rep) % len(cases)
            order = ENGINES if (index + rep) % 2 == 0 else ENGINES[::-1]
            for engine in order:
                yield (rep + 1, *cases[index], engine)


def validate_header(header):
    require(header["tool"] == "LumexHazardPointerFollyBenchmark", "unknown benchmark")
    require(header["profile"] in ("quick", "measurement"), "unknown profile")
    require(header["cplusplus"] == "202002", "the driver must use C++20")
    datetime.date.fromisoformat(header["date"])
    readers = [int(x) for x in header["threads"].split(",")]
    require(len(set(readers)) == len(readers) and all(1 <= n <= 256 for n in readers),
            "expected distinct reader counts from 1 through 256")
    for key, lower, upper in (("repetitions", 1, 1000), ("window_ms", 1, 60000),
                              ("writer_hz", 1, 1000000), ("samples", 10000, 10000000)):
        require(lower <= int(header[key]) <= upper, f"{key} outside [{lower}, {upper}]")
    if header["profile"] == "measurement":
        require(header["config"] == "Release", "measurements require a Release build")
        for key in ("lumex_revision", "folly_revision"):
            require(re.fullmatch(r"[0-9a-f]{7,40}", header[key]), f"missing or invalid {key}")
        for key in ("allocator", "flags"):
            require(header[key].strip(), f"missing {key}")
    for key, value in header.items():
        require("\n" not in value and "\r" not in value, f"invalid header {key}")


def latency_sum_range(count, tail):
    """Bound a sum given exact nearest-rank observations in ascending order."""
    ranks = [(count * p + 9999) // 10000 for p in (5000, 9900, 9990, 9999, 10000)]
    # Each observation bounds later samples from below and earlier ones from above.
    lower = sum(x * (end - rank) for x, rank, end in zip(tail, ranks, ranks[1:] + [count + 1]))
    upper = sum(x * (rank - start) for x, rank, start in zip(tail, ranks, [0] + ranks))
    return lower, upper


def validate_row(row, expected, header):
    """Check a sample again on import so truncated or mixed runs fail closed."""
    require(None not in row and None not in row.values(), "incomplete CSV row")
    require(tuple(str(row[key]) for key in KEY) == tuple(map(str, expected)),
            f"unexpected, duplicate or missing sample, expected {expected}")
    _, mode, readers, hz, _ = expected
    data = {key: int(value) for key, value in row.items() if key not in KEY and value != ""}
    require(all(x >= 0 for x in data.values()), "negative measurement")
    fields = {"operations", "cleanup_ns"}
    if mode in READS:
        fields.update(("elapsed_ns", "writes", "checksum"))
        require(data["operations"] >= 256 * readers and data["operations"] % 256 == 0,
                "invalid reader block count")
        window = int(header["window_ms"]) * 1000000
        require(data["elapsed_ns"] >= window, "incomplete read window")
        if hz:
            # The first slot is at time zero. The deadline itself is excluded.
            period = 1000000000 // hz
            require(1 <= data["writes"] <= 1 + (window - 1) // period,
                    "invalid writer slot count")
            require(data["checksum"] >= data["operations"], "missing payload reads")
        else:
            require(data["writes"] == data["cleanup_ns"] == 0, "unexpected writer activity")
            require(data["checksum"] == data["operations"], "invalid read-only checksum")
    else:
        require(data["operations"] == int(header["samples"]), "wrong sample count")
        if mode.startswith("retention"):
            fields.update(MEMORY)
            peak, returned, pending = [data[key] for key in MEMORY]
            require(all(data[key] % 64 == 0 for key in MEMORY)
                    and 0 <= pending <= returned <= peak <= 64 * data["operations"]
                    and 0 < peak <= returned + 64, "inconsistent retained bytes")
            require(mode != "retention_pinned" or pending >= 64, "missing pinned node")
        else:
            fields.add("elapsed_ns")
            require(data["elapsed_ns"] > 0, "empty retire sample")
            if mode == "retire_latency":
                fields.update(("clock_p50_ns", *TAILS))
                tail = [data[key] for key in TAILS]
                require(tail == sorted(tail) and tail[-1] > 0, "invalid latency percentiles")
                lower, upper = latency_sum_range(data["operations"], tail)
                require(lower <= data["elapsed_ns"] <= upper, "inconsistent latency sum")
    require(set(data) == fields, f"unexpected result fields for {mode}")
    return data


def invoke(exe, *arguments):
    result = subprocess.run([exe, *map(str, arguments)], check=True,
                            stdout=subprocess.PIPE, text=True, timeout=120)
    tokens = result.stdout.split()
    values = dict(item.split("=", 1) for item in tokens)
    require(len(values) == len(tokens), "duplicate output fields")
    return values


def measure(args):
    info = invoke(args.exe, "--check")
    require(set(info) == {"compiler", "config", "cplusplus"}, "invalid --check output")
    distro = next((line.partition("=")[2].strip('"')
                   for line in read_file("/etc/os-release").splitlines()
                   if line.startswith("PRETTY_NAME=")), "Linux")
    header = dict(tool="LumexHazardPointerFollyBenchmark",
                  profile="quick" if args.quick else "measurement",
                  date=args.date, lumex_revision=args.lumex_revision,
                  folly_revision=args.folly_revision, **info, flags=args.flags,
                  allocator=args.allocator, distro=distro, **machine_info(),
                  affinity=",".join(map(str, sorted(os.sched_getaffinity(0)))),
                  omp_num_threads=os.environ.get("OMP_NUM_THREADS", "unset"),
                  threads=args.threads, repetitions=str(args.repetitions),
                  writer_hz=str(args.writer_hz), window_ms=str(args.window_ms),
                  samples=str(args.samples), load_start=load_average())
    validate_header(header)
    rows = []
    for key in schedule(header):
        _, name, readers, hz, engine = key
        params = (readers, hz, args.window_ms) if readers else (args.samples,)
        sample = invoke(args.exe, engine, name, *params)
        require(not set(KEY).intersection(sample), "unexpected sample identifiers")
        row = dict(zip(KEY, key))
        row.update(sample)
        validate_row(row, key, header)
        rows.append(row)
    header["load_end"] = load_average()
    return header, rows


def write_csv(path, header, rows):
    with path.open("w", encoding="utf-8", newline="") as stream:
        for key, value in header.items():
            stream.write(f"# {key}={value}\n")
        writer = csv.DictWriter(stream, fieldnames=FIELDS, lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)


def read_run(path):
    """Check keys and column names before a dictionary can overwrite duplicates."""
    header = {}
    with path.open(encoding="utf-8", newline="") as stream:
        line = stream.readline()
        while line.startswith("#"):
            key, sep, value = line[1:].strip().partition("=")
            key = key.strip()
            require(sep and key and key not in header, f"invalid or repeated metadata {key}")
            header[key] = value
            line = stream.readline()
        require(line and tuple(next(csv.reader([line], strict=True))) == FIELDS,
                "unexpected CSV schema")
        rows = list(csv.DictReader(stream, fieldnames=FIELDS, strict=True))
    return header, rows


def interval(values):
    return (f"{statistics.median(values):.2f} "
            f"[{percentile(values, 0.25):.2f}, {percentile(values, 0.75):.2f}]")


def report(header, rows):
    validate_header(header)
    groups = {}
    count = 0
    for key in schedule(header):
        require(count < len(rows), "incomplete run")
        sample = validate_row(rows[count], key, header)
        groups.setdefault(key[1:], []).append(sample)
        count += 1
    require(count == len(rows), "unexpected extra samples")
    lines = ["# Hazard pointers in C++20", ""]
    if header["profile"] == "quick":
        lines.extend(["**Smoke test only. Discard these timings.**", ""])
    lines.extend([
        "Measured {date} on {cpu}, {distro}, kernel `{kernel}`, CPU affinity `{affinity}`. "
        "Load averages went from {load_start} to {load_end}.".format(**header),
        "",
        "LumexLib `{lumex_revision}`, Folly `{folly_revision}`. "
        "{compiler}, {config}, `{flags}`, allocator {allocator}, "
        "`OMP_NUM_THREADS={omp_num_threads}`.".format(**header),
        "",
        "Both engines reclaim inline. The Folly adapter calls `clear_executor()` on the "
        "default domain. A thread-pool configuration can shift work away from the writer.",
        "",
        "{repetitions} paired runs. Read windows target {window_ms} ms after 50 ms "
        "of warm-up. Each serial run used {samples} retirements after 4096 warm-up "
        "retirements. Tables give medians across runs with quartiles in brackets. "
        "Peak columns give maxima across runs.".format(**header),
        "",
        "## Reads",
        "",
        "Times are wall time multiplied by the reader count and divided by completed reads. "
        "Throughput covers all readers. The last column compares paired read rates. "
        "Compare actual write rates too. Missed writer slots are skipped.",
        "",
        "| Holder | Readers | Target writes/s | Engine | ns/read per reader | M reads/s | "
        "Actual k writes/s | Cleanup (us) | LumexLib / Folly |",
        "| --- | ---: | ---: | --- | ---: | ---: | ---: | ---: | ---: |",
    ])
    for mode, readers, hz in workloads(header):
        if not readers:
            continue
        rates = {}
        for engine in ENGINES:
            data = groups[mode, readers, hz, engine]
            rates[engine] = [r["operations"] * 1000 / r["elapsed_ns"] for r in data]
        ratio = interval([a / b for a, b in zip(rates["lumex"], rates["folly"])])
        for engine in ENGINES:
            data = groups[mode, readers, hz, engine]
            time = interval([readers * 1000 / rate for rate in rates[engine]])
            writes = interval([r["writes"] * 1e6 / r["elapsed_ns"] for r in data]) if hz else "-"
            cleanup = interval([r["cleanup_ns"] / 1000 for r in data]) if hz else "-"
            lines.append(f"| `{mode}` | {readers} | {hz} | {engine} | {time} | "
                         f"{interval(rates[engine])} | {writes} | {cleanup} | "
                         f"{ratio if engine == 'lumex' else '-'} |")

    lines.extend([
        "", "## Single producer", "",
        "The stream includes allocation and inline deletion. The separate latency pass times "
        "only `retire()`, including any inline reclamation. Call percentiles are in ns. "
        "Clock costs remain in the samples. Final cleanup is timed separately in every pass.",
        "",
        "| Engine | Stream ns/op | M ops/s | Stream cleanup (us) | Mean call (ns) | "
        "Clock p50 (ns) | p50 | p99 | p99.9 | p99.99 | Median of maxima | Worst (ns) | Call pass cleanup (us) |",
        "| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |",
    ])
    for engine in ENGINES:
        stream = groups["retire", 0, 0, engine]
        calls = groups["retire_latency", 0, 0, engine]
        cost = [r["elapsed_ns"] / r["operations"] for r in stream]
        cells = [engine, interval(cost), interval([1000 / t for t in cost]),
                 interval([r["cleanup_ns"] / 1000 for r in stream]),
                 interval([r["elapsed_ns"] / r["operations"] for r in calls])]
        cells.extend(f"{statistics.median(r[key] for r in calls):g}"
                     for key in ("clock_p50_ns", *TAILS))
        cells.extend([str(max(r["max_ns"] for r in calls)),
                      interval([r["cleanup_ns"] / 1000 for r in calls])])
        lines.append("| " + " | ".join(cells) + " |")

    lines.extend([
        "", "## Retained nodes", "",
        "Separate instrumented streams count retired node bytes up to destruction. "
        "The pinned stream releases its first node immediately before the final cleanup. "
        "Both instrumented streams finished with zero pending nodes. Counts exclude allocator "
        "overhead and domain storage.",
        "",
        "| Workload | Engine | Peak at handoff (B) | Peak after return (B) | "
        "Before cleanup (B) | Cleanup (us) |",
        "| --- | --- | ---: | ---: | ---: | ---: |",
    ])
    for mode in ("retention", "retention_pinned"):
        for engine in ENGINES:
            data = groups[mode, 0, 0, engine]
            peak = max(r["peak_bytes"] for r in data)
            returned = max(r["returned_peak_bytes"] for r in data)
            pending = statistics.median(r["pending_bytes"] for r in data)
            cleanup = interval([r["cleanup_ns"] / 1000 for r in data])
            lines.append(f"| `{mode}` | {engine} | {peak} | {returned} | {pending:g} | {cleanup} |")
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--exe", type=Path, help="path to LumexHazardPointerFollyBenchmark")
    source.add_argument("--analyze", type=Path, help="regenerate Markdown from the recorded CSV")
    parser.add_argument("--out-dir", type=Path, required=True)
    parser.add_argument("--quick", action="store_true", help="smoke test with reduced defaults")
    parser.add_argument("--threads", help="comma-separated reader counts (default 1,2,3)")
    parser.add_argument("--repetitions", type=int, help="paired rounds (default 10)")
    parser.add_argument("--window-ms", type=int, help="measurement window (default 200)")
    parser.add_argument("--samples", type=int, help="serial sample count (default 200500)")
    parser.add_argument("--writer-hz", type=int, default=50000, help="writer target (default 50000)")
    parser.add_argument("--date", default=datetime.date.today().isoformat())
    parser.add_argument("--lumex-revision", default="", help="LumexLib commit ID")
    parser.add_argument("--folly-revision", default="", help="Folly commit ID")
    parser.add_argument("--allocator", default="", help="allocator and version")
    parser.add_argument("--flags", default="", help="common compiler flags, e.g. --flags='-O3 -DNDEBUG'")
    args = parser.parse_args()
    if args.analyze:
        header, rows = read_run(args.analyze)
    else:
        if args.threads is None:
            args.threads = "1" if args.quick else "1,2,3"
        if args.repetitions is None:
            args.repetitions = 2 if args.quick else 10
        if args.window_ms is None:
            args.window_ms = 20 if args.quick else 200
        if args.samples is None:
            args.samples = 10500 if args.quick else 200500
        header, rows = measure(args)
    markdown = report(header, rows)
    args.out_dir.mkdir(parents=True, exist_ok=True)
    stem = "folly_quick" if header["profile"] == "quick" else "folly"
    if not args.analyze:
        write_csv(args.out_dir / f"{stem}.csv", header, rows)
    (args.out_dir / f"{stem}.md").write_text(markdown, encoding="utf-8")


if __name__ == "__main__":
    try:
        main()
    except (KeyError, OSError, ValueError, TypeError, csv.Error, subprocess.SubprocessError) as error:
        sys.exit(f"run_folly.py: {error}")
