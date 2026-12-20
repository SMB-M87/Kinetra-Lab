import json
import pathlib
import re
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from io import StringIO

ROOT = pathlib.Path(__file__).resolve().parents[3]
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import step_budget  # noqa: E402

CTEST = """\
 1/3 Test    #1: kinetra_fast ..........   Passed    1.50 sec
 2/3 Test    #7: kinetra_i4sim:the 8640x4800 factory ...   Passed  258.92 sec
 3/3 Test   #12: kinetra_evo:the books ..........***Failed  240.71 sec
"""


class SlowestTests(unittest.TestCase):
    def test_orders_by_time_and_keeps_failures(self):
        self.assertEqual(
            step_budget.slowest_tests(CTEST, 2),
            [("kinetra_i4sim:the", 258.92), ("kinetra_evo:the", 240.71)],
        )

    def test_empty_output_has_none(self):
        self.assertEqual(step_budget.slowest_tests(""), [])


class Report(unittest.TestCase):
    def test_within_budget_names_the_margin(self):
        line, over = step_budget.report(20 * 60, 30, CTEST)
        self.assertFalse(over)
        self.assertIn("20m 00s of 30m 00s, margin 10m 00s", line)
        self.assertIn("`kinetra_i4sim:the` 259 s", line)

    def test_over_budget_warns(self):
        line, over = step_budget.report(29 * 60 + 10, 30, "")
        self.assertTrue(over)
        self.assertIn("exceeded", line)

    def test_main_appends_to_summary_and_prints_a_warning(self):
        with tempfile.TemporaryDirectory() as tmp:
            summary = pathlib.Path(tmp) / "summary.md"
            out = StringIO()
            with redirect_stdout(out):
                step_budget.main(["--elapsed", "1700", "--limit-minutes", "30", "--summary", str(summary)])
            self.assertIn("margin 1m 40s", summary.read_text())
            self.assertIn("::warning title=Coverage step near its limit::", out.getvalue())


class CiStep(unittest.TestCase):
    def step(self):
        workflow = (ROOT / ".github/workflows/ci.yml").read_text()
        match = re.search(
            r"- name: Logic suites with coverage counters.*?timeout-minutes: (\d+)\n(.*?)\n\n", workflow, re.S
        )
        self.assertIsNotNone(match, "the coverage step in ci.yml")
        return int(match.group(1)), match.group(2)

    def test_budget_check_reads_the_steps_own_limit(self):
        limit, run = self.step()
        self.assertIn("tools/coverage/step_budget.py", run)
        self.assertIn(f"--limit-minutes {limit} ", run)

    def test_coverage_preset_leaves_out_the_gates(self):
        presets = json.loads((ROOT / "CMakePresets.json").read_text())
        coverage = next(p for p in presets["testPresets"] if p["name"] == "coverage")
        excluded = re.compile(coverage["filter"]["exclude"]["label"])
        for label in ("soak", "gate"):
            self.assertTrue(excluded.match(label), label)
        self.assertFalse(excluded.match("unit"))
        self.assertTrue(re.match(coverage["filter"]["exclude"]["name"], "kinetra_evo_arguments:school-exam"))
        self.assertIsNone(re.match(coverage["filter"]["exclude"]["name"], "kinetra_lab_run_log"))


if __name__ == "__main__":
    unittest.main()
