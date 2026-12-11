# Windows release and web page

`package_windows.sh` turns a Windows cross build into `Kinetra-Lab-windows-x64.zip`, which runs without installing anything; `needs_build.sh` tells the workflow when a merge cannot change that zip, and tells [CI](../../.github/workflows/ci.yml) when a pull request cannot change the build. The [release workflow](../../.github/workflows/release.yml) publishes the zip with every version as a GitHub Release asset, so someone who wants to try Kinetra-Lab needs no compiler, dependencies or Git. A [version](#versions) is a tag whose release holds that zip, the video of the same commit and a text on what it adds, and nothing else is released; `release_text.sh` makes that text from the version's page in `docs/releases`. `package_web.sh` turns a web build into the site that GitHub Pages serves with every version: [the web page](#the-web-page).

## Table of contents

- [Download](#download)
- [What the zip contains](#what-the-zip-contains)
- [How it is published](#how-it-is-published)
- [The web page](#the-web-page)
- [Versions](#versions)
- [Build the zip locally](#build-the-zip-locally)
- [Changing this tool](#changing-this-tool)

[Windows](../../docs/windows.md) · [Project overview](../../README.md) · [Documentation index](../../docs/README.md)

## Download

- The newest version: [Kinetra-Lab-windows-x64.zip](https://github.com/SMB-M87/Kinetra-Lab/releases/latest/download/Kinetra-Lab-windows-x64.zip) from the [newest release](https://github.com/SMB-M87/Kinetra-Lab/releases/latest), next to a text on what the version adds and the video that shows it ([versions](#versions)).
- Earlier versions: the [releases](https://github.com/SMB-M87/Kinetra-Lab/releases) tagged `v*`.
- `main` between two versions is not published. [Build the zip locally](#build-the-zip-locally), or take the artifact `Kinetra-Lab-windows-x64` of the newest [*Release* run on `main`](https://github.com/SMB-M87/Kinetra-Lab/actions/workflows/release.yml?query=branch%3Amain), which needs a GitHub login and is kept for a limited time (90 days by GitHub's default).

Unzip, then start `kinetra.exe`. Windows 10 or later with an OpenGL 3.3 driver is enough. The executables are not signed, so SmartScreen may ask for confirmation (*More info*, *Run anyway*).

## What the zip contains

```text
Kinetra-Lab-windows-x64/
├── kinetra.exe            # bundled launcher
├── kinetra_demo.exe       # standalone applications
├── kinetra_dotio.exe
├── kinetra_i4sim.exe
├── kinetra_evo.exe
├── SDL2.dll
├── i4sim-blueprints/      # read next to the executable by i4sim, and by Evo's i4sim school
├── licenses/              # Kinetra-Lab, Kinetra, SDL2, nlohmann_json
└── README.txt             # how to start, and the commit it was built from
```

The executables link the GCC runtime statically ([toolchain](../../docs/windows.md#how-it-works)), so they import only Windows system libraries and `SDL2.dll`. The workflow checks that list before packaging.

## How it is published

```mermaid
flowchart LR
    Main["push to main"] --> Changes{"changes job: needs_build.sh over the push"}
    Changes -->|"only .md, docs/, .agents/, issue forms"| Keep["no build"]
    Changes -->|"anything else, or doubt"| Build
    Tag["tag v* or workflow_dispatch"] --> Build["package job: Ubuntu 24.04, MinGW-w64, Windows application targets"]
    Build --> Check["DLL import check"] --> Zip["package_windows.sh"]
    Zip --> Artifact["workflow artifact"]
    Artifact -->|"tag v*"| Publish["publish job"] --> Release["release v*"]
    Artifact -->|"a branch"| Stop["nothing published"]
```

*Takeaway:* only a version's tag publishes a zip, built from exactly the tagged commit. A push to `main` builds it as a check, so that a break of the cross build shows at the merge that caused it and not at the tag, after a video was approved. Tests are not repeated, because the pull request's CI already ran them, natively on Windows included.

- The build runs in Ubuntu 24.04 and uses the distribution's POSIX MinGW-w64 cross compiler. The package step uses the Azure mirror with a bounded fallback to Ubuntu's original sources. The DLL import check applies to each executable.
- Only the five application targets are built. The doctest discovery of the test executables would need to run `.exe` files on Linux.
- A push to `main` builds only when it can have changed the zip. The `changes` job runs `needs_build.sh` from `main` as it was before the push to the pushed commit: it skips the build only when every changed Lab path is Markdown, `docs/`, `.agents/` or an issue form in `.github/ISSUE_TEMPLATE/`, apart from `README.md`, `docs/media/`, `labs/i4sim/blueprints/` and `labs/evo/docs/ui-study.md`, and every path in the Kinetra range of a moved pointer is Markdown, `docs/`, `.agents/`, `.claude/`, `.codex/config.toml`, `.github/` or `tools/`, apart from Kinetra's `README.md` and `docs/media/`. [ci.yml](../../.github/workflows/ci.yml)'s `changes` job runs the base branch's copy of the same script on every pull request, so a pull request whose build is skipped there leaves the zip unchanged here. The four Lab paths build because a test reads `README.md`, `docs/media/` and the study page and the zip holds the blueprints, and the two Kinetra paths because the same test reads them; the zip cannot differ when only a `README.md` or `docs/media/` changed, so such a push builds it for nothing, the cost of one decision for both workflows. A rename counts with its old path, so a source moved into `docs/` builds. Any doubt builds: no tag, a commit that is not an ancestor, a failed diff, `grep` or Kinetra clone, or a failed `changes` job. The run then shows the notice *Release not rebuilt*.
- A build for a branch publishes nothing. Its zip is an artifact of the run, to try the state of `main` or of a branch before a version. Until 2026-12-05 every such push to `main` also refreshed a pre-release `main-build`; the user ended that, so that the releases page lists versions only and each of them shows what changed since the one before.
- Each run for a branch stands alone, by its commit. Runs that share a group wait for each other, and one that waits is dropped when a third arrives; its push would then never be built, because the next push is compared with it. The runs of one tag do share a group, because they write the same release.
- A tag `v*` and `workflow_dispatch` always build. `workflow_dispatch` on a tag publishes that version's zip again, with its title and text ([a text written after the tag](#making-a-version)).

## The web page

The same launcher runs in a browser tab, with nothing to install: [smb-m87.github.io/Kinetra-Lab](https://smb-m87.github.io/Kinetra-Lab/) (SMB-M87/Kinetra-Lab#483). The `web` CMake preset builds `kinetra` with Emscripten into `kinetra.html`, `kinetra.js` and `kinetra.wasm`, through Kinetra's `kinetra_web_executable()` ([runtime](https://github.com/SMB-M87/Kinetra/blob/main/src/runtime/README.md)); the i4sim blueprints are embedded in the page at `/i4sim-blueprints`. `package_web.sh` makes the site of a build:

| File | What it is |
| --- | --- |
| `index.html` | The built page, with the tags of `web/head.html` at the end of its head: the manifest, the icons, the Apple tags for "Add to Home Screen", and the service worker's registration |
| `kinetra.js`, `kinetra.wasm` | The launcher with its four labs |
| `manifest.webmanifest`, `icon-192.png`, `icon-512.png` | What makes the page installable, full screen, from `web/`; the icons are Kinetra's `resources/kinetra-icon.png` scaled |
| `sw.js` | The service worker from `web/sw.js`: it caches the files under the version's name, so the page runs offline, and a new version replaces them at the next load |
| `licenses/` | Kinetra-Lab, Kinetra, nlohmann_json, and SDL2 from Emscripten's port |

```mermaid
flowchart LR
    Trigger["push to main, tag v* or workflow_dispatch (input tag)"] --> Web["web job: web preset, package_web.sh, web_smoke.mjs --site"]
    Web --> Artifact["artifact github-pages"]
    Artifact -->|"tag v* or input tag"| Switch{"pages-switch: Pages on, source GitHub Actions?"}
    Switch -->|yes| Pages["pages job: deploy-pages"] --> Site["smb-m87.github.io/Kinetra-Lab"]
    Switch -->|no| Notice["notice, nothing published"]
    Artifact -->|"a branch"| Stop["nothing published"]
```

*Takeaway:* every version's tag publishes its page, previews too, because Pages holds one site and friends open the newest version (the user's decision of 2026-12-11). A push to `main` builds and tests the page as a check, as it does the zip.

- **The user's switch** (SMB-M87/Kinetra#226). Nothing publishes until, in the repository's settings, *Pages* → *Build and deployment* → *Source* is **GitHub Actions**. That makes the `github-pages` environment; when its *Deployment branches and tags* allows only selected branches, it also needs a rule for the tags `v*` (*Settings* → *Environments* → `github-pages` → *Add deployment branch or tag rule* → *Tag*, `v*`), or a tag's deploy is refused. Before the switch, `pages-switch` writes the notice *Web page not published* and the run stays green. After it, the next tag publishes, or `workflow_dispatch` of *Release* on an existing tag publishes that version again.
- **Publishing an existing version's page.** *Actions* → *Release* → *Run workflow* from `main`, with the input **tag** (such as `v0.2.2`): the `web` job checks out that tag, builds, packages and tests its page, and `pages` publishes it; the zip jobs ignore the input. This is for a tag whose own workflow had no web job yet. The tag must contain the web build (SMB-M87/Kinetra-Lab#483): an older one stops at *Tag before the web page*, since its code has no web preset, its Evo school needs a thread, and its Kinetra has no web runtime.
- **Links to one world.** The page passes each `arg` of its query to the launcher, as Kinetra's shell does: [`?arg=--variant&arg=dotio&arg=--seed&arg=2026`](https://smb-m87.github.io/Kinetra-Lab/?arg=--variant&arg=dotio&arg=--seed&arg=2026) opens Dotio with seed 2026. Shorter links such as `?lab=dotio&seed=2026` are a follow-up for Kinetra's shell.
- **Evo** has no thread on the page (WebAssembly without pthreads, since GitHub Pages cannot send the cross-origin isolation headers that threads need). Its school runs on the page's one thread: the page shows *PREPARING EVO* and holds still until the founders graduated, 8.9 s on a CI runner (the user kept it on 2026-12-11; a school in steps is SMB-M87/Kinetra-Lab#841). CI's smoke test reports how long, as Evo's longest frame.
- **Keyboard, mouse and touch.** Since v0.2.2 every lab plays by touch as well (SMB-M87/Kinetra-Lab#802): touching the window shows sticks and buttons in the bottom corners, and the first key hides them. So a phone or a tablet can play the page, add it to its home screen and run it offline. The tests below run in desktop Chromium only, so no phone's browser is checked.
- **The tests.** CI's `web` job and the Release workflow's `web` job build the page, package it, and run [web_smoke.mjs](../web/README.md) on the packaged site in headless Chromium: the launcher and each lab for 120 frames without a console error, then the manifest, the service worker and a reload with the network off. `download_size.sh` writes the size of each file, as stored and gzipped, to the job summary. CI keeps the site as the artifact `kinetra-lab-web`, the Release workflow as `github-pages`; to try one, serve its folder (`python3 -m http.server -d <folder>`) and open `http://localhost:8000/`.

## Versions

A version is a tag `v<major>.<minor>.<patch>` on a commit of `main`, such as `v0.1.0`. It exists so that someone who was not there can see what changed and learn from it: its [release](https://github.com/SMB-M87/Kinetra-Lab/releases) holds a text that explains that state and a build to try, and nothing has to be built to follow along. Its videos, a tour that shows the state and the version's shorts, wait in a draft release *Video vX.Y.Z* that only people with push access see, until the user posts them on YouTube and X at their own pace; the public sees them there, and the [overview](../../docs/releases/README.md) links them (the user's decision of 2026-12-08). [Every version and video](../../docs/releases/README.md)

| Part of the release | Published by | What it is |
| --- | --- | --- |
| The text | [release_text.sh](release_text.sh), from `docs/releases/<version>.md` | What is new and why, in plain language first, then for programmers; the version's pull requests are folded below it |
| `Kinetra-Lab-windows-x64.zip` | [release.yml](../../.github/workflows/release.yml) | The launcher and the applications for Windows, built from the tagged commit |
| The discussion | release.yml, with Kinetra's [discussion.py](https://github.com/SMB-M87/Kinetra/blob/main/tools/README.md#discussionpy) | A discussion in *Announcements* that the release's page links, where anyone can react to the version, and where an agent posts its review of it. It holds the release's text; a text too long for a discussion gets one with the text without its list of pull requests, and a link to the release ([issue 585](https://github.com/SMB-M87/Kinetra-Lab/issues/585)) |

| Part of the draft *Video vX.Y.Z* | Written by | What it is |
| --- | --- | --- |
| `kinetra-lab-tour.mp4` | [tour.yml](../../.github/workflows/tour.yml) | The [tour video](../capture/README.md#the-tour-video) of that commit, with its voice |
| `kinetra-lab-tour-title.txt`, `kinetra-lab-tour-description.txt` | tour.yml | The title and the description for the upload to YouTube; the description holds the chapter list |
| `kinetra-lab-tour-transcript.json`, `kinetra-lab-tour-thumbnail.png` | tour.yml | The chapters and spoken lines with their times, and the picture of four moments |
| `NN-slug.mp4`, `NN-slug-cover.png` | [shorts.yml](../../.github/workflows/shorts.yml) | The version's [shorts](../capture/shorts/README.md), vertical, with a cover; the captions are burned into the picture for X and YouTube alike, so there is no `.srt` |
| The text | Both, with [video_draft.sh](video_draft.sh) | A section per workflow: the tour's title and description to copy, and the shorts' posting schedule with every text to post. Each workflow replaces its own section and keeps the other's |

The draft is found by its title and is never published, so it has no tag and notifies no one. Its sections name the commit they were rendered from, which is how a tag knows the approved tour. `v0.2.0` came out before the draft existed: its tour stays in its public release too, and *Video v0.2.0* holds a copy of it with its ten shorts.

A missing category or a refusal leaves the release without a discussion and with a warning in the run, and never stops it; the user then names the category on the release's page.

The engine has no version number of its own: the tagged commit records Kinetra's commit as its submodule pointer, which `git ls-tree <tag> external/Kinetra` prints.

### When a version is made

Not every merge is a release.

| What happens | How often | What it gives |
| --- | --- | --- |
| A merge to `main` | Every time | Nothing on the releases page. The zip is built as a check when the merge can change it, and stays an artifact of that run |
| A version | When its milestone is finished: `main` holds something new to see or to use since the version before. About a week apart, and at most once a day | A numbered release with its text and its zip, the draft *Video vX.Y.Z* with its tour and its shorts, and a README that shows that state. A version is always all of them: no zip without a video, and no video without a zip |

- **Something new to see or to use**: a lab, a scenario or a behavior, a visible change in an application, or a new way to look inside one. Documentation, tests, tools and a restructuring make no version on their own; they ride along with the next one.
- **About a week is the aim, not a rule.** A version goes out when what its milestone holds is finished, on whatever day that is, and may take two weeks. The aim exists so that the work gets a review from the user and from other users, in the version's discussion ([issue 573](https://github.com/SMB-M87/Kinetra-Lab/issues/573)).
- **At most one a day.** What a day merged goes into one version, so a text and a video have something to explain.
- **Two milestones at most**, without a date: the version in the making (the sprint) and the one after it, such as `v0.3.0`, with the same name in Lab and in Kinetra for Kinetra's part. A description names the version's sentence, its tracks and, for the version in the making, the order. Everything further ahead is backlog without a milestone, and a closed milestone is a released version; the [Kinetra roadmap](https://github.com/users/SMB-M87/projects/8) board shows the sprint, the backlog and the release log ([planning by version](../../external/Kinetra/docs/github.md#planning-by-version)).
- **The user decides** that a state becomes a version, and approves its videos and its text before the tag. An agent proposes a version when the rule above is met and prepares it by the steps below. It never tags on its own ([Git rules](../../external/Kinetra/.agents/README.md#git)): the user sets the tag, or tells an agent to in so many words after watching the draft's tour.
- **Numbering** (the user's scheme of 2026-12-09). A sprint's [previews](#previews) count up from `.1`, one per milestone of work, and the sprint ends in the next `.0`; after `vX.Y.0` the next sprint's first preview is `vX.Y.1`. There is no separate repair release: a fix to `vX.Y.0` ships in that first preview. After `v0.9.x` comes `v1.0.0`; there is no `v0.10.0`. Every tag is new, never a moved one.

  ```text
  v0.2.0 → v0.2.1 → v0.2.2 → … → v0.2.7 → v0.3.0 → v0.3.1 → … → v0.9.x → v1.0.0
  official  previews of the v0.3.0 sprint   official  previews …        official
  ```
- **The first version**, `v0.1.0`, describes and shows everything: its video is the full tour. From the second on, text and video show only what differs from the video before, so that someone who watched that one can follow each change without seeing the rest again. How such a video is made from the scenes of the changes is designed in [issue 487](https://github.com/SMB-M87/Kinetra-Lab/issues/487) and not built: the *Tour* workflow renders the full tour.

### Previews

Between two versions, each finished milestone of work ends in a public **preview**: `v0.2.1`, `v0.2.2`, … on the way to `v0.3.0`, each the newest state as a whole, not a patch on the one before (the user's decision of 2026-12-09, [#699](https://github.com/SMB-M87/Kinetra-Lab/issues/699)). Only `vX.Y.0` is official. A preview exists to be tried and roasted before the version's tour is made, so the course can change while it is still cheap.

```mermaid
flowchart LR
    M["a milestone of work is done"] --> Yes{"the user's yes, each time"}
    Yes --> Tag["tag v0.2.x"] --> Pre["release.yml: a pre-release, with zip, text and discussion"]
    Pre --> Review["/release-review and the user's roast, in its discussion"]
    Review --> Next["issues; the next milestone"]
```

- **The tag** needs the user's yes each time, since a tag is public and cannot be taken back. Before the user sets it, the tagged commit holds `docs/releases/<tag>.md`: a clear title and what changed since the previous version, the release's text (the user's decision of 2026-12-11, [#772](https://github.com/SMB-M87/Kinetra-Lab/issues/772)). The [overview](../../docs/releases/README.md#versions) gets its row, marked unofficial.
- **`release.yml` marks it a pre-release** when the patch number is not 0: GitHub then labels it *Pre-release* and keeps `releases/latest`, the download in the README, on the newest official version.
- **No videos.** A preview has no tour or shorts; the version's tour shows everything since the version before. The [Tour](../../.github/workflows/tour.yml) and [Shorts](../../.github/workflows/shorts.yml) workflows skip a tag whose patch number is not 0, as `release.yml` tells previews apart, with a notice *Preview, no video* in the run.
- **Its discussion** is where its review and the user's roast go; the board's *Release log* lists what each preview delivered ([the board](../../external/Kinetra/docs/github.md#the-board)).

### Making a version

```mermaid
flowchart LR
    Text["Text in docs/releases, shorts in tools/capture/shorts, README clips refreshed"] --> Run["Run the Tour and Shorts workflows on main, with the version"]
    Run --> Preview["draft Video vX.Y.Z: tour, shorts, their texts"]
    Preview --> Watch{"the user watches and reads"}
    Watch -->|"a fault"| Fix["pull request, then run again"] --> Run
    Watch -->|"approved"| Newcomer["newcomer test: release-review draft answers the fixed questions"]
    Newcomer -->|"a gap"| Gap["closed by a pull request, or filed and named in the text"] --> Run
    Newcomer -->|"no open gap"| Tag["tag on the preview's commit"]
    Tag --> Zip["release.yml: the Windows zip"]
    Tag --> Video["tour.yml and shorts.yml: the approved tour, the shorts of the tag"]
    Zip --> Release["release v*, with the text"]
    Video --> Preview
    Preview --> Upload["post on YouTube and X, at the user's pace"] --> Link["README and overview link the video"]
    Release --> Discussion["its discussion: reactions and an agent's review"]
    Link --> Close["the version's issue and milestone close, the next version is the sprint"]
    Discussion --> Close
```

*Takeaway:* nothing is tagged before the user has watched the video and read the text of exactly that commit, and before every gap of the newcomer test is closed or named in the text, and the version's draft keeps that video, not a new render. The public release holds no video.

The last issue of a version's milestone is the version's own issue, with these steps as its checklist ([#578](https://github.com/SMB-M87/Kinetra-Lab/issues/578) is the first). Its turn comes when every other issue of the milestone is closed.

1. **Text and shorts.** Write [`docs/releases/<version>.md`](../../docs/releases/README.md#the-text-of-a-version) and add the version's row to the overview, in a pull request. The same pull request writes the version's [shorts](../capture/shorts/README.md#change-it) in `tools/capture/shorts/<v0_3_0>/`: ten or more, one idea each, about what the version shows; fewer when it has less to show, and the hand-over says so. The *Release video* blocks of the version's pull requests with a visible change (the others leave the section out; [template](../../external/Kinetra/docs/workflow.md#the-pull-request-description)) give its parts: a title card and a plain and a programmer's line per visible change.
2. **Clips.** Refresh the README's screenshots and clips that the changes since the version before made stale, by the [media guide's table](../../docs/media/README.md#which-captures-a-change-makes-stale), look at each and commit them, so the README shows the state the version describes.
3. **Preview.** Run the *Tour* and the *Shorts* workflows on `main` (*Actions*, *Run workflow*, in the GitHub app too) and give them the version. After some forty minutes the draft *Video vX.Y.Z* on the [releases page](https://github.com/SMB-M87/Kinetra-Lab/releases), seen only by people with push access, holds the tour and the shorts; its text names the commit each was rendered from, the title and the description to copy, the version's text, and the posting schedule of the shorts.
4. **Approve.** The user watches the videos and reads the text. A fault becomes a pull request, and the workflow runs again on the new `main`.
   - **The newcomer test.** A fresh session runs `/release-review draft`, which answers the [fixed questions about Evo](../../docs/releases/newcomer-test.md) from the version's text, the explain cards and the READMEs alone. Every gap it names is closed by a pull request, or filed as an issue and named in the version's text, before the tag ([issue 790](https://github.com/SMB-M87/Kinetra-Lab/issues/790)).
5. **Tag.** The tag goes on the preview's commit: `git tag v0.1.0 <commit>` and `git push origin v0.1.0`, or on GitHub *Releases*, *Draft a new release*, with the new tag and that commit as its target. `release.yml` publishes the release with the zip and the text and gives it its discussion in *Announcements*, so the release's page links the place to react. `tour.yml` keeps the draft's tour when it was rendered from the tagged commit, and renders the tagged commit into the draft otherwise, which takes as long again; `shorts.yml` renders the version's shorts of the tagged commit into the draft. A release made on GitHub's page gets its text and title from the workflow as well, so its description can stay empty there.
6. **Upload.** The tour goes to YouTube with the title and the description from the draft, and the shorts to YouTube and X by the draft's posting schedule, and the description's last line links the release's discussion, the place to react. The user does that by hand, from the download, on a phone too; an upload by the workflow is designed in [issue 487](https://github.com/SMB-M87/Kinetra-Lab/issues/487) and not built.
7. **Link.** A pull request appends the new video to the [README's row of videos](../../README.md#the-labs), oldest first, as a thumbnail `docs/media/kinetra-lab-<version>-thumbnail.png` linked to `https://youtu.be/<id>` with a one-line caption (a tour's comes from `tour_thumbnail.sh`, a version video's from its own pipeline), lists the file in the [media guide](../../docs/media/README.md#files), and gives the [overview](../../docs/releases/README.md#videos) the video's row.
8. **Review.** The user asks a new session for `/release-review <version>`: an agent that did not build the version tries the release as a newcomer would, files its bugs as issues and posts its review in the release's discussion ([skill](https://github.com/SMB-M87/Kinetra/blob/main/.agents/skills/release-review/README.md), [issue 594](https://github.com/SMB-M87/Kinetra-Lab/issues/594)). `/release-review draft` does the same for the draft's tour before the tag, in the chat, with the newcomer test (step 4). The next version is shaped with the review and the reactions under it.
9. **Close.** Once the steps above are done, the user's YouTube edits included, the version's issue closes, and its milestone in both repositories. The next version is then the sprint by itself; an agent opens the milestone after it and proposes from the backlog what it would hold (`roadmap` skill). Closing earlier, with the link's pull request, left #578 open on steps that came after it.

- **The draft *Video vX.Y.Z*** holds what waits for the user's approval and, after the tag, what waits to be posted. Each run by hand replaces the files it renders and its own section of the text, so the draft's link stays the same. A run without a version writes *Video preview*. A dispatch for a version that is already released with a tour copies that tour instead of rendering `main`, which no longer shows that version. Deleting the draft by hand only means the next tag renders its tour. Until v0.2.0 the preview was the public pre-release `tour-preview`; the first run by hand removes it and its tag.
- **A release without a text** still gets its files: the workflows warn and let GitHub list the pull requests instead. A text written after the tag goes to `main` in a pull request, after which *Run workflow* on the tag (*Use workflow from*, the tag) publishes the zip again and gives the release main's text and its title: `release.yml` reads `docs/releases/<tag>.md` from `main` when the tagged commit has none. A release that already exists, made by hand on GitHub's page or by an earlier run, gets its title and the version's text the same way; GitHub's list replaces only an empty text, so a text written on the release's page by hand stays. A dispatch runs `release.yml` as the tagged commit holds it, so this route works for tags set after [#763](https://github.com/SMB-M87/Kinetra-Lab/pull/763) merged; an older tag, such as `v0.2.1`, gets its title and text by hand from a checkout of `main`: `tools/release/release_text.sh --pull-requests <tag> > notes.md` and `gh release edit <tag> --title "Kinetra-Lab <tag>" --notes-file notes.md`. GitHub copies a release's title and text into its discussion once, when it opens it, so `release.yml` then gives the discussion the release's title and text as well ([issue 764](https://github.com/SMB-M87/Kinetra-Lab/issues/764)). It runs Kinetra's `discussion.py` at the commit the tag records, so that holds for tags set after the fix reached the Lab; an older tag's discussion, such as `v0.2.1`'s, gets its title and text by hand on its page ([v0.2.1](https://github.com/SMB-M87/Kinetra-Lab/issues/750)).
- `workflow_dispatch` on another branch than `main` gives a preview of that branch, for a trial of the workflow or the tour.

## Build the zip locally

To see what the workflow would decide for the newest merge, from a Lab checkout with full history (`true` builds, the reason goes to stderr):

```sh
git fetch origin main
tools/release/needs_build.sh origin/main~1 origin/main
```


With the MinGW-w64 cross compiler from the [Windows guide](../../docs/windows.md#quick-start-from-wsl):

```sh
cmake --preset windows
cmake --build --preset windows --target kinetra kinetra_demo kinetra_dotio kinetra_i4sim kinetra_evo
tools/release/package_windows.sh build-windows dist/Kinetra-Lab-windows-x64.zip
```

### Build the web page locally

With the Emscripten SDK of CI's pinned version (`EMSDK_VERSION` in [ci.yml](../../.github/workflows/ci.yml)), activated with `source <emsdk>/emsdk_env.sh`:

```sh
cmake --preset web
cmake --build --preset web
tools/release/package_web.sh build-web dist/web
python3 -m http.server -d dist/web    # then http://localhost:8000/
```

## Changing this tool

- A new application executable goes into `executables` in `package_windows.sh`, into the workflow's build targets, and into the tree above. On the web only the launcher is built; a new lab reaches the page through it, and into the runs of `web_smoke.mjs`.
- A new file of the site goes into `package_web.sh`, into the `files` that `web/sw.js` caches, and into `download_size.sh`.
- A new runtime file that the applications read must be copied next to the executables, like `i4sim-blueprints/`.
- `README-windows.txt` becomes `README.txt` in the zip, with `@COMMIT@` replaced and Windows line endings.
- `video_draft.sh` writes a version's draft for `tour.yml` and `shorts.yml`, and `video_draft.py` its text: `python3 tools/release/video_draft.py splice v0.3.0 tour 0abc notes.md < /dev/null` prints a body with one section. Its sections are `tour` and `shorts`; a new kind of video gets a section of its own, so the workflows never overwrite each other.
- `release_text.sh` is run by both workflows' publish jobs, which check out `tools/release` and `docs/releases` only. Try a change with `tools/release/release_text.sh v0.1.0`; `--pull-requests` asks GitHub and needs the tag to exist there.
- A new input of the zip, the build or a test under a path the filter in `needs_build.sh` lets through must come out of the filter, or a change to it would neither be built and tested in CI nor released. A Lab path (Markdown, `docs/`, `.agents/` or `.github/ISSUE_TEMPLATE/`) goes into `read_anyway`, as `README.md`, `docs/media/`, `labs/i4sim/blueprints/` and `labs/evo/docs/ui-study.md` did; a Kinetra path (Markdown, `docs/`, `.agents/`, `.claude/`, `.codex/config.toml`, `.github/` or `tools/`) goes into `kinetra_read_anyway`, as Kinetra's `README.md` and `docs/media/` did, since `read_anyway` is matched only against Lab's own paths.
