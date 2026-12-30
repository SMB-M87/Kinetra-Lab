# Changing Demo

You want an agent that does something new, a value you can turn, or an extra layer to look at. This page gives the steps for the most common changes, tells what the tests will say about it, and lists what is known to be imperfect.

## Table of contents

- [A value you can turn](#a-value-you-can-turn)
- [A layer](#a-layer)
- [Different behavior](#different-behavior)
- [Other changes](#other-changes)
- [Pitfalls](#pitfalls)
- [Open points](#open-points)

[Demo](Demo) · [How Demo is built](Demo-architecture) · [Documentation index](Home)

## A value you can turn

Suppose there is a number somewhere in the steering and you want to change it while the crowd is walking.

1. Move it to `MotionTuning` or `WanderTuning` in [tuning.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/include/demo/world/tuning.h), with the number it has now as its default. Check in `validate` which values are allowed.
2. Give it a step size and a row in [menu.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/src/debug/menu.cpp).
3. Write its card on the [cards page](Demo-docs-cards#the-debug-menu). The row finds it [by its label](Shared-cards#naming-rows-and-settings): MAX SPEED gets `demo.menu.max_speed`.
4. Generate the cards again with `make_cards.py`, as [explain cards](Labs#explain-cards) describes.

Nothing in the behavior has changed now, so no recorded line may change. If one does, the default is not the old number.

## A layer

1. Add a value to `Layer`, a color, and a row in `layer_rows`. If it is part of another layer, name that one in `parent_layer`.
2. Draw it. If the simulation has to remember something for it, turn that on in `DebugChoices::apply`, only while the layer is shown.
3. Write a card for it on the [cards page](Demo-docs-cards#layers), named `demo.layer.` and [the label of its row](Shared-cards#naming-rows-and-settings), and generate the cards again.

`debug_menu_tests.cpp` checks that every row has a card.

## Different behavior

Demo keeps a line of text for each scene: a few counts, and a number that sums up the movement of everybody. If you change how agents behave, those lines change.

1. Run the two suites with `KINETRA_PRINT_GOLDEN=1` and put the new lines in `crowd_characterization_tests.cpp` and `scene_characterization_tests.cpp`.
2. Run the [standard experiment](Demo-tests-experiments#the-recording) and put its new recording in the place of the old one.
3. Run Evo's tests too (`-R '^kinetra_evo'`). [Demo's school](Evo-schools-and-duels-teachers) in Evo learns by watching these scenes, so its lessons change along, and one test counts them.
4. Explain in the pull request why they are different.

If you were only restructuring, no line may change. Are the counts equal but the last number not? Then you calculate something in another order, or handle bodies in another order.

## Other changes

- **A step in the tick.** Write a type with `run(TickContext &)` and put it in its place in `TickPipeline`. Add it to `tick_systems`: with a row in the menu, or with `false` if a later step cannot do without its result.
- **A mood for agents**, or **a kind of script**: see [what the agents do](Demo-agents).
- **The rings, the sparks and the shaking.** How strong the shake and the rings are comes from `feedback_neutral`, a preset in Kinetra's [motion.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/view/motion.h); for another feel, choose another preset there instead of writing numbers here. The numbers of the sparks, and how much weaker a refusal shakes, are at the top of [effects.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/src/presentation/effects.cpp). A new ring color goes into `motion_color::rings`, so that the [check for color vision](Shared-look) sees it. If you want to be rid of them, remove the member `Effects` from `DemoSession`, its call in `advance`, and the fields `particles`, `shake` and `rings` in `FrameOverlays`.
- **A test with an exact situation.** Do not look for a seed in which it happens to occur. Build it, with `arrange`, `place_agents` and `command_agent`. `terrain_tests.cpp` and `passing_tests.cpp` have examples.

## Pitfalls

Adding floating-point numbers in another order gives another result, in the last digit. In a crowd that small difference grows. The same goes for calling `add_mover`, `insert_terrain`, `evict` or `remove_terrain` in another order. Such a change may look innocent, but the recorded lines will notice it.

Keep a handle, not an index, if you need a body again later. [Invariants and contracts](Demo-architecture#invariants-and-contracts) explains why.

## Open points

**Moving through a crowd**

- The planner treats an agent as a circle, so it may refuse a gap that is wide enough. A moving crowd can also keep someone from arriving at all.
- An agent near the edge of the active area can walk out of it and fall asleep there.
- No layer draws the agreements about passing. In the doorway and in a column most of them end obstructed, and agents pass by avoidance alone.
- In a dead-end corridor 2 units wide, a [wave](Demo-agents#waves) that should leave piles up, because its agents stand too far apart to reach the stop or each other. The same happens when its last stop lies just over half a unit from a stop where another group has settled.
- An agent that has to pass through a settled group can be boxed in for more than a minute.

- A settled group within about 4 units of a [door](Demo-scenes-doors#sizes-that-work) can drift into the doorway and hold it open.
- An agent of a script with a stop less than 1.2 units from the middle of a door turns round at the shut door as if it had arrived.

**The guarantee against contacts**

- It keeps agents apart, but fewer trips are finished, most of all in Swarm, so it is still off ([figures](Demo-tests-checks#the-guarantee)). A scene in which agents overlap at the start is outside its promise.

**Precision**

- With thirty seeds, the results at 60 and 120 ticks per second cannot be told with certainty to equal those at 480. With a hundred seeds 120 passes ([convergence](Demo-tests-checks#convergence)).
- When the origin [moves along](Demo-streaming#walking-very-far) during a run, the run goes on slightly differently than if it had not.
- With legacy avoidance, a doorway scene goes differently when you turn it or change the order of the agents. Whether the same happens in long runs is unknown, because the experiments cannot turn a showcase yet ([turned, moved, reordered](Demo-tests-metamorphic)).

**What you see**

- With four or more waves in a file, the color of a group can look like yours to somebody who is color-blind.
- If your computer cannot keep up with the speed you ask for, the world goes slower. The bar under UPS in the statistics shows by how much ([when the computer cannot keep up](Launcher-overlays-time#when-the-computer-cannot-keep-up)).
- When streaming changes who is in the world, the forces of the last tick are dropped, although they could be kept. Keeping them changes the recorded lines, so it needs a change of its own.

**What is not measured**

- The experiments start the agents of a showcase slightly beside their place, up to 0.1 units, to get different runs. So they measure scenes *near* the one you see. Only seed 0 is the scene itself.

The reasons behind the design are in three decisions: [terrain around the camera](https://github.com/SMB-M87/Kinetra/wiki/2026-11-15-decision-0002-camera-driven-terrain), [where the engine ends and Demo begins](https://github.com/SMB-M87/Kinetra/wiki/2026-11-15-decision-0004-sandbox-application-boundaries) and [the life of an agent](https://github.com/SMB-M87/Kinetra/wiki/2026-11-15-decision-0005-sandbox-agent-lifecycle).
