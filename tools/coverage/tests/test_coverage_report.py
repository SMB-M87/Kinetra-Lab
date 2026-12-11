"""Unit tests of coverage_report.py: the modules of the files, the totals and the table, and
a gcovr JSON summary turned into summary.md."""

import json
import re
import pathlib
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from io import StringIO

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import coverage_report  # noqa: E402


def entry(filename, lines, functions=(0, 0), branches=(0, 0)):
    return {
        "filename": filename,
        "line_covered": lines[0],
        "line_total": lines[1],
        "function_covered": functions[0],
        "function_total": functions[1],
        "branch_covered": branches[0],
        "branch_total": branches[1],
    }


FILES = [
    entry("labs/i4sim/src/controller.cpp", (80, 100), (9, 10), (30, 60)),
    entry("labs/i4sim/include/i4sim/controller.h", (10, 10), (1, 1)),
    entry("labs/demo/src/application.cpp", (50, 200), (5, 20), (10, 40)),
    entry("labs/shared/include/kinetra_lab/debug.h", (3, 4)),
    entry("labs/i4sim/tests/include/i4sim/testing/showcase.h", (7, 7)),
    entry("tools/bench/src/run_record.cpp", (1, 2)),
    entry("external/Kinetra/src/simulation/world.cpp", (5, 5)),
]


class ModuleTest(unittest.TestCase):
    def test_files_by_prefix_and_tests_left_out(self):
        self.assertEqual(coverage_report.module_of("labs/dotio/src/world.cpp"), "Dotio")
        self.assertEqual(coverage_report.module_of("labs/shared/include/kinetra_lab/debug.h"), "Shared (labs/shared)")
        self.assertEqual(coverage_report.module_of("tools/bench/src/main.cpp"), "Bench (tools/bench)")
        self.assertIsNone(coverage_report.module_of("labs/i4sim/tests/controller_tests.cpp"))
        self.assertIsNone(coverage_report.module_of("external/Kinetra/src/runtime/engine.cpp"))
        self.assertIsNone(coverage_report.module_of("tools/capture/src/stage.cpp"))


class TotalsTest(unittest.TestCase):
    def test_sums_per_module_and_in_total(self):
        counts = coverage_report.totals(FILES)
        self.assertEqual(counts["i4sim"]["line_covered"], 90)
        self.assertEqual(counts["i4sim"]["line_total"], 110)
        self.assertEqual(counts["i4sim"]["branch_total"], 60)
        self.assertEqual(counts["Demo"]["function_covered"], 5)
        self.assertEqual(counts["Dotio"]["line_total"], 0)
        # Tests and Kinetra are not counted.
        self.assertEqual(counts["Total"]["line_covered"], 80 + 10 + 50 + 3 + 1)
        self.assertEqual(counts["Total"]["line_total"], 100 + 10 + 200 + 4 + 2)

    def test_table_rows_skip_modules_without_lines(self):
        table = coverage_report.markdown(coverage_report.totals(FILES), "Title")
        self.assertIn("### Title", table)
        self.assertIn("| i4sim | 81.8 % (90/110) | 90.9 % (10/11) | 50.0 % (30/60) |", table)
        self.assertIn("| Demo | 25.0 % (50/200) |", table)
        self.assertNotIn("| Dotio |", table)
        self.assertIn("| **Total** | 45.6 % (144/316) |", table)
        self.assertIn("| Shared (labs/shared) | 75.0 % (3/4) | – | – |", table)


class GcovrCommandTest(unittest.TestCase):
    def test_leaves_out_cmakes_compiler_checks_and_the_tests(self):
        root, build = pathlib.Path("/src"), pathlib.Path("/src/build-coverage")
        command = coverage_report.gcovr_command("gcovr", root, build, pathlib.Path("out"))
        excluded = command[command.index("--exclude-directories") + 1]
        self.assertRegex("/src/build-coverage/CMakeFiles/3.28.3", excluded)
        self.assertRegex("/src/build-coverage/CMakeFiles/3.28.3/CompilerIdCXX", excluded)
        self.assertIsNone(re.fullmatch(excluded, "/src/build-coverage/CMakeFiles/t.dir"))
        self.assertEqual(command[command.index("--exclude") + 1], r".*/tests/.*")
        self.assertEqual(command[command.index("--gcov-ignore-parse-errors") + 1], "negative_hits.warn_once_per_file")
        threshold = int(command[command.index("--gcov-suspicious-hits-threshold") + 1])
        self.assertGreater(threshold, 4_341_788_234)  # a real count of CI's run on 2026-12-05
        self.assertLess(threshold, 2**63)  # still stops at a negative count read as unsigned
        self.assertIn("/src/labs/i4sim", command)
        self.assertEqual(command[-1], str(build))
        self.assertEqual(command[command.index("--html-title") + 1], "Kinetra-Lab logic coverage")

    def test_the_title_names_what_ci_measured(self):
        command = coverage_report.gcovr_command("gcovr", pathlib.Path("/src"), pathlib.Path("/b"), pathlib.Path("out"),
                                                "Kinetra-Lab logic coverage, main at 1234567")
        self.assertEqual(command[command.index("--html-title") + 1], "Kinetra-Lab logic coverage, main at 1234567")


class SummaryOnlyTest(unittest.TestCase):
    def test_writes_summary_md_from_a_json_summary(self):
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            summary = root / "gcovr.json"
            summary.write_text(json.dumps({"files": FILES}))
            output = root / "report"
            with redirect_stdout(StringIO()):
                status = coverage_report.main(["--summary-only", str(summary), "--output", str(output)])
            self.assertEqual(status, 0)
            self.assertIn("| **Total** |", (output / "summary.md").read_text())

    def test_a_missing_build_directory_is_an_error(self):
        with tempfile.TemporaryDirectory() as directory:
            status = coverage_report.main(
                ["--root", directory, "--build", "missing", "--output", str(pathlib.Path(directory) / "out")]
            )
            self.assertEqual(status, 2)


if __name__ == "__main__":
    unittest.main()
