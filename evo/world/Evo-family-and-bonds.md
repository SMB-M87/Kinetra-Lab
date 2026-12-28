# Family and bonds between Evo's creatures

Follow one creature for a while and you may wonder who the others around it are. Is that one its child, or a stranger that happens to eat at the same spot? Evo can tell you about family in every world. With one option its grazers also get to know the others they live beside. Two that know each other well have a bond. They can [have a child together](Evo-family-and-bonds-parents) and, if you ask for it, [look after each other](Evo-family-and-bonds-acts). This page tells how that grows and fades, how you see it, and what the code promises.

## Table of contents

- [Family and others](#family-and-others)
- [From stranger to bond](#from-stranger-to-bond)
- [Six places](#six-places)
- [Seeing it in LAB](#seeing-it-in-lab)
- [Why it works this way](#why-it-works-this-way)
- [What always holds](#what-always-holds)
- [In the code](#in-the-code)

[The life of a creature](Evo-creature) · [Evo](Evo) · [Documentation index](Home)

Subpages: [A child of two parents](Evo-family-and-bonds-parents) · [Looking after each other](Evo-family-and-bonds-acts)

## Family and others

**Family** is known from birth: a parent, a child, and brothers and sisters, who share a parent. Every world knows it, and nothing has to be learned.

**Everyone else** is a stranger until the two have spent time together. That happens only in a world with `--bonds`, which is off by default:

```sh
kinetra_evo --graduates --bonds --seed 7
```

It goes with every habitat, and with [plants under a star](Evo-bodies-and-ecology-plants) too. A stored world can gain it and then keeps it: there is no option that takes it away. Tribes play no part, so a grazer may know somebody from another one. Hunters have family but know nobody, and nobody gets to know them.

**What a bond is good for** is first of all a child. Two grazers with a bond that have both eaten enough can [have one together](Evo-family-and-bonds-parents), unless you add `--asexual`. With `--acts` they also [stay near each other, share food and call](Evo-family-and-bonds-acts). Without it a bond changes neither where a creature goes nor what it eats.

## From stranger to bond

Two grazers from different families eat side by side. After one second each knows the other a little. After about ten seconds they have a bond. Then one walks off, and slowly they forget each other.

```mermaid
stateDiagram-v2
    [*] --> Stranger
    Stranger --> Acquaintance: a second near each other
    Acquaintance --> Bond: half or more, both ways
    Bond --> Acquaintance: too long apart
    Acquaintance --> Stranger: faded to nothing
```

*Takeaway:* being together makes a bond, and being apart undoes it five times more slowly.

How well one creature knows another is its *familiarity*, from 0 to 1. Once a second it changes:

| In that second | Familiarity |
| --- | ---: |
| They were within 3 units of each other | + 0.05 |
| and both in the light of the same fire | + 0.05 more |
| and both had eaten since the second before | + 0.10 more |
| They were farther apart | − 0.01 |

A shared meal does not ask *what* they ate. Two pieces of food will do, or a [carcass](Evo-carcasses-and-growth); what counts is that both ate and are near.

A creature gets to know those it [likes](Evo-family-and-bonds-parents#a-taste-for-others) up to twice as fast, and those it dislikes down to half as fast. Founders have no such taste yet.

Each keeps its own familiarity with the other, and the two can differ. A *bond* needs 0.5 or more on both sides. One that has grown to the full 1 lasts 50 seconds apart, in a life of 90.

## Six places

A grazer knows at most six others at a time. Family takes none of those places. In a crowd the nearest strangers come first.

When all six are taken and a stranger comes near, the one it knows least makes room. Two kinds are safe: whoever is near at that moment, and whoever it has a bond with. So a friend behind a rock is not pushed out by a passer-by. But one that it knows well and that does *not* know it back is no bond, and can make room. Whoever dies is forgotten at once.

## Seeing it in LAB

Follow a creature in [LAB](Evo-playing#two-views-play-and-lab). Lines run from it to those it belongs with:

- **Gold** to its living parents and children, in every world.
- **Pink** to those it knows, only with `--bonds`. The line swells as they grow familiar and is thickest for a bond. It stays while the other is far away, until the two forget each other.

The panel puts names to the lines. A press on a name goes to that creature.

| Row | What it says | In |
| --- | --- | --- |
| PARTNER | The one it has its strongest bond with, of equals the nearest, and that one's tribe | `--bonds`, grazers |
| PARENTS | Whom it was born from, one or two; GONE when that one died | Every world |
| CHILDREN | Those alive; `+2` means two more than fit | Every world |
| KNOWS | How many of its six places are taken | `--bonds`, grazers |

Where a name does not fit, the row shows a number, or cuts the name with a dot. In a window that is both low and very narrow the rows are left out.

**`BONDS`** in the SEE row, only in a world with `--bonds`, draws these lines for everybody at once; those of the creature you follow stay brighter. When FAMILY is lit as well, that layer draws the family lines. All of them [fade with the creatures](Evo-window-zoom#three-distances) when you zoom out.

A run without a window counts the bonds at the end. After a minute the world above, on seed 7, says `Bonds: 130 between the living`.

## Why it works this way

- **Ten seconds for a bond,** so that a viewer can see one come about. The numbers were chosen before anything was measured.
- **Both sides must know each other,** or a creature could be somebody's partner without knowing it.
- **Family is kept apart.** A large family would otherwise fill all six places, and no stranger would ever get in. That is also why family is never PARTNER.
- **Off by default,** like [everything new](Evo-decisions#the-choices-that-shape-everything).

## What always holds

- **Bonds by themselves only watch.** With `--bonds --asexual`, and without `--acts`, a world lives the same life, tick for tick, as its twin without bonds. What [two parents](Evo-family-and-bonds-parents#what-always-holds) and [the acts](Evo-family-and-bonds-acts#what-always-holds) change is on their own pages. Without `--bonds` a world also writes the same file as ever.
- **A stored world goes on as itself.** Its [file](Evo-reference-files-versions#bonds-parents-and-acts) holds who knows whom and how well, and the numbers of the table above. A file that lists a hunter or a relative as an acquaintance is refused.
- **The dead are known to nobody** after the next round.
- **The round cannot be switched off** in the [debug menu](Evo-reference-control#switching-a-system-off). It needs a whole number of ticks in a second.

## In the code

- **The rule** is `World::meet()` in [bonds.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/bonds.cpp), run once a second by the system GET TO KNOW, after births and deaths. `remember()` there holds the rule of the six places, and `BondSettings` in [bonds.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/bonds.h) the numbers.
- **Who is what to whom** comes from [relations.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/relations.h), without a window. `relations_of()` fills the rows and `links_shown()` the lines. `kin()` is the one place that says who is family. `bonded()` looks only at familiarity, so a rule that is meant for friends *and* family asks for both.
- **A new way to eat** must set `Creature::ate` when bonds are on, or that meal is never shared. `meet()` clears it. Carcasses are eaten after the round, so such a meal counts a second later.
- **The tests** are in [bonds_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/bonds_tests.cpp), a small world for each rule. The rows and lines are tried with the [window](Evo-tests-window).
