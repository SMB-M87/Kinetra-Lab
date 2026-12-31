# Testing Evo's camps, one family, night and river

Settling is a chain: wood, a camp, a fire, a hut, a field. If one link breaks, the story simply stops, and you would have to watch for minutes to notice. These tests check each link in a small scene, and then the whole chain on real seeds, against the times that were measured.

## Table of contents

- [Camps and fire](#camps-and-fire)
- [The later crafts](#the-later-crafts)
- [Roads and stores](#roads-and-stores)
- [One line and its ladder](#one-line-and-its-ladder)
- [Night and day](#night-and-day)
- [The river](#the-river)
- [The large world](#the-large-world)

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

## Roads and stores

[Both](Evo-roads-and-stores) are off by default, so the first tests compare a world with its twin: with `--roads watch` it must be the same, tick for tick, in every habitat.

- **Roads** ([road_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/road_tests.cpp)): how many loads make one and when it is gone again, who wears it, which detour a walker accepts, and that no wall, gate or water lies in between. Speed is measured for another tribe and a hunter too, and must cost no more energy a unit.
- **Stores** ([store_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/store_tests.cpp)): every piece is counted at each tick while carts haul and haulers die. A haul whose camp is full or gone must end somewhere else.
- **Stored worlds** go on as the one that ran on, stored at 60 moments of one haul. Damaged files are refused.
- **The lines in the window** ([overlays_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/overlays_tests.cpp)) must not jump or dim when a way shifts, closes or breaks.

`kinetra_evo_world_check` records an open world with roads and a village with both. `with_wear`, `storehouse` and `with_stock` in [test_worlds.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/test_worlds.h) make a world with any road or fill at once.

## One line and its ladder

The window shows a ladder: child, camp, fire, hut, field. The measuring tool reads the same steps from a file. If the two disagreed, the screen would contradict the findings. So the test runs seed 1 and requires the times and generations that were [measured with nights](Evo-findings-night), up to the first field at 311 seconds ([ladder_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/ladder_tests.cpp)).

A slow test, `kinetra_evo_arguments:one-founder-pace`, guards the balance itself on seeds 1 to 10. At minute four the family must have 8 to 20 grazers on at least 6 of them. Fire must burn within 240 seconds and a hut stand within 600 on at least 9. No line may die before the first night. If you change food, energy or the crafts, run this one.

The rest is about whom you follow. The seed names the founder, the same on every platform, and drawing the name changes nothing in the world. When the followed creature dies, the camera takes the oldest living grazer. A click on the followed creature, food from the hand and the wheel leave that as it is. After a click anywhere else, the lock button, a pan or a jump the camera is yours, and nothing takes it over, not even a new click on the same creature.

**How it ends** is tested in the logic, without a card ([run_end_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/run_end_tests.cpp)). The ending must fall in the same tick with one tick a frame and with a hundred. A line is lost while hunters still live, and a field in the tick of the last death wins. The lineage must equal a separate count of births and deaths, and an application that is not asked to stop must keep the fingerprint of a world alone.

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

Knowing the way must also be *used*. A test that gives a grazer its energy by hand can give it an amount that no grazer has when it decides, and then passes on a rule that never acts. So one test lets a world run by itself and requires that grazers set out for the ford. Others try the energy just above and just below each bar, and a grazer that passes a second camp or stands in the other ford.

A stored river goes on tick for tick, also when a grazer is carrying stone back. One limit is untested: only the first eight trips of a generation keep their path, and no test run makes more than five.

## The large world

[regions_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/regions_tests.cpp) holds what is particular to the [large world](Evo-habitats-regions).

**Nobody gets through a wall.** The smallest and the largest body run at every wall at top speed, also across the edges of the ground's squares, and the river is crossed only by a ford. Nothing starts, grows or camps inside a wall or in the water.

**Walls hide, water does not.** Each thing a creature can be drawn to is tried with and without a wall between. A founder in the maze must not starve against one, which is how the rule was found to be missing.

**The old worlds did not move.** At the river a creature must feel and walk exactly as on the small river map, and there a failed try still uses up its stones.

A stored large world goes on tick for tick from every start, and one of another layout is refused with the reason. No test holds how often a family reaches a step from each start; that is [measured](Evo-findings-line#one-line-in-the-large-world).
