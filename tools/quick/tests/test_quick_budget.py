import contextlib
import io
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock
from xml.etree import ElementTree

QUICK = Path(__file__).resolve().parents[1]
ROOT = QUICK.parents[1]
sys.path.insert(0, str(QUICK))

import quick_budget  # noqa: E402

EXCLUDE = quick_budget.quick_exclude(json.loads((ROOT / "CMakePresets.json").read_text(encoding="utf-8")))

PROJECT = """\
cmake_minimum_required(VERSION 3.16)
project(quick NONE)
enable_testing()
add_subdirectory(lab)
add_subdirectory(quick)
"""
LAB = """\
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/cases.cmake" [===[
add_test([==[suite:one, two; and [0, 1) # not a heading]==] "${CMAKE_COMMAND}" -E true)
add_test([==[suite:a "quoted" back\\slash]==] "${CMAKE_COMMAND}" -E true)
add_test([==[suite:short]==] "${CMAKE_COMMAND}" -E true)
set_tests_properties([==[suite:one, two; and [0, 1) # not a heading]==] [==[suite:a "quoted" back\\slash]==] [==[suite:short]==] PROPERTIES LABELS "unit;slow")
]===])
set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES "${CMAKE_CURRENT_BINARY_DIR}/cases.cmake")
add_test(NAME plain COMMAND "${CMAKE_COMMAND}" -E true)
set_tests_properties(plain PROPERTIES LABELS unit)
"""
NAMES = """\
# lab
plain
suite:a "quoted" back\\slash
suite:one, two; and [0, 1) # not a heading

# other
suite:gone
"""
SLOW_ONCE = 'add_test(NAME slow_once COMMAND sh -c "test -f ran || { touch ran; sleep 2; }")'


def labels_in(build: Path) -> dict[str, set[str]]:
    result = subprocess.run(
        ["ctest", "--show-only=json-v1"], cwd=build, capture_output=True, text=True, check=True
    )
    return {
        test["name"]: {label for p in test["properties"] if p["name"] == "LABELS" for label in p["value"]}
        for test in json.loads(result.stdout)["tests"]
    }


class LabelTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temporary = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temporary.cleanup)
        cls.source = Path(temporary.name)
        cls.build = cls.source / "build"
        for folder in ("lab", "quick"):
            (cls.source / folder).mkdir()
        (cls.source / "CMakeLists.txt").write_text(PROJECT, encoding="utf-8")
        (cls.source / "lab" / "CMakeLists.txt").write_text(LAB, encoding="utf-8")
        shutil.copy(QUICK / "CMakeLists.txt", cls.source / "quick" / "CMakeLists.txt")

    def labels(self, names: str) -> dict[str, set[str]]:
        (self.source / "quick" / "over_budget.txt").write_text(names, encoding="utf-8")
        result = subprocess.run(
            ["cmake", "-S", str(self.source), "-B", str(self.build)], capture_output=True, text=True, check=False
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return labels_in(self.build)

    def test_the_named_tests_become_long_and_keep_their_labels(self):
        labels = self.labels(NAMES)
        self.assertEqual(labels["plain"], {"unit", "long"})
        self.assertEqual(labels['suite:a "quoted" back\\slash'], {"unit", "slow", "long"})
        self.assertEqual(labels["suite:one, two; and [0, 1) # not a heading"], {"unit", "slow", "long"})
        self.assertEqual(labels["suite:short"], {"unit", "slow"})

    def test_a_name_taken_off_the_list_loses_the_label(self):
        self.labels(NAMES)
        self.assertEqual(self.labels("# lab\nsuite:short\n")["plain"], {"unit"})

    def test_windows_line_ends_give_the_same_labels(self):
        self.assertEqual(self.labels(NAMES.replace("\n", "\r\n")), self.labels(NAMES))


class ListTests(unittest.TestCase):
    def test_every_owner_is_sorted_and_no_name_stands_twice(self):
        text = quick_budget.LIST.read_text(encoding="utf-8")
        kept = quick_budget.listed_names(quick_budget.KEPT.read_text(encoding="utf-8"))
        self.assertEqual(set(kept) & set(quick_budget.listed_names(text)), set())
        owners = [line for line in text.splitlines() if line.startswith("#")]
        self.assertEqual(owners, sorted(set(owners)))
        for block in text.split("\n\n"):
            names = quick_budget.listed_names(block)
            self.assertEqual(names, sorted(names))
        names = quick_budget.listed_names(text)
        self.assertEqual(len(names), len(set(names)))


class ReadingTests(unittest.TestCase):
    def test_only_quick_tests_over_the_limit_are_slow(self):
        labels = {name: ["unit", name] for name in ("long", "slow", "soak", "gate", "graphics", "release-shot")}
        labels.update({"over": ["unit"], "at": ["unit"], "none": [], "other:over": ["unit"]})
        ran = {name: quick_budget.Result("run", 0.4 if name == "at" else 1.0, own) for name, own in labels.items()}
        self.assertEqual(quick_budget.slow_tests(ran, EXCLUDE, 0.4, ["other:over"]), {"over": 1.0, "none": 1.0})


class MainTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.build = Path(temporary.name)
        self.names = self.build / "names.txt"
        self.names.write_text("# lab\nsuite:known\n", encoding="utf-8")
        self.kept = self.build / "kept.txt"
        self.kept.write_text("", encoding="utf-8")
        self.calls = []

    def write_results(self, file: Path, taken: dict[str, float], failed: tuple[str, ...] = ()) -> None:
        suite = ElementTree.Element("testsuite")
        for name, seconds in taken.items():
            status = "fail" if name in failed else "run"
            case = ElementTree.SubElement(suite, "testcase", name=name, time=str(seconds), status=status)
            properties = ElementTree.SubElement(case, "properties")
            label = "long" if name == "suite:known" else "unit"
            ElementTree.SubElement(properties, "property", name="cmake_labels", value=label)
        ElementTree.ElementTree(suite).write(file)

    def run_main(self, taken: dict[str, float], alone: list[dict[str, float]],
                 failed: tuple[tuple[str, ...], ...] = ((), ()), options: tuple[str, ...] = ()) -> tuple[int, str]:
        results = self.build / "ctest.xml"
        if taken:
            self.write_results(results, taken)

        def ctest(*arguments: str) -> str:
            if "--show-only=json-v1" in arguments:
                return json.dumps({"tests": [{"name": name} for name in ("suite:known", "suite:quick", "suite:other")]})
            self.calls.append(arguments)
            file = Path(arguments[arguments.index("--output-junit") + 1])
            self.write_results(file, alone.pop(0), failed[len(self.calls) - 1])
            return ""

        output = io.StringIO()
        self.summary = self.build / "summary.md"
        with mock.patch.multiple(quick_budget, ctest=ctest, LIST=self.names, KEPT=self.kept), \
                mock.patch.dict(os.environ, GITHUB_STEP_SUMMARY=str(self.summary)):
            with contextlib.redirect_stdout(output):
                code = quick_budget.main(["--preset", "ci", "--results", str(results), *options])
        return code, output.getvalue()

    def test_a_run_within_the_budget_passes_and_runs_nothing_again(self):
        code, output = self.run_main({"suite:known": 9.0, "suite:quick": 0.2, "suite:other": 0.4}, [])
        self.assertEqual((code, self.calls), (0, []))
        self.assertIn("2 quick tests", output)

    def test_a_test_that_is_slow_alone_too_fails_with_the_line_to_add(self):
        code, output = self.run_main(
            {"suite:known": 9.0, "suite:quick": 0.9, "suite:other": 0.1}, [{"suite:quick": 0.8}, {"suite:quick": 0.7}]
        )
        self.assertEqual(code, 1)
        self.assertIn("::error title=Slow quick tests::", output)
        self.assertIn("  0.70 s  suite:quick", output)
        self.assertFalse(self.summary.exists())
        self.assertNotIn("suite:other", output)
        self.assertEqual(self.calls[0][-1], ",0,,2")

    def test_a_slow_test_only_warns_with_the_option_and_stands_in_the_summary(self):
        code, output = self.run_main({"suite:known": 9.0, "suite:quick": 0.9}, [{"suite:quick": 0.8}] * 2,
                                     options=("--slow-only-warns",))
        self.assertEqual(code, 0, output)
        self.assertIn("::warning title=Slow quick tests::", output)
        self.assertNotIn("::error", output)
        written = self.summary.read_text(encoding="utf-8")
        self.assertIn("tools/quick/over_budget.txt", written)
        self.assertIn("  0.80 s  suite:quick", written)
        self.assertNotIn("::", written)

    def test_a_slow_test_that_fails_alone_only_warns_with_the_option(self):
        code, output = self.run_main({"suite:known": 9.0, "suite:quick": 0.9}, [{"suite:quick": 0.0}] * 2,
                                     (("suite:quick",), ("suite:quick",)), ("--slow-only-warns",))
        self.assertEqual(code, 0, output)
        self.assertIn("::warning title=Failed alone::", output)
        self.assertIn("Failed alone", self.summary.read_text(encoding="utf-8"))

    def test_a_missing_name_fails_with_the_option_also_next_to_a_slow_test(self):
        for seconds in (0.1, 0.9):
            with self.subTest(seconds):
                self.calls.clear()
                code, output = self.run_main({"suite:quick": seconds}, [{"suite:quick": seconds}] * 2,
                                             options=("--slow-only-warns",))
                self.assertEqual(code, 1, output)
                self.assertIn("::error title=Unknown tests in tools/quick::", output)

    def test_without_a_run_the_option_changes_nothing(self):
        self.assertEqual(self.run_main({}, [], options=("--slow-only-warns",))[0], 2)

    def test_a_test_that_is_fast_alone_passes(self):
        code, _ = self.run_main({"suite:known": 9.0, "suite:quick": 0.9, "suite:other": 0.9},
                                [{"suite:quick": 0.3, "suite:other": 0.5}, {"suite:other": 0.4}])
        self.assertEqual((code, self.calls[0][-1], self.calls[1][-1]), (0, ",0,,2,3", ",0,,3"))

    def test_a_test_that_fails_alone_keeps_its_first_time_and_is_named_as_failed(self):
        code, output = self.run_main({"suite:known": 9.0, "suite:quick": 0.9}, [{"suite:quick": 0.0}] * 2,
                                     (("suite:quick",), ("suite:quick",)))
        self.assertEqual(code, 1)
        self.assertIn("  0.90 s  suite:quick", output)
        self.assertIn("Failed alone", output)

    def test_a_test_that_fails_alone_once_and_then_passes_fast_is_fast(self):
        code, output = self.run_main({"suite:known": 9.0, "suite:quick": 0.9},
                                     [{"suite:quick": 0.0}, {"suite:quick": 0.1}], (("suite:quick",), ()))
        self.assertEqual(code, 0, output)

    def test_a_listed_name_that_did_not_run_fails(self):
        code, output = self.run_main({"suite:quick": 0.1}, [])
        self.assertEqual(code, 1)
        self.assertIn("  suite:known", output)

    def test_a_test_that_is_kept_quick_may_be_slow_but_must_run(self):
        self.kept.write_text("# lab\nsuite:quick\n", encoding="utf-8")
        code, _ = self.run_main({"suite:known": 9.0, "suite:quick": 0.9}, [])
        self.assertEqual((code, self.calls), (0, []))
        code, output = self.run_main({"suite:known": 9.0}, [])
        self.assertEqual(code, 1)
        self.assertIn("  suite:quick", output)

    def test_a_part_that_is_none_is_refused(self):
        for part in ("0/2", "3/2", "1", "1/0", "a/2"):
            with self.subTest(part), contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
                self.run_main({"suite:known": 9.0}, [], options=("--part", part))

    def test_without_a_run_it_says_so(self):
        code, output = self.run_main({}, [])
        self.assertEqual(code, 2)
        self.assertIn("No test run", output)


class RealRunTests(unittest.TestCase):
    def check(self, cases: str) -> tuple[int, str]:
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        root = Path(temporary.name).resolve()
        self.build = root / "build"
        self.results = self.build / "ctest.xml"
        preset = {"configurePreset": "ci", "filter": {"exclude": {"label": "^slow$"}}}
        (root / "CMakePresets.json").write_text(json.dumps({
            "version": 6,
            "configurePresets": [{"name": "ci", "binaryDir": str(self.build)}],
            "testPresets": [{"name": "ci", **preset, "output": {"outputJUnitFile": str(self.results)}},
                            {"name": "dev-quick", **preset}],
        }), encoding="utf-8")
        (root / "names.txt").write_text("", encoding="utf-8")
        (root / "CMakeLists.txt").write_text(
            f"cmake_minimum_required(VERSION 3.20)\nproject(run NONE)\nenable_testing()\n{cases}", encoding="utf-8"
        )
        for command in (["cmake", "--preset", "ci"], ["ctest", "--preset", "ci"]):
            subprocess.run(command, cwd=root, capture_output=True, check=True)
        output = io.StringIO()
        with mock.patch.multiple(quick_budget, ROOT=root, LIST=root / "names.txt", KEPT=root / "names.txt"):
            with contextlib.redirect_stdout(output):
                code = quick_budget.main(["--preset", "ci", "--results", str(self.results), "--limit", "1"])
        return code, output.getvalue()

    def ran_alone(self) -> set[str]:
        return set(quick_budget.read_results(self.build / "ctest.alone.xml"))

    def test_a_skipped_test_did_not_run_and_a_tests_own_output_gives_no_result(self):
        code, output = self.check(
            """add_test(NAME runs COMMAND "${CMAKE_COMMAND}" -E echo
                "3/9 Test: other\nTest time =   9.00 sec\n</system-out></testcase><testcase name='x' time='9'/>")
            add_test(NAME by_code COMMAND "${CMAKE_COMMAND}" -E false)
            add_test(NAME by_text COMMAND "${CMAKE_COMMAND}" -E echo no)
            set_tests_properties(by_code PROPERTIES SKIP_RETURN_CODE 1)
            set_tests_properties(by_text PROPERTIES SKIP_REGULAR_EXPRESSION no)
            """
        )
        self.assertEqual(code, 0, output)
        self.assertIn("1 quick tests", output)
        self.assertEqual(set(quick_budget.read_results(self.results)), {"runs", "by_code", "by_text"})

    def test_a_fixture_that_the_preset_leaves_out_does_not_shift_the_numbers(self):
        code, output = self.check(
            f"""add_test(NAME setup COMMAND true)
            {SLOW_ONCE}
            add_test(NAME last COMMAND true)
            set_tests_properties(setup PROPERTIES FIXTURES_SETUP folder LABELS slow)
            set_tests_properties(last PROPERTIES FIXTURES_REQUIRED folder)
            """
        )
        self.assertEqual(code, 0, output)
        self.assertEqual(self.ran_alone(), {"slow_once"})

    def test_a_test_that_lists_the_tests_of_the_same_build_tree_changes_nothing(self):
        code, output = self.check(
            f"""add_test(NAME first COMMAND true)
            {SLOW_ONCE}
            add_test(NAME lists COMMAND "${{CMAKE_CTEST_COMMAND}}" --show-only=json-v1
                WORKING_DIRECTORY "${{CMAKE_BINARY_DIR}}")
            set_tests_properties(lists PROPERTIES DEPENDS "first;slow_once")
            """
        )
        self.assertEqual(code, 0, output)
        self.assertIn("3 quick tests", output)
        self.assertEqual(self.ran_alone(), {"slow_once"})


if __name__ == "__main__":
    unittest.main()
