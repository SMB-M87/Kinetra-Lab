# Which tribe lasts in Evo's world of the release

The world of the release begins with four tribes, one from each habitat's school. Leave it alone for two hours, and what becomes of them? One tribe takes the whole world, nearly always within the first hour, and it is seldom a matter of luck which one. This page tells who lasts, what sets that tribe apart early on, and what the recordings cannot say.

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

**Hunters keep the contest open for longer.** The middle seed is decided after 21 minutes in peace and after 34 with hunters. On seed 7 the tribe of the meadow and that of the open world took the lead from each other nine times, and the last of the meadow died only after 111 minutes.

**The advantage belongs to this world and is not a law.** With creatures that glide instead of pushing a body, the rift and the meadow last on four seeds each. With [minds](Evo-findings-options#minds) it is the meadow on four, the rift on three and the open world on one.

## What sets the lasting tribe apart

*Why the rift?* It is ahead before anything else happens. All four tribes begin with twelve creatures and a meadow full of food. They multiply to some two hundred and eat the land empty. In the second minute hunger and age take almost twice as many as are born. After that crash the rift's tribe is the largest on 7 of the 8 seeds:

| Mean of eight seeds, in peace | Rift | Meadow | Maze | Open world |
| --- | ---: | ---: | ---: | ---: |
| Living after 2 minutes | 45 | 29 | 26 | 22 |
| Living after 5 minutes | 79 | 28 | 20 | 16 |
| Living after 10 minutes | 94 | 20 | 7 | 7 |
| Children per 100 pieces eaten, first 2 minutes, all seeds together | 16.3 | 14.9 | 15.1 | 14.5 |

**It makes more children from the same food.** Per creature the rift's tribe eats no more than the others, even a little less. But it turns a piece of food into about a tenth more children: more than any other tribe on 5 of the 8 seeds, where chance would give two. In a world where food is the limit, a small lead like that grows with every generation, and by minute ten a creature has some fifteen generations behind it.

**From then on size decides.** After ten minutes the tribe that would last was the largest on all eight seeds and stood on the most land. With hunters it was the largest on five. There it also lost far fewer to them: 13 catches per hundred creature-minutes, where the others lost 42.

## Is it the fire?

*Does a tribe win because it knows fire?* These runs do not say so. In peace, the tribe that lasted was the one with the most fire-keepers on only 3 of 8 seeds after ten minutes.

**A tribe can live without fire.** On seed 3 the rift's tribe hardly ever knew fire. Counted every ten minutes, it had 113 creatures in the second hour, and the lasting tribes of the other seeds had 98 to 124. With hunters, nobody in the tribe of the open world on seed 7 knew fire after minute 19. It held 85, the fewest of the eight, and yet it lasted.

So a chart in which a tribe shrinks each time its last fire-keeper dies would not be true of this world. In a [meadow with hunters](Evo-findings-crafts) fire does pay.

## What the recordings do not show

- **Where the extra children come from.** The recordings hold what a creature eats and not what it spends. Perhaps the rift's brains walk less, or steer more thriftily with a body. That is a guess.
- **Whether the rift's school teaches it,** or whether these eight stored graduates happen to be good. Another holding of the schools would tell.
- **Whether being the largest causes the victory,** or only shows early who was better anyway. A run that starts the tribes with unequal numbers would separate the two.
- **What more seeds would say about the hunters.** Between 7 and 6 of 8 lies no difference that eight seeds can show.

## Where the figures come from

The workflow [*Evo acts*](Work-ci-housekeeping#measuring-evos-acts) played both worlds on 2026-12-29, on seeds 1 to 8 for 7200 seconds, and counted who lasted: [run 52544716963](https://github.com/SMB-M87/Kinetra-Lab/actions/runs/52544716963) on commit `caf593828`. An earlier run on commit `4d63ad3ec` gave the same tables, line for line. The table of the first minutes comes from the same eight seeds, played again for ten minutes from commit `6a5c6ca4f`, which has the same creatures and rules. One session made and counted all of it; nobody else has recounted it.

## Measure it again

```sh
cmake --build --preset release --target kinetra_evo
tools/evo_observe/experiments.py --output /tmp/tribes tools/evo_observe/examples/v0_3_0/control.json \
    tools/evo_observe/examples/v0_3_0/control-h.json
tools/evo_observe/fates.py /tmp/tribes/runs/*
```

[fates.py](Tools-evo_observe-studies#which-tribe-lasts-and-how-far-does-a-family-come) prints the tables. The living and the food of every minute are in each seed's `tribes.jsonl`.
