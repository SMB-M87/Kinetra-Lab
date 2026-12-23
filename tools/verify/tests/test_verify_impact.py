from __future__ import annotations

import contextlib
import io
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[3]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "tools" / "verify"))

import verify_impact as vi  # noqa: E402

PATTERNS = vi.read_patterns((ROOT / vi.NEEDS_BUILD).read_text(encoding="utf-8"))
LAB_ROWS = vi.parse_table((ROOT / vi.LAB_TABLE).read_text(encoding="utf-8"), str(vi.LAB_TABLE))

HEAD = "| Area | Paths | Level | Preset | Targets | CTest regex | Note |\n| --- | --- | --- | --- | --- | --- | --- |\n"


def table(*rows: str) -> str:
    return "# Title\n\n" + HEAD + "".join(row + "\n" for row in rows) + "\nAfter.\n"


def plan_for(paths, rows=LAB_ROWS, pointer=None, kinetra_rows=None) -> vi.Plan:
    return vi.classify(list(paths), rows, PATTERNS, pointer, kinetra_rows)


def preset_runs(name: str, labels: set[str]) -> bool:
    presets = {p["name"]: p for p in json.loads((ROOT / "CMakePresets.json").read_text(encoding="utf-8"))["testPresets"]}

    def label_filter(preset: str, kind: str) -> str | None:
        own = presets[preset].get("filter", {}).get(kind, {}).get("label")
        if own is not None:
            return own
        parents = presets[preset].get("inherits", [])
        for parent in [parents] if isinstance(parents, str) else parents:
            inherited = label_filter(parent, kind)
            if inherited is not None:
                return inherited
        return None

    include, exclude = label_filter(name, "include"), label_filter(name, "exclude")
    return (include is None or any(re.search(include, label) for label in labels)) and not (
        exclude is not None and any(re.search(exclude, label) for label in labels)
    )


class GlobTests(unittest.TestCase):
    def test_single_star_stays_in_one_directory(self):
        self.assertTrue(vi.glob_match("labs/*.txt", "labs/a.txt"))
        self.assertFalse(vi.glob_match("labs/*.txt", "labs/x/a.txt"))

    def test_double_star_spans_directories(self):
        self.assertTrue(vi.glob_match("labs/**", "labs/i4sim/src/a.cpp"))
        self.assertTrue(vi.glob_match("**/CMakeLists.txt", "CMakeLists.txt"))
        self.assertTrue(vi.glob_match("**/CMakeLists.txt", "labs/demo/CMakeLists.txt"))
        self.assertTrue(vi.glob_match("labs/i4sim/**/presentation/**", "labs/i4sim/src/presentation/view.cpp"))
        self.assertFalse(vi.glob_match("labs/i4sim/**/presentation/**", "labs/i4sim/src/presentational.cpp"))

    def test_plain_glob_matches_the_whole_path(self):
        self.assertTrue(vi.glob_match("README.md", "README.md"))
        self.assertFalse(vi.glob_match("README.md", "labs/demo/README.md"))
        self.assertFalse(vi.glob_match("external/Kinetra", "external/Kinetra/README.md"))


class ParseTests(unittest.TestCase):
    def test_parse_reads_globs_exclusions_targets_and_escaped_pipes(self):
        rows = vi.parse_table(
            table("| a | `x/**` `!x/y/**` | Targeted | dev | `t1 t2` | `^(a\\|b)` | note |")
        )
        self.assertEqual(len(rows), 1)
        row = rows[0]
        self.assertEqual(row.include, ("x/**",))
        self.assertEqual(row.exclude, ("x/y/**",))
        self.assertEqual(row.targets, ("t1", "t2"))
        self.assertEqual(row.regex, "^(a|b)")
        self.assertTrue(row.applies("x/z.cpp"))
        self.assertFalse(row.applies("x/y/z.cpp"))

    def test_parse_allows_empty_targets_and_regex(self):
        row = vi.parse_table(table("| b | `CMakeLists.txt` | Full | dev | | | |"))[0]
        self.assertEqual(row.targets, ())
        self.assertEqual(row.regex, "")

    def test_parse_rejects_malformed_rows(self):
        bad = [
            "| a | `x` | Sometimes | dev | | | |",
            "| a | `x` | Full | windows | | | |",
            "| a | x | Full | dev | | | |",
            "| a | `x` | Full | dev | | |",
            "| a | `x` | Full | dev | | `(` | |",
            "| a | `x` | Full | dev | | `a` `b` | |",
        ]
        for line in bad:
            with self.subTest(line=line), self.assertRaises(vi.TableError):
                vi.parse_table(table(line))

    def test_parse_needs_the_header(self):
        with self.assertRaises(vi.TableError):
            vi.parse_table("| Area | Paths |\n| --- | --- |\n| a | `x` |\n")

    def test_lab_table_parses_with_rows_for_every_area(self):
        areas = {row.area for row in LAB_ROWS}
        for area in ("i4sim", "demo", "dotio", "shared", "launcher", "capture", "bench", "verify", "math", "build", "kinetra"):
            self.assertIn(area, areas)


