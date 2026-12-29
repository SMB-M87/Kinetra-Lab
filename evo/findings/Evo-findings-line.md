# How fast one family grows in Evo

Evo opens on a single creature. For that to work as a story, its family must stay small enough to follow, and still light its first fire before the first night. The first measurement showed the opposite: the crafts came in time, but the family exploded. This page tells how that was found and what fixed it.

## Table of contents

- [What the story needs](#what-the-story-needs)
- [The pace of one line](#the-pace-of-one-line)
- [A sparse meadow for one line](#a-sparse-meadow-for-one-line)
- [Which food was tried](#which-food-was-tried)
- [One line in the large world](#one-line-in-the-large-world)
- [Measure it again](#measure-it-again)

[Evo: findings](Evo-findings) · [Documentation index](Home)

Except for the large world, everything here was measured on 2026-12-18, with bodies, on seeds 1 to 10 for ten simulated minutes each. Nights came later and are on [their own page](Evo-findings-night).

## What the story needs

The [redesign](Evo-redesign) shows one creature and its child in the first minute, a family of about eleven around a fire at minute four, and a hut within ten minutes. In numbers:

- a first fire (FIRE) before the night falls, at 240 seconds;
- a first hut (HUT) within 600 seconds;
- 8 to 20 grazers alive at minute four. The eleven comes from a picture, and this range is a reading of it;
- no line that dies out before the night.

A step counts at its first sign: the first child born, the first camp founded, the first fire lit, the first hut raised, the first field laid out. The world is a settling meadow with one founder, a graduate of the meadow's school, without rescue and without hunters.

## The pace of one line

*Does one line climb fast enough with the ordinary food?* The steps in seconds, over the ten seeds:

| Step | Fastest | Median | Slowest | Seeds that reach it |
| --- | ---: | ---: | ---: | ---: |
| First child | 3 | 5 | 9 | 10 |
| First camp | 7 | 13.5 | 29 | 10 |
| First fire | 36 | 58 | 151 | 10 |
| First hut | 54 | 129 | 374 | 10 |
| First field | 232 | 312 | 546 | 9 |

**The pace is fine.** Fire and hut come in time on every seed, and no line dies out.

**The family is far too large.** One grazer becomes 42 to 199 within the first minute and 162 to 184 by the fourth. That is about what the whole meadow can hold. A meadow starts with 160 pieces of food, and to a lone creature that is a feast: it splits every few seconds.

So the crafts needed no change. The food did.

## A sparse meadow for one line

*Which food gives a small family that still lives?* A world of one founder now starts with 60 pieces instead of 160, grows 2 a second instead of 14, and holds at most 160 instead of 260. Other worlds keep their food. The same seeds, before and after:

| | Ordinary food | Sparse meadow |
| --- | --- | --- |
| Living at 1 minute | 42 to 199 | 3 to 19 (median 14) |
| Living at 4 minutes | 162 to 184 | 3 to 18 (median 10) |
| Living at 10 minutes | 164 to 196 | 5 to 49 (median 24) |
| First fire, median | 58 s | 78 s |
| First hut, median | 129 s | 283 s |
| Hut within ten minutes | 10 of 10 | 9 of 10 |
| Lines that died out | 0 | 0 |

The family is of the right size on 7 of the 10 seeds. Fire still comes before the night on all ten, after 37 to 166 seconds. Seed 8 has a fire but no hut within ten minutes.

On twenty more seeds, 11 to 30, it holds a little more loosely. Fire came in time on all 20 and the hut on 18. The family had 8 to 20 grazers at minute four on 12 of them, and one line died out, at 223 seconds. A family this small swings with each birth and death, from 2 to 25 at minute four. The eleven of the picture is the middle of that swing and nothing a seed can promise.

## Which food was tried

Two numbers matter, and they do different things. The food *at the start* sets the size of the family. The *regrowth* sets whether it survives. The table counts seeds out of ten:

| Food a second, at the start, at most | Fire in time | Hut in time | 8 to 20 at 4 minutes | Died out |
| --- | ---: | ---: | ---: | ---: |
| 14, 160, 260 (ordinary) | 10 | 10 | 0 | 0 |
| 4, 160, 160 | 10 | 10 | 0 | 0 |
| 2, 160, 160 | 10 | 10 | 3 | 0 |
| 2, 80, 160 | 9 | 10 | 7 | 0 |
| **2, 60, 160 (chosen)** | **10** | **9** | **7** | **0** |
| 1.5, 160, 160 | 9 | 6 | 4 | 3 |

Starting with 80 pieces looks as good here, but on seeds 11 to 30 it lost two lines and had the right size on only 8.

**Being sparse from the first second kills the line.** With 4 pieces at the start and at most 40, it died out on 7 of 10 seeds, most before the first night. The founder needs plenty at first; slow growth may come after.

**One patch of food does not work either.** It keeps a family of about 30, but only 2 seeds lit a fire. Probably the family stays at the patch, away from the wood.

## One line in the large world

*How far does a family come by itself in the [large world](Evo-habitats-regions)?* Fifty seeds from each of the launcher's four starts, sixty simulated minutes, with nights and [carcasses](Evo-carcasses-and-growth) and without a player's hand. The table counts the lines that reach a step, with the median time in minutes:

| Step | ONE LINE | RIVER | RIFT | MAZE |
| --- | ---: | ---: | ---: | ---: |
| Fire | 50 (2.4) | 46 (1.9) | 50 (2.4) | 49 (3.9) |
| Across the river | 50 (5.3) | 46 (3.3) | 3 (41.2) | 0 |
| Hut | 47 (7.6) | 42 (6.0) | 3 (56.6) | 0 |
| Field | 38 (8.6) | 37 (7.2) | 2 (45.5) | 0 |
| Cart | 30 (11.4) | 27 (8.9) | 1 (31.5) | 0 |
| Kiln | 17 (15.5) | 19 (12.7) | 0 | 0 |
| Engine | 5 (17.8) | 7 (15.7) | 0 | 0 |
| Mine | 1 (18.9) | 0 | 0 | 0 |
| Died out | 10 | 10 | 0 | 0 |

**Stone decides.** From the rift and the maze families live on, but hardly ever cross the river, so almost nothing is built after the fire. Nearly all progress falls in the first half hour, and so do most of the deaths.

**One family in five dies out** from the meadow and from the river. Of the twenty that did, six had already laid out a field: a field does not make a family safe.

**A hut comes about as soon as in the small meadow.** Within ten minutes 43 of the 50 lines from the meadow have one, against 9 of 10 in the sparse meadow above, where stone lies all around.

*What do the carcasses do?* The same seeds without them:

| | ONE LINE | RIVER | RIFT | MAZE |
| --- | ---: | ---: | ---: | ---: |
| Died out, with carcasses and without | 10, 17 | 10, 12 | 0, 1 | 0, 0 |
| Kiln, with and without | 17, 6 | 19, 13 | 0, 0 | 0, 0 |
| Living after an hour, mean | 18.2, 13.7 | 18.1, 15.2 | 17.4, 16.7 | 18.6, 17.6 |

They help most from the meadow, where nearly three times as many lines reach a kiln. For the deaths alone, fifty seeds are too few to be sure.

**From the meadow a line without carcasses has a harder time than when this was first measured.** On 2026-12-22 the same count had 5 lines die out and 7 reach an engine; now it has 17 and 1. From the river the change is smaller: 9 died out then and 12 now. Until the first crossing both counts give the same numbers. Which of the rules that changed in between did this has not been traced.

*How often does a run [end](Evo-playing-end) by itself within the hour?* From ONE LINE 38 of 50 won and 7 died out first; from RIVER it was 37 and 7. From MAZE and RIFT 49 of 50 each reached the river and won.

**Where these figures come from.** The workflow [*Evo acts*](Work-ci-housekeeping#measuring-evos-acts) played and counted the 400 runs on 2026-12-29: [run 52544716963](https://github.com/SMB-M87/Kinetra-Lab/actions/runs/52544716963), commit `caf593828`, seeds 1 to 50. An earlier run on `4d63ad3ec` gave the same tables. An agent that reviewed this recounted the table, the deaths, the huts and the wins from the log.

## Measure it again

```sh
cmake --build --preset release --target kinetra_evo
tools/evo_observe/observe_seeds.py --seeds 1-10 --seconds 600 --output /tmp/pace -- --graduates --settle --one-founder --night off
tools/evo_observe/pace.py /tmp/pace
```

For the large world there are files, one for each start, that also play it without carcasses:

```sh
tools/evo_observe/experiments.py --output /tmp/lines tools/evo_observe/examples/v0_3_0/line-*.json
tools/evo_observe/fates.py /tmp/lines/runs/*
```

The first lines above measure the sparse meadow; the ordinary food is no longer an option for one founder. [pace.py](Tools-evo_observe#the-pace-of-one-line) reads the steps from the recorded events. A slow test (`kinetra_evo_arguments:one-founder-pace`) guards the result on seeds 1 to 10.
