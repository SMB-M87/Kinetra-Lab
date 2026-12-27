import json
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
AREAS = ("labs", "launcher", "tools")
PRESETS = json.loads((ROOT / "CMakePresets.json").read_text(encoding="utf-8"))["testPresets"]

PROJECT = f"""\
cmake_minimum_required(VERSION 3.16)
project(long_tests CXX)
set(CMAKE_CXX_STANDARD 20)
enable_testing()
include("{ROOT.as_posix()}/external/Kinetra/cmake/KinetraTesting.cmake")
include("{ROOT.as_posix()}/cmake/LongTests.cmake")
add_library(kinetra_doctest_main STATIC main.cpp)
target_include_directories(kinetra_doctest_main PUBLIC "{ROOT.as_posix()}/external/Kinetra/third_party/doctest")
kinetra_add_doctest(by_case PREFIX by_case SOURCES cases.cpp LIBRARIES kinetra_doctest_main LABELS slow)
kinetra_lab_label_long(by_case by_case --test-suite=long)
kinetra_add_doctest(by_file PREFIX by_file SOURCES first.cpp second.cpp third.cpp LIBRARIES kinetra_doctest_main)
kinetra_lab_label_long(by_file by_file --source-file=*/first.cpp,*/third.cpp)
kinetra_lab_start_first("by_file:of the third file")
kinetra_lab_start_first("by_case:one, two: and [0, 1]")
"""

MAIN = "#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN\n#include <doctest/doctest.h>\n"
INCLUDE = "#include <doctest/doctest.h>\n"
LONG = ' * doctest::test_suite("long")'


def case(name: str, decorator: str = "") -> str:
    return f'TEST_CASE("{name}"{decorator}) {{}}\n'


def listed(build: Path) -> list[dict]:
    listing = subprocess.run(
        ["ctest", "--show-only=json-v1"], cwd=build, capture_output=True, text=True, check=True
    )
    return json.loads(listing.stdout)["tests"]


def labels_of(build: Path) -> dict[str, set[str]]:
    labels = {}
    for test in listed(build):
        values = [p["value"] for p in test.get("properties", []) if p["name"] == "LABELS"]
        labels[test["name"]] = {label for value in values for label in value}
    return labels


class LabelLongTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temporary = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temporary.cleanup)
        cls.source = Path(temporary.name)
        cls.build = cls.source / "build"
        (cls.source / "CMakeLists.txt").write_text(PROJECT, encoding="utf-8")
        (cls.source / "main.cpp").write_text(MAIN, encoding="utf-8")
        for name in ("first", "second", "third"):
            (cls.source / f"{name}.cpp").write_text(INCLUDE + case(f"of the {name} file"), encoding="utf-8")
        cls.write_cases(case("long", LONG))
        result = subprocess.run(
            ["cmake", "-S", str(cls.source), "-B", str(cls.build)], capture_output=True, text=True, check=False
        )
        if result.returncode != 0:
            raise AssertionError(result.stdout + result.stderr)

    @classmethod
    def write_cases(cls, cases: str) -> None:
        (cls.source / "cases.cpp").write_text(INCLUDE + cases, encoding="utf-8")

    def run_build(self) -> subprocess.CompletedProcess:
        return subprocess.run(["cmake", "--build", str(self.build)], capture_output=True, text=True, check=False)

    def built_labels(self) -> dict[str, set[str]]:
        result = self.run_build()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return labels_of(self.build)

    def test_only_the_selected_cases_become_long_and_every_case_keeps_its_labels(self):
        self.write_cases(
            case("a short one")
            + case("one, two and [0, 1]", LONG)
            + case(r"a \"quoted\" back\\slash", LONG)
            + case("long in its name only")
        )
        labels = self.built_labels()
        self.assertEqual(
            {name: value for name, value in labels.items() if name.startswith("by_case:")},
            {
                "by_case:a short one": {"unit", "slow"},
                "by_case:one, two and [0, 1]": {"unit", "slow", "long"},
                r'by_case:a "quoted" back\slash': {"unit", "slow", "long"},
                "by_case:long in its name only": {"unit", "slow"},
            },
        )

    def test_a_source_filter_takes_every_file_it_names_and_no_other(self):
        self.write_cases(case("long", LONG))
        labels = self.built_labels()
        self.assertEqual(
            {name: value for name, value in labels.items() if name.startswith("by_file:")},
            {
                "by_file:of the first file": {"unit", "long"},
                "by_file:of the second file": {"unit"},
                "by_file:of the third file": {"unit", "long"},
            },
        )

    def test_only_the_cases_named_to_start_first_have_a_cost_and_they_do_start_first(self):
        self.write_cases(case("one") + case("long", LONG) + case("one, two: and [0, 1]", LONG) + case("two"))
        labels = self.built_labels()
        self.assertEqual(labels["by_case:one, two: and [0, 1]"], {"unit", "slow", "long"})
        first = {"by_case:one, two: and [0, 1]", "by_file:of the third file"}
        costly = {test["name"] for test in listed(self.build)
                  if any(p["name"] == "COST" for p in test.get("properties", []))}
        self.assertEqual(costly, first)
        run = subprocess.run(["ctest", "-j", "2"], cwd=self.build, capture_output=True, text=True, check=True)
        started = re.findall(r"^ +Start +\d+: (.+)$", run.stdout, re.M)
        self.assertEqual(len(started), len(labels))
        self.assertEqual(set(started[:2]), first)

    def test_they_start_before_a_case_that_an_earlier_run_saw_take_as_long_as_any_limit_allows(self):
        self.write_cases(case("one") + case("slowest", LONG) + case("one, two: and [0, 1]", LONG))
        self.built_labels()
        limits = [int(limit) for area in AREAS for file in (ROOT / area).rglob("CMakeLists.txt")
                  for limit in re.findall(r"\bTIMEOUT\s+(\d+)", file.read_text(encoding="utf-8"))]
        history = self.build / "Testing" / "Temporary" / "CTestCostData.txt"
        history.parent.mkdir(parents=True, exist_ok=True)
        history.write_text(f"by_case:slowest 1 {max(limits)}\n---\n", encoding="utf-8")
        run = subprocess.run(["ctest", "-j", "2"], cwd=self.build, capture_output=True, text=True, check=True)
        started = re.findall(r"^ +Start +\d+: (.+)$", run.stdout, re.M)
        self.assertEqual(set(started[:2]), {"by_case:one, two: and [0, 1]", "by_file:of the third file"})
        self.assertEqual(started[2], "by_case:slowest")

    def test_the_labels_follow_a_case_that_changes(self):
        self.write_cases(case("first", LONG) + case("second"))
        self.assertIn("long", self.built_labels()["by_case:first"])
        self.write_cases(case("first") + case("second", LONG))
        labels = self.built_labels()
        self.assertNotIn("long", labels["by_case:first"])
        self.assertIn("long", labels["by_case:second"])

    def test_a_filter_that_selects_nothing_fails_every_build_until_it_does(self):
        self.write_cases(case("short"))
        self.assertNotEqual(self.run_build().returncode, 0)
        self.assertNotEqual(self.run_build().returncode, 0)
        self.write_cases(case("short") + case("long", LONG))
        self.assertIn("long", self.built_labels()["by_case:long"])


def cases_that_start_first() -> list[tuple[Path, str]]:
    call = re.compile(r'^\s*kinetra_lab_start_first\(\s*"[^":]+:([^"]+)"\)', re.M)
    return [(file.parent, name) for area in AREAS for file in sorted((ROOT / area).rglob("CMakeLists.txt"))
            for name in call.findall(file.read_text(encoding="utf-8"))]


class CasesThatStartFirstTests(unittest.TestCase):
    def test_each_name_is_that_of_a_case_beside_it(self):
        named = cases_that_start_first()
        self.assertTrue(named)
        for folder, name in named:
            with self.subTest(name=name):
                sources = [path.read_text(encoding="utf-8") for path in (folder / "tests").rglob("*.cpp")]
                self.assertEqual(sum(source.count(f'TEST_CASE("{name}"') for source in sources), 1)


