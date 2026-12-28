# What fire, fields and engines are worth in Evo

In a settling world creatures light fires, build huts, sow fields and in the end smelt metal. All of that takes time in which they do not eat. Is it worth it? Fire is, by a wide margin, as soon as there are hunters. Fields help a little, and industry about breaks even. And work turns out to pay the tribe but not the one who does it.

## Table of contents

- [The crafts](#the-crafts)
- [Industry](#industry)
- [When a mine opens](#when-a-mine-opens)
- [Diligence](#diligence)

[Evo: findings](Evo-findings) · [Documentation index](Home)

Except for the mines, these runs were made before creatures had bodies. Bodies [slow every craft after the hut](#when-a-mine-opens). How the crafts work is in [settling](Evo-settling).

## The crafts

*What is each craft worth?* On 2026-12-05, seeds 1 to 8 ran for fifteen minutes, counted from the fifth. Each row ends the ladder of crafts one step later. The numbers are means of the eight seeds; `--drift 0` kept every line equally willing to work.

| World | Grazers, no hunters | Grazers, with hunters | Caught by hunters |
| --- | ---: | ---: | ---: |
| No settling | 112 | 56 | 2,434 |
| Fire | 112 | 82 | 1,818 |
| and huts | 115 | 86 | 1,728 |
| and fields | 126 | 87 | 1,761 |
| and carts | 127 | 89 | 1,726 |

**Fire pays against hunters.** A meadow with hunters held almost half more grazers, on every one of the eight seeds, and a quarter fewer were caught. A hunter does not enter a fire's light. It is the fire that does this and not the walking around with wood: creatures that carried but never found fire numbered 61.

**Fire is always found**, after 36 to 113 seconds without hunters and 38 to 254 with them. At the end every living grazer knew it, and in 63 of the 64 settling runs every camp's fire burned.

**Fields feed a tenth more**, on every seed without hunters. With hunters the difference is small: 94 against 89 from the tenth minute on.

**Huts and carts hardly show.** They add a few grazers, less than the seeds differ among themselves.

**Without hunters every run climbed the whole ladder**: huts after 87 to 199 seconds, fields after 102 to 434, the wheel after 121 to 594. With hunters seven of the eight did. On seed 2 the hunters kept the grazers near fifty, new founders had to walk in, and the run ended with fire and huts.

How early a craft is found matters when there are hunters. Lines that knew all four from the start numbered 101 with hunters, against 89 for lines that had to find them. For fire alone it made no difference, because it is found so soon.

```sh
kinetra_evo --seed 1 --seconds 900 --hunters demo                                # without camps
kinetra_evo --seed 1 --seconds 900 --hunters demo --settle --drift 0 --crafts 1  # with fire
kinetra_evo --seed 1 --seconds 900 --hunters demo --settle --drift 0 --crafts 4  # up to the wheel
```

## Industry

*Does an engine feed more creatures?* A kiln makes metal, and its smoke stops food from growing around it. An engine sows and ripens a field. The world was measured twice on seeds 1 to 8 (2026-12-05): with lines that knew every craft from the start, fifteen minutes, and with lines that had to find them, thirty minutes. Means of grazers:

| World | Known, no hunters | Known, hunters | Found, no hunters | Found, hunters |
| --- | ---: | ---: | ---: | ---: |
| Up to the wheel | 125 | 101 | 133 | 85 |
| and a kiln | 122 | 102 | — | — |
| and an engine | 127 | 107 | 133 | 93 |

**It moves food from the meadow to the fields.** Lines that knew industry ripened 1,901 pieces on their fields in a run without hunters, against 1,133 without engines. Smoke cost the meadow 1,266 pieces, of some 13,000 eaten.

**It does not clearly feed more grazers.** The means rise by at most eight, inside the spread between seeds. With hunters it may help: lines that found the crafts had more grazers on six of eight seeds. Food on a field lies in the light of the fire, where no hunter comes. Eight seeds are too few to settle it.

**Every run reaches it.** The engine came after 373 to 791 seconds without hunters and 380 to 1,600 with them.

**It makes creatures lazier.** Without hunters, each of the eight runs with engines ended with a diligence between 0.06 and 0.14. Up to the wheel, two of the eight stayed at 0.8 or higher.

## When a mine opens

*Why did the mines disappear?* A mine costs two pieces of metal and gives a camp its own stone. On 2026-12-11, five successive builds ran seeds 1 to 16 for 30 simulated minutes. The table shows the start, the low point and the repair:

| Build | Seeds with a mine | First engine, median |
| --- | ---: | ---: |
| Version 0.2.0 | 7 of 16 | 687 s |
| Before the repair | 5 of 16 | 920 s |
| After it | 10 of 16 | 920 s |

**The new school had starved the camps of metal.** Founders taught by a broader curriculum gathered a fifth less, and the camps smelted 145 pieces of metal in a run instead of 259. The rule said a camp must hold *three* pieces before it opens a mine, one to spare for its engine. Camps with an engine seldom got there. Now a camp spends its last two.

**Bodies slow every craft after the hut.** They bring the first engine some four minutes later. With `--movement glide` the old times come back to the second.

[settling-mines.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/evo_observe/examples/settling-mines.json) measures it again. It gave 6.3 crafts on average (95% interval 5.5 to 7.1); mining is the seventh.

## Diligence

*Does work pay?* Diligence decides from which energy a grazer starts to work. On 2026-12-05, seeds 1 to 8 ran for thirty minutes with crafts up to the wheel, once with diligence fixed and once evolving:

| Founders' diligence | Grazers with hunters, fixed | Grazers with hunters, evolving | Their mean diligence at the end |
| --- | ---: | ---: | ---: |
| 0.3 | 78 | 71 | 0.18 |
| 0.675 | 101 | 84 | 0.23 |
| 0.95 | 110 | 98 | 0.50 |

**Work pays the tribe.** With hunters, diligent grazers kept 110 alive and lazy ones 78, with half as many caught (2,343 against 4,350). Without hunters a census shows no difference.

**Work does not pay the worker.** As soon as diligence evolves, it falls from every start: 45 of the 48 runs ended below their founders. A fire protects everyone in its light, and a field feeds whoever comes to eat. A grazer that leaves the carrying to others has the same shelter, the same food and more time to eat, so it has more children.

**And the whole meadow pays for that.** Lines that started at 0.675 and grew lazier numbered 84, against 101 for the same lines held at that value. At the end 35 of their 48 camps had a burning fire, against 53 of 53.

**Two parents do not change it.** In a later measurement of two hours, grazers could choose a mate and look after each other, and diligence still fell in every run. [Does choosing a mate make them work?](Evo-findings-bonds)

Nothing in the rules says any of this. It is what economists call the free-rider problem, and here it appeared by itself.

```sh
kinetra_evo --seed 1 --seconds 1800 --hunters demo --settle --crafts 4             # diligence evolves from 0.675
kinetra_evo --seed 1 --seconds 1800 --hunters demo --settle --crafts 4 --drift 0   # it stays there
```
