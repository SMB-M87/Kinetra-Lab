# Is school worth it for Evo's creatures?

The creatures of Evo learn from agents that never saw food, and then evolve for generations in a world of their own. Does either of those help? The answer is yes, clearly, twice. A third way to learn, copying a neighbor, helps a beginner and not an expert.

## Table of contents

- [School](#school)
- [Which school teaches best](#which-school-teaches-best)
- [Habitat schools](#habitat-schools)
- [A founder from the place's own school](#a-founder-from-the-places-own-school)
- [Evolution against its start](#evolution-against-its-start)
- [Imitation within a lifetime](#imitation-within-a-lifetime)
- [The world of the release](#the-world-of-the-release)
- [Stone tools](#stone-tools)

[Evo: findings](Evo-findings) · [Documentation index](Home)

Except for the table of stored schools, these runs were made before the world's creatures had bodies with momentum. Take the relations from them and not the exact numbers.

## School

*What is a pupil worth?* A *pupil* is a random brain that has learned to imitate the agents of another lab. Thirty creatures were put in a meadow without birth and death, where one minute offers 420 pieces of food. Measured on 2026-12-05:

| Brain | Pieces eaten |
| --- | ---: |
| Three random brains | 10 to 240 |
| The same three after Demo's Crossing | about 390 |

The agents of Demo never saw food. They learned to head for their waypoint past each other, and in the meadow food takes the place of the waypoint. A test keeps this relation.

Not every scene teaches it. Pupils of Circle and Corridor ate about 100 and 50 pieces.

## Which school teaches best

*Demo, Dotio or i4sim?* In one run with seed 1, the three schools started from the same random brain. Thirty copies of each pupil then had 60 seconds alone on two terrains:

| Pupil | Meadow | Maze |
| --- | ---: | ---: |
| Before school | 209 | 116 |
| Demo, full curriculum | 72 | 18 |
| Dotio | 218 | 185 |
| i4sim | 71 | 112 |

This is one seed, measured when creatures had 21 senses, so do not read it as a ranking. It does show that foraging alone is not everything: in worlds where the lines breed and compete, Demo's pupils came out on top. In a maze with all three schools and seed 1, they had 90 creatures alive after a minute, Dotio's 41 and i4sim's 45. In meadows with seeds 1, 2 and 3, Demo's tribe took over from Dotio's within 200 simulated seconds. Dotio's enemies spend much of their time wandering, while Demo's agents spend it going somewhere.

*How well do pupils imitate?* The yardstick is a brain that always answers zero. On Dotio's lessons, all pupils of seeds 1 to 8 ended just below its error of 0.0310, between 0.0290 and 0.0307: an enemy that wanders gives its senses little to go by. On the floors that i4sim taught, every pupil beat zero by 10 to 20%. On a hall they had never seen, four of the eight did (2026-12-05).

## Habitat schools

*Does a class in a habitat make a better creature than the pupil it began with?* A class runs for 900 simulated seconds, and its best parent graduates. The graduate then duels its own pupil six times, and both forage alone in three trials. There are eight classes per habitat, so 48 duels. These are the schools as they are stored now, which `--stored-schools` prints:

| School | Duels won | Food, graduates | Food, pupils | Generations |
| --- | ---: | ---: | ---: | --- |
| Meadow | 48 of 48 | 9,531 | 8,842 | 21 to 25 |
| Maze | 47 of 48 | 9,304 | 8,271 | 19 to 28 |
| Rift | 48 of 48 | 9,405 | 8,842 | 20 to 26 |
| Open world | 38 of 48 | 8,176 | 7,430 | 5 to 23 |

**Yes, and it is not about food.** Graduates eat only about a tenth more than their pupils, yet win almost every duel. What a class adds is mostly invisible in a minute alone. The open world is the exception, told below. The pupils of the meadow and the rift ate the same, because a rift is a meadow until its gate breaks, and no pupil breaks it in a minute.

*How can a graduate lose every duel?* The open world's class of seed 8 sent out one that did. Its class was held again, and other grazers alive at the end took the same exam:

| Grazer of that class | Children | Won | Lost |
| --- | ---: | ---: | ---: |
| The graduate | 5 | 0 | 6 |
| Second | 3 | 6 | 0 |
| Third | 3 | 6 | 0 |
| Fourth | 2 | 3 | 3 |
| Fifth | 2 | 4 | 2 |

So the line had learned; the choice was unlucky. Of the 112 living grazers 97 had at most one child, and at such small numbers a lucky place and moment count as much as a good brain. Two grazers without children won no duel at all, while two without children in the class of seed 3 won all six.

The graduate [stays in the school](Evo-decisions-minds#a-habitat-as-a-school). It is one founder of 32 and never the single founder of a launcher card, which is the meadow's first graduate.

*Does the maze teach something the meadow does not?* That was tried on 2026-12-06 with the graduates of that day. Graduates of both schools dueled in both habitats. The maze's won 23 duels and the meadow's 25, in the maze and in the meadow alike. So a class makes a line that outlives its pupil *anywhere*, and nothing here shows a skill for mazes.

```sh
cmake --build --preset release --target kinetra_evo_hold_schools   # holds all four again, about eight minutes
```

## A founder from the place's own school

*Does a family do better in the maze or at the rift when its founder went to school there?* Every card of the launcher starts with the first graduate of the *meadow's* school. On 2026-12-22 the MAZE and RIFT starts ran for ten minutes on seeds 1 to 150, with that founder and with one from the place's own school: first its first graduate, then all eight in turn.

| Start | Founders | Lines died out, meadow's → own | Lit a fire, meadow's → own |
| --- | --- | ---: | ---: |
| Maze | The first graduate | 0 → 41 | 108 → 85 |
| Maze | All eight in turn | 33 → 32 | 75 → 78 |
| Rift | The first graduate | 2 → 17 | 147 → 129 |
| Rift | All eight in turn | 31 → 52 | 116 → 96 |

**No. The graduate matters and not the place.** Six of the meadow's eight lose few lines, while its third loses every one, in the maze and at the rift alike. The other two schools have such graduates too.

**The exam does not see it.** Those graduates won all six duels and ate as much as the others. Alone in the large world most of them eat nothing, and starve after half a minute. A founder must therefore be chosen by letting it found a family alone. The cards keep the meadow's first graduate, which is a good one.

## Evolution against its start

*Does evolution improve a line at all?* On 2026-12-05, with seeds 1 to 3, the creature with the most children after 15 simulated minutes dueled the creature its run began with. It won all nine duels of 300 seconds, and the older line died out each time.

As a warning: a creature against an exact copy of itself won two of three. When two lines are close, the seed of the duel decides.

## Imitation within a lifetime

*Does copying a successful neighbor help?* Thirty random brains that did not breed, die or pay to live had two minutes to eat (2026-12-05, seeds 1 to 6):

| | Pieces eaten |
| --- | ---: |
| Without imitation | 443 to 729 |
| With imitation, rates 0.01 to 0.3 | 687 to 874 |

It helped on every seed, and most at a rate of 0.03, which is the rate `--imitation` uses. But in an ordinary run, where evolution had already shaped the lines, it brought nothing on seeds 1 to 3 in 600 seconds. There were as many grazers as without it, and slightly more food was left standing. The neighbor with the most energy is often just the luckiest, so copying it helps a beginner and not an expert.

## The world of the release

*Can the four tribes live together?* Not for long. On 2026-12-06, the world of the release ran for half an hour on seeds 1 to 12, with one tribe from each habitat's school:

- after ten minutes, eleven of the twelve seeds had two or three tribes left;
- after thirty, one tribe had the world on eight seeds, and two shared it on four.

Which tribe was largest differed: the meadow's on six seeds, the maze's on four, the open world's on two. The graduates are equally good, so the seed decides. On seed 4 all four tribes were alive at ten minutes and three at fifteen, longer than on any other seed. That is why the released world uses it.

```sh
kinetra_evo --graduates --habitat open --settle --seconds 1800 --seed 4
```

## Stone tools

*Do creatures get better at using a tool?* In a controlled test, where a creature chooses between places to work, feedback led to more useful choices on all four seeds. In real runs the effect disappears. In three pairs of 75 seconds with Demo's pupils (seeds 1, 2 and 7), 6 of 11 placements were useful with experience and 8 of 16 without. The gate opened faster on one seed and slower on two. Creatures explore while they move, too, so these runs mix two effects.
