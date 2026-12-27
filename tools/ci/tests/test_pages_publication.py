from __future__ import annotations

import os
import re
import sys
import tempfile
import unittest
from unittest import mock
from pathlib import Path

try:
    import yaml
except ImportError:
    yaml = None

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools" / "ci"))
import pages_gate
WORKFLOWS = ROOT / ".github" / "workflows"
REPO = "owner/lab"
NO_SITE = "http://127.0.0.1:9/"
SITE = "./.github/workflows/site.yml"
PAGES_ON = {"switch": {"on": "true"}}
NEWEST = {"newest": {"publish": "true"}}
NOT_NEWEST = {"newest": {"publish": "false"}}


def load(path: Path) -> dict:
    data = yaml.safe_load(path.read_text(encoding="utf-8"))
    data["on"] = data.pop(True, data.get("on"))
    return data


def workflows() -> dict[str, dict]:
    return {path.name: load(path) for path in sorted(WORKFLOWS.glob("*.yml"))}


def deploys_itself(job: dict) -> bool:
    return any(str(step.get("uses", "")).startswith("actions/deploy-pages@")
               for step in job.get("steps", []))


def calls_site(job: dict) -> bool:
    return job.get("uses") == SITE


class Context:
    def __init__(self, github: dict, inputs: dict | None = None) -> None:
        self.github = github
        self.inputs = inputs or {}
        self.needs: dict[str, dict] = {}

    def get(self, path: str):
        head, _, rest = path.partition(".")
        value = {"github": self.github, "inputs": self.inputs, "needs": self.needs}[head]
        for key in rest.split("."):
            if not isinstance(value, dict):
                return ""
            value = value.get(key)
        return "" if value is None else value


STATUS = re.compile(r"\b(success|failure|cancelled|always)\(\)")


def evaluate(expression: str, context: Context, needs_ok: bool, needs_failed: bool) -> bool:
    text = expression.strip()
    body = re.fullmatch(r"\$\{\{(.*)\}\}", text, re.DOTALL)
    text = body.group(1) if body else text
    if re.search(r"\b(contains|format|endsWith|fromJSON|toJSON|hashFiles|join)\(", text):
        raise AssertionError(f"the test's evaluator does not know this expression: {text}")
    implied = not STATUS.search(text)
    names = {"_ctx": context, "_sw": lambda a, b: str(a or "").lower().startswith(str(b).lower())}
    parts = re.split(r"('[^']*')", text)
    for i in range(0, len(parts), 2):
        part = re.sub(r"\b((?:github|inputs|needs)(?:\.[A-Za-z_][\w-]*)+)",
                      lambda m: f'_ctx.get("{m.group(1)}")', parts[i])
        part = re.sub(r"\bstartsWith\(", "_sw(", part)
        part = part.replace("success()", str(needs_ok)).replace("failure()", str(needs_failed))
        part = part.replace("cancelled()", "False").replace("always()", "True")
        part = re.sub(r"\btrue\b", "True", re.sub(r"\bfalse\b", "False", part))
        part = part.replace("&&", " and ").replace("||", " or ")
        parts[i] = re.sub(r"!(?!=)", " not ", part)
    text = "".join(parts)
    value = bool(eval(" ".join(text.split()), {"__builtins__": {}}, names))
    return value and (needs_ok if implied else True)


def resolve(expression: str, context: Context):
    body = re.fullmatch(r"\s*\$\{\{(.*)\}\}\s*", str(expression), re.DOTALL)
    if not body:
        return expression
    parts = re.split(r"('[^']*')", body.group(1))
    for i in range(0, len(parts), 2):
        parts[i] = re.sub(r"\b((?:github|inputs|needs)(?:\.[A-Za-z_][\w-]*)+)",
                          lambda m: f'_ctx.get("{m.group(1)}")', parts[i])
        parts[i] = parts[i].replace("&&", " and ").replace("||", " or ")
    return eval(" ".join("".join(parts).split()), {"__builtins__": {}}, {"_ctx": context})


