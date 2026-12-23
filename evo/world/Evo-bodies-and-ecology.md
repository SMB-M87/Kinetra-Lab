# Bodies and genes of Evo's creatures

A creature in Evo is more than its brain. It has a body with weight that cannot stop on the spot, and a character that makes one bold and another shy. Both can be inherited with small changes. This page explains how bodies move, what it costs to be big, and which traits evolution can shape beside the brain.

## Table of contents

- [Movement: bodies](#movement-bodies)
- [What size costs](#what-size-costs)
- [Genes beside the brain](#genes-beside-the-brain)
- [How fast a line changes](#how-fast-a-line-changes)
- [Ecology: a star and plants](#ecology-a-star-and-plants)
- [What always holds](#what-always-holds)

[Evo](Evo) · [Parent guide](Labs) · [Documentation index](Home)

Subpages: [A star and plants](Evo-bodies-and-ecology-plants)

## Movement: bodies

Picture an ice skater and a shopping trolley. Neither goes where you point the moment you point. They keep going, and turning at speed takes room. A creature with a *body* moves like that. It has a direction it faces, its brain pushes it forward along that direction and asks for a turn, and drag slows it down. So it coasts when it stops pushing, swings wide at speed, and can turn on the spot only when it is slow.

The other, simpler way of moving is called *gliding*: the creature is pushed in any direction at once and always faces where it travels. Both understand the same two answers from the brain, so a brain that learned to glide can steer a body.

Which one a world uses:

- A world that you found, from the launcher or the lab's program, has bodies.
- Schools, exams and tournaments glide, because only whole worlds were measured with bodies.
- A stored world keeps the movement it was stored with. You can turn a stored world of gliders into one of bodies, not the other way round.

The option is `--movement body` or `--movement glide`. Note that the settings struct itself, `WorldSettings`, still defaults to gliding; the program and the launcher choose bodies on top of it.

The motion itself is Kinetra's `step_heading_body()` ([heading_body.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/simulation/heading_body.h)). Forward drag is set so that a full push ends at the same top speed as a glider's, 4 units per second. Sideways drag is that times the body's length over its width, like a keel, so a long body slips less in a curve. A round body turns at most 6 radians per second at rest and half that at top speed. A longer one turns more slowly.

## What size costs

A body has a *size* (0.5 to 2, normally 1) and an *elongation*, its length over its width (1 to 3). Neither is free. The rules follow what biologists measure in animals:

| Trait | Changes with size `s` | At size 2 |
| --- | --- | --- |
| Mass, energy it can store, price of a child | `s²` | 4 times |
| Energy burned | mass to the power 3/4 | 2.8 times |
| Lifetime | mass to the power 1/4 | 1.4 times |
| Speed and acceleration | divided by mass to the power 1/4 | 0.7 times |

So a large creature burns more in all but less for each unit of its weight, lives longer, and is slower. It touches, eats, hunts and senses with its own radius. Elongation makes a body faster straight ahead and slower to turn, each by the fourth root of the ratio. At size 1 and elongation 1 every factor is exactly 1. The factors are computed by `scale_of()` in [genes.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/genes.h).

The size of a body is that of a grown creature. Children have it from birth, unless you ask for [growth](Evo-carcasses-and-growth#a-child-that-grows).

Two more genes, *hue* and *pattern*, only change how a creature looks. They exist so that you can see a family drift apart from its cousins.

## Genes beside the brain

Two grazers with the same brain can still behave differently, because the fixed jobs of a creature, such as fleeing to a fire, look at its *temperament*:

- **Boldness** (0.5 to 1.5, normally 1) is how near a hunter may come before the grazer treats it as a threat. A shy one is already on its way to the fire while a bold one goes on fetching wood.
- **Sociability** (0.5 to 2, normally 1) is how far from its camp a grazer still counts as being at home, as a share of 16 units. Within that distance it runs to the camp's fire or hut, comes for a cart and sows the field. Beyond it, it works alone and founds a camp of its own when its hands are full.
- **Curiosity** (0 to 1, normally 0.25) is how often a creature tries a different move from the one its brain chose, in a world with [learning from experience](Evo-minds#learning-within-a-lifetime).
- **Diligence** is how hungry a grazer may get before it stops working ([settling](Evo-settling#diligence)).

By default nobody's body or temperament changes: each child has exactly what its founder had, except for diligence in a settling world. Two options switch the drift on. `--body-drift X` changes a child's size, elongation, hue and pattern by a random step with standard deviation `X`; `--temperament-drift X` does the same for boldness, curiosity and sociability. They are off because measurements showed bodies shrinking to the smallest size and the population tripling: nothing in this world yet pays for being big.

## How fast a line changes

A family that changes quickly finds new ways when the world changes, and loses what works when it does not. So how fast should it change? With `--evolve-mutation` that is inherited too. Each line carries two factors, one for how often a gene changes and one for how much, both starting at 1 and kept between 1/8 and 8. A child gets its parent's factors, each multiplied by a small random step.

The factors scale how its brain changes and how its body and temperament drift. No rule says what they should be; lines with a good rate simply have more descendants. The census prints the average of the living as `mut rate` and `mut step`.

## Ecology: a star and plants

Normally food in Evo appears from nothing at a steady rate. With `--ecology flow` it does not. A star shines, plants grow in its light and bear the food as fruit, and everything that dies returns to the soil. This is off by default. [A star and plants](Evo-bodies-and-ecology-plants) explains how it works and why its energy always adds up.

## What always holds

- **No drift means no change.** With a drift of zero the world draws no random number for it, so a run is identical to one from before the option existed, and files are written as they were.
- **An ordinary body changes nothing.** Every rule is scaled by exactly 1.
- **Only simple arithmetic.** Bodies move with plus, minus, times, divide and square roots, so a world of bodies is the same with every compiler.
- **The largest body sets the reach.** Lookups for sensing, touching and hunting search as far as the largest living body requires, so a size-2 creature is never overlooked.
