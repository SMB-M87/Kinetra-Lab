from __future__ import annotations

import ast
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

try:
    import yaml
except ImportError:
    yaml = None

ROOT = Path(__file__).resolve().parents[3]
CI = ROOT / ".github" / "workflows" / "ci.yml"
KINETRA_TOOLS = ROOT / "external" / "Kinetra" / "tools"
STEP_NAME = "No comments in own source"

NEEDS_YAML = unittest.skipIf(yaml is None, "python3-yaml is not installed")
NEEDS_KINETRA = unittest.skipUnless((KINETRA_TOOLS / "check_comments.py").is_file(),
                                    "external/Kinetra is not checked out")


def comment_step() -> dict:
    steps = yaml.safe_load(CI.read_text(encoding="utf-8"))["jobs"]["changes"]["steps"]
    found = [s for s in steps if s.get("name") == STEP_NAME]
    if len(found) != 1:
        raise AssertionError(f"changes has {len(found)} steps named {STEP_NAME!r}, expected one")
    return found[0]


def gate_script() -> str:
    lines = [line for line in comment_step()["run"].splitlines()
             if not line.strip().startswith("git submodule")]
    return "\n".join(lines).replace("external/Kinetra/tools/", f"{KINETRA_TOOLS}/")


def git(repo: Path, *args: str) -> str:
    env = dict(os.environ, GIT_AUTHOR_NAME="t", GIT_AUTHOR_EMAIL="t@t", GIT_COMMITTER_NAME="t",
               GIT_COMMITTER_EMAIL="t@t", GIT_CONFIG_GLOBAL=os.devnull, GIT_CONFIG_NOSYSTEM="1")
    done = subprocess.run(["git", "-C", str(repo), *args], env=env, capture_output=True,
                          text=True, check=True)
    return done.stdout.strip()


def write(repo: Path, path: str, text: str) -> None:
    target = repo / path
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(text, encoding="utf-8")


def commit(repo: Path, files: dict[str, str], message: str) -> str:
    for path, text in files.items():
        write(repo, path, text)
    git(repo, "add", "-A")
    git(repo, "commit", "-q", "-m", message)
    return git(repo, "rev-parse", "HEAD")


CLEAN_CPP = "#include <vector>\n\nint lab_value() {\n    return 1;\n}\n"
OLD_CPP = "// an old comment that main already holds\nint old_value() {\n    return 2;\n}\n"


