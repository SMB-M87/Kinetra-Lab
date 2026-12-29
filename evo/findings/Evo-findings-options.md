# Which v0.3.0 options became Evo's default

Version 0.3.0 brought five large ideas: brains with memory, bodies with momentum, energy that is never lost, genes that drift, and new ways to teach. Each was added as an option, and the question whether it should be the normal way was put off. Then all were measured at once, under the same conditions. Only the bodies made it.

## Table of contents

- [The v0.3.0 batch](#the-v030-batch)
- [Minds](#minds)
- [Bodies](#bodies)
- [Flow](#flow)
- [Genes](#genes)
- [School](#school)

[Evo: findings](Evo-findings) · [Documentation index](Home)

## The v0.3.0 batch

The choice was made on 2026-12-09. One option at a time was switched on in the world of the release, with and without hunters, on eight seeds of two simulated hours. For each option a threshold had been written down beforehand. At the end the chosen ones ran together.

```mermaid
flowchart LR
    C["world of the release,<br/>8 seeds, 2 hours"] --> B1["minds?"] & B3["bodies?"] & B4["flow?"] & B5["drifting genes?"] & A["new lessons?"]
    B1 -->|no| K1["reflex stays"]
    B3 -->|yes| K3["bodies become the default"]
    B4 -->|not yet| K4["pieces stay"]
    B5 -->|too costly| K5["drift stays off"]
    A -->|no| K6["lessons stay off"]
```

*Takeaway:* of five candidates only one changed the world of the release, and each "no" has a measured reason.

**All worlds were then measured again.** With bodies as the default, and schools held anew, the world of the release was no longer the one that the choice rested on. The figures below are of that second measurement, on 2026-12-29. They changed no default. Where they no longer support a choice of December, the text says so. The lessons and the duels were not repeated.

*g* is the size of an effect against the control, Hedges' g: below −0.5 is a clear loss. After two hours [one tribe has the world](Evo-findings-tribes) on almost every seed, so the batch counts grazers, meals and catches and not tribes.

Each run is a file in [examples/v0_3_0](Tools-evo_observe-experiments#the-v030-batch), started with `experiments.py` against `control.json`, or `control-h.json` with hunters.

**Where these figures come from.** The workflow [*Evo acts*](Work-ci-housekeeping#measuring-evos-acts) played them on seeds 1 to 8: [run 52544716963](https://github.com/SMB-M87/Kinetra-Lab/actions/runs/52544716963), commit `caf593828`. An earlier run on `4d63ad3ec` gave the same tables. An agent that reviewed this recounted the grazers, the meals per seed and the catches from the log.

## Minds

*Does memory and attention beat a plain brain?* Not in two hours. A *mind* can remember and pay attention; a *reflex* brain answers only what it senses now. Perhaps evolution needs more time to find something good in a mind; that was not measured.

- The stored graduates, converted to minds, held 102 grazers against 114 (g −0.80), and with hunters 106 against 112. With hunters they also ate less, on 7 of 8 seeds.
- Pupils taught as minds from the start, with hunters, held 105 against 96. But they ate less on 6 of 8 seeds, and the bar asked for as much on five.

So `reflex` stays the default.

*Does reward help a mind?* In what it eats, yes. Rewarding food, children and warmth at a rate of 0.03 gave more meals on all 8 seeds (g +0.67). It did not give more grazers: 105 against 106. A rate of 0.3 does harm, with 86.

**Here December's reasons no longer hold as they were written.** Reward had failed its bar then, with more meals on only 4 of 8 seeds, and now it passes. The world of the release runs without it all the same, because a reflex brain cannot use reward, and a rewarded mind still eats less than a reflex brain on 6 of 8 seeds.

**Taught minds with reward would now pass the bar for minds.** They held 115 grazers against 96 for taught reflex brains and ate more on 5 of 8 seeds. Lean on that lightly. On one seed the reflex world nearly emptied, and that seed alone makes more than half of the difference. On another the minds hardly ate and still numbered 163, which has not been looked into. More seeds would have to decide.

Files: `b1-mind.json`, `b1-mind-h.json`, `b1s-reflex.json` against `b1s-mind.json` and `b1s-mind-r.json`, `b2-reward.json`.

## Bodies

*What does momentum cost?* With `--movement body` a creature pushes a mass that drags and turns slowly. With `glide` it goes where it wants.

**Grazers hardly notice.** There are 114 against 111 (g +0.28). They eat 11% less a second on every seed, but have more children on 5 of 8.

**School still pays.** A pupil of Demo won 22 of 24 duels against the random brain it was made from; with gliding it won all 24. That was in December's first measurement.

**The hunters pay.** They catch almost half less, 528 against 960, and with hunters around there are 112 grazers against 95 (g +0.76).

So `body` became the default, by the user's choice. The schools were held again, still with gliding creatures, because only the world was measured with bodies. The world of the release was founded anew.

Files: `b3-body.json` against `control-glide.json`, and `w6-body-h.json` against `control-glide-h.json`. For the duels, print a pupil with `--school demo --seed N --seconds 1 --code`, its ancestor with `--unschooled` for `--school demo`, and set them against each other with `--duel` and `--movement body`.

## Flow

*What if no energy appears from nothing?* With `--ecology flow` food is the fruit of plants that grow in the light, and every unit is counted.

**It costs some grazers.** There are 107 against 114 (g −0.51), which just crosses the line of a clear loss. With hunters there are 105 against 112 (g −0.44), which does not. They eat 2% less than with the ordinary food, and with hunters 10% less.

**It loses the fire.** After two hours 12% of the living know fire, against 83%. With hunters nearly nobody does, and the catches fall by 68%, from 528 to 168. That is another story than the one a release tells. So `pieces` stays the default until flow is tuned so that fire, hunters and settling hold.

**It keeps several tribes alive for longer.** On three of eight seeds two or three tribes still shared the world after two hours, which never happened in the released world with the ordinary food. With hunters a tribe is alone after 84 minutes on the middle seed, against 34.

**Almost everything is lost between the levels.** Grazers take in 0.40% of the light, and hunters 0.10% of what the grazers took in. In real ecosystems it is about 10% per level. No rule aims for that number, so this is a finding, and it explains why only the rescue keeps the hunters alive.

Files: `b4-flow.json` and `b4-flow-h.json`; `w6-body-flow.json` and `w6-body-flow-h.json` play the same worlds, as bodies are the default. The efficiencies are in each run's `flows.jsonl`.

## Genes

*What happens when size and character may drift?* Every body shrinks. Mean of eight seeds after two hours, where 1 is the ordinary world, with the range in which the true mean very likely lies:

| Quantity | With drifting genes | 95% interval |
| --- | ---: | ---: |
| Grazers | 2.80 | |
| Size | 0.57 | 0.56 to 0.58 |
| Strength of mutation | 0.23 | 0.21 to 0.26 |
| Boldness | 0.99 | 0.80 to 1.19 |
| Sociability | 1.13 | 0.72 to 1.54 |
| Curiosity | 1.29 | 0.43 to 2.14 |

**Small is cheap.** A small body burns less, and nothing in this world rewards a big one. Size falls almost to its limit of 0.5, and the population nearly triples, from 114 to 320.

**Evolution turns its own mutation down**, to about a quarter. Lines that copy themselves faithfully win.

**Character goes nowhere in particular.** Boldness, sociability and curiosity differ so much from seed to seed that no direction is shown, with hunters or without. The first measurement seemed to show more curiosity and less sociability; the second does not.

A world three times as full took 2.5 times as long to compute, and 2.9 times with hunters, where twice was allowed. One with only tiny bodies shows less, too. So the drift stays off until size also pays for something.

Files: `b5-drift.json`, `b5-drift-h.json`.

## School

*Do more lessons make better pupils?* Two ideas were tried, and both made pupils worse on unseen seeds: a matrix of variations on each scene (`--school-cells 3`; 3.0% more error for Demo, 5.4% for i4sim) and lessons from a flock of birds (`--school-boids`; 2.4%). Both also lost their duels. They stay off.

*Was the new curriculum right?* Pupils are now taught by subject, so that each scene counts once. Against pupils of the old curriculum they won 21 duels to 18, with 9 level, and foraged 63% better. Only Dotio's pupils got worse, with 1 win in 16. The curriculum stays.

**A holding of schools measures the step and not the result.** The old curriculum's graduates won *more* duels against their own pupils, 189 of 192 against 176. That was only because their pupils were weaker; both kinds of graduates ate the same. Keep that in mind when you read the table of [stored schools](Evo-findings-schools#habitat-schools).

The exam is `kinetra_evo --school-exam 8 --seed N` with the option to test.
