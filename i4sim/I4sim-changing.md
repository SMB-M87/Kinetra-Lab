# Changing i4sim

This page tells where each kind of change goes, which test should notice it, and which properties of the code must stay true. Most of these come down to one thing: the same seed has to give the same factory, every time.

## Table of contents

- [Where to change what](#where-to-change-what)
- [The same run every time](#the-same-run-every-time)
- [Rules in seconds](#rules-in-seconds)
- [Who may change what](#who-may-change-what)
- [Snapshots](#snapshots)
- [Pitfalls](#pitfalls)

[i4sim](I4sim) · [How i4sim is built](I4sim-architecture) · [Documentation index](Home)

## Where to change what

| You want to | Change | Checked by |
| --- | --- | --- |
| Add a key | A `FactoryAction` in `bindings()`, used in `FactoryController::handle_keys` | `controller_tests.cpp` |
| Add a row to the debug menu | The section's function in `controller_menu.cpp`, and its card | `controller_tests.cpp` |
| Add a layer | A `Layer`, its row, its card, and the drawing in `world_view.cpp` | The explain and graphics suites |
| Give another moment a ring | A `FeedbackMoment`, found in `Feedback::observe`, and its color in `feedback_color` | `feedback_tests.cpp`, `palette_tests.cpp` |
| Add a step to a motion tick | A type with `run`, in the right place of its list in `motion_step.h` | The golden lines |
| Add a setting or policy | `MotionSettings`, the part that uses it, `configure_motion`, a menu row, and `scenario.cpp` | Cases in the simulation suite, and a showcase scene that shows it |
| Add a setting to compare | A `CompareChoice`, with its name, its value and its card | `compare_tests.cpp` |
| Add a field to blueprints | `blueprint.cpp`, `blueprint_format.cpp` and the [blueprint guide](I4sim-blueprints) | The loader cases, `floor_format_tests.cpp` |
| Add an edit or a problem to [the editor](I4sim-editor) | `floor_edit.cpp` or `floor_problems.cpp`, its sentence in `floor_draft.cpp` | `kinetra_i4sim_floor` |

Changing a field of a blueprint changes a file format. The five bundled originals stay as they are.

What the tests expect depends on the kind of change:

- **Restructuring the code** may change nothing. Every [golden line](I4sim-tests-golden) stays the same, and the [standard experiment](I4sim-tests-experiments#the-recording) equals its recording.
- **Changing behavior** changes those lines. Print the new ones, and explain in the commit why they are different.

## The same run every time

The same blueprint, seed, settings and commands give the same run, tick for tick. Every comparison between two policies rests on that. The [rules for every lab](Labs#determinism) apply; for i4sim these come on top:

**One picture per tick.** Every decision in a tick looks at the same positions, and movers are handled in a fixed order.

**Exact arithmetic.** The compiler may not rearrange floating-point calculations, so no fast-math and no fused multiply-add. The golden lines hold every position to the last bit.

**Watching decides nothing.** The stall detector, the event log, the counts for the report, the comparison and the drawing never change a decision.

**Work happens in floor coordinates**, counted from the top-left corner of the floor. Where the floor lies in the world matters only for drawing. A floor far away is therefore simulated as precisely as one close by.

## Rules in seconds

A rule such as "a mover without progress for 120 ticks is stuck" is right only for one length of tick. Compute with smaller steps, and the factory would lose its patience sooner. So every rule with a time or a length is written in seconds and millimeters, in one place: [simulation_constants.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/simulation_constants.h). `per_tick_settings()` converts them to steps, at least one step each. The ones you meet most:

| Rule | Value | What it decides |
| --- | --- | --- |
| `stall_seconds` | 0.6 s | How long without progress counts as stuck |
| `replan_seconds`, `obstruction_seconds` | 0.5 s | When a route is planned again or refined around parked movers |
| `right_of_way_seconds` | 2.4 s | The longest right of way |
| `stranded_seconds` | 1.2 s | When a mover that stepped aside goes back to work |
| `departure_wait_seconds`, `make_way_timeout_seconds` | 6 s | The longest wait to depart; the longest trip that clears nothing |
| `passing_timeout_seconds`, `passing_resume_seconds` | 1.2 s, 0.1 s | When a passing plan gives up; how long a lane has to be free |
| `heatmap_period_seconds` | 0.05 s | How often the heatmap is refreshed |
| `processing_seconds` | 5 s | One step of a recipe |
| `clearance_mm` | 2 mm | The gap in checks of a route and in avoidance |
| `arrival_distance_mm`, `same_point_mm` | 0.1 mm, 0.05 mm | When a mover has arrived; when two places are the same |
| `stop_speed_mm_s` | 10 mm/s | Below this a mover stands still |
| `negligible_cut_mm_s` | 2 mm/s | A cut by the safety stop up to this size does not count as a stop |

A new rule goes the same way, and then has to pass the [convergence check](I4sim-tests-checks#convergence-checks), which compares short steps with long ones.

Lengths and speeds have one more duty: multiply them by the blueprint's `length_scale`. It is 1 for every file. The tests use it to require exactly the same run from a factory eight times as large ([scaling](I4sim-tests-metamorphic#a-larger-factory)). A length without the factor breaks that test. Tolerances against rounding are the exception, because Kinetra derives them from the numbers it compares.

**A measured time follows the step too.** STEP can change during a run, so ticks divided by the current step rate give a wrong time. Let each tick add its own length, as `contact_seconds` does, or ask `Simulation::time_at()` when a tick was.

## Who may change what

- **Views read, commands change.** Outside the simulation you get only read-only views. Every change is a command of `Simulation`.
- **Only `Goals` changes a goal**, and only `Production::enqueue()` and `dequeue()` change a queue.
- **A trip and a route belong together.** A mover has a route exactly as long as it is moving, and the last point of the route is its destination.
- **A disruption comes in through one door**, `Simulation::disrupt`, between two ticks. No route enters a closed aisle from outside, and a rushed product never passes the one being worked on.
- **B follows A.** In a comparison B differs in the chosen setting only, is on the same tick after every frame, and has every disruption that A has.
- **The logic stays without a window.** It uses `Kinetra::Simulation` and of the shared Lab code only `input.h` and `debug.h`.
- **The look is the theme.** Colors, corners and spacing come from [theme.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/presentation/theme.h), as in [every lab](Shared-look#its-look-is-its-theme).
- **The strength of the rings is a preset.** How long they last and how far they grow comes from `feedback_tight` in Kinetra's [motion.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/view/motion.h). i4sim adds no numbers of its own, and it never shakes the picture, flashes or enlarges a mover: you watch it rather than play it, and the size of a mover is a measurement.

Calls on the controller that need a simulation require `loaded()`. After a load, a restart or a close, a reference you kept to `simulation()` is no longer valid.

## Snapshots

A [snapshot](Shared-diagnostics#snapshots) stores a run so that it can go on later as if nothing had happened. It holds the blueprint, the seed and the settings, and after them everything that has changed while running.

If you give a part a member that changes during a run, store it as well, in the part's `store_state()` ([state.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/src/simulation/state.cpp)), and take it along to [a changed floor](I4sim-floor-change#invariants-and-contracts). You cannot forget it unnoticed: a test restores a run, lets both go on, and compares their complete state.

What you add also changes the text of a snapshot, and the repository keeps one, [pinned.snapshot](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/tests/records/pinned.snapshot). A test reads it and must write back the same bytes, so the format never changes by accident. When you change it on purpose, raise the numbers in `snapshot.h` and in the state headings, for unchanged and changed floors, so that older snapshots are refused, not misread ([snapshot.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/src/simulation/snapshot.cpp)). Then store the same scene again as the new file.

Each kind of run has its own heading, and all are read: 6 for an unchanged run, 7 for a run whose floor changed, and 8 for a run with a [planning switch](I4sim-planning#the-switches) on. Two more are not on `main` yet: 9 for a run whose movers [drive by their plans](I4sim-planning-routes), and 10 for one whose movers [share their parking places](I4sim-parking-demand), with or without plans. What only a switched-on part remembers is stored under 8, 9 or 10, so an ordinary snapshot stays the same to the last byte.

A stored run also carries a *fingerprint*, one number computed from what decides how it goes on. When it does not match after restoring, the snapshot is refused. Counts for the report are stored but are not part of the fingerprint. Disruptions are, once there is one.

## Pitfalls

**Up is not up.** On the floor Y points down, as in the blueprint; in the camera's world it points up. Convert at the camera with `flip_y`, and never inside the simulation.

**Lines get thicker when you zoom.** Divide the width of a line drawn in the world by the zoom.

**What is drawn later lies on top.** The order of drawing is the order of the layers.

**No test knows how the picture should look.** Save a frame with the environment variable `I4SIM_CAPTURE` and compare.

**Diagnostics cost time.** Forces and aids are computed only when shown. If you add one, make sure it can also be filled in while the factory is paused, as `RefillDiagnostics` does.
