# Documentation index

Design explanations live here; controls, gameplay and provenance live with the application sources. All of it can be read in Lab's [wiki](https://github.com/SMB-M87/Kinetra-Lab/wiki), where this page is the home page; it is written here and published after each merge to `main` ([how](../external/Kinetra/docs/documentation.md#the-wiki)).

## Table of contents

- [Visual overview](#visual-overview)
- [Architecture guides](#architecture-guides)
- [Source and usage guides](#source-and-usage-guides)

[Parent guide](../README.md) · [Agent rules](../.agents/README.md)

Directory guides: [media](media/README.md), [releases](releases/README.md).

## Visual overview

Follow the system guide first, then the application or interaction contract you need.

```mermaid
flowchart TD
    System["System architecture"] --> Demo["Demo README"]
    System --> Dotio["Dotio module guide"]
    System --> Factory["Factory simulation architecture"]
    System --> Launcher["Launcher and overlays"]
    Demo --> Sources["Lab source and test guides"]
    Dotio --> Sources
    Factory --> Sources
    Launcher --> Sources
    System --> Core["Kinetra core architecture"]
```

## Architecture guides

| Question | Guide |
| --- | --- |
| How do Lab, the engine and build targets fit together? | [System architecture](architecture.md) |
| Who owns Demo state, simulation and streamed terrain? | [Demo](../labs/demo/README.md#how-it-works) |
| How does the Dotio port isolate legacy coordinates and game rules, and how do its enemies use navigation? | [Dotio](../labs/dotio/README.md#structure) |
| How does the local C++ factory simulation divide engine and application responsibilities? | [Factory simulation architecture](factory-simulation-architecture.md) |
| How do registration, session transitions and overlay capture work? | [Launcher and overlays](launcher-overlays.md) |
| How do I build and run the applications on Windows? | [Windows](windows.md): MinGW-w64 cross build from WSL, native MSYS2 build, tests through interop, CI job |
| Why are the boundaries the way they are? | The rules are in Kinetra's [architecture](../external/Kinetra/docs/architecture.md#system-context) (what Kinetra and Lab own) and [conventions](../external/Kinetra/docs/conventions.md#engine-or-application) (which code belongs in the engine). Why they were chosen is in the *Decisions* of the pull request that chose them, a design document in the wiki. Kinetra's architecture decision records until 2026-12 are design documents there too ([index](https://github.com/SMB-M87/Kinetra/wiki/2026-12-01-decision-index)): 0002 to 0007 record the Demo and Dotio decisions from before the applications moved to Lab |
| What is changing now, and why? | The open pull requests, and issues labelled `now`; earlier changes under [Design documents](https://github.com/SMB-M87/Kinetra-Lab/wiki/Design-documents) in the wiki |
| Where do the applications spend their time, and how do I measure a change? | [Performance](performance.md): the baseline of 2026-11-23, the hotspots and the profiling commands |
| Which mistakes did reviews find before? | The [review checklist](../external/Kinetra/.agents/skills/pr-review/checklist.md), for both repositories; its history in the [review lessons](https://github.com/SMB-M87/Kinetra-Lab/wiki/Review-lessons) and [Kinetra's](https://github.com/SMB-M87/Kinetra/wiki/Review-lessons) |
| What is planned next, and which ideas are waiting? | The [issues](https://github.com/SMB-M87/Kinetra-Lab/issues) by label `next`, `later` and `idea`; engine work in [Kinetra's](https://github.com/SMB-M87/Kinetra/issues), work in both in one issue labelled `with-kinetra` or `with-lab`. The version in the making and the next one have a milestone, everything else is backlog; the [Kinetra roadmap](https://github.com/users/SMB-M87/projects/8) board shows the sprint, the backlog and the release log |
| How do I change Kinetra from Lab, update the submodule pointer, or get the submodule off its detached HEAD? | [External dependencies](../external/README.md) |
| How do agents and the user work together, and what is Lab's own in it? | [How agents work in Lab](agents.md), and Kinetra's guide [How agents work here](https://github.com/SMB-M87/Kinetra/blob/main/docs/agents.md) |
| Which file or module holds a name or a capability, in one line each? | Lab's agent map, `docs/agent-map.md`, and the engine's, `external/Kinetra/docs/agent-map.md`, both written at a session's start by `tools/agent_maps.sh` with [agent_map.py](../external/Kinetra/tools/README.md#agent_mappy) |
| How do we work (cycle, conventions, tests, docs)? | [Agent rules](../.agents/README.md), and in Kinetra: [workflow](../external/Kinetra/docs/workflow.md), [conventions](../external/Kinetra/docs/conventions.md), [testing](../external/Kinetra/docs/testing.md), [documentation guide](../external/Kinetra/docs/documentation.md) |
| How do issues, discussions, the board, checks and releases fit together across both repositories, and how is the work of agents traced? | [GitHub in the process](../external/Kinetra/docs/github.md), in Kinetra |
| How do I report a vulnerability? | [Security policy](../SECURITY.md) |
| How can I contribute? | [CONTRIBUTING.md](../CONTRIBUTING.md) |

## Source and usage guides

- [Labs](../labs/README.md), [Demo](../labs/demo/README.md), [Dotio](../labs/dotio/README.md), [i4sim](../labs/i4sim/README.md) and [Evo](../labs/evo/README.md).
- [Launcher](../launcher/README.md).
- [Build and verification](../README.md#tests-and-resources).
- [Screenshots, clips and demo video](media/README.md) used by the project overview, and the [capture tool](../tools/capture/README.md) that generates them.
- [Windows release](../tools/release/README.md): the ready-to-run zip, how CI publishes it, and [versions](../tools/release/README.md#versions): when a version is made, and what its release holds.
- [The web page](../tools/release/README.md#the-web-page): the launcher in a browser tab on GitHub Pages, and [its tests](../tools/web/README.md) in headless Chromium.
- [Releases and videos](releases/README.md): every version with the text that says what it adds, and every published video.
- [Experiment harness](../tools/bench/README.md): `kinetra_bench`, which runs a lab's variants × scenarios × seeds on every thread, compares the results with an earlier output or a recording, and judges a candidate against a baseline on paired seeds, within one build or against `origin/main`.
- [Observing Evo on many seeds](../tools/evo_observe/README.md): the script that runs Evo observed on many seeds in parallel and sums up how each tribe fared.
- [Verification by impact](../tools/verify/README.md): the script that shows or runs the checks a branch's changed paths call for, and [its table](../tools/verify/impact.md).
- [Mathematics check](../tools/math_check/README.md): the CI script that fails a pull request on new mathematics in an application, and its allowlist.
- [clang-tidy on changed files](../tools/tidy/README.md): the CI script that runs `.clang-tidy`'s checks on the C++ files a pull request changes.
- [Coverage report](../tools/coverage/README.md): the logic suites' line and branch coverage per module, which CI adds to the summary of every run on `main`.
- [Core architecture](../external/Kinetra/docs/architecture.md) for reusable engine contracts.
