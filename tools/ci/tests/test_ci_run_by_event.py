from __future__ import annotations

import functools
import itertools
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import windows_watch

try:
    import yaml
except ImportError:
    yaml = None

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "external" / "Kinetra" / "tools" / "tests"))

from test_ci_concurrency import Expression, render, truthy

CI = ROOT / ".github" / "workflows" / "ci.yml"
HEAVY = ("linux", "windows", "web")
STATUS_FUNCTION = re.compile(r"\b(always|cancelled|failure|success)\(\)")
NEEDS_YAML = unittest.skipIf(yaml is None, "python3-yaml is not installed")


@functools.lru_cache(maxsize=1)
def workflow() -> dict:
    return yaml.safe_load(CI.read_text(encoding="utf-8"))


def pull(base: str, head: str, run_id: str = "1") -> dict:
    return {"event_name": "pull_request", "ref": "refs/pull/7/merge", "run_id": run_id, "repository": "o/r",
            "event": {"pull_request": {"base": {"ref": base, "sha": "base"},
                                       "head": {"ref": head, "sha": "head", "repo": {"full_name": "o/r"}}}}}


def push(branch: str, run_id: str = "1") -> dict:
    return {"event_name": "push", "ref": f"refs/heads/{branch}", "run_id": run_id, "repository": "o/r",
            "event": {"before": "before"}}


def by_hand(branch: str) -> dict:
    return {"event_name": "workflow_dispatch", "ref": f"refs/heads/{branch}", "run_id": "1", "repository": "o/r",
            "event": {}}


INTO_MAIN = pull("main", "feat/x")
TRAIN_INTO_MAIN = pull("main", "integration/x")
STEP = pull("integration/x", "feat/x")
TRAIN = push("integration/x")
MAIN = push("main")
EVENTS = {"a pull request": INTO_MAIN, "a train's pull request": TRAIN_INTO_MAIN, "a train step": STEP,
          "a push to a train": TRAIN, "a push to main": MAIN, "a run by hand": by_hand("feat/x"),
          "a run by hand of a train": by_hand("integration/x")}


def context(github: dict, **more: object) -> dict:
    return {"github": github, "functions": {"always": True, "cancelled": False, "failure": True, "success": True,
                                            "hashfiles": "x"}, **more}


def holds(condition: str, **given: object) -> bool:
    return truthy(Expression(condition.strip().removeprefix("${{").removesuffix("}}"), context(**given)).value())


def entries(job: dict, github: dict) -> list[dict]:
    axes = {}
    for name, values in job.get("strategy", {}).get("matrix", {}).items():
        if isinstance(values, str):
            inner = re.fullmatch(r"\$\{\{ fromJSON\((.*)\) \}\}", values)
            values = json.loads(Expression(inner[1], context(github)).value())
        axes[name] = values
    return [dict(zip(axes, chosen)) for chosen in itertools.product(*axes.values())]


def needs_of(changes: str, outputs: dict, results: dict) -> dict:
    declared = dict.fromkeys(workflow()["jobs"]["changes"]["outputs"], "")
    return {"changes": {"result": changes, "outputs": declared | outputs},
            **{job: {"result": results.get(job, "skipped")} for job in (*HEAVY, "train")}}


def jobs_that_run(github: dict, changes: str, outputs: dict) -> list[str]:
    ran = set()
    needs = needs_of(changes, outputs, {})
    for name, job in workflow()["jobs"].items():
        condition = str(job.get("if", "success()"))
        waits_for_success = not STATUS_FUNCTION.search(condition) or "success()" in condition
        if name in ("changes", "checks") or waits_for_success and changes != "success":
            continue
        if holds(condition, github=github, needs=needs):
            ran.add(name)
    return sorted(ran)


def gate(github: dict, changes: str, outputs: dict, results: dict) -> bool:
    step = workflow()["jobs"]["checks"]["steps"][0]
    needs = needs_of(changes, outputs, results)
    told = {name: render(value, context(github, needs=needs)) for name, value in step["env"].items()}
    done = subprocess.run(["bash", "-e", "-c", step["run"]], env={**os.environ, **told}, capture_output=True, check=False)
    return done.returncode == 0


