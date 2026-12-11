"""Unit tests of tidy_changed.py: the file selection, and the exit status with a stand-in
clang-tidy, in a temporary Git repository."""

import json
import os
import pathlib
import subprocess
import sys
import tempfile
import textwrap
import unittest
from contextlib import redirect_stderr, redirect_stdout
from io import StringIO

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import tidy_changed  # noqa: E402


def git(root, *args):
    subprocess.run(["git", "-C", str(root), *args], check=True, capture_output=True)


class FirstPartyTest(unittest.TestCase):
    def test_keeps_labs_launcher_and_tools_cpp_only(self):
        paths = [
            "labs/i4sim/src/controller.cpp",
            "labs/shared/include/kinetra_lab/debug.h",
            "launcher/src/main.cpp",
            "tools/capture/src/stage.cpp",
            "external/Kinetra/src/runtime/engine.cpp",
            "labs/i4sim/README.md",
            "tools/tidy/tidy_changed.py",
            "CMakeLists.txt",
            "labs/i4sim/blueprints/4320x2400.json",
            "launcher/src/main.cpp",
        ]
        self.assertEqual(
            tidy_changed.first_party_cpp(paths),
            [
                "labs/i4sim/src/controller.cpp",
                "labs/shared/include/kinetra_lab/debug.h",
                "launcher/src/main.cpp",
                "tools/capture/src/stage.cpp",
            ],
        )


class GeneratedHeadersTest(unittest.TestCase):
    def test_finds_the_headers_build_ninja_writes(self):
        ninja = textwrap.dedent(
            """\
            build launcher/preview_pixels.h: CUSTOM_COMMAND /src/launcher/previews/demo.rgba
            build tools/bench/CMakeFiles/info | ${cmake_ninja_workdir}tools/bench/CMakeFiles/info tools/bench/generated/bench_build_info.h ${cmake_ninja_workdir}tools/bench/generated/bench_build_info.h: CUSTOM_COMMAND
            build labs/demo/CMakeFiles/x.dir/a.cpp.o: CXX_COMPILER__x_Debug /src/labs/demo/a.h
            build kinetra: CXX_EXECUTABLE_LINKER__kinetra_Debug
            """
        )
        self.assertEqual(
            tidy_changed.generated_headers(ninja),
            ["launcher/preview_pixels.h", "tools/bench/generated/bench_build_info.h"],
        )


class ThroughSourcesTest(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self.directory.name)
        files = {
            "labs/a/include/a/thing.h": "int thing();\n",
            "labs/a/src/private.h": "int hidden();\n",
            "labs/a/src/thing.cpp": '#include "a/thing.h"\n#include "private.h"\nint thing() { return 1; }\n',
            "labs/b/src/user.cpp": '#include <a/thing.h>\n',
            "labs/a/include/a/unused.h": "int unused();\n",
        }
        for name, text in files.items():
            path = self.root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text)
        self.sources = ["labs/a/src/thing.cpp", "labs/b/src/user.cpp"]

    def tearDown(self):
        self.directory.cleanup()

    def test_a_header_runs_through_a_source_of_its_module_that_includes_it(self):
        self.assertEqual(
            tidy_changed.through_sources(["labs/a/include/a/thing.h"], self.sources, self.root),
            ["labs/a/src/thing.cpp"],
        )
        self.assertEqual(
            tidy_changed.through_sources(["labs/a/src/private.h"], self.sources, self.root), ["labs/a/src/thing.cpp"]
        )

    def test_sources_run_themselves_once_and_an_unused_header_alone(self):
        self.assertEqual(
            tidy_changed.through_sources(
                ["labs/a/include/a/thing.h", "labs/a/src/thing.cpp", "labs/a/include/a/unused.h", "labs/b/src/user.cpp"],
                self.sources,
                self.root,
            ),
            ["labs/a/src/thing.cpp", "labs/a/include/a/unused.h", "labs/b/src/user.cpp"],
        )

    def test_includes_matches_whole_path_parts(self):
        self.assertTrue(tidy_changed.includes("labs/a/include/a/thing.h", '#include "a/thing.h"', "x/y.cpp"))
        self.assertFalse(tidy_changed.includes("labs/a/include/a/thing.h", '#include "ba/thing.h"', "x/y.cpp"))
        self.assertFalse(tidy_changed.includes("labs/a/src/private.h", '#include "private.h"', "labs/b/src/y.cpp"))