class PatternTests(unittest.TestCase):
    def test_build_free_patterns_come_from_needs_build(self):
        self.assertEqual(set(PATTERNS), set(vi.PATTERN_NAMES))
        for path in ("docs/roadmap.md", "AGENTS.md", ".agents/skills/x/SKILL.md", "docs/design/a.png",
                     ".github/ISSUE_TEMPLATE/bug.yml", ".github/pull_request_template.md"):
            with self.subTest(path=path):
                self.assertEqual(plan_for([path]).level, "Docs")
        for path in ("README.md", "docs/media/clip.gif", "labs/i4sim/blueprints/README.md",
                     ".github/workflows/ci.yml", ".github/dependabot.yml"):
            with self.subTest(path=path):
                self.assertNotEqual(plan_for([path]).level, "Docs")

    def test_missing_pattern_line_is_an_error(self):
        with self.assertRaises(vi.TableError):
            vi.read_patterns("docs='(x)'\nread_anyway='(y)'\n")


class ClassifyTests(unittest.TestCase):
    def test_unmapped_path_is_full(self):
        plan = plan_for([".clang-format"])
        self.assertEqual(plan.level, "Full")
        self.assertIn("no row", plan.entries[0].reason)

    def test_i4sim_logic_is_targeted_in_dev(self):
        plan = plan_for(["labs/i4sim/src/simulation/production.cpp", "labs/i4sim/tests/README.md"])
        self.assertEqual(plan.level, "Targeted")
        rows = plan.lab_rows()
        self.assertEqual([r.preset for r in rows], ["dev"])
        self.assertIn("kinetra_i4sim_golden_tests", rows[0].targets)
        self.assertEqual(rows[0].regex, "^kinetra_(i4sim|bench)")

    def test_presentation_is_full_in_graphics_and_runs_the_explain_tests(self):
        plan = plan_for(["labs/demo/src/presentation/session.cpp"])
        self.assertEqual(plan.level, "Full")
        self.assertEqual(
            [(r.area, r.preset) for r in plan.lab_rows()],
            [("demo", "graphics"), ("demo", "dev"), ("launcher", "graphics"), ("launcher", "graphics")],
        )
        self.assertEqual(plan.lab_rows()[1].targets, ("kinetra_demo_explain_tests",))

    def test_every_lab_session_runs_the_gif_button_tests(self):
        for lab in ("demo", "dotio", "evo", "i4sim", "reversi"):
            with self.subTest(lab=lab):
                rows = plan_for([f"labs/{lab}/src/presentation/session.cpp"]).lab_rows()
                self.assertIn("^kinetra_graphics:.*GIF", [row.regex for row in rows])

    def test_launcher_registrations_are_not_the_launcher_loop(self):
        plan = plan_for(["launcher/src/applications.cpp"])
        self.assertEqual(plan.level, "Targeted")
        self.assertEqual(
            plan.lab_rows()[0].targets,
            ("kinetra_menu_tests", "kinetra_demo", "kinetra_dotio", "kinetra_i4sim", "kinetra_evo", "kinetra_reversi", "kinetra_skatepark"),
        )
        self.assertEqual(
            [(row.preset, row.regex) for row in plan.lab_rows()],
            [
                ("dev", "^kinetra_menu:"),
                (
                    "graphics",
                    "^kinetra_graphics:(Evo starts|Evo's one line|an Evo card|.*alone)|^kinetra_smoke:(demo|dotio|i4sim|evo|reversi|skatepark)$",
                ),
            ],
        )
        self.assertEqual(plan_for(["launcher/src/main.cpp"]).level, "Full")

    def test_several_areas_are_full(self):
        plan = plan_for(["labs/dotio/src/simulation.cpp", "labs/shared/src/input.cpp"])
        self.assertTrue(plan.several_areas)
        self.assertEqual(plan.level, "Full")

    def test_a_docs_row_is_not_an_area(self):
        plan = plan_for(["tools/release/package_windows.sh", "tools/release/needs_build.sh"])
        self.assertFalse(plan.several_areas)
        self.assertEqual(plan.level, "Targeted")

    def test_a_row_that_names_a_markdown_path_overrides_the_docs_shortcut(self):
        plan = plan_for(["tools/verify/impact.md"])
        self.assertEqual(plan.level, "Targeted")
        self.assertEqual(plan.lab_rows()[0].regex, "^kinetra_verify_impact$")

    def test_cmake_lifts_its_area_to_full(self):
        plan = plan_for(["labs/i4sim/CMakeLists.txt"])
        self.assertEqual(plan.level, "Full")
        self.assertIn("i4sim", {r.area for r in plan.lab_rows()})


