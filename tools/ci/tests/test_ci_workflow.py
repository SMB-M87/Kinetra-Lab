"""Tests of the Windows gate in .github/workflows/ci.yml (#1000): every run that builds runs
both MSYS2 entries, whatever the event or its labels, and the required "checks" fails unless
the windows matrix passed. The script of "checks" runs here under bash with the results that
GitHub would hand it."""

from __future__ import annotations

import json
import os
import re
import subprocess
import unittest
from pathlib import Path

try:
    import yaml
except ImportError:  # Every Linux entry that runs these tests installs python3-yaml.
    yaml = None

ROOT = Path(__file__).resolve().parents[3]
CI = ROOT / ".github" / "workflows" / "ci.yml"


def workflow() -> dict:
    return yaml.safe_load(CI.read_text(encoding="utf-8"))


def checks_script() -> str:
    steps = workflow()["jobs"]["checks"]["steps"]
    scripts = [s["run"] for s in steps if "run" in s]
    if len(scripts) != 1:
        raise AssertionError(f"checks has {len(scripts)} run steps, expected one")
    return scripts[0]


def run_checks(changes: str = "success", skip: str = "false", linux: str = "success",
               windows: str = "success", web: str = "success") -> int:
    env = dict(os.environ, CHANGES=changes, SKIP=skip, LINUX=linux, WINDOWS=windows, WEB=web)
    done = subprocess.run(["bash", "-e", "-c", checks_script()], env=env,
                          capture_output=True, text=True, check=False)
    return done.returncode


# CI's build entry installs python3-yaml, so the gate always runs these.
NEEDS_YAML = unittest.skipIf(yaml is None, "python3-yaml is not installed")


@NEEDS_YAML
class WindowsMatrixTests(unittest.TestCase):
    def test_every_windows_run_builds_with_gcc_and_with_clang(self) -> None:
        matrix = workflow()["jobs"]["windows"]["strategy"]["matrix"]
        # A literal list: no expression may narrow it per event, label or output.
        self.assertEqual(matrix["msystem"], ["UCRT64", "CLANG64"])
        self.assertEqual(set(matrix), {"msystem"})

    def test_no_entry_is_dropped_by_an_include_or_exclude(self) -> None:
        matrix = workflow()["jobs"]["windows"]["strategy"]["matrix"]
        self.assertNotIn("exclude", matrix)
        self.assertNotIn("include", matrix)

    def test_one_failing_toolchain_does_not_cancel_the_other(self) -> None:
        self.assertIs(workflow()["jobs"]["windows"]["strategy"]["fail-fast"], False)

    def test_no_label_of_the_pull_request_decides_a_job(self) -> None:
        text = CI.read_text(encoding="utf-8")
        self.assertNotIn("pull_request.labels", text)

    def test_every_output_of_changes_that_is_read_exists(self) -> None:
        # A missing output reads as an empty string, silently, in the job that reads it.
        jobs = workflow()["jobs"]
        declared = set(jobs["changes"].get("outputs", {}))
        read = set(re.findall(r"needs\.changes\.outputs\.([A-Za-z_][\w-]*)",
                              CI.read_text(encoding="utf-8")))
        self.assertTrue(read, "no job reads an output of changes")
        self.assertLessEqual(read, declared)

    def test_checks_needs_the_windows_job(self) -> None:
        self.assertIn("windows", workflow()["jobs"]["checks"]["needs"])


@NEEDS_YAML
class ChecksTests(unittest.TestCase):
    def test_a_build_with_every_job_green_passes(self) -> None:
        self.assertEqual(run_checks(), 0)

    def test_a_failed_windows_entry_fails_the_gate(self) -> None:
        # GitHub reports the matrix as failed when UCRT64 alone failed.
        self.assertNotEqual(run_checks(windows="failure"), 0)

    def test_a_cancelled_windows_run_fails_the_gate(self) -> None:
        self.assertNotEqual(run_checks(windows="cancelled"), 0)

    def test_a_skipped_windows_job_fails_a_run_that_builds(self) -> None:
        self.assertNotEqual(run_checks(windows="skipped"), 0)

    def test_a_docs_only_run_passes_with_every_build_job_skipped(self) -> None:
        self.assertEqual(run_checks(skip="true", linux="skipped", windows="skipped",
                                    web="skipped"), 0)

    def test_a_docs_only_run_with_windows_run_and_failed_fails(self) -> None:
        self.assertNotEqual(run_checks(skip="true", linux="skipped", windows="failure",
                                       web="skipped"), 0)

    def test_a_failed_changes_job_fails_the_gate_even_when_windows_passed(self) -> None:
        self.assertNotEqual(run_checks(changes="failure"), 0)


