#!/usr/bin/env python3
"""Turns a red run of CI on main into one issue, and closes that issue at the next green one
(SMB-M87/Kinetra-Lab#504, widened to every job by SMB-M87/Kinetra#429). Every pull request runs
both entries of CI's windows job (#1000) but none of the sanitizers, the fuzzer, coverage or the
soak and slow tests, so this catches a break of main that no pull request's run showed: one that
only those show, or a compiler MSYS2 updated after the last pull request. While the issue is
open, Kinetra's merge_pr.py merges only its repair. See tools/ci/README.md.

Usage: tools/ci/windows_watch.py --repo OWNER/NAME --run RUN_ID --sha HEAD_SHA

It reads the run's jobs and the earlier runs of main with `gh api`, and writes only issues.
Exit codes: 0 done (also when nothing was to do); 1 a call to GitHub failed.
"""

from __future__ import annotations

import argparse
import json
import subprocess
import sys
from typing import Callable

TITLE = "CI red on main"
# Titles the watch used before; an open issue with one of them is still the watch's issue.
OLD_TITLES = ("Windows red on main",)
# Jobs that never turn main red: the benchmark, and the gate that only repeats the others.
IGNORED = ("bench", "checks")
# Steps that only set up the machine: a failure there is infrastructure, repaired by a rerun.
INFRA_STEPS = ("Set up job", "Install ", "MSYS2", "Restore ", "Save ", "Run actions/checkout",
               "Fetch the Kinetra submodule", "Trust the workspace", "Ninja", "Upload ")
LABEL = "now"
WORKFLOW = "ci.yml"
# How many earlier runs of main are searched for the last green run.
LOOKBACK = 30
# How many merged pull requests of the range the issue names.
MAX_LISTED = 30
# The bot that GITHUB_TOKEN writes as, URL-encoded for the query.
BOT = "github-actions%5Bbot%5D"

Api = Callable[..., object]


RED = ("failure", "timed_out")
NO_STEP = "(no step named)"
TIMED_OUT = "(timed out)"


def watched_jobs(jobs: list[dict]) -> list[dict]:
    """The jobs that can turn main red: every job of the run but IGNORED."""
    return [j for j in jobs if str(j.get("name", "")) not in IGNORED]


def is_build(job: dict) -> bool:
    name = str(job.get("name", ""))
    return name.startswith(("linux (", "windows (")) and "${{" not in name


def main_state(jobs: list[dict]) -> str:
    """"red" when a watched job failed; "green" when every watched job passed or was skipped and
    the build ran (a linux or windows entry passed); "none" otherwise: a docs-only run skips the
    build, and a run cancelled by hand says nothing."""
    watched = watched_jobs(jobs)
    if any(j.get("conclusion") in RED for j in watched):
        return "red"
    if (all(j.get("conclusion") in ("success", "skipped") for j in watched)
            and any(is_build(j) and j.get("conclusion") == "success" for j in watched)):
        return "green"
    return "none"


def failures(jobs: list[dict]) -> list[tuple[str, str]]:
    """Each failed job with the last step that failed in it, preferring one that is not
    infrastructure: the one that failed the job. An
    earlier failed step is one with continue-on-error, such as the first setup of MSYS2 that a
    stalled mirror failed and its retry repaired, and must not be named as the cause."""
    out = []
    for j in watched_jobs(jobs):
        if j.get("conclusion") not in RED:
            continue
        steps = [s.get("name", "") for s in j.get("steps") or [] if s.get("conclusion") == "failure"]
        # A setup step that failed after the break (a cache save or an upload under !cancelled())
        # is not the cause: name the last failed step that is not one, when there is one.
        cause = [step for step in steps if not is_infra(step)] or steps
        if j.get("conclusion") == "timed_out" and not cause:
            # The job ran past its timeout-minutes: the step that was running ends cancelled. A
            # hung test or a soak run that outgrew the job is a break, not infrastructure.
            running = [s.get("name", "") for s in j.get("steps") or [] if s.get("conclusion") == "cancelled"]
            cause = [f"{running[-1]} (timed out)" if running else TIMED_OUT]
        out.append((j["name"], cause[-1] if cause else NO_STEP))
    return out


def is_infra(step: str) -> bool:
    """A failure in a step that sets up the machine, or in no step at all (a lost runner)."""
    if step.endswith("(timed out)"):
        return step != TIMED_OUT and step.startswith(INFRA_STEPS)
    return step == NO_STEP or step.startswith(INFRA_STEPS)


def decide(state: str, open_issue: int | None) -> str | None:
    """"open" for a red run without an open issue, "close" for a green run with one; None
    otherwise, so a later red run never opens a second issue."""
    if state == "red" and open_issue is None:
        return "open"
    if state == "green" and open_issue is not None:
        return "close"
    return None


def merged_pulls(commits: list[dict]) -> list[str]:
    """The pull requests merged in a range, as "#<n>", from their merge commits' subjects."""
    out = []
    for c in commits:
        subject = c.get("commit", {}).get("message", "").split("\n", 1)[0]
        if subject.startswith("Merge pull request #"):
            out.append(subject.split()[3])
    return out


