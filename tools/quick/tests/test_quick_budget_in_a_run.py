import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

QUICK = Path(__file__).resolve().parents[1]

PROJECT = """\
cmake_minimum_required(VERSION 3.20)
project(run NONE)
enable_testing()
add_subdirectory(lab)
add_subdirectory(tools/quick)
"""
FAST = 'COMMAND "${CMAKE_COMMAND}" -E true'
SLOW = 'COMMAND "${CMAKE_COMMAND}" -E sleep 2'
SLOW_ONCE = """COMMAND sh -c "test -f ran || { touch ran; sleep 2; }" """
AWKWARD = 'suite:one, two; and [0, 1) # "not" a heading'


def case(name: str, command: str, properties: str = "LABELS unit") -> str:
    return f"add_test(NAME [==[{name}]==] {command})\nset_tests_properties([==[{name}]==] PROPERTIES {properties})\n"


def preset(name: str, *left_out: str) -> dict:
    return {
        "name": name,
        "configurePreset": "ci",
        "filter": {"exclude": {"label": f"^({'|'.join(left_out)})$"}},
        "execution": {"jobs": 4},
        "output": {"outputJUnitFile": "${sourceDir}/build-ci/ctest.xml"},
    }


PRESETS = {
    "version": 6,
    "configurePresets": [{"name": "ci", "binaryDir": "${sourceDir}/build-ci"}],
    "testPresets": [preset("ci", "soak", "slow"), preset("dev-quick", "soak", "slow", "long")],
}


class BudgetInARunTests(unittest.TestCase):
    def check(self, cases: str, listed: str = "", kept: str = "") -> tuple[int, str]:
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        source = Path(temporary.name).resolve()
        quick = source / "tools" / "quick"
        quick.mkdir(parents=True)
        (source / "lab").mkdir()
        for name in ("CMakeLists.txt", "quick_budget.py"):
            shutil.copy(QUICK / name, quick / name)
        (quick / "over_budget.txt").write_text(listed, encoding="utf-8")
        (quick / "kept_quick.txt").write_text(kept, encoding="utf-8")
        (source / "CMakeLists.txt").write_text(PROJECT, encoding="utf-8")
        (source / "CMakePresets.json").write_text(json.dumps(PRESETS), encoding="utf-8")
        (source / "lab" / "CMakeLists.txt").write_text(cases, encoding="utf-8")
        for command in (["cmake", "--preset", "ci"], ["ctest", "--preset", "ci", "-E", "^kinetra_quick_budget$"]):
            result = subprocess.run(command, cwd=source, capture_output=True, text=True, check=False)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        result = subprocess.run(
            [sys.executable, "-B", str(quick / "quick_budget.py"), "--preset", "ci", "--results", "build-ci/ctest.xml",
             "--limit", "1"],
            cwd=source, capture_output=True, text=True, check=False,
        )
        self.assertEqual(result.stderr, "")
        return result.returncode, result.stdout

    def test_a_test_that_is_fast_alone_passes(self):
        code, output = self.check(case("suite:fast", FAST) + case("suite:slow once", SLOW_ONCE))
        self.assertEqual(code, 0, output)

    def test_a_test_that_is_fast_alone_passes_behind_tests_that_the_preset_leaves_out(self):
        code, output = self.check(
            case("suite:soak", FAST, "LABELS soak")
            + case("suite:by hand", FAST, "LABELS slow")
            + case("suite:fast", FAST)
            + case("suite:slow once", SLOW_ONCE)
            + case("suite:last", FAST)
        )
        self.assertEqual(code, 0, output)

    def test_a_test_that_is_slow_each_time_fails_by_name(self):
        code, output = self.check(case("suite:fast", FAST) + case("suite:always slow", SLOW))
        self.assertEqual(code, 1, output)
        self.assertIn("suite:always slow", output)
        self.assertNotIn("suite:fast", output)

    def test_a_listed_and_a_kept_test_may_be_slow_whatever_is_in_the_name(self):
        code, output = self.check(
            case(AWKWARD, SLOW) + case("suite:kept", SLOW) + case("suite:fast", FAST),
            listed=f"# lab\n{AWKWARD}",
            kept="# lab\nsuite:kept",
        )
        self.assertEqual(code, 0, output)

    def test_a_listed_test_that_the_run_leaves_out_fails_by_name(self):
        code, output = self.check(
            case("suite:fast", FAST) + case("suite:soak", FAST, "LABELS soak"), listed="# lab\nsuite:soak\n"
        )
        self.assertEqual(code, 1, output)
        self.assertIn("suite:soak", output)

    def test_a_listed_or_kept_test_that_is_disabled_did_not_run_and_fails_by_name(self):
        cases = case("suite:fast", FAST) + case("suite:off", FAST, "LABELS unit DISABLED TRUE")
        for lists in ({"listed": "# lab\nsuite:off\n"}, {"kept": "# lab\nsuite:off\n"}):
            with self.subTest(lists):
                code, output = self.check(cases, **lists)
                self.assertEqual(code, 1, output)
                self.assertIn("suite:off", output)


if __name__ == "__main__":
    unittest.main()
