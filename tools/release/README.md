# Windows release

`package_windows.sh` turns a Windows cross build into `Kinetra-Lab-windows-x64.zip`, which runs without installing anything; `needs_build.sh` tells the workflow when a merge cannot change that zip, and tells [CI](../../.github/workflows/ci.yml) when a pull request cannot change the build. The [release workflow](../../.github/workflows/release.yml) builds and publishes it as a GitHub Release asset, so someone who wants to try Kinetra-Lab needs no compiler, dependencies or Git. A [version](#versions) is a tag whose release holds that zip, the tour video of the same commit and a text on what it adds; `release_text.sh` makes that text from the version's page in `docs/releases`.

## Table of contents

- [Download](#download)
- [What the zip contains](#what-the-zip-contains)
- [How it is published](#how-it-is-published)
- [Versions](#versions)
- [Build the zip locally](#build-the-zip-locally)
- [Changing this tool](#changing-this-tool)

[Windows](../../docs/windows.md) · [Project overview](../../README.md) · [Documentation index](../../docs/README.md)

## Download

- Latest `main`: [Kinetra-Lab-windows-x64.zip](https://github.com/SMB-M87/Kinetra-Lab/releases/download/main-build/Kinetra-Lab-windows-x64.zip) from the [`main-build` pre-release](https://github.com/SMB-M87/Kinetra-Lab/releases/tag/main-build), refreshed on every merge that can change the zip.
- Fixed versions: the [releases](https://github.com/SMB-M87/Kinetra-Lab/releases) tagged `v*`, each with a text on what it adds and the video of that state ([versions](#versions)).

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
    Main["push to main"] --> Changes{"changes job: needs_build.sh since the main-build commit"}
    Changes -->|"only .md, docs/, .agents/"| Keep["no build; main-build stays"]
    Changes -->|"anything else, or doubt"| Build
    Tag["tag v* or workflow_dispatch"] --> Build["package job: Ubuntu 24.04, MinGW-w64, Windows application targets"]
    Build --> Check["DLL import check"] --> Zip["package_windows.sh"]
    Zip --> Artifact["workflow artifact"]
    Artifact --> Publish["publish job"]
    Publish -->|main| MainBuild["pre-release main-build, recreated"]
    Publish -->|v*| Release["release v*"]
```

*Takeaway:* the zip is built from exactly the merged commit, unless nothing that goes into it changed since the last build; tests are not repeated, because the pull request's CI already ran them, natively on Windows included.

- The build runs in Ubuntu 24.04 and uses the distribution's POSIX MinGW-w64 cross compiler. The package step uses the Azure mirror with a bounded fallback to Ubuntu's original sources. The DLL import check applies to each executable.
- Only the five application targets are built. The doctest discovery of the test executables would need to run `.exe` files on Linux.
- A push to `main` builds only when the zip can differ from the one `main-build` holds. The `changes` job runs `needs_build.sh` from the commit of the `main-build` tag to the pushed commit: it skips the build only when every changed Lab path is Markdown, `docs/` or `.agents/`, apart from `README.md`, `docs/media/` and `labs/i4sim/blueprints/`, and every path in the Kinetra range of a moved pointer is Markdown, `docs/`, `.agents/`, `.claude/`, `.codex/config.toml`, `.github/` or `tools/`, apart from Kinetra's `README.md` and `docs/media/`. [ci.yml](../../.github/workflows/ci.yml)'s `changes` job runs the base branch's copy of the same script on every pull request, so a pull request whose build is skipped there leaves the zip unchanged here. The three Lab paths build because a test reads the first two and the zip holds the third, and the two Kinetra paths because the same test reads them; the zip cannot differ when only a `README.md` or `docs/media/` changed, so such a push rebuilds it and moves `main-build` for nothing, the cost of one decision for both workflows. A rename counts with its old path, so a source moved into `docs/` builds. Any doubt builds: no tag, a commit that is not an ancestor, a failed diff, `grep` or Kinetra clone, or a failed `changes` job. The run then shows the notice *Release not rebuilt*.
- When it builds, `main-build` is deleted and created again, so its tag points at the commit the zip came from and its download URL never changes. A skipped push leaves it on that commit, whose zip is the same apart from the commit in `README.txt`.
- A tag `v*` and `workflow_dispatch` always build.
- `workflow_dispatch` on `main` refreshes `main-build` by hand; on another branch it only builds the artifact.

## Versions

A version is a tag `v<major>.<minor>.<patch>` on a commit of `main`, such as `v0.1.0`. It exists so that someone who was not there can see what changed and learn from it: its [release](https://github.com/SMB-M87/Kinetra-Lab/releases) holds a text that explains that state, a video that shows it and a build to try, and nothing has to be built to follow along. [Every version and video](../../docs/releases/README.md)

| Part of the release | Published by | What it is |
| --- | --- | --- |
| The text | [release_text.sh](release_text.sh), from `docs/releases/<version>.md` | What is new and why, in plain language first, then for programmers; the version's pull requests are folded below it |
| `Kinetra-Lab-windows-x64.zip` | [release.yml](../../.github/workflows/release.yml) | The launcher and the applications for Windows, built from the tagged commit |
| `kinetra-lab-tour.mp4` | [tour.yml](../../.github/workflows/tour.yml) | The [tour video](../capture/README.md#the-tour-video) of that commit, with its voice |
| `kinetra-lab-tour-title.txt`, `kinetra-lab-tour-description.txt` | tour.yml | The title and the description for the upload to YouTube; the description holds the chapter list |
| `kinetra-lab-tour-transcript.json`, `kinetra-lab-tour-thumbnail.png` | tour.yml | The chapters and spoken lines with their times, and the picture of four moments |

The engine has no version number of its own: the tagged commit records Kinetra's commit as its submodule pointer, which `git ls-tree <tag> external/Kinetra` prints.

### When a version is made

Not every merge is a release.

| What happens | How often | What it gives |
| --- | --- | --- |
| A merge to `main` that can change the zip | Every time, by itself | The pre-release `main-build`: the newest state to try, without a number, a text or a video |
| A version | When `main` holds something new to see or to use since the version before, and at most once a day | A numbered release with its text, its video and its zip, and a README that shows that state |

- **Something new to see or to use**: a lab, a scenario or a behavior, a visible change in an application, or a new way to look inside one. Documentation, tests, tools and a restructuring make no version on their own; they ride along with the next one.
- **At most one a day.** What a day merged goes into one version, so a text and a video have something to explain.
- **The user decides** that a state becomes a version, and approves its video and its text before the tag. An agent proposes a version when the rule above is met and prepares it by the steps below. It never tags on its own ([Git rules](../../external/Kinetra/.agents/README.md#git)): the user sets the tag, or tells an agent to in so many words after watching the preview.
- **Numbering.** Before `v1.0.0` the minor number goes up with each new version, and the patch number is for a repair of a version that is already out; such a repair gets a new tag, never a moved one.
- **The first version**, `v0.1.0`, describes and shows everything: its video is the full tour. From the second on, text and video show what is new since the version before.

### Making a version

```mermaid
flowchart LR
    Text["Text in docs/releases, README clips refreshed"] --> Run["Run the Tour workflow on main, with the version"]
    Run --> Preview["pre-release tour-preview: video, title, description, text"]
    Preview --> Watch{"the user watches and reads"}
    Watch -->|"a fault"| Fix["pull request, then run again"] --> Run
    Watch -->|"approved"| Tag["tag on the preview's commit"]
    Tag --> Zip["release.yml: the Windows zip"]
    Tag --> Video["tour.yml: the approved video"]
    Zip --> Release["release v*, with the text"]
    Video --> Release
    Preview --> Upload["upload to YouTube"] --> Link["README and overview link the video"]
```

*Takeaway:* nothing is tagged before the user has watched the video and read the text of exactly that commit, and the version's release gets that video, not a new render.

1. **Text.** Write [`docs/releases/<version>.md`](../../docs/releases/README.md#the-text-of-a-version) and add the version's row to the overview, in a pull request.
2. **Clips.** Refresh the README's screenshots and clips that the changes since the version before made stale, by the [media guide's table](../../docs/media/README.md#which-captures-a-change-makes-stale), look at each and commit them, so the README shows the state the version describes.
3. **Preview.** Run the *Tour* workflow on `main` (*Actions*, *Tour*, *Run workflow*, in the GitHub app too) and give it the version. After some forty minutes the pre-release [`tour-preview`](https://github.com/SMB-M87/Kinetra-Lab/releases/tag/tour-preview) holds the video and names the commit it was rendered from; its page shows the title and the description to copy, and the version's text.
4. **Approve.** The user watches the video and reads the text. A fault becomes a pull request, and the workflow runs again on the new `main`.
5. **Tag.** The tag goes on the preview's commit: `git tag v0.1.0 <commit>` and `git push origin v0.1.0`, or on GitHub *Releases*, *Draft a new release*, with the new tag and that commit as its target. `release.yml` adds the zip, `tour.yml` adds the preview's files when the preview is of the tagged commit and of this version, and whichever comes first creates the release with the text. A release made on GitHub's page gets its text and title from the workflows as well, so its description can stay empty there; a tag on any other commit renders that commit, which takes as long again.
6. **Upload.** The video goes to YouTube with the title and the description from the release. The user does that by hand, from the download, on a phone too; an upload by the workflow is designed in [issue 487](https://github.com/SMB-M87/Kinetra-Lab/issues/487) and not built.
7. **Link.** A pull request gives the [README](../../README.md#the-labs) the new video's link with a thumbnail of it (`tour_thumbnail.sh`), and the [overview](../../docs/releases/README.md#videos) the video's row.

- **`tour-preview`** is deleted and created again by each run of the workflow by hand, as `main-build` is, so its link stays the same and its tag names the commit of the video.
- **A release without a text** still gets its files: the workflows warn and let GitHub list the pull requests instead. The text can be added on the release's page afterwards.
- `workflow_dispatch` on another branch than `main` gives a preview of that branch, for a trial of the workflow or the tour.

## Build the zip locally

To see what the workflow would decide for a push, from a Lab checkout with full history (`true` builds, the reason goes to stderr):

```sh
git fetch --tags origin
tools/release/needs_build.sh main-build origin/main
```


With the MinGW-w64 cross compiler from the [Windows guide](../../docs/windows.md#quick-start-from-wsl):

```sh
cmake --preset windows
cmake --build --preset windows --target kinetra kinetra_demo kinetra_dotio kinetra_i4sim kinetra_evo
tools/release/package_windows.sh build-windows dist/Kinetra-Lab-windows-x64.zip
```

## Changing this tool

- A new application executable goes into `executables` in `package_windows.sh`, into the workflow's build targets, and into the tree above.
- A new runtime file that the applications read must be copied next to the executables, like `i4sim-blueprints/`.
- `README-windows.txt` becomes `README.txt` in the zip, with `@COMMIT@` replaced and Windows line endings.
- `release_text.sh` is run by both workflows' publish jobs, which check out `tools/release` and `docs/releases` only. Try a change with `tools/release/release_text.sh v0.1.0`; `--pull-requests` asks GitHub and needs the tag to exist there.
- A new input of the zip, the build or a test under a path the filter in `needs_build.sh` lets through must come out of the filter, or a change to it would neither be built and tested in CI nor released. A Lab path (Markdown, `docs/` or `.agents/`) goes into `read_anyway`, as `README.md`, `docs/media/` and `labs/i4sim/blueprints/` did; a Kinetra path (Markdown, `docs/`, `.agents/`, `.claude/`, `.codex/config.toml`, `.github/` or `tools/`) goes into `kinetra_read_anyway`, as Kinetra's `README.md` and `docs/media/` did, since `read_anyway` is matched only against Lab's own paths.
