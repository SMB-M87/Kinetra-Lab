import contextlib
import io
import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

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


def listing(build: Path) -> dict[str, tuple[int, list[str]]]:
    result = subprocess.run(
        ["ctest", "--show-only=json-v1"], cwd=build, capture_output=True, text=True, check=True
    )
    return quick_budget.tests(json.loads(result.stdout))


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
        return {name: set(labels) for name, (_, labels) in listing(self.build).items()}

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


LOG = """\
Start testing: Dec 23 13:00 UTC
----------------------------------------------------------
2/3 Testing: suite:fast
2/3 Test: suite:fast
Command: "/build/tests"
Output:
----------------------------------------------------------
Test time = soon
<end of output>
Test time =   0.10 sec
----------------------------------------------------------
Test Passed.
"suite:fast" end time: Dec 23 13:00 UTC
"suite:fast" time elapsed: 00:00:00
----------------------------------------------------------

1/3 Testing: suite:a, slow one
1/3 Test: suite:a, slow one
Output:
<end of output>
Test time =  12.50 sec
"""


class ReadingTests(unittest.TestCase):
    def test_the_log_gives_the_time_of_each_test(self):
        self.assertEqual(quick_budget.times(LOG), {"suite:fast": 0.1, "suite:a, slow one": 12.5})

    def test_a_tests_own_output_gives_no_name_and_no_time(self):
        printed = "3/9 Test: suite:other\nTest time =   9.00 sec\n<end of output>\nTest time =   8.00 sec\n"
        log = LOG.replace("Test time = soon\n", printed)
        self.assertEqual(quick_budget.times(log), {"suite:fast": 0.1, "suite:a, slow one": 12.5})

    def test_only_quick_tests_over_the_limit_are_slow(self):
        known = {name: (1, ["unit", name]) for name in ("long", "slow", "soak", "gate", "graphics", "release-shot")}
        known.update({"over": (7, ["unit"]), "at": (8, ["unit"]), "none": (9, []), "other:over": (10, ["unit"])})
        taken = {name: 1.0 for name in known} | {"at": 0.4, "unlisted": 1.0}
        self.assertEqual(
            quick_budget.slow_tests(taken, known, EXCLUDE, 0.4, ["other:over"]), {"over": 1.0, "none": 1.0}
        )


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

    def write_log(self, taken: dict[str, float], failed: tuple[str, ...] = ()) -> None:
        folder = self.build / "Testing" / "Temporary"
        folder.mkdir(parents=True, exist_ok=True)
        lines = [f'1/9 Test: {name}\nTest time = {seconds:6.2f} sec\n"{name}" time elapsed: 00:00:00'
                 for name, seconds in taken.items()]
        (folder / "LastTest.log").write_text("\n".join(lines), encoding="utf-8")
        if failed:
            (folder / "LastTestsFailed.log").write_text("".join(f"2:{name}\n" for name in failed), encoding="utf-8")

    def run_main(self, taken: dict[str, float], alone: list[dict[str, float]],
                 failed: tuple[tuple[str, ...], ...] = ((), ())) -> tuple[int, str]:
        if taken:
            self.write_log(taken)
        known = {
            "tests": [
                {"name": name, "properties": [{"name": "LABELS", "value": labels}]}
                for name, labels in (("suite:known", ["long"]), ("suite:quick", ["unit"]), ("suite:other", ["unit"]))
            ]
        }

        def ctest(*arguments: str) -> str:
            if "--show-only=json-v1" in arguments:
                return json.dumps(known)
            self.calls.append(arguments)
            self.write_log(alone.pop(0), failed[len(self.calls) - 1])
            return ""

        output = io.StringIO()
        with mock.patch.multiple(quick_budget, ctest=ctest, LIST=self.names, KEPT=self.kept):
            with contextlib.redirect_stdout(output):
                code = quick_budget.main(["--preset", "ci", "--build", str(self.build)])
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
        self.assertIn("  0.70 s  suite:quick", output)
        self.assertNotIn("suite:other", output)
        self.assertEqual(self.calls[0][-1], ",0,,2")

    def test_a_test_that_is_fast_alone_passes(self):
        code, _ = self.run_main({"suite:known": 9.0, "suite:quick": 0.9, "suite:other": 0.9},
                                [{"suite:quick": 0.3, "suite:other": 0.5}, {"suite:other": 0.4}])
        self.assertEqual((code, self.calls[0][-1], self.calls[1][-1]), (0, ",0,,2,3", ",0,,3"))

    def test_a_test_that_fails_alone_keeps_its_first_time_and_is_named_as_failed(self):
        code, output = self.run_main({"suite:known": 9.0, "suite:quick": 0.9}, [{"suite:quick": 0.0}] * 2,
                                     (("suite:quick",), ("suite:quick",)))
        self.assertEqual(code, 1)
        self.assertIn("  0.90 s  suite:quick", output)
        self.assertIn("failed when they ran alone", output)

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

    def test_without_a_run_it_says_so(self):
        code, output = self.run_main({}, [])
        self.assertEqual(code, 2)
        self.assertIn("No test run", output)


