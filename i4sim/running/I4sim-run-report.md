# Reading i4sim's run report

After an hour of factory time, was it a good hour? The report answers that on one screen: how much was made, how long movers stood waiting, where the crowds were, and what went wrong. A run without a window writes the same numbers to a file.

## Table of contents

- [Opening it](#opening-it)
- [What it shows](#what-it-shows)
- [What a run counts](#what-a-run-counts)
- [The summary file](#the-summary-file)
- [In the code](#in-the-code)

[i4sim](I4sim) · [Documentation index](Home)

## Opening it

Press REPORT on the toolbar, or `P`. The factory pauses, and the report covers the run so far. CONTINUE or `P` closes it again and the run goes on.

Every blueprint has a time cap, for most of the bundled floors five simulated hours. When the run reaches it, the report opens by itself, once, with the title RUN COMPLETE. Its button then says CLOSE and not RESTART. A click beside the report counts as that button, and a restart there would throw your result away by accident. Close it and press `R` when you do want to start again.

The toolbar above the report is the exception: a press on `?`, SETTINGS or [GIF](Launcher-overlays-gif) leaves the report open. With `?` on you can read what each part means, and nothing closes the report until you [press `?` again](Shared-cards#who-gets-the-press).

## What it shows

**Under the title** stands which floor it was and how long it ran. Did you [change the floor on the way](I4sim-editor-paused-run)? Then two floors made these numbers together, and a line says so: "Floor changed at 0:42.", or "Floor changed 3 times, last at 4:10."

**The figures at the top** are the short answer: products finished, products per hour, contacts, safety stops, stalls and the longest one, the share of all mover time spent waiting, and the number of movers.

**Throughput over time** shows in which part of the run the products came out. It cuts the run into equal pieces and picks the smallest piece that gives at most 48 of them. A run of ten minutes is cut into pieces of 30 seconds, a run of five hours into pieces of 15 minutes.

**The busiest places** is a map of the floor in the colors of the heatmap layer: it shows where movers spent their time, summed over the whole run. A crowd in front of one station shows at a glance.

**The movers that waited most** and **the longest stalls** name four of each. A *stall* is a mover that wants to go somewhere and gets no closer. A line reads for example `0:00:10  M2 near Kuka_1 · 2 s · blocked by M4`: when it began, which mover, the nearest producer, how long it took, and why.

The reason is what the [stall detector](I4sim-stalls#noticing-a-stall) found at the start: *blocked by*, *head-on with* or *pushed back by* another mover, or *back and forth*. When it found none, the line ends at the length. A stall that has not ended says *still on*, and its reason begins with *first*, as in *first blocked by M4*, because that mover may have left since. In a window so small that the reasons would push a whole section off the report, all stall lines leave them out. The stalls of a mover that you deleted stay in the count, but no longer have a line.

**Disruptions** appears once you have broken something. It lists the latest four and tells whether the floor came back to its old pace ([how the floor recovers](I4sim-disruptions#how-the-floor-recovers)). A broken mover or stopped station that you deleted reads *deleted at*, not *repaired at* or *started at*.

## What a run counts

The run collects all this whether you ask for it or not, and none of it influences a decision:

- **Presence.** Every tick, each mover adds one to the floor cell it is in. These are whole numbers, so they are exact, and they have nothing to do with the heatmap that routes use.
- **Stalls.** The run keeps the 64 longest stalls in full and counts all of them.
- **Time.** You may change the length of a tick halfway through a run. The simulation remembers each change, so it can still say at which second any tick happened.

## The summary file

`--ticks` with `--output DIR` writes `DIR/summary.json` ([running without a window](I4sim-command-line#without-a-window)). It is written in one go, so a program that reads it never finds half a file.

| Part | Holds |
| --- | --- |
| The totals | `blueprint`, `ticks`, `seconds`, `stepsPerSecond`, `finished` (the time cap was reached), `completed` products |
| Contact and waiting | `contactTicks`, `collisions`, `safetyStops`, `safetyStopTicks`, `waitingShare` |
| `throughput` | `binSeconds`, and in `finished` the products per piece of the run |
| `presence` | `width`, `height` and `cellSize` of the floor's grid, and `ticks` per cell, row by row |
| `stallCount`, `stalls` | How many there were, and the longest: `mover`, start and length in ticks and seconds, `ongoing`, `reason`, `blocker`, `position`, and the producer it was `near` |
| Per mover | `distance` in millimeters, `idleTicks`, `transportTicks`, `interactions`, `waitingSeconds`, `contactTicks`, and `blocked` if it is broken |
| Per producer | `interactions`, `processingTicks`, `idleTicks`, its `queue`, and `blocked` if it is stopped |
| Per product | `kind`, `step` in its recipe, `state`, when it was `created` and `finished`, and its transport and processing time |
| `disruptions` | Only when there were any: what, when, and the numbers of the recovery |

The file does not say that a floor changed, because a run without a window cannot change it.

Two things to know before you compare files:

- **Most counts are in ticks**, and a tick has the length of the run's step. Convert them with `seconds` and `stepsPerSecond` before you compare runs with different steps.
- **`collisions` counts contacts that began**; `contactTicks` counts how long they lasted, in ticks per pair.

A product's `state` is a number, in the order waiting, transporting, queued, processing, completed. Completed products come first in the list, then the open ones.

In a recovery every number that does not exist is `null`. That happens for example when nothing had been finished before the disruption, so there is no old pace to compare with.

## In the code

The report is one function, `run_report`, which takes a simulation and returns a `RunReport` ([run_report.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/run_report.h)). The screen and `Simulation::summary()` both read that one result. They cannot disagree, because nobody counts a second time.

The simulation itself never writes a file. `summary()` returns the text, and the program writes it. The screen is Kinetra's end screen, which every lab uses, filled by `end_report_screen` in [end_report.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/presentation/end_report.h). It takes the report once, when it opens.

What the report counts is part of a [snapshot](Shared-diagnostics#snapshots) too, so a run that is stored and restored halfway still gives the report of the whole run.

Comparing a report with that of an earlier run, and saving it as a picture, do not exist yet. To see two settings next to each other, use [side by side](I4sim-comparison).
