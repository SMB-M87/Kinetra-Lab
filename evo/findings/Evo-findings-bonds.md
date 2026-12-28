# Does choosing a mate make Evo's creatures work?

Evo's grazers grow lazier over the generations, because work feeds the whole tribe and not the one who does it. The hope was that choosing a mate would change that: if hardworking ones are liked, they get more children. It did not happen. In every world that was measured the creatures ended lazier than they began. This page shows how it was tested, what came out, and what that does not prove.

## Table of contents

- [The answer](#the-answer)
- [How it was measured](#how-it-was-measured)
- [Diligence over two hours](#diligence-over-two-hours)
- [The comparisons](#the-comparisons)
- [Why this does not blame the choice](#why-this-does-not-blame-the-choice)
- [Seen afterwards](#seen-afterwards)
- [Measure it again](#measure-it-again)

[Evo: findings](Evo-findings) · [Documentation index](Home)

## The answer

- **Diligence does not last.** Founders have 0.675. After two hours no run was above 0.49, with or without bonds.
- **With two parents it falls further than with one,** on all eight seeds. But those two worlds differ in more than the choice of a mate, so this does not show that choosing is to blame.
- **No act is shown to help.** Staying near, sharing food and calling to a friend did not keep diligence up either.
- **No world is shown to hold more grazers** than another.

Bonds and acts are off unless you ask for them. This page does not settle whether that should change.

## How it was measured

Two simulated hours on seeds 1 to 8, on 2026-12-28: the [four schools' graduates](Evo-schools-and-duels#the-stored-schools) in one meadow, with [hunters](Evo-findings-calls) and with [camps](Evo-settling) up to the wheel. A child's diligence differs from its parent's by a random step of 0.05. The worlds differ only in how grazers have children and what they [do for each other](Evo-family-and-bonds-acts):

| World | Options added | What is different |
| --- | --- | --- |
| `none` | | One parent, no bonds |
| `one-parent` | `--bonds --asexual` | They know each other, and nothing follows from it |
| `two-parents` | `--bonds` | Two with a bond can [have a child](Evo-family-and-bonds-parents) |
| `near` | `--bonds --acts near` | and a fed one returns to its partner |
| `share` | `--bonds --acts share` | and gives food to the hungry it is close to |
| `call` | `--bonds --acts call` | and calls to a friend that is away |
| `all` | `--bonds --acts all` | all three |

The questions and the rule for an answer were written down before the run. The measure is the mean diligence of all living grazers at the end. Two worlds are compared seed by seed:

- **All eight seeds the same way** is a difference.
- **Seven of eight** is a hint, to be tested on fresh seeds before anybody builds on it. With ten comparisons, chance alone gives at least one such hint about every other time.
- **Fewer** means that this measurement shows no difference. A small one could still be there.

`none` and `one-parent` had to be the same life, and they were, on every seed. So the measurement is sound, and the tables below give them one row.

## Diligence over two hours

Means of the eight seeds. The last column is the lowest and the highest seed at the end.

| World | 10 minutes | 30 minutes | 1 hour | 2 hours | Seeds at 2 hours |
| --- | ---: | ---: | ---: | ---: | ---: |
| One parent | 0.56 | 0.35 | 0.34 | 0.377 | 0.27–0.48 |
| Two parents | 0.69 | 0.41 | 0.17 | 0.148 | 0.08–0.22 |
| and `near` | 0.61 | 0.38 | 0.15 | 0.100 | 0.06–0.19 |
| and `share` | 0.61 | 0.31 | 0.15 | 0.147 | 0.08–0.32 |
| and `call` | 0.65 | 0.39 | 0.09 | 0.104 | 0.07–0.17 |
| and `all` | 0.65 | 0.19 | 0.11 | 0.109 | 0.07–0.25 |

**A short run would have misled.** After ten minutes several runs were above 0.675, and the worlds with two parents looked better than the one with one. At one hour it was the other way round.

## The comparisons

| Compared | Diligence lower on | Mean difference | Diligence | More grazers on |
| --- | ---: | ---: | --- | ---: |
| Two parents against one | 8 of 8 | −0.229 | **Lower** | 4 of 8 |
| `near` against two parents | 7 of 8 | −0.047 | A hint | 6 of 8 |
| `share` against two parents | 4 of 8 | 0.000 | Not shown | 5 of 8 |
| `call` against two parents | 7 of 8 | −0.043 | A hint | 3 of 8 |
| `all` against two parents | 6 of 8 | −0.039 | Not shown | 5 of 8 |

At the end 112 grazers lived with one parent and 115 with two; with the acts the means lay between 107 and 128. For the number of grazers no comparison gives even a hint.

**Whom do they feed?** A run with `share` counted 936 gifts to family and 2,137 to friends on average, a run with `all` 885 and 1,827. That does not say whom they prefer. The rule makes no difference between the two: the hungriest in reach gets the gift. And nobody recorded how many of each stood near.

## Why this does not blame the choice

Leaving out `--asexual` changes several things at once:

- **The bar.** A grazer alone splits at 4.9 units of energy instead of 4.
- **The price.** Of two parents each pays 1 unit, where one alone pays 2.
- **The mix.** The child gets each weight of its brain, and its diligence, from one of the two by the toss of a coin.
- **The choice.** Grazers inherit a [taste for others](Evo-family-and-bonds-parents#a-taste-for-others), which decides between several mates and how fast a bond grows.

Only one child in six had two parents, between 9% and 23% from seed to seed. The others came from one parent, so for them the higher bar was the direct difference. Which of the four lowers diligence has not been tested. It would take worlds that change one at a time, such as one parent with the higher bar, or two parents without a taste, and Evo has no option for those yet.

## Seen afterwards

These were not among the questions. Births, causes of death and the taste for diligence were looked at in all worlds once the result was known, and whoever looks at many things finds some that line up by chance. They are ideas to test on fresh seeds, not findings:

- **Fewer births and fewer catches with two parents.** On average 15,746 grazers were born in a run against 22,114 with one parent, and 8,112 were caught against 16,723. Both were lower on all eight seeds.
- **Fewer starved with `share`:** 258 in a run against 732 with two parents alone, also lower on all eight.
- **A taste for diligence with `all`.** At the end the living there liked diligent ones on average, on all eight seeds. In the other worlds with two parents the sign differed from seed to seed. Diligence itself was as low there as elsewhere.

One more limit: nearly every run ended with a single tribe, so a seed tells the story of one tribe. When hunters almost died out new ones walked in, as in every such world. In two runs grazers did too, within the first seven minutes.

## Measure it again

Start the workflow [*Evo acts*](Work-ci-housekeeping#measuring-evos-acts) with seeds `1-8` and `7200` seconds; its default is 1800. On your own computer, one world at a time, with the options of the table at the end:

```sh
cmake --preset headless
cmake --build --preset headless --target kinetra_evo
tools/evo_observe/observe_seeds.py --program build-headless/kinetra_evo --seeds 1-8 --seconds 7200 \
  --output /tmp/acts/two-parents -- --graduates --hunters demo --settle --crafts 4 --bonds
```

`census.txt` in each seed's folder gives the mean diligence, and [`tribes.jsonl`](Evo-reference-observed#the-files) has it minute by minute for each tribe.

**Where these figures come from.** The workflow ran on commit `50c4acac9`. Its recordings could not be downloaded, so the same 56 runs were repeated from that commit on another machine and counted there, by two scripts written apart from each other. The summary tables of both were equal: the living, the peaks, the generations, the crafts and the gifts. Those tables do not hold diligence, but the same seed gives the same world.
