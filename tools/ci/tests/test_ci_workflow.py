from __future__ import annotations

import fnmatch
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
               windows: str = "success", web: str = "success", train_step: str = "false",
               train_run: str = "", train: str = "skipped") -> int:
    env = dict(os.environ, CHANGES=changes, SKIP=skip, TRAIN_STEP=train_step,
               LINUX=linux, WINDOWS=windows, WEB=web, TRAIN_RUN=train_run, TRAIN=train)
    done = subprocess.run(["bash", "-e", "-c", checks_script()], env=env,
                          capture_output=True, text=True, check=False)
    return done.returncode


NEEDS_YAML = unittest.skipIf(yaml is None, "python3-yaml is not installed")


@NEEDS_YAML
class WindowsMatrixTests(unittest.TestCase):
    def test_every_windows_run_builds_with_gcc_and_with_clang(self) -> None:
        matrix = workflow()["jobs"]["windows"]["strategy"]["matrix"]
        self.assertEqual(matrix["msystem"], ["UCRT64", "CLANG64"])
        self.assertEqual(set(matrix), {"msystem", "part"})

    @unittest.skipIf(shutil.which("ctest") is None, "ctest is not installed")
    def test_the_parts_together_run_every_test_once(self) -> None:
        job = workflow()["jobs"]["windows"]
        parts = job["strategy"]["matrix"]["part"]
        self.assertIn(f"of {len(parts)})", job["name"])
        names = [f"sample_{i}" for i in range(11)]
        with tempfile.TemporaryDirectory() as folder:
            (Path(folder) / "CTestTestfile.cmake").write_text(
                "".join(f'add_test({name} "true")\n' for name in names), encoding="utf-8")
            for preset in ("windows-native", "windows-native-slow"):
                scripts = [s["run"] for s in job["steps"]
                           if re.search(rf"ctest --preset {preset}(?![\w-])", s.get("run", ""))]
                self.assertEqual(len(scripts), 1, preset)
                ran: Counter = Counter()
                for part in parts:
                    stubs = 'cmake() { :; }\nctest() { shift 2; command ctest --test-dir "$SAMPLE" -N "$@"; }\n'
                    done = subprocess.run(
                        ["bash", "-e", "-c", stubs + scripts[0].replace("${{ matrix.part }}", str(part))],
                        env=dict(os.environ, SAMPLE=folder), capture_output=True, text=True, check=True)
                    ran.update(re.findall(r"^ +Test +#\d+: (\S+)$", done.stdout, re.M))
                with self.subTest(preset=preset):
                    self.assertEqual(ran, Counter(names))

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
        jobs = workflow()["jobs"]
        declared = set(jobs["changes"].get("outputs", {}))
        read = set(re.findall(r"needs\.changes\.outputs\.([A-Za-z_][\w-]*)",
                              CI.read_text(encoding="utf-8")))
        self.assertTrue(read, "no job reads an output of changes")
        self.assertLessEqual(read, declared)

    def test_checks_needs_the_windows_job(self) -> None:
        self.assertIn("windows", workflow()["jobs"]["checks"]["needs"])


@NEEDS_YAML
class TheLinuxBuildInPartsTests(unittest.TestCase):
    def script(self, command: str, entry: str) -> str:
        found = [s for s in workflow()["jobs"]["linux"]["steps"] if re.search(command, s.get("run", ""))]
        self.assertEqual(len(found), 1, command)
        self.assertIn(f"matrix.check == '{entry}'", found[0]["if"])
        return found[0]["run"].replace("${{ matrix.check }}", entry)

    @unittest.skipIf(shutil.which("ctest") is None, "ctest is not installed")
    def test_the_parts_together_run_every_test_once(self) -> None:
        names = [f"sample_{i}" for i in range(11)]
        with tempfile.TemporaryDirectory() as folder:
            (Path(folder) / "CTestTestfile.cmake").write_text(
                "".join(f'add_test({name} "true")\n' for name in names), encoding="utf-8")
            for preset in ("ci", "ci-slow"):
                ran: Counter = Counter()
                for entry in build_entries():
                    stubs = 'cmake() { :; }\nctest() { shift 2; command ctest --test-dir "$SAMPLE" -N "$@"; }\n'
                    script = self.script(rf"ctest --preset {preset}(?![\w-])", entry)
                    done = subprocess.run(["bash", "-e", "-c", stubs + script], check=True,
                                          env=dict(os.environ, SAMPLE=folder), capture_output=True, text=True)
                    ran.update(re.findall(r"^ +Test +#\d+: (\S+)$", done.stdout, re.M))
                with self.subTest(preset=preset):
                    self.assertEqual(ran, Counter(names))

    def test_each_part_checks_the_budget_of_the_tests_it_ran(self) -> None:
        parts = build_entries()
        for number, entry in enumerate(parts, start=1):
            with self.subTest(entry=entry):
                expression = re.search(r"--part \$\{\{ (.*?) \}\}", self.script(r"quick_budget\.py", entry))
                self.assertIsNotNone(expression)
                told = evaluate(expression[1].replace("matrix.check", repr(entry)), "main")
                self.assertEqual(told, f"{number}/{len(parts)}")