def run_jobs(data: dict, context: Context, results: dict[str, str] | None = None,
             outputs: dict[str, dict] | None = None) -> set[str]:
    results = results or {}
    outputs = outputs or {}
    jobs = data["jobs"]
    ended: dict[str, str] = {}
    while len(ended) < len(jobs):
        before = len(ended)
        for name, job in jobs.items():
            if name in ended:
                continue
            needs = job.get("needs", [])
            needs = [needs] if isinstance(needs, str) else needs
            if any(n not in ended for n in needs):
                continue
            context.needs = {n: {"result": ended[n], "outputs": outputs.get(n, {})} for n in needs}
            needs_ok = all(ended[n] == "success" for n in needs)
            needs_failed = any(ended[n] == "failure" for n in needs)
            condition = job.get("if", "success()")
            runs = evaluate(str(condition), context, needs_ok, needs_failed)
            ended[name] = results.get(name, "success") if runs else "skipped"
        assert len(ended) > before, f"jobs wait on needs that never end: {set(jobs) - set(ended)}"
    return {name for name, result in ended.items() if result != "skipped"}


def triggered(data: dict, event: str, ref: str) -> bool:
    on = data["on"]
    if isinstance(on, str):
        on = {on: None}
    elif isinstance(on, list):
        on = {name: None for name in on}
    if event not in on:
        return False
    if event != "push":
        return True
    spec = on["push"] or {}
    if ref.startswith("refs/tags/"):
        return any(re.fullmatch(p.replace("*", ".*"), ref.removeprefix("refs/tags/"))
                   for p in spec.get("tags", []))
    if "tags" in spec and "branches" not in spec:
        return False
    branches = spec.get("branches", ["**"])
    return any(re.fullmatch(p.replace("**", ".*").replace("*", "[^/]*"),
                            ref.removeprefix("refs/heads/")) for p in branches)


def push_context(ref: str) -> Context:
    return Context({"event_name": "push", "ref": ref, "ref_name": ref.split("/")[-1],
                    "repository": REPO, "event": {}})


def workflow_run_context(event: str = "push", branch: str = "main", repo: str = REPO,
                         conclusion: str = "success") -> Context:
    return Context({"event_name": "workflow_run", "ref": "refs/heads/main", "ref_name": "main",
                    "repository": REPO,
                    "event": {"workflow_run": {"event": event, "head_branch": branch,
                                               "conclusion": conclusion,
                                               "head_repository": {"full_name": repo}}}})


def deploys(name: str, data: dict, context: Context, all_data: dict[str, dict],
            results: dict[str, str] | None = None, gate: dict | None = None) -> list[str]:
    found = []
    for job in sorted(run_jobs(data, context, results, {**PAGES_ON, **(gate or NEWEST)})):
        spec = data["jobs"][job]
        if deploys_itself(spec):
            found.append(f"{name}/{job}")
        elif calls_site(spec):
            site = all_data["site.yml"]
            started = run_jobs(site, context, outputs=PAGES_ON)
            found += [f"{name}/{job} -> site.yml/{j}" for j in sorted(started)
                      if deploys_itself(site["jobs"][j])]
    return found


