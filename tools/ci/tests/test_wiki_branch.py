from __future__ import annotations

import os
import re
import stat
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from test_pages_publication import Context, evaluate, load, push_context, triggered, workflow_run_context, yaml

ROOT = Path(__file__).resolve().parents[3]
WORKFLOWS = ROOT / ".github" / "workflows"
PUBLISH = ROOT / "external" / "Kinetra" / "tools" / "wiki_publish.py"
NEEDS_YAML = unittest.skipIf(yaml is None, "python3-yaml is not installed")
NEEDS_ENGINE = unittest.skipUnless(PUBLISH.is_file(), "external/Kinetra is not checked out")


def wiki_branch() -> str:
    done = subprocess.run([sys.executable, "-B", str(PUBLISH), "branch"], capture_output=True, text=True, check=True)
    return done.stdout.strip()


def docs_steps() -> list[tuple[str, int, dict]]:
    found = []
    for job_name, job in load(WORKFLOWS / "ci.yml")["jobs"].items():
        for index, step in enumerate(job.get("steps", [])):
            if str(step.get("name", "")).startswith("Documentation links"):
                found.append((job_name, index, step))
    return found


def value(expression: str, context: Context) -> str:
    body = re.fullmatch(r"\$\{\{\s*github\.event_name == '(\w+)' && '(\w*)' \|\| '(\w*)'\s*\}\}", expression.strip())
    if body is None:
        raise AssertionError(f"the test does not know this expression: {expression}")
    event, then, otherwise = body.groups()
    return then if context.get("github.event_name") == event else otherwise


