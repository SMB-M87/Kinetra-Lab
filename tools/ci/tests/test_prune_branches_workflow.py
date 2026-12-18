"""Tests of the prune-branches workflow's safety (SMB-M87/Kinetra#443): which event deletes and
which only reads. The workflow's DRY_RUN expression is evaluated for each event, and its run step
is run in bash with a stand-in for python3 that records the arguments, so a test fails when an
event that must only read would delete, or the reverse."""

from __future__ import annotations

import os
import re
import stat
import subprocess
import tempfile
import unittest
from pathlib import Path

try:
    import yaml
except ImportError:  # PyYAML is on GitHub's runners; a machine without it skips, CI fails
    yaml = None

ROOT = Path(__file__).resolve().parents[3]
WORKFLOW = ROOT / ".github" / "workflows" / "prune-branches.yml"
REPO = "owner/lab"


def load() -> dict:
    # PyYAML reads the key `on` as True.
    data = yaml.safe_load(WORKFLOW.read_text(encoding="utf-8"))
    data["on"] = data.pop(True, data.get("on"))
    return data


def prune_step(data: dict) -> dict:
    steps = [s for s in data["jobs"]["prune"]["steps"] if "prune_branches.py" in s.get("run", "")]
    assert len(steps) == 1, "one step runs prune_branches.py"
    return steps[0]


def evaluate(expression: str, event: str, inputs: dict) -> str:
    """Evaluates a GitHub expression of ==, &&, || and parentheses over github.event_name and
    inputs.*, and renders it as GitHub renders an env value."""
    body = re.fullmatch(r"\$\{\{(.*)\}\}", expression.strip(), re.S)
    assert body, f"not an expression: {expression}"
    text = body.group(1)
    if re.search(r"[!<>]|\bnot\b|\bcontains\b|\bformat\b", text):
        raise AssertionError(f"the test's evaluator does not know this expression: {text}")
    text = text.replace("&&", " and ").replace("||", " or ")
    text = text.replace("github.event_name", "event_name").replace("inputs.", "inputs_")
    names = {"event_name": event, "true": True, "false": False}
    for key, value in inputs.items():
        names[f"inputs_{key}"] = value
    for name in re.findall(r"inputs_\w+", text):
        names.setdefault(name, None)  # an input of another event is empty
    value = eval(text, {"__builtins__": {}}, names)  # noqa: S307: a workflow of this repository
    if value is True:
        return "true"
    if value is False:
        return "false"
    return "" if value is None else str(value)


class Run:
    """The prune step's shell, with python3 replaced by a stand-in."""

    def __init__(self, data: dict, dry_run: str, exit_code: int = 0) -> None:
        step = prune_step(data)
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            bin_dir = tmp_path / "bin"
            bin_dir.mkdir()
            args_file = tmp_path / "args"
            fake = bin_dir / "python3"
            fake.write_text(
                "#!/bin/bash\n"
                f'printf "%s\\n" "$@" > "{args_file}"\n'
                'echo "owner/lab: 3 branches, would delete 0"\n'
                f"exit {exit_code}\n",
                encoding="utf-8")
            fake.chmod(fake.stat().st_mode | stat.S_IEXEC)
            summary = tmp_path / "summary"
            env = dict(os.environ)
            env.update({"PATH": f"{bin_dir}:{env['PATH']}", "GH_TOKEN": "token", "REPO": REPO,
                        "DRY_RUN": dry_run, "GITHUB_STEP_SUMMARY": str(summary)})
            # A run step without `shell:` runs as bash -e {0}, without pipefail; with `shell: bash`
            # as bash --noprofile --norc -eo pipefail {0}.
            shell = ["bash", "-e"]
            if step.get("shell") == "bash":
                shell = ["bash", "--noprofile", "--norc", "-eo", "pipefail"]
            assert step.get("shell") in (None, "bash"), f"unknown shell: {step.get('shell')}"
            script = tmp_path / "step.sh"
            script.write_text(step["run"], encoding="utf-8")
            result = subprocess.run([*shell, str(script)],
                                    cwd=tmp, env=env, capture_output=True, text=True, check=False)
            self.returncode = result.returncode
            self.stderr = result.stderr
            self.args = args_file.read_text(encoding="utf-8").split() if args_file.exists() else None
            self.summary = summary.read_text(encoding="utf-8") if summary.exists() else ""


