import json
import shlex
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
PRESETS = {
    preset["name"]: preset
    for preset in json.loads((ROOT / "CMakePresets.json").read_text(encoding="utf-8"))["configurePresets"]
}
CCACHE = {"CMAKE_C_COMPILER_LAUNCHER", "CMAKE_CXX_COMPILER_LAUNCHER"}
PROBES = {
    "a field without a default": (
        "struct Report { int near; int far{}; };\nReport report() { return Report{.far = 1}; }\n",
        "missing-(designated-)?field-initializers",
    ),
    "a shadowed name": (
        "int twice(int value) { { int value = 2; return value; } }\n",
        "shadow",
    ),
    "a narrowing conversion": (
        "int whole(double value) { return value; }\n",
        "conversion",
    ),
}
CLEAN = "struct Report { int near{}; int far{}; };\nReport report() { return Report{.far = 1}; }\n"


def cache_of(name: str) -> dict[str, str]:
    preset = PRESETS[name]
    parents = preset.get("inherits", [])
    cache = {}
    for parent in reversed([parents] if isinstance(parents, str) else parents):
        cache.update(cache_of(parent))
    return cache | preset.get("cacheVariables", {})


class WarningPresetTests(unittest.TestCase):
    def test_graphics_builds_with_the_settings_of_ci(self):
        self.assertEqual(PRESETS["graphics"]["cacheVariables"], PRESETS["ci"]["cacheVariables"])

    def test_graphics_with_what_it_inherits_differs_from_ci_only_in_ccache(self):
        graphics = {name: value for name, value in cache_of("graphics").items() if name not in CCACHE}
        self.assertEqual(graphics, cache_of("ci"))


class GraphicsCompileTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temporary = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temporary.cleanup)
        cls.build = Path(temporary.name)
        result = subprocess.run(
            ["cmake", "--preset", "graphics", "-B", str(cls.build),
             *(f"-D{launcher}=" for launcher in sorted(CCACHE))],
            cwd=ROOT, capture_output=True, text=True, check=False,
        )
        if result.returncode != 0:
            if "SDL2Config.cmake" in result.stderr:
                raise unittest.SkipTest("the graphics preset needs SDL2")
            raise AssertionError(result.stderr)
        cls.commands = json.loads((cls.build / "compile_commands.json").read_text(encoding="utf-8"))

    def compile_as(self, source: str, code: str) -> subprocess.CompletedProcess:
        entry = next(entry for entry in self.commands if Path(entry["file"]).resolve() == ROOT / source)
        words = shlex.split(entry["command"])
        probe = self.build / "probe.cpp"
        probe.write_text(code, encoding="utf-8")
        words[words.index("-c") + 1] = str(probe)
        words[words.index("-o") + 1] = str(self.build / "probe.o")
        return subprocess.run(words, cwd=entry["directory"], capture_output=True, text=True, check=False)

    def test_every_graphics_test_file_rejects_what_ci_rejects(self):
        sources = sorted(path.relative_to(ROOT).as_posix() for path in ROOT.glob("labs/*/tests/presentation_tests.cpp"))
        self.assertTrue(sources)
        for source in sources:
            clean = self.compile_as(source, CLEAN)
            self.assertEqual(clean.returncode, 0, f"{source}: {clean.stderr}")
            for name, (code, warning) in PROBES.items():
                with self.subTest(source=source, probe=name):
                    result = self.compile_as(source, code)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertRegex(result.stderr, warning)

    def test_the_engine_rejects_a_warning_too(self):
        runtime = ROOT / "external/Kinetra/src/runtime"
        source = next(
            Path(entry["file"]).resolve().relative_to(ROOT).as_posix()
            for entry in self.commands
            if runtime in Path(entry["file"]).resolve().parents
        )
        self.assertEqual(self.compile_as(source, CLEAN).returncode, 0)
        code, warning = PROBES["a field without a default"]
        result = self.compile_as(source, code)
        self.assertNotEqual(result.returncode, 0)
        self.assertRegex(result.stderr, warning)


if __name__ == "__main__":
    unittest.main()