def issue_body(repo: str, run: int, sha: str, failed: list[tuple[str, str]],
               green: str | None, pulls: list[str]) -> str:
    server = "https://github.com"
    lines = [
        f"CI failed on `main` at {sha[:7]} ([run]({server}/{repo}/actions/runs/{run})).",
        "",
    ]
    lines += [f"- `{name}`: step \"{step}\"" + (" (infrastructure)" if is_infra(step) else "")
              for name, step in failed]
    lines.append("")
    if failed and all(is_infra(step) for _, step in failed):
        lines += ["Every failure is infrastructure: a step that sets up the machine, or a lost runner. "
                  "The repair is a rerun of the failed jobs, not a worker.", ""]
    if green:
        lines.append(f"The last green run of `main` was at {green[:7]}; the break is in "
                     f"[{green[:7]}...{sha[:7]}]({server}/{repo}/compare/{green}...{sha}).")
        if pulls:
            shown = ", ".join(pulls[:MAX_LISTED])
            more = f" and {len(pulls) - MAX_LISTED} more" if len(pulls) > MAX_LISTED else ""
            lines.append(f"Pull requests merged in that range: {shown}{more}.")
    else:
        lines.append(f"No green run among the last {LOOKBACK} runs of `main`.")
    lines += [
        "",
        "A pull request runs both Windows entries but neither the sanitizers, the fuzzer, coverage "
        "nor the soak and slow tests; `main` runs them all. A Windows break here is usually a compiler "
        "or package that MSYS2 updated since the last green run. Repair it in the next pull request, "
        "which says `Closes` this issue: while it is open, Kinetra's `merge_pr.py` merges only that "
        "repair, docs-only and pointer-only pull requests. Its own run reproduces a Windows break "
        f"([docs/windows.md]({server}/{repo}/blob/main/docs/windows.md#continuous-integration)); a manual "
        "run of CI on its branch runs the jobs of `main`. The setup of MSYS2 is retried once, so a failure "
        "in the step \"MSYS2 again after a stalled mirror\" is a mirror that stalled twice: rerun the failed jobs.",
        "",
        "This issue closes itself at the next green run of `main`; later red runs add "
        "nothing to it. Opened by `windows-watch` in `.github/workflows/after-ci.yml`.",
    ]
    return "\n".join(lines)


def gh_api(path: str, method: str = "GET", fields: dict | None = None) -> object:
    cmd = ["gh", "api", "-X", method, path]
    data = None
    if fields is not None:
        cmd += ["--input", "-"]
        data = json.dumps(fields)
    out = subprocess.run(cmd, input=data, capture_output=True, text=True, check=True).stdout
    return json.loads(out) if out.strip() else None


def open_issue(api: Api, repo: str) -> int | None:
    issues = api(f"repos/{repo}/issues?state=open&creator={BOT}&per_page=100")
    for issue in issues or []:
        if issue.get("title") in (TITLE, *OLD_TITLES) and "pull_request" not in issue:
            return int(issue["number"])
    return None


def jobs_of(api: Api, repo: str, run: int) -> list[dict]:
    return api(f"repos/{repo}/actions/runs/{run}/jobs?per_page=100&filter=latest")["jobs"]


def runs_of_main(api: Api, repo: str) -> list[dict]:
    """The newest completed CI runs of pushes to main, newest first: room for LOOKBACK runs
    before this one and for the runs that completed after it."""
    runs = api(f"repos/{repo}/actions/workflows/{WORKFLOW}/runs"
               f"?branch=main&event=push&status=completed&per_page={LOOKBACK + 20}")["workflow_runs"]
    return sorted(runs, key=lambda r: r["id"], reverse=True)


def newer_decides(api: Api, repo: str, runs: list[dict], run: int) -> bool:
    """Whether a newer run of main has a state of its own. Then this run, a rerun of an older
    one, decides nothing: main's head is what the issue is about."""
    return any(main_state(jobs_of(api, repo, r["id"])) != "none" for r in runs if r["id"] > run)


def last_green(api: Api, repo: str, runs: list[dict], run: int) -> str | None:
    """The head commit of the newest earlier green run of main, among the LOOKBACK runs before
    this one."""
    for r in [r for r in runs if r["id"] < run][:LOOKBACK]:
        if main_state(jobs_of(api, repo, r["id"])) == "green":
            return r["head_sha"]
    return None


def watch(api: Api, repo: str, run: int, sha: str, log: Callable[[str], None] = print) -> str | None:
    jobs = jobs_of(api, repo, run)
    state = main_state(jobs)
    issue = open_issue(api, repo)
    action = decide(state, issue)
    runs = runs_of_main(api, repo) if action else []
    if action and newer_decides(api, repo, runs, run):
        log(f"main on {sha[:7]}: {state}, but a newer run of main decides; nothing to do")
        return None
    log(f"main on {sha[:7]}: {state}; open issue: {issue or 'none'}; action: {action or 'none'}")
    if action == "open":
        green = last_green(api, repo, runs, run)
        pulls = []
        if green:
            compare = api(f"repos/{repo}/compare/{green}...{sha}")
            pulls = merged_pulls(compare.get("commits", []))
        body = issue_body(repo, run, sha, failures(jobs), green, pulls)
        made = api(f"repos/{repo}/issues", "POST", {"title": TITLE, "body": body, "labels": [LABEL]})
        log(f"Opened #{made['number']}")
    elif action == "close":
        link = f"https://github.com/{repo}/actions/runs/{run}"
        api(f"repos/{repo}/issues/{issue}/comments", "POST",
            {"body": f"CI is green again on `main` at {sha[:7]} ([run]({link})). Closing."})
        api(f"repos/{repo}/issues/{issue}", "PATCH", {"state": "closed", "state_reason": "completed"})
        log(f"Closed #{issue}")
    return action


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--repo", required=True)
    parser.add_argument("--run", required=True, type=int)
    parser.add_argument("--sha", required=True)
    args = parser.parse_args(argv)
    try:
        watch(gh_api, args.repo, args.run, args.sha)
    except subprocess.CalledProcessError as e:
        print(f"::error title=windows-watch::gh api failed: {e.stderr.strip()[:500]}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