class PruneBranchesWorkflowTest(unittest.TestCase):
    def setUp(self) -> None:
        if yaml is None:
            if os.environ.get("CI"):
                self.fail("PyYAML is missing")
            self.skipTest("PyYAML is missing")
        self.data = load()
        self.expression = prune_step(self.data)["env"]["DRY_RUN"]

    def dry_run(self, event: str, **inputs) -> str:
        return evaluate(self.expression, event, inputs)

    def test_a_pull_request_only_reads(self) -> None:
        self.assertEqual(self.dry_run("pull_request"), "true")

    def test_a_run_by_hand_only_reads_unless_asked(self) -> None:
        default = self.data["on"]["workflow_dispatch"]["inputs"]["dry_run"]
        self.assertEqual(default["type"], "boolean")
        self.assertIs(default["default"], True)
        self.assertEqual(self.dry_run("workflow_dispatch", dry_run=True), "true")
        self.assertEqual(self.dry_run("workflow_dispatch", dry_run=False), "false")

    def test_the_weekly_run_deletes(self) -> None:
        self.assertEqual(self.data["on"]["schedule"], [{"cron": "47 4 * * 1"}])
        self.assertEqual(self.dry_run("schedule"), "false")

    def test_only_the_three_events_start_it(self) -> None:
        # A new event (push, workflow_run) would delete without anyone asking.
        self.assertEqual(set(self.data["on"]), {"schedule", "workflow_dispatch", "pull_request"})

    def test_a_dry_run_passes_dry_run_to_the_script(self) -> None:
        run = Run(self.data, "true")
        self.assertEqual(run.returncode, 0, run.stderr)
        self.assertEqual(run.args, ["-B", "kinetra/tools/prune_branches.py", "--repo", REPO,
                                    "--dry-run"])
        self.assertIn("would delete 0", run.summary)

    def test_a_real_run_passes_no_flag(self) -> None:
        # An empty flags array under set -u must not stop the step.
        run = Run(self.data, "false")
        self.assertEqual(run.returncode, 0, run.stderr)
        self.assertEqual(run.args, ["-B", "kinetra/tools/prune_branches.py", "--repo", REPO])

    def test_a_failing_script_fails_the_step(self) -> None:
        # The log goes through tee; without pipefail the run would look green, and a run step
        # without `shell: bash` has no pipefail of its own.
        run = Run(self.data, "true", exit_code=1)
        self.assertNotEqual(run.returncode, 0)
        # The log still reaches the run's summary, on exactly the runs where it matters.
        self.assertIn("would delete 0", run.summary)

    def test_the_script_runs_at_the_recorded_kinetra_commit(self) -> None:
        steps = self.data["jobs"]["prune"]["steps"]
        kinetra = [s for s in steps if s.get("with", {}).get("repository") == "SMB-M87/Kinetra"]
        self.assertEqual(len(kinetra), 1)
        self.assertEqual(kinetra[0]["with"]["path"], "kinetra")
        self.assertEqual(kinetra[0]["with"]["ref"], "${{ steps.kinetra.outputs.commit }}")
        find = [s for s in steps if s.get("id") == "kinetra"]
        self.assertEqual(len(find), 1)
        self.assertIn("git ls-tree HEAD external/Kinetra", find[0]["run"])
        # The recorded Kinetra has the script and the flags the step passes.
        script = ROOT / "external" / "Kinetra" / "tools" / "prune_branches.py"
        if not script.exists():
            self.skipTest("external/Kinetra is not checked out")
        text = script.read_text(encoding="utf-8")
        self.assertIn('"--repo"', text)
        self.assertIn('"--dry-run"', text)

    def test_permissions_are_the_least_it_needs(self) -> None:
        self.assertEqual(self.data["permissions"],
                         {"contents": "write", "pull-requests": "read"})


if __name__ == "__main__":
    unittest.main()
