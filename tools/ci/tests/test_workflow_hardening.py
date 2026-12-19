from __future__ import annotations

import hashlib
import io
import os
import re
import subprocess
import sys
import tarfile
import tempfile
import unittest
from pathlib import Path

try:
    import yaml

    HAVE_YAML = True
except ImportError:
    HAVE_YAML = False

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "external" / "Kinetra" / "tools" / "tests"))

from test_ci_concurrency import Expression

WORKFLOWS = ROOT / ".github" / "workflows"
USES = re.compile(r"^\s*(?:-\s+)?uses:\s+(?P<ref>\S+)(?P<rest>.*)$")
PINNED = re.compile(r"^[\w.-]+/[\w./-]+@[0-9a-f]{40}$")
VERSION = re.compile(r"^\s+#\s*v\d+(?:\.\d+){0,2}$")


def workflow_files() -> list[Path]:
    return sorted(WORKFLOWS.glob("*.yml")) + sorted(WORKFLOWS.glob("*.yaml"))


def load(path: Path) -> dict:
    return yaml.safe_load(path.read_text())


def ci_step(name: str) -> dict:
    for job in load(WORKFLOWS / "ci.yml")["jobs"].values():
        for step in job.get("steps", []):
            if step.get("name") == name:
                return step
    raise AssertionError(f"ci.yml has no step named {name!r}")


def run_step(script: str, cwd: Path, env: dict) -> subprocess.CompletedProcess:
    return subprocess.run(
        ["bash", "--noprofile", "--norc", "-eo", "pipefail", "-c", script],
        cwd=cwd,
        env={**os.environ, **env},
        capture_output=True,
        text=True,
    )


def outputs(path: Path) -> dict:
    pairs = (line.split("=", 1) for line in path.read_text().splitlines() if "=" in line)
    return dict(pairs)


@unittest.skipUnless(HAVE_YAML, "PyYAML is not installed")
class Permissions(unittest.TestCase):
    def test_every_workflow_declares_its_token_permissions(self) -> None:
        for path in workflow_files():
            with self.subTest(workflow=path.name):
                self.assertIn("permissions", load(path))

    def test_no_workflow_grants_write_for_all_its_jobs(self) -> None:
        for path in workflow_files():
            with self.subTest(workflow=path.name):
                granted = load(path).get("permissions", {})
                self.assertIsInstance(granted, dict)
                self.assertEqual([scope for scope, level in granted.items() if level != "read"], [])

    def test_a_workflow_without_rights_grants_them_on_its_jobs(self) -> None:
        for path in workflow_files():
            workflow = load(path)
            if workflow.get("permissions") != {}:
                continue
            with self.subTest(workflow=path.name):
                self.assertTrue(any("permissions" in job for job in workflow["jobs"].values()))


@unittest.skipUnless(HAVE_YAML, "PyYAML is not installed")
class GrantsOnTheJob(unittest.TestCase):
    LEVEL = {"none": 0, "read": 1, "write": 2}

    def test_hardened_jobs_keep_the_rights_their_workflow_granted(self) -> None:
        expected = {
            "alert-mirror.yml": ("mirror", {"contents": "read", "security-events": "read", "issues": "write"}),
            "discussion.yml": ("post", {"contents": "read", "discussions": "write"}),
            "prune-branches.yml": ("prune", {"contents": "write", "pull-requests": "read"}),
            "wiki-history.yml": ("move", {"contents": "write", "pull-requests": "read"}),
        }
        for name, (job, rights) in expected.items():
            with self.subTest(workflow=name):
                workflow = load(WORKFLOWS / name)
                self.assertEqual(workflow["permissions"], {})
                self.assertEqual(workflow["jobs"][job]["permissions"], rights)

    def test_a_caller_grants_every_right_its_reusable_workflow_asks(self) -> None:
        callers = 0
        for path in workflow_files():
            workflow = load(path)
            for name, job in workflow["jobs"].items():
                uses = job.get("uses", "")
                if not uses.startswith("./.github/workflows/"):
                    continue
                callers += 1
                granted = job.get("permissions", workflow.get("permissions", {}))
                called = load(ROOT / uses[2:])
                asked = [called.get("permissions", {})] + [j.get("permissions", {}) for j in called["jobs"].values()]
                for rights in asked:
                    for scope, level in rights.items():
                        with self.subTest(caller=f"{path.name}:{name}", scope=scope):
                            self.assertGreaterEqual(self.LEVEL[granted.get(scope, "none")], self.LEVEL[level])
        self.assertGreater(callers, 0)


