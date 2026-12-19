# CI tools

`windows_watch.py` watches every CI run of `main`. Every pull request runs both entries of CI's `windows` job (SMB-M87/Kinetra-Lab#1000), but none of the `linux` entries `sanitizers`, `fuzz` and `coverage` or the soak and slow tests; `main` runs them all. So the watch (SMB-M87/Kinetra-Lab#504, widened from the Windows entries to every job by SMB-M87/Kinetra#429) catches a break of `main` that no pull request's run showed: one that only those jobs show, or a compiler that MSYS2 updated after the last pull request. The script turns that red run into one issue, `CI red on main`, and closes the issue again at the next green run. While it is open, Kinetra's [merge_pr.py](https://github.com/SMB-M87/Kinetra/wiki/Tools#merge_prpy) merges only its repair, docs-only and pointer-only pull requests.

## Table of contents

- [Which Windows entries run](#which-windows-entries-run)
- [What the watch does](#what-the-watch-does)
- [Who repairs a break](#who-repairs-a-break)
- [Decisions](#decisions)
- [Changing this tool](#changing-this-tool)
- [Tests](#tests)

[Documentation](Home) · [Windows](Shared-windows#continuous-integration) · [CI workflow](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/ci.yml) · [After CI](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/after-ci.yml)

## Which Windows entries run

| Run | `windows (CLANG64)` | `windows (UCRT64)` |
| --- | --- | --- |
| Pull request that builds | yes | yes |
| Push to `main`, manual run | yes | yes |

The `windows` job of [ci.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/ci.yml) runs both entries whenever it runs; a pull request that `changes` proves docs-only skips it. The required `checks` needs both. Only `main` and a manual run add the soak and slow tests ([docs/windows.md](Shared-windows#continuous-integration)).

## What the watch does

```mermaid
flowchart LR
    R["CI run of a push<br/>to main completed"] --> S{"jobs but bench<br/>and checks"}
    S -->|"one failed"| O{"open issue?"}
    O -->|no| N["open 'CI red on main'<br/>(label now, the range)"]
    O -->|yes| Q[nothing]
    S -->|"all passed"| C{"open issue?"}
    C -->|yes| X["comment and close"]
    C -->|no| Q
    S -->|"build skipped or a job cancelled"| Q
```

*Takeaway:* one red run opens one issue; later red runs add nothing, and the next green run closes it.

The [After CI](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/after-ci.yml) workflow's job `windows-watch` runs it after every completed CI run of a push to `main`, one at a time. It watches every job of the run but `bench`, which never turns `main` red, and `checks`, which only repeats the others. A run is red when a watched job failed or timed out; green when every watched job passed or was skipped and a `linux` or `windows` entry passed; otherwise it says nothing (a docs-only run skips the build, a cancelled job gives no verdict). A run decides only when no newer run of `main` has a result of its own: a rerun of an older run neither closes the issue while `main`'s head is red nor opens one while it is green. The issue names the failed jobs and the step that failed each (the last failed step that is not a setup step, so a cache save or an upload that fails after a break does not hide it; otherwise the last failed step: an earlier one is the first setup attempt, which `continue-on-error` lets the retry repair), and the range of commits since the last green run of `main` (searched among the last 30 runs), with the pull requests merged in it. That range can hold several merges, because a docs-only merge's run skips the build. A failure in a step that only sets up the machine (`INFRA_STEPS`: installs, the MSYS2 setup, caches, the checkout, uploads) or in no step at all (a lost runner) is marked `(infrastructure)`; when every failure is, the issue says that the repair is a rerun of the failed jobs, not a worker. A job that ran past its `timeout-minutes` has no failed step: it is named by the step that was running, marked `(timed out)`, and counts as a break (a hung test, a soak run that outgrew the job) unless that step sets up the machine. Runs of `main` do not cancel each other, so every merge commit's run finishes (#915).

The setup of MSYS2 in CI is tried twice, 10 minutes each within the job's 45, since its mirrors stall now and then (four runs on 2026-12-11), so the step "MSYS2 again after a stalled mirror" in the issue means a mirror stalled twice: rerunning the failed jobs is the repair.

## Who repairs a break

The issue carries the label `now`, so the orchestrator sees it at its next check-in and starts a worker on it as the next pull request, before other code pull requests merge. The worker's pull request runs both entries, so its own run reproduces the break; when MSYS2 updated a compiler or package since the last green run, that is the usual cause. Once that merges and `main`'s next run is green, the watch closes the issue.

## Decisions

| Decision | Choice | Why |
| --- | --- | --- |
| Entries per pull request | Both, UCRT64 and CLANG64, as on `main` | Decided with the user on 2026-12-18 (SMB-M87/Kinetra#428, SMB-M87/Kinetra-Lab#1000), replacing CLANG64 alone (#882): `main` was red on `windows (UCRT64)` for 18 runs in a row, from 2026-12-17 23:24 to 2026-12-18 07:47 UTC, while 17 pull requests merged (#970, repaired by #988 for g++ 16). MSYS2 is rolling and installs with `update: true`, so a new compiler shows in the next pull request instead of as a break of `main` nobody made. The saving of #882 was job minutes, free on a public repository; the entries run side by side, so the wait grows only by their difference |
| Who finds a break of `main` | This watch, one issue at a time | A red run of `main` was seen by chance before |
| Which jobs | Every job of CI on `main` but `bench` and `checks` (SMB-M87/Kinetra#429) | 18 runs of `main` in a row were red on 2026-12-17/18 while 17 pull requests merged; the sanitizers, fuzzer, coverage and soak tests run only on `main` too. `bench` never turns `main` red; `checks` only repeats the others |
| Title | `CI red on main`; an open `Windows red on main` still counts | Kinetra's `merge_pr.py` refuses other merges while an issue with either title is open |
| Permissions | `issues: write`, with `contents: read` and `actions: read` for the reads | Its only write is the issue |
| No second issue | A red run while the issue is open writes nothing | The range in the issue already starts at the last green run |
| Only main's newest decision counts | A run with a newer run of `main` that has a result decides nothing | A rerun of an older run would otherwise close the issue while `main`'s head is red (review of #882) |

## Changing this tool

The script needs only Python's standard library and `gh`. Keep the title `TITLE` stable: the watch finds its open issue by that title (or one of `OLD_TITLES`) among the issues of `github-actions[bot]`, and Kinetra's `merge_pr.py` looks for the same titles (`WATCH_TITLES`); change both together. The names of the build entries come from the `linux` and `windows` jobs' `name: linux (<check>)` and `name: windows (<MSYSTEM>)` in `ci.yml`; a new job that never turns `main` red goes into `IGNORED`, a new setup step into `INFRA_STEPS`.

## Tests

`tests/test_windows_watch.py` runs the watch against recorded job lists through a stub of `gh api` that records the writes: a red run opens one issue with the range and the pull requests, a red run with an open issue writes nothing, a green run closes it, a cancelled or docs-only run writes nothing, a setup that stalled twice counts as red and is named, a break after a repaired first setup names the break, and a rerun of an older run decides nothing; the issue's link to [Windows](Shared-windows#continuous-integration) must name a live page and heading on `origin/wiki`. `tests/test_wiki_links_outside_markdown.py` (SMB-M87/Kinetra-Lab#1084) guards the wiki links that `check_docs.py` does not read: every link to Lab's wiki in a tracked file that is not Markdown, templated ones included, must name a live page and heading on `origin/wiki`, not a `moved/` stub. Both skip without an `origin/wiki` ref and fail without one in CI, where the *Documentation links* step fetches it and sets `KINETRA_WIKI_FETCH=1`. `tests/test_ci_workflow.py` reads `ci.yml` and runs the `checks` script under bash: the `windows` matrix stays the literal pair `[UCRT64, CLANG64]` with no include or exclude, no pull request label decides a job, every output of `changes` that a job reads exists, and `checks` fails a build run without both entries green. It also guards that these tests run where they should: every Linux entry of `main` that runs CTest and installs Python also installs `python3-yaml`, so the PyYAML tests are not skipped there (SMB-M87/Kinetra-Lab#1026); a `cmake --workflow` step, such as `fuzz`'s, counts as running CTest (SMB-M87/Kinetra-Lab#1031). It skips without `python3-yaml`. `tests/test_prune_branches_workflow.py` guards the safety of the `prune-branches` workflow (SMB-M87/Kinetra#443): it evaluates the workflow's `DRY_RUN` for each event and runs its step in bash with a stand-in for `python3`, so a pull request and a run by hand with the default only read, the weekly run and a run by hand with `dry_run` false delete, no other event starts it, a failing script fails the step, and the script comes from the Kinetra commit Lab records; it needs PyYAML and skips without it outside CI. `tests/test_pages_publication.py` guards how often the Pages site is published (SMB-M87/Kinetra-Lab#1001): it reads every workflow, evaluates each job's `if` for the runs a merge, a version tag and a pull request's or a fork's CI run start, and counts the jobs that deploy, with the output of `newest`'s gate (`pages_gate.py`, SMB-M87/Kinetra-Lab#1039), so a merge deploys exactly once, after its CI run (also when that run or the experiment point failed), a run the gate holds back or a failed gate deploys nothing, the merges of 2026-12-18 that published 482def6 four times publish each commit once after its own run, a rerun never, a version tag exactly once, the push itself and a pull request's or a fork's run never, only `site.yml` deploys, only `after-ci.yml` and `release.yml` call it, and every deploy waits in the concurrency group `pages`; it needs PyYAML too. `tests/test_workflow_hardening.py` (#1107), Kinetra's test run against Lab's workflows, holds the [rules for every workflow](Work-ci#rules-for-every-workflow): every workflow declares its permissions, none grants write to all its jobs at the top, one with none at the top grants on its jobs; an action from outside GitHub is pinned to a full commit SHA with its version; Lab's real *Decide* script runs actionlint for a changed, deleted or unknown workflow change and skips it otherwise; and an archive with another checksum never runs. It imports from `external/Kinetra/tools/tests/`, so it needs the submodule. CTest runs every file in `tests/` as `kinetra_ci_windows_watch` on Linux.

```bash
python3 -B -m unittest discover -s tools/ci/tests
```
