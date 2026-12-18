"""Tests of how often a merge publishes the Pages site (SMB-M87/Kinetra-Lab#1001): every workflow
of the repository is read, each job's `if` is evaluated for the events one merge, one version tag
and one CI run of a pull request start, and the jobs that would deploy Pages are counted. A test
fails when a merge would deploy twice or never, or when a deploy could run outside the concurrency
group `pages`."""

from __future__ import annotations

import re
import unittest
from pathlib import Path

try:
    import yaml
except ImportError:  # PyYAML is on GitHub's runners; a machine without it skips, CI fails
    yaml = None

ROOT = Path(__file__).resolve().parents[3]
WORKFLOWS = ROOT / ".github" / "workflows"
REPO = "owner/lab"
SITE = "./.github/workflows/site.yml"
# site.yml deploys only when its job switch found Pages publishing from Actions: assume it does.
PAGES_ON = {"switch": {"on": "true"}}


def load(path: Path) -> dict:
    # PyYAML reads the key `on` as True.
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
    """The values of github.*, inputs.* and needs.* that a job's `if` reads."""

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
        # GitHub compares null as equal to '': an input of another event is empty.
        return "" if value is None else value


STATUS = re.compile(r"\b(success|failure|cancelled|always)\(\)")


def evaluate(expression: str, context: Context, needs_ok: bool, needs_failed: bool) -> bool:
    """Evaluates a job's `if` as GitHub does for the operators the workflows use: ==, !=, !, &&,
    ||, parentheses, startsWith and the status functions. Without a status function, success()
    is implied."""
    text = expression.strip()
    body = re.fullmatch(r"\$\{\{(.*)\}\}", text, re.DOTALL)
    text = body.group(1) if body else text
    if re.search(r"\b(contains|format|endsWith|fromJSON|toJSON|hashFiles|join)\(", text):
        raise AssertionError(f"the test's evaluator does not know this expression: {text}")
    implied = not STATUS.search(text)
    names = {"_ctx": context, "_sw": lambda a, b: str(a or "").lower().startswith(str(b).lower())}
    # Rewrite only outside the string literals, so that 'true' stays a string.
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
    value = bool(eval(" ".join(text.split()), {"__builtins__": {}}, names))  # a workflow of this repository
    return value and (needs_ok if implied else True)


def run_jobs(data: dict, context: Context, results: dict[str, str] | None = None,
             outputs: dict[str, dict] | None = None) -> set[str]:
    """The jobs of one run that start, in the order of their needs; a job that runs ends with the
    result `results` gives it, success by default, and the outputs `outputs` gives it, none by
    default."""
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
        # A need that names no job, or a cycle, would otherwise loop forever.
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
            results: dict[str, str] | None = None) -> list[str]:
    """The deploys of Pages that one run of a workflow makes, each as `workflow/job`; a job that
    calls site.yml deploys when site.yml's own jobs let it, with the caller's context."""
    found = []
    for job in sorted(run_jobs(data, context, results, PAGES_ON)):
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
                      results: dict[str, str] | None = None) -> list[str]:
        """Every deploy one merge makes: the runs its push to main starts, and After CI's run
        when CI's run of that push completes."""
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
                                 self.all, results)
        return found

    def test_a_merge_deploys_the_site_exactly_once(self) -> None:
        self.assertEqual(self.merge_deploys(), ["after-ci.yml/site -> site.yml/site"])

    def test_a_merge_whose_ci_run_failed_still_deploys_once(self) -> None:
        # workflow_run `completed` fires for any conclusion; the site keeps the last merge's page.
        self.assertEqual(self.merge_deploys(ci_conclusion="failure"),
                         ["after-ci.yml/site -> site.yml/site"])

    def test_a_merge_deploys_once_when_its_experiment_point_was_not_appended(self) -> None:
        self.assertEqual(self.merge_deploys(results={"bench-data": "failure"}),
                         ["after-ci.yml/site -> site.yml/site"])

    def test_the_push_to_main_itself_deploys_nothing(self) -> None:
        for name, data in self.all.items():
            if triggered(data, "push", "refs/heads/main"):
                self.assertEqual(deploys(name, data, push_context("refs/heads/main"), self.all),
                                 [], name)

    def test_every_merge_reaches_after_ci(self) -> None:
        # After CI publishes only when CI ran on the push: a path or branch filter on CI's push
        # would leave such a merge unpublished.
        ci = self.all["ci.yml"]
        self.assertEqual(ci["on"]["push"], {"branches": ["main"]})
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


if __name__ == "__main__":
    unittest.main()
