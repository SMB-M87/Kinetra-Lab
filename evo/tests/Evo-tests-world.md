# Testing Evo's world, bodies and ecology

A world of creatures that eat, crash into each other and die has no "right answer" to compare with. These tests therefore look for rules that may never be broken: nobody stands in a rock, no energy disappears, and the same seed gives the same world. This page goes through them, from a single starving creature to books that are checked on every tick.

## Table of contents

- [Life in the meadow](#life-in-the-meadow)
- [Hunters](#hunters)
- [Bodies](#bodies)
- [Movement](#movement)
- [Genes](#genes)
- [The closed ecology](#the-closed-ecology)
- [Patches, the rift and tools](#patches-the-rift-and-tools)
- [The ground and the seasons](#the-ground-and-the-seasons)
- [Carcasses and growth](#carcasses-and-growth)

[Evo: tests](Evo-tests) · [Documentation index](Home)

## Life in the meadow

The basic rules each have a small scene in [world_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/world_tests.cpp). A creature that does nothing starves. One that calls pays for it. Creatures stay between the walls and out of the rocks. The account of births and deaths must match the living. An emptied meadow is rescued by new founders. Settings that make no sense are refused.

Most scenes use a meadow without rocks, food or rescue, and a brain made for the test: one that simply steers to its goal, or one that does exactly as asked. They are shared in `test_worlds.h`.

On top of that, a seeded meadow must give the same recorded *fingerprint* on every platform: one number that stands for everything that happened. There is one with bodies, one without and one with momentum.

## Hunters

A hunter smells, chases and catches a grazer, and the grazer feels it coming. Children keep the role of their line. Hunters have a rescue of their own.

The hand can release three more. The tests hold that they land within 2.5 units and are counted apart from rescued ones, and that no rescue follows once they have died: their founder belongs to the hand and not to the world. A grazer resting in the light of a fire is not caught by them; the same grazer without fire is.

## Bodies

In the crowd test, 2 and then 100 creatures are pressed toward one point. With bodies, no pair may overlap by more than a tenth of a body's width. Without them they pile up, which shows that the test can fail.

[body_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/body_tests.cpp) checks the laws of size, on one creature that neither eats nor breeds:

- a body four times as heavy burns about 2.83 times as much, and one of a quarter about 0.35 times;
- each reaches its own top speed; a small body gets there sooner, a long one gains more straight ahead than sideways;
- a heavier body lives longer, with its mass to the power 1/4.

At size 1 every factor is exactly 1. That one case protects all older recordings.

## Movement

A gliding creature obeys at once. One with momentum has drag, a heading and a limited turn. [movement_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/movement_tests.cpp) holds that full thrust reaches the top speed, that a half turn gives half the sideways push, and that a long body turns in a wider circle.

The delicate case is a body at rest. It has to turn on the spot in a bounded time and must not divide by its speed of zero.

## Genes

Genes that drift must not disturb anything else. A meadow in which only hue and pattern drift is still the *recorded* meadow, and the colors have a fingerprint of their own. Without drift, every creature has the body of its founder.

Mutation has its own genes. Two lines with the same brain and very different rates must have children that differ by their own line's rate. Over a long line of descent the rate wanders to both of its limits and never past them.

## The closed ecology

In `flow`, all energy comes from a star and nothing may get lost. This gives the strongest test in Evo. After *every tick*, for ten simulated minutes, the books are added up again from every cell, piece of food and body, and compared with what the world wrote down. Energy outside bodies and all grains must be exactly equal. Only the energy inside bodies, which is a floating-point number, may differ by a billionth of what flowed ([plants_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/plants_tests.cpp)).

It runs on seeds 1 to 3 with hunters and the hand, in a maze and a rift, and in a settling open world whose squares fall asleep and wake. If you add a rule that moves energy and forget to book it, this is the test that fails.

Smaller scenes explain what the books mean:

- plants grow by day and shrink by night, and take no light without soil grains;
- a death feeds the soil, and after a minute that cell has more plants than its twin;
- a hunter gets a quarter of what its prey held, and the ground gets the rest;
- a square without creatures near sleeps and stands still, and wakes from where it was;
- a drought halves wild growth but not a sown field.

An ordinary world must notice nothing: it holds no grains and stores no plants.

## Patches, the rift and tools

Food grows only inside its patches. A patch that has given all its pieces sprouts elsewhere, clear of rocks and walls.

The rift is a meadow with a gate that breaks under enough pressure. Its cases follow that story: sustained contact, the opening, the food behind it, and a creature that walks through the gap. With tools, material is never created or lost, feedback changes which place a creature prefers on four seeds, and a gate can be opened by using a tool.

## The ground and the seasons

[Both layers](Evo-ground) change where food falls, so most tests set a world beside a twin without the layer. They are in [ground_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/ground_tests.cpp) and [climate_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/climate_tests.cpp).

- **Watching is free.** In all six habitats a world with `--ground watch` has the same creatures, food and random streams as one without a ground, and with every mode the founders start at the same spots.
- **Each kind of use has a scene:** a meal, feet, ash, smoke, a field, the store beyond a gate and the hand. Evenly grazed ground must settle at the richness the settings promise.
- **A year gives what it should.** Over whole years, north and south get as much food as without seasons, with the ground off, watched and on. In the open world creatures that follow the summer, and others that stay in winter, get within 3% of it.
- **A refused piece counts nowhere**, on poor ground, in a full world, and in patches, also in one that lies in a wall.
- **A restored world goes on** as the stored one in every habitat, and each kind of bad `layers` line is refused.

`kinetra_evo_world_check` holds three recorded worlds with these layers: the open world with a ground, the same with seasons too, and the large world with both. That last one has no patches, so a change to patches with seasons shows only in `climate_tests`.

## Carcasses and growth

[Carcasses and growth](Evo-carcasses-and-growth) move energy between the dead, the living and the ground, so the first question is again whether it adds up.

- **Nothing is lost.** After ten minutes with hunters, what the dead left equals what was eaten, returned and still lies there ([carcass_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/carcass_tests.cpp)).
- **Each cause and each eater has a scene:** starved, aged and caught; a hungry grazer, a hunter with room, two at one body, and a hunter of the night that must leave it alone.
- **A child** has the size, speed and store of its age, and breeds only from 80% of its size ([growth_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/growth_tests.cpp)).
- **A growing body never ends up in a wall**, beside a rock, an edge or the closed gate, or where it has no room ([births_deaths_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/births_deaths_tests.cpp)).
- **Off is off, and a stored world goes on** as the one that ran on. Damaged files are refused.
- **The launcher's four worlds of one family have recorded lives**, one fingerprint for each start, with carcasses and without ([regions_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/regions_tests.cpp)). Switching the default therefore shows as a choice and not as a fault.
- **What the window tells is what happened.** The bodies are those of the deaths, a named creature's children are all counted, and watching changes no world ([lives_shown_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/lives_shown_tests.cpp)).

`kinetra_evo_world_check` records one world with both, the open world with a ground and seasons.

Not covered: how evolution goes over long runs. That is [measured](Evo-findings).
