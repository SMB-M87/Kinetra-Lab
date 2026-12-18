#!/usr/bin/env python3
"""Turns a red Windows run of CI on main into one issue, and closes that issue at the next green
one (SMB-M87/Kinetra-Lab#504). Every pull request runs both entries of CI's windows job (#1000), so
this catches a break of main that no pull request's run showed, such as a compiler MSYS2 updated
after the last pull request. See tools/ci/README.md.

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

TITLE = "Windows red on main"
LABEL = "now"
WORKFLOW = "ci.yml"
# How many earlier runs of main are searched for the last green Windows run.
LOOKBACK = 30
# How many merged pull requests of the range the issue names.
MAX_LISTED = 30
# The bot that GITHUB_TOKEN writes as, URL-encoded for the query.
BOT = "github-actions%5Bbot%5D"

Api = Callable[..., object]


def windows_jobs(jobs: list[dict]) -> list[dict]:
    """The entries of CI's windows job, named "windows (<MSYSTEM>)"."""
    return [j for j in jobs if str(j.get("name", "")).startswith("windows (")]


def windows_state(jobs: list[dict]) -> str:
    """"red" when an entry failed, "green" when every entry ran and passed, "none" otherwise:
    a docs-only run skips them, and a run cancelled by hand says nothing."""
    entries = windows_jobs(jobs)
    if any(j.get("conclusion") in ("failure", "timed_out") for j in entries):
        return "red"
    if entries and all(j.get("conclusion") == "success" for j in entries):
        return "green"
    return "none"


def failures(jobs: list[dict]) -> list[tuple[str, str]]:
    """Each failed entry with the last step that failed in it: the one that failed the job. An
    earlier failed step is one with continue-on-error, such as the first setup of MSYS2 that a
    stalled mirror failed and its retry repaired, and must not be named as the cause."""
    out = []
    for j in windows_jobs(jobs):
        if j.get("conclusion") not in ("failure", "timed_out"):
            continue
        steps = [s.get("name", "") for s in j.get("steps") or [] if s.get("conclusion") == "failure"]
        out.append((j["name"], steps[-1] if steps else "(no step named)"))
    return out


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
        f"CI's Windows job failed on `main` at {sha[:7]} ([run]({server}/{repo}/actions/runs/{run})).",
        "",
    ]
    lines += [f"- `{name}`: step \"{step}\"" for name, step in failed]
    lines.append("")
    if green:
        lines.append(f"The last green Windows run of `main` was at {green[:7]}; the break is in "
                     f"[{green[:7]}...{sha[:7]}]({server}/{repo}/compare/{green}...{sha}).")
        if pulls:
            shown = ", ".join(pulls[:MAX_LISTED])
            more = f" and {len(pulls) - MAX_LISTED} more" if len(pulls) > MAX_LISTED else ""
            lines.append(f"Pull requests merged in that range: {shown}{more}.")
    else:
        lines.append(f"No green Windows run among the last {LOOKBACK} runs of `main`.")
    lines += [
        "",
        "Every pull request runs both entries, so a break here is usually a compiler or package that "
        "MSYS2 updated since the last green run. Repair it in the next pull request, whose own run "
        f"reproduces it ([docs/windows.md]({server}/{repo}/blob/main/docs/windows.md#continuous-integration)). The setup of "
        "MSYS2 is retried once, so a failure in the step \"MSYS2 again after a stalled mirror\" is a mirror "
        "that stalled twice: rerun the failed jobs.",
        "",
        "This issue closes itself at the next green Windows run of `main`; later red runs add "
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
        if issue.get("title") == TITLE and "pull_request" not in issue:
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
    """Whether a newer run of main has a Windows state of its own. Then this run, a rerun of an
    older one, decides nothing: main's head is what the issue is about."""
    return any(windows_state(jobs_of(api, repo, r["id"])) != "none" for r in runs if r["id"] > run)


def last_green(api: Api, repo: str, runs: list[dict], run: int) -> str | None:
    """The head commit of the newest earlier run of main whose Windows entries all passed,
    among the LOOKBACK runs before this one."""
    for r in [r for r in runs if r["id"] < run][:LOOKBACK]:
        if windows_state(jobs_of(api, repo, r["id"])) == "green":
            return r["head_sha"]
    return None


def watch(api: Api, repo: str, run: int, sha: str, log: Callable[[str], None] = print) -> str | None:
    jobs = jobs_of(api, repo, run)
    state = windows_state(jobs)
    issue = open_issue(api, repo)
    action = decide(state, issue)
    runs = runs_of_main(api, repo) if action else []
    if action and newer_decides(api, repo, runs, run):
        log(f"Windows on {sha[:7]}: {state}, but a newer run of main decides; nothing to do")
        return None
    log(f"Windows on {sha[:7]}: {state}; open issue: {issue or 'none'}; action: {action or 'none'}")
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
            {"body": f"Windows is green again on `main` at {sha[:7]} ([run]({link})). Closing."})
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