@unittest.skipIf(yaml is None, "PyYAML is not installed")
class OnePublicationPerMerge(unittest.TestCase):
    def setUp(self) -> None:
        self.all = workflows()

    def merge_deploys(self, ci_conclusion: str = "success",
                      results: dict[str, str] | None = None,
                      gate: dict | None = None) -> list[str]:
        found = []
        for name, data in self.all.items():
            if triggered(data, "push", "refs/heads/main"):
                found += deploys(name, data, push_context("refs/heads/main"), self.all)
        ci = self.all["ci.yml"]["name"]
        for name, data in self.all.items():
            on = data["on"] if isinstance(data["on"], dict) else {}
            spec = on.get("workflow_run")
            if spec and ci in spec.get("workflows", []) and "completed" in spec.get("types", []):
                found += deploys(name, data, workflow_run_context(conclusion=ci_conclusion),
                                 self.all, results, gate)
        return found

    def test_a_merge_deploys_the_site_exactly_once(self) -> None:
        self.assertEqual(self.merge_deploys(), ["after-ci.yml/site -> site.yml/site"])

    def test_a_merge_whose_ci_run_failed_still_deploys_once(self) -> None:
        self.assertEqual(self.merge_deploys(ci_conclusion="failure"),
                         ["after-ci.yml/site -> site.yml/site"])

    def test_a_merge_deploys_once_when_its_experiment_point_was_not_appended(self) -> None:
        self.assertEqual(self.merge_deploys(results={"bench-data": "failure"}),
                         ["after-ci.yml/site -> site.yml/site"])

    def test_a_ci_run_the_gate_holds_back_deploys_nothing(self) -> None:
        self.assertEqual(self.merge_deploys(gate=NOT_NEWEST), [])

    def test_a_failed_gate_deploys_nothing(self) -> None:
        self.assertEqual(self.merge_deploys(results={"newest": "failure"}, gate={"newest": {}}),
                         [])

    def test_the_gate_reads_the_ci_runs_own_commit_and_attempt(self) -> None:
        job = self.all["after-ci.yml"]["jobs"]["newest"]
        step = next(s for s in job["steps"] if s.get("id") == "gate")
        self.assertEqual(step["env"]["HEAD_SHA"], "${{ github.event.workflow_run.head_sha }}")
        self.assertEqual(step["env"]["ATTEMPT"], "${{ github.event.workflow_run.run_attempt }}")
        self.assertIn("tools/ci/pages_gate.py", step["run"])
        self.assertIn('--sha "$HEAD_SHA"', step["run"])
        self.assertIn('--attempt "$ATTEMPT"', step["run"])
        self.assertEqual(step["env"]["CONCLUSION"], "${{ github.event.workflow_run.conclusion }}")
        self.assertIn('--conclusion "$CONCLUSION"', step["run"])
        self.assertEqual(step["env"]["SITE"], "https://${{ github.repository_owner }}.github.io/"
                                              "${{ github.event.repository.name }}/")
        self.assertIn('--site "$SITE"', step["run"])
        self.assertEqual(job["outputs"]["publish"], "${{ steps.gate.outputs.publish }}")

    def site_checkout(self, context: Context):
        steps = self.all["site.yml"]["jobs"]["site"]["steps"]
        step = next(s for s in steps if str(s.get("uses", "")).startswith("actions/checkout@"))
        return resolve(step.get("with", {}).get("ref", ""), context)

    def test_after_ci_publishes_from_mains_head_so_the_site_never_goes_back(self) -> None:
        for attempt in (1, 2):
            context = workflow_run_context()
            context.github["event"]["workflow_run"].update(head_sha="c" * 40, run_attempt=attempt)
            self.assertEqual(self.site_checkout(context), "main")

    def test_a_hand_run_of_site_publishes_mains_head(self) -> None:
        context = Context({"event_name": "workflow_dispatch", "ref": "refs/heads/main",
                           "ref_name": "main", "repository": REPO, "event": {}})
        self.assertEqual(self.site_checkout(context), "main")

    def test_the_push_to_main_itself_deploys_nothing(self) -> None:
        for name, data in self.all.items():
            if triggered(data, "push", "refs/heads/main"):
                self.assertEqual(deploys(name, data, push_context("refs/heads/main"), self.all),
                                 [], name)

    def test_every_merge_reaches_after_ci(self) -> None:
        ci = self.all["ci.yml"]
        self.assertEqual(ci["on"]["push"], {"branches": ["main", "integration/**"]})
        run = self.all["after-ci.yml"]["on"]["workflow_run"]
        self.assertEqual(run["workflows"], [ci["name"]])
        self.assertEqual(run["types"], ["completed"])
        self.assertEqual(run["branches"], ["main"])

    def test_a_ci_run_of_a_pull_request_or_a_fork_deploys_nothing(self) -> None:
        after_ci = self.all["after-ci.yml"]
        for context in (workflow_run_context(event="pull_request"),
                        workflow_run_context(branch="feature"),
                        workflow_run_context(repo="someone/fork")):
            self.assertEqual(deploys("after-ci.yml", after_ci, context, self.all), [])

    def test_a_version_tag_deploys_the_site_exactly_once(self) -> None:
        ref = "refs/tags/v1.2.0"
        found = []
        for name, data in self.all.items():
            if triggered(data, "push", ref):
                found += deploys(name, data, push_context(ref), self.all)
        self.assertEqual(found, ["release.yml/site -> site.yml/site"])

    def test_site_is_started_only_by_hand_or_by_a_caller(self) -> None:
        self.assertEqual(set(self.all["site.yml"]["on"]), {"workflow_dispatch", "workflow_call"})

    def test_only_site_yml_deploys_and_only_after_ci_and_release_call_it(self) -> None:
        deployers = {name for name, data in self.all.items()
                     if any(deploys_itself(job) for job in data["jobs"].values())}
        self.assertEqual(deployers, {"site.yml"})
        callers = {name for name, data in self.all.items()
                   if any(calls_site(job) for job in data["jobs"].values())}
        self.assertEqual(callers, {"after-ci.yml", "release.yml"})

    def test_every_deploy_waits_in_the_concurrency_group_pages(self) -> None:
        for name, job in self.all["site.yml"]["jobs"].items():
            if deploys_itself(job):
                self.assertEqual(job.get("concurrency"),
                                 {"group": "pages", "cancel-in-progress": False}, name)