@NEEDS_YAML
class ChecksTests(unittest.TestCase):
    def test_a_build_with_every_job_green_passes(self) -> None:
        self.assertEqual(run_checks(), 0)

    def test_a_failed_windows_entry_fails_the_gate(self) -> None:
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

    def test_a_train_step_passes_with_every_build_job_skipped(self) -> None:
        self.assertEqual(run_checks(train_step="true", linux="skipped", windows="skipped",
                                    web="skipped"), 0)

    def test_a_train_step_with_failed_light_checks_fails(self) -> None:
        self.assertNotEqual(run_checks(changes="failure", train_step="true", linux="skipped",
                                       windows="skipped", web="skipped"), 0)

    def test_a_build_into_main_with_every_build_job_skipped_fails(self) -> None:
        self.assertNotEqual(run_checks(linux="skipped", windows="skipped", web="skipped"), 0)


TRAIN_STEP = "startsWith(github.event.pull_request.base.ref, 'integration/')"


TRAIN_REF = "refs/heads/integration/evo-1198"


def evaluate(expression: str, base_ref: str, event: str = "pull_request",
             changes: str = "success", skip: str = "false", train_run: str = "", ref: str = "") -> object:
    text = expression.strip().removeprefix("${{").removesuffix("}}")
    for name, value in {
        "github.event.pull_request.base.ref": base_ref,
        "github.event.pull_request.base.sha": "base" if event == "pull_request" else "",
        "github.event.before": "before" if event == "push" else "",
        "github.event_name": event,
        "github.ref": ref or ("refs/pull/7/merge" if event == "pull_request" else "refs/heads/main"),
        "needs.changes.outputs.train_run": train_run,
        "needs.changes.result": changes,
        "needs.changes.outputs.skip_build": skip,
        "steps.decide.outputs.skip_build": skip,
    }.items():
        text = text.replace(name, repr(value))
    text = re.sub(r"!(?!=)", " not ", text).replace("&&", " and ").replace("||", " or ")
    return eval(" ".join(text.split()), {"__builtins__": {}}, {
        "startsWith": lambda value, prefix: value.lower().startswith(prefix.lower()),
        "cancelled": lambda: False,
    })


@NEEDS_YAML
class TrainStepTests(unittest.TestCase):
    HEAVY = ("linux", "windows", "web")

    def runs(self, job: str, base_ref: str, **needs: str) -> bool:
        return bool(evaluate(workflow()["jobs"][job]["if"], base_ref, **needs))

    def test_a_train_step_skips_every_heavy_job(self) -> None:
        for job in (*self.HEAVY, "bench"):
            for changes in ("success", "failure"):
                with self.subTest(job=job, changes=changes):
                    self.assertFalse(self.runs(job, "integration/evo-1198", changes=changes))

    def test_another_base_runs_every_heavy_job(self) -> None:
        for job in self.HEAVY:
            for base in ("main", "feat/integration/x", "integration"):
                with self.subTest(job=job, base=base):
                    self.assertTrue(self.runs(job, base))
                    self.assertTrue(self.runs(job, base, changes="failure", skip=""))
                    self.assertFalse(self.runs(job, base, skip="true"))

    def test_a_push_to_main_runs_every_heavy_job(self) -> None:
        for job in (*self.HEAVY, "bench"):
            with self.subTest(job=job):
                self.assertTrue(self.runs(job, "", event="push"))

    def test_a_train_step_checks_the_documentation_links(self) -> None:
        condition = next(s["if"] for s in workflow()["jobs"]["changes"]["steps"]
                         if s.get("name", "").startswith("Documentation links"))
        self.assertTrue(evaluate(condition, "integration/evo-1198"))
        self.assertTrue(evaluate(condition, "main", skip="true"))
        self.assertFalse(evaluate(condition, "main"))

    def test_the_gate_of_a_train_step_is_not_the_check_that_main_requires(self) -> None:
        name = workflow()["jobs"]["checks"]["name"]
        self.assertEqual(evaluate(name, "main"), "checks")
        self.assertEqual(evaluate(name, "", event="push"), "checks")
        self.assertEqual(evaluate(name, "integration/evo-1198"), "checks (train step)")

    def test_the_gate_reads_the_same_condition(self) -> None:
        env = workflow()["jobs"]["checks"]["steps"][0]["env"]
        self.assertEqual(env["TRAIN_STEP"], "${{ " + TRAIN_STEP + " }}")

    def test_a_new_push_cancels_the_run_it_supersedes(self) -> None:
        concurrency = workflow()["concurrency"]
        self.assertIs(concurrency["cancel-in-progress"], True)
        self.assertIn("|| github.ref }}", concurrency["group"])

    def test_a_push_to_a_train_runs_what_a_pull_request_runs_and_no_more(self) -> None:
        for job in self.HEAVY:
            with self.subTest(job=job):
                self.assertTrue(self.runs(job, "", event="push", ref=TRAIN_REF))
        self.assertFalse(self.runs("bench", "", event="push", ref=TRAIN_REF))
        self.assertEqual(linux_entries_on("push", TRAIN_REF), linux_entries_on("pull_request"))
        for step in (s for job in ("linux", "windows") for s in workflow()["jobs"][job]["steps"]):
            if "slow tests" in step.get("name", ""):
                with self.subTest(step=step["name"]):
                    condition = step["if"].replace("matrix.check", "'build-1'")
                    self.assertFalse(evaluate(condition, "", "push", ref=TRAIN_REF))
                    self.assertFalse(evaluate(condition, "main"))
                    self.assertTrue(evaluate(condition, "", "push"))
                    self.assertTrue(evaluate(condition, "", "workflow_dispatch", ref=TRAIN_REF))

    def test_the_gate_of_a_trains_branch_is_not_the_check_that_main_requires(self) -> None:
        name = workflow()["jobs"]["checks"]["name"]
        self.assertEqual(evaluate(name, "", "push", ref=TRAIN_REF), "checks (train)")

    def test_a_push_to_a_train_is_compared_with_main_and_not_with_the_step_before(self) -> None:
        bases = [step["env"]["BASE"] for job in ("changes", "linux") for step in workflow()["jobs"][job]["steps"]
                 if "BASE" in step.get("env", {})]
        self.assertEqual(len(bases), 4)
        for base in bases:
            self.assertEqual(evaluate(base, "", "push", ref=TRAIN_REF), "origin/main")
            self.assertEqual(evaluate(base, "", "push"), "before")
            self.assertEqual(evaluate(base, "main"), "base")

    def test_a_train_reads_the_run_of_its_branch_and_builds_nothing(self) -> None:
        for job in self.HEAVY:
            with self.subTest(job=job):
                self.assertFalse(self.runs(job, "main", train_run="42"))
        skipped = dict.fromkeys(("linux", "windows", "web"), "skipped")
        for result, passes in (("success", True), ("failure", False), ("cancelled", False), ("skipped", False)):
            with self.subTest(result=result):
                self.assertEqual(run_checks(train_run="42", train=result, **skipped) == 0, passes)
        self.assertNotEqual(run_checks(changes="failure", train_run="42", train="success", **skipped), 0)

    def test_only_a_train_that_leaves_ci_alone_looks_for_a_run_with_the_script_of_kinetras_main(self) -> None:
        jobs = workflow()["jobs"]
        step = next(s for s in jobs["changes"]["steps"] if s.get("id") == "train")
        for own, head, repo, looks in (("false", "integration/x", "o/r", True), ("true", "integration/x", "o/r", False),
                                       ("", "integration/x", "o/r", False), ("false", "feat/x", "o/r", False),
                                       ("false", "integration/x", "fork/r", False)):
            condition = step["if"]
            for name, value in {"steps.decide.outputs.own_gate": own, "github.event.pull_request.head.ref": head,
                                "github.event.pull_request.head.repo.full_name": repo,
                                "github.repository": "o/r"}.items():
                condition = condition.replace(name, repr(value))
            with self.subTest(own=own, head=head, repo=repo):
                self.assertIs(bool(evaluate(condition, "main")), looks)
        self.assertNotIn("external/Kinetra", step["run"])
        self.assertEqual(jobs["train"]["steps"][0]["with"], {"repository": "SMB-M87/Kinetra", "ref": "main"})

    def test_the_trains_job_waits_as_long_as_the_run_it_follows_may_take(self) -> None:
        jobs = workflow()["jobs"]
        longest = max(jobs[job]["timeout-minutes"] for job in self.HEAVY)
        self.assertGreaterEqual(jobs["train"]["timeout-minutes"],
                                jobs["changes"]["timeout-minutes"] + longest + jobs["checks"]["timeout-minutes"])


