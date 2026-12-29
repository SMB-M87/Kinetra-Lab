# Which tribe lasts in Evo's world of the release

The world of the release begins with four tribes, one from each habitat's school. Leave it alone for two hours, and what becomes of them? One tribe takes the whole world, nearly always within the first hour, and it is usually the same one. This page tells who lasts, what sets that tribe apart early on, and what the recordings cannot say.

## Table of contents

- [Who lasts](#who-lasts)
- [What sets the lasting tribe apart](#what-sets-the-lasting-tribe-apart)
- [Is it the fire?](#is-it-the-fire)
- [What the recordings do not show](#what-the-recordings-do-not-show)
- [Where the figures come from](#where-the-figures-come-from)
- [Measure it again](#measure-it-again)

[Evo: findings](Evo-findings) · [The world of the release](Evo-schools-and-duels-world) · [Documentation index](Home)

## Who lasts

*Can the four tribes live together?* Not for long. Eight seeds ran for two simulated hours, once in peace and once with hunters. After those two hours a single tribe was left on all sixteen runs:

| Seed | In peace | Alone from minute | With hunters | Alone from minute |
| ---: | --- | ---: | --- | ---: |
| 1 | rift | 33 | rift | 30 |
| 2 | rift | 14 | rift | 22 |
| 3 | rift | 18 | rift | 21 |
| 4 | rift | 16 | meadow | 20 |
| 5 | rift | 19 | rift | 41 |
| 6 | meadow | 50 | rift | 55 |
| 7 | rift | 22 | open world | 111 |
| 8 | rift | 26 | rift | 37 |

**The tribe of the rift lasts on 7 of 8 seeds in peace, and on 6 of 8 with hunters.** If all four were equally good, each would last on two. That any one of them reaches seven or more would then happen about once in 650 tries.

**With hunters the contest usually stays open for longer.** The middle seed is decided after 21 minutes in peace and after 34 with hunters, and on 7 of 8 seeds it took longer with them. On seed 7 another tribe became the largest eleven times, and the last of the meadow died only after 111 minutes.

**In two other worlds the rift's lead was not seen.** With creatures that glide instead of pushing a body, the rift and the meadow last on four seeds each. With [minds](Evo-findings-options#minds) it is the meadow on four, the rift on three and the open world on one. Eight seeds cannot tell whether the lead is really gone there: chance alone gives a difference like 7 against 4 about once in four tries.

## What sets the lasting tribe apart

*Why the rift?* In peace it is ahead from the second minute on. All four tribes begin with twelve creatures. After one minute some two hundred live, and after two minutes 122: more die than are born. From then on the rift's tribe is the largest on 7 of the 8 seeds, after two minutes, after five and after ten:

| Mean of eight seeds, in peace | Rift | Meadow | Maze | Open world |
| --- | ---: | ---: | ---: | ---: |
| Living after 2 minutes | 45 | 29 | 26 | 22 |
| Living after 5 minutes | 79 | 28 | 20 | 16 |
| Living after 10 minutes | 94 | 20 | 7 | 7 |
| Children per 100 pieces eaten, first 2 minutes, all seeds together | 16.3 | 14.9 | 15.1 | 14.5 |
| Children per 100 pieces eaten, first 10 minutes, all seeds together | 14.8 | 14.3 | 14.0 | 13.4 |

**In peace it has more children from the same food.** In the first two minutes it had the most children per piece on 5 of the 8 seeds, and over ten minutes on 7, where chance would give two. The difference is small. It may have grown into the lead, because each child can have children of its own. That is a likely explanation and not a measured one.

**With hunters there is no such start.** After two minutes the meadow's tribe has 48 creatures on average and the rift's 41; after ten it is 44 against 50. The rift's tribe then has 15.2 children per 100 pieces, and the others 14.5 to 15.3. Why it still lasts on six of eight seeds, these figures do not tell.

**The largest tribe after ten minutes usually lasts.** In peace that was so on all eight seeds, and with hunters on five.

## Is it the fire?

*Does a tribe win because it knows fire?* These runs cannot tell. This is on how many seeds the tribe that lasted was ahead in fire after ten minutes. Chance would give two:

| Of 8 seeds | In peace | With hunters |
| --- | ---: | ---: |
| It had the most fire-keepers | 5 | 5 |
| It had the largest share of fire-keepers | 3 | 5 |

A large tribe easily has the most of everything, fire-keepers too. So the first row says little about fire itself.

**A tribe can last without fire.** On seed 3, in peace, the rift's tribe hardly ever knew fire. Counted every ten minutes, it had 113 creatures in the second hour, and the lasting tribes of the other seeds had 98 to 124. With hunters, nobody in the tribe of the open world on seed 7 knew fire from minute 20 on, by the same count. It held 85, the fewest of the eight, and yet it lasted.

So a chart in which a tribe shrinks each time its last fire-keeper dies would not fit these two. In a [meadow with hunters](Evo-findings-crafts) fire does pay.

## What the recordings do not show

- **Where the extra children come from.** The recordings hold what a creature eats and not what it spends. Perhaps the rift's brains walk less, or steer more thriftily with a body. That is a guess.
- **Whether the rift's school teaches it,** or whether these eight stored graduates happen to be good. Another holding of the schools would tell.
- **Whether being the largest causes the victory,** or only shows early who was better anyway. A run that starts the tribes with unequal numbers would separate the two.
- **What more seeds would say about the hunters.** Between 7 and 6 of 8 lies no difference that eight seeds can show.

## Where the figures come from

The workflow [*Evo acts*](Work-ci-housekeeping#measuring-evos-acts) played both worlds on 2026-12-29, on seeds 1 to 8 for 7200 seconds, and counted who lasted: [run 52544716963](https://github.com/SMB-M87/Kinetra-Lab/actions/runs/52544716963) on commit `caf593828`. An earlier run on commit `4d63ad3ec` gave the same tables, line for line. The figures of the first minutes, the children per 100 pieces and the changes of the largest tribe were not printed then. They come from the same two worlds played again: [run 52554751524](https://github.com/SMB-M87/Kinetra-Lab/actions/runs/52554751524) on commit `70eb5b8dc`, whose other figures equal those of the first. An agent that reviewed this recounted from the log who lasted, from which minute, and the living after ten minutes.

## Measure it again

```sh
cmake --build --preset release --target kinetra_evo
tools/evo_observe/experiments.py --output /tmp/tribes tools/evo_observe/examples/v0_3_0/control.json \
    tools/evo_observe/examples/v0_3_0/control-h.json
tools/evo_observe/fates.py /tmp/tribes/runs/*
```

[fates.py](Tools-evo_observe-studies#which-tribe-lasts-and-how-far-does-a-family-come) prints the tables. The living and the food of every minute are in each seed's `tribes.jsonl`.