class CallsThatStartATestFirstTests(unittest.TestCase):
    def test_each_call_names_a_case_that_a_suite_above_it_registers(self):
        checked = 0
        for area in AREAS:
            for file in sorted((ROOT / area).rglob("CMakeLists.txt")):
                text = file.read_text(encoding="utf-8")
                for call in re.finditer(r"\bkinetra_lab_start_first\(\s*(\S[^\n]*)", text):
                    with self.subTest(file=str(file.relative_to(ROOT)), call=call[1]):
                        named = re.match(r'"([^":]+):([^"]+)"\s*\)', call[1])
                        self.assertIsNotNone(named, "not a literal <prefix>:<case>")
                        suites = re.findall(r"\bkinetra_add_doctest\(([^)]*)\)", text[:call.start()])
                        sources = [file.parent / word for suite in suites
                                   if re.search(rf"\bPREFIX\s+{re.escape(named[1])}\s", suite)
                                   for word in suite.split() if word.endswith(".cpp")]
                        self.assertTrue(sources, f"no suite above the call has the prefix {named[1]}")
                        cases = sum(source.read_text(encoding="utf-8").count(f'TEST_CASE("{named[2]}"')
                                    for source in sources)
                        self.assertEqual(cases, 1)
                        checked += 1
        self.assertGreater(checked, 0)


def label_filters(name: str) -> dict[str, str]:
    preset = next(p for p in PRESETS if p["name"] == name)
    parents = preset.get("inherits", [])
    filters: dict[str, str] = {}
    for parent in reversed([parents] if isinstance(parents, str) else parents):
        filters.update(label_filters(parent))
    for kind in ("include", "exclude"):
        label = preset.get("filter", {}).get(kind, {}).get("label")
        if label is not None:
            filters[kind] = label
    return filters


def runs(name: str, *labels: str) -> bool:
    filters = label_filters(name)
    included = "include" not in filters or any(re.search(filters["include"], label) for label in labels)
    return included and not any("exclude" in filters and re.search(filters["exclude"], label) for label in labels)


class PresetTests(unittest.TestCase):
    def test_dev_quick_is_dev_fast_without_the_long_tests_and_the_gates(self):
        for label in ("unit", "graphics", "soak", "slow", "release-shot", "fuzz", "along", "longer"):
            with self.subTest(label=label):
                self.assertEqual(runs("dev-quick", "unit", label), runs("dev-fast", "unit", label))
        for label in ("long", "gate"):
            with self.subTest(label=label):
                self.assertTrue(runs("dev-fast", "unit", label))
                self.assertFalse(runs("dev-quick", "unit", label))

    def test_no_other_preset_loses_a_long_test(self):
        for preset in PRESETS:
            if preset["name"] != "dev-quick":
                with self.subTest(preset=preset["name"]):
                    self.assertEqual(runs(preset["name"], "unit", "long"), runs(preset["name"], "unit"))


def commands(name: str) -> list[tuple[Path, list[str]]]:
    found = []
    for area in AREAS:
        for path in (ROOT / area).rglob("CMakeLists.txt"):
            for arguments in re.findall(rf"\b{name}\(([^)]*)\)", path.read_text(encoding="utf-8")):
                found.append((path.parent, arguments.split()))
    return found


def suite_sources() -> dict[str, list[Path]]:
    suites = {}
    for directory, arguments in commands("kinetra_add_doctest"):
        sources = [argument for argument in arguments if argument.endswith(".cpp")]
        suites[arguments[0]] = [directory / source for source in sources]
    return suites


class WiringTests(unittest.TestCase):
    def test_every_case_marked_long_is_in_a_suite_that_labels_them(self):
        labelled = {a[0] for _, a in commands("kinetra_lab_label_long") if "--test-suite=long" in a}
        marked = {
            path
            for area in AREAS
            for path in (ROOT / area).rglob("*.cpp")
            if 'test_suite("long")' in path.read_text(encoding="utf-8")
        }
        self.assertTrue(marked)
        covered = {source for suite, sources in suite_sources().items() if suite in labelled for source in sources}
        self.assertEqual(sorted(marked - covered), [])

    def test_every_file_a_source_filter_names_is_in_its_suite(self):
        suites = suite_sources()
        checked = 0
        for _, arguments in commands("kinetra_lab_label_long"):
            for argument in arguments:
                if not argument.startswith("--source-file="):
                    continue
                names = {source.name for source in suites[arguments[0]]}
                for pattern in argument.removeprefix("--source-file=").split(","):
                    with self.subTest(suite=arguments[0], pattern=pattern):
                        self.assertIn(pattern.removeprefix("*/"), names)
                    checked += 1
        self.assertGreater(checked, 0)


if __name__ == "__main__":
    unittest.main()