class PinnedActions(unittest.TestCase):
    def test_actions_outside_github_are_pinned_to_a_commit_with_its_version(self) -> None:
        for path in workflow_files():
            for number, line in enumerate(path.read_text().splitlines(), start=1):
                match = USES.match(line)
                if not match or match["ref"].startswith(("actions/", "github/", "./", "docker://")):
                    continue
                with self.subTest(at=f"{path.name}:{number}"):
                    self.assertRegex(match["ref"], PINNED)
                    self.assertRegex(match["rest"], VERSION)


@unittest.skipUnless(HAVE_YAML, "PyYAML is not installed")
class ActionlintGate(unittest.TestCase):
    def repository(self, root: Path, changed: str) -> tuple[str, str]:
        def git(*args: str) -> str:
            return subprocess.run(["git", *args], cwd=root, check=True, capture_output=True, text=True).stdout.strip()

        git("init", "-q", "-b", "main")
        git("config", "user.email", "t@example.com")
        git("config", "user.name", "t")
        (root / "README.md").write_text("a\n")
        git("add", "README.md")
        git("commit", "-q", "-m", "base")
        base = git("rev-parse", "HEAD")
        target = root / changed
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text("b\n")
        git("add", changed)
        git("commit", "-q", "-m", "change")
        return base, git("rev-parse", "HEAD")

    def decide(self, changed: str, base: str | None = None, prepare=None) -> dict:
        script = ci_step("Decide whether build and tests are needed")["run"]
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            if prepare:
                first, head = prepare(root)
            else:
                first, head = self.repository(root, changed)
            output = root / "github_output"
            output.write_text("")
            result = run_step(script, root, {"BASE": base or first, "HEAD": head, "GITHUB_OUTPUT": str(output)})
            self.assertEqual(result.returncode, 0, result.stderr)
            return outputs(output)

    def runs_actionlint(self, workflows: str) -> bool:
        condition = ci_step("Workflows pass actionlint")["if"]
        context = {"steps": {"decide": {"outputs": {"workflows": workflows}}}}
        return bool(Expression(condition, context).value())

    def test_a_changed_workflow_runs_actionlint(self) -> None:
        found = self.decide(".github/workflows/new.yml")
        self.assertEqual(found.get("workflows"), "true")
        self.assertTrue(self.runs_actionlint(found["workflows"]))

    def test_a_change_outside_the_workflows_skips_actionlint(self) -> None:
        for changed in ("src/a.cpp", ".github/dependabot.yml", "docs/.github/workflows/a.yml"):
            with self.subTest(changed=changed):
                found = self.decide(changed)
                self.assertEqual(found.get("workflows"), "false")
                self.assertFalse(self.runs_actionlint(found["workflows"]))

    def test_an_unknown_change_runs_actionlint(self) -> None:
        found = self.decide("src/a.cpp", base="0" * 40)
        self.assertNotIn("workflows", found)
        self.assertTrue(self.runs_actionlint(""))


    @staticmethod
    def git(root: Path, *args: str) -> str:
        return subprocess.run(["git", *args], cwd=root, check=True, capture_output=True, text=True).stdout.strip()

    def based(self, root: Path) -> str:
        self.git(root, "init", "-q", "-b", "main")
        self.git(root, "config", "user.email", "t@example.com")
        self.git(root, "config", "user.name", "t")
        script = root / "tools" / "release" / "needs_build.sh"
        script.parent.mkdir(parents=True)
        script.write_bytes((ROOT / "tools" / "release" / "needs_build.sh").read_bytes())
        (root / ".github" / "workflows").mkdir(parents=True)
        (root / ".github" / "workflows" / "old.yml").write_text("a\n")
        self.git(root, "add", "-A")
        self.git(root, "commit", "-q", "-m", "base")
        return self.git(root, "rev-parse", "HEAD")

    def test_a_pointer_only_change_that_leaves_early_skips_actionlint(self) -> None:
        def prepare(root: Path) -> tuple[str, str]:
            base = self.based(root)
            self.git(root, "update-index", "--add", "--cacheinfo", f"160000,{base},external/Kinetra")
            self.git(root, "commit", "-q", "-m", "pointer")
            return base, self.git(root, "rev-parse", "HEAD")

        found = self.decide("", prepare=prepare)
        self.assertNotIn("skip_build", found)
        self.assertEqual(found.get("workflows"), "false")

    def test_a_workflow_change_with_the_decision_script_runs_actionlint_and_decides_the_build(self) -> None:
        def prepare(root: Path) -> tuple[str, str]:
            base = self.based(root)
            (root / ".github" / "workflows" / "old.yml").write_text("b\n")
            (root / "README.md").write_text("b\n")
            self.git(root, "add", "-A")
            self.git(root, "commit", "-q", "-m", "change")
            return base, self.git(root, "rev-parse", "HEAD")

        found = self.decide("", prepare=prepare)
        self.assertIn("skip_build", found)
        self.assertEqual(found.get("workflows"), "true")

    def test_a_deleted_workflow_runs_actionlint(self) -> None:
        def prepare(root: Path) -> tuple[str, str]:
            base = self.based(root)
            self.git(root, "rm", "-q", ".github/workflows/old.yml")
            self.git(root, "commit", "-q", "-m", "delete")
            return base, self.git(root, "rev-parse", "HEAD")

        found = self.decide("", prepare=prepare)
        self.assertEqual(found.get("workflows"), "true")


