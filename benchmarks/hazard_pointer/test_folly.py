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
            self.invoke(*run, "--analyze", csv, "--out-dir", out / "replay")
            report = (out / "folly_quick.md").read_text(encoding="utf-8")
            self.assertEqual(report, (out / "replay/folly_quick.md").read_text(encoding="utf-8"))
            self.assertIn("Smoke test only", report)

            with self.assertRaises(ValueError):
                runner.report(dict(header, profile="measurement"), rows)
            for field, value in (("operations", "0"), ("elapsed_ns", "1"),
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
