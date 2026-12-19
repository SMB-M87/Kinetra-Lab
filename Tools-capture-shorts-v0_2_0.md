# Shorts of v0.2.0

The 36 shorts of v0.2.0: ten about the release and one or two about every showcase of Demo and i4sim, with the measurements their voice relies on. How a short is made, checked and published is on the [shorts page](Tools-capture-shorts); the texts to post and the schedule are in [catalog.py](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/shorts/v0_2_0/catalog.py), one script per short beside it (`short01.py` to `short36.py`).

[Shorts](Tools-capture-shorts) · [The v0.2.0 video](Tools-capture-releases-v0_2_0) · [Capture tool](Tools-capture)

## Table of contents

- [The release shorts](#the-release-shorts)
- [The showcase shorts](#the-showcase-shorts)
- [Measurements](#measurements)

## The release shorts

| Short | Layout | What it shows |
| --- | --- | --- |
| 01 *They learned to eat from a crowd simulation* | native, then stacked | Demo's crowd teaches walking to a goal; in the meadow food takes the goal's place. The proof is the same random brain on one seed, before school (`--unschooled`) and after Demo's (`--school demo`), stacked, with the food each eats; and the tally of eight seeds |
| 02 *Sixteen strangers* | panel | Demo's Circle with its route lines: nobody talks, each takes half of every dodge, and a preference to pass on the right makes the spiral |
| 03 *What an enemy thinks* | panel | Dotio's debug clip: the five AI states and what moves an enemy from one to the next |
| 04 *Fire is a wall* | native, on a camp | A camp's fire among Demo's hunters, its light's reach drawn from the telemetry; the findings' eight seeds: 56 grazers without fire, 82 with it |
| 05 *Directed itself* | native, with its telemetry line | The line of telemetry of every frame, threaded to the subject; the shot filmed twice, the same telemetry |
| 06 *The lazy ones win* | native, on a carrier | Work pays the tribe (110 against 78 grazers) and not the worker (diligence fell in 45 of 48 runs) |
| 07 *Who backs out* | panel | i4sim's Corridor retreat: the rule that picks the mover that reverses, and its limit of two movers |
| 08 *Fire to mine* | native, time-lapse | Seed 1's tribe 0 from its first second: the ladder of crafts as it is climbed, with their clock and ours |
| 09 *Four tribes* | native, with bars | The release's open world from minute ten to twenty, the census of each tribe from the telemetry |
| 10 *The life of* | native, one take | Founder number ten of seed 1, from second 0 to its death at 90, and its tribe's first fire after it |

## The showcase shorts

11 to 36 give each showcase an explainer, a comparison or both; 02 and 07 were already the explainers of Circle and Corridor retreat. The comparisons come in two series, each with a question for the comments. *Guess which one is my old code* (Demo) shows the clips as A and B until a beat reveals which runs legacy steering; the old code is above in some and below in others. *I deleted one rule* (i4sim) shows the showcase as it ships above and the same robots with one traffic rule off below, with a counter that runs while they stand stuck. The voice is dry and a little playful, in the first person, with pauses (a number among a scene's lines); the facts it says are checked like every other short's. The posting order is in the [schedule](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/shorts/v0_2_0/catalog.py).

| Showcase | Explainer | Comparison |
| --- | --- | --- |
| Demo · Maze | 11 *I broke my own maze*, 12 *One click* (the player's route) | |
| Demo · Doorway | 13 *Two groups, one door* | 14 guess: they jostle in the door (old code below) |
| Demo · Corridor | | 15 guess: head-on, they push (old code above) |
| Demo · Crossing | | 16 guess: one agent left behind at a corner (old code below) |
| Demo · Circle | 02 *Sixteen strangers* | 17 guess: spiral or knot (old code above) |
| Demo · Bottleneck | 18 *Sixteen agents, one narrow exit* | 19 guess: the pile-up at the door (old code below) |
| Demo · Chaos | 20 *How often do they bump?* (the measured touches) | |
| Demo · Fleet | 21 *Two fleets, one track* | 22 guess: the arrows scatter (old code above) |
| Demo · Swarm | | 23 guess: ball or comet (old code below) |
| Demo · Rally | 24 *Forty agents, one parking lot* | 25 guess: they never settle (old code above) |
| i4sim · Junction crossing | 26 *Who waits?* | 27 deleted: deadlock in the crossing |
| i4sim · Corridor passing | 28 *One lane, traffic from both ends* | 29 deleted: nose to nose for good |
| i4sim · Corridor retreat | 07 *Who backs out* | 30 deleted: nobody backs out |
| i4sim · Predictive passing | 31 *Agree on sides* | 32 deleted: brake nose to nose, then squeeze past |
| i4sim · H crossing | 33 *Four robots, no map* | 34 the original profile: a knot in the middle |
| i4sim · Make way | 35 *A parked robot steps aside* | 36 deleted: the parked robot never moves |

## Measurements

**Short 01's measurement** (2026-12-08, `kinetra_evo --seed N --unschooled` and `--school demo`, `--seconds 30`): food eaten in 30 simulated seconds, before and after school. School gains on five seeds and loses on three; the short shows seed 5, the largest gain, and says that it was picked.

| Seed | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Before school | 447 | 526 | 19 | 336 | 14 | 107 | 338 | 447 |
| After school | 389 | 474 | 231 | 548 | 544 | 237 | 520 | 213 |

**What the telemetry of the other shorts says** (2026-12-08, on the build of this branch):

| Short | Measured | Said |
| --- | --- | --- |
| 08 | Tribe 0 of `--seed 1 --settle`: fire lit at 1:41, huts 4:47, fields 7:17, the wheel 8:04, kilns 10:18, engines 13:13, the mine 15:26 (the frame's time; the v0.2.0 video said 7:16, 10:16 and 13:11 from its census) | Fire at 1:41, the mine at 15:26 on their clock and 0:23 on ours |
| 09 | The stored open world: 51, 6, 29 and 21 at minute 10; the maze's tribe gone in minute 13, the meadow's in minute 18; at minute 20, 117 grazers: 0, 0, 21 and 96 (the v0.2.0 video said 20 and 97) | Minutes 13 and 18; two tribes gone |
| 10 | Founder 10 of `--seed 1 --settle`: a child at second 33, a piece of wood picked up at 60 and delivered at 68, dead of age at 90 with energy left; tribe 0's first fire at 101 | Seconds 33, 60, 90 and eleven seconds later |
| 05 | The shot filmed twice from `--open-world`: the same 1,501 lines of telemetry | The same telemetry, line for line |