@unittest.skipUnless(HAVE_YAML, "PyYAML is not installed")
class ActionlintDownload(unittest.TestCase):
    def archive(self) -> bytes:
        binary = b"#!/bin/sh\ntouch \"$RUNNER_TEMP/ran\"\n"
        buffer = io.BytesIO()
        with tarfile.open(fileobj=buffer, mode="w:gz") as tar:
            info = tarfile.TarInfo("actionlint")
            info.size = len(binary)
            info.mode = 0o755
            tar.addfile(info, io.BytesIO(binary))
        return buffer.getvalue()

    def run_download(self, pin_this_archive: bool) -> tuple[int, bool, str]:
        step = ci_step("Workflows pass actionlint")
        content = self.archive()
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "archive.tar.gz").write_bytes(content)
            stubs = root / "bin"
            stubs.mkdir()
            curl = stubs / "curl"
            curl.write_text(
                '#!/bin/sh\nwhile [ "$1" != "-o" ]; do shift; done\ncp "$STUB_ARCHIVE" "$2"\n'
            )
            curl.chmod(0o755)
            runner_temp = root / "tmp"
            runner_temp.mkdir()
            env = {
                **{key: str(value) for key, value in step["env"].items()},
                "PATH": f"{stubs}:{os.environ['PATH']}",
                "RUNNER_TEMP": str(runner_temp),
                "STUB_ARCHIVE": str(root / "archive.tar.gz"),
            }
            if pin_this_archive:
                env["ACTIONLINT_SHA256"] = hashlib.sha256(content).hexdigest()
            result = run_step(step["run"], root, env)
            return result.returncode, (runner_temp / "ran").exists(), result.stderr

    def test_an_archive_that_matches_the_pinned_checksum_runs(self) -> None:
        status, ran, stderr = self.run_download(True)
        self.assertEqual(status, 0, stderr)
        self.assertTrue(ran)

    def test_an_archive_with_another_checksum_never_runs(self) -> None:
        status, ran, _ = self.run_download(False)
        self.assertNotEqual(status, 0)
        self.assertFalse(ran)

    def test_the_pinned_checksum_is_a_full_sha256(self) -> None:
        self.assertRegex(ci_step("Workflows pass actionlint")["env"]["ACTIONLINT_SHA256"], r"^[0-9a-f]{64}$")


if __name__ == "__main__":
    unittest.main()
