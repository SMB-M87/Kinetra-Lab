# Evo: findings

What the Evo lab measured, with the commands to measure it again. The [Evo guide](Evo) explains the rules; this page says what came of them. Each measurement names its date: a later change of the rules can change its numbers.

## Table of contents

- [In short](#in-short)
- [School](#school)
- [Habitat schools](#habitat-schools)
- [Evolution against its start](#evolution-against-its-start)
- [Imitation within a lifetime](#imitation-within-a-lifetime)
- [Hunters](#hunters)
- [Calls](#calls)
- [Food in patches](#food-in-patches)
- [Deaf and mute lines](#deaf-and-mute-lines)
- [The world of the release](#the-world-of-the-release)
- [The pace of one line](#the-pace-of-one-line)
- [The river and its fords](#the-river-and-its-fords)
- [The v0.3.0 batch](#the-v030-batch)
- [The crafts](#the-crafts)
- [Industry](#industry)
- [Diligence](#diligence)
- [Stone tools](#stone-tools)
- [Speed](#speed)

[Evo](Evo) · [Project overview](Project-overview) · [Documentation index](Home)

## In short

**Read the numbers as of their date.** Every measurement on this page except [the v0.3.0 batch](#the-v030-batch), the mines of [Industry](#industry) and the [Speed](#speed) table was made before creatures had bodies, when they glided where they wanted; [#713](https://github.com/SMB-M87/Kinetra-Lab/issues/713) made bodies the default on 2026-12-09. Their relations are what to take from them: [the batch](#bodies) found that bodies keep the grazers within 3% and the school's worth, but cut the hunters' catches by a third and bring the first engine some four minutes later, so today's absolute numbers differ.

- **[School](#school) pays.** A pupil of Demo's agents, which never saw food, eats about 390 of the 420 pieces a minute offers thirty creatures, where random brains eat 10 to 240; Demo's pupils also make the best hunters.
- **[Evolution beats its start](#evolution-against-its-start).** The most fertile creature after 15 minutes won all nine duels against the creature its run began with, and the graduates of every [habitat school](#habitat-schools) won 48 of 48 duels against the pupils they began as.
- **[Calling is a habit, not a profit](#deaf-and-mute-lines).** A brain that evolved among callers often loses to its own deaf or mute twin, but a line that never heard does as well as one that did, in the meadow and among patches.
- **[Fire is what pays against hunters](#the-crafts).** Fire is found in every run, and with it a meadow with hunters held almost half more grazers, with a quarter fewer caught; fields feed a tenth more without hunters.
- **[One grazer founds a village in minutes](#the-pace-of-one-line).** A meadow founded by one grazer lit its first fire within 36 to 151 seconds and raised its first hut within 54 to 374 on all ten seeds, but it held some 170 grazers by the fourth minute: for Evo's redesign the line's growth is too fast, not its crafts too slow.
- **[A line does not yet learn the ford by generation](#the-river-and-its-fords).** On the river map no seed of ten walks to the ford more directly in a late generation than in an early one, because the first crossing comes late and ACROSS spreads within a generation or two; against a control without ACROSS, grazers that know the ford walk more directly (0.77 against 0.58) and take the narrow ford more often (81% against 50%). Since [hunger comes before the way across](#hunger-before-the-way-across), ACROSS costs no more lines than the control, but its trip is no longer more direct.
- **[Work pays the tribe, not the worker](#diligence).** Diligent grazers keep a meadow with hunters fuller (110 against 78), yet when diligence evolves it falls from every start: inside a tribe the one that works less has more children.

## School

**What a pupil is worth.** A pupil of Demo's Crossing showcase, put in a meadow without birth and death, eats about 390 of the 420 pieces of food that a minute offers thirty creatures; the same three random brains before school eat between 10 and 240 (measured on 2026-12-05; `kinetra_evo:a pupil of Demo's agents imitates them, and forages better than before school` keeps the relation). The agents never saw food: they learned to head for their waypoint past each other, and food takes the waypoint's place. The curriculum is Crossing, Doorway, Bottleneck, Swarm and Chaos; Circle and Corridor teach worse foragers (about 100 and 50 pieces) and are left out.

**What imitation is worth.** On Dotio's lessons, every pupil of seeds 1 to 8 ended between 0.0290 and 0.0307, just below the 0.0310 of always predicting zero: an enemy that wanders gives its senses little to go by (measured on 2026-12-05 with 32 senses).

**Comparing the schools.** In one controlled run with seed 1, each school started with the same random brain. Thirty exact copies of each pupil then had 60 seconds to forage on each terrain, with up to 420 pieces available and with births, deaths and mutation disabled. The table counts pieces eaten.

| Pupil | Meadow | Maze |
| --- | ---: | ---: |
| Before school | 209 | 116 |
| Demo, full curriculum | 72 | 18 |
| Dotio | 218 | 185 |
| i4sim | 71 | 112 |

The table was measured with the 21 senses of the time, before the hunter senses changed every random brain. On the unseen H-shaped hall, the i4sim pupil's error over both action outputs is about that of always predicting zero acceleration (0.00927): with seeds 1 to 8, four pupils came out below it and four above, between 0.0085 and 0.0134. On the floors it was taught, every one of them beat zero by 10 to 20 % (measured on 2026-12-05 with 29 senses). In a separate three-school maze with normal evolution and seed 1, Demo, Dotio and i4sim had 90, 41 and 45 creatures alive at 60 seconds. The controlled trial isolates foraging. The mixed run includes mutation and competition.

In earlier two-school meadow runs with seeds 1, 2 and 3, Demo's tribe took the whole meadow within 200 simulated seconds. Dotio's enemies spend much of their time wandering between walls, while Demo's agents spend more time moving toward an attractor.

## Habitat schools

The four stored schools, as `--stored-schools` prints them. Measured on 2026-12-06, pupils of all three labs' schools, about two minutes a school in a Release build:

| School | Graduates | Duels won against their pupils | Food eaten in the trials | Their pupils ate | Generation of the graduates |
| --- | --- | --- | --- | --- | --- |
| Meadow | 8 | 48 of 48 | 9,494 | 3,979 | 23 to 28 |
| Maze | 8 | 48 of 48 | 8,613 | 3,338 | 18 to 28 |
| Rift | 8 | 48 of 48 | 9,068 | 3,979 | 18 to 30 |
| Open world | 8 | 48 of 48 | 8,426 | 3,655 | 17 to 27 |

The pupils of the meadow and of the rift ate the same: a rift is a meadow until its gate breaks, and no pupil breaks it in a minute. `cmake --build --preset release --target kinetra_evo_hold_schools` holds the four schools again and replaces the records, in about eight minutes.

The maze's school, class by class:

| Class | Line | Generation | Children | Duels won of 6 | Food eaten in the trials | Its pupil ate |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Demo | 22 | 5 | 6 | 1,155 | 222 |
| 2 | Demo | 18 | 6 | 6 | 1,166 | 216 |
| 3 | Demo | 22 | 4 | 6 | 1,184 | 261 |
| 4 | Demo | 28 | 4 | 6 | 1,176 | 1,043 |
| 5 | Demo | 28 | 4 | 6 | 1,060 | 319 |
| 6 | Demo | 25 | 4 | 6 | 1,067 | 54 |
| 7 | Demo | 22 | 5 | 6 | 1,107 | 1,144 |
| 8 | Demo | 19 | 3 | 6 | 698 | 79 |

The graduates won all 48 duels against the pupils they began as, and ate 8,613 pieces of food where those pupils ate 3,338; the three trials of one creature offer 1,260 pieces. In every class the line of Demo's pupil took the maze, so the eight graduates are eight lines of one school. The two pupils that already foraged well, of the seeds 4 and 7, ate as much as their graduates and still lost every duel: what a class adds for them does not show in a minute alone.

Whether a graduate of the maze is better *in the maze* than a graduate of the meadow was measured too, with the graduates of the same seed duelling in both habitats on the exam's seeds: the maze's graduates won 23 duels and the meadow's 25, in the maze and in the meadow alike, and the same graduate of a pair won in both habitats (six duels to none in seven pairs, five to one in the eighth). So a class makes a line that outlives its pupil anywhere, and this measurement shows nothing that the maze teaches and the meadow does not. An exam that does is [issue 592](https://github.com/SMB-M87/Kinetra-Lab/issues/592).

## Evolution against its start

What evolution is worth, measured with duels on 2026-12-05: with seeds 1 to 3, the most fertile creature after 15 simulated minutes duelled the creature with which the same run began. With duel seeds 11 to 13, the evolved creature won all nine duels in 300 seconds, and the starting line died out every time. A creature against a copy of itself won two of three, so a duel's seed matters when two lines are close.

## Imitation within a lifetime

Measured on 2026-12-05: 30 random brains that neither breed, die nor pay to live ate 443 to 729 pieces in two minutes without imitation (seeds 1 to 6). With imitation at rates from 0.01 to 0.3, they ate 687 to 874, more on every seed. A rate of 0.03 ate the most, and the test keeps the relation. In an ordinary run where evolution has already shaped the lines, imitation brought no gain on seeds 1 to 3 over 600 seconds. The grazers' numbers stayed the same, and slightly more food was left standing: 43, 37 and 44 pieces against 33, 27 and 31. The most energetic neighbor is often just the luckiest, so copying it helps a beginner but not an expert.

## Hunters

At 2 units per catch, hunters outnumbered grazers within a minute and then ate the meadow empty. At 0.6, hunters and grazers lived side by side for 20 minutes on seeds 1 to 3 without a rescue. At each 200-second count, the hunters numbered between 5 and 21 and the grazers between 11 and 115. Which school makes the best hunter? Each cell sums seeds 1 to 3 over 600 seconds with all three grazer schools. It counts the grazers caught, with the mean number of living hunters in brackets:

| Hunters' school | Meadow | Maze |
| --- | ---: | ---: |
| Demo | 5,441 (15.0) | 4,486 (13.4) |
| Dotio | 4,241 (13.5) | 3,260 (10.3) |
| i4sim | 4,555 (14.0) | 3,408 (11.8) |
| None (random brain) | 2,856 (10.5) | 1,515 (6.4) |

Every school catches more than a random hunter: 1.5 to 1.9 times as many in the meadow, and 2.2 to 3 times in the maze. Demo's agents, which head straight for their waypoint, make the best hunters. Dotio's enemies, which chase a player, rank only third: as with food, they spend most of their lessons wandering.

## Calls

What came of it in 30 simulated minutes with seeds 1 to 4 (measured on 2026-12-05): calling did not die out. At each five-minute count after the tenth minute, 31 to 100 % of the creatures called without hunters, and 15 to 91 % with Demo's hunters. No benefit showed. From minute 10 to 30, a meadow whose creatures could hear held as many grazers as one that was deaf to every call (114, 117, 125 and 105 against 114, 121, 123 and 101 on average). With hunters, it held 48 to 59 grazers against 51 to 57. A range of 60 body radii, farther than a creature smells food, changed neither. A count of the living cannot show more than that, because food limits the meadow whatever its creatures do; the deaf and mute lines below measure it creature against creature.

## Food in patches

What patches do to a meadow (measured on 2026-12-05, seeds 1 to 8 with all three schools, 30 simulated minutes, counted every minute from the tenth): the same food feeds more creatures, 149 to 179 grazers against 104 to 125 in the open meadow, and nearly all of it is still eaten, 13.8 of the 14 pieces that grow each second. A creature at a patch has food within reach and moves less: on seeds 1 to 4, between the fifth and the fifteenth minute, it travelled at 0.37 of its top speed on average and used 0.083 units of energy a second, against 0.62 and 0.110 in the open meadow. A patch world is also less steady. In two of the eight runs the grazers once fell below six, and 12 and 15 founders walked in; the open meadow needed none.

## Deaf and mute lines

Three measurements used `--handicap`, each on 2026-12-05, in the open meadow and among patches.

A whole world without hearing, over seeds 1 to 8 and 30 simulated minutes, counted every minute from the tenth:

| Grazers, lowest to highest seed (mean) | Hearing | Deaf |
| --- | ---: | ---: |
| Meadow | 104 to 125 (116) | 96 to 130 (109) |
| Patches | 149 to 179 (163) | 138 to 179 (164) |

Calling died out in neither: over those twenty minutes, 6 to 96 % of a run's creatures called, and a deaf world's creatures called less in only 10 of the 16 pairs of runs.

A champion against its twin. The living creature with the most children after 15 minutes (`--code`, seeds 1 to 6) duelled an exact copy of itself that was left as it is, deaf or mute, for ten minutes at duel seeds 101 to 106:

| Duels won of 36 | Champion | Twin | Level |
| --- | ---: | ---: | ---: |
| Meadow, twin as it is | 17 | 19 | 0 |
| Meadow, deaf twin | 27 | 9 | 0 |
| Meadow, mute twin | 27 | 9 | 0 |
| Patches, twin as it is | 20 | 15 | 1 |
| Patches, deaf twin | 22 | 14 | 0 |
| Patches, mute twin | 19 | 15 | 2 |

In the meadow the handicap decides the duel for some brains and not for others: three of the six champions beat their deaf twin six times out of six, in most of those duels to its last creature, and the other three won three of six each; four beat their mute twin six times out of six, and two lost to it, 2 to 4 and 1 to 5. The three level duels among patches ended with no creature alive: a duel has no rescue, and a patch world can crash.

Lines that evolved apart. For seeds 1 to 24, the champion of a run with hearing duelled the champion of the same run without it (`--handicap deaf` from the start), which stayed deaf in the duel, at duel seeds 700 and 701:

| Pairs of 24 | Hearing line won both duels | Deaf line won both | Neither |
| --- | ---: | ---: | ---: |
| Meadow | 9 | 11 | 4 |
| Patches | 8 | 7 | 9 |

Read together: a brain that evolves among callers comes to lean on what it hears, so that taking its ears, or the voices of its kin, often makes it lose to itself. That is a habit and not a profit: a line that never heard does as well as one that did, in the meadow and among patches. Among patches the habit is weaker too. Food in patches alone does not make a call pay. The likely reason is the caller: a patch grows no faster for company, so a creature that has found one gains nothing by being heard, and whatever its call tells others is by accident.

```sh
./build-release/kinetra_evo --seed 1 --patches --seconds 900 --code | tail -1 > hearing.evo
./build-release/kinetra_evo --seed 1 --patches --handicap deaf --seconds 900 --code | tail -1 > deaf.evo
./build-release/kinetra_evo --patches --duel hearing.evo hearing.evo --handicap mute --seed 101 --seconds 600  # its mute twin
./build-release/kinetra_evo --patches --duel hearing.evo deaf.evo --handicap deaf --seed 700 --seconds 600     # evolved apart
```

## The world of the release

What becomes of the four tribes, measured on 2026-12-06 with `--graduates --habitat open --settle --seconds 1800` on the seeds 1 to 12: the schools do not share a world for long. After ten minutes two or three tribes are left on eleven of the seeds, and after thirty one tribe has the world on eight seeds of twelve and two tribes share it on four. Which school's tribe is the largest differs with the seed: the meadow's on six, the maze's on four and the open world's on two, and on seed 4 the open world's and the rift's still live side by side, 70 and 48 grazers. That is the measurement of the schools once more: their graduates are level, so the seed decides. Seed 4 is the world's seed because on it the four tribes live together longest: all four at ten minutes, three at fifteen.

## The pace of one line

**Whether a line from one creature climbs fast enough for Evo's redesign.** Measured on 2026-12-18 for [issue 945](https://github.com/SMB-M87/Kinetra-Lab/issues/945) on the branch of [pull request 992](https://github.com/SMB-M87/Kinetra-Lab/pull/992), based on 4a59a62, which adds `--one-founder`, in a Release build: a settling meadow founded by one grazer, the meadow school's graduate, with no rescue (`--graduates --settle --one-founder`), seeds 1 to 10, ten simulated minutes each, no hunters. A step is reached at its first sign: the first child born, the first camp founded, the first fire lit, the first hut raised and the first field laid out; its generation is the line's front then, the highest born by that second ([pace.py](Tools-evo_observe#the-pace-of-one-line)). The [redesign](Evo-redesign) asks for FIRE before the first night, at minute four, and HUT within ten minutes.

| Seed | CHILD | CAMP | FIRE | HUT | FIELD | Living at 1 min | Living at 4 min | Living at 10 min | End |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 1 | 3 s (gen 1) | 16 s (gen 2) | 58 s (gen 8) | 215 s (gen 15) | 297 s (gen 19) | 167 | 162 | 180 | 180 living, gen 26 |
| 2 | 5 s (gen 1) | 29 s (gen 4) | 59 s (gen 7) | 88 s (gen 8) | 232 s (gen 11) | 137 | 181 | 171 | 171 living, gen 20 |
| 3 | 4 s (gen 1) | 12 s (gen 2) | 38 s (gen 5) | 54 s (gen 6) | 312 s (gen 12) | 130 | 162 | 179 | 179 living, gen 19 |
| 4 | 5 s (gen 1) | 7 s (gen 1) | 58 s (gen 8) | 132 s (gen 11) | — | 117 | 172 | 164 | 164 living, gen 24 |
| 5 | 4 s (gen 1) | 12 s (gen 1) | 132 s (gen 13) | 374 s (gen 20) | 514 s (gen 26) | 54 | 183 | 174 | 174 living, gen 27 |
| 6 | 5 s (gen 1) | 13 s (gen 2) | 49 s (gen 8) | 127 s (gen 10) | 235 s (gen 13) | 199 | 168 | 196 | 196 living, gen 21 |
| 7 | 5 s (gen 1) | 25 s (gen 3) | 71 s (gen 10) | 317 s (gen 16) | 546 s (gen 21) | 120 | 176 | 165 | 165 living, gen 21 |
| 8 | 9 s (gen 1) | 9 s (gen 1) | 37 s (gen 4) | 103 s (gen 10) | 232 s (gen 14) | 114 | 165 | 166 | 166 living, gen 24 |
| 9 | 5 s (gen 1) | 25 s (gen 3) | 36 s (gen 4) | 71 s (gen 9) | 360 s (gen 14) | 103 | 184 | 186 | 186 living, gen 21 |
| 10 | 6 s (gen 1) | 14 s (gen 1) | 151 s (gen 12) | 214 s (gen 14) | 328 s (gen 15) | 42 | 182 | 165 | 165 living, gen 22 |

- **The pace is met, with room to spare.** FIRE burned before minute four on all ten seeds, after 36 to 151 seconds (median 58), and HUT stood within ten minutes on all ten, after 54 to 374 seconds (median 129). FIELD came on nine seeds, after 232 to 546 seconds. No line died out; at ten minutes each had 164 to 196 grazers and its front was at generation 19 to 27.
- **The line grows far faster than the mockups show.** One grazer becomes 42 to 199 within the first minute and 162 to 184 by the fourth, near the meadow's limit, where the mockups show Ada and one child in the first minute and a family of eleven on the first night. The 160 pieces of food a meadow starts with feed a split every few seconds: the first child comes after 3 to 9 seconds and the first camp after 7 to 29, at generation 1 to 4.
- **So the rule to tune is the line's growth, not the crafts.** Before anything is drawn, the next step slows the first minutes, through the food near the start (a meadow that starts sparse), so that a newcomer can follow Ada and her first children; then it measures again that FIRE still comes before the first night. The pace of the crafts and the founder's diligence need no change for D. The night's hunters are not in this measurement: today's world has no night, and hunters from the first second would meet a line of one.

```sh
cmake --build --preset release --target kinetra_evo
tools/evo_observe/observe_seeds.py --seeds 1-10 --seconds 600 --output /tmp/pace -- --graduates --settle --one-founder
tools/evo_observe/pace.py /tmp/pace
```

### A sparse meadow for one line

**The food at the start sets the family's size; the regrowth sets whether it lives.** Measured on 2026-12-18 for [issue 999](https://github.com/SMB-M87/Kinetra-Lab/issues/999), step 2 of [issue 945](https://github.com/SMB-M87/Kinetra-Lab/issues/945), based on a0491bc, in a Release build, with the same world and seeds as above. A world founded with `--one-founder` now starts with 60 pieces of food instead of 160, grows 2 pieces a second instead of 14, and holds at most 160 instead of 260; the default world keeps its food. The aim was the mockup of minute four, a family of eleven around the first fire: the orchestrator read it as 8 to 20 living at minute four on most seeds, with FIRE before the first night and HUT within ten minutes on at least 9 of the 10 seeds and no line dying out before the night. Those ranges are that reading, not the user's numbers.

| Seed | CHILD | CAMP | FIRE | HUT | FIELD | Living at 1 min | Living at 4 min | Living at 10 min | End |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 1 | 5 s (gen 1) | 28 s (gen 2) | 87 s (gen 5) | 167 s (gen 7) | 298 s (gen 13) | 17 | 13 | 38 | 38 living, gen 21 |
| 2 | 17 s (gen 1) | 7 s (gen 0) | 84 s (gen 5) | 283 s (gen 9) | — | 19 | 18 | 15 | 15 living, gen 15 |
| 3 | 5 s (gen 1) | 9 s (gen 1) | 37 s (gen 3) | 68 s (gen 4) | 177 s (gen 9) | 11 | 8 | 46 | 46 living, gen 22 |
| 4 | 39 s (gen 1) | 12 s (gen 0) | 76 s (gen 4) | 323 s (gen 10) | — | 7 | 10 | 22 | 22 living, gen 14 |
| 5 | 4 s (gen 1) | 36 s (gen 2) | 166 s (gen 8) | 549 s (gen 13) | — | 14 | 3 | 5 | 5 living, gen 13 |
| 6 | 11 s (gen 1) | 10 s (gen 0) | 79 s (gen 4) | 354 s (gen 10) | 565 s (gen 15) | 16 | 16 | 22 | 22 living, gen 15 |
| 7 | 6 s (gen 1) | 12 s (gen 1) | 74 s (gen 7) | 319 s (gen 14) | 497 s (gen 16) | 16 | 10 | 27 | 27 living, gen 19 |
| 8 | 21 s (gen 1) | 12 s (gen 0) | 72 s (gen 2) | — | — | 3 | 5 | 14 | 14 living, gen 19 |
| 9 | 21 s (gen 1) | 14 s (gen 0) | 43 s (gen 2) | 153 s (gen 8) | 192 s (gen 9) | 12 | 13 | 49 | 49 living, gen 18 |
| 10 | 6 s (gen 1) | 13 s (gen 1) | 150 s (gen 7) | 268 s (gen 9) | 535 s (gen 16) | 14 | 6 | 26 | 26 living, gen 18 |

- **Before and after.** At minute four the line held 162 to 184 grazers before and holds 3 to 18 now (median 10), within 8 to 20 on 7 of the 10 seeds; at ten minutes 5 to 49 instead of 164 to 196. FIRE still burns before the first night on all ten seeds, after 37 to 166 seconds (median 78, was 58), and HUT stands within ten minutes on 9 (median 283 s, was 129 s): seed 8 has fire at 72 s but no hut by 600 s. No line dies out.
- **Less food everywhere kills the line.** A meadow that starts as sparse as it grows (2 pieces a second, 4 at the start, at most 40) loses the line on 7 of 10 seeds, most before the first night; food in one patch at a random spot (`food_patches` 1, 3 a second) keeps a family of about 30 but lights a fire on only 2 seeds, likely because the family stays at the patch, away from the material. So the founder needs plenty around it at the start, and the line needs a slow regrowth after it.
- **The regrowth trades size against survival.** With 160 pieces at the start, 4 a second gives 43 to 76 at minute four, 2 a second 18 to 44, and 1.5 a second loses the line on 3 seeds and the hut on 4. Fewer pieces at the start (100, 80, 60) then bring the size at minute four into the range without losing the pace:

| Food a second, at the start, at most | FIRE by 240 s | HUT by 600 s | 8 to 20 at 4 min | Died out |
| --- | --- | --- | --- | --- |
| 14, 160, 260 (the default) | 10 | 10 | 0 | 0 |
| 4, 160, 160 | 10 | 10 | 0 | 0 |
| 2, 160, 160 | 10 | 10 | 3 | 0 |
| 2, 100, 160 | 10 | 10 | 3 | 0 |
| 2, 80, 160 | 9 | 10 | 7 | 0 |
| **2, 60, 160 (chosen)** | **10** | **9** | **7** | **0** |
| 1.75, 160, 160 | 10 | 8 | 3 | 1 |
| 1.5, 160, 160 | 9 | 6 | 4 | 3 |

- **On twenty more seeds it holds, more loosely.** On seeds 11 to 30 the chosen food gives FIRE before the night on 20, HUT on 18, 8 to 20 living at minute four on 12, and one line that dies out (seed 25, at 223 s); 80 pieces at the start gives 8 of 20 in the range and two lines lost, which is why 60 was chosen. The family's size at minute four swings with each seed, from 2 to 25, because a line this small rises and falls with each birth and death: the mockup's eleven is the middle of that swing, not a number a seed can count on.

### Night and day for one line

**A fire's light makes the first night cheap; without it, a small line can die in it.** Measured on 2026-12-18 for [issue 1048](https://github.com/SMB-M87/Kinetra-Lab/issues/1048), step 3 of [issue 945](https://github.com/SMB-M87/Kinetra-Lab/issues/945), on the branch of [pull request 1049](https://github.com/SMB-M87/Kinetra-Lab/pull/1049) based on 423d06c, in a Release build, with the world and seeds above and `--night on`: 240 s of day, then 60 s of night, so ten minutes hold two nights (240–300 s and 540–600 s). At each nightfall a pack of three hunters, copies of the hunter stored with the release's open world, walks in within 6 units of the world's edge; by night they pay no energy and have no children, and at dawn they all leave. The light of a burning fire and a hut keep them off, as they keep off every hunter. `--night unsheltered` lets them catch anywhere: the line as it would be without a fire. Before the first night every seed is the same world as without the night ([a test checks it](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/night_tests.cpp)), so CHILD, CAMP and FIRE are those of the table above. A cell reads: a fire burning at nightfall or not, grazers living at nightfall, grazers caught that night, grazers living at dawn.

| Seed | FIRE | HUT | Night 1 | Night 2 | End |
| --- | --- | --- | --- | --- | --- |
| 1 | 87 s | 167 s | fire: 13 at dusk, 3 caught, 37 at dawn | fire: 44 at dusk, 3 caught, 34 at dawn | 34 living, gen 19 |
| 2 | 84 s | 305 s | fire: 18 at dusk, 3 caught, 41 at dawn | fire: 23 at dusk, 0 caught, 15 at dawn | 15 living, gen 16 |
| 3 | 37 s | 68 s | fire: 8 at dusk, 7 caught, 35 at dawn | fire: 33 at dusk, 5 caught, 30 at dawn | 29 living, gen 20 |
| 4 | 76 s | 365 s | fire: 10 at dusk, 1 caught, 26 at dawn | fire: 37 at dusk, 9 caught, 36 at dawn | 36 living, gen 17 |
| 5 | 166 s | — | fire: 3 at dusk, 0 caught, 8 at dawn | fire: 46 at dusk, 12 caught, 24 at dawn | 24 living, gen 18 |
| 6 | 79 s | 354 s | fire: 16 at dusk, 8 caught, 18 at dawn | fire: 28 at dusk, 5 caught, 20 at dawn | 20 living, gen 16 |
| 7 | 74 s | 315 s | fire: 10 at dusk, 2 caught, 30 at dawn | fire: 31 at dusk, 4 caught, 25 at dawn | 25 living, gen 21 |
| 8 | 72 s | — | fire: 5 at dusk, 3 caught, 7 at dawn | fire: 46 at dusk, 11 caught, 15 at dawn | 15 living, gen 18 |
| 9 | 43 s | 153 s | fire: 13 at dusk, 1 caught, 33 at dawn | fire: 40 at dusk, 1 caught, 36 at dawn | 36 living, gen 18 |
| 10 | 150 s | 501 s | fire: 6 at dusk, 2 caught, 39 at dawn | fire: 31 at dusk, 4 caught, 9 at dawn | 9 living, gen 17 |

- **The line survives the first night, with a fire.** FIRE burned before the first night on all ten seeds, and a fire was burning at nightfall on all ten. The first night's hunters caught 0 to 8 grazers (median 2.5), 0 to 24 percent of those that lived that night, the night's births counted (median 6 percent); the second night 0 to 21 percent (median 10). No line died out. HUT stood within ten minutes on 8 seeds instead of 9: seed 5, whose fire came last (166 s) and whose family was 3 at nightfall, no longer raised its hut at 549 s.
- **Without the fire's shelter the night is the line's great danger.** Unsheltered, the same seeds lost 1 to 18 grazers on the first night (median 11), 7 to 82 percent of those that lived that night (median 36), and 23 to 34 percent on the second; seed 5, three grazers at nightfall, died out at 272 s, 32 s into the first night. HUT stood on 9 seeds.
- **The family grows through the night.** At dawn the line counts 7 to 41 grazers, more than at nightfall on all ten: the sparse meadow has regrown by minute four, and births outrun the catches. The mockup's eleven around the fire is the family at nightfall, not at dawn.
- **After the first night the line climbs on its own path.** Seed 1, whose steps up to HUT come before the night, lays out its FIELD at 324 s (gen 14) instead of 298 s (gen 13) with a pack of three, and at 311 s (gen 13) with the drawn pack below; the window's ladder is checked against the drawn pack's times (`tests/ladder_tests.cpp`).
- **On twenty more seeds it holds.** On seeds 11 to 30 a fire burned before the first night on all 20 and at nightfall on 19; the one line lost is seed 25 at 223 s, before the first night, as without the night. The first night took a median of 7 percent (at most 43), HUT stood on 18. Unsheltered, three lines died (seeds 11, 25 and 28, at 289, 223 and 271 s) and HUT stood on 17.
- **A pack of two is the gentler alternative.** With `--night-pack 2` the first night takes 0 to 19 percent (median 9), the second 0 to 14 (median 8), HUT stands on 9 of seeds 1 to 10 and 18 of 11 to 30, and no line dies at night. It costs the line less but makes the night's threat harder to see: two hunters at the edge of a camp's light.
- **The user's choice** (2026-12-18, [#1048](https://github.com/SMB-M87/Kinetra-Lab/issues/1048), a form answered twice, the second answer counts): the rules as above, but a pack that is random and grows with the family, and nights that alternate between the moonlit look and the dark one, the fire cosier. ADA'S LINE and `--one-founder` have the night since.

**The pack the user chose: drawn, one chance in six per grazer.** At each nightfall every living grazer draws, with a chance of one in six, a hunter into the pack: at least one, at most eight. Measured the same way, on the branch after 075c436f, with the night of a world of one founder:

| Seed | FIRE | HUT | Night 1 | Night 2 | End |
| --- | --- | --- | --- | --- | --- |
| 1 | 87 s | 167 s | fire, 2 hunters: 13 at dusk, 3 caught, 44 at dawn | fire, 6 hunters: 31 at dusk, 4 caught, 37 at dawn | 37 living, gen 21 |
| 2 | 84 s | 298 s | fire, 3 hunters: 18 at dusk, 2 caught, 44 at dawn | fire, 7 hunters: 33 at dusk, 7 caught, 7 at dawn | 7 living, gen 14 |
| 3 | 37 s | 68 s | fire, 3 hunters: 8 at dusk, 5 caught, 45 at dawn | fire, 5 hunters: 37 at dusk, 6 caught, 36 at dawn | 36 living, gen 20 |
| 4 | 76 s | 380 s | fire, 1 hunters: 10 at dusk, 1 caught, 36 at dawn | fire, 8 hunters: 43 at dusk, 14 caught, 9 at dawn | 9 living, gen 15 |
| 5 | 166 s | 569 s | fire, 1 hunters: 3 at dusk, 0 caught, 27 at dawn | fire, 3 hunters: 31 at dusk, 1 caught, 15 at dawn | 15 living, gen 21 |
| 6 | 79 s | 329 s | fire, 1 hunters: 16 at dusk, 3 caught, 27 at dawn | fire, 2 hunters: 15 at dusk, 1 caught, 14 at dawn | 14 living, gen 15 |
| 7 | 74 s | 306 s | fire, 1 hunters: 10 at dusk, 0 caught, 38 at dawn | fire, 3 hunters: 31 at dusk, 2 caught, 7 at dawn | 7 living, gen 16 |
| 8 | 72 s | — | fire, 1 hunters: 5 at dusk, 0 caught, 23 at dawn | fire, 4 hunters: 32 at dusk, 4 caught, 12 at dawn | 12 living, gen 16 |
| 9 | 43 s | 153 s | fire, 1 hunters: 13 at dusk, 0 caught, 37 at dawn | fire, 8 hunters: 44 at dusk, 6 caught, 29 at dawn | 29 living, gen 17 |
| 10 | 150 s | 543 s | fire, 3 hunters: 6 at dusk, 4 caught, 24 at dawn | fire, 8 hunters: 41 at dusk, 13 caught, 13 at dawn | 13 living, gen 18 |

- **The first night is gentle, the second is the test.** The first night's pack is 1 to 3 hunters (1 on six seeds), for a family of 3 to 18 at nightfall; the hunters caught 0 to 12 percent of the grazers that lived that night (median 3). By the second night the family is 15 to 44 and its pack 2 to 8: 2 to 29 percent caught (median 9). No line died out; HUT stood on 9 of 10, as without the night. On seeds 11 to 30: HUT on 18, the first night 0 to 35 percent (median 6), the second 4 to 33 (median 11); seed 25 died before the night and seed 11 at 484 s, by day.
- **Without a fire's shelter the second night kills.** Unsheltered, the first night takes 0 to 36 percent (median 14) and no line; the second takes 7 to 85 percent (median 50), and three lines die in it (seeds 2, 6 and 7, at 590 to 598 s).
- **So no rule needs tuning for the pace.** A newcomer's line survives the first night and reaches HUT within ten minutes on 8 of 10 seeds with a pack of three and 9 of 10 with two; which pack, and how the night looks, are the user's choice ([the mockups](https://github.com/SMB-M87/Kinetra-Lab/pull/1049)).

```sh
cmake --build --preset release --target kinetra_evo
tools/evo_observe/observe_seeds.py --seeds 1-10 --seconds 600 --output /tmp/night -- --graduates --settle --one-founder
tools/evo_observe/night.py /tmp/night
# A world of one founder has the night since #1048 (--night off for the world before it).
# Without a fire's shelter, and the gentler pack:
#   ... --night unsheltered      ... --night-pack 2
```

## The river and its fords

**Does a later generation find the ford more directly than generation 1?** Measured on 2026-12-20 for [issue 1119](https://github.com/SMB-M87/Kinetra-Lab/issues/1119), step 4 of [issue 945](https://github.com/SMB-M87/Kinetra-Lab/issues/945), on the branch of [pull request 1121](https://github.com/SMB-M87/Kinetra-Lab/pull/1121) at 13cf2f8, in a Release build: ONE LINE's world on the [river map](Evo-habitats#habitats) (`--graduates --settle --one-founder --habitat river`), seeds 1 to 10, 600 simulated seconds each, and the same with `--no-across` as the control, where no grazer learns the ford. The [redesign](Evo-redesign)'s THEN AND NOW picture claims that generation 12 walks to the ford more directly than generation 1; this is the measurement of that claim.

A trip runs from a grazer's camp, or its birth, to the first stone it picks up on the far bank. Its directness is the shortest walk through either ford divided by the length it walked, at most 1. [ford.py](Tools-evo_observe#the-river-and-its-fords) compares per seed the earliest generation with at least 3 trips ("then") with the latest ("now"), and counts a seed as having learned the ford when now is at least 1.5 times as direct as then and most of now's trips take the narrow ford.

| | With ACROSS | Control (`--no-across`) |
| --- | --- | --- |
| Learned the ford (rule above) | 0 of 10 seeds | 0 of 10 seeds |
| Trips per seed | 0 to 22, 128 in all | 0 to 16, 103 in all |
| Seeds with a "then" and a "now" | 7; on 3 of them two different generations: 0.81 → 0.71, 0.69 → 0.74, 0.84 → 0.59 | 5; on 1 two different generations: 0.84 → 0.53 |
| Trips by grazers who knew ACROSS | 103: directness 0.77, 15 s, 81% narrow | — |
| Trips by grazers who did not | 25: directness 0.65, 23 s, 68% narrow | 103: directness 0.58, 25 s, 50% narrow |
| Lines that died out | 3 of 10 (at 90, 272 and 480 s) | 1 of 10 (at 90 s) |
| FIRE before the first night | 9 of 10 | 9 of 10 |
| HUT within 600 s | 8 of 10 | 9 of 10 |

- **Not by generation.** Generation 1 never crosses: the hearth's stones beside the founder light the fire, so the first trips come with the first hut, from generation 7 to 11. ACROSS then spreads at the fire within a generation or two, so the earliest generation with enough trips already knows the ford, and "then" and "now" are alike or the same generation.
- **ACROSS does make the trip better, against the control:** directness 0.77 against 0.58, 15 s against 25 s to the stone, and 81% through the narrow ford against 50%. The picture the data supports is "with ACROSS against without", or a line's trips before its camp knows a ford against after, rather than generation 1 against a late generation.
- **It costs lives:** 3 lines die out against 1 in the control. The largest directness measured is 0.993: the shortest walk, through 17 sampled crossing points per ford, stays below the walked one.
- **The rules to tune, in order:**
  1. Hunger before the way across: done in [pull request 1139](https://github.com/SMB-M87/Kinetra-Lab/pull/1139), measured [below](#hunger-before-the-way-across). `World::attractor_near` asks `settle_target` before food, and the way across (`World::way_across`, `wayfaring.cpp`) sits in `settle_target`, so a hungry grazer that knows ACROSS walked to the far bank; now only a fed grazer takes it.
  2. What "then" is: compare a line's trips before its camp knows a ford with those after (or ACROSS against the control), since the generation alone does not separate them, proposed in [issue 1138](https://github.com/SMB-M87/Kinetra-Lab/issues/1138), which also asks where a trip starts.
  3. The number of trips: stone is wanted only for huts and later crafts, so a line makes at most 22 trips in ten minutes and at most 5 per generation.
- **THEN AND NOW waits** ([issue 1123](https://github.com/SMB-M87/Kinetra-Lab/issues/1123)) until a line meets the rule above, or the rule is changed as in point 2.

```sh
cmake --build --preset release --target kinetra_evo
tools/evo_observe/observe_seeds.py --seeds 1-10 --seconds 600 --output /tmp/river -- --graduates --settle --one-founder --habitat river
tools/evo_observe/observe_seeds.py --seeds 1-10 --seconds 600 --output /tmp/river-control -- --graduates --settle --one-founder --habitat river --no-across
tools/evo_observe/ford.py /tmp/river
tools/evo_observe/ford.py /tmp/river-control
tools/evo_observe/pace.py /tmp/river  # FIRE and HUT
```

### Hunger before the way across

**Does ACROSS still cost lines once a hungry grazer eats first?** Measured for [issue 1127](https://github.com/SMB-M87/Kinetra-Lab/issues/1127) on the branch of [pull request 1139](https://github.com/SMB-M87/Kinetra-Lab/pull/1139), in a Release build, with the runs above: seeds 1 to 10, 600 s, with and without `--no-across`; before is `main` at the branch point, after is 890754af. An empty-handed grazer that knows ACROSS now takes the way across only at `energy >= breed_energy × mass` ([decision](Evo-decisions#the-river)); a grazer carrying stone home is not held.

| | ACROSS, before | ACROSS, after | Control (`--no-across`), before = after |
| --- | --- | --- | --- |
| Ford learned (`ford.py`) | 0 of 10 | **0 of 10** | 0 of 10 |
| Lines that died out | 3 of 10 (seeds 5, 6, 2 at 90, 272, 480 s) | **1 of 10** (seed 5, at 90 s) | 1 of 10 (seed 5, at 90 s) |
| Mean living at 600 s | 13.3 | **26.9** | 18.5 |
| Trips in all | 128 | 107 | 103 |
| Trips by grazers who knew ACROSS | 103: directness 0.77, 15 s, 81% narrow | 78: directness 0.60, 23 s, 55% narrow | — |
| Trips by grazers who did not | 25: 0.65, 23 s, 68% narrow | 29: 0.59, 36 s, 62% narrow | 103: 0.58, 25 s, 50% narrow |
| FIRE before the first night / HUT within 600 s / FIELD | 9 / 8 / 7 of 10 | 9 / 9 / 9 of 10 | 9 / 9 / 7 of 10 |

- **Lines: done.** With ACROSS no more lines die out than in the control (1 against 1, the same seed, before any trip), and ACROSS lines now end with more grazers than the control's.
- **The ford is still not learned:** 0 of 10, before and after. The rule does not move that measurement.
- **The trip got worse:** a knower's trip now has the control's directness (0.60 against 0.58) and is no faster. A plausible cause: a grazer now starts the trip where it got fed, not from its camp, and the fewer fed grazers make fewer trips. [Issue 1138](https://github.com/SMB-M87/Kinetra-Lab/issues/1138) measures trips before and after the camp knows a ford (rule 2), and asks where a trip starts.
- The control is identical before and after, as it must be: the rule only acts when a grazer knows ACROSS.
- **Open for the version:** should the bar be lower, say the energy a grazer works at (`birth_energy × mass × 0.65`), so that fed grazers cross more often and ACROSS keeps its better trip? Pull request 1139 took the stricter bar, because the measurement asked first for no lost lines.

To measure a build against another, copy each build's `kinetra_evo` aside and pass it to `observe_seeds.py --program`, and leave the sources alone while the Release build runs.

## The v0.3.0 batch

**Why a batch.** Every step of v0.3.0 added an option (a brain with memory, bodies that push, energy that flows, genes that drift, two ways to teach) and put off the question "should this be the default?" until one measurement could ask them all under the same conditions. The batch ([issue 644](https://github.com/SMB-M87/Kinetra-Lab/issues/644), measured on 2026-12-09) flips one option at a time against today's release world, then the chosen flips together, and a threshold written down beforehand decides each default ([pull request 693](https://github.com/SMB-M87/Kinetra-Lab/pull/693)).

```mermaid
flowchart LR
    C["release world<br/>--graduates --habitat open --settle<br/>8 seeds × 2 h, ± hunters"] --> B1[mind?] & B3[body?] & B4[flow?] & B5[drifting genes?] & A[school options?]
    B1 -->|no| K1[reflex stays]
    B3 -->|yes| K3[body becomes default]
    B4 -->|not yet| K4[pieces stays]
    B5 -->|too costly| K5[drift stays off]
    A -->|no| K6[cells, boids stay off]
    K3 & K4 --> W6["W6: the flips together"]
```

*Takeaway:* of five candidate defaults, only bodies change the release world; the others stay options, each for a measured reason.

How to read the numbers: each run is eight seeds of two simulated hours. "g" is Hedges' g of a run against its control (below −0.5 a clear loss), and "on 3 of 8" counts the seeds on which the run beat the control on the same seed. At two hours one tribe holds the world on almost every seed, so the census counts grazers, meals and catches rather than tribes. Every reproducer below is a file in [`tools/evo_observe/examples/v0_3_0/`](Tools-evo_observe-examples-v0_3_0), run with `experiments.py` against `control.json` or `control-h.json` (with `--hunters demo`).

### Minds

**A mind does not beat a reflex brain yet.** A mind has memory (units with a time constant τ) and attention; a reflex brain answers only what it senses now. The extra genes could let evolution find more, but in two hours they cost more than they find. The stored graduates converted to minds held fewer grazers (100 against 109, g −0.71; meals better on 2 of 8 seeds), and so did pupils that the labs' schools taught as minds with attention (69 against 89 with hunters, g −0.59). So the default stays `reflex`, and the schools are held as reflex brains.

**Reward helps a mind, but not enough to count.** Rewarding a mind for food, children and fire (`--reward`) raised its grazers at every rate, best at 0.03 (97 against 59 without reward, g +1.03), but its meals rose on only 4 of 8 seeds, one short of the threshold. With reflex the default there is nothing for a reward to act on, so the release world runs without it.

Reproducers: `b1-mind.json`, `b1-mind-h.json`, `b1s-reflex.json` against `b1s-mind.json` and `b1s-mind-r.json`, `b2-reward.json` (a sweep of 0 to 0.3).

### Bodies

**Bodies that push cost little and keep the school's worth.** Under `--movement body` a creature's push moves a mass that drags and collides, where `glide` moves it as it wants. Grazers stay within 3% (106 against 109, g −0.24), and the school still pays: a Demo pupil beat its unschooled ancestor in 22 of 24 duels under bodies, against 24 of 24 under glide; under bodies some ancestors live on (12 on average against none). Bodies eat 8% less a second on every seed but bear more children (on 6 of 8). So `body` becomes the default (with the user, 2026-12-09); #713 made it the default, held the schools again and founded the release world anew.

**The hunters pay for it.** With hunters, bodies cut the catches by a third (517 against 819), and the grazers gain (116, g +1.18).

Reproducers: `b3-body.json`, `w6-body-h.json` against `control-h.json`. The duels: `kinetra_evo --school demo --seed N --seconds 1 --code` against `--unschooled --seed N --seconds 1 --code`, then `--duel G U --seed S --seconds 120 --movement body` for N 1–8 and S 11–13.

### Flow

**Flow balances its books but loses the fire.** Under `--ecology flow` food is fruit that plants grow from the light, and energy is conserved through every level. It passes the thresholds on grazers (103 against 109, −6%), tribes and crafts, and its fruit is within 20% of the food that `pieces` offers (the grazers alone take in 12.0 of the 14 a second). But it changes the story the release tells: after two hours **8% of the living know fire against 75%**, and with hunters the catches fall by **74%** (211 against 819), 84% with bodies as well.

**The levels lose almost everything between them.** Grazers take in 0.41% of the light, and hunters 0.13% of what the grazers took in, two orders below Lindeman's ~10% between levels in real ecosystems. Nothing in the rules aims at that figure, so it is a finding, and it explains why the hunters sit at the rescue floor of two. So `pieces` stays the default and `flow` an option (with the user, 2026-12-09); calibrating flow so that fire, hunters and settling hold is v0.4.0.

Reproducers: `b4-flow.json`, `b4-flow-h.json`, `w6-body-flow.json`, `w6-body-flow-h.json`; the efficiencies are in each run's `flows.jsonl`.

### Genes

**Let the body genes drift and every body shrinks.** With `--body-drift 0.2 --temperament-drift 0.1 --evolve-mutation` the mean size falls from 1 to 0.56, near the floor of 0.5, on every seed, with no split within a tribe (the largest spread is 0.07). Kleiber's law makes a small body cheap, and nothing in this world pays for a big one. Small bodies eat more often, and the population triples (320 against 109 grazers).

**Evolution turns its own mutation down.** The mutation-strength factor falls to 0.22 (95% CI 0.20–0.24), with and without hunters: lines that copy themselves faithfully win. Curiosity rises (0.37–0.39 from 0.25) and sociability falls without hunters (0.74) but not with them (0.97). Boldness moves within its wide interval, so "boldness pays against hunters" is not shown.

A tripled world costs 3.2 times the wall time, above the plan's 2, and a world of floor-sized bodies shows less. So the drift stays off in the release world until a cost pays for size (v0.4.0).

Two hours with the genes drifting, the mean of 8 seeds against today (today = 1):

| Quantity | Against today |
| --- | ---: |
| grazers | 2.94 |
| size | 0.56 |
| mutation strength | 0.22 |
| sociability | 0.74 |
| curiosity | 1.48 |

Reproducers: `b5-drift.json`, `b5-drift-h.json`.

### School

**Two ways to teach more lose to the plain lesson.** The matrix of variations (`--school-cells 3`) and Reynolds' flocks as a teacher (`--school-boids`) both make pupils worse on the exam of unseen seeds (`--school-exam 8`: cells +3.0% error for Demo and +5.4% for i4sim, boids +2.4% for Demo) and lose head-to-head against today's pupils (cells: Dotio 3 and i4sim 7 of 16 duels; boids 2 of 16). Both stay off.

**The curriculum by subject stays, and the holding counts the wrong thing.** Today's pupils, taught by subject, beat those of the old curriculum head-to-head in 21 duels to 18 (9 level) and forage 63% better. In a holding the old graduates win more duels against their own pupils (189 against 176 of 192), but only because those pupils are weaker; the graduates of both eat the same. A holding's wins measure the step from pupil to graduate, not the graduate. The one regression is Dotio (1 of 16 head-to-head).

Reproducers: `kinetra_evo --school-exam 8 --seed N [--school-cells 3 | --school-boids]` for N 1–8; the holdings `kinetra_evo --hold-school F --habitat H --seed 11 --classes 8 [option]` for the four habitats.

## The crafts

**What the crafts are worth.** Measured on 2026-12-05 with the program on seeds 1 to 8, fifteen minutes each, counted every half minute from the fifth, with every line as diligent as the founders (`--drift 0`) and the ladder up to the wheel, which was all of it then. Grazers are given from the lowest seed to the highest, with the mean of the eight:

| Run | Grazers without hunters | Grazers with `--hunters demo` | Caught in a run with hunters |
| --- | --- | --- | --- |
| No `--settle` | 103 to 119 (112) | 48 to 63 (56) | 2,164 to 2,695 (2,434) |
| `--settle --crafts 1`: fire | 101 to 124 (112) | 65 to 99 (82) | 1,291 to 2,440 (1,818) |
| `--settle --crafts 2`: and huts | 110 to 119 (115) | 68 to 103 (86) | 1,254 to 2,431 (1,728) |
| `--settle --crafts 3`: and fields | 116 to 138 (126) | 56 to 98 (87) | 1,125 to 2,242 (1,761) |
| `--settle --crafts 4`: and carts | 118 to 137 (127) | 56 to 103 (89) | 1,076 to 2,272 (1,726) |

- **Fire is found in every run**, after 36 to 113 seconds without hunters and 38 to 254 with them, and at the end every living grazer knew it. A run ended with two to eight camps. In 63 of the 64 settling runs every camp's fire burned at the end.
- **Fire is what pays against hunters.** With fire alone a meadow with hunters held more grazers on every one of the eight seeds, almost half more on average, and fewer were caught on every seed, a quarter fewer on average.
- **Fields feed more grazers.** Without hunters a world with fields held a tenth more grazers than one with fire and huts, and more on every one of the eight seeds. With hunters the mean barely moves over the whole count; from the tenth minute, when most runs had their fields, it is 94 against 89.
- **Huts and carts add little that a census shows.** The means rise by a few grazers, inside the spread between seeds. With hunters a world with huts held more grazers than one with fire alone on six of the eight seeds, and fewer were caught on five.
- **The ladder is climbed in every run without hunters**: building after 87 to 199 seconds, farming after 102 to 434 and the wheel after 121 to 594, from 4 to 8 finds in 17 to 88 tries. At the end every grazer knew all four crafts, and every camp had its three huts and its field. With hunters building was found in all eight runs, and farming and the wheel in seven. On seed 2 the hunters kept the grazers near fifty, twenty founders had to walk in, and the run ended with fire and huts only.
- Controls from a scratch program that links the lab's libraries, on the same seeds and counted every second: grazers that carry but never find fire (a chance of zero) numbered 106 without hunters and 61 with them, so the gain is the fire's and not the carrying's. Lines that knew fire from the start numbered 82 with hunters, as many as lines that had to find it. Lines that knew all four crafts from the start numbered 125 without hunters and 101 with them, against 89 for lines that had to find them: with hunters about, what the later crafts are worth depends on how early they are found.

```sh
kinetra_evo --seed 1 --seconds 900 --hunters demo                      # a census without camps
kinetra_evo --seed 1 --seconds 900 --hunters demo --settle --drift 0 --crafts 1  # the same seed with camps and fire
kinetra_evo --seed 1 --seconds 900 --hunters demo --settle --drift 0 --crafts 4  # and with huts, fields and carts
```

## Industry

**What industry is worth.** Measured on 2026-12-05 on seeds 1 to 8 with a scratch program that links the lab's libraries, counted every second. First with lines that know every craft of their world from the start and are all as diligent as their founders, fifteen minutes, counted from the fifth; then with lines that find the crafts themselves and whose diligence evolves, as the program's default is, thirty minutes, counted from the tenth. Grazers are the mean of the eight seeds, with the lowest and the highest:

| World | Knowing from the start: without hunters | With `--hunters demo` | Finding it themselves: without hunters | With `--hunters demo` |
| --- | --- | --- | --- | --- |
| `--crafts 4`: up to the wheel | 125 (114 to 135) | 101 (79 to 119) | 133 (114 to 153) | 85 (74 to 113) |
| `--crafts 5`: and a kiln, which has no use yet | 122 (108 to 134) | 102 (79 to 118) | not measured | not measured |
| `--crafts 6`: and an engine | 127 (108 to 141) | 107 (90 to 122) | 133 (118 to 150) | 93 (77 to 120) |

- **Industry moves food from the meadow to the fields.** With lines that knew it from the start, the fields ripened 1,901 pieces in a run without hunters where they ripened 1,133 without engines, and smoke cost the meadow 1,266 pieces, of some 13,000 eaten in a run. With hunters the fields ripened 1,713 against 1,175, and 863 pieces were lost.
- **It does not feed more grazers than a census can tell.** The means rise by two grazers without hunters and by five with them, inside the spread between seeds: more grazers on four of the eight seeds without hunters and on five with them.
- **With hunters it may help, and the count is too small to say.** Lines that found the crafts themselves numbered 93 with the whole ladder against 85 up to the wheel, more on six of the eight seeds, with 3,468 caught against 3,889. A field's food lies in the light of the fire, where no hunter catches the grazer that eats it. Eight seeds do not settle it.
- **The engine is reached in every run**, with and without hunters: smelting after 259 to 616 seconds without hunters and 366 to 1,247 with them, the engine after 373 to 791 and 380 to 1,600.
- **A kiln alone costs a little**: it smokes while it fills its store and then stands still, and the means do not move.
- **Diligence fell further.** Without hunters and with the whole ladder, every one of the eight runs ended with a mean diligence of 0.06 to 0.14; up to the wheel, two of the eight stayed at 0.8 or higher. With hunters there was no such difference (0.10 to 0.73 against 0.04 to 0.55).

**When a mine opens.** Measured on 2026-12-11 for [issue 806](https://github.com/SMB-M87/Kinetra-Lab/issues/806), on seeds 1 to 16 of `--settle` for 30 simulated minutes in a Release build: the share of seeds whose tribe opens a mine, and the median of the first engine.

| Build | Mines within 30 minutes | First engine, median |
| --- | --- | --- |
| v0.2.0 | 7 of 16 | 687 s |
| After [#653](https://github.com/SMB-M87/Kinetra-Lab/issues/653)'s bodies that part (dd258f1) | 8 of 16 | 673 s |
| After [#633](https://github.com/SMB-M87/Kinetra-Lab/issues/633)'s curriculum (f893266) | 4 of 16 | 679 s |
| After [#713](https://github.com/SMB-M87/Kinetra-Lab/issues/713)'s bodies by default (b052389) | 5 of 16 | 920 s |
| A mine keeps no metal back (#806) | 10 of 16 | 920 s |

- **The curriculum starved the camps of metal.** Founders taught every subject gather a fifth less, and the camps smelted 145 pieces of metal in a run where they had smelted 259. A camp with an engine then seldom held the three pieces the old rule asked before it opened a mine, so the mine went missing while the engine came as early as before.
- **Bodies by default slow every craft after the hut**: the first engine comes some four minutes later, and `--movement glide` gives back the gliders' times to the second.
- **A mine that takes its last two pieces** opens on 10 of the 16 seeds, seed 1's at 1344 s; its stone feeds the kiln, which makes the engine's metal again. [settling-mines.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/evo_observe/examples/settling-mines.json) measures it again: `crafts` is 6.3 (5.5 to 7.1), the ladder's seventh rung being mining.

```sh
kinetra_evo --seed 1 --seconds 1800 --hunters demo --settle             # the whole ladder
kinetra_evo --seed 1 --seconds 1800 --hunters demo --settle --crafts 4  # the same seed without a kiln or an engine
```

## Diligence

**Whether work pays.** Measured on 2026-12-05 with the program on seeds 1 to 8, thirty minutes each with the ladder up to the wheel (`--crafts 4`, all of it then), counted every half minute from the fifth. Grazers are the mean of the eight seeds, without hunters and with `--hunters demo`; diligence is the mean of the living at the end, from the lowest seed to the highest:

| Founders' diligence | Grazers when it is fixed (`--drift 0`) | Grazers when it evolves | Diligence after thirty minutes, without hunters | With hunters |
| --- | --- | --- | --- | --- |
| 0.3 | 130 and 78 | 122 and 71 | 0.05 to 0.10 (0.08) | 0.06 to 0.38 (0.18) |
| 0.675 | 135 and 101 | 131 and 84 | 0.07 to 0.85 (0.34) | 0.04 to 0.55 (0.23) |
| 0.95 | 131 and 110 | 131 and 98 | 0.09 to 0.80 (0.44) | 0.26 to 0.80 (0.50) |

- **Work pays the tribe.** With hunters and a fixed diligence, a meadow of diligent grazers held 110 of them and a meadow of lazy ones 78, more on seven of the eight seeds, with half as many caught (2,343 against 4,350). Without hunters it makes no difference that a census shows.
- **Work does not pay the worker.** When diligence evolves it falls, from every start: 45 of the 48 runs ended below the diligence of their founders. A fire keeps hunters off every grazer in its light and a field feeds whoever comes to eat, so a grazer that leaves the carrying to others has the same shelter and food and more time to eat.
- **And the meadow pays for it.** With hunters, lines that started at 0.675 and grew lazier numbered 84 where the same lines held to 0.675 numbered 101, fewer on seven of the eight seeds, and at the end 35 of their 48 camps had a fire burning, against 53 of 53.
- This is what evolution shows here: a tribe is better off when all work, and inside a tribe the one that works less has more children. Nothing in the rules says so.

```sh
kinetra_evo --seed 1 --seconds 1800 --hunters demo --settle --crafts 4                   # diligence evolves from 0.675
kinetra_evo --seed 1 --seconds 1800 --hunters demo --settle --crafts 4 --drift 0         # the same lines, all as diligent as their founders
kinetra_evo --seed 1 --seconds 1800 --hunters demo --settle --crafts 4 --diligence 0.95  # from diligent founders
```

## Stone tools

In the controlled site-choice test, feedback increased useful choices on all four seeds. In three pairs of 75-second Demo runs (seeds 1, 2 and 7), useful placements were 6 of 11 with experience enabled and 8 of 16 with it off. Opening was faster on seed 1 and slower on seeds 2 and 7. These runs include movement exploration as well as site learning.

## Speed

How fast a tick runs against the population, measured on 2026-12-09 with `kinetra_evo --speed-table` (seed 1, 20 simulated seconds per row, one thread of a cloud machine, Release build), with bodies: the build of `main` before [#649](https://github.com/SMB-M87/Kinetra-Lab/issues/649)'s speed step against the build after, one after the other on the same machine. *x real time* is simulated seconds per second of wall time. This is the latest measurement; the older ones, before the index of places and before bodies, are in the [speed history](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-evo-speed).

| World | Creatures | Before: x real time | After: ticks/s | After: ms/tick | After: x real time |
| --- | ---: | ---: | ---: | ---: | ---: |
| meadow | 100 | 329 | 31,077 | 0.032 | 518 |
| meadow | 300 | 84 | 8,601 | 0.116 | 143 |
| meadow | 1,000 | 22.4 | 2,170 | 0.461 | 36.2 |
| meadow | 3,000 | 6.2 | 605 | 1.654 | 10.1 |
| open, settling | 100 | 356 | 34,015 | 0.029 | 567 |
| open, settling | 300 | 86 | 9,223 | 0.108 | 154 |
| open, settling | 1,000 | 20.6 | 2,159 | 0.463 | 36.0 |
| open, settling | 3,000 | 5.3 | 538 | 1.858 | 9.0 |

Ten simulated minutes of the world of the release took 2.3 s before and 1.04 s after, with the same census. Eight seeds by two settings (the release's world and the same without drift) over two simulated hours took 235 s on four cores through `tools/evo_observe/experiments.py`, under the five minutes the issue asked for; a run took 14 to 89 s, by how many creatures its seed fed. The 50 times real time at 1,000 creatures is not reached: 36 times. What a tick spends is now spread out: at a decision, sensing about a third of all (the senses themselves, the attractor's lookup of food and work, the brains), and parting the bodies about a fifth; no single cost is larger than a tenth. The savings that are left change what a creature senses or how bodies part, and with that every recorded result ([decisions](Evo-decisions)).

As [In short](#in-short) says, most other measurements on this page were made before creatures had bodies.
