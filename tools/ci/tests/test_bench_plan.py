from __future__ import annotations

import hashlib
import json
import os
import re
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

ROOT = Path(__file__).resolve().parents[3]
WORKFLOW = Path(__file__).resolve().parents[3] / ".github" / "workflows" / "bench.yml"
SCRIPT = Path(__file__).resolve().parents[1] / "bench_plan.py"
GUARANTEE = "labs/i4sim/experiments/guarantee.json"
DEMO = "labs/demo/experiments/guarantee.json"
MOTION = "labs/demo/experiments/tuning/motion.json"
TUNE_SMOKE = "tools/bench/tests/tune-smoke.json"
TUNING = '{"experiment": "../guarantee.json", "parameters": []}'
TUNING_REPORT = """# Tuning: horizon | clearance

- Search: CMA-ES, 12 generations, 96 evaluations; stopped on its time budget of 17400 s.

## Parameters

| Parameter | Path | Range | Scale | Baseline | Tuned |
| --- | --- | --- | --- | --- | --- |
| horizon | `/motion/horizon` | 0.5 to 3 | logarithmic | 1.5 | 1.047 |
| cells | `/search/cells` | 1 to 9 | linear, integer | (lab's default) | 4 |

## Training

| Scenario | Baseline's worst seed | Value | Share | Tuned's worst seed | Value | Share |
| --- | --- | --- | --- | --- | --- | --- |
| hard | 1 | 6.1 | 1.465 | 1 | 5 | 1.201 |

**Conclusion:** the tuned variant does not pass: it is 5 % short.
"""


class BenchPlan(unittest.TestCase):
    def setUp(self) -> None:
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        for file in (GUARANTEE, DEMO):
            (self.root / file).parent.mkdir(parents=True)
            (self.root / file).write_text('{"lab": "any"}')
        for file in (MOTION, TUNE_SMOKE):
            (self.root / file).parent.mkdir(parents=True)
            (self.root / file).write_text(TUNING)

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
                {
                    "name": "1-i4sim-guarantee",
                    "command": "run",
                    "file": GUARANTEE,
                    "filters": "--seed 1 --seed 2",
                },
                {"name": "2-demo-guarantee", "command": "run", "file": DEMO, "filters": ""},
            ],
        )

    def test_a_tuning_file_is_a_job_that_tunes(self) -> None:
        self.assertEqual(
            self.jobs(message=f"test: tune\n\nBench: {MOTION}\nBench: {TUNE_SMOKE}\nBench: {DEMO} --seed 3\n"),
            [
                {"name": "1-demo-motion", "command": "tune", "file": MOTION, "filters": ""},
                {"name": "2-bench-tune-smoke", "command": "tune", "file": TUNE_SMOKE, "filters": ""},
                {"name": "3-demo-guarantee", "command": "run", "file": DEMO, "filters": "--seed 3"},
            ],
        )

    def test_the_content_and_not_the_folder_decides_between_run_and_tune(self) -> None:
        (self.root / MOTION).write_text('{"lab": "demo"}')
        (self.root / DEMO).write_text(TUNING)
        self.assertEqual(
            [(job["command"], job["filters"]) for job in self.jobs(text=f"{MOTION} --seed 3; {DEMO}")],
            [("run", "--seed 3"), ("tune", "")],
        )

    def test_a_tuning_takes_no_filters(self) -> None:
        self.refused("a tuning takes no filters", text=f"{MOTION} --seed 1")
        self.refused("a tuning takes no filters", text=f"{TUNE_SMOKE} --scenario hard")

    def test_a_file_that_is_neither_experiment_nor_tuning_is_refused(self) -> None:
        for text in ('{"parameters": []}', '{"experiment": "../guarantee.json"}', "[]", '"lab"', "3"):
            with self.subTest(text=text):
                (self.root / MOTION).write_text(text)
                self.refused("no tuning for kinetra_bench tune", text=MOTION)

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
        self.refused("not an experiment file", text="labs/demo/experiments/other/motion.json")
        self.refused("not an experiment file", text="labs/demo/experiments/tuning/../guarantee.json")
        self.refused("not an experiment file", text="tools/bench/tests/violation.json")
        self.refused("not an experiment file", text=f"{TUNE_SMOKE}x")

    def test_a_file_that_kinetra_bench_run_cannot_read_is_refused(self) -> None:
        (self.root / GUARANTEE).write_text('{"experiment": "standard.json"}')
        self.refused("names no lab", text=GUARANTEE)
        (self.root / GUARANTEE).write_text('{"lab": ')
        self.refused("not valid JSON", text=GUARANTEE)

    def test_a_wrapped_request_keeps_its_filters(self) -> None:
        message = f"Bench: {GUARANTEE} --seed 1\n  --seed 2\n--seed 3\nBench: {DEMO}\n\n  --seed 9\n"
        self.assertEqual([job["filters"] for job in self.jobs(message=message)], ["--seed 1 --seed 2 --seed 3", ""])

    def test_the_trailer_counts_in_any_case(self) -> None:
        jobs = self.jobs(message=f"bench: {DEMO}\nBENCH: {GUARANTEE}")
        self.assertEqual([job["file"] for job in jobs], [DEMO, GUARANTEE])

    def test_filters_are_checked(self) -> None:
        self.refused("every filter needs a value", text=f"{GUARANTEE} --seed")
        self.refused("unknown filter", text=f"{GUARANTEE} --output x")
        self.refused("not a valid value", text=f"{GUARANTEE} --seed one")
        self.refused("not a valid value", text=f"{GUARANTEE} --seed 4294967296")
        self.assertEqual(self.jobs(text=f"{GUARANTEE} --seed 4294967295")[0]["filters"], "--seed 4294967295")
        self.refused("not a valid value", text=f"{GUARANTEE} --variant $(id)")
        self.refused("not a valid value", text=f"{GUARANTEE} --variant --seed")

    def test_one_wrong_line_refuses_the_whole_plan(self) -> None:
        self.refused("no such file", message=f"Bench: {GUARANTEE}\nBench: labs/demo/experiments/absent.json")

    def test_a_message_with_windows_line_ends_names_the_same_jobs(self) -> None:
        message = f"test: measure\n\nBench: {GUARANTEE} --seed 1\nBench: {DEMO}\n"
        self.assertEqual(self.jobs(message=message.replace("\n", "\r\n")), self.jobs(message=message))

    def test_a_refusal_is_one_annotation_whatever_the_input_holds(self) -> None:
        result = self.run_plan(text=f"{GUARANTEE} --seed 1\n::warning::planted")
        self.assertEqual(result.returncode, 1)
        lines = result.stderr.splitlines()
        self.assertEqual([line for line in lines if line.startswith("::")], lines[:1])