@NEEDS_YAML
class EveryJobAndTheGateTests(unittest.TestCase):
    def jobs_that_run(self, base_ref: str) -> set[str]:
        return {name for name, job in workflow()["jobs"].items()
                if name not in ("changes", "checks", "train")
                and ("if" not in job or evaluate(job["if"], base_ref))}

    def test_no_job_but_the_light_checks_and_the_gate_runs_on_a_train_step(self) -> None:
        self.assertEqual(self.jobs_that_run("integration/ci-test"), set())

    def test_the_gate_waits_for_every_job_of_a_pull_request_into_main(self) -> None:
        jobs = self.jobs_that_run("main")
        self.assertTrue(jobs, "no job builds a pull request into main")
        self.assertEqual(set(workflow()["jobs"]["checks"]["needs"]), jobs | {"changes", "train"})

    def test_one_build_job_without_success_fails_a_pull_request_into_main(self) -> None:
        for job in ("linux", "windows", "web"):
            for result in ("failure", "cancelled", "skipped"):
                with self.subTest(job=job, result=result):
                    self.assertNotEqual(run_checks(**{job: result}), 0)

    def test_a_train_step_never_hides_a_build_job_that_went_wrong(self) -> None:
        for job in ("linux", "windows", "web"):
            for result in ("failure", "cancelled"):
                with self.subTest(job=job, result=result):
                    results = dict.fromkeys(("linux", "windows", "web"), "skipped") | {job: result}
                    self.assertNotEqual(run_checks(train_step="true", **results), 0)

    def test_a_train_step_without_finished_light_checks_fails(self) -> None:
        for changes in ("cancelled", "skipped"):
            with self.subTest(changes=changes):
                self.assertNotEqual(run_checks(changes=changes, train_step="true", linux="skipped",
                                               windows="skipped", web="skipped"), 0)


def install_step_script() -> str:
    steps = workflow()["jobs"]["linux"]["steps"]
    return next(s["run"] for s in steps if s.get("name") == "Install Ubuntu's packages")


def installed_by(entry: str) -> set[str]:
    script = install_step_script()
    start = script.index('case "${{ matrix.check }}" in')
    lines = script[start:].splitlines()
    end = next(i for i, line in enumerate(lines) if line.lstrip().startswith("packages="))
    body = "\n".join(lines[: end + 1]).replace("${{ matrix.check }}", entry)
    done = subprocess.run(["bash", "-e", "-c", body + '\nprintf "%s" "$packages"'],
                          capture_output=True, text=True, check=True)
    return set(done.stdout.split())


