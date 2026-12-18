# Progress page

`build_page.py` writes the progress page: what merged in Kinetra-Lab and Kinetra since the last version, the newest clips of `docs/media/`, and one line per earlier version. The [Site workflow](../../.github/workflows/site.yml) publishes it after CI's run of every push to `main` at [smb-m87.github.io/Kinetra-Lab/progress/](https://smb-m87.github.io/Kinetra-Lab/progress/), next to the [web page](../release/README.md#the-web-page) of the launcher at the root (SMB-M87/Kinetra-Lab#503), `main`'s [coverage report](../coverage/README.md) at `/coverage/` (SMB-M87/Kinetra-Lab#530), and the [newest merge](#the-newest-merge-at-main) at `/main/` (SMB-M87/Kinetra-Lab#1013).

## Table of contents

- [What the page shows](#what-the-page-shows)
- [How it is published](#how-it-is-published)
- [The newest merge at main/](#the-newest-merge-at-main)
- [The first deploy](#the-first-deploy)
- [Build the page locally](#build-the-page-locally)
- [Changing this tool](#changing-this-tool)

[Documentation](../../docs/README.md) · [Release tool](../release/README.md)

## What the page shows

The look was decided with the user on 2026-12-11: one column, system fonts, light or dark by the browser's setting, the launcher's slate blue (`#264c66`) as the only accent, no scripts.

| Part | Where it comes from |
| --- | --- |
| *Newest clips* | The 12 GIFs of Lab's and Kinetra's `docs/media/` that a commit changed last, newest first, as a grid; those changed since the last version are marked *new*. They are copied into `progress/clips/`, Kinetra's with the prefix `kinetra-`. |
| *Merged since vX.Y.Z* | One card per pull request merged since the newest version tag that `main` contains: Lab's from `main`'s first-parent history, Kinetra's from the range of `external/Kinetra` that Lab's pointer moved over since that tag. Each card has the repository, the number, the title as a link, the merge date and two or three sentences of the description's *What and why* (else of *Summary*, else of its first paragraphs), without Markdown. Lab's pointer-only pull requests (branch `chore/kinetra-pointer`) are left out: the Kinetra pull requests they bring in stand there instead. |
| *Earlier versions* | One line per version tag: the link to its release, the date of its commit and the number of pull requests it took in. |
| *Test coverage* in the top bar | A link to `../coverage/`, only when `site.yml` put `main`'s coverage report there (`--coverage`), so it is never dead. |
| *Experiment results* in the top bar | A link to `../bench/`, only when `site.yml` built the [experiment history](../bench/history/README.md) there (`--bench`). |
| *Play the newest merge* in the top bar | A link to `../main/`, only when `site.yml` put [main's newest web build](#the-newest-merge-at-main) there (`--main`). |

A pull request that `gh api` cannot read keeps its card with only its number and link, and the run writes a warning. What is in progress (open pull requests, the `now` and `next` issues), the version's milestone and the videos are later steps of #503.

The game links to the page too: `tools/release/web/head.html` puts *What is new* in the launcher's top-right corner until the first key, click or touch elsewhere, so it never covers a lab; a link that opens a lab directly (`?arg=...`) shows no badge. It points at the page's full address, so it also works from a downloaded `Kinetra-Lab-web.zip`. Like the rest of the game's page, it arrives with the next version's web build.

## How it is published

GitHub Pages holds one site per repository, and every deploy replaces all of it. So `site.yml` is the only workflow that deploys, and it always publishes the whole site:

```mermaid
flowchart LR
    CI["CI of a push to main completed:<br/>after-ci.yml (workflow_run)"] --> BenchData["bench-data: CI's point<br/>→ branch bench-data"]
    BenchData -->|"then calls"| Site
    Version["tag v* or Release's input tag:<br/>release.yml web, web-asset"] -->|"Kinetra-Lab-web.zip on the release,<br/>then calls"| Site
    Site --> Switch{"switch: Pages on, source<br/>GitHub Actions?"}
    Switch -->|no| Notice["notice, nothing built"]
    Switch -->|yes| Unit["site job, concurrency pages"]
    Unit --> Game["the newest version's<br/>Kinetra-Lab-web.zip → /"]
    Unit --> Page["build_page.py from main → /progress/"]
    Unit --> Coverage["CI's newest coverage-report<br/>of main → /coverage/"]
    Unit --> History["bench-data's results.jsonl<br/>→ /bench/"]
    Unit --> Main["CI's newest green kinetra-lab-web<br/>of main, main_page.py → /main/"]
    Game -->|"a release has the zip"| Deploy["deploy-pages"]
    Page --> Deploy
    Coverage --> Deploy
    History --> Deploy
    Main --> Deploy
```

*Takeaway:* a merge publishes the site once, when CI's run of the merge completes, with the merge's page, coverage report and experiment point and without rebuilding the game; a version brings the new game, and the page and the report come along.

- **The game** is the `Kinetra-Lab-web.zip` of the newest non-draft release that has it, by version number, previews included. `release.yml` attaches it to every version (job `web-asset`), so anyone can also download it and serve it offline.
- **The page** is built from `main`, also when a version's run calls the workflow, so it always lists what merged since the newest version.
- **The coverage report** is the `coverage-report` artifact of the newest CI run of a push to `main` in this repository that has one: CI makes it about 20 minutes after a merge, so [after-ci.yml](../../.github/workflows/after-ci.yml) starts when such a run completes (`workflow_run`) and calls `site.yml`, which publishes the site again with the merge's own report. The `switch` job lets through only a CI run of a push to `main` in this repository, and the report is looked up only among those runs, so a pull request's or a fork's never reaches the site. It is unzipped into `/coverage/` as data; nothing in it runs. CI keeps `main`'s report 90 days, so a quiet month does not lose it; without one, the site is published without `/coverage/`, with the notice *No coverage report*, and the page does not link it. So each merge deploys once, about 20 minutes after it lands: `site.yml` has no `push` trigger, because a second deploy at the push only showed the previous merge's report and, before [#957](https://github.com/SMB-M87/Kinetra-Lab/issues/957), doubled the failed publications ([#1001](https://github.com/SMB-M87/Kinetra-Lab/issues/1001)).
- **The experiment history** at `/bench/` is drawn from the branch `bench-data`, to which `after-ci.yml`'s `bench-data` job appends the point CI measured before it calls `site.yml`, whether Pages is on or not ([experiment history](../bench/history/README.md#how-a-point-gets-there)). Without the branch, the site is published without `/bench/` and the page does not link it.
- **One unit.** The `site` job picks the game and the report, builds the page and deploys, in the concurrency group `pages`: one run at a time, and a newer waiting run replaces an older waiting one. So a run that picked the previous version's game, just before a new version attached its zip, can never deploy after the version's own run.
- **Before the user's switch** (Pages on with the source GitHub Actions) the `switch` job writes a notice and nothing is built, so no run makes the `github-pages` environment. While no release has the zip, the `site` job builds the site, keeps it as the artifact `github-pages-<run_attempt>` (one per attempt of the run) and deploys nothing, so the published game never goes offline.
- **By hand:** *Actions* → *Site* → *Run workflow* publishes the site again.

## The newest merge at main/

The root shows the newest version, which can lie weeks behind `main`. So that the user judges new work on the day it merges, in a browser (decided with the user on 2026-12-18, SMB-M87/Kinetra-Lab#1013), `site.yml` also publishes `main`'s newest web build at [smb-m87.github.io/Kinetra-Lab/main/](https://smb-m87.github.io/Kinetra-Lab/main/):

- **Which build.** The `kinetra-lab-web` artifact of CI's newest green run of a push to `main` in this repository, never a pull request's or a fork's. CI keeps it 14 days, and a docs-only push builds none, so `main/` then keeps the newest merge that changed the game. It is unzipped into `site/main/` as data; nothing in it runs.
- **What the page says.** [main_page.py](main_page.py) checks the run's commit (a full sha) and time (GitHub's UTC form) and writes them into the page's title (*Kinetra-Lab main 0123456*) and into a badge in its bottom-left corner: *main at 0123456, built 2026-12-18 12:37 UTC · newest version*, with the commit as a link. Like *What is new*, the badge stays until the first key, click or touch elsewhere, and a link that opens a lab directly (`?arg=...`) shows none; the title stays.
- **No service worker under `main/`.** The newest version's worker at the root drops every cache but its own when it activates, so a second worker under `main/` would empty its cache, and the other way round. So `main_page.py` removes the registration and `sw.js` from `main/`: the newest version stays installable and offline, the newest merge is never kept offline.
- **The links.** `main_page.py` adds *Newest merge* below *What is new* to the root's page, with the same rule for hiding, and the progress page gets *Play the newest merge* (`--main`). The root's worker serves `index.html` cache-first per version, so a visitor whose worker installed before the link existed, the user included, sees *Newest merge* only from the next version on; the progress page and the direct link always work. Anything later injected into the root's page at publish time reaches only first-time visitors the same way.
- **Failures.** No green run with an unexpired build gives a notice, a failed lookup, download or stamp a warning; either way the site is published without `/main/` and the progress page does not link it; a root's page that a worker cached earlier may keep its *Newest merge* link to the missing `/main/` until the next version. Without a game at the root, the step does not run, since the root's link lives in the game's page.
- **Saved data is shared.** `main/` and the root are one origin, and `labs/shared/src/storage_web.cpp` keys `localStorage` by name, not by path. So records, scenes and settings made in `main/` show in the newest version, and a storage format that changed on `main` can rewrite entries the version then misreads. Accepted for now, since `main/` is for judging work in progress; separating the keys is SMB-M87/Kinetra-Lab#1023.

To ask the user to judge work, name this link and at most three things to test ([orchestrate](https://github.com/SMB-M87/Kinetra/blob/main/.agents/skills/orchestrate/SKILL.md)).

## The first deploy

Versions up to `v0.2.2` have no `Kinetra-Lab-web.zip`, so until one has, `site.yml` deploys nothing. Once this tool is on `main`, the user does this once, after the merge:

1. *Settings* → *Pages* → *Build and deployment* → *Source*: **GitHub Actions** (if it is not on yet), and the tag rule `v*` of [the web page](../release/README.md#the-web-page).
2. *Actions* → *Release* → *Run workflow* from `main`, with the input **tag** `v0.2.2`. It builds and tests that version's web page, attaches it to the release as `Kinetra-Lab-web.zip`, and calls `site.yml`, which publishes the game at the root and this page at `/progress/`.

From then on every push to `main` refreshes the page, and every version tag brings its game.

## Build the page locally

```bash
python3 -B tools/progress/build_page.py --out /tmp/site/progress
python3 -m http.server -d /tmp/site   # http://localhost:8000/progress/
```

The checkout needs its whole history and tags (`git fetch --unshallow --tags`), and `gh` must be able to read both repositories.

## Changing this tool

- Tests: `python3 -B -m unittest discover -s tools/progress/tests`, the CTest case `kinetra_progress_page` ([impact table](../verify/impact.md)). They build a Lab and a Kinetra as temporary git repositories and read fixture pull requests, offline; `test_main_page.py` stamps a site made from the real `head.html`.
- The page is plain HTML with its style inline: keep it without scripts, and escape everything that comes from GitHub (`html.escape`).
- `site.yml` runs only from `after-ci.yml`, `release.yml` and *Run workflow*; check a change to it on a branch with *Run workflow* only after the user's go, because it deploys.
- `site.yml` asks for no more than its callers grant: `release.yml` and `after-ci.yml` call it, and GitHub refuses a called workflow at load time when one of its jobs asks for a permission the caller's job lacks, even a job whose `if` is false, while a pull request's CI never loads the callers. A job that writes belongs in the caller, as `after-ci.yml`'s `bench-data` does.
