# What the night does to one family in Evo

Every four minutes night falls over a young family, and hunters walk in from the edge. The light of a fire keeps them off. Is that night a real threat, or does it simply end the story? Measured over thirty seeds, it is a threat you survive if you have a fire, and often not if you have none.

## Table of contents

- [The night that was measured](#the-night-that-was-measured)
- [Night and day for one line](#night-and-day-for-one-line)
- [Without the fire's shelter](#without-the-fires-shelter)
- [A pack of fixed size](#a-pack-of-fixed-size)
- [Measure it again](#measure-it-again)

[Evo: findings](Evo-findings) · [Documentation index](Home)

## The night that was measured

The world is that of [one line in a sparse meadow](Evo-findings-line#a-sparse-meadow-for-one-line), measured on 2026-12-18 on seeds 1 to 10. A day lasts 240 seconds and a night 60, so ten minutes hold two nights. At nightfall a pack walks in within 6 units of the edge, and at dawn it leaves. The hunters of the night do not starve and have no children. A burning fire and a hut keep them off.

The pack is *drawn*: each grazer alive at nightfall adds a hunter with a chance of one in six, with at least one and at most eight. A larger family meets a larger pack.

Until the first nightfall the world is the same as without nights, and a test checks that. So the first child, camp and fire come at the times on the [page before](Evo-findings-line).

## Night and day for one line

*Does the line survive?* Yes, on all ten seeds. A fire burned at every nightfall.

| Over ten seeds | First night | Second night |
| --- | --- | --- |
| Hunters in the pack | 1 to 3 (median 1) | 2 to 8 (median 5.5) |
| Family at nightfall | 3 to 18 (median 10) | 15 to 44 (median 32.5) |
| Caught | 0 to 5 | 1 to 14 |
| Share caught, median | 3% | 9% |
| Family at dawn | 23 to 45 (median 36.5) | 7 to 37 (median 13.5) |

The share counts all grazers that lived during the night, including those born in it.

**The first night is gentle.** The family even *grows* through it, on every seed. By minute four the sparse meadow has grown back, and births outrun the catches.

**The second night is the test.** The family is larger, so the pack is too, and up to 29% are caught.

**The climb goes on.** A hut stood within ten minutes on 9 of the 10 seeds, as many as without nights. After the first night each line follows its own path: seed 1 lays out its field after 311 seconds where it took 298 without a night. The window's ladder is tested against these times.

On seeds 11 to 30 the picture is the same: a hut on 18, medians of 6% and 11% caught, and at most 35% in a night. One line died before its first night, as it does without nights, and one at 484 seconds, by day.

## Without the fire's shelter

*Is it really the fire?* The option `--night unsheltered` lets the hunters catch anywhere. The rest stays the same:

| Share caught, median (highest) | With shelter | Without |
| --- | --- | --- |
| First night | 3% (12%) | 14% (36%) |
| Second night | 9% (29%) | 50% (85%) |
| Lines that die at night | 0 of 10 | 3 of 10 |

All three die in the last ten seconds of the second night. So fire is what carries a family through, and it is found just in time: before the first night on every seed.

## A pack of fixed size

Before the pack was drawn, packs of three and of two were measured. Both let the line survive the first night.

| Over seeds 1 to 10 | Pack of three | Pack of two | Drawn pack |
| --- | --- | --- | --- |
| Caught on the first night, median | 6% | 9% | 3% |
| Caught on the second night, median | 10% | 8% | 9% |
| Hut within ten minutes | 8 | 9 | 9 |
| Lines that died out | 0 | 0 | 0 |

Two hunters are gentler to the climb but easy to overlook at the edge of a camp's light. Without shelter, a pack of three took a median of 36% on the first night, and one line of three grazers died 32 seconds into it.

The user chose the drawn pack: it gives a small family a fair chance and keeps later nights dangerous. `--night-pack N` still sets a fixed one.

## Measure it again

```sh
cmake --build --preset release --target kinetra_evo
tools/evo_observe/observe_seeds.py --seeds 1-10 --seconds 600 --output /tmp/night -- --graduates --settle --one-founder
tools/evo_observe/night.py /tmp/night
```

Add `--night unsheltered`, `--night-pack 2` or `--night off` at the end of the second line for the other worlds. [night.py](Tools-evo_observe) counts per night who was there at dusk, who was caught and who was left at dawn. How a night works is described with the [habitats](Evo-habitats).
