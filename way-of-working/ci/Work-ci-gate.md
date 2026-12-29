# What a pull request in Lab must pass

Before a change can be merged, one light has to be green. Behind it stand a few quick inspections and, if the change can break anything, a full build on Linux, Windows and for the browser. This page tells what is looked at, how CI decides whether a build is needed, and why a pull request cannot talk its way out of it.

## Table of contents

- [One light](#one-light)
- [The quick inspections](#the-quick-inspections)
- [Can this change break anything?](#can-this-change-break-anything)
- [A step of a merge train](#a-step-of-a-merge-train)
- [Why the pull request does not decide itself](#why-the-pull-request-does-not-decide-itself)
- [New pushes and old runs](#new-pushes-and-old-runs)
- [Caches and pinned versions](#caches-and-pinned-versions)

[Continuous integration](Work-ci) · [Documentation index](Home)

## One light

A change may enter `main` only when `checks` is green. That job tests nothing itself. It looks at the results of the others and says yes in three cases:

- everything was built and tested, and all of it passed: Linux, both Windows builds and the web page;
- the change cannot break the build, and the quick inspections passed;
- it is a [merge train](#a-step-of-a-merge-train), and the full run of its branch passed on the same files.

Anything else is a no, also a job that was cancelled. Only a step of such a train, which does not go into `main` yet, passes without a build it would need, and its light has another name.

There is a trap here. GitHub treats a required job that was *skipped* as passed. So `checks` always runs, even when the whole run is cancelled (`if: always()`), and then it fails.

Keep the names. GitHub's rule for `main` asks for a job called `checks`, and other workflows look for a workflow called `CI`. If you rename either, merging stops or the site no longer updates. An administrator can pass over GitHub's rule, and agents' sessions have that right. So they merge with Kinetra's `merge_pr.py`, which asks for the same light itself.

## The quick inspections

The job `changes` needs no build. It runs for every change, also one that only touches text:

- **No mathematics of its own** in a lab ([mathematics check](Tools-math_check)).
- **No file access** in a lab's logic ([logic file access check](Tools-logic_io)).
- **No comments in the code.** Explanations belong in the documentation ([why](Work-agent-guide#documentation-in-lab)).
- **The explain cards match their source.** The cards that you see in the labs are written in `labs/<lab>/docs/cards.md` and turned into code. Whoever changes a card has to do that step too.
- **Workflows are written correctly.** If a workflow changed, *actionlint* reads all of them. The program is downloaded and compared with a known fingerprint before it runs.
- **Links lead somewhere.** When nothing is built, this job also checks the links in the documentation. Otherwise the jobs `build-1`, `build-2` and `headless` of `linux` do.

The link check fetches the branch `wiki` of both repositories, so that a link from `main` into the wiki is really looked up. The pages on that branch have a check of their own there.

## Can this change break anything?

A full run occupies several machines at once. For a corrected sentence that would be waste. So `changes` asks a script, [needs_build.sh](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/release/needs_build.sh), whether any changed file can matter to the build or to a test. Text, notes for agents and issue forms cannot, with a few exceptions. [Building the zip](Tools-release-zip#does-this-change-need-a-build) has the exact list, because the release asks the same script.

If the answer is no, the builds are skipped and `checks` looks only at this job.

Whenever something goes wrong while deciding, the change counts as one that needs the build. If Kinetra cannot be fetched, or the script stops halfway, the answer stays empty, and the jobs read an empty answer as "build".

A change that only moves Lab to a newer Kinetra is judged by what changed in Kinetra. One case is special: such a change may point at a commit that is not on Kinetra's `main` yet. That happens when a change in Lab waits for one in Kinetra that is still under review. It is then built in full, with a warning, and may be merged only after Kinetra ([how that works](Work-agent-guide#git-with-the-engine-submodule)).

## A step of a merge train

Sometimes several pull requests belong together, or touch the same files. They then ride one *merge train*: each is merged into a shared branch, `integration/<concept>`, and that branch goes into `main` as one pull request. If each step had to wait for a full build before its merge, the others would wait with it.

So a pull request into a branch that starts with `integration/` is not built, whatever it changes. Only the [quick inspections](#the-quick-inspections) run, the links included. After its merge the shared branch gets the full run that a pull request gets, under the light `checks (train)`. A fault thus shows at the step that brought it, and the next step repairs it. The train's own pull request into `main` waits for the last of those runs and takes over its result, or builds everything itself when that run would prove too little. [Kinetra's page on merge trains](https://github.com/SMB-M87/Kinetra/wiki/Work-workflow-lab#merge-trains) has the exact cases. Two things follow for whoever works on a step:

- **Build and test it yourself,** and write the commands and results in the description. Before the merge CI gives no evidence that a step even compiles, or that the formatter agrees with it.
- **Open the train's pull request after the last step is merged.** Each step that is merged while it is open cancels its run and starts a new one.

The light of a step is called `checks (train step)`, and that name is a lock. A step can end up aimed at `main` after all: someone changes its target, or GitHub does so when the shared branch is deleted. Its green light would then stand for a build that never happened. Because `main` asks for `checks`, and the step never got a light of that name, it is refused. Changing the target starts no new run. Merge `main` into the step's branch and push; then the full run follows.

## Why the pull request does not decide itself

Suppose a pull request changed the script so that it always says "no build needed". It would then skip its own tests. To prevent that, CI takes the script from `main` and not from the pull request. That copy has been reviewed, and it is the newest, also for a branch that was started long ago.

The new copy has to pass a test as well. A pull request that changes the script must get "build" from its *own* copy too. Otherwise a broken copy would be merged and would then decide for everyone.

The two checks on mathematics and on file access do use the pull request's own script and list. Their lists may not grow compared with `main`, and any change to them is visible in the review.

For the same reason CI never fetches anything by a name that the pull request chose. It takes the commit it needs from the checkout that GitHub made. Otherwise someone could make a run with access to the cache execute code that nobody looked at.

## New pushes and old runs

If you push again to a pull request, the run of the push before it is cancelled. Nobody needs that result any more.

On `main`, and on the shared branch of a merge train, every run finishes. Each belongs to a merge, and if one breaks something you want to know which. It is not enough to switch cancelling off. With one shared queue GitHub keeps only the newest waiting run, so a third merge would push out the second. That is why each of these runs has a queue of its own.

## Caches and pinned versions

Compiling everything takes long, so a program called ccache keeps what was compiled before. Every run may use the cache of `main`, and each run on `main` stores a new one. A pull request stores one only when it had to compile at least a tenth of the files anew, for instance after a change to a header that many files use. Its next push then finds that work done. In other cases a copy would gain little, and GitHub has only 10 GB: too many copies push out the cache of `main` that everybody uses.

Jobs that build the same thing share one cache, and only the first of them stores it: the parts of the [Linux build and of the sanitizers](Work-ci-jobs#linux), and those of each [Windows compiler](Work-ci-jobs#windows).

`CCACHE_MAXSIZE` limits each cache. One that is smaller than the build throws files away before the next run can use them, and much of the project is then compiled again every time. A run also stores its new files beside the old ones, so the limit needs room above one full build. A full build of the sanitizers is about 290 MB and may hold 400 MB; one of coverage is about 330 MB and may hold 600 MB, room for the new files of several merges. The full builds on Linux and Windows may hold 250 MB, the others 100 MB.

Tools that judge the code have a fixed version, so that a run today and one tomorrow say the same:

| Setting in `ci.yml` | Fixes | Change it together with |
| --- | --- | --- |
| `CLANG_FORMAT_VERSION` | The formatter | Kinetra's `ci.yml`, and `clang_format_version` in Kinetra's `tools/cloud_setup.sh` |
| `GCOVR_VERSION` | The [coverage report](Tools-coverage) | |
| `EMSDK_VERSION` | The compiler for the [web page](Tools-release-web) | `release.yml`, and Kinetra's `ci.yml` |

Lab's own `tools/cloud_setup.sh` reads the formatter's version from the line in `ci.yml`. Leave that line's form as it is, with its two spaces in front.
