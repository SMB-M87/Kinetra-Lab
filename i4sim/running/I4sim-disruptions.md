# Breaking things on purpose in i4sim

A factory that runs well on a good day tells you little. What happens when a vehicle dies in the middle of the busiest aisle? In i4sim you can cause that yourself while the factory runs, and then watch how it copes and how long it takes to get back to its old pace. Such an event is called a *disruption*.

## Table of contents

- [Four things you can do](#four-things-you-can-do)
- [A closed aisle](#a-closed-aisle)
- [A rush order](#a-rush-order)
- [How the floor recovers](#how-the-floor-recovers)
- [Scripting a disruption](#scripting-a-disruption)
- [In the code](#in-the-code)

[i4sim](I4sim) · [Documentation index](Home)

## Four things you can do

- **Break a mover.** It stops where it is and keeps its product. The others drive around it as around any obstacle. Production gives it no work until you repair it; then it goes on.
- **Stop a producer.** The station takes no new products and pauses the one it is working on. Products that were on their way look for another station.
- **Close an aisle.** Nobody may drive in anymore. Whoever is inside drives out first.
- **Rush an order.** One product goes to the front of every queue it joins.

Select a mover, a producer or a piece of free floor, and a button beside it offers what is possible: `B  BREAK`, `B  STOP`, `B  BLOCK AISLE`, and for a mover that carries a product `U  RUSH`. The keys `B` and `U` do the same, and a right click on a mover or producer breaks or stops it at once. Doing it a second time repairs, except for a rush.

Nothing is ever lost. i4sim never throws a product away, so a disruption costs time and nothing else.

## A closed aisle

An *aisle* here is a strip of free floor cells through the cell you clicked. It runs along the direction with the longer free stretch and reaches two cells each way. It is named after the cell in its middle, such as `AISLE 12,7`. Two closed aisles may overlap.

The obvious way to close an aisle is to declare its cells blocked. That would trap any mover inside, because from a blocked cell no route leads out. So the cells become very expensive instead: a weight of 4096 on top of what the route planner normally counts. A mover inside still finds a way and leaves by the nearer end. For movers outside there are stricter rules:

- A planned route that enters the aisle is refused, and routes that already cross it are planned again in the tick it closes.
- A mover may not cut a corner through it.
- A mover that steps aside for another, or backs out of a corridor, does not do so through a closed aisle.
- You cannot send a mover to a closed cell. The message is `GOAL REJECTED: AISLE CLOSED`.

This has a consequence that may surprise you. If the aisle holds the place where a station is served, that station gets nothing until the aisle opens. If the aisle is the only way for a mover to step aside, the mover behind it waits.

## A rush order

Rushing is about one product, the one the selected mover carries. In each queue it goes to the front, but behind earlier rushes, and never ahead of the product the station is already working on. When it chooses a station, it counts only the other rushes ahead of it.

A rush cannot be taken back. It ends when the product is finished. The panel then shows its *lead time*, from order to finish, beside the usual lead time of products of the same kind.

## How the floor recovers

From the first disruption on, a RECOVERY panel at the top right follows the latest one. It compares the pace now with the pace before: products finished per minute over the last minute, against the minute before the disruption. If the factory had been running for less than a minute, the window is shorter, but never under five seconds.

The floor is *back* when that pace has reached 90 % of what it was. Because the pace is measured over a whole window, the time until then can never be shorter than the window. A floor that recovers at once is therefore reported as "back within" it.

The panel is careful with what it claims. Too soon after the event it says that it is too early to compare. If nothing had been finished before, there is no old pace, and it says that too.

Beside the pace it shows what the event did: how many products a broken mover or a stopped station held up, how many routes a closed aisle changed, how many products a rush overtook. The [run report](I4sim-run-report) lists the latest four disruptions with the same numbers.

## Scripting a disruption

To break the same thing at the same moment in every run, write it in the `scenario` section of a [blueprint](I4sim-blueprints#scenario-section-format):

```json
"disruptions": [
  {"seconds": 20, "mover": "APM4220_1"},
  {"seconds": 50, "mover": "APM4220_1", "repair": true},
  {"seconds": 60, "aisle": {"x": 1200, "y": 800}},
  {"seconds": 80, "product": 14}
]
```

Each entry names its target: a `mover` or `producer` by its id, an `aisle` by a cell number or by a point in millimeters, a `product` by its number. All but a product can be repaired. The names are checked when the file loads, and an aisle must lie on free floor. A rush of a product that does not exist yet at that moment, or is already finished, is skipped.

A program that drives the factory through the [agent channel](Shared-diagnostics#agent-channel) does the same with a command:

```text
disrupt mover APM4220_1
disrupt mover APM4220_1 repair
disrupt aisle 1200,800
disrupt rush 14
```

A recorded run replays these too, whatever the size of the window was.

## In the code

A disruption is an input like any other, so a run with one can be repeated exactly. Three rules keep it that way:

- **One entrance.** The mouse, the keys, the agent channel and the scenario all call `Simulation::disrupt` ([disruption.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/disruption.h)).
- **Between ticks only.** A disruption takes effect at the start of the next tick, never halfway through one.
- **Only real changes are kept.** Breaking a mover that is already broken leaves no trace. What did change something is stored with the first tick that runs with it.

A [snapshot](Shared-diagnostics#snapshots) holds the list of applied and scheduled disruptions. It does not hold the closed aisles and rushed products themselves; restoring rebuilds them from that list.

The numbers of the recovery come from one function, `recoveries`, which the panel, the report and `summary.json` all read. In `summary.json` each disruption has a `kind` (`mover_failure`, `producer_stop`, `aisle_block` or `rush_order`), a `target`, when it began and ended, and those numbers. Disruptions are not in the event log, which holds events of movers only.
