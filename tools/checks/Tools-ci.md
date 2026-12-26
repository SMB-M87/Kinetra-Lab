# Watching main, and other scripts behind CI

A pull request does not run every check, because the slow ones would hold everyone up. They run after the merge, on the main branch. But who looks at that branch? A script does: when a run there fails, it opens one issue that says what broke and since when, and closes it when the fault is gone. This page explains that watch and the other small scripts behind Lab's checks.

## Table of contents

- [Why main can break](#why-main-can-break)
- [What the watch does](#what-the-watch-does)
- [Reading the issue](#reading-the-issue)
- [Who repairs a break](#who-repairs-a-break)
- [Which run publishes the site](#which-run-publishes-the-site)
- [Changing this tool](#changing-this-tool)
- [Tests](#tests)

[Continuous integration](Work-ci) · [Tools](Tools) · [Documentation index](Home)

## Why main can break

Every pull request is built and tested on Linux and on Windows. Two kinds of faults still slip through:

- **Faults that only the slow checks find**, such as memory errors, a crash on a strange input file, or a fault that only shows after a long time. The [sanitizers, the fuzzer, coverage and the soak tests](Work-ci-jobs#linux) run on `main` only.
- **Faults that come from outside.** The Windows build always takes the newest compiler. If a new one appears after the last pull request, `main` breaks although nobody changed the code.

## What the watch does

```mermaid
flowchart LR
    Run["a run of main ended"] --> How{"how?"}
    How -->|"something failed"| Open{"issue open?"}
    Open -->|no| New["open one issue"]
    Open -->|yes| Quiet["do nothing"]
    How -->|"all passed"| Close["close the issue, if any"]
    How -->|"nothing was built,<br/>or it was cancelled"| Quiet
```

*Takeaway:* the first failure opens the issue "CI red on main", further failures add nothing, and the first good run closes it.

[windows_watch.py](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/ci/windows_watch.py) runs after every run of `main`. Two jobs do not count: `bench`, which only measures, and `checks`, which only repeats what the others said.

A run counts as good only if something was really built and tested. A merge of documentation builds nothing, so it says nothing about whether `main` works.

You can start an old run again. If that one succeeds, it must not close the issue while the newest commit is still broken. So a run decides only when no newer run has a result.

## Reading the issue

The issue names the failed jobs, the step in which each failed, and the commits since the last good run, with their pull requests. The cause is somewhere among those.

Two words in it save time:

- **`(infrastructure)`** means that a step failed which only prepares the machine, such as downloading a compiler. The code is probably fine. If all failures are of this kind, start the failed jobs again. For example, the step "MSYS2 again after a stalled mirror" means that a download stalled twice in a row.
- **`(timed out)`** means that a job ran longer than allowed. The issue names the step that was busy. That usually is a real fault, for instance a test that hangs.

## Who repairs a break

A break of `main` goes before other work. The issue has the label `now`, so the [orchestrator](https://github.com/SMB-M87/Kinetra/wiki/Skills) puts a worker on it first. Until it is closed, the merge script refuses other changes of code. Changes to documentation and a move to a newer Kinetra may still go in.

On Windows, look at the compiler first. The log lists the versions, and a newer one than in the last good run is the usual cause.

## Which run publishes the site

[pages_gate.py](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/ci/pages_gate.py) answers one question after each run of `main`: may this run publish the site? The answer depends on whether the run is the first for its commit or a rerun:

- **A first run** may publish if its commit is `main`'s newest at that moment. When `main` has moved on, it may publish only if it ended green and its commit is newer than the one the site shows. If the tool cannot find out which commit is `main`'s newest, nothing is published, and the next merge makes that good.
- **A rerun** may publish if it ended green, even when `main` has moved on, because only then does it bring a build of the labs that the site did not have. The tool does not ask for the newest commit here.

The commit that the site shows comes from the line "main at …" on the live front page, which [main_page.py](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/progress/main_page.py) puts there. GitHub's own list of deployments is no use for this: it records `main`'s newest commit at the time of publishing, which can be newer than the labs on the page. If the line cannot be read, the run publishes and leaves a warning.

[After a merge](Work-ci-site#when-merges-follow-each-other-quickly) shows where this fits, and why an older run and a rerun count.

## Changing this tool

- **Keep the line "main at …" readable.** `STAMP` in `pages_gate.py` looks for the link to the commit that `main_page.py` writes. Change both together, or every green run publishes, even one older than the site, with a warning.
- **Keep the title "CI red on main".** The watch finds its own issue by it, and Kinetra's `merge_pr.py` looks for the same title (`TITLE` here, `WATCH_TITLES` there). Change both together.
- **A new job that should not count** goes into `IGNORED`.
- **A new step that only prepares the machine** goes into `INFRA_STEPS`, or its failure looks like a fault in the code.
- **The names of the jobs** in `ci.yml`, such as `linux (build-1)`, are read by the script. Rename them there and here.

The scripts need only Python and the GitHub CLI.

## Tests

The tests in `tools/ci/tests` never touch GitHub. Most read the workflow files and play recorded answers; one compiles small pieces of code, and one runs CTest on a few made-up tests.

| Test | Guards |
| --- | --- |
| `test_windows_watch.py` | When the watch opens, closes or stays silent, and what it writes |
| `test_pages_publication.py` | Which runs publish the site, that a pull request never does, and that each publication is built from `main` |
| `test_green_rerun_reaches_root.py` | The labs on the site only move forward, in whatever order the runs end |
| `test_ci_workflow.py` | Both Windows builds stay required, and the workflow tests really run in CI |
| `test_workflow_hardening.py` | The [rules for every workflow](Work-ci#rules-for-every-workflow) |
| `test_prune_branches_workflow.py` | Branches are only deleted when that was meant |
| `test_video_workflow.py` | What the [*Video* workflow](Work-ci-release#videoyml-the-video) renders, keeps, copies or refuses for a version |
| `test_warning_presets.py` | The `graphics` preset [stops on the same warnings](Work-agent-guide-verification#warnings) as `ci`, in every lab's tests that draw and in the engine |
| `test_slow_presets.py` | The soak and slow tests run in CI on Linux and Windows, and [leave their figures in the log](Work-ci-jobs#linux) even when they pass |
| `test_wiki_links_outside_markdown.py` | Links to this wiki in scripts and workflows lead to a page that exists |

CTest runs them all as `kinetra_ci_windows_watch` on Linux. Some need PyYAML and are skipped without it, except in CI, where they must run. The compiling one is skipped without SDL2, and the one that runs CTest without `ctest`. One uses Kinetra's own tests, so it needs the submodule. The links are compared with the branch `wiki`, so fetch that first.

```bash
python3 -B -m unittest discover -s tools/ci/tests
```
