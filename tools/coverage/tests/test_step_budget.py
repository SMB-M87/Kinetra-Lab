import json
import os
import pathlib
import re
import subprocess
import sys
import tempfile
import textwrap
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
            [("kinetra_i4sim:the 8640x4800 factory", 258.92), ("kinetra_evo:the books", 240.71)],
        )

    def test_empty_output_has_none(self):
        self.assertEqual(step_budget.slowest_tests(""), [])


class Report(unittest.TestCase):
    def test_within_budget_names_the_margin(self):
        line, over = step_budget.report(20 * 60, 30, CTEST)
        self.assertFalse(over)
        self.assertIn("20m 00s of 30m 00s, margin 10m 00s", line)
        self.assertIn("`kinetra_i4sim:the 8640x4800 factory` 259 s", line)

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


REAL_CTEST = """\
Test project /work/build-coverage
    Start 1: kinetra_i4sim:the 8640x4800 factory
    Start 2: kinetra_fast
1/6 Test #2: kinetra_fast ..................................   Passed    0.40 sec
2/6 Test #3: kinetra_shared:a record keeps its order .......   Passed   12.00 sec
3/6 Test #4: kinetra_demo:agents ...........................   Passed   30.00 sec
4/6 Test #5: kinetra_dotio:the board .......................   Passed   40.00 sec
5/6 Test #6: kinetra_bench_adapter .........................   Passed   50.00 sec
6/6 Test #1: kinetra_i4sim:the 8640x4800 factory ...........   Passed  258.92 sec

100% tests passed, 0 tests failed out of 6

Total Test time (real) = 259.10 sec
"""


class SlowestTestsAsCtestPrintsThem(unittest.TestCase):
    def test_names_a_case_with_spaces_in_full(self):
        self.assertEqual(step_budget.slowest_tests(REAL_CTEST, 1), [("kinetra_i4sim:the 8640x4800 factory", 258.92)])

    def test_lists_the_five_slowest_and_drops_the_rest(self):
        names = [name for name, _ in step_budget.slowest_tests(REAL_CTEST)]
        self.assertEqual(len(names), 5)
        self.assertNotIn("kinetra_fast", names)


class BudgetBoundary(unittest.TestCase):
    def test_exactly_the_budget_is_not_over_it(self):
        line, over = step_budget.report(0.75 * 30 * 60, 30, "")
        self.assertFalse(over)
        self.assertNotIn("exceeded", line)

    def test_one_second_above_the_budget_warns(self):
        _, over = step_budget.report(0.75 * 30 * 60 + 1, 30, "")
        self.assertTrue(over)

    def test_the_share_option_moves_the_budget(self):
        out = StringIO()
        with redirect_stdout(out):
            step_budget.main(["--elapsed", "1000", "--limit-minutes", "30", "--share", "0.5"])
        self.assertIn("::warning", out.getvalue())