def main_linux_entries() -> list[str]:
    expression = workflow()["jobs"]["linux"]["strategy"]["matrix"]["check"]
    lists = re.findall(r"'(\[[^']*\])'", expression)
    if not lists:
        raise AssertionError(f"no entry list in the matrix expression {expression!r}")
    return json.loads(lists[-1])


RUNS_CTEST = re.compile(r"(^|[;&|]\s*)(ctest\s|cmake\s+--workflow\s)", re.M)


def entries_that_run_ctest() -> set[str]:
    entries = set(main_linux_entries())
    found: set[str] = set()
    for step in workflow()["jobs"]["linux"]["steps"]:
        if not RUNS_CTEST.search(step.get("run", "")):
            continue
        condition = step.get("if", "")
        named = set(re.findall(r"matrix\.check == '([\w-]+)'", condition))
        found |= named if named else entries
    return found


@NEEDS_YAML
class PyYamlWhereCtestRunsPythonTests(unittest.TestCase):
    def test_the_coverage_entry_installs_pyyaml(self) -> None:
        self.assertIn("coverage", main_linux_entries())
        self.assertIn("python3-yaml", installed_by("coverage"))

    def test_every_main_entry_that_runs_ctest_with_python_installs_pyyaml(self) -> None:
        running = entries_that_run_ctest()
        self.assertTrue({"build-1", "build-2", "coverage"} <= running, running)
        for entry in sorted(running):
            with self.subTest(entry=entry):
                packages = installed_by(entry)
                if any(p == "python3" or p.startswith("python3-") for p in packages):
                    self.assertIn("python3-yaml", packages)

    def test_every_list_of_packages_belongs_to_an_entry(self) -> None:
        script = next(s["run"] for s in workflow()["jobs"]["linux"]["steps"] if "apt-get" in s.get("run", ""))
        named = re.findall(r"(?m)^ *([\w-]+\*?)\) extra=", script)
        self.assertGreater(len(named), 3)
        for pattern in named:
            with self.subTest(pattern=pattern):
                self.assertTrue([entry for entry in main_linux_entries() if fnmatch.fnmatchcase(entry, pattern)])

    def test_every_part_of_the_full_build_installs_what_it_builds_and_checks_with(self) -> None:
        for entry in build_entries():
            with self.subTest(entry=entry):
                self.assertLessEqual({"libsdl2-dev", "libgl1-mesa-dri", "python3-venv", "python3-yaml"},
                                     set(installed_by(entry)))

    def test_a_cmake_workflow_step_counts_as_running_ctest(self) -> None:
        self.assertTrue(RUNS_CTEST.search("cmake --workflow --preset fuzz"))
        self.assertTrue(RUNS_CTEST.search("cmake --preset asan\nctest --preset asan"))
        self.assertFalse(RUNS_CTEST.search("cmake --build --preset asan"))
        self.assertIn("fuzz", entries_that_run_ctest())

    def test_every_entry_that_runs_ctest_is_in_mains_matrix(self) -> None:
        self.assertLessEqual(entries_that_run_ctest(), set(main_linux_entries()))


LABELS_OF_A_SAMPLE = ("unit", "long", "slow", "gate", "soak", "unit;long", "release-shot", "unit;gate", "long", "unit",
                      "slow", "unit;soak", "long", "unit", "gate", "unit", "long")
LEFT_OUT_OF_THE_SANITIZERS = {"soak", "release-shot"}


def sanitizer_entries() -> list[str]:
    return [entry for entry in main_linux_entries() if entry.startswith("sanitizers")]


def build_entries() -> list[str]:
    return [entry for entry in main_linux_entries() if entry.startswith("build-")]


def windows_parts() -> list[int]:
    return workflow()["jobs"]["windows"]["strategy"]["matrix"]["part"]


def sanitizer_step() -> dict:
    steps = [s for s in workflow()["jobs"]["linux"]["steps"] if "ctest --preset asan" in s.get("run", "")]
    if len(steps) != 1:
        raise AssertionError(f"{len(steps)} steps run the asan tests, expected one")
    return steps[0]


def tests_run_by(entry: str, folder: str) -> list[str]:
    script = sanitizer_step()["run"].replace("${{ matrix.check }}", entry)
    if "${{" in script:
        raise AssertionError(f"the sanitizer step has an expression this test does not fill in:\n{script}")
    stubs = ('cmake() { :; }\n'
             'ctest() { [ "$1 $2" = "--preset asan" ] || return 9; shift 2; command ctest --test-dir "$SAMPLE" -N "$@"; }\n')
    done = subprocess.run(["bash", "-e", "-c", stubs + script], env=dict(os.environ, SAMPLE=folder),
                          capture_output=True, text=True, check=True)
    return re.findall(r"^ +Test +#\d+: (\S+)$", done.stdout, re.M)


