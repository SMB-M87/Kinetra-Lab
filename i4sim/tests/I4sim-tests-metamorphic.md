# A factory turned, moved and relabeled

Turn a factory a quarter turn and everything should happen as before, only turned. Nobody knows beforehand how many products a floor *should* make, but we do know that it should not depend on where north is. A test that uses such knowledge is called *metamorphic*. This page tells which of these hold for i4sim and which, surprisingly, do not.

## Table of contents

- [What is changed](#what-is-changed)
- [What holds](#what-holds)
- [Why the direction matters after all](#why-the-direction-matters-after-all)
- [Ties by the direction of travel](#ties-by-the-direction-of-travel)
- [A larger factory](#a-larger-factory)
- [Whole factories](#whole-factories)

[i4sim's tests](I4sim-tests) · [i4sim](I4sim) · [Documentation index](Home)

## What is changed

`transform.h` takes a floor and makes another one of it:

- **Turn** it by a quarter, a half or three quarters. The rectangle of a mover does not turn along, so a quarter turn is possible only on floors with square movers. A floor is never mirrored, because that would swap left and right, and with them the side on which movers pass.
- **Move** it by a whole number of cells, or very far: about a kilometer.
- **Relabel** it: put the same movers in another order. Who goes first when two are equal is decided by the number, so another order means other ties.

`metamorphic_tests.cpp` does this with the [pressure scenarios](I4sim-tests-golden#passing-under-pressure), under reciprocal and improved steering. It compares the run with the original: the same passing plans with the same end, arrival within 0.05 seconds, the closest distance within 2 millimeters, no contact, and nobody stuck. In general, [metamorphic relations](Tools-bench#metamorphic-relations) are explained with the experiment tool.

## What holds

| Change | Result |
| --- | --- |
| Moved by a few cells | Equal to the last bit |
| Moved by a kilometer | Equal to the last bit |
| Movers in reverse order | Everyone within 0.001 millimeters of the original path |
| Three quarter turns | Everyone within 0.1 millimeters of the turned path |
| A quarter or a half turn | Equal in plans and arrivals in the simple scenarios; not when a third mover interferes |

These are the results with the default settings. A [switch](#ties-by-the-direction-of-travel) makes the paths turn along as well.

That a factory a kilometer away is *exactly* the same is no matter of course. A `float` has a fixed number of digits, so the larger the coordinate, the coarser its steps: that far out they are an eighth of a millimeter. i4sim avoids it by always computing from the corner of the floor. Where the floor lies in the world is added only for drawing.

## Why the direction matters after all

Two movers drive toward each other and pass. On which side? Both sides are equally good, and something has to break the tie. By default the numbering of the cells does. Cells are numbered from the top-left corner of the floor, and the numbering does not turn along. So the original and three quarter turns choose one side, a quarter and a half turn the other.

With two movers this makes no difference to anyone. They pass, only mirrored. But if a third drives across their lanes, or stops where one of them wants to go, it matters on which side they are. Then a plan ends otherwise, and arrivals differ by up to 2.2 seconds.

The test does not hide this. Such cases have a name that begins with `finding:` and are marked as expected to fail. If one passes some day, the test reports that too, and the finding can go.

## Ties by the direction of travel

The tie can also be broken by something that does turn along: the way the mover is heading. With `route_ties_by_travel` on, a mover that can choose between equal routes keeps to its right, whichever way the floor lies. Two movers that meet, each with such a choice, then both keep right by their routes alone and need no passing plan.

The switch is a member of `NumericsSettings` in [model.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/model.h), and in an [experiment](I4sim-tests-experiments#what-an-experiment-file-says) it is `"numerics": {"routeTiesByTravel": true}`. It is off by default and has no row in the debug menu, because turning it on changes the runs the golden lines and the recording hold.

The switch reaches further than the search for a route:

| Choice between equals | With the switch on |
| --- | --- |
| A route on the grid, and whether a line on it is clear | Kinetra's [ties by travel](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation-grids#routes-of-equal-cost) |
| A [planned route](I4sim-planning-routes), of ways that arrive at the same moment | Kinetra's [same rule, in time](https://github.com/SMB-M87/Kinetra/wiki/Engine-simulation-reservations#finding-the-earliest-arrival) |
| The heatmap, when a mover's corner lies on the edge of a cell | It weighs on the cell on the side of the mover's own body |
| Where to back out of a corridor | The refuge on the right of the way back |
| Where to wait for a goal | The place on the mover's own side of the goal; of two equally far, the one on the right |

Code that searches or checks a route on the floor's grid passes `route_ties(settings)`, so that one rule holds for finding, checking and following it. `Planning` passes it for the route a mover will drive, not when it only asks whether there is one.

Some choices still go by number: which parking places are enclosed, which cells belong to a closed aisle, the finer route around parked movers, and the refuge of a mover that [makes way](I4sim-stalls#make-way) when two are equally near. With [shared parking places](I4sim-parking-demand), the place in the list also decides in which tick a mover looks whether its parking place is shut in.

With the switch on, head-on pairs follow the turned path exactly, and the scenarios with a third mover end the same after a quarter turn. One finding is left: a mover that intrudes on a lane, under improved steering, after a half or three quarter turns. That steering reacts to a difference in rounding, and the paths end up 463 millimeters apart.

Movers that drive by planned routes turn along too, but not forever. Turned by a quarter or a half, the pressure scenarios and the factory `1680x960+` stay within a millimeter of the turned path. On `3840x2400` and `4320x2400` a half turn ends up meters away within 14,200 ticks: somewhere a mover arrives a moment earlier or later, which is no tie, and from there the runs part. In another order of movers `3840x2400` stays the same that long, while `4320x2400` can part because of the look at the parking places.

## A larger factory

Another change is exact by its nature: make everything eight times as large, the floor, the movers, the speeds and the gaps. Because the factor is a power of two, a computer can do that without rounding. So the run has to be the same bit for bit, with every position times eight.

It is a sharp test for one mistake: a length in the code that is written as a bare number, and so does not grow along. `Blueprint::length_scale` is the factor, and every length and speed of the simulation has to be multiplied by it, including the ones i4sim passes to Kinetra.

The suite does this at a quarter, at 8 and at 1024 times the size, for each pressure scenario under each profile, and for `3840x2400` with its products and every policy for 120 seconds. No constant is left that does not scale.

Tolerances against rounding are not multiplied. Kinetra derives those from the size of the numbers it compares. The gap to walls of 0.001 millimeters looks like one of them, but acts as a real distance, so it does scale along. Deriving it from the coordinates as well cost improved steering 4 % of its products on `4320x2400`.

## Whole factories

In a small scenario you can follow every mover. In a whole factory a tiny difference grows until, after a few minutes, everything is somewhere else. There you can only ask whether the *outcome* stays the same.

Two [experiments](I4sim-tests-experiments) do that with the default settings: `metamorphic.json` and `metamorphic-quarter.json`. They run each floor and its changed version for ten minutes with thirty seeds, after a minute to warm up. A relation holds if the products per hour are equal within 1 %. Waiting and safety stops vary too much between seeds to decide on, so those are reported only.

| Change | Products per hour, with its interval | Verdict |
| --- | --- | --- |
| Half turn | −0.6 % [−1.0, −0.1] | Equal |
| Moved 960 mm | −0.5 % [−1.5, +0.3] | Undecided |
| Moved about a kilometer | −0.2 % [−0.6, +0.2] | Equal |
| Movers shuffled | +0.1 % [−0.3, +0.5] | Equal |
| Quarter turn | +0.1 % [−0.4, +0.8] | Equal |
| Three quarter turns | −0.2 % [−0.9, +0.6] | Equal |

These figures are of 2026-12-03, from before the simulation counted from the corner of the floor. A moved floor now gives the very same run, so its two rows would be exactly zero.

One floor does stand out. Turned by a half, `8640x4800` makes 1.9 % fewer products, in 27 of 30 seeds. The average over all floors hides that.

Choices between equals are behind it. `metamorphic-ties.json` repeats the half turn with [ties by the direction of travel](#ties-by-the-direction-of-travel). On 24 seeds of `8640x4800` the turned floor then made as many products as the original: +0.5 % [−0.0, +0.9], against −1.6 % [−2.0, −1.1] on the same seeds without the switch. On that floor as it is, the switch costs 0.3 % of the products. That was measured just before the rounding margin for equal waiting places was last widened. Which of the choices in the table closes the gap was not measured.