class RealRunTests(unittest.TestCase):
    def build(self, cases: str) -> Path:
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        source = Path(temporary.name)
        (source / "CMakeLists.txt").write_text(
            f"cmake_minimum_required(VERSION 3.16)\nproject(run NONE)\nenable_testing()\n{cases}", encoding="utf-8"
        )
        build = source / "build"
        subprocess.run(["cmake", "-S", str(source), "-B", str(build)], capture_output=True, check=True)
        return build

    def test_ctest_writes_the_log_and_runs_only_the_numbers_it_is_given(self):
        build = self.build(
            "".join(f'add_test(NAME case{n} COMMAND "${{CMAKE_COMMAND}}" -E echo {n})\n' for n in range(1, 6))
        )
        subprocess.run(["ctest"], cwd=build, capture_output=True, check=True)
        self.assertEqual(set(quick_budget.read_log(build)), {f"case{n}" for n in range(1, 6)})
        subprocess.run(["ctest", "-I", ",0,,2,5"], cwd=build, capture_output=True, check=True)
        self.assertEqual(set(quick_budget.read_log(build)), {"case2", "case5"})

    def test_a_test_that_ctest_skips_did_not_run(self):
        build = self.build(
            'add_test(NAME runs COMMAND "${CMAKE_COMMAND}" -E echo 1)\n'
            'add_test(NAME by_code COMMAND "${CMAKE_COMMAND}" -E false)\n'
            'add_test(NAME by_text COMMAND "${CMAKE_COMMAND}" -E echo no)\n'
            "set_tests_properties(by_code PROPERTIES SKIP_RETURN_CODE 1)\n"
            "set_tests_properties(by_text PROPERTIES SKIP_REGULAR_EXPRESSION no)\n"
        )
        subprocess.run(["ctest"], cwd=build, capture_output=True, check=True)
        self.assertEqual(set(quick_budget.read_log(build)), {"runs"})

    def test_a_fixture_that_the_preset_leaves_out_does_not_shift_the_numbers(self):
        build = self.build(
            "add_test(NAME setup COMMAND true)\n"
            'add_test(NAME slow_once COMMAND sh -c "test -f ran || { touch ran; sleep 2; }")\n'
            "add_test(NAME last COMMAND true)\n"
            "set_tests_properties(setup PROPERTIES FIXTURES_SETUP folder LABELS slow)\n"
            "set_tests_properties(last PROPERTIES FIXTURES_REQUIRED folder)\n"
        )
        root = build.parent
        exclude = {"filter": {"exclude": {"label": "^slow$"}}}
        (root / "CMakePresets.json").write_text(json.dumps({
            "version": 6,
            "configurePresets": [{"name": "ci", "binaryDir": str(build)}],
            "testPresets": [{"name": name, "configurePreset": "ci", **exclude} for name in ("ci", "dev-quick")],
        }), encoding="utf-8")
        (root / "names.txt").write_text("", encoding="utf-8")
        subprocess.run(["ctest", "--preset", "ci"], cwd=root, capture_output=True, check=True)
        output = io.StringIO()
        with mock.patch.multiple(quick_budget, ROOT=root, LIST=root / "names.txt", KEPT=root / "names.txt"):
            with contextlib.redirect_stdout(output):
                code = quick_budget.main(["--preset", "ci", "--build", str(build), "--limit", "1"])
        self.assertEqual(code, 0, output.getvalue())
        self.assertEqual(set(quick_budget.read_log(build)), {"slow_once"})


if __name__ == "__main__":
    unittest.main()
