# Windows release and web page

`package_windows.sh` turns a Windows cross build into `Kinetra-Lab-windows-x64.zip`, which runs without installing anything; `needs_build.sh` tells the workflow when a merge cannot change that zip, and tells [CI](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/ci.yml) when a pull request cannot change the build. The [release workflow](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/release.yml) publishes the zip with every version as a GitHub Release asset, so someone who wants to try Kinetra-Lab needs no compiler, dependencies or Git. A [version](#versions) is a tag whose release holds that zip, the video of the same commit and a text on what it adds, and nothing else is released; `release_text.sh` makes that text from the version's page in `docs/releases`. `package_web.sh` turns a web build into the site that GitHub Pages serves with every version: [the web page](#the-web-page).

## Table of contents

- [Download](#download)
- [Check a download](#check-a-download)
- [What the zip contains](#what-the-zip-contains)
- [How it is published](#how-it-is-published)
- [The web page](#the-web-page)
- [Versions](#versions)
- [Build the zip locally](#build-the-zip-locally)
- [Changing this tool](#changing-this-tool)

[Windows](Shared-windows) · [Project overview](Project-overview) · [Documentation index](Home)

## Download

- The newest version: [Kinetra-Lab-windows-x64.zip](https://github.com/SMB-M87/Kinetra-Lab/releases/latest/download/Kinetra-Lab-windows-x64.zip) from the [newest release](https://github.com/SMB-M87/Kinetra-Lab/releases/latest), next to a text on what the version adds and the video that shows it ([versions](#versions)).
- Earlier versions: the [releases](https://github.com/SMB-M87/Kinetra-Lab/releases) tagged `v*`.
- `main` between two versions is not published. [Build the zip locally](#build-the-zip-locally), or take the artifact `Kinetra-Lab-windows-x64` of the newest [*Release* run on `main`](https://github.com/SMB-M87/Kinetra-Lab/actions/workflows/release.yml?query=branch%3Amain), which needs a GitHub login and is kept for a limited time (90 days by GitHub's default).

Unzip, then start `kinetra.exe`. Windows 10 or later with an OpenGL 3.3 driver is enough. `kinetra.exe` is not signed, so SmartScreen may ask for confirmation (*More info*, *Run anyway*).

## Check a download

Every zip the [release workflow](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/release.yml) builds, a version's and a run's artifact alike, gets a build provenance attestation ([actions/attest-build-provenance](https://github.com/actions/attest-build-provenance)): a statement, signed through GitHub's OIDC token and kept in the public Sigstore log, of the zip's SHA-256 digest, the commit it was built from and the workflow run that built it. With the [GitHub CLI](https://cli.github.com/), check a downloaded zip:

```sh
gh attestation verify Kinetra-Lab-windows-x64.zip --repo SMB-M87/Kinetra-Lab
```

It prints the workflow and the commit, and fails when the zip differs by one byte from any zip this repository's workflows attested. The repository's [attestations page](https://github.com/SMB-M87/Kinetra-Lab/attestations) lists them all. A zip built before [issue 529](https://github.com/SMB-M87/Kinetra-Lab/issues/529) has no attestation; the executable inside stays unsigned, so this replaces no code signing for SmartScreen.

## What the zip contains

```text
Kinetra-Lab-windows-x64/
├── kinetra.exe            # the launcher, which starts every lab
├── SDL2.dll
├── i4sim-blueprints/      # read next to the executable by i4sim, and by Evo's i4sim school
├── licenses/              # Kinetra-Lab, Kinetra, SDL2, nlohmann_json
└── README.txt             # how to start, and the commit it was built from
```

The standalone lab executables (`kinetra_demo.exe`, `kinetra_dotio.exe`, `kinetra_i4sim.exe`, `kinetra_evo.exe`) are still built and checked by the workflow, but stay out of the zip: the launcher starts every lab ([issue 934](https://github.com/SMB-M87/Kinetra-Lab/issues/934)). The executables link the GCC runtime statically ([toolchain](Shared-windows#how-it-works)), so they import only Windows system libraries and `SDL2.dll`. The workflow checks that list before packaging.

## How it is published

```mermaid
flowchart LR
    Main["push to main"] --> Changes{"changes job: needs_build.sh over the push"}
    Changes -->|"only .md, docs/, .agents/, issue forms"| Keep["no build"]
    Changes -->|"anything else, or doubt"| Build
    Tag["tag v* or workflow_dispatch"] --> Build["package job: Ubuntu 24.04, MinGW-w64, Windows application targets"]
    Build --> Check["DLL import check"] --> Zip["package_windows.sh"]
    Zip --> Attest["build provenance attestation"] --> Artifact["workflow artifact"]
    Artifact -->|"tag v*"| Publish["publish job"] --> Release["release v*"]
    Artifact -->|"a branch"| Stop["nothing published"]
```

*Takeaway:* only a version's tag publishes a zip, built from exactly the tagged commit. A push to `main` builds it as a check, so that a break of the cross build shows at the merge that caused it and not at the tag, after a video was approved. Tests are not repeated, because the pull request's CI already ran them, natively on Windows included.

- Every zip is attested right after it is packaged, before it becomes the artifact, so the zip in a version's release is the attested one ([check a download](#check-a-download)). The attestation needs the `package` job's permissions `id-token: write` and `attestations: write`, and is free for a public repository.
- The build runs in Ubuntu 24.04 and uses the distribution's POSIX MinGW-w64 cross compiler. The package step uses the Azure mirror with a bounded fallback to Ubuntu's original sources. The DLL import check applies to each executable.
- Only the five application targets are built. The doctest discovery of the test executables would need to run `.exe` files on Linux.
- A push to `main` builds only when it can have changed the zip. The `changes` job runs `needs_build.sh` from `main` as it was before the push to the pushed commit: it skips the build only when every changed Lab path is Markdown, `docs/`, `.agents/` or an issue form in `.github/ISSUE_TEMPLATE/`, apart from `README.md`, `docs/media/`, `labs/i4sim/blueprints/` and `labs/evo/docs/ui-study.md`, and every path in the Kinetra range of a moved pointer is Markdown, `docs/`, `.agents/`, `.claude/`, `.codex/config.toml`, `.github/` or `tools/`, apart from Kinetra's `README.md` and `docs/media/`. [ci.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/ci.yml)'s `changes` job runs the base branch's copy of the same script on every pull request, so a pull request whose build is skipped there leaves the zip unchanged here. The four Lab paths build because a test reads `README.md`, `docs/media/` and the study page and the zip holds the blueprints, and the two Kinetra paths because the same test reads them; the zip cannot differ when only a `README.md` or `docs/media/` changed, so such a push builds it for nothing, the cost of one decision for both workflows. A rename counts with its old path, so a source moved into `docs/` builds. Any doubt builds: no tag, a commit that is not an ancestor, a failed diff, `grep` or Kinetra clone, or a failed `changes` job. The run then shows the notice *Release not rebuilt*.
- A build for a branch publishes nothing. Its zip is an artifact of the run, to try the state of `main` or of a branch before a version. Until 2026-12-05 every such push to `main` also refreshed a pre-release `main-build`; the user ended that, so that the releases page lists versions only and each of them shows what changed since the one before.
- Each run for a branch stands alone, by its commit. Runs that share a group wait for each other, and one that waits is dropped when a third arrives; its push would then never be built, because the next push is compared with it. The runs of one tag do share a group, because they write the same release.
- A tag `v*` and `workflow_dispatch` always build. `workflow_dispatch` on a tag publishes that version's zip again, with its title and text ([a text written after the tag](#making-a-version)).

## The web page

The same launcher runs in a browser tab, with nothing to install: [smb-m87.github.io/Kinetra-Lab](https://smb-m87.github.io/Kinetra-Lab/) (SMB-M87/Kinetra-Lab#483). The `web` CMake preset builds `kinetra` with Emscripten into `kinetra.html`, `kinetra.js` and `kinetra.wasm`, through Kinetra's `kinetra_web_executable()` ([runtime](https://github.com/SMB-M87/Kinetra/wiki/Engine-runtime-module)); the i4sim blueprints are embedded in the page at `/i4sim-blueprints`. `package_web.sh` makes the site of a build:

| File | What it is |
| --- | --- |
| `index.html` | The built page, with the tags of `web/head.html` at the end of its head: the manifest, the icons, the Apple tags for "Add to Home Screen", and the service worker's registration |
| `kinetra.js`, `kinetra.wasm` | The launcher with its four labs |
| `manifest.webmanifest`, `icon-192.png`, `icon-512.png` | What makes the page installable, full screen, from `web/`; the icons are Kinetra's `resources/kinetra-icon.png` scaled |
| `sw.js` | The service worker from `web/sw.js`: it asks the network first and keeps the files in a cache named after the build, so the page runs offline, and a reload after a new publication shows the new build |
| `licenses/` | Kinetra-Lab, Kinetra, nlohmann_json, and SDL2 from Emscripten's port |

```mermaid
flowchart LR
    Push["push to main: ci.yml web job"] --> CiArtifact["artifact kinetra-lab-web"]
    CiArtifact -->|"CI green: after-ci.yml calls"| SiteYml["site.yml"]
    SiteYml --> Site["smb-m87.github.io/Kinetra-Lab: main's newest merge,<br/>the progress page at /progress/<br/>and the coverage report at /coverage/"]
    Tag["tag v* or workflow_dispatch (input tag)"] --> Web["release.yml web job"]
    Web --> Asset["web-asset: Kinetra-Lab-web.zip on the version's release"]
    Asset -->|"then calls"| SiteYml
```

*Takeaway:* the site shows `main`'s newest merge, and a version keeps its own page as a zip on its release.

**The root is `main`'s newest merge** (decided with the user on 2026-12-18, SMB-M87/Kinetra-Lab#1013). Since a version can lie weeks behind `main`, the root shows the web build of CI's newest green run of a push to `main`, so that new work is judged in a browser on the day it merges, without a preview or a zip. Its badge and its title name the commit and the time of its build, so that feedback names a state of `main`. The newest version's page is no longer published: each version keeps it as `Kinetra-Lab-web.zip` on its release, to download and serve offline. Only [site.yml](Tools-progress#how-it-is-published) deploys ([how the root is made](Tools-progress#the-root-shows-main)); a version's run calls it too, so the progress page counts from the new tag.

- **The user's switch** (SMB-M87/Kinetra#226). Nothing publishes until, in the repository's settings, *Pages* → *Build and deployment* → *Source* is **GitHub Actions**. That makes the `github-pages` environment; when its *Deployment branches and tags* allows only selected branches, it also needs a rule for the tags `v*` (*Settings* → *Environments* → `github-pages` → *Add deployment branch or tag rule* → *Tag*, `v*`), or a tag's deploy is refused. Before the switch, `site.yml` writes the notice *Site not published* and the run stays green. After it, the next CI run of a push to `main` with a web build publishes.
- **Attaching an existing version's page.** *Actions* → *Release* → *Run workflow* from `main`, with the input **tag** (such as `v0.2.2`): the `web` job checks out that tag, builds, packages and tests its page, `web-asset` attaches it to that version's release as `Kinetra-Lab-web.zip`, and `site` publishes the site again; the zip jobs ignore the input. This is for a tag whose own workflow had no web job yet. The tag must contain the web build (SMB-M87/Kinetra-Lab#483): an older one stops at *Tag before the web page*, since its code has no web preset, its Evo school needs a thread, and its Kinetra has no web runtime.
- **Links to one world.** The page passes each `arg` of its query to the launcher, as Kinetra's shell does: [`?arg=--variant&arg=dotio&arg=--seed&arg=2026`](https://smb-m87.github.io/Kinetra-Lab/?arg=--variant&arg=dotio&arg=--seed&arg=2026) opens Dotio with seed 2026. Shorter links such as `?lab=dotio&seed=2026` are a follow-up for Kinetra's shell.
- **Evo** has no thread on the page (WebAssembly without pthreads, since GitHub Pages cannot send the cross-origin isolation headers that threads need). Its school runs on the page's one thread: the page shows *PREPARING EVO* and holds still until the founders graduated, 8.9 s on a CI runner (the user kept it on 2026-12-11; a school in steps is SMB-M87/Kinetra-Lab#841). CI's smoke test reports how long, as Evo's longest frame.
- **Keyboard, mouse and touch.** Since v0.2.2 every lab plays by touch as well (SMB-M87/Kinetra-Lab#802): touching the window shows sticks and buttons in the bottom corners, and the first key hides them. So a phone or a tablet can play the page, add it to its home screen and run it offline. The tests below run in desktop Chromium only, so no phone's browser is checked.
- **The tests.** CI's `web` job and the Release workflow's `web` job build the page, package it, and run [web_smoke.mjs](Tools-web) on the packaged site in headless Chromium: the launcher and each lab for 120 frames without a console error, then the manifest, the service worker and a reload with the network off. `download_size.sh` writes the size of each file, as stored and gzipped, to the job summary. CI keeps the site as the artifact `kinetra-lab-web`, the Release workflow as the zip `Kinetra-Lab-web`; to try one, serve its folder (`python3 -m http.server -d <folder>`) and open `http://localhost:8000/`.

## Versions

A version is a tag whose release holds the zip, a text on what it adds, and a discussion; its videos wait in a draft *Video vX.Y.Z*. When a version is made, its previews and the steps to make one are in [the version process](Releases#the-version-process); [every version and video](Releases). This section names what the scripts and workflows publish.

| Part of the release | Published by | What it is |
| --- | --- | --- |
| The text | [release_text.sh](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/release/release_text.sh), from `docs/releases/<version>.md` | What is new and why, in plain language first, then for programmers; the version's pull requests are folded below it, grouped ([release notes](#release-notes)) |
| `Kinetra-Lab-windows-x64.zip` | [release.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/release.yml) | The launcher for Windows, which starts every lab, built from the tagged commit |
| The discussion | release.yml, with Kinetra's [discussion.py](https://github.com/SMB-M87/Kinetra/wiki/Tools#discussionpy) | A discussion in *Announcements* that the release's page links, where anyone can react to the version, and where an agent posts its review of it. It holds the release's text; a text too long for a discussion gets one with the text without its list of pull requests, and a link to the release ([issue 585](https://github.com/SMB-M87/Kinetra-Lab/issues/585)) |

| Part of the draft *Video vX.Y.Z* | Written by | What it is |
| --- | --- | --- |
| `kinetra-lab-tour.mp4` | [tour.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/tour.yml) | The [tour video](Tools-capture#the-tour-video) of that commit, with its voice |
| `kinetra-lab-tour-title.txt`, `kinetra-lab-tour-description.txt` | tour.yml | The title and the description for the upload to YouTube; the description holds the chapter list |
| `kinetra-lab-tour-transcript.json`, `kinetra-lab-tour-thumbnail.png` | tour.yml | The chapters and spoken lines with their times, and the picture of four moments |
| `NN-slug.mp4`, `NN-slug-cover.png` | [shorts.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/shorts.yml) | The version's [shorts](Tools-capture-shorts), vertical, with a cover; the captions are burned into the picture for X and YouTube alike, so there is no `.srt` |
| The text | Both, with [video_draft.sh](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/release/video_draft.sh) | A section per workflow: the tour's title and description to copy, and the shorts' posting schedule with every text to post. Each workflow replaces its own section and keeps the other's |

The draft is found by its title and is never published, so it has no tag and notifies no one. Its sections name the commit they were rendered from, which is how a tag knows the approved tour. `v0.2.0` came out before the draft existed: its tour stays in its public release too, and *Video v0.2.0* holds a copy of it with its ten shorts.

A missing category or a refusal leaves the release without a discussion and with a warning in the run, and never stops it; the user then names the category on the release's page.

The engine has no version number of its own: the tagged commit records Kinetra's commit as its submodule pointer, which `git ls-tree <tag> external/Kinetra` prints.

### Release notes

GitHub writes the list of a version's pull requests (`releases/generate-notes`): the folded part of the release's text, or the whole text when the version has no page. [.github/release.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/release.yml) groups it by label, and a pull request goes to the first group that takes it:

| Group | Labels | Not when labelled |
| --- | --- | --- |
| New in the labs | `area:evo`, `area:dotio`, `area:demo`, `area:i4sim`, `area:shared`, `area:launcher`, `area:new-application` | `bug`, `documentation` |
| Engine | `with-kinetra` (a moved Kinetra pointer), Kinetra's areas such as `area:runtime` | `bug`, `documentation` |
| Fixes | `bug` | |
| CI and tools | `area:ci`, `area:tools`, `area:build`, `area:tests`, `area:release`, `area:capture`, `area:repository-layout` | `documentation` |
| Documentation | `documentation`, `area:docs`, `area:media` | |
| Other changes | any other, or none | |

The [Labeler workflow](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/labeler.yml) labels every pull request when it opens and at every push, by the rules in [.github/labeler.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/labeler.yml): an `area:` label for each part it changes, `with-kinetra` for the pointer, and `bug`, `enhancement` or `documentation` from a branch `fix/`, `feat/` or `docs/`. It only adds labels, so one set by hand stays, and a wrong one is taken off by hand. Pull requests merged before the labeler have no labels and land in *Other changes*.

Only versions (`v*`, previews too) get notes: since 2026-12-05 there is no pre-release `main-build` to give them to.

### Previews

What a preview is and why, and that the user decides when one is published: [previews](Releases#previews). The workflows tell a preview apart by its patch number:

- **`release.yml` marks it a pre-release** when the patch number is not 0: GitHub then labels it *Pre-release* and keeps `releases/latest`, the download in the README, on the newest official version.
- **No videos.** A preview has no tour or shorts; the version's tour shows everything since the version before. The [Tour](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/tour.yml) and [Shorts](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/shorts.yml) workflows skip a tag whose patch number is not 0, as `release.yml` tells previews apart, with a notice *Preview, no video* in the run.

### Making a version

The steps are in [making a version](Releases#making-a-version). What the workflows do around them:

- **The draft *Video vX.Y.Z*** holds what waits for the user's approval and, after the tag, what waits to be posted. Each run by hand replaces the files it renders and its own section of the text, so the draft's link stays the same. A run without a version writes *Video preview*. A dispatch for a version that is already released with a tour copies that tour instead of rendering `main`, which no longer shows that version. Deleting the draft by hand only means the next tag renders its tour. Until v0.2.0 the preview was the public pre-release `tour-preview`; the first run by hand removes it and its tag.
- **A release without a text** still gets its files: the workflows warn and let GitHub list the pull requests instead. A text written after the tag goes to `main` in a pull request, after which *Run workflow* on the tag (*Use workflow from*, the tag) publishes the zip again and gives the release main's text and its title: `release.yml` reads `docs/releases/<tag>.md` from `main` when the tagged commit has none. A release that already exists, made by hand on GitHub's page or by an earlier run, gets its title and the version's text the same way; GitHub's list replaces only an empty text, so a text written on the release's page by hand stays. A dispatch runs `release.yml` as the tagged commit holds it, so this route works for tags set after [#763](https://github.com/SMB-M87/Kinetra-Lab/pull/763) merged; an older tag, such as `v0.2.1`, gets its title and text by hand from a checkout of `main`: `tools/release/release_text.sh --pull-requests <tag> > notes.md` and `gh release edit <tag> --title "Kinetra-Lab <tag>" --notes-file notes.md`. GitHub copies a release's title and text into its discussion once, when it opens it, so `release.yml` then gives the discussion the release's title and text as well ([issue 764](https://github.com/SMB-M87/Kinetra-Lab/issues/764)). It runs Kinetra's `discussion.py` at the commit the tag records, so that holds for tags set after the fix reached the Lab; an older tag's discussion, such as `v0.2.1`'s, gets its title and text by hand on its page ([v0.2.1](https://github.com/SMB-M87/Kinetra-Lab/issues/750)).
- `workflow_dispatch` on another branch than `main` gives a preview of that branch, for a trial of the workflow or the tour.

## Build the zip locally

To see what the workflow would decide for the newest merge, from a Lab checkout with full history (`true` builds, the reason goes to stderr):

```sh
git fetch origin main
tools/release/needs_build.sh origin/main~1 origin/main
```


With the MinGW-w64 cross compiler from the [Windows guide](Shared-windows#quick-start-from-wsl):

```sh
cmake --preset windows
cmake --build --preset windows --target kinetra kinetra_demo kinetra_dotio kinetra_i4sim kinetra_evo
tools/release/package_windows.sh build-windows dist/Kinetra-Lab-windows-x64.zip
```

### Build the web page locally

With the Emscripten SDK of CI's pinned version (`EMSDK_VERSION` in [ci.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/ci.yml)), activated with `source <emsdk>/emsdk_env.sh`:

```sh
cmake --preset web
cmake --build --preset web
tools/release/package_web.sh build-web dist/web
python3 -m http.server -d dist/web    # then http://localhost:8000/
```

## Changing this tool

- A new lab reaches the zip through the launcher; its standalone executable goes into the workflow's build targets, so the import check covers it, but not into `executables` in `package_windows.sh`. On the web only the launcher is built; a new lab reaches the page through it, and into the runs of `web_smoke.mjs`.
- A new file of the site goes into `package_web.sh`, into the `files` that `web/sw.js` caches, and into `download_size.sh`.
- A new runtime file that the applications read must be copied next to the executables, like `i4sim-blueprints/`.
- `README-windows.txt` becomes `README.txt` in the zip, with `@COMMIT@` replaced and Windows line endings.
- `video_draft.sh` writes a version's draft for `tour.yml` and `shorts.yml`, and `video_draft.py` its text: `python3 tools/release/video_draft.py splice v0.3.0 tour 0abc notes.md < /dev/null` prints a body with one section. Its sections are `tour` and `shorts`; a new kind of video gets a section of its own, so the workflows never overwrite each other.
- `release_text.sh` is run by both workflows' publish jobs, which check out `tools/release` and `docs/releases` only. Try a change with `tools/release/release_text.sh v0.1.0`; `--pull-requests` asks GitHub and needs the tag to exist there.
- A new input of the zip, the build or a test under a path the filter in `needs_build.sh` lets through must come out of the filter, or a change to it would neither be built and tested in CI nor released. A Lab path (Markdown, `docs/`, `.agents/` or `.github/ISSUE_TEMPLATE/`) goes into `read_anyway`, as `README.md`, `docs/media/`, `labs/i4sim/blueprints/` and `labs/evo/docs/ui-study.md` did; a Kinetra path (Markdown, `docs/`, `.agents/`, `.claude/`, `.codex/config.toml`, `.github/` or `tools/`) goes into `kinetra_read_anyway`, as Kinetra's `README.md` and `docs/media/` did, since `read_anyway` is matched only against Lab's own paths.
