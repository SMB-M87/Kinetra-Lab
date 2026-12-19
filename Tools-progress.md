# Progress page

`build_page.py` writes the progress page: what merged in Kinetra-Lab and Kinetra since the last version, the newest clips of `docs/media/`, and one line per earlier version. The [Site workflow](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/site.yml) publishes it after CI's run of every push to `main` at [smb-m87.github.io/Kinetra-Lab/progress/](https://smb-m87.github.io/Kinetra-Lab/progress/), next to the [web page](Tools-release#the-web-page) of the launcher at the root, which shows [`main`'s newest merge](#the-root-shows-main) (SMB-M87/Kinetra-Lab#503, #1013), and `main`'s [coverage report](Tools-coverage) at `/coverage/` (SMB-M87/Kinetra-Lab#530).

## Table of contents

- [What the page shows](#what-the-page-shows)
- [How it is published](#how-it-is-published)
- [The root shows main](#the-root-shows-main)
- [The first deploy](#the-first-deploy)
- [Build the page locally](#build-the-page-locally)
- [Changing this tool](#changing-this-tool)

[Documentation](Home) · [Release tool](Tools-release)

## What the page shows

The look was decided with the user on 2026-12-11: one column, system fonts, light or dark by the browser's setting, the launcher's slate blue (`#264c66`) as the only accent, no scripts.

| Part | Where it comes from |
| --- | --- |
| *Newest clips* | The 12 GIFs of Lab's and Kinetra's `docs/media/` that a commit changed last, newest first, as a grid; those changed since the last version are marked *new*. They are copied into `progress/clips/`, Kinetra's with the prefix `kinetra-`. |
| *Merged since vX.Y.Z* | One card per pull request merged since the newest version tag that `main` contains: Lab's from `main`'s first-parent history, Kinetra's from the range of `external/Kinetra` that Lab's pointer moved over since that tag. Each card has the repository, the number, the title as a link, the merge date and two or three sentences of the description's *What and why* (else of *Summary*, else of its first paragraphs), without Markdown. Lab's pointer-only pull requests (branch `chore/kinetra-pointer`) are left out: the Kinetra pull requests they bring in stand there instead. |
| *Earlier versions* | One line per version tag: the link to its release, the date of its commit and the number of pull requests it took in. |
| *Test coverage* in the top bar | A link to `../coverage/`, only when `site.yml` put `main`'s coverage report there (`--coverage`), so it is never dead. |
| *Experiment results* in the top bar | A link to `../bench/`, only when `site.yml` built the [experiment history](Tools-bench-history) there (`--bench`). |

A pull request that `gh api` cannot read keeps its card with only its number and link, and the run writes a warning. What is in progress (open pull requests, the `now` and `next` issues), the version's milestone and the videos are later steps of #503.

The game links to the page too: `tools/release/web/head.html` puts *What is new* in the launcher's top-right corner until the first key, click or touch elsewhere, so it never covers a lab; a link that opens a lab directly (`?arg=...`) shows no badge. It points at the page's full address, so it also works from a downloaded `Kinetra-Lab-web.zip`. Like the rest of the game's page, it arrives with the next merge's web build.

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
    Unit --> Game["CI's newest green kinetra-lab-web<br/>of main, main_page.py → /"]
    Unit --> Page["build_page.py from main → /progress/"]
    Unit --> Coverage["CI's newest coverage-report<br/>of main → /coverage/"]
    Unit --> History["bench-data's results.jsonl<br/>→ /bench/"]
    Game -->|"a green build of main exists"| Deploy["deploy-pages"]
    Page --> Deploy
    Coverage --> Deploy
    History --> Deploy
```

*Takeaway:* a merge publishes the site once, when CI's run of the merge completes, with the merge's game, page, coverage report and experiment point, none of them rebuilt; a version publishes it again, so the page counts from the new tag.

- **The game** is the web build of `main`'s newest merge ([the root shows main](#the-root-shows-main)). A version keeps its own page as `Kinetra-Lab-web.zip` on its release (`release.yml`, job `web-asset`), to download and serve offline; the site no longer publishes it.
- **The page** is built from `main`, also when a version's run calls the workflow, so it always lists what merged since the newest version.
- **The coverage report** is the `coverage-report` artifact of the newest CI run of a push to `main` in this repository that has one: CI makes it about 20 minutes after a merge, so [after-ci.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/after-ci.yml) starts when such a run completes (`workflow_run`) and calls `site.yml`, which publishes the site again with the merge's own report. The `switch` job lets through only a CI run of a push to `main` in this repository, and the report is looked up only among those runs, so a pull request's or a fork's never reaches the site. It is unzipped into `/coverage/` as data; nothing in it runs. CI keeps `main`'s report 90 days, so a quiet month does not lose it; without one, the site is published without `/coverage/`, with the notice *No coverage report*, and the page does not link it. So each merge deploys once, about 20 minutes after it lands: `site.yml` has no `push` trigger, because a second deploy at the push only showed the previous merge's report and, before [#957](https://github.com/SMB-M87/Kinetra-Lab/issues/957), doubled the failed publications ([#1001](https://github.com/SMB-M87/Kinetra-Lab/issues/1001)).
- **The experiment history** at `/bench/` is drawn from the branch `bench-data`, to which `after-ci.yml`'s `bench-data` job appends the point CI measured before it calls `site.yml`, whether Pages is on or not ([experiment history](Tools-bench-history#how-a-point-gets-there)). Without the branch, the site is published without `/bench/` and the page does not link it.
- **One unit.** The `site` job picks the game and the report, builds the page and deploys, in the concurrency group `pages`: one run at a time, and a newer waiting run replaces an older waiting one. So a run that picked an older merge's game can never deploy after a run that picked a newer one.
- **Before the user's switch** (Pages on with the source GitHub Actions) the `switch` job writes a notice and nothing is built, so no run makes the `github-pages` environment. While no green CI run of `main` has a web build, the `site` job builds the site, keeps it as the artifact `github-pages-<run_attempt>` (one per attempt of the run) and deploys nothing, so the published game never goes offline.
- **By hand:** *Actions* → *Site* → *Run workflow* publishes the site again.

## The root shows main

The root, [smb-m87.github.io/Kinetra-Lab](https://smb-m87.github.io/Kinetra-Lab/), shows the web build of `main`'s newest merge, so that the user judges new work in a browser on the day it merges, without a preview or a zip. Decided with the user on 2026-12-18 (SMB-M87/Kinetra-Lab#1013): first as a second page under `main/`, then, in the user's words, "Als de main github page er is heb ik geen behoeften meer aan de pre release page want die is dan nutteloos denk ik; kunnen we dan gewoon van https://smb-m87.github.io/Kinetra-Lab/ de main maken?" So the newest version's page is no longer published; each version keeps it as `Kinetra-Lab-web.zip` on its release.

- **Which build.** The `kinetra-lab-web` artifact of CI's newest green run of a push to `main` in this repository, never a pull request's or a fork's. CI keeps it 14 days, and a docs-only push builds none, so the root then keeps the newest merge that changed the game. It is unzipped into the site as data; nothing in it runs.
- **What the page says.** [main_page.py](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/progress/main_page.py) checks the run's commit (a full sha) and time (GitHub's UTC form) and writes them into the page's title (*Kinetra-Lab main 0123456*) and into a badge in its bottom-left corner: *main at 0123456, built 2026-12-18 12:37 UTC · versions*, with the commit and the releases as links. Like *What is new*, the badge stays until the first key, click or touch elsewhere, and a link that opens a lab directly (`?arg=...`) shows none; the title stays. So feedback names a state of `main`.
- **No older build after a publication.** The service worker (`tools/release/web/sw.js`) answers only the page's own files (`index.html`, `kinetra.js`, `kinetra.wasm`, the manifest and the icons): it asks the network first, with `no-cache`, so the browser's HTTP cache revalidates too, and falls back to its cache only offline; each file that arrives refreshes that cache. So a reload after a publication shows the new build, and offline shows the last build seen. Every other request (`/progress/` and its clips, `/coverage/`, a slash-less `/progress` that Pages redirects) goes to the network untouched. Each build's `sw.js` names its cache after the commit (`package_web.sh`), so a new build's worker drops the old cache. On a flaky connection, files of two builds can meet (a new `kinetra.js` with an old cached `kinetra.wasm`); a reload with the network fixes that.
- **Failures.** A build that fails to download or stamp is cleared, with a warning, and the next older green run is tried. Without any usable build, for instance after 14 days of merges that change no game, the newest release's `Kinetra-Lab-web.zip` stands in, unstamped, with the warning *Root shows a version*, so the progress page, the coverage report and the experiment history keep being published. Without that either, the run deploys nothing and the published site stays.

To ask the user to judge work, name this link and at most three things to test ([orchestrate](https://github.com/SMB-M87/Kinetra/blob/main/.agents/skills/orchestrate/SKILL.md)).

## The first deploy

The user switches Pages on once: *Settings* → *Pages* → *Build and deployment* → *Source*: **GitHub Actions**. From then on the first CI run of a push to `main` with a web build publishes the game at the root and this page at `/progress/`, and every later merge refreshes both.

## Build the page locally

```bash
python3 -B tools/progress/build_page.py --out /tmp/site/progress
python3 -m http.server -d /tmp/site   # http://localhost:8000/progress/
```

The checkout needs its whole history and tags (`git fetch --unshallow --tags`), and `gh` must be able to read both repositories.

## Changing this tool

- Tests: `python3 -B -m unittest discover -s tools/progress/tests`, the CTest case `kinetra_progress_page` ([impact table](Tools-verify-impact)). They build a Lab and a Kinetra as temporary git repositories and read fixture pull requests, offline; `test_main_page.py` stamps a site made from the real `head.html`.
- The page is plain HTML with its style inline: keep it without scripts, and escape everything that comes from GitHub (`html.escape`).
- `site.yml` runs only from `after-ci.yml`, `release.yml` and *Run workflow*; check a change to it on a branch with *Run workflow* only after the user's go, because it deploys.
- `site.yml` asks for no more than its callers grant: `release.yml` and `after-ci.yml` call it, and GitHub refuses a called workflow at load time when one of its jobs asks for a permission the caller's job lacks, even a job whose `if` is false, while a pull request's CI never loads the callers. A job that writes belongs in the caller, as `after-ci.yml`'s `bench-data` does.
