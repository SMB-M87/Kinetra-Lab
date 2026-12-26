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

*How far does a family come by itself in the [large world](Evo-habitats-regions)?* Fifty seeds from each start, sixty simulated minutes, with nights and without a player's hand, measured on 2026-12-22 in worlds without [carcasses](Evo-carcasses-and-growth), which the launcher's four starts have. The table counts the lines that reach a step, with the median time in minutes:

| Step | ONE LINE | RIVER | RIFT | MAZE |
| --- | ---: | ---: | ---: | ---: |
| Fire | 49 (2.5) | 46 (1.9) | 50 (2.6) | 50 (4.4) |
| Across the river | 48 (5.1) | 47 (3.3) | 2 (48.4) | 0 |
| Hut | 44 (7.9) | 41 (6.3) | 0 | 0 |
| Field | 39 (10.1) | 35 (8.4) | 0 | 0 |
| Cart | 20 (18.0) | 20 (16.5) | 0 | 0 |
| Engine | 7 (22.7) | 8 (14.9) | 0 | 0 |
| Mine | 0 | 0 | 0 | 0 |
| Died out | 5 | 9 | 1 | 0 |

**Stone decides.** From the rift and the maze families live on, but hardly ever cross the river, so nothing is built after the fire. Nearly all progress falls in the first half hour.

**It is slower than the small meadow.** Within ten minutes 61% of the lines from the meadow have a hut (seeds 1 to 150), against 9 of 10 in the sparse meadow above, where stone lies all around.

*How often does a run [end](Evo-playing-end) by itself within the hour?* On seeds 1 to 20: from ONE LINE 17 won and 2 died out, from RIVER 15 and 2, and from MAZE and RIFT all 20 reached the river and won.

## Measure it again

```sh
cmake --build --preset release --target kinetra_evo
tools/evo_observe/observe_seeds.py --seeds 1-10 --seconds 600 --output /tmp/pace -- --graduates --settle --one-founder --night off
tools/evo_observe/pace.py /tmp/pace
```

For the large world, replace `--night off` with `--habitat regions --start river --carcasses off`, or another start. The lines above measure the sparse meadow; the ordinary food is no longer an option for one founder. [pace.py](Tools-evo_observe#the-pace-of-one-line) reads the steps from the recorded events. A slow test (`kinetra_evo_arguments:one-founder-pace`) guards the result on seeds 1 to 10.
