# What roads and stores do for Evo's camps

When ways wear into roads and camps keep stores, do the tribes live better? Not in a way that can be shown. Roads link more camps, and nothing suggests harm. But a bar that was set beforehand was missed, so both stay off unless you ask for them.

## Table of contents

- [How it was measured](#how-it-was-measured)
- [The verdict](#the-verdict)
- [In other worlds](#in-other-worlds)
- [What it costs to run and to draw](#what-it-costs-to-run-and-to-draw)
- [Measure it again](#measure-it-again)

[Evo: findings](Evo-findings) · [Documentation index](Home)

## How it was measured

One founder in the [large world](Evo-habitats-regions), followed for 30 simulated minutes, in December 2026. The [rules](Evo-roads-and-stores) were tuned on seeds 1 to 60 and then judged once, on seeds 61 to 108, which had played no part.

The control is the same world with `--roads watch`: loads wear the ground there too, but nobody minds it. That matters, because trodden ground alone also joins camps. A camp is *linked* when a road reaches from it to another camp.

Every number below is a mean over the second half of a run. Shares are the median over the seeds, the living and the fires their mean.

## The verdict

| Seeds 61 to 108 | Camps linked | Loads on road | Living | Fires | Families died out |
| --- | ---: | ---: | ---: | ---: | ---: |
| Control | 60% | 51% | 27.5 | 3.5 | 4 |
| Roads | 65% | 57% | 30.1 | 4.0 | 3 |
| Stores | 59% | 49% | 26.8 | 3.1 | 4 |
| Both | 65% | 55% | 29.5 | 3.9 | 2 |

| The bar for both together | Asked | Measured | |
| --- | --- | --- | --- |
| Camps linked | At least 40% | 65% | Met |
| The living not lower than in the control | On 31 of 48 seeds | 29 | **Missed** |
| Fires not fewer than in the control | On 31 of 48 seeds | 27 | **Missed** |
| Families that died out | No more than 4 | 2 | Met |

**No harm that shows, and no proven gain.** Two more creatures live on average, but with a standard error of 2.2 that is chance as easily as not. The first point says little either: the control meets it too.

**In the large world stores hardly work.** Material is scarce there, and only 9 of the 48 seeds saw a cart haul anything.

## In other worlds

- **After an hour in the large world** the networks have faded with the camps: 27% linked, against 17% in the control (seeds 1 to 60).
- **The meadow** is where both show best. All camps are linked, with and without following. On 12 seeds there were about six stores and 18 hauls a run, while living and fires stayed about the same.
- **The open world gets neither.** In three runs of three hours at most 0.06% of the camps were linked, and no store was ever built.

**One run says nothing.** The living differ by about 13 from seed to seed. Even over 60 seeds, a change of 0.00001 in one setting moved the mean by up to 4. The ranking of settings on seeds 1 to 60 is therefore weak, and so was an earlier one on 12 seeds, which [did not hold](Evo-decisions-settling-roads#roads) on others.

## What it costs to run and to draw

The simulation hardly notices: counting wear and keeping stores takes 2.8% more instructions in the open world.

Drawing does notice. With software rendering at 1600 by 1000, a frame of the large world takes 0.5 ms more as a whole (18%), and about 2.1 ms more close by (37%), with roads all over the window. Dotted traces are the dearest part. In the meadow the difference is lost in the noise. It has not been measured on a real graphics card.

## Measure it again

```sh
tools/evo_observe/experiments.py --jobs 4 --output /tmp/roads tools/evo_observe/examples/roads/*.json
```

The [experiment files](Tools-evo_observe-experiments#roads-and-stores) run the large world and the meadow on seeds 1 to 60, not on those of the verdict. Read the shares in [`roads.jsonl`](Evo-reference-observed-layers#the-roads), and always against the control on the same seeds.

To look at it instead, take a seed with a clear network and watch around minute 30: 102, 80 or 56 in the large world, 11, 6 or 1 in the meadow.