class SarifTest(unittest.TestCase):
    """clang-tidy's text to SARIF, with lines as clang-tidy 18 prints them."""

    ROOT = pathlib.Path("/lab")
    OUTPUT = textwrap.dedent(
        """\
        2 warnings generated.
        /lab/labs/a/src/a.cpp:3:69: error: 's' used after it was moved [bugprone-use-after-move,-warnings-as-errors]
            3 | void f(std::string s){ std::string t = std::move(s); (void)s.size(); }
              |                                                                     ^
        /lab/labs/a/src/a.cpp:3:40: note: move occurred here
        /lab/labs/a/include/a/a.h:7:1: warning: a check's warning [performance-unnecessary-copy-initialization]
        /usr/include/c++/13/string:12:3: error: outside the root [bugprone-other,-warnings-as-errors]
        /lab/labs/a/src/b.cpp:1:10: error: 'missing.h' file not found [clang-diagnostic-error]
        /lab/labs/a/src/b.cpp:2:5: error: unused [clang-diagnostic-unused-variable,-warnings-as-errors]
        """
    )

    def test_findings_have_paths_from_the_root_and_their_first_check(self):
        found = tidy_changed.findings(self.OUTPUT, self.ROOT)
        self.assertEqual(
            [(f["path"], f["line"], f["column"], f["check"], f["level"]) for f in found],
            [
                ("labs/a/src/a.cpp", 3, 69, "bugprone-use-after-move", "warning"),
                ("labs/a/include/a/a.h", 7, 1, "performance-unnecessary-copy-initialization", "warning"),
                ("labs/a/src/b.cpp", 1, 10, "clang-diagnostic-error", "error"),
                ("labs/a/src/b.cpp", 2, 5, "clang-diagnostic-unused-variable", "warning"),
            ],
        )
        self.assertEqual(found[0]["message"], "'s' used after it was moved")

    def test_sarif_lists_each_finding_once_with_its_rule(self):
        found = tidy_changed.findings(self.OUTPUT, self.ROOT)
        log = tidy_changed.sarif(found + found[:1])  # a header's finding seen from two sources
        self.assertEqual(log["version"], "2.1.0")
        (run,) = log["runs"]
        self.assertEqual(run["tool"]["driver"]["name"], "clang-tidy")
        rules = {rule["id"]: rule.get("helpUri") for rule in run["tool"]["driver"]["rules"]}
        self.assertEqual(
            rules["bugprone-use-after-move"],
            "https://clang.llvm.org/extra/clang-tidy/checks/bugprone/use-after-move.html",
        )
        self.assertIsNone(rules["clang-diagnostic-error"])
        self.assertEqual(len(run["results"]), 4)
        first = run["results"][0]
        self.assertEqual(first["ruleId"], "performance-unnecessary-copy-initialization")
        location = first["locations"][0]["physicalLocation"]
        self.assertEqual(location["artifactLocation"], {"uri": "labs/a/include/a/a.h", "uriBaseId": "%SRCROOT%"})
        self.assertEqual(location["region"], {"startLine": 7, "startColumn": 1})

    def test_help_pages_of_checks(self):
        self.assertEqual(
            tidy_changed.check_help("clang-analyzer-core.NullDereference"),
            "https://clang.llvm.org/extra/clang-tidy/checks/clang-analyzer/core.NullDereference.html",
        )
        self.assertEqual(
            tidy_changed.check_help("readability-identifier-naming"),
            "https://clang.llvm.org/extra/clang-tidy/checks/readability/identifier-naming.html",
        )

    def test_no_findings_is_an_empty_run(self):
        (run,) = tidy_changed.sarif([])["runs"]
        self.assertEqual((run["results"], run["tool"]["driver"]["rules"]), ([], []))