@NEEDS_YAML
class TheGateAndTheJobsOfEachEventTests(unittest.TestCase):
    OUTCOMES = (("success", {"skip_build": "false"}), ("success", {"skip_build": "true"}), ("success", {}),
                ("success", {"skip_build": "false", "train_run": "42"}),
                ("failure", {}), ("failure", {"skip_build": "false", "train_run": "42"}), ("cancelled", {}))

    def test_the_gate_passes_when_all_that_ran_passed_and_fails_when_any_one_did_not(self) -> None:
        for (event, github), (changes, outputs) in itertools.product(EVENTS.items(), self.OUTCOMES):
            ran = [job for job in jobs_that_run(github, changes, outputs) if job != "bench"]
            green = dict.fromkeys(ran, "success")
            with self.subTest(event=event, changes=changes, outputs=outputs, ran=ran):
                self.assertEqual(gate(github, changes, outputs, green), changes == "success")
                for job, result in itertools.product(ran, ("failure", "cancelled", "skipped")):
                    self.assertFalse(gate(github, changes, outputs, green | {job: result}), (job, result))

    def test_nothing_reaches_main_without_a_build_or_the_run_of_its_train(self) -> None:
        for event in ("a pull request", "a train's pull request", "a push to main", "a push to a train"):
            with self.subTest(event=event):
                self.assertLessEqual(set(HEAVY), set(jobs_that_run(EVENTS[event], "success", {"skip_build": "false"})))
                self.assertLessEqual(set(HEAVY), set(jobs_that_run(EVENTS[event], "success", {})))
        self.assertEqual(jobs_that_run(TRAIN_INTO_MAIN, "success", {"skip_build": "false", "train_run": "42"}), ["train"])

    def test_every_step_merged_into_a_train_keeps_its_own_run(self) -> None:
        concurrency = workflow()["concurrency"]
        self.assertIs(concurrency["cancel-in-progress"], True)

        def group(github: dict) -> str:
            return render(concurrency["group"], context(github))

        self.assertNotEqual(group(push("integration/x", "1")), group(push("integration/x", "2")))
        self.assertNotEqual(group(push("integration/x", "1")), group(pull("main", "integration/x", "2")))
        self.assertEqual(group(pull("main", "integration/x", "1")), group(pull("main", "integration/x", "2")))

    def test_a_slow_quick_test_fails_a_train_as_it_fails_a_pull_request(self) -> None:
        step = next(s for s in workflow()["jobs"]["linux"]["steps"] if "quick_budget.py" in s.get("run", ""))
        warns = {event: "--slow-only-warns" in render(step["run"], context(github, matrix={"check": "build-1"}))
                 for event, github in EVENTS.items()}
        self.assertEqual({event for event, only in warns.items() if only},
                         {"a push to main", "a run by hand", "a run by hand of a train"})


