# How fast the labs run

How much of the computer does each lab need, and what does it spend that on? This page answers both for Demo, i4sim and Dotio, and lists what could still be made faster. If you want to know whether your own change made something slower, go to [measuring a change](Shared-performance-measuring).

## Table of contents

- [Current state](#current-state)
- [Demo](#demo)
- [i4sim](#i4sim)
- [Dotio](#dotio)
- [Hotspots](#hotspots)
- [Open points](#open-points)

[Documentation index](Home) · [Project overview](Project-overview) · [Issues](https://github.com/SMB-M87/Kinetra-Lab/issues)

Subpages: [Measuring a change](Shared-performance-measuring) · [Performance log](History-performance-log)

## Current state

All three labs run with plenty of room at their normal settings. These times are for one tick, without drawing, on one core of the Intel Xeon at 2.3 GHz that serves as [reference machine](Shared-performance-measuring#the-reference-machine):

| Lab | Situation | Time per tick | What that means |
| --- | --- | --- | --- |
| Demo | 48 agents, the default | About 0.17 ms | At 480 ticks per second, four times real time: 0.08 s of every second |
| Demo | 240 agents | About 1.4 ms | At the same speed: 0.68 s of every second |
| i4sim | 106 movers, the largest floor | About 0.07 ms | At its default 200 ticks per second: 1.5% of a core |
| Dotio | An average tick | 0.055 ms | 0.3% of a frame at 60 pictures per second |

i4sim's movers can also agree beforehand who passes whom. That *predictive passing* costs more: about 2.5% of a core instead of 1.5%.

Two limits hide behind these averages. In i4sim a factory fills up, so a run of a million ticks reaches about 9,800 ticks per second, fewer than its first minutes suggest. And Dotio has one moment that takes about 8 ms, half a frame: [an enemy that looks for cover and finds none](#dotio).

The numbers were measured on different days and scaled to the reference machine. Take them as sizes, not as promises. Evo measures itself: `kinetra_evo --speed-table` prints how fast a tick runs with 100 to 3,000 creatures.

## Demo

The world holds more than its agents: with 48 of them 489 bodies, with 240 of them 681, of which 362 are terrain that never moves. What costs most depends on the size of the crowd.

| Part of a tick | 48 agents | 240 agents |
| --- | --- | --- |
| Moving bodies and solving collisions | 54% | 26% |
| Steering the agents | 31% | 69% |

**In a small group the physics leads.** Each tick is computed in two halves, and each half goes over the bodies seven times: once to see what a body would run into and six times to push overlaps apart. For each pass the engine needs to know who is near whom, and it makes a new index of the moving bodies each time, at least fourteen times a tick. The terrain has an index of its own that is made again only when it changes.

**In a crowd steering leads.** Every agent asks twice per tick what is around it, once for neighbors and once for terrain. The first question covers the whole distance it looks ahead, so in a crowd it finds many others and has to weigh each. That weighing, the mutual avoidance, takes 23% at 240 agents and the searching 29%.

## i4sim

The largest floor, 8640 by 4800 with 106 movers, takes most of the time in the benchmark, so its shares are the ones that count:

| Part of a tick | Default | With predictive passing |
| --- | --- | --- |
| Choosing how each mover steers | 39% | 25% |
| Agreeing who passes whom | – | 30% |
| Finding the neighbors of each mover | 18% | 15% |
| Pushing apart what overlaps | 15% | 11% |
| Planning the products | 13% | 8% |
| Making the index of who is where | 4% | 2% |

Most of the steering goes to one method, which tries a series of moments ahead and tests where a mover and its neighbor would overlap (`kinetra::priority_steer`). It tests only the moments at which the two *can* overlap.

Pushing apart tests every pair of movers, 5,565 of them on this floor. That grows with the square of the number of movers, so on a floor much larger than this one it would become the first problem.

## Dotio

An average tick is cheap. In the standard experiment, in which a script plays, it is spent like this: 41% on crates and other loose things against everything they may touch, 20% on moving the enemies and keeping them apart, 5% on enemies that appear and disappear at the edge.

The risk is not the average but one spike. [An enemy that has to reload](Dotio-enemies) looks for a cell where the player cannot see it. If there is none, it has looked at every cell it can reach before it knows that, and for each it checks the line of sight. That takes about 8 ms. It does not search again until its own cell, the player's cell, its fear or the walls change. So a player who circles a cornered enemy pays for one search per cell. `kinetra_dotio_cornered_benchmark` measures exactly this case.

## Hotspots

A *hotspot* is a place where a run spends enough time to be worth work. Eighteen have been found and dealt with; the [performance log](History-performance-log) lists them with their gains. Together they made a tick of Demo and i4sim several times faster.

Most of the gains came from one of three ideas, which are worth trying first on a new one:

- **Do not compute the same thing twice** in a tick, such as the bounds of a mover for every pair it is in.
- **Do not keep an index of things that did not move.**
- **Do not compute what nobody looks at**, such as the forces that only the debug layer shows.

Not every large share is a hotspot. The loose things in Dotio take 41% of a tick, but a tick is 0.3% of a frame: there is nothing to win.

## Open points

- **Drawing is not measured.** All runs here are without a window, on a cloud machine. Neither drawing nor the desktop computer the labs are made for (Artix Linux) is in the numbers. How even Demo looks at 480 ticks per second has to be judged by playing it, with the graph of frame times on.
- **i4sim's next candidates**, from the last profile on the 3840 by 2400 floor: looking around each mover takes 20% including the search for neighbors, resolving contacts 15%, steering 13%, and planning products 8.5%, half of it for finding routes. On the largest floor making the index has become 19%.
- **Watching for stuck movers** takes i4sim 7%, most of it in the engine, which still reads every mover on every tick. The ideas for that are in the [design of the stall detector](https://github.com/SMB-M87/Kinetra/wiki/2026-11-29-stall-progress#open-points).
- **Dotio's failed search** still costs about 8 ms, once for each new cell of a cornered enemy or the player. A limit on the cells it looks at would cap that. The price is that an enemy in an open area would miss cover that is far away ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-28-dotio-shelter-search#open-points)).
