# What Evo's experiments have shown

Evo is a world in which nobody tells the creatures what to do. That makes it a place for questions: does school help, does calling help, is it worth building a fire? These pages give the answers that were measured. Each page asks a question, tells how it was tested, and gives the commands to test it again.

## Table of contents

- [In short](#in-short)
- [How to read a measurement](#how-to-read-a-measurement)
- [Schools and evolution](#schools-and-evolution)
- [Hunters and calls](#hunters-and-calls)
- [Crafts and work](#crafts-and-work)
- [One line, its nights and the river](#one-line-its-nights-and-the-river)
- [Worn ground and seasons](#worn-ground-and-seasons)
- [Carcasses and growing children](#carcasses-and-growing-children)
- [Roads and stores](#roads-and-stores)
- [Bonds and two parents](#bonds-and-two-parents)
- [Options of version 0.3.0](#options-of-version-030)
- [Speed](#speed)

[Evo](Evo) · [Project overview](Project-overview) · [Documentation index](Home)

Subpages: [Is school worth it?](Evo-findings-schools) · [Hunters, calls and food in patches](Evo-findings-calls) · [What fire, fields and engines are worth](Evo-findings-crafts) · [How fast one line grows](Evo-findings-line) · [What the night does to one line](Evo-findings-night) · [Do creatures learn the ford?](Evo-findings-river) · [What carcasses and growing children do](Evo-findings-carcasses) · [What roads and stores do](Evo-findings-roads) · [Does choosing a mate make them work?](Evo-findings-bonds) · [Which v0.3.0 options became the default](Evo-findings-options)

## In short

- **School pays.** A pupil of agents that never saw food eats about 390 pieces where random brains eat 10 to 240.
- **Evolution beats its start.** After 15 minutes the best parent won all nine duels against the creature its run began with.
- **Calling is a habit and not a profit.** Creatures lean on what they hear, but a line that never heard does as well.
- **Fire is what pays against hunters.** With it, a meadow holds almost half more grazers.
- **Work pays the tribe and not the worker.** Whoever works less has more children.
- **One creature founds a village in minutes**, and needs a sparse meadow to stay a family you can follow.
- **A family that knows its ford walks straighter to it**, but one generation does no better than the last.
- **Worn ground kills families and does not move them.**
- **Carcasses keep a few more creatures alive; children that start small cost families**, unless there are carcasses too.
- **Roads link more camps, and nobody can be shown to live better for it.**
- **Choosing a mate does not keep creatures at work.** They grow lazier with two parents too.

## How to read a measurement

Chance is large in a world this small. One run shows what *can* happen, so every question is asked on several *seeds*: the same rules with other random numbers. "On 7 of 8 seeds" means that the difference showed up in seven of those eight worlds.

A few words return on every page:

- A **census** counts the living over a period. It is easy to make but tells little about who is better, because food limits a meadow whatever its creatures do.
- A **duel** sets copies of two creatures in one world, without rescue, and sees whose line lives. It answers "is this one better?".
- **Rescue** means that new founders walk in when a population almost dies out. Where a world needed it, the page says so.
- A **control** is the same world with one thing left out.
- ***g*** is the size of an effect compared with how much the seeds differ. Around 0 is nothing; beyond 0.5 either way is worth a look.

**Mind the date.** On 2026-12-09 creatures got bodies with momentum. Before that they glided. The measurements of schools, hunters, calls, crafts and diligence from the days before still show the right relations, but today's numbers differ: hunters catch almost half less, and the first engine comes some four minutes later. The options, the mines, one line, the night, the river, two parents and the speed table were measured with bodies or compare both.

## Schools and evolution

Creatures learn by imitating agents of the other labs, and after that by evolving in a habitat. Both work. Graduates of a habitat win nearly all duels against the pupils they began as, except in the open world, where they win 38 of 48. Whether a graduate can found a family alone is another matter, and its exam does not show it. Copying a neighbor helps only beginners. [Is school worth it?](Evo-findings-schools)

In the world of the release four schools' tribes start together, and after two hours one is left. On six or seven of eight seeds it is the rift's. In peace it is ahead after two minutes. [Which tribe lasts](Evo-findings-tribes)

## Hunters and calls

A catch worth 0.6 units of energy keeps hunters and grazers alive side by side; at 2 the meadow empties. Creatures go on calling although it costs energy, and yet a deaf world holds as many of them. [Hunters, calls and food in patches](Evo-findings-calls)

## Crafts and work

Fire protects, fields feed a tenth more, huts and carts hardly show, and engines about break even. Diligence falls wherever it can evolve, because the fire warms the lazy too. [What fire, fields and engines are worth](Evo-findings-crafts)

## One line, its nights and the river

Evo opens on one founder. With ordinary food its family had some 170 members by minute four; the sparse meadow brings that to about ten, with a fire before the first night. In the large world three in four families reach a field from the meadow and the river, and hardly any from the maze and the rift. [How fast one line grows](Evo-findings-line)

The first night takes few, the second is the test, and without the shelter of a fire three lines in ten die in it. [What the night does to one line](Evo-findings-night)

On the river map, knowing the way first made trips more direct but starved whole lines. A rule that lets hungry creatures eat first saved the lines, but asked for so much energy that nobody set out any more. With a lower bar the trips are straighter again and the lines live. [Do creatures learn the ford?](Evo-findings-river)

## Worn ground and seasons

*Does a family move on when its ground wears out?* That is not shown. Measured on 2026-12-23 in the large world, two years a run, `--ground on` against `--ground watch`:

- **Worn ground costs families their lives.** On 48 seeds from each start one family in three died out, against one in eight in the control.
- **They roam a little wider around the same home.** A tribe that left would use ever fewer of its old cells as time goes by, and that did not happen. New camps do not stand on richer ground either.
- **What spares families hides the ground.** Settings under which about as many lived left the soil almost ordinary, so there was nothing to notice.
- **The maze is hard by itself.** Its own poor ground killed families without any wear.
- **Seasons alone do no harm.** In the open world more creatures live with them, probably because less food is lost to the limit on how much may lie there.

So [both stay off](Evo-decisions-world-ground#why-both-are-off). Eight seeds from each start are too few for such a question: two sets of the *same* world differ more than the bar allowed in over half of the draws. Where all tables are, and what they were measured with, is in the [record of the measurement](History-evo-ground); [the experiment files](Tools-evo_observe-experiments#the-ground-and-the-seasons) repeat a part of it.

## Carcasses and growing children

With carcasses about three more creatures live in a family's world. Growth alone lets more families die out, on ordinary and on worn ground. Together they do no harm that 256 families can show, and on worn ground they save some. [What carcasses and growing children do](Evo-findings-carcasses)

## Roads and stores

With roads more camps are linked, and with stores nothing changes that 48 seeds can show. No harm was found either. A bar set beforehand was missed, and drawing roads makes a frame slower, so both stay off. [What roads and stores do](Evo-findings-roads)

## Bonds and two parents

Diligence fell in all 56 runs of two hours, with one parent and with two, and with every way of looking after each other. With two parents it fell further, but that world differs in more than the choice of a mate. [Does choosing a mate make them work?](Evo-findings-bonds)

## Options of version 0.3.0

Minds, bodies, a closed ecology, drifting genes and extra lessons were measured on eight seeds against thresholds set beforehand. Only bodies became the default. [Which options became the default](Evo-findings-options)

## Speed

*How many creatures can a world hold?* A thousand run at about 36 times real time, on one thread. Measured on 2026-12-09 with bodies, seed 1, in a Release build on a cloud machine:

| World | Creatures | Time per tick | Times real time |
| --- | ---: | ---: | ---: |
| Meadow | 100 | 0.032 ms | 518 |
| Meadow | 300 | 0.116 ms | 143 |
| Meadow | 1,000 | 0.461 ms | 36.2 |
| Meadow | 3,000 | 1.654 ms | 10.1 |
| Open, settling | 1,000 | 0.463 ms | 36.0 |
| Open, settling | 3,000 | 1.858 ms | 9.0 |

`kinetra_evo --speed-table` prints it. Ten simulated minutes of the release's world take about one second.

No single part is slow any more: at a decision, sensing takes about a third and pushing bodies apart about a fifth, spread over steps of at most a tenth each. What could still be saved would [change the results](Evo-decisions-world#space-crowds-and-speed). The [speed history](History-evo-speed) has the older tables.
