from __future__ import annotations

import json
import re
import shlex
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
ENGINE = ROOT / "external/Kinetra"
PROBE = "int main(int count, char**) { return count > 1 ? 1 : 0; }\n"


def compile_commands(folder: Path, *options: str) -> tuple[list[list[str]], list[list[str]]]:
    done = subprocess.run(["cmake", "--preset", "coverage", "-B", str(folder), "-DCMAKE_C_COMPILER_LAUNCHER=",
                           "-DCMAKE_CXX_COMPILER_LAUNCHER=", *options], cwd=ROOT, capture_output=True, text=True)
    if done.returncode != 0:
        raise AssertionError(done.stdout + done.stderr)
    engine, lab = [], []
    for entry in json.loads((folder / "compile_commands.json").read_text(encoding="utf-8")):
        file = Path(entry["file"])
        if file.is_relative_to(ENGINE):
            engine.append(shlex.split(entry["command"]))
        elif file.is_relative_to(ROOT) and not file.is_relative_to(folder):
            lab.append(shlex.split(entry["command"]))
    return engine, lab


def optimization(words: list[str]) -> str:
    return next((word for word in reversed(words) if re.fullmatch(r"-O.*", word)), "-O0")


def compiled_by_default(folder: Path) -> set[str]:
    done = subprocess.run(["ninja", "-C", str(folder), "-t", "inputs", "all"], capture_output=True, text=True)
    if done.returncode != 0:
        raise AssertionError(done.stdout + done.stderr)
    return {Path(line).relative_to(ROOT).as_posix() for line in done.stdout.splitlines()
            if line.endswith(".cpp") and Path(line).is_relative_to(ROOT)}


def programs(folder: Path) -> set[str]:
    done = subprocess.run(["ninja", "-C", str(folder), "-t", "targets", "all"], capture_output=True, text=True)
    if done.returncode != 0:
        raise AssertionError(done.stdout + done.stderr)
    outputs = re.findall(r"^(\S+): \w+_EXECUTABLE_LINKER_", done.stdout, re.MULTILINE)
    return {output for output in outputs if not output.endswith(".cmake")}


def programs_built_by_default(folder: Path) -> set[str]:
    done = subprocess.run(["ninja", "-C", str(folder), "-t", "commands", "all"], capture_output=True, text=True)
    if done.returncode != 0:
        raise AssertionError(done.stdout + done.stderr)
    return programs(folder) & set(re.findall(r" -o (\S+)", done.stdout))


def tests_selected_by_the_preset(folder: Path) -> list[str]:
    presets = json.loads((ROOT / "CMakePresets.json").read_text(encoding="utf-8"))["testPresets"]
    exclude = next(preset for preset in presets if preset["name"] == "coverage")["filter"]["exclude"]
    done = subprocess.run(["ctest", "--test-dir", str(folder), "--show-only=json-v1"], capture_output=True, text=True)
    if done.returncode != 0:
        raise AssertionError(done.stdout + done.stderr)
    selected = []
    for test in json.loads(done.stdout)["tests"]:
        labels = next((entry["value"] for entry in test.get("properties", []) if entry["name"] == "LABELS"), [])
        if not re.search(exclude["name"], test["name"]) and not any(re.search(exclude["label"], x) for x in labels):
            selected.append(test["name"])
    return selected


def programs_run_by(folder: Path, tests: list[str]) -> dict[str, set[str]]:
    commands = {}
    for file in folder.rglob("CTestTestfile.cmake"):
        for line in file.read_text(encoding="utf-8").splitlines():
            if found := re.match(r"add_test\((?:\[(=*)\[(.+?)\]\1\]|\"([^\"]+)\"|(\S+)) (.*)\)$", line):
                commands[found[2] or found[3] or found[4]] = found[5]
    known, used = programs(folder), {}
    for test in tests:
        if suite := re.match(r"(.+)_NOT_BUILT", test):
            used[test] = {suite[1]}
        else:
            words = set(re.findall(re.escape(folder.as_posix()) + r"/([^\s\";]+)", commands[test]))
            used[test] = words & known
    return used


def counts_lines(words: list[str]) -> bool:
    with tempfile.TemporaryDirectory() as folder:
        source = Path(folder) / "probe.cpp"
        source.write_text(PROBE, encoding="utf-8")
        flags = [word for word in words[1:words.index("-o")] if not re.match(r"-I|-D", word)]
        while "-isystem" in flags:
            at = flags.index("-isystem")
            del flags[at:at + 2]
        subprocess.run([words[0], *flags, "-c", str(source), "-o", "probe.o"], cwd=folder, check=True)
        return bool(list(Path(folder).glob("*.gcno")))


class CoveragePreset(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        temporary = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temporary.cleanup)
        cls.engine, cls.lab = compile_commands(Path(temporary.name) / "on")
        cls.engine_off, cls.lab_off = compile_commands(Path(temporary.name) / "off", "-DKINETRA_LAB_COVERAGE=OFF")
        cls.on, cls.off = (Path(temporary.name) / name for name in ("on", "off"))
        cls.built, cls.built_off = (compiled_by_default(Path(temporary.name) / name) for name in ("on", "off"))

    def expect(self, commands: list[list[str]], counted: bool, level: str) -> None:
        self.assertTrue(commands)
        self.assertEqual({optimization(words) for words in commands}, {level})
        kinds = {tuple(w for w in words if re.match(r"-O|--coverage|-fprofile|-ftest", w)): words for words in commands}
        for flags, words in kinds.items():
            with self.subTest(flags=flags):
                self.assertEqual(counts_lines(words), counted)

    def test_labs_own_code_is_counted_and_not_optimized(self) -> None:
        self.expect(self.lab, True, "-O0")

    def test_the_engine_is_optimized_and_not_counted(self) -> None:
        self.expect(self.engine, False, "-O2")

    def test_the_engine_keeps_its_assertions(self) -> None:
        for words in self.engine:
            self.assertFalse([word for word in words if word.startswith("-DNDEBUG")], words[-1])

    def test_without_the_option_nothing_is_counted_or_optimized(self) -> None:
        self.expect(self.engine_off, False, "-O0")
        self.expect(self.lab_off, False, "-O0")

    def test_the_build_leaves_out_evos_tests_but_the_one_that_compiles_counted_lines(self) -> None:
        left_out = self.built_off - self.built
        self.assertIn("labs/evo/tests/world_tests.cpp", left_out)
        self.assertEqual({file for file in left_out if not file.startswith("labs/evo/tests/")}, set())
        self.assertEqual({file for file in self.built if file.startswith("labs/evo/tests/")},
                         {"labs/evo/tests/bench_adapter.cpp", "labs/evo/tests/control_tests.cpp"})
        self.assertEqual(self.built - self.built_off, set())

    def test_the_build_makes_every_program_that_a_test_of_the_preset_runs(self) -> None:
        used = programs_run_by(self.on, tests_selected_by_the_preset(self.on))
        self.assertLessEqual({"kinetra_lab_tests", "kinetra_bench", "kinetra_demo"}, set().union(*used.values()))
        built = programs_built_by_default(self.on)
        self.assertEqual({test: missing for test, names in used.items() if (missing := names - built)}, {})

    def test_without_the_option_the_build_makes_every_program(self) -> None:
        every = programs(self.off)
        self.assertLessEqual({"kinetra_evo_tests", "kinetra_evo_world_check"}, every)
        self.assertEqual(every - programs_built_by_default(self.off), set())


if __name__ == "__main__":
    unittest.main()