@NEEDS_YAML
class TheSanitizerEntriesTogetherRunEveryTest(unittest.TestCase):
    def test_the_step_runs_for_exactly_the_entries_of_mains_matrix(self) -> None:
        named = re.findall(r"matrix\.check == '([\w-]+)'", sanitizer_step()["if"])
        self.assertTrue(named)
        self.assertEqual(sorted(named), sorted(sanitizer_entries()))

    def test_the_asan_preset_itself_leaves_no_test_out(self) -> None:
        presets = json.loads((ROOT / "CMakePresets.json").read_text(encoding="utf-8"))["testPresets"]
        by_name = {p["name"]: p for p in presets}
        self.assertEqual(by_name["asan"]["inherits"], "base")
        self.assertNotIn("filter", by_name["asan"])
        self.assertNotIn("filter", by_name["base"])

    @unittest.skipIf(shutil.which("ctest") is None, "ctest is not installed")
    def test_every_test_but_the_soak_runs_and_release_shots_runs_in_exactly_one_entry(self) -> None:
        sample = {f"sample_{i}": labels for i, labels in enumerate(LABELS_OF_A_SAMPLE)}
        expected = [name for name, labels in sample.items()
                    if not LEFT_OUT_OF_THE_SANITIZERS & set(labels.split(";"))]
        with tempfile.TemporaryDirectory() as folder:
            lines = [f'add_test({name} "true")\nset_tests_properties({name} PROPERTIES LABELS "{labels}")\n'
                     for name, labels in sample.items()]
            (Path(folder) / "CTestTestfile.cmake").write_text("".join(lines), encoding="utf-8")
            ran = Counter(name for entry in sanitizer_entries() for name in tests_run_by(entry, folder))
        self.assertEqual(ran, Counter(expected))


def main_run_of(entry: str, text: str) -> str:
    return text.replace("${{ matrix.check }}", entry).replace("${{ github.run_id }}", "2").replace(
        "${{ github.run_attempt }}", "1")


SAVE_THE_CACHE = "Save the compiler cache (main, and a pull request that compiled much anew)"


def cache_key(entry: str, key: str) -> str:
    def fill(found: re.Match) -> str:
        return str(evaluate(found[1].replace("matrix.check", repr(entry)).replace("github.run_id", "2")
                            .replace("github.run_attempt", "1"), "", "push"))

    return re.sub(r"\$\{\{(.*?)\}\}", fill, key)


def for_entry(expression: str, entry: str) -> object:
    return evaluate(expression.replace("matrix.check", repr(entry)), "", "push")


def linux_entries_on(event: str, ref: str = "") -> list[str]:
    expression = workflow()["jobs"]["linux"]["strategy"]["matrix"]["check"]
    inner = re.fullmatch(r"\$\{\{ fromJSON\((.*)\) \}\}", expression)
    if inner is None:
        raise AssertionError(f"the matrix is not one fromJSON expression: {expression!r}")
    return json.loads(evaluate(inner[1], "main", event, ref=ref))


def sample_test(name: str, labels: str, *command: str, **properties: str) -> str:
    words = " ".join(f'"{word}"' for word in (Path(shutil.which("cmake") or "cmake").as_posix(), "-E", *command))
    pairs = " ".join(f'{key} "{value}"' for key, value in {"LABELS": labels, **properties}.items())
    return f"add_test({name} {words})\nset_tests_properties({name} PROPERTIES {pairs})\n"


def run_entry(entry: str, tests: list[str]) -> subprocess.CompletedProcess:
    stubs = ('cmake() { :; }\n'
             'ctest() { [ "$1 $2" = "--preset asan" ] || return 9; shift 2; command ctest --test-dir "$SAMPLE" "$@"; }\n')
    with tempfile.TemporaryDirectory() as folder:
        (Path(folder) / "CTestTestfile.cmake").write_text("".join(tests), encoding="utf-8")
        return subprocess.run(["bash", "-e", "-o", "pipefail", "-c", stubs + main_run_of(entry, sanitizer_step()["run"])],
                              env=dict(os.environ, SAMPLE=folder), cwd=folder, capture_output=True, text=True)


@NEEDS_YAML
@unittest.skipIf(shutil.which("ctest") is None or shutil.which("cmake") is None, "CMake is not installed")
class ASanitizerEntryOnItsOwnTests(unittest.TestCase):
    def test_a_test_finds_its_preparation_when_that_falls_in_the_other_entry(self) -> None:
        tests = [
            sample_test("first_folders", "unit", "touch", "folders", FIXTURES_SETUP="folders"),
            sample_test("first_session", "unit", "copy", "folders", "session", FIXTURES_REQUIRED="folders",
                        FIXTURES_SETUP="session"),
            sample_test("first_reader", "unit", "cat", "session", FIXTURES_REQUIRED="session"),
            sample_test("second_setup", "unit", "touch", "second", FIXTURES_SETUP="second"),
            sample_test("second_reader", "unit", "cat", "second", FIXTURES_REQUIRED="second"),
            sample_test("filler", "unit", "true"),
            sample_test("third_setup", "unit", "touch", "third", FIXTURES_SETUP="third"),
            sample_test("third_reader", "unit", "cat", "third", FIXTURES_REQUIRED="third"),
        ]
        readers: Counter = Counter()
        for entry in sanitizer_entries():
            with self.subTest(entry=entry):
                done = run_entry(entry, tests)
                self.assertEqual(done.returncode, 0, done.stdout + done.stderr)
                readers.update(re.findall(r" (\w+_reader) \.+ +Passed", done.stdout))
        self.assertEqual(readers, Counter(["first_reader", "second_reader", "third_reader"]))

    def test_a_failing_test_fails_the_one_entry_that_runs_it(self) -> None:
        for position in range(6):
            tests = [sample_test(f"sample_{i}", "unit", "false" if i == position else "true") for i in range(6)]
            with self.subTest(position=position):
                failed = [entry for entry in sanitizer_entries() if run_entry(entry, tests).returncode != 0]
                self.assertEqual(len(failed), 1, failed)

    def test_a_costly_test_starts_first_in_the_one_entry_that_runs_it(self) -> None:
        entries = sanitizer_entries()
        count = 6 * len(entries)
        for position in (count - len(entries), count - 1):
            tests = [sample_test(f"sample_{i}", "unit", "true", **({"COST": "3000"} if i == position else {}))
                     for i in range(count)]
            with self.subTest(position=position):
                started = [re.findall(r"^ +Start +\d+: (\S+)$", run_entry(entry, tests).stdout, re.M)
                           for entry in entries]
                holding = [names for names in started if f"sample_{position}" in names]
                self.assertEqual(len(holding), 1, started)
                self.assertGreater(len(holding[0]), 1)
                self.assertEqual(holding[0][0], f"sample_{position}")

    def test_long_tests_that_stand_together_are_shared_evenly(self) -> None:
        together = ["unit"] * 3 + ["long"] * 8 + ["unit"] * 5
        between_soak_runs = ["soak", "long"] * 8
        for labels in (together, between_soak_runs):
            tests = [sample_test(f"{label}_{i}", label, "true") for i, label in enumerate(labels)]
            with self.subTest(labels=labels):
                shares = [len(re.findall(r" long_\d+ \.+ +Passed", run_entry(entry, tests).stdout))
                          for entry in sanitizer_entries()]
                self.assertEqual(sum(shares), 8)
                self.assertLessEqual(max(shares) - min(shares), 1, shares)


