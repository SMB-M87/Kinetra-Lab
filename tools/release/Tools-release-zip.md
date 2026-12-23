# Building the Windows zip

Someone who wants to try the labs should not need a compiler. So a workflow builds the program for Windows and packs it with everything it needs. The same workflow also checks, after a merge, that this still works. Most of its care goes into one question: does this change need a new build at all?

## Table of contents

- [From commit to zip](#from-commit-to-zip)
- [Does this change need a build?](#does-this-change-need-a-build)
- [Changing what counts](#changing-what-counts)
- [Try it yourself](#try-it-yourself)
- [Changing what is in the zip](#changing-what-is-in-the-zip)

[Windows release and web page](Tools-release) · [Documentation index](Home)

## From commit to zip

```mermaid
flowchart LR
    Main["push to main"] --> Ask{"can it change the zip?"}
    Ask -->|no| Skip["no build"]
    Ask -->|"yes, or unsure"| Build
    Tag["a version's tag,<br/>or started by hand"] --> Build["build for Windows"]
    Build --> Check["check which DLLs it needs"]
    Check --> Zip["pack and sign the origin"]
    Zip -->|"a tag"| Release["the version's release"]
    Zip -->|"a branch"| Artifact["kept with the run only"]
```

*Takeaway:* only a version's tag publishes a zip. A push to `main` builds one to find out early whether it still can.

The build runs on Linux and makes programs for Windows, a *cross build* with MinGW-w64 ([Windows](Shared-windows)). If a merge breaks that build, you want to know at that merge. Otherwise it would show up on the day of the release, after everything else was approved.

The compiler's own libraries are built into the program, so it needs only `SDL2.dll` and what Windows brings. The workflow checks that for every program. It does not repeat the tests: the pull request's checks already ran them, on Windows too.

Every zip gets a signed statement of where it came from, right after packing. So a zip from a branch can be [checked](Tools-release#check-a-download) just like one from a release.

A zip from `main` or a branch is kept with its run and published nowhere. The releases page lists versions only, and each shows what is new since the one before.

## Does this change need a build?

Correcting a sentence in a guide should not cost a full build on three platforms. [needs_build.sh](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/release/needs_build.sh) looks at the files that changed between two commits and answers `true` or `false`. Three places ask it: the release workflow after a push, [CI](Work-ci-gate#can-this-change-break-anything) for every pull request, and the [verification tool](Tools-verify) on your machine. So they never disagree.

A build is skipped only when *every* changed file is harmless:

| In | Harmless | Harmless-looking, but builds |
| --- | --- | --- |
| Lab | Markdown, `docs/`, `.agents/`, the issue forms | `README.md`, `docs/media/`, `labs/i4sim/blueprints/`, `labs/evo/docs/ui-study.md` |
| Kinetra, when its revision moved | Markdown, `docs/`, `.agents/`, `.claude/`, `.codex/config.toml`, `.github/`, `tools/` | `README.md`, `docs/media/` |

Why the exceptions? A test reads the READMEs, the pictures and the study page, and the blueprints are part of the zip. A new picture therefore builds a zip that cannot differ from the last one. That is a small price for having one rule instead of two.

When Lab moves to a newer Kinetra, the script fetches Kinetra and looks at what changed between the two revisions there.

**Any doubt means a build.** An unknown commit, a failed download, a command that breaks: the answer is `true`. A renamed file counts under its old and its new name, so source code moved into `docs/` still builds.

## Changing what counts

Suppose a test starts to read a page under `docs/`. Then a change to that page can break the test, yet the script would call it harmless and CI would skip the test. So the page has to become an exception:

- a file of Lab goes into `read_anyway`;
- a file of Kinetra goes into `kinetra_read_anyway`. The first list is compared with Lab's own files only.

A pull request that changes the script is judged by the copy on `main`, but must also make its own copy say "build". Otherwise a broken script could switch off the checks for every pull request after it.

## Try it yourself

To see what the script says about the newest merge (`true` or `false`, with the reason beside it):

```sh
git fetch origin main
tools/release/needs_build.sh origin/main~1 origin/main
```

To build the zip, you need the cross compiler from the [Windows page](Shared-windows#quick-start-from-wsl):

```sh
cmake --preset windows
cmake --build --preset windows --target kinetra kinetra_demo kinetra_dotio kinetra_i4sim kinetra_evo kinetra_reversi kinetra_skatepark
tools/release/package_windows.sh build-windows dist/Kinetra-Lab-windows-x64.zip
```

## Changing what is in the zip

The labs also exist as programs of their own. The workflow still builds and checks them, but they are not in the zip, because the launcher starts every lab.

- **A new lab** gets into the zip by itself, through the launcher. Add its own program to the build targets in `release.yml`, so that the check of its DLLs covers it, but not to `executables` in `package_windows.sh`.
- **A new file that a lab reads** has to be copied next to the program, as `i4sim-blueprints/` is.
- **The text for the person who unzips it** is `README-windows.txt`. It becomes `README.txt`, with the commit filled in and the line endings of Windows.
