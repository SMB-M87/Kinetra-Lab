# What Evo's creatures do with hunters and calls

Creatures in Evo can call, and nobody told them what a call means. Would they find a use for it: a warning, or a dinner bell? This page follows that question. It first looks at the hunters that could make a warning useful, and then at food in patches that could make news worth hearing. The answer was a surprise: calling is a habit and not a profit.

## Table of contents

- [Hunters](#hunters)
- [Calls](#calls)
- [Food in patches](#food-in-patches)
- [Deaf and mute lines](#deaf-and-mute-lines)

[Evo: findings](Evo-findings) · [Documentation index](Home)

All of this was measured on 2026-12-05, before creatures had bodies. With bodies, hunters [catch almost half less](Evo-findings-options#bodies).

## Hunters

*How much should a catch be worth?* At 2 units of energy, hunters outnumbered the grazers within a minute and then the meadow was empty. At 0.6, both lived side by side for 20 minutes on seeds 1 to 3, without any rescue: 5 to 21 hunters and 11 to 115 grazers. So a catch is worth 0.6.

*Which school makes the best hunter?* The table counts the grazers caught on seeds 1 to 3 together, in 600 seconds, with the mean number of living hunters in brackets:

| Hunters' school | Meadow | Maze |
| --- | ---: | ---: |
| Demo | 5,441 (15.0) | 4,486 (13.4) |
| Dotio | 4,241 (13.5) | 3,260 (10.3) |
| i4sim | 4,555 (14.0) | 3,408 (11.8) |
| None (random brain) | 2,856 (10.5) | 1,515 (6.4) |

Every school beats a random brain, by about 1.5 to 1.9 times in the meadow and 2.2 to 3 times in the maze. You might expect Dotio's enemies to win, because they chase a player. They come out last of the three: they spend most of their lessons wandering, while Demo's agents head straight for a point.

## Calls

*Do creatures keep calling, and does it help?* Seeds 1 to 4 ran for 30 simulated minutes, counted every five minutes after the tenth. Calling did not die out, although it costs energy: 31 to 100% of the creatures called without hunters, and 15 to 91% with them.

No benefit showed. A meadow of creatures that can hear held as many grazers as a deaf one:

| Mean grazers, seeds 1 to 4 | Hearing | Deaf |
| --- | --- | --- |
| Without hunters | 114, 117, 125, 105 | 114, 121, 123, 101 |
| With hunters | 48 to 59 | 51 to 57 |

Letting a call carry farther than the smell of food changed neither.

But this count cannot show much. Food limits how many a meadow holds, whatever its creatures do. To see an advantage you have to set creature against creature, and give a call something to tell.

## Food in patches

*What happens when food is in one place at a time?* With `--patches`, food grows in a few round places that move. News of a patch could then be worth calling about. Seeds 1 to 8 ran for 30 minutes, counted from the tenth.

The same food fed more creatures: 149 to 179 grazers, against 104 to 125 in the open meadow. A creature at a patch has food within reach and moves less. On seeds 1 to 4 it traveled at 0.37 of its top speed instead of 0.62, and used 0.083 units of energy a second instead of 0.110.

A world of patches is also less steady. On two of the eight seeds the grazers once fell below six, and new founders had to walk in. The open meadow never needed that.

## Deaf and mute lines

The option `--handicap` makes a whole line deaf or mute without touching its genes. Three measurements used it.

**A deaf world does as well.** Over seeds 1 to 8, a meadow held 116 grazers on average with hearing and 109 without. Among patches it was 163 and 164. The ranges overlap in both. Even in a deaf world creatures went on calling, and less than in the hearing one in only 10 of 16 pairs of runs.

**A champion often loses to itself without ears.** The creature with the most children after 15 minutes dueled an exact copy of itself. Six champions fought six duels each, so 36 per row. The table counts the champion's wins:

| Its twin is | Won in the meadow | Won among patches |
| --- | ---: | ---: |
| As it is | 17 | 20 |
| Deaf | 27 | 22 |
| Mute | 27 | 19 |

In the meadow the handicap decides the duel for *some* brains. Three of the six champions beat their deaf twin all six times, and the other three won half. Four beat their mute twin every time, and two lost to it. So these brains clearly use what they hear.

**But a line that never heard does as well.** For seeds 1 to 24, the champion of a hearing run dueled the champion of the same run without hearing, which stayed deaf:

| Of 24 pairs | Hearing won both duels | Deaf won both | Neither |
| --- | ---: | ---: | ---: |
| Meadow | 9 | 11 | 4 |
| Patches | 8 | 7 | 9 |

**What this means.** A brain that evolves among callers comes to lean on what it hears. Take that away and it often loses to its twin. That is a habit: a line that never had it is no worse off. Patches do not change this. The likely reason is the caller. A patch grows no faster for company, so a creature that found one gains nothing by telling others.

```sh
./build-release/kinetra_evo --seed 1 --patches --seconds 900 --code | tail -1 > hearing.evo
./build-release/kinetra_evo --seed 1 --patches --handicap deaf --seconds 900 --code | tail -1 > deaf.evo
# against its mute twin, and against the line that evolved deaf
./build-release/kinetra_evo --patches --duel hearing.evo hearing.evo --handicap mute --seed 101 --seconds 600
./build-release/kinetra_evo --patches --duel hearing.evo deaf.evo --handicap deaf --seed 700 --seconds 600
```
