# Blueprints

The floors i4sim loads: the five originals from the C# reference, the showcase scenes, and the format of a blueprint's `scenario` section.

## Table of contents

- [Visual overview](#visual-overview)
- [Contents and use](#contents-and-use)
- [Showcase scenes](#showcase-scenes)
- [Scenario section format](#scenario-section-format)

[Parent guide](https://github.com/SMB-M87/Kinetra-Lab/wiki/I4sim) · [Project overview](../../../README.md) · [Documentation index](https://github.com/SMB-M87/Kinetra-Lab/wiki/Home)

## Visual overview

Packaged blueprints must travel with relocated executables; explicit paths select custom inputs.

```mermaid
flowchart LR
    Source["blueprints/*.json"] --> Copy["CMake resource copy"]
    Copy --> Adjacent["i4sim-blueprints beside executables"]
    Adjacent --> Catalog["Blueprint screen: catalog discovery"]
    Showcase["showcase/*.json"] --> Copy
    Custom["--blueprints DIR"] --> Catalog
    Catalog --> Loader["Blueprint loading and validation"]
    Direct["--blueprint FILE"] --> Loader
    Loader --> Sim["Factory simulation"]
    Loader -->|"scenario section, if any"| Setup["apply_scenario: motion, workload, goals, shuttle"]
    Setup --> Sim
```

## Contents and use

Five JSON files are copied from the C# reference, unchanged apart from their cap: `1680x960+`, `1680x960-`, `3840x2400`, `4320x2400` and `8640x4800`. The reference's `MAS-demonstrator` is not in the catalog; the tests keep it as the [fixture](https://github.com/SMB-M87/Kinetra-Lab/wiki/I4sim-tests#suites) `test-environment` in `labs/i4sim/tests/`, unchanged apart from its file name, its `name` and its cap. The reference's `H` layout became the [h-crossing](#showcase-scenes) showcase scene, without its stations, and its seven city aliases of these layouts are not bundled. CMake copies these resources to `i4sim-blueprints/` beside the application and launcher executables. Keep that directory with a relocated executable. Pass `--blueprints DIR` for a custom catalog or `--blueprint FILE` for a direct load.

A blueprint's optional `timeCap` is the simulated time in seconds after which a run finishes: the tick whose step reaches it is the last. The reference's `tickCap` counted ticks; since the [physical time step](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-29-i4sim-physical-time-step) the loader refuses it with a message that names `timeCap`, so an old file does not run without its cap. The bundled files carry the reference's caps converted at its 200 ticks per second: 18,000 seconds (3,600,000 ticks), and 50 seconds (10,000 ticks) for `1680x960-`.

The loader reads files that others made, so every part has a limit, and a file over one is refused with the reason:

| Part | Limit |
| --- | --- |
| File | 8 MB |
| Cells | 1,000,000; i4sim opens a floor of at most 10,000 for editing or from OPEN A FILE, with cells of at least 1 mm on each side |
| `cellSize` | 10,000 mm on each side, and one side at most 10,000 times the other |
| `moverMaxExtent` | 10,000 mm |
| Movers, producers and `forbiddenZones` | 10,000 of each |
| `moverGroups`, `producerGroups` | A `dimension` with room for at most 10,000 units in a row or column |
| `forbiddenZones` together | 10 times the floor's area |
| `id` | 100 characters |

A `name` over 100 characters is not refused but cut off there.

The five originals are the top-level files; discovery does not descend into subdirectories, so the catalog test finds exactly five.

## Showcase scenes

The files in [showcase/](showcase/) are small traffic scenes that double as test fixtures. The blueprint screen lists them as cards of their own, sorted by file name: after NEW FLOOR, OPEN A FILE and your own floors, and before the five originals; `--blueprint FILE` and the batch mode `--ticks` apply them the same way.

| File | Shows | Scenario | Repeat |
| --- | --- | --- | --- |
| [junction-crossing.json](showcase/junction-crossing.json) | Junction traffic: one mover waits until the other has crossed | Reciprocal, no path planning, junction traffic | Shuttle |
| [corridor-passing.json](showcase/corridor-passing.json) | Corridor traffic: opposing movers take turns through a one-lane corridor | Reciprocal, no path planning, corridor traffic | Shuttle |
| [corridor-recovery.json](showcase/corridor-recovery.json) | Corridor retreat: movers meet head-on inside the corridor and one backs out | Reciprocal, no path planning, corridor traffic | Restart |
| [predictive-passing.json](showcase/predictive-passing.json) | Predictive passing: movers on a head-on course agree on sides | Reciprocal, no path planning, no heatmap costs, predictive passing | Shuttle |
| [h-crossing.json](showcase/h-crossing.json) | H crossing: four movers swap corners by steering alone ([below](#h-crossing-and-make-way)) | Reciprocal, no path planning, force 24,000 mm/s², horizon 0.9 s | Shuttle |
| [make-way.json](showcase/make-way.json) | Make way: a parked mover yields to one that passes ([below](#h-crossing-and-make-way)) | Reciprocal, no heatmap costs, make way | Shuttle |

The first four scenes switch path planning off, because each is about a rule for movers that meet. Movers that drive by plans on reserved space agree on their way beforehand, and the rule would never act.

### H crossing and make way

- H crossing: the four corner movers of the original `H` layout swap diagonal corners through the middle bar without path planning. The hall is one cell higher than the original, so the bar is three cells high instead of two. Each steers straight at its goal, slides along the walls in its way and avoids the others by steering alone.
- Make way: a mover drives through a one-cell lane in which another mover is parked; the stall detector notices the stalled mover and the parked one yields into the side bay below the lane, then parks again, on the way out and on the way back.

The [README's i4sim section](../../../README.md#i4sim) shows one cycle of each scene as a looping clip.

Every scene disables the workload, gives its movers goals and repeats, so the traffic situation shows again and again. A mover without a goal stays parked, as the blocker in the make-way scene does, and does not shuttle:

- **Shuttle:** the movers drive back and forth between their start and their goal. A mover that arrives waits until the others have arrived too; after `shuttle_pause_seconds` (two seconds, 400 ticks at the default step) all turn at once, so every leg meets the same way. A waiting mover that shuts another in steps aside and comes back before all turn: at its start when make way or the wait-for graph is on, at its goal only with reservations. The simulation turns them inside its tick, so a replay and the batch mode `--ticks` shuttle identically.
- **Restart:** corridor recovery cannot drive back. Its movers start inside the corridor, and on the way back the first mover admitted would park inside it and block the other for good. After every mover has stood still for the same pause (so a restarting scene needs the workload off), the session rebuilds the scene from its blueprint, as `R` does, but keeps the speed and keeps it running. The batch mode does not restart.

## Scenario section format

A blueprint may carry one optional `scenario` object. `load_blueprint` ignores it; `load_scenario` in [scenario.h](../include/i4sim/blueprint/scenario.h) reads it and `apply_scenario` configures a `Simulation` with it and leaves its pause state unchanged; a new simulation starts paused, and the graphical session runs a blueprint with a scenario as soon as it loads it. Property names are case-insensitive like the rest of the blueprint, but unknown names anywhere inside the section are rejected, so a misspelled setting fails instead of being ignored.

```json
"scenario": {
  "description": "Junction traffic: two movers reach one crossing; one waits until the other has passed.",
  "motion": {"profile": "reciprocal", "pathPlanning": false, "junctionTraffic": true},
  "workload": false,
  "repeat": "shuttle",
  "goals": [
    {"mover": "west", "position": {"x": 1100, "y": 700}},
    {"mover": "north", "position": {"x": 700, "y": 1100}}
  ],
  "disruptions": [
    {"seconds": 20, "mover": "APM4220_west"},
    {"seconds": 30, "producer": "Kuka_1"},
    {"seconds": 40, "producer": "Kuka_1", "repair": true}
  ]
}
```

| Property | Type and default | Meaning |
| --- | --- | --- |
| `description` | string, empty | Drawn above the statistics while the scene runs: on one line where it fits, wrapped in a narrow window, and cut off with `...` where it would reach the toolbar |
| `motion.profile` | `reciprocal` (default), `original` | Steering profile |
| `motion.pathPlanning` | boolean, `true` | A* routes over the grid cells; `false` sends each mover straight at its goal, as PLANNER → OFF does |
| `motion.heatmap` | boolean, `false`; `true` under `original` | Congestion costs in route planning |
| `motion.parkingTraffic`, `makeWay`, `departureCheck` | boolean, `true`; `false` under `original` | Coordination features, as in DEBUG → TRAFFIC; a value named here stays when PROFILE changes |
| `motion.recovery`, `junctionTraffic`, `corridorTraffic`, `predictivePassing`, `rightOfWay` | boolean, `false` | Coordination features, as in DEBUG → MOTION and TRAFFIC |
| `motion.speed`, `motion.force`, `motion.horizon` | positive numbers, `400`, `24000`, `0.16` | Top speed in millimeters per second, acceleration in millimeters per second squared, prediction horizon in seconds (at most 1024 steps: 5.12 s at the default step) |
| `motion.stepsPerSecond` | whole number from 1 to 100,000, `200` | Steps per simulated second: the length of one tick. Every rule of the simulation is in seconds, so a finer step simulates the same factory more finely |
| `workload` | boolean, `true` | Automatic product workload |
| `repeat` | `none` (default), `shuttle`, `restart` | How the scene repeats once its movers have arrived; see [Showcase scenes](#showcase-scenes) |
| `goals[].mover` | string | The mover's `id` from the `movers` array, without the model prefix the loader adds |
| `goals[].position` | `{x, y}` in millimeters | Center of the goal, unlike blueprint positions, which are top-left corners |
| `disruptions[].seconds` | number, 0 or more | Simulated time at which the disruption applies, at the first tick boundary at or after it |
| `disruptions[].mover`, `disruptions[].producer` | string, exactly one of the two | The full `id` of the mover (with its model prefix, `APM4220_west`) or producer it breaks or stops, or its index in the blueprint |
| `disruptions[].repair` | boolean, `false` | `true` repairs the mover or starts the producer again instead |

A wrong type or an out-of-range number fails like an unknown property, with the file name. A disruption that names neither or both of `mover` and `producer`, or a target the blueprint lacks, fails the same way. A goal that names no mover, names several (the same `id` under two models), or that `Simulation::move_to` (or `Simulation::shuttle`) rejects (a blocked cell, no room in the cell, no route) makes loading the scene fail with the file name and the cause; the blueprint screen shows the error and stays open.