@NEEDS_YAML
@NEEDS_KINETRA
class CommentGateTests(unittest.TestCase):
    def setUp(self) -> None:
        self._dir = tempfile.TemporaryDirectory()
        self.repo = Path(self._dir.name)
        git(self.repo, "init", "-q", "-b", "main")
        commit(self.repo, {"labs/demo/src/application.cpp": CLEAN_CPP}, "main")

    def tearDown(self) -> None:
        self._dir.cleanup()

    def pull_request(self, head_files: dict[str, str],
                     main_moves_on: dict[str, str] | None = None) -> subprocess.CompletedProcess:
        git(self.repo, "checkout", "-q", "-b", "head")
        commit(self.repo, head_files, "pull request")
        git(self.repo, "checkout", "-q", "main")
        if main_moves_on:
            commit(self.repo, main_moves_on, "main after the fork")
        git(self.repo, "merge", "-q", "--no-ff", "--no-edit", "head")
        return self.run_gate()

    def run_gate(self) -> subprocess.CompletedProcess:
        return subprocess.run(["bash", "-e", "-c", gate_script()], cwd=self.repo,
                              capture_output=True, text=True, check=False)

    def test_the_step_runs_on_every_run_that_is_not_cancelled(self) -> None:
        self.assertEqual(comment_step().get("if"), "${{ !cancelled() }}")

    def test_the_step_initialises_the_submodule_it_runs_from(self) -> None:
        run = comment_step()["run"]
        self.assertIn("git submodule update --init external/Kinetra", run)
        self.assertLess(run.index("git submodule update"), run.index("check_comments.py"))

    def test_a_comment_the_pull_request_adds_to_cpp_fails_and_is_named(self) -> None:
        done = self.pull_request({"labs/demo/src/application.cpp":
                                  CLEAN_CPP + "// probe\nint probe() { return 3; }\n"})
        self.assertNotEqual(done.returncode, 0, done.stdout + done.stderr)
        self.assertIn("labs/demo/src/application.cpp:6:", done.stdout)

    def test_a_doc_comment_on_a_header_fails(self) -> None:
        done = self.pull_request({"labs/evo/src/genome.h":
                                  "#pragma once\n\n/// The genome.\nstruct Genome {};\n"})
        self.assertNotEqual(done.returncode, 0, done.stdout + done.stderr)
        self.assertIn("labs/evo/src/genome.h:3:", done.stdout)

    def test_a_comment_in_a_lab_workflow_fails(self) -> None:
        done = self.pull_request({".github/workflows/extra.yml":
                                  "name: Extra\n# why\non: push\njobs: {}\n"})
        self.assertNotEqual(done.returncode, 0, done.stdout + done.stderr)
        self.assertIn(".github/workflows/extra.yml:2:", done.stdout)

    def test_a_comment_in_a_cmake_file_fails(self) -> None:
        done = self.pull_request({"labs/demo/CMakeLists.txt":
                                  "# the demo\nadd_library(demo INTERFACE)\n"})
        self.assertNotEqual(done.returncode, 0, done.stdout + done.stderr)
        self.assertIn("labs/demo/CMakeLists.txt:1:", done.stdout)

    def test_a_comment_free_pull_request_passes(self) -> None:
        done = self.pull_request({"labs/demo/src/application.cpp":
                                  CLEAN_CPP + "int more() { return 4; }\n"})
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)

    def test_the_whole_tree_is_checked_not_only_the_added_lines(self) -> None:
        done = self.pull_request(
            {"labs/demo/src/application.cpp": CLEAN_CPP + "int more() { return 4; }\n"},
            main_moves_on={"labs/demo/src/old.cpp": OLD_CPP})
        self.assertNotEqual(done.returncode, 0, done.stdout + done.stderr)
        self.assertIn("labs/demo/src/old.cpp:", done.stdout)

    def test_the_step_checks_the_whole_tree(self) -> None:
        self.assertNotIn("--base", comment_step()["run"])

    def test_a_push_to_main_checks_the_pushed_commit(self) -> None:
        commit(self.repo, {"tools/ci/extra.py": "import sys\n# a reason\nprint(sys.argv)\n"},
               "push")
        done = self.run_gate()
        self.assertNotEqual(done.returncode, 0, done.stdout + done.stderr)
        self.assertIn("tools/ci/extra.py:2:", done.stdout)

    def test_a_bare_nolint_directive_passes(self) -> None:
        done = self.pull_request({"labs/i4sim/tests/fuzz.cpp":
                                  "void probe() {\n    try {\n        throw 1;\n"
                                  "        // NOLINTNEXTLINE(bugprone-empty-catch)\n"
                                  "    } catch (int) {\n    }\n}\n"})
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)

    def test_a_nolint_directive_with_a_reason_fails(self) -> None:
        done = self.pull_request({"labs/i4sim/tests/fuzz.cpp":
                                  "// NOLINTNEXTLINE(bugprone-empty-catch): the expected outcome.\n"
                                  "int probe() { return 0; }\n"})
        self.assertNotEqual(done.returncode, 0, done.stdout + done.stderr)
        self.assertIn("labs/i4sim/tests/fuzz.cpp:1:", done.stdout)

    def test_slashes_and_hashes_inside_strings_pass(self) -> None:
        done = self.pull_request({
            "labs/demo/src/link.cpp":
                'const char* link() {\n    return "https://example.org/#top /* no */";\n}\n',
            "tools/ci/link.py": 'URL = "https://example.org/#top"\nprint(URL)\n',
            "tools/ci/link.sh": '#!/usr/bin/env bash\nname="a#b"\necho "${name#a}" "#x"\n',
            "tools/web/link.mjs": 'const url = "https://example.org/";\nconsole.log(url);\n'})
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)

    def test_a_shebang_and_a_bare_shellcheck_directive_pass(self) -> None:
        done = self.pull_request({"tools/ci/run.sh":
                                  "#!/usr/bin/env bash\n# shellcheck disable=SC2086\necho $1\n"})
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)

    def test_a_bare_noqa_passes_and_a_noqa_with_a_reason_fails(self) -> None:
        bare = self.pull_request({"tools/ci/a.py": "import os\nimport sys  # noqa: E402\n"})
        self.assertEqual(bare.returncode, 0, bare.stdout + bare.stderr)
        git(self.repo, "branch", "-D", "head")
        reason = self.pull_request({"tools/ci/b.py":
                                    "import os\nimport sys  # noqa: E402  the path first\n"})
        self.assertNotEqual(reason.returncode, 0, reason.stdout + reason.stderr)
        self.assertIn("tools/ci/b.py:2:", reason.stdout)

    def test_a_module_docstring_shown_as_help_passes(self) -> None:
        done = self.pull_request({"tools/ci/helpful.py":
                                  '"""Prints its help."""\n\nimport argparse\n\n'
                                  "argparse.ArgumentParser(description=__doc__).parse_args()\n"})
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)

    def test_a_module_docstring_no_code_shows_fails(self) -> None:
        done = self.pull_request({"tools/ci/silent.py": '"""Says nothing."""\n\nprint(1)\n'})
        self.assertNotEqual(done.returncode, 0, done.stdout + done.stderr)
        self.assertIn("tools/ci/silent.py:1:", done.stdout)

    def test_a_function_docstring_fails(self) -> None:
        done = self.pull_request({"tools/ci/f.py":
                                  'def f() -> int:\n    """Returns one."""\n    return 1\n'})
        self.assertNotEqual(done.returncode, 0, done.stdout + done.stderr)
        self.assertIn("tools/ci/f.py:2:", done.stdout)

    def test_a_config_file_keeps_its_comments(self) -> None:
        done = self.pull_request({".clang-tidy": "# why these checks\nChecks: >\n  bugprone-*\n"})
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)


class LabTreeTests(unittest.TestCase):
    def test_every_lab_program_that_shows_its_docstring_as_help_has_one(self) -> None:
        tracked = subprocess.run(["git", "-C", str(ROOT), "ls-files", "*.py"], capture_output=True,
                                 text=True, check=True).stdout.split()
        missing = []
        for path in tracked:
            tree = ast.parse((ROOT / path).read_text(encoding="utf-8"))
            reads_doc = any(isinstance(node, ast.Name) and node.id == "__doc__"
                            for node in ast.walk(tree))
            if reads_doc and not ast.get_docstring(tree):
                missing.append(path)
        self.assertGreater(len(tracked), 0)
        self.assertEqual(missing, [])


if __name__ == "__main__":
    unittest.main()