class EveryExperiment(unittest.TestCase):
    def test_every_scenario_and_variant_of_every_experiment_can_be_named(self) -> None:
        files = sorted(ROOT.glob("labs/*/experiments/*.json"))
        self.assertTrue(files)
        for path in files:
            experiment = json.loads(path.read_text(encoding="utf-8"))
            if "lab" not in experiment:
                continue
            for option, names in (("--scenario", experiment.get("scenarios", [])), ("--variant", experiment.get("variants", {}))):
                file = path.relative_to(ROOT).as_posix()
                filters = " ".join(f"{option} {name}" for name in names)
                with self.subTest(file=file, option=option):
                    result = subprocess.run(
                        [sys.executable, "-B", str(SCRIPT)],
                        cwd=ROOT,
                        env={**os.environ, "INPUT": f"{file} {filters}", "MESSAGE": ""},
                        capture_output=True,
                        text=True,
                    )
                    self.assertEqual(result.returncode, 0, result.stderr)
                    planned = json.loads(result.stdout.removeprefix("jobs="))
                    self.assertEqual([(job["file"], job["filters"]) for job in planned], [(file, filters)])

    def test_every_tuning_file_can_be_named(self) -> None:
        files = [ROOT / TUNE_SMOKE, *ROOT.glob("labs/*/experiments/tuning/*.json"), *ROOT.glob("labs/*/experiments/tune-smoke.json")]
        self.assertGreater(len(files), 1)
        for path in files:
            file = path.relative_to(ROOT).as_posix()
            with self.subTest(file=file):
                result = subprocess.run(
                    [sys.executable, "-B", str(SCRIPT)],
                    cwd=ROOT,
                    env={**os.environ, "INPUT": file, "MESSAGE": ""},
                    capture_output=True,
                    text=True,
                )
                self.assertEqual(result.returncode, 0, result.stderr)
                planned = json.loads(result.stdout.removeprefix("jobs="))
                self.assertEqual([(job["command"], job["file"]) for job in planned], [("tune", file)])


