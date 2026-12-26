# How i4sim is built

i4sim is a factory in memory: a floor, a fleet and a list of products, moved forward one small step at a time. Around that sits a window that shows it. This page explains how the code is divided, what happens in one step and in one frame, and why nothing in the factory depends on whether someone is watching.

## Table of contents

- [Ownership](#ownership)
- [Structure](#structure)
- [Simulation structure](#simulation-structure)
- [Tick order](#tick-order)
- [A frame of the session](#a-frame-of-the-session)
- [Execution](#execution)
- [The loader](#the-loader)

[i4sim](I4sim) · [Project overview](Project-overview) · [Documentation index](Home)

## Ownership

i4sim itself contains little that is clever about moving. Finding a route, steering, avoiding, detecting a stall: all of that is Kinetra's, and other labs use it too. What is i4sim's own is the factory: which station a product goes to, who parks where, which policy is on, and with which values.

```mermaid
flowchart TD
    Session["The window:<br/>start screen, editor, overlays"] --> Loader["The loader:<br/>reads and checks a blueprint"]
    Loader --> Simulation["The simulation:<br/>products, movers, producers"]
    Simulation --> Grid["Kinetra: grid and routes"]
    Simulation --> Steering["Kinetra: steering and avoidance"]
    Simulation --> Coord["Kinetra: traffic gate, passing,<br/>right of way, stall detection"]
    Simulation --> Physics["Kinetra: contacts"]
```

*Takeaway:* the factory is i4sim's, the mechanisms are Kinetra's, and Kinetra knows nothing of factories.

If you add something, ask which of the two it is. A better way to go around a corner belongs in Kinetra. A rule about who may use a station belongs here.

## Structure

The code is split into a part that decides and a part that shows:

- `kinetra_i4sim_logic` holds everything that decides: the simulation, the loaders, and also the *controller*, which turns keys and clicks into commands. It needs no window, so every key can be tested on a server without graphics.
- `kinetra_i4sim_presentation` orders a frame, shows the panels and draws. Drawing only reads.

The program itself, `main.cpp`, runs one of three things: the window, a loop of ticks without a window, or a factory that another program drives ([command line](I4sim-command-line)).

Headers and sources have the same folders under `include/i4sim/` and `src/`:

| Folder | Holds |
| --- | --- |
| `simulation/` | The simulation and its data model; its components are in `detail/` |
| `blueprint/` | The loaders of blueprints and scenarios, the writer of a blueprint, and the edits and problems of a floor |
| `control/` | The controller, what a click [points at](Shared-views#what-a-click-means), the debug menu's rows, run B of a comparison, and the [editor](I4sim-editor#who-does-what)'s state |
| `presentation/` | The window, the strip, the report, the rings around movers, the editor's screen, and [your floors](I4sim-floors#who-does-what) as files |

## Simulation structure

The class `Simulation` holds a number of parts, each with one responsibility, and runs them in a fixed order. You reach a part through a read-only view, such as `fleet()` or `production()`. To change something you call a command on the simulation itself: `move_to`, `disrupt`, `configure_motion`, `tick`. So nobody can change a mover's goal behind the back of the rest.

- **Floor plan**: the grid, the walls, the junctions and corridors, how often each cell was visited, and which open cells are joined.
- **Fleet**: the movers and what is remembered of each.
- **Production**: stations, products and queues.
- **Goals**: the only one that gives a mover a new goal. It ends whatever depended on the old one.
- **Traffic**, **passing** and **make way**: the [policies](I4sim-traffic).
- **Motion step**: one step of all movers.
- **Stall detector** and **event log**: watch, and change nothing.
- **Shuttle**: sends the movers of a showcase scene back and forth.

```mermaid
flowchart TD
    S["Simulation"] --> P["Production"]
    S --> M["Motion step"]
    S --> MW["Make way"]
    P --> G["Goals"]
    M --> G
    MW --> G
    MW --> SD["Stall detector"]
    G --> T["Traffic"]
    G --> PP["Passing"]
    G --> R["Routing"]
    T --> F["Floor plan and fleet"]
    PP --> F
    R --> F
    SD --> F
```

*Takeaway:* everything points down to the floor and the fleet, and nothing points back up.

The joined cells spare a futile search. `FloorPlan::area()` gives places a number. Different numbers mean that no route exists between them; equal numbers promise nothing, for a gap can be too narrow or a mover in the way. Code that changes the blocked cells must work the areas out again, as restoring a snapshot does. A closed aisle blocks no cell.

The parts do not store references to each other. The simulation passes along what a call needs. That is why a simulation can simply be copied: the copy is complete and shares nothing with the original. Tests use it to branch off a run halfway, the [comparison](I4sim-comparison) runs two simulations in one window, and a run can [go on over a changed floor](I4sim-floor-change).

The parts are in [simulation/detail](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/i4sim/include/i4sim/simulation/detail), one header each, and the movers, products and settings in [model.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/model.h).

## Tick order

`Simulation::tick` moves the factory one step forward, 5 milliseconds by default. Disruptions that are due are applied first. Then, in this order:

1. Remember where every mover stands, for drawing.
2. Order a new product, if the workload is on and there are fewer open products than movers.
3. Refresh the heatmap, once per 0.05 seconds.
4. Let movers that want to park wait if they would be in the way.
5. Move everyone one step ([a motion tick](I4sim-motion#a-motion-tick)).
6. Advance production, and remove finished products.
7. Turn the shuttling movers around, once all have stood still for two seconds.
8. Look for stalls and, if that is switched on, for [movers that wait in a ring](I4sim-planning), count who is in which cell, and advance the movers that make way.
9. Update the waiting counters.
10. Stop if the blueprint's time cap has been reached.

The order is part of the result. Swap two lines and the same seed gives another run.

## A frame of the session

A screen shows perhaps 60 frames per second, and the factory computes 200 ticks. In each frame the session does this:

1. If you asked to leave the floor in the last frame, it is closed now, so that the last frame could still finish with its factory.
2. The settings panel and the debug menu look at the input first. If a panel is open, the factory stands still.
3. What is left of the input becomes commands, and the ticks that are due are computed.
4. The [rings](I4sim-playing#rings-around-a-mover) are brought up to date: which movers got stuck, came free or finished an order since the last frame?
5. The floor is drawn, with each mover between its last two positions, and the rings on top, in the [view](Shared-views) you chose.

For step 4 the class `Feedback` remembers of each mover whether it was stuck or broken in the previous frame, and compares. It does not read the list of stalls, because that keeps only the last 64 and could lose the end of one. The price is that a stall that begins and ends within one frame gives no ring. The simulation knows nothing of the rings, so a run comes out the same with and without them.

The controller has three parts. `BlueprintSession` owns the simulation and its clock: load, restart, run. `ViewControl` owns what you look at: camera, layers, selection. `ControllerMenu` has the rows of the debug menu, which act on the other two.

A new floor is first built completely, beside the old one, and only then replaces it. If a file is broken, you keep the floor you had. A selection does not survive a restart, because it points to a mover of the simulation that is gone.

## Execution

The rules of the factory itself each have their own page:

- [From order to product](I4sim-production): choosing a station and a mover, and the states of both.
- [How a mover moves](I4sim-motion): routes, steering profiles, and the systems of one step.
- [Keeping movers apart](I4sim-safety): the safety stop and guaranteed avoidance.
- [Traffic policies](I4sim-traffic): junctions, corridors and backing out of one.
- [Parking and leaving](I4sim-parking), [when a mover gets stuck](I4sim-stalls), and [passing head-on](I4sim-passing).

## The loader

A blueprint is a file that anyone may write, so the loader trusts nothing in it. It checks the names of the models, the sizes, the numbers and the ids, and a mistake ends in a message with the path of the file and the reason, never in a crash. A [fuzzer](I4sim-tests-fuzzing) tries to prove the opposite.

A few limits keep a file from taking all memory: at most 8 MiB, 10,000 movers and producers, and a million cells. Property names may be in upper or lower case, and ids may be numbers or text. A group in the file, such as a row of equal movers, is expanded while loading.

A station may stick out beyond the floor, as in some of the original layouts, but the square where a mover stands to be served has to lie on it. The [blueprint guide](I4sim-blueprints) describes the format.