class PointerTests(unittest.TestCase):
    KINETRA_ROWS = vi.parse_table(
        table("| steering | `src/simulation/steering.cpp` | Targeted | dev | `kinetra_tests` | `^kinetra_behavior` | |")
    )

    def pointer(self, paths):
        return vi.Pointer("a" * 40, "b" * 40, paths)

    def test_build_free_range_is_docs(self):
        plan = plan_for(["external/Kinetra"], pointer=self.pointer(["docs/a.md", ".github/x.yml", "tools/y.py"]))
        self.assertEqual(plan.level, "Docs")

    def test_empty_range_is_docs(self):
        self.assertEqual(plan_for(["external/Kinetra"], pointer=self.pointer([])).level, "Docs")

    def test_kinetra_media_runs_lab_capture_tests(self):
        plan = plan_for(["external/Kinetra"], pointer=self.pointer(["docs/media/menu.gif"]))
        self.assertEqual(plan.level, "Full")
        self.assertIn("kinetra_capture_tests", {t for r in plan.lab_rows() for t in r.targets})

    def test_source_range_takes_kinetra_rows(self):
        plan = plan_for(
            ["external/Kinetra"],
            pointer=self.pointer(["src/simulation/steering.cpp", "src/other.cpp", "docs/x.md"]),
            kinetra_rows=self.KINETRA_ROWS,
        )
        self.assertEqual(plan.level, "Full")
        self.assertEqual([r.area for r in plan.kinetra_rows], ["steering"])
        self.assertEqual([e.path for e in plan.kinetra_entries], ["src/simulation/steering.cpp", "src/other.cpp"])
        self.assertEqual(plan.kinetra_entries[1].reason, "no row in Kinetra's table")
        commands = vi.commands_for(plan, "origin/main", [], "dev", False)
        kinetra = [c for c in commands if c.cwd == "external/Kinetra"]
        self.assertIn(["ctest", "--preset", "dev", "-R", "^kinetra_behavior"], [c.argv for c in kinetra])

    def test_missing_kinetra_table_is_full_with_a_note(self):
        plan = plan_for(["external/Kinetra"], pointer=self.pointer(["src/simulation/steering.cpp"]))
        self.assertEqual(plan.level, "Full")
        self.assertTrue(any("testing.md" in note for note in plan.notes))

    def test_unknown_range_is_full(self):
        plan = plan_for(["external/Kinetra"], pointer=vi.Pointer("a", "b", None, "not in history"))
        self.assertEqual(plan.level, "Full")
        self.assertIn("not in history", plan.entries[0].reason)


