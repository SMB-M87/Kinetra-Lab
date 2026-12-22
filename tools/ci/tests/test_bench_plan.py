from __future__ import annotations

import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

try:
    import yaml

    HAVE_YAML = True
except ImportError:
    HAVE_YAML = False

WORKFLOW = Path(__file__).resolve().parents[3] / ".github" / "workflows" / "bench.yml"
SCRIPT = Path(__file__).resolve().parents[1] / "bench_plan.py"
GUARANTEE = "labs/i4sim/experiments/guarantee.json"
DEMO = "labs/demo/experiments/guarantee.json"


class BenchPlan(unittest.TestCase):
    def setUp(self) -> None:
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        for file in (GUARANTEE, DEMO):
            (self.root / file).parent.mkdir(parents=True)
            (self.root / file).write_text("{}")

    def run_plan(self, text: str = "", message: str = "") -> subprocess.CompletedProcess:
        return subprocess.run(
            [sys.executable, "-B", str(SCRIPT)],
            cwd=self.root,
            env={**os.environ, "INPUT": text, "MESSAGE": message},
            capture_output=True,
            text=True,
        )

    def jobs(self, **asked: str) -> list[dict[str, str]]:
        result = self.run_plan(**asked)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.count("\n"), 1)
        return json.loads(result.stdout.removeprefix("jobs="))

    def refused(self, reason: str, **asked: str) -> None:
        result = self.run_plan(**asked)
        self.assertEqual(result.returncode, 1)
        self.assertEqual(result.stdout, "")
        self.assertIn(reason, result.stderr)

    def test_each_bench_line_of_the_commit_message_is_a_job(self) -> None:
        message = f"test: measure\n\nWhy.\n\nBench: {GUARANTEE} --seed 1 --seed 2\nBench: {DEMO}\nCo-Authored-By: a <b@c>"
        self.assertEqual(
            self.jobs(message=message),
            [
                {"name": "1-i4sim-guarantee", "file": GUARANTEE, "filters": "--seed 1 --seed 2"},
                {"name": "2-demo-guarantee", "file": DEMO, "filters": ""},
            ],
        )

    def test_the_same_file_twice_gives_two_names(self) -> None:
        jobs = self.jobs(text=f"{GUARANTEE} --scenario 1680x960+; {GUARANTEE} --variant guaranteed-200")
        self.assertEqual([job["name"] for job in jobs], ["1-i4sim-guarantee", "2-i4sim-guarantee"])
        self.assertEqual(jobs[0]["filters"], "--scenario 1680x960+")

    def test_a_manual_start_wins_over_the_commit_message(self) -> None:
        jobs = self.jobs(text=DEMO, message=f"Bench: {GUARANTEE}")
        self.assertEqual([job["file"] for job in jobs], [DEMO])

    def test_nothing_named_is_refused(self) -> None:
        self.refused("no experiment named", message="test: measure")
        self.refused("no experiment named", text=" ; ", message="")

    def test_a_missing_or_outside_file_is_refused(self) -> None:
        self.refused("no such file", text="labs/i4sim/experiments/absent.json")
        self.refused("not an experiment file", text="labs/i4sim/experiments/../../../x.json")
        self.refused("not an experiment file", text="/etc/passwd")

    def test_filters_are_checked(self) -> None:
        self.refused("every filter needs a value", text=f"{GUARANTEE} --seed")
        self.refused("unknown filter", text=f"{GUARANTEE} --output x")
        self.refused("not a valid value", text=f"{GUARANTEE} --seed one")
        self.refused("not a valid value", text=f"{GUARANTEE} --variant $(id)")
        self.refused("not a valid value", text=f"{GUARANTEE} --variant --seed")


@unittest.skipUnless(HAVE_YAML, "PyYAML is not installed")
class ExitCodes(unittest.TestCase):
    def run_experiment(self, code: int) -> subprocess.CompletedProcess:
        steps = yaml.safe_load(WORKFLOW.read_text())["jobs"]["run"]["steps"]
        script = next(step["run"] for step in steps if step.get("name") == "Run the experiment")
        with tempfile.TemporaryDirectory() as folder:
            program = Path(folder) / "build-headless" / "kinetra_bench"
            program.parent.mkdir()
            program.write_text(f'#!/bin/bash\necho "$@"\nexit {code}\n')
            program.chmod(0o755)
            return subprocess.run(
                ["bash", "--noprofile", "--norc", "-eo", "pipefail", "-c", script],
                cwd=folder,
                env={**os.environ, "EXPERIMENT": GUARANTEE, "FILTERS": "--seed 1 --seed 2", "OUT": "out"},
                capture_output=True,
                text=True,
            )

    def test_a_verdict_keeps_the_job_green_and_an_error_does_not(self) -> None:
        for code, job, warnings in ((0, 0, 0), (1, 0, 1), (3, 0, 1), (2, 2, 0), (139, 139, 0)):
            with self.subTest(code=code):
                result = self.run_experiment(code)
                self.assertEqual(result.returncode, job, result.stderr)
                self.assertEqual(result.stdout.count("::warning"), warnings)

    def test_the_filters_reach_the_program_as_separate_words(self) -> None:
        self.assertIn(f"run {GUARANTEE} --seed 1 --seed 2 --jobs", self.run_experiment(0).stdout)


if __name__ == "__main__":
    unittest.main()
