# Shorts of v0.2.0

Version 0.2.0 has 36 shorts. The first ten are about what was new in the release, mostly in Evo. The other 26 each show one scene of Demo or i4sim, explained or compared with a version that misses a rule. This page lists them, with the measurements behind their claims.

## Table of contents

- [The release shorts](#the-release-shorts)
- [The showcase shorts](#the-showcase-shorts)
- [Measurements](#measurements)

[Shorts](Tools-capture-shorts) · [Writing a short](Tools-capture-shorts-script) · [Documentation index](Home)

The scripts are `short01.py` to `short36.py` in [tools/capture/shorts/v0_2_0](https://github.com/SMB-M87/Kinetra-Lab/tree/main/tools/capture/shorts/v0_2_0). The texts to post and the order in which they go out are in [catalog.py](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/shorts/v0_2_0/catalog.py).

## The release shorts

- **01, *They learned to eat from a crowd simulation*** (native, then stacked). Demo's crowd teaches a brain to walk to a goal, and in the meadow food takes the goal's place. The same random brain before and after school, with the food each eats, and the tally of eight seeds.
- **02, *Sixteen strangers*** (panel). Demo's Circle with its routes drawn. Nobody talks, each body takes half of every dodge, and a preference to pass on the right makes the spiral.
- **03, *What an enemy thinks*** (panel). The five states of an enemy in Dotio, and what moves it from one to the next.
- **04, *Fire is a wall*** (native). A camp's fire among hunters, with the reach of its light drawn in. Over eight seeds, 56 grazers lived without fire and 82 with it.
- **05, *Directed itself*** (native). The line of data that Evo writes for every picture, and the label that hangs on it. The shot is filmed twice and gives the same data.
- **06, *The lazy ones win*** (native). Work pays the tribe, 110 grazers against 78, but not the worker: diligence fell in 45 of 48 runs.
- **07, *Who backs out*** (panel). Two robots of i4sim meet in a corridor, and one rule picks the one that reverses. It works for two robots and no more.
- **08, *Fire to mine*** (native, sped up). One tribe from its first second, climbing the ladder of crafts, with their clock and ours.
- **09, *Four tribes*** (native). The released world from minute ten to twenty, with the number of creatures in each tribe.
- **10, *The life of*** (native, one take). One founder from birth to its death at second 90, and its tribe's first fire after it.

## The showcase shorts

An *explainer* shows one scene and says what it is about. A *comparison* shows it twice, and each ends with a question for the comments. There are two series:

- ***Guess which one is my old code*** (Demo) calls the clips A and B until a pause reveals which one steers the old way.
- ***I deleted one rule*** (i4sim) shows the scene as it is above, and below the same robots with one traffic rule off. A counter runs while they stand stuck.

| Scene | Explainer | Comparison |
| --- | --- | --- |
| Demo · Maze | 11 *I broke my own maze*, 12 *One click* (the player's route) | — |
| Demo · Doorway | 13 *Two groups, one door* | 14 guess: they jostle in the door (below) |
| Demo · Corridor | — | 15 guess: head-on, they push (above) |
| Demo · Crossing | — | 16 guess: one agent left behind at a corner (below) |
| Demo · Circle | 02 *Sixteen strangers* | 17 guess: spiral or knot (above) |
| Demo · Bottleneck | 18 *Sixteen agents, one narrow exit* | 19 guess: the pile-up at the door (below) |
| Demo · Chaos | 20 *How often do they bump?* (the measured touches) | — |
| Demo · Fleet | 21 *Two fleets, one track* | 22 guess: the arrows scatter (above) |
| Demo · Swarm | — | 23 guess: ball or comet (below) |
| Demo · Rally | 24 *Forty agents, one parking lot* | 25 guess: they never settle (above) |
| i4sim · Junction crossing | 26 *Who waits?* | 27 deleted: deadlock in the crossing |
| i4sim · Corridor passing | 28 *One lane, traffic from both ends* | 29 deleted: nose to nose for good |
| i4sim · Corridor retreat | 07 *Who backs out* | 30 deleted: nobody backs out |
| i4sim · Predictive passing | 31 *Agree on sides* | 32 deleted: brake nose to nose, then squeeze past |
| i4sim · H crossing | 33 *Four robots, no map* | 34 the original profile: a knot in the middle |
| i4sim · Make way | 35 *A parked robot steps aside* | 36 deleted: the parked robot never moves |

"Above" and "below" say where the old code is.

## Measurements

**Short 01** measured the food eaten in 30 simulated seconds, before and after school, on 8 December 2026.

| Seed | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Before school | 447 | 526 | 19 | 336 | 14 | 107 | 338 | 447 |
| After school | 389 | 474 | 231 | 548 | 544 | 237 | 520 | 213 |

School helps on five seeds and hurts on three. The short shows seed 5, the largest gain, and says that it was picked for that.

Other shorts take their numbers from the data that Evo wrote while it was filmed, and the render checks them:

- **Short 05**: filming the shot twice gave the same 1,501 lines of data.
- **Short 08**: the first tribe of seed 1 lights a fire at 1:41 and builds huts at 4:47. It has fields at 7:17, the wheel at 8:04, kilns at 10:18, engines at 13:13 and the mine at 15:26. The mine appears after 23 seconds of the film.
- **Short 09**: the four tribes have 51, 6, 29 and 21 creatures at minute 10. The maze's tribe is gone in minute 13 and the meadow's in minute 18. At minute 20 there are 117 creatures left, 21 and 96 in two tribes.
- **Short 10**: founder 10 has a child at second 33. It picks up a piece of wood at 60, delivers it at 68, and dies of age at 90 with energy left. The tribe's first fire follows at 101, eleven seconds after its death.

The version's own video gives slightly other times and counts for shorts 08 and 09, because it read them from a census and not from the picture in which they show.
