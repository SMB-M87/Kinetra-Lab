"""Unit tests of tidy_changed.py: the file selection, and the exit status with a stand-in
clang-tidy, in a temporary Git repository."""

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