@NEEDS_YAML
@NEEDS_ENGINE
class WikiHistoryFollowsTheWikiBranch(unittest.TestCase):
    def setUp(self) -> None:
        self.data = load(WORKFLOWS / "wiki-history.yml")
        self.job = self.data["jobs"]["move"]

    def runs(self, context: Context) -> bool:
        return evaluate(str(self.job.get("if", "success()")), context, True, False)

    def checkout_ref(self, context: Context) -> str:
        step = next(s for s in self.job["steps"] if str(s.get("uses", "")).startswith("actions/checkout@"))
        return value(str(step["with"]["ref"]), context)

    def test_it_waits_for_the_docs_check_that_the_wiki_branch_carries(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            subprocess.run([sys.executable, "-B", str(PUBLISH), "export", "--repo", "SMB-M87/Kinetra-Lab",
                            "--root", str(ROOT), folder], capture_output=True, text=True, check=True)
            exported = [load(path) for path in Path(folder, ".github", "workflows").glob("*.yml")]
        names = {data["name"] for data in exported}
        trigger = self.data["on"]["workflow_run"]
        self.assertEqual(trigger["types"], ["completed"])
        self.assertTrue(set(trigger["workflows"]) <= names, (trigger["workflows"], names))
        self.assertEqual(trigger["branches"], [wiki_branch()])

    def test_a_green_docs_check_of_a_push_to_the_wiki_branch_publishes_from_main(self) -> None:
        context = workflow_run_context(event="push", branch=wiki_branch(), conclusion="success")
        self.assertTrue(self.runs(context))
        self.assertEqual(self.checkout_ref(context), "main")

    def test_a_failed_docs_check_or_one_of_a_pull_request_publishes_nothing(self) -> None:
        for event, conclusion in [("push", "failure"), ("push", "cancelled"), ("pull_request", "success")]:
            with self.subTest(event=event, conclusion=conclusion):
                context = workflow_run_context(event=event, branch=wiki_branch(), conclusion=conclusion)
                self.assertFalse(self.runs(context))

    def test_a_push_to_main_still_publishes_its_own_commit(self) -> None:
        context = push_context("refs/heads/main")
        self.assertTrue(triggered(self.data, "push", "refs/heads/main"))
        self.assertTrue(self.runs(context))
        self.assertEqual(self.checkout_ref(context), "")


@NEEDS_YAML
@NEEDS_ENGINE
class DocumentationLinksReadBothWikis(unittest.TestCase):
    def setUp(self) -> None:
        self.steps = docs_steps()
        self.bin = tempfile.TemporaryDirectory()
        self.temp = tempfile.TemporaryDirectory()
        self.log = Path(self.bin.name) / "log"

    def tearDown(self) -> None:
        self.bin.cleanup()
        self.temp.cleanup()

    def stub(self, name: str, body: str) -> None:
        path = Path(self.bin.name) / name
        path.write_text(f"#!/bin/bash\necho \"{name} $*\" >> \"{self.log}\"\n{body}\n", encoding="utf-8")
        path.chmod(path.stat().st_mode | stat.S_IEXEC)

    def run_step(self, script: str, has_wiki: bool, docs_exit: int = 0) -> subprocess.CompletedProcess:
        self.log.write_text("", encoding="utf-8")
        self.stub("git", f'if [ "$1" = ls-remote ]; then exit {0 if has_wiki else 2}; fi\nexit 0')
        self.stub("tar", "cat > /dev/null")
        self.stub("python3", f'case "$*" in *"wiki_publish.py branch"*) echo {wiki_branch()};; '
                             f'*check_docs.py*) exit {docs_exit};; esac')
        env = dict(os.environ, PATH=f"{self.bin.name}:{os.environ['PATH']}", RUNNER_TEMP=self.temp.name)
        return subprocess.run(["bash", "-e", "-o", "pipefail", "-c", script], env=env, cwd=self.temp.name,
                              capture_output=True, text=True, check=False)

    def calls(self, tool: str) -> list[str]:
        return [line for line in self.log.read_text(encoding="utf-8").splitlines() if line.startswith(f"{tool} ")]

    def test_both_jobs_check_the_links(self) -> None:
        self.assertEqual(len(self.steps), 2, [job for job, _, _ in self.steps])

    def test_the_lab_wiki_branch_is_fetched_and_the_engine_pages_are_passed(self) -> None:
        for job, _, step in self.steps:
            with self.subTest(job=job):
                done = self.run_step(step["run"], has_wiki=True)
                self.assertEqual(done.returncode, 0, done.stderr)
                branch = wiki_branch()
                self.assertIn(f"git fetch -q --depth 1 origin +{branch}:refs/remotes/origin/{branch}",
                              self.calls("git"))
                self.assertIn(f"git -C external/Kinetra fetch -q --depth 1 origin {branch}", self.calls("git"))
                docs = [c for c in self.calls("python3") if "check_docs.py" in c]
                self.assertEqual(docs, [f"python3 external/Kinetra/tools/check_docs.py --other-pages "
                                        f"{self.temp.name}/kinetra-pages ."])
                self.assertNotIn("::warning", done.stdout)

    def test_an_origin_without_a_wiki_branch_warns_and_still_checks(self) -> None:
        for job, _, step in self.steps:
            with self.subTest(job=job):
                done = self.run_step(step["run"], has_wiki=False)
                self.assertEqual(done.returncode, 0, done.stderr)
                self.assertIn("::warning title=No wiki branch::", done.stdout)
                self.assertFalse(any(":refs/remotes/origin/" in c for c in self.calls("git")))
                self.assertEqual(len([c for c in self.calls("python3") if "check_docs.py" in c]), 1)

    def test_a_broken_link_fails_the_step(self) -> None:
        for job, _, step in self.steps:
            with self.subTest(job=job):
                self.assertNotEqual(self.run_step(step["run"], has_wiki=True, docs_exit=1).returncode, 0)

    def test_the_build_job_fetches_the_wiki_before_any_test_runs(self) -> None:
        job_name, index, _ = next(s for s in self.steps if s[0] == "linux")
        steps = load(WORKFLOWS / "ci.yml")["jobs"][job_name]["steps"]
        first_test = next(i for i, s in enumerate(steps)
                          if re.search(r"\bctest\b|cmake --workflow", str(s.get("run", "")))
                          and "'build-1'" in str(s.get("if", "")))
        self.assertLess(index, first_test)


class NamedFilesExist(unittest.TestCase):
    HISTORICAL = ("tools/capture/shorts/v0_2_0/", "tools/capture/releases/")
    ELSEWHERE = {"docs/workflow.md": "Kinetra's", "docs/agent-map.md": "written at a session's start"}
    PATH = re.compile(r"(?<![\w/.-])((?:\.agents|docs|labs|launcher|tools)/[\w./-]+\.md)\b")

    def test_every_lab_file_a_workflow_or_tool_names_is_on_main(self) -> None:
        sources = sorted(WORKFLOWS.glob("*.yml")) + sorted((ROOT / "tools").rglob("*.py")) + [
            ROOT / ".clang-tidy", ROOT / ".gitignore", ROOT / ".github" / "labeler.yml",
            ROOT / ".github" / "release.yml", ROOT / "tools" / "math_check" / "allowlist.txt",
            ROOT / "tools" / "release" / "web" / "head.html"]
        missing = []
        for source in sources:
            relative = source.relative_to(ROOT).as_posix()
            if not source.is_file() or "/tests/" in relative or relative.startswith(self.HISTORICAL):
                continue
            for number, line in enumerate(source.read_text(encoding="utf-8").splitlines(), 1):
                for path in self.PATH.findall(line):
                    if path not in self.ELSEWHERE and not (ROOT / path).is_file():
                        missing.append(f"{relative}:{number}: {path}")
        self.assertEqual(missing, [])


if __name__ == "__main__":
    unittest.main()