class RepositoryTest(unittest.TestCase):
    """A repository with a commit on main and a branch that changes, adds and deletes files."""

    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self.directory.name)
        git(self.root, "init", "-q", "-b", "main")
        git(self.root, "config", "user.email", "test@example.com")
        git(self.root, "config", "user.name", "test")
        for name in ["labs/a/src/kept.cpp", "labs/a/src/changed.cpp", "labs/a/src/deleted.cpp", "README.md"]:
            self.write(name, "int x;\n")
        git(self.root, "add", ".")
        git(self.root, "commit", "-q", "-m", "base")
        git(self.root, "switch", "-q", "-c", "topic")
        self.write("labs/a/src/changed.cpp", "int y;\n")
        self.write("launcher/include/launcher/added.h", "int z;\n")
        self.write("README.md", "changed\n")
        git(self.root, "rm", "-q", "labs/a/src/deleted.cpp")
        git(self.root, "add", ".")
        git(self.root, "commit", "-q", "-m", "topic")
        # Uncommitted and untracked files count too: a local run checks the work in progress.
        self.write("labs/a/src/kept.cpp", "int w;\n")
        self.write("tools/new/new.cpp", "int v;\n")

    def tearDown(self):
        self.directory.cleanup()

    def write(self, name, text):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)

    def test_changed_files_since_the_merge_base(self):
        self.assertEqual(
            tidy_changed.changed_files(self.root, "main"),
            [
                "labs/a/src/changed.cpp",
                "labs/a/src/kept.cpp",
                "launcher/include/launcher/added.h",
                "tools/new/new.cpp",
            ],
        )

    def test_all_files_are_the_tracked_ones(self):
        self.assertEqual(
            tidy_changed.all_files(self.root),
            ["labs/a/src/changed.cpp", "labs/a/src/kept.cpp", "launcher/include/launcher/added.h"],
        )

    def stand_in(self, finding_in):
        """A clang-tidy that reports a finding, and fails, for files whose name holds `finding_in`."""
        script = self.root / "fake-clang-tidy"
        script.write_text(
            textwrap.dedent(
                f"""\
                #!{sys.executable}
                import sys
                path = sys.argv[-1]
                if {finding_in!r} in path:
                    print(path + ":1:1: error: a finding [bugprone-test]")
                    sys.exit(1)
                """
            )
        )
        script.chmod(0o755)
        build = self.root / "build"
        build.mkdir(exist_ok=True)
        (build / "compile_commands.json").write_text("[]")
        return script

    def run_main(self, *args):
        out, err = StringIO(), StringIO()
        with redirect_stdout(out), redirect_stderr(err):
            status = tidy_changed.main(["--root", str(self.root), "--build", "build", *args])
        return status, out.getvalue(), err.getvalue()

    def test_a_finding_fails_and_names_its_file(self):
        script = self.stand_in("changed.cpp")
        status, out, err = self.run_main("--base", "main", "--clang-tidy", str(script), "--jobs", "2")
        self.assertEqual(status, 1)
        self.assertIn("labs/a/src/changed.cpp:1:1: error: a finding", out)
        self.assertIn("clean: launcher/include/launcher/added.h", out)
        self.assertIn("findings in 1 of 4", err)

    def test_clean_files_pass(self):
        script = self.stand_in("nothing")
        status, out, _ = self.run_main("--base", "main", "--clang-tidy", str(script))
        self.assertEqual(status, 0)
        self.assertIn("4 run(s) clean", out)

    def test_sarif_holds_the_findings_of_a_failed_run(self):
        script = self.stand_in("changed.cpp")
        sarif = self.root / "out" / "tidy.sarif"
        status, _, _ = self.run_main("--base", "main", "--clang-tidy", str(script), "--sarif", str(sarif))
        self.assertEqual(status, 1)
        (run,) = json.loads(sarif.read_text())["runs"]
        self.assertEqual(
            [r["locations"][0]["physicalLocation"]["artifactLocation"]["uri"] for r in run["results"]],
            ["labs/a/src/changed.cpp"],
        )

    def test_sarif_is_empty_when_no_file_changed(self):
        git(self.root, "add", ".")
        git(self.root, "commit", "-q", "-m", "work")
        sarif = self.root / "tidy.sarif"
        status, out, _ = self.run_main("--base", "HEAD", "--sarif", str(sarif))
        self.assertEqual(status, 0)
        self.assertIn("no first-party C++ file changed", out)
        self.assertEqual(json.loads(sarif.read_text())["runs"][0]["results"], [])

    def test_no_compile_commands_is_a_usage_error(self):
        status, _, err = self.run_main("--base", "main", "--build", "missing")
        self.assertEqual(status, 2)
        self.assertIn("cmake --preset tidy", err)

    def test_list_prints_the_files_without_running(self):
        status, out, _ = self.run_main("--base", "main", "--list", "--clang-tidy", "/no/such/program")
        self.assertEqual(status, 0)
        self.assertEqual(out.split(), tidy_changed.changed_files(self.root, "main"))

    def test_an_unknown_base_is_a_git_error(self):
        status, _, err = self.run_main("--base", "no-such-ref")
        self.assertEqual(status, 2)
        self.assertIn("git failed", err)


if __name__ == "__main__":
    unittest.main()