@NEEDS_YAML
class TheEntriesOfARunTests(unittest.TestCase):
    def test_every_step_that_names_an_entry_runs_in_one(self) -> None:
        seen = 0
        for name, job in workflow()["jobs"].items():
            for step in job["steps"]:
                condition = str(step.get("if", ""))
                if "matrix." not in condition:
                    continue
                seen += 1
                with self.subTest(job=name, step=step["name"]):
                    self.assertTrue([e for e in entries(job, MAIN) if holds(condition, github=MAIN, matrix=e)])
                    for axis, value in re.findall(r"matrix\.(\w+) [!=]= '?([\w-]+)'?", condition):
                        self.assertIn(value, {str(e[axis]) for e in entries(job, MAIN)})
        self.assertGreater(seen, 10)

    def test_no_two_entries_upload_an_artifact_of_one_name(self) -> None:
        for event, github in EVENTS.items():
            names: Counter = Counter()
            for job in workflow()["jobs"].values():
                for step, entry in itertools.product(job["steps"], entries(job, github)):
                    if (str(step.get("uses", "")).startswith("actions/upload-artifact@")
                            and holds(str(step.get("if", "always()")), github=github, matrix=entry)):
                        names[render(step["with"]["name"], context(github, matrix=entry))] += 1
            with self.subTest(event=event):
                self.assertGreater(len(names), 1)
                self.assertEqual([name for name, times in names.items() if times > 1], [])

    def test_the_watch_of_main_tells_every_part_of_a_build_apart(self) -> None:
        jobs = workflow()["jobs"]
        names = [render(jobs[job]["name"], context(MAIN, matrix=entry))
                 for job in ("linux", "windows") for entry in entries(jobs[job], MAIN)]
        self.assertEqual(len(set(names)), len(names))
        green = [{"name": name, "conclusion": "success"} for name in names]
        self.assertEqual(windows_watch.main_state(green), "green")
        for name in names:
            with self.subTest(name=name):
                self.assertTrue(windows_watch.is_build({"name": name}))
                red = [dict(job, conclusion="failure") if job["name"] == name else job for job in green]
                self.assertEqual([failed for failed, _ in windows_watch.failures(red)], [name])
        for job in ("linux", "windows"):
            self.assertFalse(windows_watch.is_build({"name": jobs[job]["name"], "conclusion": "skipped"}))

    @unittest.skipIf(shutil.which("ctest") is None or shutil.which("cmake") is None, "CMake is not installed")
    def test_long_tests_that_stand_together_are_shared_and_find_their_preparation_in_every_part(self) -> None:
        cmake = Path(shutil.which("cmake") or "cmake").as_posix()
        lines = [f'add_test(unit_{i} "{cmake}" -E true)\n' for i in range(4)]
        lines.append(f'add_test(folder "{cmake}" -E touch folder)\nset_tests_properties(folder PROPERTIES FIXTURES_SETUP folder)\n')
        lines += [f'add_test(long_{i} "{cmake}" -E cat folder)\n'
                  f'set_tests_properties(long_{i} PROPERTIES FIXTURES_REQUIRED folder)\n' for i in range(12)]
        lines += [f'add_test(last_{i} "{cmake}" -E true)\n' for i in range(3)]
        stubs = 'cmake() { :; }\nctest() { shift 2; command ctest --test-dir "$PWD" "$@"; }\n'
        for name, command in (("linux", "ctest --preset ci "), ("windows", "ctest --preset windows-native ")):
            job = workflow()["jobs"][name]
            step = next(s for s in job["steps"] if command in s.get("run", ""))
            shares = []
            for entry in entries(job, INTO_MAIN):
                if entry.get("msystem") == "CLANG64" or not holds(step.get("if", "always()"), github=INTO_MAIN, matrix=entry):
                    continue
                with self.subTest(job=name, entry=entry), tempfile.TemporaryDirectory() as folder:
                    (Path(folder) / "CTestTestfile.cmake").write_text("".join(lines), encoding="utf-8")
                    done = subprocess.run(["bash", "-e", "-c", stubs + render(step["run"], context(INTO_MAIN, matrix=entry))],
                                          cwd=folder, capture_output=True, text=True, check=False)
                    self.assertEqual(done.returncode, 0, done.stdout + done.stderr)
                    shares.append(len(re.findall(r" long_\d+ \.+ +Passed", done.stdout)))
            with self.subTest(job=name, shares=shares):
                self.assertGreater(len(shares), 1)
                self.assertEqual(sum(shares), 12)
                self.assertLessEqual(max(shares) - min(shares), 1)


