# i4sim's rules in seconds

i4sim computes the factory in ticks, and STEP in the debug menu sets how many go into a simulated second: from 25 to 3,200, 200 by default. This page tells how the rules keep their meaning at each of them, and what to watch for when you add one.

## Table of contents

- [The rules](#the-rules)
- [When a step is longer than the time](#when-a-step-is-longer-than-the-time)
- [Adding a rule](#adding-a-rule)

[Changing i4sim](I4sim-changing) · [i4sim](I4sim) · [Documentation index](Home)

## The rules

A rule such as "a mover without progress for 120 ticks is stuck" is right only for one length of tick. Compute with smaller steps, and the factory would lose its patience sooner. So every rule with a time or a length is written in seconds and millimeters, in one place: [simulation_constants.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/simulation_constants.h). `per_tick_settings()` converts them to steps. A wait or a time limit lasts at least one step. The ones you meet most:

| Rule | Value | What it decides |
| --- | --- | --- |
| `stall_seconds` | 0.6 s | How long without progress counts as stuck |
| `replan_seconds`, `obstruction_seconds` | 0.5 s | When a route is planned again or refined around parked movers |
| `right_of_way_seconds` | 2.4 s | The longest right of way |
| `stranded_seconds` | 1.2 s | When a mover that stepped aside goes back to work |
| `departure_wait_seconds`, `make_way_timeout_seconds` | 6 s | The longest wait to depart; the longest trip that clears nothing; the longest a mover tries to get back to [a goal given by hand](I4sim-stalls#a-mover-at-a-goal-you-gave) |
| `passing_timeout_seconds`, `passing_resume_seconds` | 1.2 s, 0.1 s | When a passing plan gives up; how long a lane has to be free |
| `heatmap_period_seconds` | 0.05 s | How often the heatmap is refreshed |
| `processing_seconds` | 5 s | One step of a recipe |
| `clearance_mm` | 2 mm | The gap in checks of a route and in avoidance |
| `arrival_distance_mm`, `same_point_mm` | 0.1 mm, 0.05 mm | When a mover has arrived; when two places are the same |
| `stop_speed_mm_s` | 10 mm/s | Below this a mover stands still |
| `negligible_cut_mm_s` | 2 mm/s | A cut by the safety stop up to this size does not count as a stop |

## When a step is longer than the time

Steering corrects a mover's speed over a *response time* of 5 milliseconds (`response_seconds`). That is exactly one step at 200 steps per second, but only half a step at 100 and an eighth at 25. Unlike a wait, it is kept as such a fraction.

A *linear* correction divides the missing speed by the response time. With half a step it corrects twice too much, so the speed swings to the other side in every step. The mover never comes to rest at its goal, and the factory finishes nothing. **So a linear correction takes at least one step:** the mover then has the speed it wants at the end of that step, which is the fastest correction that cannot overshoot.

The [steering profiles](I4sim-motion#steering-profiles) differ in this:

- **Improved** corrects exactly, along a curve that never overshoots, so it works with the fraction.
- **Original and Reciprocal** correct linearly, over `PerTickSettings::linear_response_time()`, which is never less than one step.
- **The RVO experiment** corrects linearly over the fraction itself, and so [finishes no products](I4sim-differences#open-points) at 100 steps per second and fewer.

If you write steering that divides by a time, use `linear_response_time()`, not `response_time`. From 200 steps per second up the two are equal, so a test at the default step does not notice the wrong one. The cases in `simulation_tests.cpp` that run at 25, 50 and 100 do.

## Adding a rule

Write a new rule in seconds or millimeters too. It then has to pass the [convergence check](I4sim-tests-checks#convergence-checks), which compares short steps with long ones.

Lengths and speeds have one more duty: multiply them by the blueprint's `length_scale`. It is 1 for every file. The tests use it to require exactly the same run from a factory eight times as large ([scaling](I4sim-tests-metamorphic#a-larger-factory)). A length without the factor breaks that test. Tolerances against rounding are the exception, because Kinetra derives them from the numbers it compares.

**A measured time follows the step too.** STEP can change during a run, so ticks divided by the current step rate give a wrong time. Let each tick add its own length, as `contact_seconds` does, or ask `Simulation::time_at()` when a tick was.