class MainInTheStep(unittest.TestCase):
    def test_keeps_what_the_summary_already_holds(self):
        with tempfile.TemporaryDirectory() as tmp:
            summary = pathlib.Path(tmp) / "summary.md"
            summary.write_text("earlier step\n")
            with redirect_stdout(StringIO()):
                step_budget.main(["--elapsed", "600", "--limit-minutes", "30", "--summary", str(summary)])
            text = summary.read_text()
            self.assertTrue(text.startswith("earlier step\n"))
            self.assertIn("10m 00s of 30m 00s, margin 20m 00s", text)

    def test_a_missing_log_still_reports_and_passes(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = StringIO()
            with redirect_stdout(out):
                code = step_budget.main(
                    ["--elapsed", "1500", "--limit-minutes", "30", "--ctest-log", str(pathlib.Path(tmp) / "none.log")]
                )
            self.assertEqual(code, 0)
            self.assertIn("margin 5m 00s", out.getvalue())
            self.assertNotIn("Slowest", out.getvalue())

    def test_a_warning_never_fails_the_step(self):
        with redirect_stdout(StringIO()):
            self.assertEqual(step_budget.main(["--elapsed", "1799", "--limit-minutes", "30"]), 0)


class GateLabel(unittest.TestCase):
    def test_bench_gates_carry_gate_and_keep_unit(self):
        bench = (ROOT / "tools/bench/CMakeLists.txt").read_text()
        for gate in ("kinetra_bench_guarantee_mutation:", "kinetra_bench_standard:"):
            match = re.search(rf"set_tests_properties\({re.escape(gate)}\S* PROPERTIES LABELS \"([^\"]*)\"", bench)
            self.assertIsNotNone(match, gate)
            self.assertEqual(set(match.group(1).split(";")), {"unit", "gate"}, gate)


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

    def test_the_engine_is_optimized_and_only_labs_own_code_counts(self):
        presets = json.loads((ROOT / "CMakePresets.json").read_text())
        coverage = next(p for p in presets["configurePresets"] if p["name"] == "coverage")["cacheVariables"]
        self.assertEqual(coverage["KINETRA_LAB_COVERAGE"], "ON")
        self.assertNotIn("CMAKE_CXX_FLAGS", coverage)
        before, after = (ROOT / "CMakeLists.txt").read_text().split('add_subdirectory("${KINETRA_SOURCE_DIR}"')
        self.assertIn('string(APPEND CMAKE_CXX_FLAGS_DEBUG " -O2")', before)
        self.assertNotIn("(--coverage)", before)
        self.assertIn('set(CMAKE_CXX_FLAGS_DEBUG "${lab_debug_flags}")', after)
        self.assertIn("add_compile_options(--coverage)", after)
        self.assertLess(after.index("add_compile_options(--coverage)"), after.index("add_subdirectory("))


SLOW_RUNNER_CUT_OFF_SECONDS = 31 * 60 + 30
SLOW_RUNNER_SECONDS = 25 * 60 + 58
OTHER_STEPS_MINUTES = 2


class CoverageStepOnASlowRunner(unittest.TestCase):
    def setUp(self):
        workflow = (ROOT / ".github/workflows/ci.yml").read_text()
        job = re.search(r"^  linux:\n(.*?)(?=^  \S)", workflow, re.S | re.M).group(1)
        step = re.search(r"^      - name: Logic suites with coverage counters.*?(?=^      - )", job, re.S | re.M).group(0)
        self.job_limit = int(re.search(r"^    timeout-minutes: (\d+)$", job, re.M).group(1))
        self.limit = int(re.search(r"^        timeout-minutes: (\d+)$", step, re.M).group(1))
        self.script = textwrap.dedent(step.split("        run: |\n", 1)[1])

    def run_step(self, elapsed, ctest_exit=0):
        with tempfile.TemporaryDirectory() as tmp:
            folder = pathlib.Path(tmp)
            for name, body in (("cmake", "exit 0"), ("ctest", f"echo '{CTEST}'; exit {ctest_exit}")):
                (folder / name).write_text(f"#!/bin/sh\n{body}\n")
                (folder / name).chmod(0o755)
            summary = folder / "summary.md"
            environment = os.environ | {
                "PATH": f"{folder}{os.pathsep}{os.environ['PATH']}",
                "RUNNER_TEMP": tmp,
                "GITHUB_STEP_SUMMARY": str(summary),
            }
            done = subprocess.run(
                ["bash", "--noprofile", "--norc", "-e", "-o", "pipefail", "-c", f"SECONDS={elapsed}\n{self.script}"],
                cwd=ROOT, env=environment, capture_output=True, text=True,
            )
            return done, summary.read_text() if summary.exists() else ""

    def test_the_run_that_was_cut_off_fits_in_the_step(self):
        self.assertGreater(self.limit * 60, SLOW_RUNNER_CUT_OFF_SECONDS)

    def test_the_step_ends_before_the_job_is_cut_off(self):
        self.assertGreaterEqual(self.job_limit - self.limit, OTHER_STEPS_MINUTES)

    def test_a_slow_runner_gets_no_warning(self):
        done, summary = self.run_step(SLOW_RUNNER_SECONDS)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertNotIn("::warning", done.stdout)
        self.assertIn(f"of {self.limit}m 00s", summary)
        self.assertIn("`kinetra_i4sim:the 8640x4800 factory` 259 s", summary)

    def test_a_step_near_its_limit_warns_and_passes(self):
        done, summary = self.run_step(self.limit * 60 - 60)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertIn("::warning title=Coverage step near its limit::", done.stdout)
        self.assertIn("exceeded", summary)

    def test_a_failing_suite_fails_the_step(self):
        done, _ = self.run_step(60, ctest_exit=8)
        self.assertEqual(done.returncode, 8)


if __name__ == "__main__":
    unittest.main()