class CommandTests(unittest.TestCase):
    def test_docs_level_runs_only_the_checks(self):
        commands = vi.commands_for(plan_for(["docs/roadmap.md"]), "origin/main", ["old word"], "dev", False)
        self.assertEqual([c.label for c in commands], ["docs", "copies", "comments", "logic io"])
        self.assertEqual(commands[1].argv[-2:], ["--term", "old word"])

    def test_code_runs_the_test_input_check_as_ci_does(self):
        workflow = (ROOT / ".github/workflows/ci.yml").read_text(encoding="utf-8")
        in_ci = re.search(r"run: >-\n((?: +[^\n]*\n)*? +python3 \S*check_test_input\.py[^\n]*\n(?: +[^\n]+\n)*)", workflow)
        self.assertIsNotNone(in_ci)
        for path in ("labs/dotio/tests/session_tests.cpp", "tools/capture/capture.cpp", "unknown/file.cpp"):
            with self.subTest(path=path):
                commands = vi.commands_for(plan_for([path]), "origin/main", [], "dev", False)
                checks = [c for c in commands if c.label == "test input"]
                self.assertEqual([c.argv for c in checks], [in_ci.group(1).split()])
                self.assertEqual(checks[0].optional, "")

    def test_the_test_input_check_follows_the_level_and_not_the_preset(self):
        source = vi.Pointer("a" * 40, "b" * 40, ["src/ui/frame.cpp"])
        pages = vi.Pointer("a" * 40, "b" * 40, ["docs/architecture.md"])
        for paths, pointer, count in (
            (["AGENTS.md", "labs/dotio/tests/session_tests.cpp"], None, 1),
            (["labs/dotio/src/presentation/renderer.cpp"], None, 1),
            (["labs/dotio/tests/session_tests.cpp", "labs/i4sim/tests/new_tests.cpp"], None, 1),
            ([vi.KINETRA], source, 1),
            ([vi.KINETRA], pages, 0),
            (["AGENTS.md"], None, 0),
        ):
            with self.subTest(paths=paths, pointer=pointer):
                commands = vi.commands_for(plan_for(paths, pointer=pointer), "origin/main", [], "dev", False)
                checks = [c for c in commands if any(a.endswith("check_test_input.py") for a in c.argv)]
                self.assertEqual([c.optional for c in checks], [""] * count)

    @unittest.skipIf(os.name == "nt", "needs a POSIX shell")
    def test_a_run_reports_the_test_input_check_and_the_build_when_either_fails(self):
        self.addCleanup(os.chdir, os.getcwd())
        os.chdir(ROOT)
        commands = vi.commands_for(plan_for(["labs/dotio/tests/session_tests.cpp"]), "HEAD", [], "dev", False)
        for failing in ("check_test_input", "cmake"):
            with self.subTest(failing=failing), tempfile.TemporaryDirectory() as directory:
                calls = Path(directory, "calls")
                for tool in ("python3", "cmake", "ctest"):
                    fake = Path(directory, tool)
                    fake.write_text(
                        f'#!/bin/sh\necho "{tool} $*" >> "{calls}"\ncase "{tool} $*" in *{failing}*) exit 1;; esac\n',
                        encoding="utf-8",
                    )
                    fake.chmod(0o755)
                path = directory + os.pathsep + os.environ["PATH"]
                with mock.patch.dict(os.environ, {"PATH": path}), contextlib.redirect_stdout(io.StringIO()) as output:
                    self.assertEqual(vi.run(commands), 1)
                called = calls.read_text(encoding="utf-8").splitlines()
                self.assertEqual(sum("check_test_input.py" in line for line in called), 1)
                self.assertTrue(any(line.startswith("cmake ") for line in called))
                self.assertEqual(any(line.startswith("ctest ") for line in called), failing != "cmake")
                self.assertEqual(output.getvalue().count("| failed |"), 1)

    def test_graphics_rows_run_only_when_asked(self):
        rows = [row for row in LAB_ROWS if row.applies("labs/dotio/src/presentation/renderer.cpp")]
        for graphics in (False, True):
            with self.subTest(graphics=graphics), tempfile.TemporaryDirectory() as directory:
                commands = vi.build_and_test(rows, directory, "dev", graphics)
                drawn = [c for c in commands if c.label.endswith(" graphics")]
                self.assertEqual([c.label for c in drawn], ["configure graphics", "build graphics", "test graphics"])
                self.assertEqual({c.optional for c in drawn}, {"" if graphics else "--graphics"})
                self.assertEqual(drawn[-1].argv[:5], ["ctest", "--preset", "graphics", "-L", "graphics"])
                dev = [c for c in commands if c.label.endswith(" dev")]
                self.assertEqual([c.label for c in dev], ["configure dev", "build dev", "test dev"])
                self.assertEqual({c.optional for c in dev}, {""})

    def test_fuzz_rows_run_only_when_asked(self):
        plan = plan_for(["labs/i4sim/src/blueprint/blueprint.cpp"])
        self.assertIn(("i4sim", "fuzz"), [(r.area, r.preset) for r in plan.lab_rows()])
        for fuzz in (False, True):
            commands = vi.commands_for(plan, "origin/main", [], "dev", False, fuzz)
            fuzz_commands = [c for c in commands if c.label.endswith(" fuzz")]
            self.assertTrue(any(c.label == "build fuzz" for c in fuzz_commands))
            self.assertTrue(all(c.optional == ("" if fuzz else "--fuzz") for c in fuzz_commands))
            self.assertTrue(all(c.optional == "" for c in commands if c.label.endswith(" dev")))

    def test_dev_rows_take_the_preset_given(self):
        plan = plan_for(["labs/dotio/src/simulation.cpp"])
        commands = vi.commands_for(plan, "origin/main", [], "release", False)
        dotio = plan.lab_rows()[0].regex
        self.assertIn(["ctest", "--preset", "release", "-R", dotio], [c.argv for c in commands])

    def test_a_change_to_what_evo_records_plays_every_seed_before_the_push(self):
        for path in (
            "labs/evo/src/wayfaring.cpp",
            "labs/evo/include/evo/world.h",
            "labs/evo/experiments/standard.json",
            "labs/evo/experiments/standard.recording.csv",
            "labs/evo/tests/bench_adapter.cpp",
        ):
            with self.subTest(path=path):
                commands = vi.commands_for(plan_for([path]), "origin/main", [], "dev", False)
                build = [c for c in commands if c.label == "build dev"][0]
                self.assertIn("kinetra_bench", build.argv)
                test = [c for c in commands if c.label == "test dev"][0]
                self.assertEqual(test.optional, "")
                preset = test.argv[test.argv.index("--preset") + 1]
                self.assertRegex("kinetra_evo_bench_standard", test.argv[test.argv.index("-R") + 1])
                self.assertTrue(preset_runs(preset, {"soak"}))

    def test_several_regexes_are_joined(self):
        plan = plan_for(["labs/dotio/src/simulation.cpp", "launcher/src/applications.cpp"])
        rows = [row for row in plan.lab_rows() if row.preset == "dev"]
        dotio, menu = (row.regex for row in rows)
        self.assertEqual(menu, "^kinetra_menu:")
        self.assertEqual(vi.joined_regexes(rows), [f"{dotio}|{menu}"])

    def test_regexes_past_the_group_limit_take_several_commands(self):
        regexes = [f"^kinetra_area{i}(_a|_b)$" for i in range(2 * vi.CTEST_GROUP_LIMIT + 1)]
        rows = [vi.Row(f"area{i}", ("x",), (), "Targeted", "dev", (), regex, "") for i, regex in enumerate(regexes)]
        commands = [c for c in vi.build_and_test(rows, ".", "dev", False) if c.label == "test dev"]
        parts = [c.argv[c.argv.index("-R") + 1] for c in commands]
        self.assertEqual([re.compile(part).groups for part in parts], [vi.CTEST_GROUP_LIMIT] * 2 + [1])
        self.assertEqual("|".join(parts), "|".join(regexes))
        self.assert_ctest_compiles(parts)

    def test_every_row_together_stays_under_the_group_limit(self):
        tables = {"Lab": LAB_ROWS}
        kinetra = ROOT / vi.KINETRA / vi.KINETRA_TABLE
        if kinetra.exists():
            tables["Kinetra"] = vi.parse_table(kinetra.read_text(encoding="utf-8"), str(kinetra))
        for name, rows in tables.items():
            with self.subTest(table=name):
                commands = vi.build_and_test(rows, ".", "dev", True, True)
                tests = [c.argv for c in commands if c.argv[0] == "ctest"]
                self.assertTrue(tests)
                parts = [argv[argv.index("-R") + 1] for argv in tests]
                for part in parts:
                    self.assertLessEqual(re.compile(part).groups, vi.CTEST_GROUP_LIMIT)
                self.assertEqual(
                    {r for part in parts for r in part.split("|")},
                    {r for row in rows if row.regex and row.level != "Docs" for r in row.regex.split("|")},
                )
                self.assert_ctest_compiles(parts)

    def split_rows(self, preset="dev", patterns=None):
        patterns = patterns or [f"^kinetra_area{i}(_a|_b)$" for i in range(vi.CTEST_GROUP_LIMIT + 1)]
        return [vi.Row(f"area{i}", ("x",), (), "Targeted", preset, (), p, "") for i, p in enumerate(patterns)]

    def test_a_pattern_of_several_groups_moves_whole_to_the_next_command(self):
        single = [f"^one{i}(_a|_b)$" for i in range(vi.CTEST_GROUP_LIMIT - 1)]
        double = "^two(_a|_b)(_c|_d)$"
        literal = r"^three\(x\)[(]y$"
        self.assertEqual(
            vi.joined_regexes(self.split_rows(patterns=[*single, double, literal])),
            ["|".join(single), f"{double}|{literal}"],
        )
        self.assertEqual(
            vi.joined_regexes(self.split_rows(patterns=[*single[1:], double, literal])),
            ["|".join([*single[1:], double, literal])],
        )

    def test_split_commands_select_the_tests_that_the_rows_select(self):
        ctest = os.environ.get("KINETRA_VERIFY_CTEST") or shutil.which("ctest")
        if not ctest:
            self.skipTest("needs ctest")
        areas = range(vi.CTEST_GROUP_LIMIT + 2)
        patterns = ["^start:", "end$", *(f"^area{i}:(a|b)$" for i in areas), "middle"]
        wanted = {"start:x", "x:end", "a_middle_b", *(f"area{i}:{c}" for i in areas for c in "ab")}
        others = {"x:start:", "end:x", *(f"area{i}:c" for i in areas), *(f"x:area{i}:a" for i in areas)}
        commands = vi.build_and_test(self.split_rows(patterns=patterns), ".", "dev", False)
        parts = [c.argv[c.argv.index("-R") + 1] for c in commands if c.label == "test dev"]
        self.assertEqual(len(parts), 2)
        selected = set()
        with tempfile.TemporaryDirectory() as directory:
            lines = "".join(f'add_test("{name}" sample)\n' for name in sorted(wanted | others))
            Path(directory, "CTestTestfile.cmake").write_text(lines, encoding="utf-8")
            for part in parts:
                listing = subprocess.run([ctest, "-N", "-R", part], cwd=directory, capture_output=True, text=True)
                selected |= set(re.findall(r"Test +#\d+: (\S+)", listing.stdout))
        self.assertEqual(selected, wanted)

    def test_every_split_command_keeps_the_options_of_its_preset(self):
        for preset, option in (("graphics", "--graphics"), ("fuzz", "--fuzz")):
            for asked in (False, True):
                with self.subTest(preset=preset, asked=asked):
                    commands = vi.build_and_test(self.split_rows(preset), vi.KINETRA, "dev", asked, asked)
                    tests = [c for c in commands if c.label == f"test {preset}"]
                    self.assertEqual(len(tests), 2)
                    for command in tests:
                        self.assertEqual(command.argv[:3], ["ctest", "--preset", preset])
                        self.assertEqual("-L" in command.argv, preset == "graphics")
                        self.assertEqual(command.optional, "" if asked else option)
                        self.assertEqual(command.cwd, vi.KINETRA)

    @unittest.skipIf(os.name == "nt", "needs a POSIX shell")
    def test_a_run_starts_only_the_presets_asked_for(self):
        rows = [
            vi.Row("area", ("x",), (), "Targeted", preset, (f"{preset}_target",), f"^{preset}:", "")
            for preset in vi.PRESETS
        ]
        for graphics, fuzz, started in (
            (False, False, ["dev"]),
            (True, False, ["dev", "graphics"]),
            (False, True, ["dev", "fuzz"]),
            (True, True, ["dev", "graphics", "fuzz"]),
        ):
            with self.subTest(graphics=graphics, fuzz=fuzz), tempfile.TemporaryDirectory() as directory:
                for tool in ("cmake", "ctest"):
                    fake = Path(directory, tool)
                    fake.write_text(f'#!/bin/sh\necho "{tool} $*" >> calls\n', encoding="utf-8")
                    fake.chmod(0o755)
                commands = vi.build_and_test(rows, directory, "dev", graphics, fuzz)
                path = directory + os.pathsep + os.environ["PATH"]
                with mock.patch.dict(os.environ, {"PATH": path}), contextlib.redirect_stdout(io.StringIO()) as output:
                    self.assertEqual(vi.run(commands), 0)
                expected = []
                for preset in started:
                    label = "-L graphics " if preset == "graphics" else ""
                    expected += [
                        f"cmake --preset {preset}",
                        f"cmake --build --preset {preset} --target {preset}_target",
                        f"ctest --preset {preset} {label}-R ^{preset}:",
                    ]
                self.assertEqual(Path(directory, "calls").read_text(encoding="utf-8").splitlines(), expected)
                self.assertEqual(output.getvalue().count("| not run |"), 3 * (len(vi.PRESETS) - len(started)))

    def test_the_graphics_option_reaches_every_graphics_command_of_the_plan(self):
        self.addCleanup(os.chdir, os.getcwd())
        for options in ([], ["--graphics"], ["--fuzz"]):
            with self.subTest(options=options), mock.patch.object(vi, "git", return_value=str(ROOT)):
                with contextlib.redirect_stdout(io.StringIO()) as output:
                    argv = ["--base", "HEAD", "--files", "labs/dotio/src/presentation/renderer.cpp", *options]
                    self.assertEqual(vi.main(argv), 0)
                drawn = [line for line in output.getvalue().splitlines() if "--preset graphics" in line]
                self.assertGreaterEqual(len(drawn), 2)
                for line in drawn:
                    self.assertEqual("# optional, --graphics runs it" in line, "--graphics" not in options)

    @unittest.skipIf(os.name == "nt", "needs a POSIX shell")
    def test_a_failing_split_command_does_not_hide_the_next_one(self):
        with tempfile.TemporaryDirectory() as directory:
            Path(directory, "build-dev").mkdir()
            Path(directory, "build-dev", "CMakeCache.txt").touch()
            fake = Path(directory, "ctest")
            fake.write_text('#!/bin/sh\necho run >> calls\ntest "$(wc -l < calls)" -gt 1\n', encoding="utf-8")
            fake.chmod(0o755)
            commands = vi.build_and_test(self.split_rows(), directory, "dev", False)
            path = directory + os.pathsep + os.environ["PATH"]
            with mock.patch.dict(os.environ, {"PATH": path}), contextlib.redirect_stdout(io.StringIO()) as output:
                status = vi.run(commands)
            self.assertEqual(status, 1)
            self.assertEqual(Path(directory, "calls").read_text(encoding="utf-8"), "run\nrun\n")
            self.assertEqual(output.getvalue().count("| failed |"), 1)
            self.assertEqual(output.getvalue().count("| passed |"), 1)

    def assert_ctest_compiles(self, regexes):
        ctest = os.environ.get("KINETRA_VERIFY_CTEST") or shutil.which("ctest")
        if not ctest:
            return
        with tempfile.TemporaryDirectory() as directory:
            Path(directory, "CTestTestfile.cmake").write_text("add_test(sample sample)\n", encoding="utf-8")
            for regex in regexes:
                listing = subprocess.run([ctest, "-N", "-R", regex], cwd=directory, capture_output=True, text=True)
                self.assertNotIn("RegularExpression", listing.stdout + listing.stderr)


