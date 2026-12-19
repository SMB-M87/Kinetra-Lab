# Kinetra-Lab documentation

Kinetra-Lab is where the [Kinetra](https://github.com/SMB-M87/Kinetra) engine is put to work: four labs (Demo, Dotio, i4sim and Evo) and the launcher `kinetra` that starts them. New here? Read the [project overview](Project-overview) first, with its videos and quick start, then pick one lab and read its page. The guides below explain the design behind the labs; how to play a lab and where its parts come from live on the lab's own page.

All of it can be read in Lab's [wiki](https://github.com/SMB-M87/Kinetra-Lab/wiki), where this page is the home page. It is written here and published after each merge to `main` ([how](https://github.com/SMB-M87/Kinetra/wiki/Work-documentation#the-wiki)).

## Table of contents

- [Where to start](#where-to-start)
- [Architecture guides](#architecture-guides)
- [How we work](#how-we-work)
- [Source and usage guides](#source-and-usage-guides)

[Parent guide](Project-overview) · [Agent rules](Work-agent-guide)

Directory guides: [media](Media), [releases](Releases).

## Where to start

Start with the project overview, then one lab; the system architecture and the launcher guide tie the labs together.

```mermaid
flowchart TD
    Overview["Project overview"] --> Labs["Labs: the shared lab code"]
    Labs --> Demo["Demo"]
    Labs --> Dotio["Dotio"]
    Labs --> I4sim["i4sim"]
    Labs --> Evo["Evo"]
    I4sim --> Factory["Factory simulation architecture"]
    Overview --> System["System architecture"]
    System --> Launcher["Launcher and overlays"]
    System --> Tools["Tools: bench, capture, release, verify"]
    System --> Core["Kinetra core architecture"]
```

*Takeaway:* every lab page stands on its own; the architecture guides explain what the labs share.

## Architecture guides

| Question | Guide |
| --- | --- |
| How do Lab, the engine and build targets fit together? | [System architecture](Shared-architecture) |
| Who owns Demo state, simulation and streamed terrain? | [Demo](Demo#how-it-works) |
| How does the Dotio port isolate legacy coordinates and game rules, and how do its enemies use navigation? | [Dotio](Dotio#structure) |
| How does the local C++ factory simulation divide engine and application responsibilities? | [Factory simulation architecture](I4sim-architecture) |
| How do registration, session transitions and overlay capture work? | [Launcher and overlays](Launcher-overlays) |
| How do I build and run the applications on Windows? | [Windows](Shared-windows): cross build from WSL, native MSYS2 build, tests and CI |
| Why are the boundaries the way they are? | Kinetra's [architecture](https://github.com/SMB-M87/Kinetra/wiki/Engine-architecture#system-context) and [conventions](https://github.com/SMB-M87/Kinetra/wiki/Work-conventions#engine-or-application); the why is in each pull request's *Decisions*, and older decisions in the [decision index](https://github.com/SMB-M87/Kinetra/wiki/2026-12-01-decision-index) (0002 to 0007 are Demo and Dotio's) |
| Where do the applications spend their time, and how do I measure a change? | [Performance](Shared-performance) |
| How do I change Kinetra from Lab, update the submodule pointer, or get the submodule off its detached HEAD? | [External dependencies](Shared-external) |

## How we work

Planning, reviews, releases and how agents and the user share the work. A newcomer who only wants to read the code can skip this section.

| Question | Guide |
| --- | --- |
| What is changing now, and why? | The open pull requests and issues labelled `now`; earlier changes under [Design documents](https://github.com/SMB-M87/Kinetra-Lab/wiki/Design-documents) |
| Which mistakes did reviews find before? | The [review checklist](https://github.com/SMB-M87/Kinetra/blob/main/.agents/skills/pr-review/checklist.md); its history in Lab's [review lessons](https://github.com/SMB-M87/Kinetra-Lab/wiki/Review-lessons) and [Kinetra's](https://github.com/SMB-M87/Kinetra/wiki/Review-lessons) |
| What is planned next, and which ideas are waiting? | Lab's [issues](https://github.com/SMB-M87/Kinetra-Lab/issues) and [Kinetra's](https://github.com/SMB-M87/Kinetra/issues) by label (`next`, `later`, `idea`; `with-kinetra` or `with-lab` for both), milestones per version, and the [roadmap board](https://github.com/users/SMB-M87/projects/8) |
| How do agents and the user work together, and what is Lab's own in it? | [How agents work in Lab](Work-agents), and Kinetra's [How agents work here](https://github.com/SMB-M87/Kinetra/wiki/Work-agents) |
| Which file or module holds a name or a capability, in one line each? | The agent maps `docs/agent-map.md` and `external/Kinetra/docs/agent-map.md`, written at a session's start by [agent_map.py](https://github.com/SMB-M87/Kinetra/wiki/Tools#agent_mappy) |
| How do we work (cycle, conventions, tests, docs)? | [Agent rules](Work-agent-guide), and in Kinetra: [workflow](https://github.com/SMB-M87/Kinetra/wiki/Work-workflow), [conventions](https://github.com/SMB-M87/Kinetra/wiki/Work-conventions), [testing](https://github.com/SMB-M87/Kinetra/wiki/Tools-testing), [documentation guide](https://github.com/SMB-M87/Kinetra/wiki/Work-documentation) |
| How do issues, discussions, the board, checks and releases fit together, and how is the work of agents traced? | [GitHub in the process](https://github.com/SMB-M87/Kinetra/wiki/Work-github), in Kinetra |
| How is a version made and released? | [Releases](Releases#the-version-process) |
| How do I report a vulnerability? | [Security policy](SECURITY) |
| How can I contribute? | [CONTRIBUTING.md](Work-contributing) |

## Source and usage guides

- [Labs](Labs), [Demo](Demo), [Dotio](Dotio), [i4sim](I4sim) and [Evo](Evo).
- [Launcher](Launcher).
- [Your own scenes](Demo-scenes): change a Demo scene in a text editor and run it with `--scene`.
- [Build and verification](Project-overview#tests-and-resources).
- [Screenshots, clips and videos](Media) used by the project overview, and the [capture tool](Tools-capture) that generates them.
- [Windows release](Tools-release): the ready-to-run zip and how CI publishes it; [the version process](Releases#the-version-process): when a version is made, and what its release holds.
- [The web page](Tools-release#the-web-page): the launcher in a browser tab on GitHub Pages, and [its tests](Tools-web) in headless Chromium.
- [Releases and videos](Releases): every version with the text that says what it adds, and every published video.
- [Experiment harness](Tools-bench): `kinetra_bench` runs a lab's variants × scenarios × seeds on every thread, compares the results with an earlier output or a recording, and judges a candidate against a baseline on paired seeds.
- [Observing Evo on many seeds](Tools-evo_observe): runs Evo observed on many seeds in parallel and sums up how each tribe fared.
- [Verification by impact](Tools-verify): shows or runs the checks a branch's changed paths call for, and [its table](Tools-verify-impact).
- [Mathematics check](Tools-math_check): fails a pull request on new mathematics in an application, and its allowlist.
- [clang-tidy on changed files](Tools-tidy): runs `.clang-tidy`'s checks on the C++ files a pull request changes.
- [Progress page](Tools-progress): the static page GitHub Pages refreshes after every merge to `main`, with what merged since the last version and the newest clips.
- [Experiment history](Tools-bench-history): the standard experiments' results per commit of `main`, kept on the branch `bench-data` and charted on GitHub Pages at `/bench/`.
- [Coverage report](Tools-coverage): the logic suites' line and branch coverage per module, in the summary of every CI run on `main`, and `main`'s report per file on GitHub Pages at `/coverage/`.
- [CI runs of `main`](Tools-ci): which Windows entries of CI a pull request runs, and the watch that turns a red run of any CI job of `main` into one issue, `CI red on main`.
- [Core architecture](https://github.com/SMB-M87/Kinetra/wiki/Engine-architecture) for reusable engine contracts.