class PagesGate(unittest.TestCase):
    def reason(self, sha: str, main_sha: str, attempt: int, conclusion: str,
               shown: str | None = None) -> str | None:
        return pages_gate.reason_to_skip(sha, main_sha, attempt, conclusion, lambda: shown)

    def test_the_run_of_mains_newest_commit_publishes(self) -> None:
        self.assertIsNone(self.reason("a" * 40, "a" * 40, 1, "failure"))

    def test_a_green_run_that_completes_after_main_moved_on_publishes(self) -> None:
        self.assertIsNone(self.reason("a" * 40, "b" * 40, 1, "success"))

    def test_a_green_run_the_site_already_covers_does_not_publish(self) -> None:
        self.assertIn("already shows ccccccc",
                      self.reason("a" * 40, "b" * 40, 1, "success", shown="c" * 40))

    def test_a_run_that_is_not_green_does_not_publish_after_main_moved_on(self) -> None:
        for conclusion in ("failure", "cancelled"):
            self.assertIn("moved on", self.reason("a" * 40, "b" * 40, 1, conclusion))

    def test_a_rerun_that_ends_green_publishes(self) -> None:
        self.assertIsNone(self.reason("a" * 40, "a" * 40, 2, "success"))

    def test_the_green_rerun_of_2026_12_21_publishes_after_main_moved_on(self) -> None:
        self.assertIsNone(self.reason("2f9c4a6", "493ab0a", 2, "success"))

    def test_a_rerun_that_is_not_green_does_not_publish_again(self) -> None:
        for conclusion in ("failure", "cancelled"):
            self.assertIn("rerun", self.reason("a" * 40, "a" * 40, 2, conclusion))

    def test_the_merges_of_2026_12_22_publish_while_main_moves_on(self) -> None:
        for sha, head in (("fdb1c942", "51e20c88"), ("7376c42b", "51e20c88")):
            self.assertIsNone(self.reason(sha, head, 1, "success"))

    def run_main(self, sha: str, main_sha: str, attempt: str = "1",
                 conclusion: str = "success") -> str:
        with tempfile.TemporaryDirectory() as folder:
            output = Path(folder) / "output"
            output.write_text("", encoding="utf-8")
            before = os.environ.get("GITHUB_OUTPUT")
            os.environ["GITHUB_OUTPUT"] = str(output)
            try:
                code = pages_gate.main(["--repo", REPO, "--sha", sha, "--attempt", attempt,
                                        "--conclusion", conclusion, "--site", NO_SITE,
                                        "--main-sha", main_sha])
            finally:
                if before is None:
                    del os.environ["GITHUB_OUTPUT"]
                else:
                    os.environ["GITHUB_OUTPUT"] = before
            self.assertEqual(code, 0)
            return output.read_text(encoding="utf-8")

    def test_the_step_output_says_whether_to_publish(self) -> None:
        self.assertEqual(self.run_main("a" * 40, "a" * 40), "publish=true\n")
        self.assertEqual(self.run_main("a" * 40, "b" * 40, "1", "failure"), "publish=false\n")
        self.assertEqual(self.run_main("a" * 40, "a" * 40, "3"), "publish=true\n")
        self.assertEqual(self.run_main("a" * 40, "a" * 40, "3", "failure"), "publish=false\n")


    def run_with_gh(self, gh_script: str, sha: str, attempt: str = "1",
                    conclusion: str = "success") -> tuple[int, str]:
        with tempfile.TemporaryDirectory() as folder:
            bin_dir = Path(folder) / "bin"
            bin_dir.mkdir()
            gh = bin_dir / "gh"
            gh.write_text("#!/bin/sh\n" + gh_script, encoding="utf-8")
            gh.chmod(0o755)
            output = Path(folder) / "output"
            output.write_text("", encoding="utf-8")
            saved = {k: os.environ.get(k) for k in ("GITHUB_OUTPUT", "PATH")}
            os.environ["GITHUB_OUTPUT"] = str(output)
            os.environ["PATH"] = f"{bin_dir}{os.pathsep}{saved['PATH'] or ''}"
            try:
                code = pages_gate.main(["--repo", REPO, "--sha", sha, "--attempt", attempt,
                                        "--conclusion", conclusion, "--site", NO_SITE])
            finally:
                for key, value in saved.items():
                    if value is None:
                        os.environ.pop(key, None)
                    else:
                        os.environ[key] = value
            return code, output.read_text(encoding="utf-8")

    def test_the_gate_compares_with_mains_head_as_github_reports_it(self) -> None:
        self.assertEqual(self.run_with_gh(f"echo {'d' * 40}\n", "d" * 40), (0, "publish=true\n"))
        self.assertEqual(self.run_with_gh(f"echo {'e' * 40}\n", "d" * 40, "1", "failure"),
                         (0, "publish=false\n"))

    def test_a_gate_that_cannot_read_mains_head_fails_and_writes_no_output(self) -> None:
        code, output = self.run_with_gh("echo 'HTTP 502' >&2\nexit 1\n", "d" * 40)
        self.assertNotEqual(code, 0)
        self.assertEqual(output, "")

    def test_a_green_rerun_publishes_also_when_mains_head_cannot_be_read(self) -> None:
        self.assertEqual(self.run_with_gh("echo 'HTTP 502' >&2\nexit 1\n", "d" * 40, "2"),
                         (0, "publish=true\n"))

    def test_a_gate_without_gh_fails_with_an_error_line_and_writes_no_output(self) -> None:
        with mock.patch.object(pages_gate.subprocess, "run", side_effect=FileNotFoundError("gh")):
            code, output = self.run_with_gh("exit 0\n", "d" * 40)
        self.assertEqual(code, 1)
        self.assertEqual(output, "")


if __name__ == "__main__":
    unittest.main()
