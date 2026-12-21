# Tools

Lab's own development scripts and programs, one page each: the experiment harness and its history, media capture and the videos it films, the release and the web page, and the checks a change meets. The scripts shared with Kinetra, such as `check_docs.py` and `wiki_publish.py`, are on Kinetra's [Tools](https://github.com/SMB-M87/Kinetra/wiki/Tools) page.

## Table of contents

- [Experiments](#experiments)
- [Media and videos](#media-and-videos)
- [Release and web page](#release-and-web-page)
- [Checks](#checks)

[Documentation index](Home) · [Agent guide](Work-agent-guide)

## Experiments

- [Experiment harness](Tools-bench): `kinetra_bench` runs a lab's variants × scenarios × seeds on every thread and judges a candidate against a baseline.
- [Experiment history](Tools-bench-history): the harness's results per commit of `main`, charted on the Pages site.
- [Observing Evo on many seeds](Tools-evo_observe): `observe_seeds.py` runs Evo observed on many seeds and sums up how each tribe fared; [the v0.3.0 measurement batch](Tools-evo_observe-examples-v0_3_0) is its example.

## Media and videos

- [Media capture](Tools-capture): `kinetra_capture` renders the screenshots and clips from real sessions with a fixed seed.
- [The v0.2.0 video](Tools-capture-releases-v0_2_0) and [the v0.3.0 video](Tools-capture-releases-v0_3_0): each version's own video.
- [Shorts](Tools-capture-shorts): vertical videos of one idea each; [the shorts of v0.2.0](Tools-capture-shorts-v0_2_0).
- [Progress page](Tools-progress): what merged since the last version, with the newest clips.

## Release and web page

- [Windows release and web page](Tools-release): the ready-to-run zip and the launcher in a browser tab.
- [Web page tests](Tools-web): the web build checked in headless Chromium.

## Checks

- [Verification by impact](Tools-verify): `verify_impact.py` picks the verification a change needs, from the [impact table](Tools-verify-impact).
- [CI tools](Tools-ci): `windows_watch.py` and the other scripts of CI's jobs.
- [Coverage report](Tools-coverage): which lines of Lab's logic the tests run.
- [Mathematics check](Tools-math_check): `check_math.py` keeps mathematics out of Lab's applications.
- [Logic file access check](Tools-logic_io): `check_logic_io.py` keeps file access out of the applications' logic.
- [clang-tidy on changed files](Tools-tidy): `tidy_changed.py` on the C++ files a change touches.