@NEEDS_YAML
class TheSanitizerEntriesInARunOfMainTests(unittest.TestCase):
    def test_a_pull_request_leaves_them_out_and_main_and_a_manual_run_have_them_all(self) -> None:
        self.assertEqual(linux_entries_on("pull_request"), ["build-1", "build-2", "headless", "clang-tidy"])
        for event in ("push", "workflow_dispatch"):
            with self.subTest(event=event):
                self.assertEqual(Counter(linux_entries_on(event)), Counter(
                    ["build-1", "build-2", "headless", "clang-tidy", "fuzz", "coverage", *sanitizer_entries()]))
        self.assertGreaterEqual(len(sanitizer_entries()), 2)

    def test_a_full_build_fits_its_cache_and_the_small_ones_keep_the_small_one(self) -> None:
        full_build_in_mb = {**dict.fromkeys(sanitizer_entries(), 525), "coverage": 331,
                            **dict.fromkeys(build_entries(), 100)}
        self.assertLessEqual(set(full_build_in_mb), set(main_linux_entries()))
        size = workflow()["jobs"]["linux"]["env"]["CCACHE_MAXSIZE"]
        for entry in main_linux_entries():
            with self.subTest(entry=entry):
                limit = str(for_entry(size, entry))
                self.assertRegex(limit, r"^\d+M$")
                if entry in full_build_in_mb:
                    self.assertGreater(int(limit[:-1]), full_build_in_mb[entry])
                else:
                    self.assertEqual(limit, "100M")

    def test_the_large_caches_have_room_for_the_changes_of_several_merges_beside_a_full_build(self) -> None:
        for entry, full_build_in_mb in {"coverage": 331, **dict.fromkeys(sanitizer_entries(), 525)}.items():
            with self.subTest(entry=entry):
                limit = str(for_entry(workflow()["jobs"]["linux"]["env"]["CCACHE_MAXSIZE"], entry))
                self.assertGreaterEqual(int(limit.removesuffix("M")), 1.75 * full_build_in_mb)

    def test_an_entry_restores_its_own_cache_and_the_parts_of_one_build_share_one(self) -> None:
        steps = {s["name"]: s["with"] for s in workflow()["jobs"]["linux"]["steps"]
                 if str(s.get("uses", "")).startswith("actions/cache/")}
        restore, save = steps["Restore the compiler cache"], steps[SAVE_THE_CACHE]
        self.assertEqual(restore["path"], save["path"])
        self.assertEqual(restore["key"], save["key"])
        saved = {entry: cache_key(entry, save["key"]) for entry in main_linux_entries()}
        for entry in main_linux_entries():
            with self.subTest(entry=entry):
                prefix = cache_key(entry, restore["restore-keys"])
                family = next((parts for parts in (sanitizer_entries(), build_entries()) if entry in parts), [entry])
                self.assertEqual([other for other, key in saved.items() if key.startswith(prefix)], family)

    def test_the_parts_that_share_one_cache_have_one_limit(self) -> None:
        env = workflow()["jobs"]["linux"]["env"]
        for parts in (sanitizer_entries(), build_entries()):
            with self.subTest(parts=parts):
                self.assertEqual(len({for_entry(env["CCACHE_MAXSIZE"], entry) for entry in parts}), 1)

    def test_the_caches_of_three_runs_of_main_fit_in_what_github_keeps(self) -> None:
        github_keeps_in_mb = 10_000
        jobs = workflow()["jobs"]
        limit = jobs["linux"]["env"]["CCACHE_MAXSIZE"]
        stored = [str(for_entry(limit, entry)) for entry in main_linux_entries()
                  if self.stores("linux", "push", True, check=entry)]
        stored += [jobs["windows"]["env"]["CCACHE_MAXSIZE"] for _ in jobs["windows"]["strategy"]["matrix"]["msystem"]
                   for part in windows_parts() if self.stores("windows", "push", True, part=part)]
        stored.append(jobs["bench"]["env"]["CCACHE_MAXSIZE"])
        self.assertLessEqual(3 * sum(int(size.removesuffix("M")) for size in stored), github_keeps_in_mb, stored)

    def test_every_sanitizer_entry_has_the_same_packages_and_steps_so_their_lists_of_tests_agree(self) -> None:
        def steps_of(entry: str) -> list[str]:
            return [step.get("name", step.get("uses")) for step in workflow()["jobs"]["linux"]["steps"]
                    if step.get("name") != SAVE_THE_CACHE
                    and for_entry(step.get("if", "True").replace("failure()", "False")
                                  .replace("hashFiles('tidy.sarif')", "''"), entry)]

        first, *others = sanitizer_entries()
        self.assertIn(sanitizer_step()["name"], steps_of(first))
        for entry in others:
            with self.subTest(entry=entry):
                self.assertEqual(steps_of(entry), steps_of(first))
                self.assertEqual(installed_by(entry), installed_by(first))

    def test_no_step_replaces_the_cache_limit_of_its_entry(self) -> None:
        for step in workflow()["jobs"]["linux"]["steps"]:
            with self.subTest(step=step.get("name", step.get("uses"))):
                self.assertNotIn("CCACHE_MAXSIZE", step.get("env", {}))
                self.assertNotRegex(step.get("run", ""), r"CCACHE_MAXSIZE|ccache\s+(-M|--max-size|-o|--set-config)")

    def test_the_compiler_writes_to_the_folder_that_is_restored_and_saved(self) -> None:
        steps = {s.get("name"): s for s in workflow()["jobs"]["linux"]["steps"]}
        with tempfile.TemporaryDirectory() as tmp:
            told = Path(tmp) / "github_env"
            done = subprocess.run(["bash", "-e", "-c", "ccache() { :; }\n" + steps["Point ccache at the cache"]["run"]],
                                  env={**os.environ, "GITHUB_WORKSPACE": tmp, "GITHUB_ENV": str(told)},
                                  capture_output=True, text=True)
            self.assertEqual(done.returncode, 0, done.stderr)
            variables = dict(line.split("=", 1) for line in told.read_text().splitlines())
            for name in ("Restore the compiler cache", SAVE_THE_CACHE):
                with self.subTest(step=name):
                    self.assertEqual(Path(variables["CCACHE_DIR"]), Path(tmp) / steps[name]["with"]["path"])

    def stores(self, job: str, event: str, many: bool, ref: str = "", **matrix: object) -> bool:
        save = next(s for s in workflow()["jobs"][job]["steps"] if s.get("name") == SAVE_THE_CACHE)
        condition = save["if"].replace("steps.compiled.outputs.many", repr("true" if many else "false"))
        for name, value in matrix.items():
            condition = condition.replace(f"matrix.{name}", repr(value))
        return bool(evaluate(condition, "main", event, ref=ref))

    def test_a_push_to_main_stores_one_cache_per_kind_of_build(self) -> None:
        for many in (False, True):
            stored = [entry for entry in main_linux_entries() if self.stores("linux", "push", many, check=entry)]
            self.assertEqual(stored, [entry for entry in main_linux_entries()
                                      if entry not in sanitizer_entries()[1:] + build_entries()[1:]])
            self.assertEqual([part for part in windows_parts() if self.stores("windows", "push", many, part=part)], [1])

    def test_a_sanitizer_part_cancelled_in_its_tests_has_already_stored_what_it_compiled(self) -> None:
        steps = workflow()["jobs"]["linux"]["steps"]
        saves = [i for i, step in enumerate(steps) if str(step.get("uses", "")).startswith("actions/cache/save@")]
        builds = [i for i, step in enumerate(steps) if "cmake --build --preset asan" in step.get("run", "")]
        tests = [i for i, step in enumerate(steps) if "ctest --preset asan" in step.get("run", "")]
        self.assertEqual([len(saves), len(builds), len(tests)], [1, 1, 1])
        self.assertLess(builds[0], saves[0])
        self.assertLess(saves[0], tests[0])
        self.assertEqual(steps[builds[0]]["if"], steps[tests[0]]["if"])
        self.assertNotRegex(steps[tests[0]]["if"], r"always\(|cancelled\(|failure\(")

    def test_a_pull_request_and_a_train_store_a_cache_only_after_compiling_much(self) -> None:
        for event, ref in (("pull_request", ""), ("push", TRAIN_REF)):
            with self.subTest(event=event):
                entries = linux_entries_on(event, ref)
                self.assertEqual([e for e in entries if self.stores("linux", event, True, ref, check=e)],
                                 ["build-1", "headless"])
                self.assertEqual([e for e in entries if self.stores("linux", event, False, ref, check=e)], [])
                self.assertEqual([p for p in windows_parts() if self.stores("windows", event, True, ref, part=p)], [1])
                self.assertFalse(self.stores("windows", event, False, ref, part=1))

    def test_a_manual_run_stores_no_cache(self) -> None:
        self.assertFalse(self.stores("linux", "workflow_dispatch", True, check="build-1"))
        self.assertFalse(self.stores("windows", "workflow_dispatch", True, part=1))

    def test_much_is_a_tenth_of_what_was_compiled(self) -> None:
        for job in ("linux", "windows"):
            script = next(s for s in workflow()["jobs"][job]["steps"] if s.get("id") == "compiled")["run"]
            for misses, direct, preprocessed, many in ((0, 0, 0, "false"), (9, 91, 0, "false"), (10, 80, 10, "true"),
                                                       (10, 90, 1, "false"), (5, 0, 0, "true")):
                stub = (f"ccache() {{ printf 'cache_miss\\t{misses}\\ndirect_cache_hit\\t{direct}\\n"
                        f"preprocessed_cache_hit\\t{preprocessed}\\n'; }}\n")
                with self.subTest(job=job, misses=misses), tempfile.TemporaryDirectory() as folder:
                    output = Path(folder) / "output"
                    subprocess.run(["bash", "-e", "-c", stub + script], check=True, capture_output=True,
                                   env=dict(os.environ, GITHUB_OUTPUT=str(output)))
                    self.assertEqual(output.read_text(), f"many={many}\n")

    def test_a_break_in_any_one_of_them_turns_main_red_and_is_named(self) -> None:
        name, step = workflow()["jobs"]["linux"]["name"], sanitizer_step()["name"]
        jobs = [{"name": main_run_of(entry, name), "conclusion": "success"} for entry in main_linux_entries()]
        self.assertEqual(windows_watch.main_state(jobs), "green")
        for entry in sanitizer_entries():
            broken = main_run_of(entry, name)
            red = [dict(j, conclusion="failure", steps=[{"name": step, "conclusion": "failure"}])
                   if j["name"] == broken else j for j in jobs]
            with self.subTest(entry=entry):
                self.assertTrue(windows_watch.is_build({"name": broken}))
                self.assertEqual(windows_watch.main_state(red), "red")
                self.assertEqual(windows_watch.failures(red), [(broken, step)])
                self.assertFalse(windows_watch.is_infra(step))


