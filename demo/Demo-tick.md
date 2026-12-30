# One tick of Demo

Demo moves its world 120 times per second, a small step each time. In such a step, or *tick*, everybody decides where to go and then everybody moves. This page follows one tick from beginning to end, and explains the choices that keep a crowd fair, repeatable and out of each other's way.

## Table of contents

- [The seven systems](#the-seven-systems)
- [Avoiding others](#avoiding-others)
- [Passing](#passing)
- [Rules in seconds](#rules-in-seconds)
- [Switching a system off](#switching-a-system-off)
- [Switches for experiments](#switches-for-experiments)

[Demo](Demo) · [Documentation index](Home)

## The seven systems

Imagine that agents take turns: the first looks around, moves, and then the second looks. The second sees the first already at its new place. Whoever is late in the list always has the newest information, and the result depends on an order that means nothing. So Demo first takes a picture of everybody, and lets everybody decide by that same picture.

```mermaid
flowchart LR
    Runner["1. Script:<br/>new goals"] --> Prepare["2. Take the<br/>picture"]
    Prepare --> Navigate["3. Agents:<br/>where to?"]
    Navigate --> Passing["4. Passing:<br/>agree on a side"]
    Passing --> SteerA["5. Agents:<br/>steer"]
    SteerA --> SteerP["6. You:<br/>steer"]
    SteerP --> Step["7. Everybody<br/>moves"]
```

*Takeaway:* six systems decide and only the last one moves, so nobody gains from being first in the list.

1. The [script](Demo-agents#showcases) of a scene sends agents on.
2. The picture is taken. Sleeping agents are in it as fixed objects.
3. Each agent looks along its route and picks the point to head for.
4. If PASSING is on, pairs that agreed on a side get another point.
5. Each agent turns its point into an acceleration, and avoids the others while doing so.
6. Your keys do the same for you, or your walk does if you clicked.
7. Kinetra's `World::step` moves all bodies and resolves collisions. Then whoever has reached its goal arrives.

Arriving comes at the very end, after the movement, so an agent is judged by where it really is.

In the code this list is a type, `TickPipeline` in [simulation.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/include/demo/simulation.h), and its order is the order of the tick. What one system hands to the next is in a `TickContext` ([tick.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/include/demo/world/tick.h)) that is gone afterward. Only two systems remember anything between ticks: the script, and the passing agreements.

A tick begins by checking the settings. If one is not allowed, it throws an error before anything has moved. Then the [rules of the scene](Demo-agents#waves) have their turn: doors open or shut, agents at their last stop leave, and new ones enter. That is not one of the seven systems, because it changes the walls and who is in the list, and during the seven those have to stay the same.

A tick in which a door moves costs several times an ordinary one, because the navigation is rebuilt and every agent plans its route in that same tick. With some fifty agents it took 2 to 4 ms in a release build, of the 8.3 ms that a tick has.

## Avoiding others

AVOIDANCE in the debug menu offers two ways:

- **Reciprocal**, the default. Two agents that would collide each do half of the avoiding, and each counts on the other to do the same. Kinetra calls it [reciprocal avoidance](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation#reciprocal-local-avoidance).
- **Legacy**, the older way: feel ahead for obstacles, and push away from whoever comes too close. It bumps more. In the [experiments](Demo-tests-experiments#the-comparison) it has 10.15 contacts per run against 2.30.

You take no part in this. An agent assumes that you will not step aside and does all of the avoiding itself. The same goes for the falling shapes.

An agent on a route avoids others and does not look at walls, because its route already keeps clear of them. An agent that strolls does watch the walls.

Sometimes there is no speed that suits everybody around an agent. It then takes the least bad one. The value `AVOID LIMIT` on screen counts how many agents are in that position.

No contact is not a promise in Demo. In a dense crowd agents do touch, and the physics then pushes them apart. They also turn their body toward where they are going, at most 5 radians per second.

## Passing

Two agents who meet in a corridor both step aside, sometimes to the same side. With PASSING on, two agents who are heading for each other agree beforehand who takes which side. It is off by default.

Kinetra's [`PassingCoordinator`](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation#predictive-passing) makes the agreement; i4sim uses the same one for its [vehicles](I4sim-passing). Demo adds three rules:

- Only agents on their way to a goal take part. The path of a stroller is too short and too random to agree on.
- A lane has to be free of terrain over its whole length.
- After an agreement, however it ends, an agent plans its route again.

The agreements are kept by the number of a body in the list. When bodies disappear, numbers shift. So before anything is removed, all agreements end. An agent of a [wave](Demo-agents#waves) that leaves therefore ends the agreements of everybody, also of agents far away, and can change how they walk. So does a [door](Demo-scenes-doors) that opens or shuts, because the free lanes are no longer the same. Keep that in mind when you write something that removes bodies.

In the doorway and in a dense column most agreements end because someone is in the lane. There the ordinary avoidance does the work. No layer draws the agreements yet.

## Rules in seconds

Demo always runs 120 ticks per second. Experiments also run it at 60, 240 or 480, to see whether the step matters. A rule that counts ticks would then mean something else. So every rule is written in seconds, with 1/120 of a second (`reference_tick_seconds`) as its unit where it needs one. For example, a stroller's direction changes at random once per 1/120 second, and not once per tick. At 480 ticks per second it changes as often as before, and strolls the same way.

Something that repeats needs more care. If you round its interval to whole ticks, every repeat adds the same small error, and after a hundred repeats a wave comes at another second. So a wave counts from the start: its first second plus the number of repeats times the interval, and only that sum is turned into a tick.

If you add a rule with a time in it, do the same. The [convergence check](Demo-tests-checks#convergence) shows whether the results still depend on the step.

## Switching a system off

The SYSTEMS section of the debug menu turns a system off, to see what it does:

| Row | What you see when it is off |
| --- | --- |
| SHOWCASE RUNNER | The script pauses; the agents keep the goals they have |
| STEER AGENTS | The agents coast on without steering |
| STEER PLAYER | You coast on |
| STEP WORLD | Nothing moves |

The other three have no row. Taking the picture and choosing a point cannot be left out, because the steering would then work with old data. Passing has a switch of its own.

It is a [tool for looking](Launcher-overlays#switching-systems-off). All recorded results are of runs with everything on.

## Switches for experiments

A few improvements exist in the code and are off, because their value is still being weighed. You cannot turn them on in the menu; an [experiment](Demo-tests-experiments) can.

- **The guarantee** (`guaranteedAvoidance`) has agents choose only speeds with which they cannot touch. Each then counts as a circle, sleepers and you count as not cooperating, and walls are avoided on a route too. Swarm then begins with its agents further apart. It [meets its requirements](Demo-tests-checks#the-guarantee), at the price of fewer trips.
- **Exact arithmetic** (`exactPredicates`, `rotationalSweep`) decides close calls in the geometry without rounding, and takes into account that a body turns while it moves.
- **Smoother paths and shared routes** are described in [smoother paths and shared routes](Demo-tests-paths).

With all of them off, a run is exactly equal to one without them. They are in [tuning.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/include/demo/world/tuning.h).

One such improvement has proved its value and is on by default: agents [divide the places in a formation](Demo-tests-paths#formation-slots). An experiment can turn it off.