@unittest.skipUnless(shutil.which("git"), "needs git")
class ChangedPathTests(unittest.TestCase):
    def test_changed_paths_lists_committed_uncommitted_untracked_and_both_sides_of_a_rename(self):
        with tempfile.TemporaryDirectory() as directory:
            def git(*args):
                subprocess.run(["git", *args], cwd=directory, check=True, capture_output=True)

            git("init", "-q", "-b", "main")
            git("config", "user.email", "test@example.com")
            git("config", "user.name", "test")
            for name in ("src.cpp", "edit.cpp", "keep.cpp"):
                Path(directory, name).write_text(name + "\n")
            git("add", ".")
            git("commit", "-q", "-m", "base")
            git("switch", "-q", "-c", "topic")
            git("mv", "src.cpp", "docs.md")
            git("commit", "-q", "-m", "rename")
            Path(directory, "edit.cpp").write_text("changed\n")
            Path(directory, "new.cpp").write_text("new\n")
            cwd = os.getcwd()
            os.chdir(directory)
            try:
                paths = vi.changed_paths(vi.git("merge-base", "main", "HEAD").strip())
            finally:
                os.chdir(cwd)
        self.assertEqual(paths, ["docs.md", "edit.cpp", "new.cpp", "src.cpp"])


KNOWN_TARGET = re.compile(r"(?:kinetra_add_doctest|add_executable)\(\s*([A-Za-z0-9_]+)")
SUITE = re.compile(r"kinetra_add_doctest\(\s*([A-Za-z0-9_]+)\s+PREFIX\s+([A-Za-z0-9_]+)([^)]*)\)")