@NEEDS_YAML
class ATrainInItsRepositoryTests(unittest.TestCase):
    def setUp(self) -> None:
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.folder = Path(temporary.name)
        self.root = self.folder / "lab"
        self.git("init", "-q", "-b", "main", str(self.root), cwd=self.folder)
        self.commit("tools/release/needs_build.sh", (ROOT / "tools/release/needs_build.sh").read_text(encoding="utf-8"))
        self.commit(".github/workflows/ci.yml", "a\n")
        self.git("update-ref", "refs/remotes/origin/main", "HEAD")
        self.git("switch", "-q", "-c", "integration/x")

    def git(self, *args: str, cwd: Path | None = None) -> str:
        return subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.com", *args],
                              cwd=cwd or self.root, check=True, capture_output=True, text=True).stdout.strip()

    def commit(self, path: str, text: str) -> str:
        (self.root / path).parent.mkdir(parents=True, exist_ok=True)
        (self.root / path).write_text(text, encoding="utf-8")
        self.git("add", path)
        self.git("commit", "-q", "-m", path)
        return self.git("rev-parse", "HEAD")

    def main_moves_on(self, path: str) -> None:
        self.git("switch", "-q", "main")
        self.commit(path, "main\n")
        self.git("update-ref", "refs/remotes/origin/main", "HEAD")
        self.git("switch", "-q", "integration/x")

    def outputs_of(self, step: dict, github: dict, **given: str) -> dict:
        written = self.folder / "output"
        written.write_text("", encoding="utf-8")
        told = {name: render(value, context(github)) for name, value in step["env"].items()} | given
        done = subprocess.run(["bash", "-e", "-c", step["run"]], cwd=self.root, capture_output=True, text=True,
                              env={**os.environ, "GITHUB_OUTPUT": str(written), "RUNNER_TEMP": str(self.folder), **told},
                              check=False)
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)
        return dict(line.split("=", 1) for line in written.read_text(encoding="utf-8").splitlines())

    def decided(self) -> dict:
        step = next(s for s in workflow()["jobs"]["changes"]["steps"] if s.get("id") == "decide")
        return self.outputs_of(step, TRAIN, HEAD=self.git("rev-parse", "HEAD"))

    def test_a_docs_step_after_a_code_step_is_built_and_a_train_of_docs_is_not(self) -> None:
        self.commit("docs/a.md", "a\n")
        self.assertEqual(self.decided()["skip_build"], "true")
        self.commit("labs/a.cpp", "a\n")
        self.commit("docs/b.md", "b\n")
        self.assertEqual(self.decided()["skip_build"], "false")

    def test_a_train_that_changed_ci_in_any_step_is_known_and_a_change_of_main_is_not_taken_for_its_own(self) -> None:
        self.commit("labs/a.cpp", "a\n")
        self.commit(".github/workflows/other-ci.yml", "a\n")
        self.main_moves_on(".github/workflows/ci.yml")
        self.assertEqual(self.decided()["own_gate"], "false")
        self.commit(".github/workflows/ci.yml", "b\n")
        self.commit("labs/b.cpp", "b\n")
        self.assertEqual(self.decided()["own_gate"], "true")

    def found(self, kinetra: bool = True) -> dict:
        server = self.folder / "server"
        if kinetra:
            tools = server / "SMB-M87" / "Kinetra" / "tools"
            tools.mkdir(parents=True)
            (tools / "train_run.py").write_text(
                "import os, sys\nopen(os.environ['GITHUB_OUTPUT'], 'a').write('train_run=' + ' '.join(sys.argv[1:]) + '\\n')\n",
                encoding="utf-8")
            self.git("init", "-q", "-b", "main", cwd=tools.parent)
            self.git("add", "-A", cwd=tools.parent)
            self.git("commit", "-q", "-m", "tool", cwd=tools.parent)
        head = self.git("rev-parse", "HEAD")
        self.git("switch", "-q", "--detach", "origin/main")
        self.git("merge", "-q", "--no-ff", "-m", "merge", head)
        step = next(s for s in workflow()["jobs"]["changes"]["steps"] if s.get("id") == "train")
        return self.outputs_of(step, TRAIN_INTO_MAIN, HEAD=head, GITHUB_TOKEN="", GITHUB_REPOSITORY="o/r",
                               GITHUB_SERVER_URL=server.as_uri())

    def test_a_train_that_holds_all_of_main_asks_for_the_run_of_its_own_head(self) -> None:
        head = self.commit("labs/a.cpp", "a\n")
        self.assertEqual(self.found(), {"train_run": f"find --repo o/r --branch integration/x --sha {head}"})

    def test_a_train_builds_when_main_holds_more_than_its_branch(self) -> None:
        self.commit("labs/a.cpp", "a\n")
        self.main_moves_on("labs/main.cpp")
        self.assertEqual(self.found(), {})

    def test_a_train_builds_when_kinetra_cannot_be_read(self) -> None:
        self.commit("labs/a.cpp", "a\n")
        self.assertEqual(self.found(kinetra=False), {})


if __name__ == "__main__":
    unittest.main()
