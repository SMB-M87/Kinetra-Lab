# What carcasses and growing children do to Evo's families

When the dead lie for a minute and can be eaten, does that help the living? And what does it cost a family when its children start small? Measured on 256 families for each setting, carcasses help a little, and growth alone kills families. Together they do no harm that shows.

## Table of contents

- [How it was measured](#how-it-was-measured)
- [Without a ground that wears](#without-a-ground-that-wears)
- [On ground that wears](#on-ground-that-wears)
- [Where a body goes](#where-a-body-goes)
- [Measure it again](#measure-it-again)

[Evo: findings](Evo-findings) · [Documentation index](Home)

## How it was measured

One founder in the [large world](Evo-habitats-regions), from each of its four starts, on seeds 1 to 64. That gives 256 families for a setting, each followed for 40 simulated minutes, on 2026-12-23. The [rules](Evo-carcasses-and-growth) were switched on alone and together, and compared with the same worlds without them.

The tables give the difference from that control. The brackets hold the 95% interval: when it lies on one side of zero, chance is an unlikely reason. "Points" are percentage points of all families, and the goal is the one that the [end of a run](Evo-playing-end) tells about.

## Without a ground that wears

In the control 12% of the families died out, and 20.8 creatures lived on average.

| Setting | Families died out | Reached the goal | Creatures living |
| --- | --- | --- | --- |
| Carcasses | −3 points [−8, +2] | +3 [−2, +9] | **+2.9** [+1.9, +4.1] |
| Growth | **+7** [+1, +13] | −4 [−10, +2] | **−2.1** [−3.2, −0.9] |
| Both | −2 [−7, +4] | +1 [−5, +7] | +1.0 [−0.2, +2.2] |

**Carcasses keep about three more creatures alive.** That fewer families die is not shown here. **Growth alone costs families.** With both, carcasses make up for what growth takes, but carcasses alone do better: with both, 1.9 fewer creatures live.

## On ground that wears

With `--ground on` life is harder: 33% of the control died out, and 13.9 creatures lived on average.

| Setting | Families died out | Reached the goal | Creatures living |
| --- | --- | --- | --- |
| Carcasses | −5 points [−13, +2] | +6 [0, +13] | **+1.8** [+0.8, +2.9] |
| Growth | **+12** [+4, +19] | **−8** [−15, −1] | **−2.2** [−3.2, −1.2] |
| Both | **−10** [−18, −3] | **+8** [+1, +15] | **+1.7** [+0.7, +2.7] |

Here both together save families, and growth alone costs more of them than anywhere else. Carcasses do not make [worn ground](Evo-findings#worn-ground-and-seasons) harmless: with carcasses alone 28% of the families still die out, against 12% in a world without a ground.

**Richer bodies help a little more.** When a body gives the ground four times as much, about 1.5 more creatures live than with the ordinary amount. That fewer families die than with the ordinary amount is not shown.

## Where a body goes

Between 77% and 85% of what the dead leave returns to the ground. Grazers eat 14% to 22%. Hunters eat nothing, because the only hunters in these worlds are those of the night, which do not feed on bodies.

In the open world about 100 bodies lie beside some 125 living creatures. The soil there hardly notices them.

## Measure it again

```sh
tools/evo_observe/experiments.py --jobs 4 --output /tmp/carcasses tools/evo_observe/examples/carcasses/*.json
```

The [experiment files](Tools-evo_observe-experiments#carcasses-and-growth) repeat the settings above on eight seeds, and in the open world too. Eight seeds from four starts are too few for a verdict: even two rounds of 64 seeds differed by about 5 points in the families that died out. The four-times-richer bodies are not among the files, because no option sets that number.
