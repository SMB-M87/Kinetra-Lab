# Shorts of v0.2.0

The 36 shorts of v0.2.0: ten about the release and one or two about every showcase of Demo and i4sim, with the measurements their voice relies on. How a short is made, checked and published is on the [shorts page](Tools-capture-shorts); the texts to post and the schedule are in [catalog.py](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/shorts/v0_2_0/catalog.py), one script per short beside it (`short01.py` to `short36.py`).

[Shorts](Tools-capture-shorts) · [The v0.2.0 video](Tools-capture-releases-v0_2_0) · [Capture tool](Tools-capture)

## Table of contents

- [The release shorts](#the-release-shorts)
- [The showcase shorts](#the-showcase-shorts)
- [Measurements](#measurements)

## The release shorts

*Table 1: [Tools-capture-shorts-v0_2_0-1.csv](Tools-capture-shorts-v0_2_0-1.csv), 10 rows. Columns: Short; Layout; What it shows.*

## The showcase shorts

11 to 36 give each showcase an explainer, a comparison or both; 02 and 07 were already the explainers of Circle and Corridor retreat. The comparisons come in two series, each with a question for the comments. *Guess which one is my old code* (Demo) shows the clips as A and B until a beat reveals which runs legacy steering; the old code is above in some and below in others. *I deleted one rule* (i4sim) shows the showcase as it ships above and the same robots with one traffic rule off below, with a counter that runs while they stand stuck. The voice is dry and a little playful, in the first person, with pauses (a number among a scene's lines); the facts it says are checked like every other short's. The posting order is in the [schedule](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/shorts/v0_2_0/catalog.py).

*Table 2: [Tools-capture-shorts-v0_2_0-2.csv](Tools-capture-shorts-v0_2_0-2.csv), 16 rows. Columns: Showcase; Explainer; Comparison.*

## Measurements

**Short 01's measurement** (2026-12-08, `kinetra_evo --seed N --unschooled` and `--school demo`, `--seconds 30`): food eaten in 30 simulated seconds, before and after school. School gains on five seeds and loses on three; the short shows seed 5, the largest gain, and says that it was picked.

| Seed | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Before school | 447 | 526 | 19 | 336 | 14 | 107 | 338 | 447 |
| After school | 389 | 474 | 231 | 548 | 544 | 237 | 520 | 213 |

**What the telemetry of the other shorts says** (2026-12-08, on the build of this branch):

*Table 3: [Tools-capture-shorts-v0_2_0-3.csv](Tools-capture-shorts-v0_2_0-3.csv), 4 rows. Columns: Short; Measured; Said.*
