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

Not covered: how evolution goes over long runs. That is [measured](Evo-findings).
