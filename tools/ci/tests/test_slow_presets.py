import json
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
PRESETS = json.loads((ROOT / "CMakePresets.json").read_text(encoding="utf-8"))["testPresets"]
CI = (ROOT / ".github" / "workflows" / "ci.yml").read_text(encoding="utf-8")

CASES = """\
add_test(quick "${CMAKE_COMMAND}" -E echo "figure of quick")
set_tests_properties(quick PROPERTIES LABELS unit)
add_test(soak "${CMAKE_COMMAND}" -E echo "figure of soak")
set_tests_properties(soak PROPERTIES LABELS soak)
add_test(slow "${CMAKE_COMMAND}" -E echo "figure of slow")
set_tests_properties(slow PROPERTIES LABELS slow)
"""
FAILING = """\
add_test(failing "${CMAKE_COMMAND}" -E cat "no such file")
set_tests_properties(failing PROPERTIES LABELS soak)
"""


def ci_presets() -> list[str]:
    return sorted(set(re.findall(r"(?m)^ +(?:run: )?ctest --preset ([\w-]*slow)\b", CI)))


def run(name: str, cases: str) -> tuple[int, str]:
    with tempfile.TemporaryDirectory() as folder:
        source = Path(folder).resolve()
        build = source / "build"
        build.mkdir()
        (source / "CMakePresets.json").write_text(json.dumps({
            "version": 6,
            "configurePresets": [
                {"name": preset, "generator": "Ninja", "binaryDir": "${sourceDir}/build"}
                for preset in sorted({p["configurePreset"] for p in PRESETS if "configurePreset" in p})
            ],
            "testPresets": PRESETS,
        }), encoding="utf-8")
        cmake = Path(shutil.which("cmake") or "cmake").as_posix()
        (build / "CTestTestfile.cmake").write_text(cases.replace("${CMAKE_COMMAND}", cmake), encoding="utf-8")
        result = subprocess.run(["ctest", "--preset", name], cwd=source, capture_output=True, text=True, check=False)
        return result.returncode, result.stdout + result.stderr


@unittest.skipIf(shutil.which("ctest") is None, "ctest is not installed")
class SlowPresetTests(unittest.TestCase):
    def test_ci_runs_the_slow_tests_on_linux_and_on_windows(self):
        self.assertEqual(ci_presets(), ["ci-slow", "windows-native-slow"])

    def test_a_passing_soak_or_slow_test_leaves_its_figures_in_cis_log(self):
        for name in ci_presets():
            with self.subTest(preset=name):
                code, output = run(name, CASES)
                self.assertEqual(code, 0, output)
                self.assertRegex(output, r"(?m)^\d+: figure of soak$")
                self.assertRegex(output, r"(?m)^\d+: figure of slow$")
                self.assertNotIn("figure of quick", output)

    def test_a_failing_slow_test_fails_the_run_and_shows_why(self):
        for name in ci_presets():
            with self.subTest(preset=name):
                code, output = run(name, CASES + FAILING)
                self.assertNotEqual(code, 0, output)
                self.assertIn("no such file", output)

    def test_a_passing_quick_test_prints_nothing(self):
        for name in ("ci", "windows-native", "dev", "dev-fast", "dev-quick"):
            with self.subTest(preset=name):
                code, output = run(name, CASES)
                self.assertEqual(code, 0, output)
                self.assertRegex(output, r"quick \.+ +Passed")
                self.assertNotIn("figure of quick", output)


if __name__ == "__main__":
    unittest.main()