def declared_suites(text: str) -> dict[str, tuple[str, str]]:
    return {
        target: (prefix, "graphics" if re.search(r"\bLABELS\b[^)]*\bgraphics\b", rest) else "dev")
        for target, prefix, rest in SUITE.findall(text)
    }


def selected_but_not_built(row: vi.Row, suites: dict[str, tuple[str, str]]) -> list[str]:
    return sorted(
        target
        for target, (prefix, preset) in suites.items()
        if row.regex
        and (row.preset == "graphics" or preset == row.preset)
        and target not in row.targets
        and any(re.search(row.regex, name) for name in (f"{prefix}:case", f"{target}_NOT_BUILT-0"))
    )


class LabTableTests(unittest.TestCase):
    def test_lab_table_targets_exist(self):
        declared = set()
        for directory in ("labs", "launcher", "tools"):
            for path in (ROOT / directory).rglob("*"):
                if path.name == "CMakeLists.txt" or path.suffix == ".cmake":
                    declared |= set(KNOWN_TARGET.findall(path.read_text(encoding="utf-8")))
        for row in LAB_ROWS:
            for target in row.targets:
                with self.subTest(area=row.area, target=target):
                    self.assertIn(target, declared)

    def test_every_lab_target_has_a_row(self):
        declared = set()
        for directory in ("labs", "launcher", "tools"):
            for path in (ROOT / directory).rglob("*"):
                if path.name == "CMakeLists.txt" or path.suffix == ".cmake":
                    declared |= set(KNOWN_TARGET.findall(path.read_text(encoding="utf-8")))
        named = {target for row in LAB_ROWS for target in row.targets}
        self.assertEqual(sorted(declared - named), [])

    def test_every_regex_selects_only_suites_its_row_builds(self):
        suites = {}
        calls = 0
        for directory in ("labs", "launcher", "tools"):
            for path in (ROOT / directory).rglob("*"):
                if path.name == "CMakeLists.txt" or path.suffix == ".cmake":
                    text = path.read_text(encoding="utf-8")
                    suites |= declared_suites(text)
                    calls += text.count("kinetra_add_doctest(")
        self.assertEqual(len(suites), calls, "a kinetra_add_doctest call this test cannot read")
        for row in LAB_ROWS:
            with self.subTest(area=row.area, regex=row.regex):
                self.assertEqual(selected_but_not_built(row, suites), [])

    def test_a_suite_is_selected_by_its_cases_or_by_its_not_built_name(self):
        suites = declared_suites(
            "kinetra_add_doctest(a_control_tests PREFIX a_control SOURCES a.cpp)\n"
            "kinetra_add_doctest(a_controller_tests PREFIX a_controller\n    SOURCES b.cpp LABELS slow)\n"
            "kinetra_add_doctest(a_screen_tests PREFIX a_control_screen SOURCES c.cpp LABELS graphics)\n"
        )

        def missing(regex: str, targets: str = "a_control_tests") -> list[str]:
            text = table(f"| a | `x` | Targeted | dev | `{targets}` | `{regex}` | |")
            return selected_but_not_built(vi.parse_table(text)[0], suites)

        self.assertEqual(missing("^a_control"), ["a_controller_tests"])
        self.assertEqual(missing("^a_control", "a_control_tests a_controller_tests"), [])
        self.assertEqual(missing("^a_control[:_]"), [])
        self.assertEqual(missing("^a_control_", "a_program"), ["a_control_tests"])
        self.assertEqual(missing("^a_controller:", "a_program"), ["a_controller_tests"])

    def test_a_graphics_row_is_checked_against_the_suites_of_every_preset_its_tree_registers(self):
        suites = declared_suites(
            "kinetra_add_doctest(a_rules_tests PREFIX a SOURCES a.cpp)\n"
            "kinetra_add_doctest(a_screen_tests PREFIX a_graphics SOURCES b.cpp LABELS graphics)\n"
        )

        def missing(preset: str, regex: str, target: str) -> list[str]:
            text = table(f"| a | `x` | Full | {preset} | `{target}` | `{regex}` | |")
            return selected_but_not_built(vi.parse_table(text)[0], suites)

        self.assertEqual(missing("graphics", "^a_graphics:", "a_screen_tests"), [])
        self.assertEqual(missing("graphics", "^a_", "a_screen_tests"), ["a_rules_tests"])
        self.assertEqual(missing("dev", "^a_", "a_rules_tests"), [])

    def test_control_rows_select_every_session_their_programs_register(self):
        registered = re.compile(
            r"(?:kinetra_lab_add_(?:control_session|record_session|replay)\(|add_test\(NAME )"
            r"(kinetra_[a-z0-9]+_control_\S+)"
        )
        for source, labs in (
            ("labs/shared/include/kinetra_lab/control.h", ("demo", "dotio", "evo", "i4sim")),
            ("labs/evo/src/main.cpp", ("evo",)),
            ("labs/skatepark/src/main.cpp", ("skatepark",)),
        ):
            rows = [row for row in plan_for([source]).lab_rows() if row.preset == "dev"]
            for lab in labs:
                names = registered.findall((ROOT / "labs" / lab / "CMakeLists.txt").read_text(encoding="utf-8"))
                self.assertIn(f"kinetra_{lab}_control_session", names)
                selecting = [row.regex for row in rows if f"kinetra_{lab}" in row.targets]
                missed = [name for name in names if not any(re.search(regex, name) for regex in selecting)]
                with self.subTest(source=source, lab=lab):
                    self.assertEqual(missed, [])

    @unittest.skipUnless(os.environ.get("KINETRA_VERIFY_BUILD_DIR"), "needs KINETRA_VERIFY_BUILD_DIR")
    def test_lab_table_regexes_select_tests(self):
        build = os.environ["KINETRA_VERIFY_BUILD_DIR"]
        ctest = os.environ.get("KINETRA_VERIFY_CTEST", "ctest")
        listing = subprocess.run([ctest, "--test-dir", build, "-N"], capture_output=True, text=True)
        if listing.returncode != 0:
            self.skipTest("cannot list the tests of the build tree")
        names = [name.strip() for name in re.findall(r"Test\s+#\d+: (.+)", listing.stdout)]
        soak = subprocess.run([ctest, "--test-dir", build, "-N", "-L", "soak"], capture_output=True, text=True)
        soak_names = {name.strip() for name in re.findall(r"Test\s+#\d+: (.+)", soak.stdout)}
        graphics = any(name.startswith("kinetra_smoke:") for name in names)

        def built(target: str) -> bool:
            exists = any(Path(build, target + suffix).exists() for suffix in ("", ".exe"))
            return exists and not any(name.startswith(f"{target}_NOT_BUILT") for name in names)

        checked = 0
        for row in LAB_ROWS:
            if not row.regex or (row.preset == "graphics" and not graphics):
                continue
            if not all(built(t) for t in row.targets):
                continue
            with self.subTest(area=row.area, regex=row.regex):
                self.assertTrue(any(re.search(row.regex, name) for name in names))
            checked += 1
        self.assertGreater(checked, 0)
        unselected = [
            name
            for name in names
            if "_NOT_BUILT" not in name
            and name not in soak_names
            and not any(row.regex and re.search(row.regex, name) for row in LAB_ROWS)
        ]
        self.assertEqual(unselected, [])

    @unittest.skipUnless(os.environ.get("KINETRA_VERIFY_BUILD_DIR"), "needs KINETRA_VERIFY_BUILD_DIR")
    def test_ci_plays_every_run_of_evos_standard_recording(self):
        build = os.environ["KINETRA_VERIFY_BUILD_DIR"]
        if not any(Path(build, "kinetra_bench" + suffix).exists() for suffix in ("", ".exe")):
            self.skipTest("ctest lists no command of a test whose program is not built")
        ctest = os.environ.get("KINETRA_VERIFY_CTEST", "ctest")
        listing = subprocess.run(
            [ctest, "--test-dir", build, "--show-only=json-v1"],
            capture_output=True,
            text=True,
        )
        if listing.returncode != 0:
            self.skipTest("cannot list the tests of the build tree")
        experiments = ROOT / "labs" / "evo" / "experiments"
        whole = []
        for test in json.loads(listing.stdout)["tests"]:
            command = test.get("command", [])
            if "--recorded" not in command or not Path(command[0]).name.startswith("kinetra_bench"):
                continue
            recorded = Path(command[command.index("--recorded") + 1])
            if (
                recorded.resolve() == (experiments / "standard.recording.csv").resolve()
                and Path(command[2]).resolve() == (experiments / "standard.json").resolve()
                and not {"--seed", "--scenario", "--variant"} & set(command)
            ):
                properties = {p["name"]: p["value"] for p in test["properties"]}
                self.assertFalse(properties.get("DISABLED", False))
                whole.append(set(properties.get("LABELS", [])))
        self.assertTrue(whole)
        for fast, slow in (("ci", "ci-slow"), ("windows-native", "windows-native-slow")):
            with self.subTest(preset=slow):
                self.assertTrue(any(preset_runs(fast, labels) or preset_runs(slow, labels) for labels in whole))


if __name__ == "__main__":
    unittest.main()