def linux_entry_packages() -> dict[str, set[str]]:
    """Each Linux matrix entry's packages from the install step's case, the shared ones included."""
    step = next(s for s in workflow()["jobs"]["linux"]["steps"] if s.get("name") == "Install Ubuntu's packages")
    shared = re.search(r'^packages="([^"]*)"', step["run"], re.M)
    if shared is None:
        raise AssertionError("the install step has no packages= line")
    base = set(shared.group(1).replace("$extra", "").split())
    entries = re.findall(r'^\s*([\w*-]+)\) extra="([^"]*)" ;;', step["run"], re.M)
    return {name: base | set(extra.split()) for name, extra in entries}


def packages_of(entry: str) -> set[str]:
    """The packages one entry installs; an entry the case does not name takes the `*)` branch."""
    packages = linux_entry_packages()
    return packages[entry] if entry in packages else packages["*"]


@NEEDS_YAML
class LinuxPackagesTests(unittest.TestCase):
    def test_every_entry_that_runs_ctest_with_python_has_pyyaml(self) -> None:
        # ctest registers tools/ci's workflow tests wherever CMake finds Python, and those fail
        # in CI without PyYAML: the coverage entry turned main red that way (#1026).
        steps = workflow()["jobs"]["linux"]["steps"]
        runs_ctest = {
            check
            for s in steps
            if "ctest" in s.get("run", "")
            for check in re.findall(r"matrix\.check == '([\w-]+)'", s.get("if", ""))
        }
        self.assertIn("coverage", runs_ctest)
        for check in sorted(runs_ctest):
            with self.subTest(entry=check):
                has_python = any(p == "python3" or p.startswith("python3-") for p in packages_of(check))
                if has_python:
                    self.assertIn("python3-yaml", packages_of(check))


def install_step_script() -> str:
    steps = workflow()["jobs"]["linux"]["steps"]
    return next(s["run"] for s in steps if s.get("name") == "Install Ubuntu's packages")


def installed_by(entry: str) -> set[str]:
    """The package list the install step computes for one matrix entry, by running the step's
    own case statement and packages= line in bash, so no reformatting of the case can hide an
    entry from the test."""
    script = install_step_script()
    start = script.index('case "${{ matrix.check }}" in')
    lines = script[start:].splitlines()
    end = next(i for i, line in enumerate(lines) if line.lstrip().startswith("packages="))
    body = "\n".join(lines[: end + 1]).replace("${{ matrix.check }}", entry)
    done = subprocess.run(["bash", "-e", "-c", body + '\nprintf "%s" "$packages"'],
                          capture_output=True, text=True, check=True)
    return set(done.stdout.split())


def main_linux_entries() -> list[str]:
    """The Linux matrix of a push to main, which runs every entry."""
    expression = workflow()["jobs"]["linux"]["strategy"]["matrix"]["check"]
    lists = re.findall(r"'(\[[^']*\])'", expression)
    if not lists:
        raise AssertionError(f"no entry list in the matrix expression {expression!r}")
    return json.loads(lists[-1])


def entries_that_run_ctest() -> set[str]:
    """Entries with a step that invokes ctest; a step without an `if` runs in every entry."""
    entries = set(main_linux_entries())
    found: set[str] = set()
    for step in workflow()["jobs"]["linux"]["steps"]:
        if not re.search(r"(^|[;&|]\s*)ctest\s", step.get("run", ""), re.M):
            continue
        condition = step.get("if", "")
        named = set(re.findall(r"matrix\.check == '([\w-]+)'", condition))
        found |= named if named else entries
    return found


@NEEDS_YAML
class PyYamlWhereCtestRunsPythonTests(unittest.TestCase):
    """CMake registers tools/ci's tests wherever it finds Python, and under CI they fail
    without PyYAML (#1026)."""

    def test_the_coverage_entry_installs_pyyaml(self) -> None:
        self.assertIn("coverage", main_linux_entries())
        self.assertIn("python3-yaml", installed_by("coverage"))

    def test_every_main_entry_that_runs_ctest_with_python_installs_pyyaml(self) -> None:
        running = entries_that_run_ctest()
        self.assertTrue({"build", "coverage"} <= running, running)
        for entry in sorted(running):
            with self.subTest(entry=entry):
                packages = installed_by(entry)
                if any(p == "python3" or p.startswith("python3-") for p in packages):
                    self.assertIn("python3-yaml", packages)

    def test_every_entry_that_runs_ctest_is_in_mains_matrix(self) -> None:
        # A step whose `if` names an entry the matrix lacks never runs: a typo hides a ctest run.
        self.assertLessEqual(entries_that_run_ctest(), set(main_linux_entries()))


if __name__ == "__main__":
    unittest.main()
