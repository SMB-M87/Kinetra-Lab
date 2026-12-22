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

The batch ran on 2026-12-09. It switched on one option at a time in the world of the release, with and without hunters, on eight seeds of two simulated hours. For each option a threshold had been written down beforehand. At the end the chosen ones ran together.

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

*g* is the size of an effect against the control, Hedges' g: below −0.5 is a clear loss. After two hours one tribe has the world on almost every seed, so the batch counts grazers, meals and catches and not tribes.

Each run is a file in [examples/v0_3_0](Tools-evo_observe-experiments#the-v030-batch), started with `experiments.py` against `control.json`, or `control-h.json` with hunters.

## Minds

*Does memory and attention beat a plain brain?* Not in two hours. A *mind* can remember and pay attention; a *reflex* brain answers only what it senses now. Evolution has more to find in a mind, but searching costs more than it brings.

- The stored graduates, converted to minds, held 100 grazers against 109 (g −0.71).
- Pupils taught as minds from the start held 69 against 89, with hunters (g −0.59).

So `reflex` stays the default.

*Does reward help a mind?* It does. Rewarding food, children and warmth raised the number of grazers at every rate, most at 0.03: 97 against 59 without it (g +1.03). But meals rose on only 4 of 8 seeds, one short of the threshold, and a reflex brain cannot use reward. So the world of the release runs without it.

Files: `b1-mind.json`, `b1-mind-h.json`, `b1s-reflex.json` against `b1s-mind.json` and `b1s-mind-r.json`, `b2-reward.json`.

## Bodies

*What does momentum cost?* With `--movement body` a creature pushes a mass that drags and turns slowly. With `glide` it goes where it wants.

**Grazers hardly notice.** There are 106 against 109 (g −0.24). They eat 8% less a second on every seed, but have more children on 6 of 8.

**School still pays.** A pupil of Demo won 22 of 24 duels against the random brain it was made from; with gliding it won all 24.

**The hunters pay.** They catch a third less, 517 against 819, and with hunters around there are 116 grazers (g +1.18).

So `body` became the default, by the user's choice. The schools were held again, still with gliding creatures, because only the world was measured with bodies. The world of the release was founded anew.

Files: `b3-body.json`, and `w6-body-h.json` against `control-h.json`. For the duels, print a pupil with `--school demo --seed N --seconds 1 --code`, its ancestor with `--unschooled` for `--school demo`, and set them against each other with `--duel` and `--movement body`.

## Flow

*What if no energy appears from nothing?* With `--ecology flow` food is the fruit of plants that grow in the light, and every unit is counted.

**It passes on numbers.** There are 103 grazers against 109, and the plants bear within 20% of the ordinary food.

**It loses the fire.** After two hours 8% of the living know fire, against 75%. With hunters the catches fall by 74%, from 819 to 211. That is another story than the one a release tells. So `pieces` stays the default until flow is tuned so that fire, hunters and settling hold.

**Almost everything is lost between the levels.** Grazers take in 0.41% of the light, and hunters 0.13% of what the grazers took in. In real ecosystems it is about 10% per level. No rule aims for that number, so this is a finding, and it explains why only the rescue keeps the hunters alive.

Files: `b4-flow.json`, `b4-flow-h.json`, `w6-body-flow.json`, `w6-body-flow-h.json`. The efficiencies are in each run's `flows.jsonl`.

## Genes

*What happens when size and character may drift?* Every body shrinks. Mean of eight seeds after two hours, where 1 is the ordinary world:

| Quantity | With drifting genes |
| --- | ---: |
| Grazers | 2.94 |
| Size | 0.56 |
| Strength of mutation | 0.22 |
| Sociability | 0.74 |
| Curiosity | 1.48 |

**Small is cheap.** A small body burns less, and nothing in this world rewards a big one. Size falls almost to its limit of 0.5 on every seed, and the population triples, from 109 to 320.

**Evolution turns its own mutation down**, to about a fifth. Lines that copy themselves faithfully win.

**Curiosity rises.** Sociability falls without hunters but hardly with them. Whether boldness helps against hunters is not shown.

A world three times as full took 3.2 times as long to compute, where twice was allowed, and one with only tiny bodies shows less. So the drift stays off until size also pays for something.

Files: `b5-drift.json`, `b5-drift-h.json`.

## School

*Do more lessons make better pupils?* Two ideas were tried, and both made pupils worse on unseen seeds: a matrix of variations on each scene (`--school-cells 3`; 3.0% more error for Demo, 5.4% for i4sim) and lessons from a flock of birds (`--school-boids`; 2.4%). Both also lost their duels. They stay off.

*Was the new curriculum right?* Pupils are now taught by subject, so that each scene counts once. Against pupils of the old curriculum they won 21 duels to 18, with 9 level, and foraged 63% better. Only Dotio's pupils got worse, with 1 win in 16. The curriculum stays.

**A holding of schools measures the step and not the result.** The old curriculum's graduates won *more* duels against their own pupils, 189 of 192 against 176. That was only because their pupils were weaker; both kinds of graduates ate the same. Keep that in mind when you read the table of [stored schools](Evo-findings-schools#habitat-schools).

The exam is `kinetra_evo --school-exam 8 --seed N` with the option to test.
