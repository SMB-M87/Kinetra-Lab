# Testing Evo's camps, one family, night and river

Settling is a chain: wood, a camp, a fire, a hut, a field. If one link breaks, the story simply stops, and you would have to watch for minutes to notice. These tests check each link in a small scene, and then the whole chain on real seeds, against the times that were measured.

## Table of contents

- [Camps and fire](#camps-and-fire)
- [The later crafts](#the-later-crafts)
- [One line and its ladder](#one-line-and-its-ladder)
- [Night and day](#night-and-day)
- [The river](#the-river)

[Evo: tests](Evo-tests) · [Documentation index](Home)

## Camps and fire

One fed grazer gathers two pieces, founds a camp where one fits, delivers, and stops when the camp has enough. A try at fire uses the wood of a real lighting and succeeds by its chance. A fire burns its pile down and goes out ([settling_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/settling_tests.cpp)).

What fire is *for* is tested as a pair. A grazer in the light is neither smelled nor caught and rests at half the cost; next to it, the same grazer without fire is caught.

Knowledge passes in two ways, and only those: a child learns from its parent, and a grazer learns in the light of its own tribe's fire. Another tribe does not. These scenarios must hold on four seeds each, so that they do not rest on one lucky world.

## The later crafts

Each craft has a scene for its cost, its place and its effect. The rules most likely to break quietly:

- huts, fields and carts use only wood *beyond half a pile*, so that the fire keeps burning;
- a cart reaches as far as food is smelled, on foot a grazer fetches only what it sees;
- a kiln gives one piece of metal per six seconds of work until its store is full, and nothing delivered may be unaccounted for;
- nothing grows in its smoke, except on a field, and growth returns when it stops;
- an engine wears out a piece of metal every four sowings.

Diligence is checked as a trait: a child takes a small step from its parent, stays within the bounds, and without drift every line keeps its founder's value.

Four recorded fingerprints cover whole worlds: with fire alone, up to the wheel, with every craft, and with evolving diligence. In the closed ecology, a village with a working kiln must also go on tick for tick after being stored.

Not covered: what the crafts are worth, which is [measured](Evo-findings-crafts), the drawing of a cart behind its puller, and the puffs above a kiln.

## One line and its ladder

The window shows a ladder: child, camp, fire, hut, field. The measuring tool reads the same steps from a file. If the two disagreed, the screen would contradict the findings. So the test runs seed 1 and requires the times and generations that were [measured with nights](Evo-findings-night), up to the first field at 311 seconds ([ladder_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/ladder_tests.cpp)).

A slow test, `kinetra_evo_arguments:one-founder-pace`, guards the balance itself on seeds 1 to 10. At minute four the family must have 8 to 20 grazers on at least 6 of them. Fire must burn within 240 seconds and a hut stand within 600 on at least 9. No line may die before the first night. If you change food, energy or the crafts, run this one.

The rest is about whom you follow. The seed names the founder, the same on every platform, and drawing the name changes nothing in the world. When the followed creature dies, the camera takes the oldest living grazer. After a click, the lock button or a pan the camera is yours, and nothing takes it over.

## Night and day

The cases use a day of 4 seconds and a night of 2, so that one test sees several ([night_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/night_tests.cpp)).

**Nothing changes before the first nightfall.** A line with nights is the line without them, up to that tick. This is what makes the older measurements still valid for the first four minutes.

**The pack obeys its rules.** It comes in at the edge and leaves at dawn, and is as large as set or drawn. Its hunters pay no energy and have no children, while a hunter from the hand pays and stays, also after the world was stored.

**Shelter matters.** A fire keeps the pack off. With `--night unsheltered`, seed 5's family of three is taken before dawn.

The moon alternates and changes no rule. A night together with hunters of the world's own, or with the closed ecology, is refused.

## The river

Geometry comes first ([river_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/river_tests.cpp)). The measurement divides the shortest walk by the walk made, so the shortest walk must really be the shortest: never below the straight line, and the same in both directions.

Then the world. For 120 seconds no creature may stand in the river outside a ford. Stone grows only across, and every camp lies on the near bank.

Then learning. On seed 1 a line brings stone home within 300 seconds, its camp remembers a ford, and others learn the way at the fire. With `--no-across` creatures still cross, but nobody learns it; without that control the measurement would mean nothing.

A stored river goes on tick for tick, also when a grazer is carrying stone back. One limit is untested: only the first eight trips of a generation keep their path, and no test run makes more than five.
