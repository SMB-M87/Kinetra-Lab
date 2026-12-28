# How two of Evo's grazers have a child together

Normally a child in Evo is a changed copy of one parent. In a world with bonds two grazers that know each other well can have a child of both: each pays half, and the child is a mix. Creatures then also inherit a taste for others, so whom they get to know is no longer only a matter of who stands near. This page tells who can have a child with whom, what the child gets from each, how you see it, and what the code promises.

## Table of contents

- [Ada and Cy have a child](#ada-and-cy-have-a-child)
- [Who chooses whom](#who-chooses-whom)
- [What the child gets](#what-the-child-gets)
- [A taste for others](#a-taste-for-others)
- [Seeing it](#seeing-it)
- [Why it works this way](#why-it-works-this-way)
- [What always holds](#what-always-holds)
- [In the code](#in-the-code)

[Family and bonds](Evo-family-and-bonds) · [Evo](Evo) · [Documentation index](Home)

## Ada and Cy have a child

Ada and Cy have eaten side by side for a while and have a [bond](Evo-family-and-bonds#from-stranger-to-bond). Ada reaches 4 units of energy, enough for a child, and so has Cy, two steps away. At once their child Bo stands beside one of them. A child costs 2 units, and each of them paid 1.

Had Cy been hungry or out of reach, Ada would have gone on eating. Only when she is full does she have a child alone, a changed copy of herself.

```mermaid
flowchart TD
    Fed["A grazer has enough<br/>energy for a child"] --> Near{"A fed grazer within 3 units<br/>that it has a bond with?"}
    Near -->|yes| Two["A child of both,<br/>each pays half"]
    Near -->|no| Full{"Is it full?"}
    Full -->|yes| One["A child of its own,<br/>it pays all"]
    Full -->|no| Eat["It goes on eating"]
    Eat --> Fed
```

*Takeaway:* two parents need less each, and one without a partner has to wait longer.

This comes with `--bonds`. To have bonds and still one parent for each child, add `--asexual`:

```sh
kinetra_evo --graduates --bonds --asexual --seed 7
```

*Full* means 98% of the energy a body can hold. Hunters breed alone, as in every world.

## Who chooses whom

Several around Ada may do. She has the child with the one where the attraction is strongest, hers to the other and the other's to her added up. If that is equal, the one she shares the most familiarity with comes first, and then the oldest. It need not be the one her PARTNER row names, because that row looks at the bond alone.

Family never has a child together, and tribes do not matter.

## What the child gets

A toss of a coin decides which of the two *carries* the child. From that one it gets its place in the world, its tribe, the [crafts](Evo-settling-crafts) it knows and a handicap if there is one. The rest comes from both:

- **Its brain:** each single weight comes from one parent or the other, by a toss of its own.
- **Its other genes:** the same, one by one. Only the size of its body is the middle of the two.
- **Its energy:** exactly what the two paid, each half of what a child of its own size costs. With [plants under a star](Evo-bodies-and-ecology-plants) the grains are split too.

After that it changes a little, as every newborn does. Its generation is one below the later of its parents.

A child of a [line that was sent in](Evo-playing-newcomer) and a creature that already lived there belongs to the line only if the newcomer carried it. The line counts its generations from its own arrival, along those who carried. It has died out when none of its tribe is left, even if a child of it lives in another tribe.

## A taste for others

Some like large ones, some like those who call loudly. Each grazer is born with five such *preferences*, from −1 (dislikes it) to 1 (likes it). Founders have 0 for all five, and each birth moves them by a small random step.

| What it looks at | −1 | 1 |
| --- | --- | --- |
| Size | Half the usual, or less | Double |
| Color | The opposite hue | Its own hue |
| Diligence | None | Full |
| Know-how | No craft | All seven |
| Calling | Silent now | As loud as it can |

In most worlds everybody has the same size and hue, so those two tell nobody apart until [bodies may drift](Evo-bodies-and-ecology#genes-beside-the-brain).

The *attraction* to somebody is each preference times what it sees, added up and held between −1 and 1. It does two things. It decides between several who would do, and it sets how fast familiarity grows: twice as fast at 1, half as fast at −1. So a bond that takes ten seconds without any taste takes from five to twenty.

## Seeing it

- **Gold lines** run from a child you follow in LAB to both its parents, and PARENTS names them both. A press on a name goes there.
- **The thin line** of a [newborn](Evo-window-traces#the-newborn) runs to each parent that still lives.
- **A caption** in [CINEMA](Evo-playing-cinema) names both: "Bo is born, Ada and Cy's child."
- **[The family tree](Evo-playing-end#the-family-tree)** at the end of a run has a second line, from the other parent.
- **The energy ring** in ONE LINE is full where a creature would split alone. With a partner a child can come sooner.

A run without a window counts them at the end. After a minute the world of seed 7 with `--bonds` says `Parents: 7 of 193 living have two`. It stays the exception: in seven worlds that were tried for a few minutes at most, between 3.5 and 9.1 of every hundred children had two parents. In runs of two hours with camps and hunters it was [about one in six](Evo-findings-bonds#why-this-does-not-blame-the-choice).

## Why it works this way

- **Alone only when full,** or hardly anybody would wait for a partner. It is not 100%, because living costs energy in the same tick, so a body is never quite full at the moment of breeding.
- **A coin decides who carries.** Creatures take their turn from old to young. Without the coin the older one would always carry, and its tribe would get every child.
- **Size is the middle.** A small child of a large parent could otherwise be born with enough energy to breed at once.
- **Both tastes count,** so the younger one has as much say as the older.
- **Preferences are measured on fixed scales,** so that one means the same in every world.

## What always holds

- **One parent changes nothing.** With `--asexual`, or without `--bonds`, a world lives and is stored as if two parents did not exist. The chances of this page have a random stream of their own, which such a world never draws from.
- **Nothing is made or lost.** The child holds exactly what its parents paid, and an odd grain is paid by the one that carries.
- **A stored world of two parents stays one,** and refuses `--asexual`. A world of one parent takes two from the moment it is loaded with `--bonds`.
- **A [file](Evo-reference-files-versions#bonds-parents-and-acts) that cannot be is refused:** a second parent that is a hunter, family of the first, or younger than the child, for example.
- **Only grazers in a world of two parents have preferences.** Elsewhere those of a [code](Evo-schools-and-duels#codes-duels-and-tournaments) are dropped.

## In the code

- **Who can have a child together** is said in one place, `World::mate_of()` in [bonds.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/bonds.cpp). `attraction()` is there too. The birth itself is `breed_and_die()` in [world.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/world.cpp), and the mixing is `crossed()`, for the brain and for the other genes.
- **`Creature::parent` is the one that carried,** not the older one. To ask who somebody's parents are, use `parents_of()` or `is_parent_of()` in [relations.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/relations.h).
- **`split_energy()`** is the energy at which a creature splits alone. A gauge that counts toward a birth uses it, not the setting `breed_energy`.
- **The stream `mating_`** is for births only. One more draw anywhere else would change every later child.
- **The tests** are in [two_parents_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/two_parents_tests.cpp), rule by rule, and the options in `parents_options.cmake`.