COMPILES = re.compile(r"cmake --build|cmake --workflow|tidy_changed\.py")


def steps_that_ran(entry: str, event: str = "push", breaks_in: str = "", ends: str = "failure") -> list[str]:
    status, ran = "success", []
    for step in workflow()["jobs"]["linux"]["steps"]:
        condition = step.get("if", "1 == 1").strip().removeprefix("${{").removesuffix("}}")
        if not re.search(r"\b(success|failure|cancelled|always)\(\)", condition):
            condition = f"success() && ({condition})"
        for name, value in {"success()": status == "success", "failure()": status == "failure",
                            "cancelled()": status == "cancelled", "always()": True,
                            "hashFiles('tidy.sarif')": "", "steps.compiled.outputs.many": "true"}.items():
            condition = condition.replace(name, repr(value))
        if for_entry_on(condition, entry, event):
            does = step.get("run", "") + str(step.get("uses", ""))
            ran.append(does)
            if breaks_in and breaks_in in does:
                status = ends
    return ran


def for_entry_on(condition: str, entry: str, event: str) -> object:
    return evaluate(condition.replace("matrix.check", repr(entry)), "main", event, ref="refs/heads/main")


@NEEDS_YAML
class ASanitizerPartThatStopsEarlyTests(unittest.TestCase):
    BUILD, SAVE, TEST = "cmake --build --preset asan", "actions/cache/save@", "ctest --preset asan"

    def order(self, entry: str, **run: str) -> list[str]:
        return [what for does in steps_that_ran(entry, **run) for what in (self.BUILD, self.SAVE, self.TEST)
                if what in does]

    def test_the_part_that_stores_keeps_its_cache_however_its_tests_end(self) -> None:
        for ends in ("success", "failure", "cancelled"):
            with self.subTest(ends=ends):
                self.assertEqual(self.order("sanitizers-1", breaks_in=self.TEST, ends=ends),
                                 [self.BUILD, self.SAVE, self.TEST])

    def test_a_build_that_fails_stores_what_it_compiled_and_runs_no_test(self) -> None:
        self.assertEqual(self.order("sanitizers-1", breaks_in=self.BUILD), [self.BUILD, self.SAVE])

    def test_a_build_that_runs_out_of_time_stores_nothing_and_runs_no_test(self) -> None:
        self.assertEqual(self.order("sanitizers-1", breaks_in=self.BUILD, ends="cancelled"), [self.BUILD])

    def test_a_part_that_stores_nothing_still_runs_its_tests(self) -> None:
        for entry in sanitizer_entries():
            with self.subTest(entry=entry):
                self.assertEqual(self.order(entry, event="workflow_dispatch"), [self.BUILD, self.TEST])
                if entry != "sanitizers-1":
                    self.assertEqual(self.order(entry), [self.BUILD, self.TEST])

    def test_every_entry_has_compiled_everything_before_it_stores_its_cache(self) -> None:
        for entry in main_linux_entries():
            with self.subTest(entry=entry):
                ran = steps_that_ran(entry)
                compiled = [i for i, does in enumerate(ran) if COMPILES.search(does)]
                self.assertTrue(compiled)
                self.assertTrue(all(compiled[-1] < i for i, does in enumerate(ran) if self.SAVE in does), ran)

    def test_a_rerun_restores_what_the_first_attempt_stored_and_stores_under_a_key_of_its_own(self) -> None:
        steps = {s["name"]: s["with"] for s in workflow()["jobs"]["linux"]["steps"]
                 if str(s.get("uses", "")).startswith("actions/cache/")}
        restore, save = steps["Restore the compiler cache"], steps[SAVE_THE_CACHE]
        first = cache_key("sanitizers-1", save["key"])
        again = cache_key("sanitizers-1", save["key"].replace("github.run_attempt", "'2'"))
        self.assertNotEqual(first, again)
        for entry in sanitizer_entries():
            with self.subTest(entry=entry):
                self.assertTrue(first.startswith(cache_key(entry, restore["restore-keys"])))


if __name__ == "__main__":
    unittest.main()