@unittest.skipUnless(HAVE_YAML, "PyYAML is not installed")
class Results(unittest.TestCase):
    def setUp(self) -> None:
        steps = yaml.safe_load(WORKFLOW.read_text())["jobs"]["run"]["steps"]
        self.step = next(step for step in steps if step.get("name") == "Print the results")

    def print_results(self, files: dict[str, str]) -> tuple[str, str]:
        with tempfile.TemporaryDirectory() as folder:
            summary = Path(folder) / "summary.md"
            summary.touch()
            out = Path(folder) / "out"
            out.mkdir()
            for name, text in files.items():
                (out / name).parent.mkdir(exist_ok=True)
                (out / name).write_text(text)
            result = subprocess.run(
                ["bash", "--noprofile", "--norc", "-eo", "pipefail", "-c", self.step["run"]],
                cwd=folder,
                env={**os.environ, "EXPERIMENT": MOTION, "OUT": "out", "GITHUB_STEP_SUMMARY": str(summary)},
                capture_output=True,
                text=True,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            return result.stdout, summary.read_text()

    def test_the_log_holds_each_file_after_its_name_and_the_summary_the_report(self) -> None:
        log, summary = self.print_results({"report.md": "# R\n", "summary.csv": "s,1\n", "runs.csv": "r,2\n"})
        self.assertEqual(log, "=== report.md\n# R\n=== summary.csv\ns,1\n=== runs.csv\nr,2\n")
        self.assertEqual(summary, "# R\n")

    def test_every_lab_prints_its_statistics(self) -> None:
        log, _ = self.print_results({"statistics.csv": "a\n", "floors.csv": "b\n", "runs.csv": "c\n"})
        self.assertEqual(log, "=== statistics.csv\na\n=== floors.csv\nb\n=== runs.csv\nc\n")

    def test_an_experiment_without_a_report_still_prints_its_runs(self) -> None:
        self.assertEqual(self.print_results({"runs.csv": "r,2\n"}), ("=== runs.csv\nr,2\n", ""))

    def test_a_tuning_prints_its_candidates_its_validation_and_the_hash_to_compare(self) -> None:
        log, summary = self.print_results(
            {
                "report.md": TUNING_REPORT,
                "tuning.csv": "generation,candidate\n",
                "tuned.json": "{}\n",
                "validation/report.md": "# V\n",
                "validation/comparison.csv": "c\n",
                "validation/runs.csv": "r\n",
            }
        )
        digest = hashlib.sha256(b"generation,candidate\n").hexdigest()
        self.assertEqual(
            log.rpartition("::notice")[0],
            f"=== report.md\n{TUNING_REPORT}=== tuning.csv\ngeneration,candidate\n=== tuned.json\n{{}}\n"
            "=== validation/report.md\n# V\n=== validation/comparison.csv\nc\n=== validation/runs.csv\nr\n"
            f"=== sha256\n{digest}  tuning.csv\n",
        )
        self.assertEqual(summary, TUNING_REPORT + "# V\n")

    def test_a_tuning_puts_its_values_and_verdict_in_one_notice(self) -> None:
        log, _ = self.print_results({"report.md": TUNING_REPORT, "tuning.csv": "g\n"})
        self.assertEqual(
            [line for line in log.splitlines() if line.startswith("::")],
            [
                f"::notice title=Tuned values of {MOTION}::horizon 1.047 (baseline 1.5), "
                "cells 4 (baseline (lab's default)). The tuned variant does not pass: it is 5 %25 short. "
                "CMA-ES, 12 generations, 96 evaluations; stopped on its time budget of 17400 s."
            ],
        )

    def test_a_tuning_stopped_before_its_report_still_prints_its_candidates(self) -> None:
        log, _ = self.print_results({"tuning.csv": "g\n", "tuned.json": "{}\n"})
        self.assertTrue(log.startswith("=== tuning.csv\ng\n=== tuned.json\n{}\n=== sha256\n"))
        self.assertNotIn("::notice", log)

    def test_the_results_are_printed_after_a_failed_run_too(self) -> None:
        self.assertIn(self.step["if"].strip("${} "), ("!cancelled()", "always()"))


@unittest.skipUnless(HAVE_YAML, "PyYAML is not installed")
class Safety(unittest.TestCase):
    def setUp(self) -> None:
        self.workflow = yaml.safe_load(WORKFLOW.read_text())

    def test_only_a_bench_branch_or_a_person_starts_it(self) -> None:
        triggers = self.workflow[True]
        self.assertEqual(set(triggers), {"push", "workflow_dispatch"})
        self.assertEqual(triggers["push"], {"branches": ["bench/**"]})

    def test_the_token_only_reads(self) -> None:
        self.assertEqual(self.workflow["permissions"], {"contents": "read"})
        for name, job in self.workflow["jobs"].items():
            self.assertNotIn("permissions", job, name)

    def test_no_script_holds_an_expression(self) -> None:
        for job in self.workflow["jobs"].values():
            for step in job["steps"]:
                self.assertNotIn("${{", step.get("run", ""), step.get("name"))


@unittest.skipUnless(HAVE_YAML, "PyYAML is not installed")
class ExitCodes(unittest.TestCase):
    def setUp(self) -> None:
        self.run_job = yaml.safe_load(WORKFLOW.read_text())["jobs"]["run"]
        self.step = next(step for step in self.run_job["steps"] if step.get("name") == "Run the experiment")

    def run_experiment(self, code: int, command: str = "run", file: str = GUARANTEE, filters: str = "--seed 1 --seed 2") -> subprocess.CompletedProcess:
        script = self.step["run"]
        with tempfile.TemporaryDirectory() as folder:
            program = Path(folder) / "build-headless" / "kinetra_bench"
            program.parent.mkdir()
            program.write_text(f'#!/bin/bash\necho "$@"\nexit {code}\n')
            program.chmod(0o755)
            return subprocess.run(
                ["bash", "--noprofile", "--norc", "-eo", "pipefail", "-c", script],
                cwd=folder,
                env={**os.environ, "COMMAND": command, "EXPERIMENT": file, "FILTERS": filters, "OUT": "out"},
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
        self.assertTrue(self.run_experiment(0).stdout.startswith(f"run {GUARANTEE} --seed 1 --seed 2 --jobs"))

    def step_minutes(self) -> dict[str, int]:
        limit = re.fullmatch(r"\$\{\{ matrix\.command == 'tune' && (\d+) \|\| (\d+) \}\}", self.step["timeout-minutes"])
        self.assertIsNotNone(limit, self.step["timeout-minutes"])
        return {"tune": int(limit[1]), "run": int(limit[2])}

    def test_a_tuning_gets_a_budget_that_ends_before_the_step_and_the_job(self) -> None:
        words = self.run_experiment(0, "tune", MOTION, "").stdout.split()
        self.assertEqual(words[:3], ["tune", MOTION, "--budget"])
        self.assertLess(int(words[3]), 60 * self.step_minutes()["tune"])
        others = [step["timeout-minutes"] for step in self.run_job["steps"] if "timeout-minutes" in step and step is not self.step]
        self.assertLess(sum(others) + self.step_minutes()["tune"], self.run_job["timeout-minutes"])

    def test_an_experiment_keeps_the_time_of_the_job(self) -> None:
        self.assertNotIn("--budget", self.run_experiment(0).stdout)
        self.assertGreaterEqual(self.step_minutes()["run"], self.run_job["timeout-minutes"])

    def test_every_value_of_a_job_reaches_the_step(self) -> None:
        self.assertEqual(
            {name: self.run_job["env"][name] for name in ("COMMAND", "EXPERIMENT", "FILTERS")},
            {"COMMAND": "${{ matrix.command }}", "EXPERIMENT": "${{ matrix.file }}", "FILTERS": "${{ matrix.filters }}"},
        )


if __name__ == "__main__":
    unittest.main()
