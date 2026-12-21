# Kinetra-Lab documentation

Kinetra-Lab is where the [Kinetra](https://github.com/SMB-M87/Kinetra) engine is put to work: four labs (Demo, Dotio, i4sim and Evo) and the launcher `kinetra` that starts them. New here? Read the [project overview](Project-overview) first, with its videos and quick start, then pick one lab and read its page. How to play a lab and where its parts come from live on the lab's own page; the pages below the map explain what the labs share, the tools that look inside them, and how the work is done.

All of it can be read in Lab's [wiki](https://github.com/SMB-M87/Kinetra-Lab/wiki), where this page is the home page. Explaining pages are written on the `wiki` branch; the pages that stay with the code are published from `main` after each merge ([where a page lives](https://github.com/SMB-M87/Kinetra/wiki/Work-documentation#where-a-page-lives-and-how-it-changes)).

## Table of contents

- [The map](#the-map)
- [The labs](#the-labs)
- [Shared code and launcher](#shared-code-and-launcher)
- [Tools](#tools)
- [History](#history)
- [Releases](#releases)
- [Way of working](#way-of-working)

[Project overview](Project-overview) · [Agent rules](Work-agent-guide) · [Kinetra's wiki](https://github.com/SMB-M87/Kinetra/wiki)

## The map

```mermaid
flowchart TD
    Overview["Project overview"] --> Labs["Labs: the shared lab code"]
    Labs --> Demo
    Labs --> Dotio
    Labs --> I4sim["i4sim"]
    Labs --> Evo
    Overview --> Launcher["Launcher"]
    Labs --> Tools["Tools that look inside"]
    Tools --> History["History: measurements and logs"]
    Overview --> Work["Way of working"]
    Work --> Releases["Releases and videos"]
    Labs --> Core["Kinetra's engine wiki"]
```

*Takeaway:* every lab page stands on its own; the shared pages explain what the labs have in common, and each theme below has one entry page that a new page of that theme is listed under.

## The labs

Each lab's entry page says what it shows, how to play it and how it is built; its sub-pages hold the reference, the tests and the deeper designs.

- [Demo](Demo): scenarios on the engine; [your own scenes](Demo-scenes) to change and run with `--scene`; [tests](Demo-tests).
- [Dotio](Dotio): the port that isolates legacy coordinates and game rules, and its enemies' navigation; [tests](Dotio-tests).
- [i4sim](I4sim): the factory simulation; [its architecture](I4sim-architecture), how engine and application divide the work; [tests](I4sim-tests).
- [Evo](Evo): artificial life that builds; its [reference](Evo-reference), [decisions](Evo-decisions), [findings](Evo-findings), [tests](Evo-tests) and the designs listed on its page.

## Shared code and launcher

- [Labs](Labs): the code every lab shares, from the key binding to the run's store.
- [System architecture](Shared-architecture): how a lab's layers, the composition roots and the engine's targets fit together, how a session runs, and what the debug layers draw. Why the boundaries are as they are: Kinetra's [architecture](https://github.com/SMB-M87/Kinetra/wiki/Engine-architecture#system-context) and [conventions](https://github.com/SMB-M87/Kinetra/wiki/Work-conventions#engine-or-application); the why of a change is in its pull request's *Decisions*, older ones in the [decision index](https://github.com/SMB-M87/Kinetra/wiki/2026-12-01-decision-index) (0002 to 0007 are Demo and Dotio's).
- [Saved data](Shared-saved-data): the run's store and data folder, versioned documents, the saved settings and the scene files a person edits.
- [Diagnostics](Shared-diagnostics): the run log, snapshots, the agent channel and the inspector trace.
- [External dependencies](Shared-external): changing Kinetra from Lab, the submodule pointer and its detached HEAD.
- [Performance](Shared-performance): where the applications spend their time, and how to measure a change.
- [Windows](Shared-windows): the cross build from WSL, the native MSYS2 build, tests and CI.
- [Launcher](Launcher): the `kinetra` executable; [launcher and overlays](Launcher-overlays): registration, session transitions and overlay capture.
- [Build and verification](Project-overview#tests-and-resources), and [screenshots, clips and videos](Media) used by the project overview.

## Tools

[Tools](Tools) lists every tool. The ones a newcomer meets first:

- [Experiment harness](Tools-bench): `kinetra_bench` runs a lab's variants × scenarios × seeds and judges a candidate against a baseline on paired seeds; its [history](Tools-bench-history) per commit of `main`.
- [Media capture](Tools-capture): the screenshots, clips, shorts and the version's video.
- [Observing Evo on many seeds](Tools-evo_observe): how each tribe fared over many seeds.
- [Verification by impact](Tools-verify): the checks a branch's changed paths call for.
- [Windows release and web page](Tools-release): the ready-to-run zip, [the web page](Tools-release#the-web-page) and [its tests](Tools-web).
- The checks and pages of CI: [mathematics check](Tools-math_check), [logic file access check](Tools-logic_io), [clang-tidy](Tools-tidy), [coverage](Tools-coverage), [progress page](Tools-progress), [CI runs of `main`](Tools-ci).

## History

[History](History): the measurement histories of each lab, the Evo decision log and the performance log, kept as the record of how the numbers moved.

## Releases

- [Releases and videos](Releases): every version with its text, every published video, and [how a version is made](Releases#the-version-process) in Lab.
- [The newcomer test](Releases-newcomer-test): the fixed questions about Evo a fresh session answers before every tag.

## Way of working

How changes get in, and how agents and the user share the work. A newcomer who only wants to read the code can skip this.

- [Way of working](Work): Lab's pages, and Kinetra's pages that hold everything both repositories share.
- [Contributing](Work-contributing), the [security policy](SECURITY), and the [agent rules](Work-agent-guide) with Kinetra's [workflow](https://github.com/SMB-M87/Kinetra/wiki/Work-workflow), [conventions](https://github.com/SMB-M87/Kinetra/wiki/Work-conventions), [testing](https://github.com/SMB-M87/Kinetra/wiki/Tools-testing) and [documentation guide](https://github.com/SMB-M87/Kinetra/wiki/Work-documentation).
- [How agents work in Lab](Work-agents) and [continuous integration](Work-ci): what is Lab's own.
- What is changing now: the open pull requests and the issues labelled `now`; earlier changes under [Design documents](https://github.com/SMB-M87/Kinetra-Lab/wiki/Design-documents).
- What is planned: Lab's [issues](https://github.com/SMB-M87/Kinetra-Lab/issues) and [Kinetra's](https://github.com/SMB-M87/Kinetra/issues) by label (`next`, `later`, `idea`; `with-kinetra` or `with-lab` for both), milestones per version, and the [roadmap board](https://github.com/users/SMB-M87/projects/8) ([where what lives](https://github.com/SMB-M87/Kinetra/wiki/Work-github)).
- Mistakes reviews found before: the [review checklist](https://github.com/SMB-M87/Kinetra/blob/main/.agents/skills/pr-review/checklist.md), with its history in Lab's [review lessons](https://github.com/SMB-M87/Kinetra-Lab/wiki/Review-lessons) and [Kinetra's](https://github.com/SMB-M87/Kinetra/wiki/Review-lessons).
- Which file holds a name or a capability: the agent maps `docs/agent-map.md` and `external/Kinetra/docs/agent-map.md`, written by [agent_map.py](https://github.com/SMB-M87/Kinetra/wiki/Tools#agent_mappy).
