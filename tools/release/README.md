# Windows release

`package_windows.sh` turns a Windows cross build into `Kinetra-Lab-windows-x64.zip`, which runs without installing anything; `needs_build.sh` tells the workflow when a merge cannot change that zip, and tells [CI](../../.github/workflows/ci.yml) when a pull request cannot change the build. The [release workflow](../../.github/workflows/release.yml) builds and publishes it as a GitHub Release asset, so someone who wants to try Kinetra-Lab needs no compiler, dependencies or Git. A [version](#versions) is a tag whose release holds that zip and the tour video of the same commit.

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
- Fixed versions: the [releases](https://github.com/SMB-M87/Kinetra-Lab/releases) tagged `v*`, each with the tour video of that state ([versions](#versions)).

Unzip, then start `kinetra.exe`. Windows 10 or later with an OpenGL 3.3 driver is enough. The executables are not signed, so SmartScreen may ask for confirmation (*More info*, *Run anyway*).

## What the zip contains

```text
Kinetra-Lab-windows-x64/
├── kinetra.exe            # bundled launcher
├── kinetra_demo.exe       # standalone applications
├── kinetra_dotio.exe
├── kinetra_i4sim.exe
├── SDL2.dll
├── i4sim-blueprints/      # read next to the executable by i4sim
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
- Only the four application targets are built. The doctest discovery of the test executables would need to run `.exe` files on Linux.
- A push to `main` builds only when the zip can differ from the one `main-build` holds. The `changes` job runs `needs_build.sh` from the commit of the `main-build` tag to the pushed commit: it skips the build only when every changed Lab path is Markdown, `docs/` or `.agents/`, apart from `README.md`, `docs/media/` and `labs/i4sim/blueprints/`, and every path in the Kinetra range of a moved pointer is Markdown, `docs/`, `.agents/`, `.claude/`, `.codex/config.toml`, `.github/` or `tools/`, apart from Kinetra's `README.md` and `docs/media/`. [ci.yml](../../.github/workflows/ci.yml)'s `changes` job runs the base branch's copy of the same script on every pull request, so a pull request whose build is skipped there leaves the zip unchanged here. The three Lab paths build because a test reads the first two and the zip holds the third, and the two Kinetra paths because the same test reads them; the zip cannot differ when only a `README.md` or `docs/media/` changed, so such a push rebuilds it and moves `main-build` for nothing, the cost of one decision for both workflows. A rename counts with its old path, so a source moved into `docs/` builds. Any doubt builds: no tag, a commit that is not an ancestor, a failed diff, `grep` or Kinetra clone, or a failed `changes` job. The run then shows the notice *Release not rebuilt*.
- When it builds, `main-build` is deleted and created again, so its tag points at the commit the zip came from and its download URL never changes. A skipped push leaves it on that commit, whose zip is the same apart from the commit in `README.txt`.
- A tag `v*` and `workflow_dispatch` always build.
- `workflow_dispatch` on `main` refreshes `main-build` by hand; on another branch it only builds the artifact.

## Versions

A version is a tag `v<major>.<minor>.<patch>` on a commit of `main`, such as `v0.1.0`. Its [release](https://github.com/SMB-M87/Kinetra-Lab/releases) holds what someone needs to see and to try that state without building anything:

| File | Published by | What it is |
| --- | --- | --- |
| `Kinetra-Lab-windows-x64.zip` | [release.yml](../../.github/workflows/release.yml) | The launcher and the applications for Windows, built from the tagged commit |
| `kinetra-lab-tour.mp4` | [tour.yml](../../.github/workflows/tour.yml) | The [tour video](../capture/README.md#the-tour-video) of that commit, with its voice |
| `kinetra-lab-tour-title.txt`, `kinetra-lab-tour-description.txt` | tour.yml | The title and the description for the upload to YouTube; the description holds the chapter list |
| `kinetra-lab-tour-transcript.json`, `kinetra-lab-tour-thumbnail.png` | tour.yml | The chapters and spoken lines with their times, and the picture of four moments |

The engine has no version number of its own: the tagged commit records Kinetra's commit as its submodule pointer, which `git ls-tree <tag> external/Kinetra` prints.

```mermaid
flowchart LR
    Run["Run the Tour workflow on main, with the version"] --> Preview["pre-release tour-preview: video, title, description"]
    Preview --> Watch{"the user watches it"}
    Watch -->|"a fault"| Fix["pull request, then run again"] --> Run
    Watch -->|"approved"| Tag["the user tags the preview's commit"]
    Tag --> Zip["release.yml: the Windows zip"]
    Tag --> Video["tour.yml: the approved video"]
    Zip --> Release["release v*"]
    Video --> Release
    Preview --> Upload["the user uploads the video to YouTube"]
```

*Takeaway:* nothing is tagged before the user has watched the video of exactly that commit, and the version's release gets that video, not a new render.

1. **Preview.** Run the *Tour* workflow on `main` (*Actions*, *Tour*, *Run workflow*, in the GitHub app too) and give it the version the state will get. After some forty minutes the pre-release [`tour-preview`](https://github.com/SMB-M87/Kinetra-Lab/releases/tag/tour-preview) holds the video and names the commit it was rendered from; its page shows the title and the description to copy.
2. **Approve.** The user watches the video. A fault becomes a pull request, and the workflow runs again on the new `main`.
3. **Tag.** The user sets the tag on the preview's commit, never an agent ([Git rules](../../external/Kinetra/.agents/README.md#git)): `git tag v0.1.0 <commit>` and `git push origin v0.1.0`, or on GitHub *Releases*, *Draft a new release*, with the new tag and that commit as its target. `release.yml` adds the zip to the release, and `tour.yml` adds the preview's files when the preview is of the tagged commit and of this version; a tag on any other commit renders that commit, which takes as long again.
4. **Upload.** The user downloads `kinetra-lab-tour.mp4` from the release or the preview, on a phone too, and uploads it to YouTube with the title and the description. The [README](../../README.md)'s thumbnail then gets the new video's link.

- **When.** The user decides which state becomes a version. A version comes with a tour of that state, so its number says which video shows it; the first is `v0.1.0`, the tour of December 2026.
- **Numbering.** Before `v1.0.0` the minor number goes up with each new version, and the patch number is for a repair of a version that is already out; such a repair gets a new tag, never a moved one.
- **`tour-preview`** is deleted and created again by each run of the workflow by hand, as `main-build` is, so its link stays the same and its tag names the commit of the video.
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
cmake --build --preset windows --target kinetra kinetra_demo kinetra_dotio kinetra_i4sim
tools/release/package_windows.sh build-windows dist/Kinetra-Lab-windows-x64.zip
```

## Changing this tool

- A new application executable goes into `executables` in `package_windows.sh`, into the workflow's build targets, and into the tree above.
- A new runtime file that the applications read must be copied next to the executables, like `i4sim-blueprints/`.
- `README-windows.txt` becomes `README.txt` in the zip, with `@COMMIT@` replaced and Windows line endings.
- A new input of the zip, the build or a test under a path the filter in `needs_build.sh` lets through must come out of the filter, or a change to it would neither be built and tested in CI nor released. A Lab path (Markdown, `docs/` or `.agents/`) goes into `read_anyway`, as `README.md`, `docs/media/` and `labs/i4sim/blueprints/` did; a Kinetra path (Markdown, `docs/`, `.agents/`, `.claude/`, `.codex/config.toml`, `.github/` or `tools/`) goes into `kinetra_read_anyway`, as Kinetra's `README.md` and `docs/media/` did, since `read_anyway` is matched only against Lab's own paths.
