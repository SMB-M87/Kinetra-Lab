# How Evo's creatures look after each other

A bond between two of Evo's grazers can be more than a line on the screen. With one more option a fed creature walks back to its partner, gives food to a hungry one it is close to, and calls to a friend that is too far away. Each of the three can be switched on alone, so that you can see what it does by itself. This page tells when a creature does what, how you see it, and what the code promises.

## Table of contents

- [Ada looks after Cy](#ada-looks-after-cy)
- [Staying near](#staying-near)
- [Sharing food](#sharing-food)
- [Calling](#calling)
- [Seeing it](#seeing-it)
- [Why it works this way](#why-it-works-this-way)
- [What always holds](#what-always-holds)
- [In the code](#in-the-code)

[Family and bonds](Evo-family-and-bonds) · [Evo](Evo) · [Documentation index](Home)

## Ada looks after Cy

Ada and Cy have a [bond](Evo-family-and-bonds#from-stranger-to-bond), but food has drawn them apart. Ada calls, and Cy hears her before any stranger. Once she has eaten enough she walks back to him. He has found nothing and is almost out of energy, so she gives him a meal. Then she looks for food again.

These are three *acts*, and they are off by default. `--acts` takes `near`, `share` and `call`, with commas between them, or `all`. It needs `--bonds`:

```sh
kinetra_evo --graduates --bonds --acts all --seed 7
kinetra_evo --graduates --bonds --acts near,call --seed 7
```

They work with one parent for each child (`--asexual`) as well as with two.

| Act | For whom | When |
| --- | --- | --- |
| `near` | Its partner | It has eaten enough and has no work |
| `share` | Family and everyone it has a bond with | It can spare some, and the other is hungry |
| `call` | Everyone it has a bond with | The other is out of reach but can hear it |

## Staying near

Food and work come first, or a couple would starve or stop building.

```mermaid
flowchart TD
    Fed{"Enough energy<br/>for a child?"} -->|no| Food["Look for food"]
    Fed -->|yes| Work{"Work for its camp?"}
    Work -->|yes| Camp["Do that work"]
    Work -->|no| Far{"Partner more than 3 units away,<br/>within hearing, way not blocked?"}
    Far -->|no| Food
    Far -->|yes| Walk["Go to its partner"]
    Walk --> Fed
```

*Takeaway:* a creature goes back only when nothing more urgent is left to do.

**Its partner** is the one it has its strongest bond with. Of bonds that are as strong the nearest counts, and then the one with the lowest number. Three units is also where a bond grows and where two can [have a child](Evo-family-and-bonds-parents).

**It knows where its partner is** as far as it hears, normally 12 units, and it does not matter whether the partner calls. A deaf creature knows it only as far as it sees, 6 units.

**It does not set out** when a wall, water or the closed gate lies on the straight line between the two. A ford is no obstacle, and neither is a rock, which it can walk around.

The partner takes the place of food as the goal that the creature [senses](Evo-creature#what-it-senses). Its own brain still does the steering, so one that ignores its goal does not arrive.

## Sharing food

Once a second, right after creatures got to know each other, whoever can spare energy gives some to a hungry one within 3 units.

- **Hungry** is less than half of what a newborn starts with: less than 1 unit for an ordinary body.
- **A giver** keeps at least what a newborn starts with, 2 units for an ordinary body.
- **A gift** is one meal at most, 1 unit, to one creature: the hungriest, and of equals the nearest.
- **Several givers** together never give more than the hungry one lacks to a newborn's energy. If they offer more, each gives the same share of its offer.

A gift goes by distance alone, also through a wall, just as a bond grows. Tribes do not matter. Hunters neither give nor get.

A gift is energy and not a meal. It does not make two [grow familiar faster](Evo-family-and-bonds#from-stranger-to-bond), it does not count as eaten, and a brain that [learns from reward](Evo-minds) gets none for it.

## Calling

A grazer calls as loudly as it can while somebody it has a bond with is more than 3 units away and near enough to hear it. It pays what every [call](Evo-habitats-night#calls) costs. Family without a bond is no reason to call. A mute one stays silent, and a caller does not know that its friend is deaf.

A creature hears only one call at a time, normally the loudest. With this act a call of family or a friend comes before that of any stranger, however loud. Among those the loudest counts.

What a listener does with it is left to its brain, as with every call.

## Seeing it

- **GOAL** in the [LAB](Evo-playing#two-views-play-and-lab) panel says *To its partner*, and the line in the world runs there.
- **The pale circle** of a [call](Evo-window#signs-above-a-creature) stands around a creature whose friend is away.
- **CALL**, the output of the [brain](Evo-window#a-brain-at-work), shows the call the creature really makes: full for a friend, and nothing for a mute one.
- **A gift** has no mark in the picture. A run without a window counts them at the end.

After a minute the world of seed 7 with `--acts all` says:

```text
Gifts: 36 to kin, 19.81 of energy, and 53 to others it has a bond with, 31.13
```

An [observed run](Evo-reference-observed#the-files) writes the gifts down minute by minute. One seed says little about an act: each act changes the whole course of a world, so another tribe may die out for no other reason. On eight seeds of two hours [none was shown to help](Evo-findings-bonds) diligence or the number of grazers. [A workflow](Work-ci-housekeeping#measuring-evos-acts) measures it again.

## Why it works this way

- **Nobody gives itself into hunger,** and nobody is fed beyond a newborn's start. No number was chosen for this: all of them existed already.
- **All gifts of a second are decided at once,** on the energy everyone had before. Otherwise whoever comes first in the list would gain by it.
- **The nearest of equal friends is the partner.** Bonds stop growing at 1, so equals are common. By number alone the older one would always win from a newcomer.
- **Hearing decides how far one knows its partner, not the calls.** So staying near works without the act of calling, and each can be measured alone.
- **Who calls thinks of the listener:** what counts is whether the other can hear it, not how well the caller hears.

## What always holds

- **Without `--acts` nothing changes.** Such a world lives the same life and writes the same file as if the acts did not exist.
- **No act draws a random number.** So every other chance in a world stays as it was.
- **Nothing is made or lost.** What one gives the other gets, also in the books of [plants under a star](Evo-bodies-and-ecology-plants#books-that-balance).
- **A stored world keeps its acts** and refuses others. One that was stored without any can gain them when it is loaded. The [file](Evo-reference-files-versions#bonds-parents-and-acts) also keeps the count of gifts.
- **Calling teaches.** With `--reward` a brain learns from what the creature did, so a call that this act makes also trains it to call. To measure the act alone, leave `--reward` out.

## In the code

- **The rules** are in [bonds.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/bonds.cpp): `way_to_partner()`, `share()` and `call_of()`. `BondActs` in [bonds.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/bonds.h) says which are on.
- **`partner_of()`** is the one definition of a partner, for the walk, the PARTNER row and the words in the panel.
- **`call_of()`** is the one rule for how loud a creature calls. Whatever shows a call asks it, and not the brain's output.
- **`close_to()`** asks for family *or* a bond, between grazers. It decides who gets a gift and who is heard first.
- **`World::blocked()`** in [settling.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/settling.cpp) looks along a line without width at the walls of every habitat, water and the closed gate. `walled_off()`, which food and work use, knows only the stone walls of the [large world](Evo-habitats-regions).
- **The tests** are in [acts_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/acts_tests.cpp), rule by rule and from both sides of a pair.
