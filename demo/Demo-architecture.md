# How Demo is built

Demo shows what the engine can do, and its code shows how to use it. This page explains the parts and who owns what, what happens between two pictures on your screen, and which properties must stay true when you change something.

## Table of contents

- [Structure](#structure)
- [The parts of the simulation](#the-parts-of-the-simulation)
- [A frame](#a-frame)
- [Smooth drawing](#smooth-drawing)
- [Invariants and contracts](#invariants-and-contracts)

[Demo](Demo) · [Documentation index](Home)

## Structure

Three objects lie inside each other, like boxes:

```mermaid
flowchart TD
    Session["DemoSession:<br/>the window, the panels, drawing"] --> App["Application:<br/>clock, camera, what you clicked"]
    Session --> Choices["DebugChoices:<br/>what the debug menu chose"]
    App --> Sim["Simulation:<br/>the world and everybody in it"]
    App --> Keep["What drawing remembers:<br/>earlier positions, trails"]
```

*Takeaway:* each box knows only what is inside it; the simulation does not know that there is a clock, a camera or a window.

Only `DemoSession` and the drawing need a window. The rest is in a library of its own, `kinetra_demo_logic`, and builds without graphics. That is why nearly every test, and every experiment, runs without a screen. The library `kinetra_demo_presentation` adds the drawing, and `kinetra_demo` is only `main.cpp`.

The headers under `include/demo/` and the sources in `src/` have the same folders:

| Folder | Holds |
| --- | --- |
| `world/` | The parts of the simulation: agents, terrain, scripts, settings, the tick |
| `debug/` | The debug menu, its layers and its choices |
| `input/` | Which key gives which command, and what a click [points at](Shared-views#what-a-click-means) |
| `frame/` | The positions before and after the last tick |
| `presentation/` | Drawing, the inspector, the rings and sparks, the scene file |

## The parts of the simulation

`Simulation` consists of parts with one task each:

- `BodyStore` holds every body in the world, and is the only one that may add or remove any.
- `TerrainStreamer` makes the [terrain around you](Demo-streaming), and knows where one can walk.
- `Population` holds the [agents](Demo-agents), at most 1,200.
- `RuleRunner` lets the [waves](Demo-agents#waves) of a scene in and out, and opens and shuts its doors.
- `PlayerWalker` is your walk after a click.
- `Selection` remembers which agent you selected.
- `SteeringRecord` keeps the forces, for as long as someone wants to see them.
- `TickPipeline` is the list of systems of [a tick](Demo-tick).

You can look at each part, but only look: `bodies()`, `population()` and the others return a read-only view. To change something, call a command on `Simulation`. It can then do the things in the right order, for example end the passing agreements before a body disappears.

## A frame

A *frame* is one picture on your screen. Between two pictures this happens:

1. The `?` button, the settings panel and the debug menu see your input first. What they use, the rest does not get. While the settings are open, the world stands still.
2. What you chose in the menu is added to the commands of this frame.
3. The world is [streamed](Demo-streaming), your click is carried out, and the world is streamed again, because a click may have put you somewhere else.
4. As many ticks are computed as fit in the time that has passed.
5. The world is drawn, then the sparks and the rings, then the text and the buttons.

A click is translated to a place in the world with the camera and the [view](Shared-views) that are on the screen, so you hit what you see.

Everything that changes the world happens before the ticks, in a fixed order. During the ticks nobody interferes, and that keeps a run repeatable.

The clock also runs while the world is paused; that time is thrown away. Otherwise the world would race to catch up as soon as you go on.

## Smooth drawing

Ticks and pictures do not fall at the same moment. So a body is drawn between its position before and after the last tick, depending on how far the clock is. `TickSnapshots` remembers both. After a jump, such as when you put yourself elsewhere, the body is drawn at its real place at once. Otherwise you would see it fly across the screen.

These remembered positions, the trails, the rings and the sparks belong to the drawing. The simulation never reads them. So the rings and sparks are not in a [snapshot](Shared-diagnostics#snapshots) or a recording either, and they go on while the world is paused. The sparks do get their randomness from the seed, so the same clicks give the same sparks.

## Invariants and contracts

**The same run every time.** The same seed, window size and commands give the same run, on Linux and on Windows. The window size counts because a wider window [wakes more of the world](Demo-streaming#who-lives-there). The [rules for every lab](Labs#determinism) apply.

**A handle and an index are different things.** A `BodyHandle` is the name of a body, for as long as it lives. An index is only its place in a list, and that shifts when another body disappears. Keep a handle if you want to find a body again later. An index is good until the next removal, and a reference into the world until the next `stream`. An agent's home is no name either: when an agent of a wave has left, a new one can get the same home. That is why a trail belongs to a handle.

**There are two orders.** Bodies are in the order in which they were added, and that order counts in steering, avoiding and passing. The physics visits them in an order of its own, which changes when bodies disappear. Both are the same in every run. But if you build the same scene with calls in another order, the outcome may differ. Kinetra tells more about [bodies in a world](https://github.com/SMB-M87/Kinetra/wiki/Engine-math-physics).

**Agents of a wave come last.** They stand at the end of the list of agents, in the order in which they entered, and `RuleRunner` relies on that. A snapshot in which it does not hold is refused.

**A door keeps its place among the walls.** An open [door](Demo-scenes-doors) is no body in the world: `TerrainStreamer` has taken it out, and `RuleRunner::doors()` still has its shape. When it shuts it returns to its old place in the list. The order of the walls thus depends only on which doors are open, and a snapshot whose doors do not fit its walls is refused.

**Every setting has one owner.** What you chose in the menu is in `DebugChoices`. Gravity is in `Application`. Whether a body sleeps is in Kinetra's `World` and nowhere else.

**Only a route follower changes a trip.** The route, the goal and the moment of planning again are in a `RouteFollower`, for you and for every agent.

**The ghost camera only looks.** It changes what is drawn and never what is computed.

**Positions count from a moving zero.** Everything in the simulation is relative to `Simulation::origin()`, which [moves along](Demo-streaming#walking-very-far) when you walk far. Only the chunks count in the whole world. Whoever keeps a position has to move it along, as the rings do. Sparks that are still flying do not; they are gone within a second.

**A snapshot is everything.** It holds all that is needed to go on as if nothing had happened. If you add something to a part that changes while running, store it in that part's `store_state()` ([snapshot.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/src/snapshot.cpp)). If you forget it, the snapshot test fails, because it compares the complete state.

**Units** are units of the world, seconds and radians. Only the pointer and the zoom are in pixels.

**The look is the theme.** Demo's look is Kinetra's Calm without changes, the neutral one among [the labs](Shared-look#its-look-is-its-theme).
