#!/usr/bin/env python3
"""Exercise both compiled engines, the runner and the offline report path."""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import run_folly as runner


class ComparisonTest(unittest.TestCase):
    def invoke(self, *command, good=True):
        result = subprocess.run(command, capture_output=True, text=True, timeout=60)
        if good:
            self.assertEqual(result.returncode, 0, result.stderr)
        else:
            self.assertEqual(result.returncode, 1, result.stderr)
            self.assertNotIn("Traceback", result.stderr)

    def test_bad_arguments(self):
        for args in (("bad", "retire", "10000"), ("lumex", "bad", "10000"),
                     ("folly", "retire", "10"), ("lumex", "retire", "10000x"),
                     ("folly", "protect_reset", "0", "0", "1"),
                     ("lumex", "make_protect_destroy", "1", "-1", "100")):
            with self.subTest(args=args):
                self.invoke(self.exe, *args, good=False)

    def test_writer_slots_and_checksum(self):
        key = (1, "protect_reset", 1, 50000, "lumex")
        row = dict(zip(runner.KEY, key), operations=256, checksum=256,
                   writes=10000, elapsed_ns=210000000, cleanup_ns=0)
        header = {"window_ms": "200"}
        runner.validate_row(row, key, header)
        for changes in ({"writes": 0}, {"writes": 10001}, {"writes": 10**9},
                        {"checksum": 0}, {"checksum": 255}):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                runner.validate_row({**row, **changes}, key, header)

    def test_latency_bounds(self):
        key = (1, "retire_latency", 0, 0, "folly")
        row = dict(zip(runner.KEY, key), operations=10000, cleanup_ns=0,
                   clock_p50_ns=1, p50_ns=1, p99_ns=2, p999_ns=3, p9999_ns=4, max_ns=5)
        header = {"samples": "10000"}
        # At the lower bound the first 4999 samples are zero. At the upper
        # bound each interval is filled with its rightmost observed value.
        for total in (5116, 15111):
            runner.validate_row(dict(row, elapsed_ns=total), key, header)
        for total in (1, 5115, 15112):
            with self.subTest(total=total), self.assertRaises(ValueError):
                runner.validate_row(dict(row, elapsed_ns=total), key, header)

    def test_numeric_report(self):
        header = dict(tool="LumexHazardPointerFollyBenchmark", profile="quick",
                      cplusplus="202002", date="2000-01-01", threads="2",
                      repetitions="3", window_ms="128", writer_hz="50000", samples="10000",
                      cpu="", distro="", kernel="", affinity="", load_start="", load_end="",
                      lumex_revision="", folly_revision="", compiler="", config="Release",
                      flags="", allocator="", omp_num_threads="")
        rows = []
        for key in runner.schedule(header):
            rep, mode, readers, hz, engine = key
            row = dict(zip(runner.KEY, key), operations=10000, cleanup_ns=1000)
            if readers:
                # Paired rates of 1, 0.5, 4 give a median ratio of 1. Dividing
                # the two median rates instead would give 2.
                rate = (10, 20, 40) if engine == "lumex" else (10, 40, 10)
                reads = rate[rep - 1] * 128000
                row.update(operations=reads, elapsed_ns=128000000, checksum=reads,
                           writes=3200 if hz else 0, cleanup_ns=1000 if hz else 0)
            elif mode == "retire":
                row.update(elapsed_ns=100000)
            elif mode == "retire_latency":
                row.update(elapsed_ns=10000 * rep, clock_p50_ns=1, p50_ns=rep,
                           p99_ns=2 * rep, p999_ns=3 * rep, p9999_ns=4 * rep, max_ns=5 * rep)
            else:
                row.update(peak_bytes=64000, returned_peak_bytes=63936, pending_bytes=64)
            rows.append(row)
        text = runner.report(header, rows)
        self.assertIn("| `protect_reset` | 2 | 50000 | lumex | 100.00 [75.00, 150.00] | "
                      "20.00 [15.00, 30.00] | 25.00 [25.00, 25.00] | 1.00 [1.00, 1.00] | "
                      "1.00 [0.75, 2.50] |", text)
        self.assertIn("| lumex | 10.00 [10.00, 10.00] | 100.00 [100.00, 100.00] | "
                      "1.00 [1.00, 1.00] | 2.00 [1.50, 2.50] | 1 | 2 | 4 | 6 | 8 | 10 | 15 |", text)

    def test_round_trip(self):
        run = [sys.executable, "-B", runner.__file__]
        with tempfile.TemporaryDirectory() as temp:
            out = Path(temp)
            self.invoke(*run, "--exe", self.exe, "--quick", "--out-dir", out)
            csv = out / "folly_quick.csv"
            header, rows = runner.read_run(csv)
            self.assertEqual(len(rows), 32)
            self.assertEqual([rows[i]["engine"] for i in (0, 1, 2, 3)],
                             ["lumex", "folly", "folly", "lumex"])
            self.assertEqual(rows[-1]["engine"], "lumex")
            for row in rows:
                if row["workload"] in runner.READS and row["writer_hz"] == "0":
                    self.assertEqual(row["checksum"], row["operations"])
            self.invoke(*run, "--analyze", csv, "--out-dir", out / "replay")
            report = (out / "folly_quick.md").read_text(encoding="utf-8")
            self.assertEqual(report, (out / "replay/folly_quick.md").read_text(encoding="utf-8"))
            self.assertIn("Smoke test only", report)

            raw = csv.read_text(encoding="utf-8")
            for invalid in ("# lumex_revision=1234567\n" + raw,
                            raw.replace("writes,checksum,", "writes,writes,checksum,", 1)):
                duplicate = out / "duplicate.csv"
                duplicate.write_text(invalid, encoding="utf-8")
                with self.assertRaises(ValueError):
                    runner.read_run(duplicate)

            with self.assertRaises(ValueError):
                runner.report(dict(header, profile="measurement"), rows)
            for field, value in (("operations", "0"), ("elapsed_ns", "1"),
                                 ("checksum", "1"), ("checksum", str(int(rows[0]["operations"]) + 1)),
                                 ("engine", "folly"), ("writes", "1")):
                with self.subTest(field=field), self.assertRaises(ValueError):
                    runner.report(header, [{**rows[0], field: value}, *rows[1:]])
            for workload, field, value in (("retire_latency", "p99_ns", "999999999999"),
                                            ("retention_pinned", "pending_bytes", "0"),
                                            ("retention", "peak_bytes", "1")):
                altered = [dict(r) for r in rows]
                next(r for r in altered if r["workload"] == workload)[field] = value
                with self.subTest(field=field), self.assertRaises(ValueError):
                    runner.report(header, altered)
            runner.write_csv(out / "partial.csv", header, rows[:-1])
            self.invoke(*run, "--analyze", out / "partial.csv", "--out-dir", out, good=False)


if __name__ == "__main__":
    ComparisonTest.exe = sys.argv.pop(1)
    unittest.main()
