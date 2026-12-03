# i4sim tests

The suites that pin i4sim's behavior, the demonstrations that double as fixtures, and the motion benchmark with its baseline. The module itself is explained in the [i4sim guide](../README.md).

## Table of contents

- [Suites](#suites)
- [Running](#running)
- [What the simulation suite covers](#what-the-simulation-suite-covers)
- [Golden and pressure lines](#golden-and-pressure-lines)
- [Controller suite](#controller-suite)
- [Graphics suite](#graphics-suite)
- [Crossing demonstration](#crossing-demonstration)
- [Corridor demonstration](#corridor-demonstration)
- [Passing demonstration](#passing-demonstration)
- [Motion benchmark](#motion-benchmark)
- [Sweeps](#sweeps)

[Parent guide](../README.md) · [Project overview](../../../README.md) · [Documentation index](../../../docs/README.md)

## Suites

The C++ programs are doctest suites: each `TEST_CASE` is one behavior, named after its expected outcome, and CTest registers it as `<suite>:<case>`. How to write cases is in [Kinetra testing](../../../external/Kinetra/docs/testing.md#writing-a-doctest-suite).

```mermaid
flowchart TD
    Logic["kinetra_i4sim_logic<br/>simulation, loaders, controller"] --> Sim["kinetra_i4sim (151)<br/>simulation_tests.cpp"]
    Logic --> Golden["kinetra_i4sim_golden (12)<br/>kinetra_i4sim_pressure (20)"]
    Logic --> Contact["kinetra_i4sim_contact (9)<br/>long runs without a contact"]
    Logic --> Controller["kinetra_i4sim_controller (58)<br/>controller_tests.cpp"]
    Logic --> Relocation["kinetra_i4sim_relocation<br/>relocated executable"]
    Logic --> Sweep["kinetra_i4sim_sweep (9)<br/>sweep files, threads, comparison"]
    Presentation["kinetra_i4sim_presentation<br/>session and drawing"] --> Graphics["kinetra_i4sim_graphics (15)<br/>session input and rendering"]
    Logic --> Presentation
```

*Takeaway:* everything except the session's composition and drawing is tested without a window, also with `KINETRA_LAB_BUILD_RUNTIME=OFF`.

| Source | CTest suite (cases) | Purpose |
| --- | --- | --- |
| `simulation_tests.cpp` | `kinetra_i4sim` (152) | Required behavior of the loaders and the simulation. Three cases run the motion tick's pipeline alone, on a `MotionBench` over a scene's components: it moves a fleet as `MotionStep` does with every system and step on, and SAFETY STOP and RIGHT OF WAY give the same run with the setting off as with their system switched off under the setting. One case runs two steps of a mover's move by hand: the arrival checks the neighbors where they stand now when SAFETY STOP guarded the move, and as the snapshot holds them otherwise |
| `golden_tests.cpp` | `kinetra_i4sim_golden` (12, one per scenario) | Pins whole seeded runs for refactoring |
| `contact_tests.cpp` | `kinetra_i4sim_contact` (9, label `soak`) | 100,000-tick runs without a single contact: every bundled factory under Reciprocal on plain A* with recovery and every traffic policy, the `test-environment` seed that locked head-on, and every steering profile with its defaults; each also checks that products complete, that SAFETY STOP stays rare and that no mover stays stranded after MAKE WAY, standing for more than 1.2 seconds or under it for more than 10 seconds after its trip. One case runs the `test-environment` seed that locked under MAKE WAY at 400 steps per second, for 500 seconds, and requires that production goes on. One 250,000-tick case requires that `test-environment` keeps producing with the default motion past the ticks at which its parking block locked |
| `pressure_tests.cpp` | `kinetra_i4sim_pressure` (20: five scenarios under Reciprocal and Improved, each as a recorded line and at four steps) | Requires predictive passing to stay safe under pressure and pins each run, since roadmap phase 7; and requires each scenario to agree between 200, 400, 800 and 1600 steps per second |
| `controller_tests.cpp` | `kinetra_i4sim_controller` (58) | The session's rules: loading, keys, pointer, camera, debug-menu entries |
| `presentation_tests.cpp` | `kinetra_i4sim_graphics` (15, label `graphics`) | Session input, blueprint-screen messages and rendering with OpenGL; routes and detection ranges under the movers they cross, seek arrows over them, a route that starts over its own mover, a mover's velocity and RESULT as arrows as long as their share of SPEED and FORCE at two zooms, and the ring at the limit around the selected mover |
| `relocation_tests.cmake` | `kinetra_i4sim_relocation` (one CTest script) | The catalog beside a relocated executable |
| `sweep_tests.cpp`, `sweep_end_to_end.cmake` | `kinetra_i4sim_sweep` (9), `kinetra_i4sim_sweep_end_to_end` (one CTest script) | [Sweeps](#sweeps): reading a sweep file and naming its faults, the order and filters of the runs, results that do not depend on the threads, the bundled sweep files, the summary with its seconds at each step and per floor, the comparison of runs and of event logs, the recording of a sweep and the comparison with one; the script runs `sweeps/smoke.json` twice, compares the two, repeats one run alone and checks an unknown mode and a comparison with the directory it writes |

Shared test code, in [include/i4sim/testing/](include/i4sim/testing/) and linked through the `kinetra_i4sim_testing` target: `recorder.h` (the per-tick fingerprint of the golden and pressure suites), `event_counts.h` (counts over the event log, among them contact episodes, also used by the benchmark), `motion_run.h` (one headless run and what it counts, which the benchmark and the sweep share), `sweep.h` (the sweep, which `kinetra_i4sim_sweep` runs) and `showcase.h` (paths of the blueprints in the source tree: `showcase_blueprint` in the catalog, which the target passes as `KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR`, and `fixture_blueprint` in this directory, passed as `KINETRA_I4SIM_TEST_FIXTURE_DIR`). The four `pressure-*.json` files are the fixtures of the pressure suite. `test-environment.json` is the original MAS blueprint of the C# reference (`MAS-demonstrator`), unchanged apart from its file name and its `name`; it left the catalog, but the controller, golden and simulation suites, the graphics suite and the benchmark still run it.

## Running

From the repository root:

```sh
cmake --preset release
cmake --build --preset release --target kinetra_i4sim_tests kinetra_i4sim_golden_tests kinetra_i4sim_pressure_tests kinetra_i4sim_contact_tests kinetra_i4sim_controller_tests kinetra_i4sim kinetra_i4sim_motion_benchmark kinetra_i4sim_sweep kinetra_i4sim_sweep_tests
ctest --preset release -R '^kinetra_i4sim' --output-on-failure
cmake --workflow --preset graphics   # adds kinetra_i4sim_graphics; needs an OpenGL context
```

One case runs on its own through CTest (`-R 'kinetra_i4sim:a T-junction'`) or the executable (`./build-release/kinetra_i4sim_tests --test-case='a T-junction*'`). The `8640x4800` recovery case takes most of the simulation suite's time; in a Debug build the large-factory cases take minutes. The contact suite takes about 30 seconds in a Release build on four cores, most of it the `8640x4800` run; `-LE soak` leaves it out. The three `kinetra_i4sim_benchmark_*` cases run `kinetra_i4sim_motion_benchmark`, and `kinetra_i4sim_sweep_end_to_end` runs `kinetra_i4sim_sweep`, so build them too.

For a sustained workload run by hand, use `kinetra_i4sim --blueprint labs/i4sim/tests/test-environment.json --ticks 1000000 --seed 42 --output /tmp/i4sim-check`. The direct batch loop reports its measured headless UPS.

`relocation_tests.cmake` copies `kinetra_i4sim_tests` and the blueprints into a separate bundle and runs its `the bundled catalog holds five blueprints that all load` case from an unrelated working directory. It checks that discovery works there and that it fails with a usable message without the adjacent catalog. Renaming that case requires the same change in the script.

## What the simulation suite covers

| Area | The cases require |
| --- | --- |
| Blueprints | All five originals in the catalog load and have no scenario, groups expand as in the reference, and invalid input is rejected with the path and the cause |
| Production | Both recipes complete. The test environment continues to complete products between its 50,000-tick checkpoint and the end at 100,000 ticks. Queues stay bounded, a blocked producer pauses and resumes, and an interaction takes exactly its duration. A product that found every producer of its step blocked or full is scheduled in the tick after one opens, and in the tick a completed product leaves its queue; a search that found a free producer and chose none is repeated in the next tick |
| Run state | The run states and the time cap; a single step while paused; a motion change while running equals pausing around it |
| Time step | The default step gives every setting and rule the tick count or the value per step of before the physical time step, exactly; a finer step keeps them in seconds; a mover crosses the floor in about the same simulated time at 400 steps per second as at 200; a mover reaches a goal near the far corner of a floor of 8800 × 4800 mm at 200, 800, 1600 and 3200 steps per second, in the same seconds to within a hundredth, where a float position cannot hold the last moves of its approach; the workload opens a product every 0.005 seconds at every step; Original and RVO close the gap to their wanted speed in 0.005 seconds at 200 and at 1600 steps per second; a change of step while running keeps each mover's speed in mm/s and adds up the time; the time cap holds at every step and across a change; invalid steps and horizons of more than 1024 steps (`longest_horizon_steps`, Kinetra's longest prediction) are refused, and the default horizon is accepted up to 6,400 steps per second; a blueprint's `timeCap` is read and `tickCap` refused |
| Parking places | On `test-environment` the movers its parking block shuts in (0 to 2) have enclosed parking places; a mover with a product waits away from an enclosed one and clear of the processing goal, an outer one at its own place; a free mover at an enclosed place counts one mover length farther in allocation |
| Goals | A manual goal reserves its mover against allocation until arrival; the goal kinds; a goal names the reason it is refused, and one whose footprint does not fit moves to the nearest point of its cell where it does; the HUD status order |
| Steering | Every profile runs; invalid horizons are rejected; head-on and crossing encounters end without contact under Improved and Reciprocal; a mover does not stall on its own heatmap footprint; a valid detour never reports a stall; a contact cannot displace a parked mover; a mover that overlaps a wall counts the contact in every tick, held in place, pushed out and at rest against it; steering diagnostics change no run under any profile, and without them Improved and RVO leave the seek and predictive forces zero |
| Stall diagnostics | Head-on stalls report both participants. The detector identifies a stationary blocker, reversals after a change of axis and oscillation across an anchor, and the recorded `4320x2400` mover pushed away from its goal as `pushed_back`. Minor jitter does not supply evidence of oscillation. Goal changes, renewed progress and controlled waits reset observation. Kinetra's own suite tests the detector's contract. |
| Stall remedies | DEPARTURE CHECK keeps a sealed queued mover at its holding place until a checked route opens, lets one sealed in for good leave after 6 seconds, starts its wait again after a hold, and removes the recorded `1680x960+` contacts. MAKE WAY clears a parked blocker through a checked refuge and returns it, including when the beneficiary crosses an enabled corridor or the blocker has to brake inside a new reservation. RIGHT OF WAY ends the recorded `4320x2400` stall of a mover pushed off its goal and the corridor fixture's head-on standstill, marks the holder in the inspector, and ends when turned off or when the holder gets a new goal |
| Reciprocal | A normal single step and a timed step at 1,000,000 UPS give the same motion. Acceleration stays bounded, a mover leaves through a rectangular gap whose enclosing circles overlap, and parked neighbors keep their positions |
| Parking | Leaving and returning beside a wall, in a corner and between parked neighbors, under Improved, Original and Reciprocal: no contact, bounded acceleration, the exact parking place and no drift afterwards. Allocation skips a mover trapped behind held neighbors and takes the nearest mover that can depart, not the first by index |
| Parking traffic | The test environment with seed 42 completes at least 15 products by tick 50,000 and continues to finish products through tick 100,000 without contact. The same replay covers waiting and release, blocked departures, a manual goal replacing a deferral, and switching the policy off without moving a body |
| Junction traffic | At a one-cell crossing one uncoordinated mover is still moving after 5000 ticks; with admission both arrive within 1000 ticks without contact, one at a time, with unchanged goals. Also replay, a held occupant, resuming, switching off, all four approach directions, a turning T-junction and cancelled approaches |
| Exit pockets | With one arm blocked, in all four directions, a mover waits outside while another exit clears; after the blocker leaves all three arrive without contact. Reserved space stays free of an opposing approach, and coasting traffic prevents an unsafe reservation |
| Corridor traffic | All four directions: one mover in the corridor at a time, bounded acceleration, unchanged manual goals, deterministic replay, both arrive within 5000 ticks without contact. Also a held occupant, a parked occupant without an exit route, junction traffic switched independently, switching off, dead ends excluded and the 256-cell limit |
| Corridor recovery | All four directions after late activation: reverse movement, deterministic replay, bounded acceleration, no contact. Also cancellation by a manual goal, switching off, holding and releasing a participant, the longer APM4350 body, and all four refuges occupied with a retry after one is freed |
| Predictive passing | Eight encounter directions with square and long footprints under Improved and Reciprocal: deterministic replay, early commitment, unchanged goals, bounded acceleration, no contact, completion, cancellation, the switch-off and hold life cycle, shifted lanes near a wall, and no plan where no space exists. Original and RVO form no pairs. Heatmap costs are off in these cases, so A* does not resolve the conflict first |
| Routes | Alone on a free floor a mover passes each waypoint within reach of it with the leg beyond clear, one at a time, never its last and never one merely in sight, and its trip ends at its goal |
| Path planning off | A mover's route is its destination alone, a goal without a grid route is still rejected, and a mover crosses the H past its convex corners without stopping |
| Event log | A plan's formation, crossing and completion; the `goal_changed` and `participant_held` reasons; mover and border contacts with tick and pair; recording changes no pose; contact episodes group the repeated contacts of one pair; a tick finds its contacts on the bodies as they moved, also a pair that a contact resolved before it pushed apart; a body assigned field by field equals an assigned one, and a valid body given another takes every field of it, bit for bit, and rejects an invalid one |
| Motion aids | Under every profile the aids recorded for every mover change no run; each aided mover wants a velocity within SPEED, took movers other than itself, and names as its encounter one of them within the horizon; Experimental RVO names none; only the selected mover is aided, and none once turned off |
| Flow metrics | A free trip, a corridor standstill, a held mover, invalid limits |
| Scenarios | The six showcase scenes load and apply; each runs tick for tick like the same setup built by hand, past its first turn; invalid scenario sections, including wrong path-planning flags, out-of-range speed, force, horizon or `stepsPerSecond`, and a horizon of more than 1024 steps, are rejected with their cause |
| Shuttle and restart | Shuttling movers wait for each other, stand `shuttle_pause_seconds` and turn together; a manual goal ends shuttling for that mover only; every shuttling scene completes four legs in a row without contacts, and each scene with a coordination feature shows it on every leg; the h-crossing scene completes its legs without contacts when any one mover starts up to 300 ticks late; corridor recovery shows its retreat and its restart is due exactly one pause after its movers settle |
| Large factories | `3840x2400` and `8640x4800` with seed `915839214` and route recovery on, which guards the spatial query limits |
| Determinism and export | Equal runs for equal inputs; the summary file |

## Golden and pressure lines

`golden_tests.cpp` pins whole runs, so a restructuring cannot change behavior unnoticed. Twelve seeded scenarios cover the test environment with default motion and with every coordination feature, the large `3840x2400` factory, the Original, RVO and recovery steering variants, the junction, corridor, corridor-recovery and predictive-passing fixtures with manual goals, a factory without SAFETY STOP and one under the relief policies. Each scenario is one case and must reproduce one recorded line: ticks, completed products, contacts, producer interactions, distance travelled and a 64-bit fingerprint of every mover's exact position and velocity after every tick. A mismatch shows the expected and the actual line.

The last two pin what the other ten never show, and were added on 2026-12-01 as the safety net of the [class split](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-refactor-program#i4sim):

| Scenario | Run | What it requires before it compares |
| --- | --- | --- |
| Without SAFETY STOP | `3840x2400`, seed 9, the defaults with `safety_stop` off, 16,000 ticks | Movers touch: 16 contacts over 46 ticks, counted alike by the simulation and the event log, and no safety stop |
| Relief policies | `4320x2400`, seed 149, Reciprocal with recovery, MAKE WAY and RIGHT OF WAY, 12,000 ticks | The right of way granted and ended at least five times (12 and 11), one MAKE WAY trip started and ended, and no contact. Making way is rare on this floor: since route recovery plans in millimeters (2026-12-03), seed 7 no longer makes way, and seed 149 is one of two seeds in 1–200 whose trip starts and is cleared within the run |

Their line continues with the event log: the number of events of each kind the scenario is about, the number of all events and a fingerprint of every field of every event in the log's order (`event_log_fingerprint` in `recorder.h`). So a contact, a grant or a trip that moves a tick, changes its movers or its reason, or changes place in the log changes the line, also where the trajectory stays the same.

- A refactor must leave every line unchanged.
- For a deliberate behavior change, run `KINETRA_PRINT_GOLDEN=1 ./build-release/kinetra_i4sim_golden_tests` to print the current lines, update the expected values and explain the change in the commit. The same variable prints the lines of the pressure suite.
- The fingerprint needs exact floating-point results; Release and Debug builds without fast-math reproduce it.
- The scenarios do not reach every path: heatmap refresh timing and the stalled-pair cancellation of predictive passing leave the values unchanged.

`pressure_tests.cpp` requires that predictive passing stays safe under pressure. Four blueprint fixtures in this directory run with manual goals, passing on and heatmap costs off, under Reciprocal and Improved; the lane-intrusion fixture serves two scenarios:

| Fixture | Situation | The case first checks |
| --- | --- | --- |
| `pressure-three-oncoming.json` | One mover meets two oncoming movers in a column on its line | it forms a plan with the first one |
| `pressure-lane-intrusion.json` | A third mover crosses a passing pair at right angles | it comes within 250 mm of a participant while their plan is active |
| `pressure-lane-intrusion.json`, other goals | A third mover drives to a participant's exit target and stops there after the plan formed | it stands within 130 mm of an active passing target |
| `pressure-simultaneous.json` | Two head-on pairs on parallel lines 400 mm apart | both pairs hold plans at the same time |
| `pressure-narrow-aisle.json` | A 113 mm and a 155 by 235 mm mover meet in a 400 mm aisle | both are in the aisle at the same time |

Each case then requires the outcome (no contact, every mover at its goal, no stuck mover) and compares one recorded line: contacts, contacts during passing, plans formed and crossed, plan ends per reason, movers that arrived, waiting ticks, stuck movers, and a fingerprint of the trajectory and the event log. The requirements date from roadmap phase 7 ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-21-i4sim-passing-under-pressure)): before it, under Reciprocal the three-oncoming case left two movers in front of each other until the end, and the stopping case pushed the stopped mover ahead for about 2000 ticks. A deliberate behavior change updates the lines with `KINETRA_PRINT_GOLDEN=1`, as in the golden suite.

A second case per scenario and profile runs it at 200, 400, 800 and 1600 steps per second: the same factory at 2, 1, 0.5 and 0.25 mm per step. A run of 250 s is chaotic and compares only in its statistics, which the [convergence sweeps](#sweeps) report; in these scenarios every mover arrives within nine seconds, and they compare run by run. Each case requires:

- at every step what the recorded case requires: the situation occurs, no contact, every mover at its goal, no stuck mover;
- the same passing plans at every step: formed, crossed and ended per reason;
- per mover, arrival times in seconds within 0.05 s of each other, ten default steps. A mover has arrived from the second it rests on its goal until the end;
- the closest approach, the smallest distance between the centers of two movers, within 2 mm, what a mover covers in one default step.

They measure at most 0.034 s and 0.9 mm. One mover has a tolerance of its own, 0.5 s: mover 0 of the stopping scenario drives around the stopped mover along the edge of its clearance, and when its route is planned again it stands 0.005 to 0.012 mm from that edge, where the straight line to its goal is free at 800 steps per second and not at 1600 ([review](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-convergence-checks#review)). `KINETRA_PRINT_GOLDEN=1` prints each case's arrival times and closest approach per step.

A rule that counts in steps again changes no recorded line, since those run at the default step; these cases are what fails. Of fourteen such mutations of `per_tick_settings()`, nine fail a case, among them the speed, the force, the horizon, the response time, Reciprocal's bias, the plan's timeout and the replanning times. The five that pass (the plan's progress distance, the stall time, the wait before a new plan, the sample time of the lane check and the reaction time) belong to rules no pressure scenario uses: none stalls, retries a plan or runs junction or corridor traffic. The suite keeps to Reciprocal and Improved, the profiles that form plans: without a plan each scenario is a symmetric standoff, which breaks by rounding and differently at every step.

## Controller suite

`controller_tests.cpp` drives `FactoryController` with the frames of a `kinetra::SyntheticInput`, one per case, in the order the session uses: `begin_frame`, `suspend`, `handle_input`. Three cases drive its parts, `BlueprintSession`, `ViewControl` and `ControllerMenu`, without it. It reads its blueprints from the source tree, so it needs no catalog beside the executable.

| Area | The cases require |
| --- | --- |
| Loading | A blueprint loads paused and awaiting its start, or running when asked, at the session's tick rate, with a camera fit pending; a showcase scene arrives running with its description, settings and goals; a failed load keeps the loaded blueprint and reports path and cause; a tick rate outside 1..1,000,000 is rejected; a typed UPS sets the rate, the tick limit caps a frame, and the FPS row keeps its setting across blueprints |
| Scene repeat | A restarting scene starts again by itself after its pause, running and at its tick rate; a paused one stepped past its pause with SINGLE TICK restarts paused, without awaiting its start; a shuttling scene is never restarted; a scene that cannot be replayed, by its schedule or by R, closes the blueprint with the cause and forgets the selection, and the frame reads nothing of the closed simulation (the `asan` preset catches such a read) |
| Keys | Space and P, which end the wait for a start that a later pause does not bring back, G, 1 to 6, Q and E within the rate's bounds, F, and R: a restart keeps the current tick rate and motion settings, leaves a blueprint paused and awaiting its start, and replays a scene's goals running |
| RUN button | Centered below the toolbar, narrower in a narrow viewport and above the fitted floor; a left click on it starts a blueprint that awaits its start and picks nothing below it, a right click on it does nothing, and once started a click there reaches the floor again |
| Pointer | Selecting a mover or a producer and clearing the selection; a right click holds or blocks and keeps the selection on empty floor, but with Shift it only selects, as a left click does; Shift+left-click sends the selected mover, also above `APM4330_3`'s parking place on `1680x960-` within half a mover of the wall; a rejected goal shows its reason for four seconds, and each reason has its own message; a captured pointer does nothing |
| Camera | The fit; panning scaled by frame time (capped at 0.1 s) and zoom; the wheel only in debug mode, and the ZOOM row's buttons, both within the zoom limits; LOCKED keeps the camera on the selected mover until panning, F or FRAME SCENE clears it, and waits without a selection |
| Modal pause | An open panel pauses a running blueprint and restores it; a paused one stays paused |
| Debug menu | The menu opens with SIMULATION open; a heading opens its section and closes the other; each section lists its rows in order; layers, WORKLOAD, RUNNING, RECOVERY and the traffic policies are check boxes on the real state; a layer lists its parts only while it is on, and a part draws only while its layer is on; PROFILE and PLANNER open a list that chooses and closes, and a list closes with its section; the number rows show their value and step it while running; RESET PARAMETERS restores the default speed, force and horizon; a rejected setting shows its reason; `close_later()`, which the settings panel's BLUEPRINTS calls, closes the blueprint at the next frame; AIDS lists its parts while it is on and aids the selected mover, or every mover with ALL BODIES, with their trails, and nothing outside debug mode |
| Parts on their own | `BlueprintSession` loads, waits for its start, runs within the tick limit, restarts a floor awaiting its start at its rate, halves and doubles the rate, expires a message after four seconds but keeps an error, pauses for a panel and closes at the next frame; `ViewControl` keeps a producer's selection apart from the mover's, fits only on request, clears LOCKED on FRAME SCENE and on a pan, aids none outside debug mode, and keeps only the selected mover's trail until TRAIL is off; `ControllerMenu`'s rows run, set UPS, toggle a layer, frame the scene and step a parameter on the session and the view it was built with |

A blueprint that loads also replays, because a replay builds the same blueprint with settings the simulation already accepted; the case of a failed replay therefore plants a goal for a missing mover through `test::SessionAccess`, a friend of `FactoryController` and `BlueprintSession` that only this suite defines.

Not covered: the session's own guard after a failed replay (it counts no ticks of a closed blueprint), because the graphics suite cannot reach the controller inside a session.

## Graphics suite

`presentation_tests.cpp` checks the HUD's line layout (`hud_lines`), that a load error shows in a panel over the blueprint menu that its X closes, that a rejected goal expires after returning to the blueprint screen, that the settings panel's BLUEPRINTS returns there with Debug Mode off and leaves the next blueprint loaded, and that LAUNCHER on both pages of the blueprint screen and EXIT make their requests, and pins the graphical factory's signature at compile time. Its main OpenGL case selects a blueprint on the blueprint screen, checks that the RUN button is drawn and that a click on it starts the blueprint and removes it, pauses and resumes, checks the color swatches and the PATHS parts in the LAYERS section, edits motion settings through the debug menu's lists and `[-] [+]` buttons while running and paused and compares the rendered statistics lines, toggles every layer, checks the right-button input edges, the modal settings panel and the return to the launcher through BLUEPRINTS and the blueprint screen's LAUNCHER, and recovers from a missing blueprint and a missing catalog. It then builds the junction, corridor, corridor-recovery and passing setups through the debug menu and Shift+left-click goals, from copies of the showcase scenes without their scenario, and counts the pixels of the cyan, blue, lime, pink and mint overlays. Finally it opens the SHOWCASE page, loads a scene, which runs at once, and restarts it with `R`, which draws the scene's first frame again and keeps it running, and checks that the restarting corridor-recovery scene moves again after its pause. Three world-view cases run `4320x2400` until a route, a detection range and a seek arrow cross a mover drawn before its owner, and check that the mover covers them; a fourth checks that a route starts over its own mover. Another runs `test-environment` with every mover aided until one answers a neighbor, and checks that AIDS draws its encounter, wanted velocity, trail and sensing in their colors, and the encounter no more once that part is off.

Every frame comes from a `kinetra::SyntheticInput`, a new one for each session, so the pointer of one session does not hover a row of the next one's blueprint screen. A click on the settings panel or the debug menu takes its point from the panel: `SettingsOverlay::row_point` and `screen_point` of a panel with the Lab rows, and `DebugMenu::row_point` and `screen_point` of a menu at `SettingsOverlay::debug_menu_origin`, where the session places it.

Set `I4SIM_CAPTURE=<file.ppm>` to save the frame after the Motion checks. Software rendering verifies drawing and input contracts, not desktop feel or performance.

## Crossing demonstration

[junction-crossing.json](../blueprints/showcase/junction-crossing.json) is a [showcase scene](../blueprints/README.md#showcase-scenes) and the shared
headless/graphics fixture. Open it under SHOWCASE on the loadscreen, or directly:

```sh
./build/kinetra_i4sim --blueprint labs/i4sim/blueprints/showcase/junction-crossing.json
```

Its scenario disables the workload, selects Reciprocal with JUNCTION TRAFFIC and
sends the west mover to the east arm at `(1100, 700)` and the north mover to the
south arm at `(700, 1100)`. The scene runs as it loads. The cyan boundary marks the exclusive zone.
Disable JUNCTION TRAFFIC in DEBUG → Motion and press `R` to replay the scene
without it and observe the uncoordinated narrow-crossing failure. There are no
producers in this fixture. The graphics test builds the same setup through the
debug menu and Shift+left-click goals, from a copy without the scenario.

For a blocked-exit demonstration, press Space right after the scene loads to pause it;
the movers have already set off a little. Send the north mover to `(900, 700)` and
the west mover back to `(300, 700)`, and press Space again. Once the north
mover has stopped, command the west mover to `(1100, 700)`; it waits
before entry and `EXIT` increases. Move the blocker farther east to `(1250, 700)`
to free the pocket and let the west mover proceed. Lime outlines show an admitted
exit reservation, which protects enough space to clear the zone, not the entire
outbound corridor.

## Corridor demonstration

[corridor-passing.json](../blueprints/showcase/corridor-passing.json), a showcase scene, contains two wide rooms joined by a
straight single-cell corridor:

```sh
./build/kinetra_i4sim --blueprint labs/i4sim/blueprints/showcase/corridor-passing.json
```

Its scenario disables the workload, selects Reciprocal with CORRIDOR TRAFFIC and
sends the west mover to `(1900, 700)` and the east mover to `(300, 700)`. The scene
runs as it loads. One waits in its entrance room while the other traverses the blue corridor
and clears the lime exit pocket. Disabling CORRIDOR TRAFFIC (DEBUG → View) and
pressing `R` replays the head-on standstill. Enabling corridor traffic after a
standstill also permits the two-mover retreat recovery described below.

[corridor-recovery.json](../blueprints/showcase/corridor-recovery.json), a showcase scene, starts the movers inside the same
corridor, so recovery can be inspected directly:

```sh
./build/kinetra_i4sim --blueprint labs/i4sim/blueprints/showcase/corridor-recovery.json
```

Its scenario uses the corridor-passing setup: the mover at `(1000, 700)` heads for
`(1900, 700)` and the one at `(1200, 700)` for `(300, 700)`. The scene runs as it loads. After
sustained standstill one backs
into the side of an entrance room; its pink arrow and `RETREAT` identify the
manoeuvre. The other waits, passes, and both resume their unchanged goals.

## Passing demonstration

[predictive-passing.json](../blueprints/showcase/predictive-passing.json), a showcase scene, provides an open floor:

```sh
./build/kinetra_i4sim --blueprint labs/i4sim/blueprints/showcase/predictive-passing.json
```

Its scenario disables the workload and the heatmap costs, selects Reciprocal with PREDICTIVE PASS and sends the movers to swapped goals at `(1900, 800)` and `(500, 800)`. As the scene loads, both move into side lanes, pass, and continue to their goals. Mint arrows show the temporary targets and `PASS` counts the pair. Switch PREDICTIVE PASS off in DEBUG → View and press `R` to compare.

## Motion benchmark

Build `kinetra_i4sim_motion_benchmark` with `BUILD_TESTING=ON` and run it explicitly:

```sh
./build/kinetra_i4sim_motion_benchmark > /tmp/i4sim-motion.csv
./build/kinetra_i4sim_motion_benchmark --recovery > /tmp/i4sim-recovery.csv
./build/kinetra_i4sim_motion_benchmark --profile reciprocal > /tmp/i4sim-reciprocal.csv
./build/kinetra_i4sim_motion_benchmark --profile reciprocal --parking-traffic > /tmp/i4sim-parking-traffic.csv
./build/kinetra_i4sim_motion_benchmark --profile reciprocal --parking-traffic --junction-traffic > /tmp/i4sim-junction-traffic.csv
./build/kinetra_i4sim_motion_benchmark --profile reciprocal --parking-traffic --junction-traffic --corridor-traffic > /tmp/i4sim-corridor-traffic.csv
./build/kinetra_i4sim_motion_benchmark --predictive-passing --events /tmp/i4sim-events > /tmp/i4sim-passing.csv
```

The `test-environment` fixture and the catalog's `3840x2400` and `8640x4800` run for 1,000,000 ticks each with seeds 42 and 915839214, about five minutes in all on the cloud machine of the [performance](../../../docs/performance.md) page. The baselines below were measured with `--ticks 50000`, the default until 2026-11-27; pass it to compare with them.
`--profile` accepts `improved` (default), `original`, `rvo` or `reciprocal`;
`--planner` accepts `heat` (default: A* with the heatmap), `astar` (plain A*, as PLANNER → A*) or `off`;
`--ticks` accepts 1 through 100,000,000. Repeat `--blueprint <file>` or `--seed <unsigned 32-bit integer>` to select floors and seeds. Each selected floor runs with every selected seed. Omit either option to keep its default set. Recovery, parking traffic, junction traffic, corridor traffic, MAKE WAY, DEPARTURE CHECK and RIGHT OF WAY are opt-in. Use `--make-way` for the parking relief policy, `--departure-check` for checked departures from the head of a producer queue and `--right-of-way` for the right of way of a pushed-back mover. SAFETY STOP is on, as in the simulation; `--no-safety-stop` turns it off. Every baseline below was measured before SAFETY STOP existed: pass `--no-safety-stop` to compare with them.

`--events <directory>` writes each run's event log to `<blueprint>-<seed>.csv` for the default selection or a single explicit blueprint. With multiple `--blueprint` arguments, the logs use `<number>-<blueprint>-<seed>.csv`, where the number is the one-based order of the input file. This keeps equal stems and Unicode filename aliases distinct on case-insensitive volumes. An invocation with event logging requires distinct seeds. For a stall event, `first` is the affected mover's index and `stall_reason`, `stall_blocker` and `stall_detected_at` carry the onset diagnosis. For a MAKE WAY event, `first` is the stalled mover and `second` is the yielding mover. For `right_of_way_granted`, `first` is the mover that got the right of way and `second` the neighbor that pushed it back; `right_of_way_ended` leaves `second` at 0. For `safety_stop`, `first` is the stopped mover and `second` the mover, or with `border` 1 the border, it stopped short of. The `make_way_end` column records why a request ended. Use separate output directories for each policy mode to keep both logs. The benchmark's `stuck_movers` and `stuck_at_end` count sustained lack of progress toward the goal by straight-line distance. The shorter route-progress stall episodes support inspection and replay.
The CSV has one line per blueprint and seed:

| Column | Meaning |
| --- | --- |
| `completed` | Completed products |
| `contacts`, `contact_ticks` | Contact episodes, and pair/segment contact ticks |
| `acceleration_change` | Summed changes in commanded acceleration: a diagnostic for steering activity, not a physical jerk measurement; contact impulses are not included |
| `waiting_ticks` | Mover-ticks with an active goal, below 10 mm/s and more than 10 mm from the destination ([FlowMetrics](../include/i4sim/simulation/flow_metrics.h)) |
| `stuck_movers`, `stuck_at_end` | Movers that went 10 seconds (2000 ticks at the default step) without getting 10 mm closer to their destination at least once, and at the last tick |
| `passing_plans`, `passing_cancelled`, `passing_contacts` | Predictive passing plans formed, plans that ended without completing, and contacts that started while a participant was in a plan (from the event log) |
| `contact_episodes` | Contacts grouped per mover pair (or mover and border) while less than 500 ticks lie between two of them: a pair that keeps touching counts once |
| `safety_stops`, `safety_stop_ticks` | SAFETY STOP: stops that started, and mover-ticks it cut short by more than 0.01 mm; zero with `--no-safety-stop` |
| `ticks` | Ticks run, fewer than `--ticks` when the blueprint's time cap ends the run first (`1680x960-` stops at 50 seconds, 10,000 ticks at the default step) |
| `elapsed_ms` | Wall-clock time, including the event log and metrics; it depends on the machine and load |
| `ticks_per_second` | Ticks run divided by that time, rounded: the throughput of the run, metrics included. A headless `kinetra_i4sim --ticks N` reports the rate without them |

The benchmark is deliberately outside CTest: comparisons are useful, but too slow for every test run. Where its time goes, and how to profile it, is on the [performance](../../../docs/performance.md#i4sim) page. `--predictive-passing` and `--no-predictive-passing` (the default) switch the passing policy; compare runs with the same profile, seeds and policy flags.

**Baseline for roadmap phase 7**, measured on 2026-11-19 (Release, 50000 ticks, recovery and traffic policies off). Each cell shows predictive passing **off / on**; stuck movers show the count at the end in parentheses.

| Profile | Blueprint | Seed | Completed | Contacts | Waiting ticks | Stuck movers | Plans (cancelled) | Contacts in a plan |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Reciprocal | test-environment | 42 | 10 / 10 | 0 / 0 | 24006 / 25041 | 1 (1) / 1 (1) | 4 (1) | 0 |
| Reciprocal | test-environment | 915839214 | 16 / 16 | 0 / 0 | 12872 / 10842 | 2 (1) / 1 (1) | 5 (0) | 0 |
| Reciprocal | 3840x2400 | 42 | 59 / 59 | 0 / 0 | 1583 / 3095 | 0 / 0 | 11 (5) | 0 |
| Reciprocal | 3840x2400 | 915839214 | 61 / 61 | 0 / 0 | 651 / 3177 | 0 / 0 | 7 (3) | 0 |
| Reciprocal | 8640x4800 | 42 | 95 / 99 | 0 / 0 | 48187 / 45668 | 6 (0) / 6 (0) | 244 (87) | 0 |
| Reciprocal | 8640x4800 | 915839214 | 93 / 103 | 0 / 0 | 64702 / 58203 | 15 (1) / 10 (2) | 219 (74) | 0 |
| Improved | test-environment | 42 | 16 / 15 | 53 / 42 | 278 / 1814 | 0 / 1 (1) | 3 (1) | 0 |
| Improved | test-environment | 915839214 | 16 / 14 | 204 / 222 | 288 / 2071 | 0 / 1 (0) | 4 (4) | 0 |
| Improved | 3840x2400 | 42 | 59 / 57 | 3 / 3 | 634 / 1168 | 0 / 0 | 9 (2) | 0 |
| Improved | 3840x2400 | 915839214 | 59 / 59 | 0 / 6 | 962 / 1547 | 1 (0) / 1 (0) | 8 (5) | 0 |
| Improved | 8640x4800 | 42 | 98 / 96 | 384 / 767 | 2595 / 34343 | 2 (0) / 4 (0) | 242 (96) | 17 |
| Improved | 8640x4800 | 915839214 | 99 / 101 | 726 / 823 | 2953 / 33940 | 4 (1) / 6 (0) | 224 (89) | 5 |

On `8640x4800`, a run took about 9–10.5 s with passing off and 13–14.5 s with passing on, for both profiles; part of the Reciprocal runs shared the machine with a compile. Completed products and contacts equal the [predictive passing baseline of 2026-11-18](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-18-quality-roadmap#predictive-passing-baseline), so recording and measuring changed nothing. What the new columns show:

- Reciprocal on `test-environment` ends with one stuck mover for both seeds, with and without passing, so a stuck mover alone does not explain the 10 products of seed 42 against 16. Seed 42 does wait about twice as long.
- With passing on, Improved waits 11–13 times longer on `8640x4800`, but only 17 and 5 of its 767 and 823 contacts start while a participant is in a plan.
- On `8640x4800`, about 35–40% of the plans end without completing.
- Under Reciprocal, passing raises the completed products on `8640x4800` from 95 and 93 to 99 and 103 without a contact; the other four runs complete the same number. Under Improved the results are mixed and contacts increase. That is why the policy stays optional.

**After roadmap phase 7** (guarded passing), measured on 2026-11-21 with the same runs. Passing off is unchanged tick for tick; each cell shows passing **off / on** with the guard. The phase 7 [design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-21-i4sim-passing-under-pressure#step-3-measured-result) compares them with passing on before the guard.

| Profile | Blueprint | Seed | Completed | Contacts (episodes) | Waiting ticks | Stuck movers | Plans (cancelled) | Contacts in a plan |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Reciprocal | test-environment | 42 | 10 / 10 | 0 / 0 | 24006 / 23983 | 1 (1) / 1 (1) | 3 (1) | 0 |
| Reciprocal | test-environment | 915839214 | 16 / 16 | 0 / 0 | 12872 / 10663 | 2 (1) / 1 (1) | 3 (0) | 0 |
| Reciprocal | 3840x2400 | 42 | 59 / 60 | 0 / 0 | 1583 / 1358 | 0 / 0 | 6 (1) | 0 |
| Reciprocal | 3840x2400 | 915839214 | 61 / 63 | 0 / 0 | 651 / 1811 | 0 / 0 | 6 (1) | 0 |
| Reciprocal | 8640x4800 | 42 | 95 / 100 | 0 / 0 | 48187 / 41273 | 6 (0) / 11 (1) | 236 (127) | 0 |
| Reciprocal | 8640x4800 | 915839214 | 93 / 104 | 0 / 0 | 64702 / 33500 | 15 (1) / 11 (0) | 220 (93) | 0 |
| Improved | test-environment | 42 | 16 / 16 | 53 (9) / 134 (11) | 278 / 633 | 0 / 0 | 2 (2) | 0 |
| Improved | test-environment | 915839214 | 16 / 16 | 204 (12) / 203 (11) | 288 / 872 | 0 / 0 | 3 (2) | 0 |
| Improved | 3840x2400 | 42 | 54 / 59 | 1 (1) / 2 (1) | 853 / 1042 | 1 (0) / 1 (0) | 7 (2) | 0 |
| Improved | 3840x2400 | 915839214 | 60 / 55 | 18 (4) / 1 (1) | 1055 / 1402 | 1 (0) / 2 (0) | 5 (4) | 0 |
| Improved | 8640x4800 | 42 | 98 / 99 | 384 (71) / 350 (55) | 2595 / 18281 | 2 (0) / 3 (0) | 212 (116) | 0 |
| Improved | 8640x4800 | 915839214 | 99 / 102 | 726 (78) / 355 (43) | 2953 / 16117 | 4 (1) / 3 (0) | 197 (108) | 0 |

- Reciprocal with passing on completes as many products as without, or more, in all six runs, without a contact, and waits less on `8640x4800`; with seed 42 more movers are stuck at some point (11 against 6).
- Improved has no contact in a plan any more; on `8640x4800` it touches less than without passing (350 and 355 against 384 and 726). Its contacts elsewhere come in episodes of one pair beside a parked mover, which also occur without passing, so Improved stays mixed.
- About half of the plans on `8640x4800` end without completing, mostly as `obstructed`: the guard gives up a maneuver that traffic around it no longer allows.

**After Kinetra#69** (border face horizon), measured on 2026-11-27 with the same runs. With passing off, two rows of the table above change and every other row is equal tick for tick. The passing-on cells were measured again only for these two rows. Each cell shows passing **off / on**:

| Profile | Blueprint | Seed | Completed | Contacts (episodes) | Waiting ticks | Stuck movers | Plans (cancelled) | Contacts in a plan |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Improved | 3840x2400 | 42 | 59 / 59 | 3 (2) / 3 (2) | 634 / 700 | 0 / 0 | 6 (1) | 0 |
| Improved | 3840x2400 | 915839214 | 59 / 59 | 0 (0) / 4 (4) | 962 / 1056 | 1 (0) / 1 (0) | 6 (2) | 0 |

With passing off, both rows match the 2026-11-19 baseline again. Why they move, and what changes with RECOVERY on, is in the [design document](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-27-i4sim-recovery-corner#verification).

**Parking traffic**, Reciprocal, the same 50000-tick runs, parking traffic **off / on**:

| Blueprint | Seed | Completed products | Contacts |
| --- | --- | --- | --- |
| test-environment | 42 | 10 / 15 | 0 / 0 |
| test-environment | 915839214 | 16 / 16 | 0 / 0 |
| 3840x2400 | 42 | 59 / 57 | 0 / 0 |
| 3840x2400 | 915839214 | 61 / 62 | 0 / 0 |
| 8640x4800 | 42 | 95 / 108 | 0 / 0 |
| 8640x4800 | 915839214 | 93 / 112 | 0 / 0 |

The interlock keeps a returning mover from sealing in a neighbor that is about to leave. It raises throughput in four runs, keeps one and lowers one, so it is not a universal improvement and stays optional.

Junction and corridor traffic change none of these six results: the three layouts contain no junction or corridor that the detectors accept. Their behavior is established by the [crossing](#crossing-demonstration) and [corridor](#corridor-demonstration) fixtures instead.

These runs do not establish freedom from contacts or starvation in general, and software-rendered runs say nothing about desktop smoothness.

## Sweeps

`kinetra_i4sim_sweep` runs every mode × floor × seed of a sweep file, each run its own `Simulation`, on a pool of threads, by default one per hardware thread:

```sh
./build-release/kinetra_i4sim_sweep labs/i4sim/sweeps/standard.json --output /tmp/sweep-main
# after a change: the same sweep, compared run by run with the earlier one
./build-release/kinetra_i4sim_sweep labs/i4sim/sweeps/standard.json --output /tmp/sweep-branch --compare /tmp/sweep-main
# a refactor: the standard sweep with its event logs, compared with the committed recording
./build-release/kinetra_i4sim_sweep labs/i4sim/sweeps/standard.json --output /tmp/sweep-refactor --events --recorded labs/i4sim/sweeps/standard.recording.csv
# one run alone, with its event log, as runs.csv's replay column writes it
./build-release/kinetra_i4sim_sweep labs/i4sim/sweeps/standard.json --mode rvo --floor 3840x2400 --seed 7 --output /tmp/one --events
```

A sweep file is JSON ([standard.json](../sweeps/standard.json), [smoke.json](../sweeps/smoke.json), [head-on.json](../sweeps/head-on.json), [make-way.json](../sweeps/make-way.json), [convergence.json](../sweeps/convergence.json), [convergence-profiles.json](../sweeps/convergence-profiles.json)):

| Property | Meaning |
| --- | --- |
| `seconds` | Simulated seconds per run; each mode runs them at its own step, `ceil(seconds × stepsPerSecond)` ticks, at most 100,000,000. A blueprint's time cap can end a run sooner |
| `blueprints` | Floors: a catalog name (`3840x2400`), the fixture `test-environment`, or a path ending in `.json`, relative to the sweep file. No two may share a file name, in any case |
| `seeds` | Distinct seeds, 0 to 4294967295 |
| `modes` | Named motion settings, in the order they run: each a `motion` object as a showcase scenario writes it ([scenario format](../blueprints/README.md#scenario-section-format)), `{}` for the defaults. Names use letters, digits, `-` and `_` |
| `description`, `budgetSeconds` | Optional: a title for the output, and the wall time the sweep should take, which it reports against and never enforces |

An unknown property or setting, a duplicate floor, seed or mode, and a blueprint that does not load stop the sweep before its first run.

The runs go in the order mode, floor, seed, whatever thread finished first, so two sweeps of the same file give the same tables but for the times. Standard output has the summary per mode and the wall time against the budget. `--output DIR` writes:

- `runs.csv`: per run `mode`, `blueprint` and `seed`, the [benchmark's columns](#motion-benchmark) from `completed` to `ticks_per_second`, and `replay`, the command that repeats that run alone;
- `summary.csv`: per mode the runs, products (mean, minimum, maximum), contacts, contact episodes, the runs with a contact, safety stops, movers stuck at the end, the simulated seconds in SAFETY STOP (mover-seconds), in contact (pair-seconds) and waiting (mover-seconds), ticks and the runs' own seconds added up. The seconds are each run's ticks over its mode's step, so modes at different steps compare; the table on standard output shows those in SAFETY STOP as `stop s`;
- `floors.csv`: the same per mode and floor, with the floor's name in `blueprint`, so a floor that breaks does not hide in a mode's mean;
- with `--events`, each run's event log as `events/<mode>/<floor>-<seed>.csv`, in the benchmark's format, and `recording.csv`: per run the columns of `runs.csv` up to `ticks`, which no machine's speed changes, then `events`, the number of events in its log, and `event_log`, a 64-bit FNV-1a fingerprint of the log's bytes (carriage returns left out). It holds what `--compare` compares, in a file small enough to commit.

`--compare DIR` matches this sweep's runs with `DIR/runs.csv` by mode, blueprint and seed. Every column but `elapsed_ms`, `ticks_per_second` and `replay` must be equal, and with `--events` both event logs byte for byte. It prints each difference and each run missing on either side (for a filtered sweep, only the runs it ran) and exits with 1 when there is one; invalid input or a failed run exits with 2, and so do `--output` and `--compare` on one directory. `acceleration_change` is written with seventeen digits, so the comparison sees any change in the movement. `--mode`, `--floor` and `--seed`, each repeatable, run only the matching runs.

`--recorded FILE`, with `--events`, compares this sweep's `recording.csv` with an earlier one in the same way, column by column, and needs nothing else of the earlier sweep: `8640x4800/…: event_log 0426… -> 91c3…` names the run whose log changed, and its replay command with `--events` writes that log. It exits with 1 on a difference, like `--compare`, and both can be given at once.

[standard.recording.csv](../sweeps/standard.recording.csv) is the recording of the standard sweep on `main`, taken on 2026-12-01 with Kinetra at `1bd5404`, before i4sim's classes are split ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-refactor-program#i4sim)), and recorded again on 2026-12-03 with Kinetra at `dc119a0`, when route recovery began to plan in millimeters (only `reciprocal-relief` changed): 400 runs, 163,497 events. Every step of that split runs the command above and must end with `Every run equals the recording`; it is not a CTest case, since the sweep takes two minutes in a Release build. A Release and a Debug build, and four threads and three, give the same recording. A deliberate behavior change records it again in the same commit, by copying the new `recording.csv` over it, and says why, as for the golden lines.

The standard sweep runs the four profiles, Reciprocal with every traffic policy, Reciprocal with recovery, MAKE WAY and RIGHT OF WAY, Improved with predictive passing and Improved without SAFETY STOP, on five floors and ten seeds for 250 simulated seconds, 50,000 ticks at the default step: 400 runs. On the cloud machine of the [performance](../../../docs/performance.md) page, four threads, it took 95 seconds in a Release build (373 seconds of runs), and 127 on three threads; its `budgetSeconds` is 150. A run of it on three threads equalled one on four in every run.

The head-on sweep runs the contact suite's fullest configuration, Reciprocal with every policy, on four floors and ten seeds for 1,500 simulated seconds (300,000 ticks at the default step), long enough for the head-on standstills that stopped `test-environment` for good: 40 runs in about 45 seconds on the same machine ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-29-i4sim-head-on-standstills)).

The make-way sweep runs the same configuration on `test-environment` at 400, 800 and 1600 steps per second for 1,500 simulated seconds, with the eight seeds in which a mover that had made way locked on its way after its trip and stayed under MAKE WAY: 24 runs in about 40 seconds. Until 2026-11-30 six of them stopped producing for good and two lost four and five minutes, 98.8, 83.2 and 81.1 products per run at the three steps; now 109.0, 107.6 and 106.9, the least 102. The lock does not show at the default step ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-make-way-standstills)).

The convergence sweep runs the defaults at 200, 400, 800 and 1600 steps per second (2, 1, 0.5 and 0.25 mm per step at the top speed) on the standard sweep's five floors and five seeds for 250 simulated seconds: 100 runs in 71 seconds on the same machine, against a budget of 120. A run of 250 s is chaotic, so the sweep compares means per mode and floor, not runs. Measured on 2026-11-30 ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-step-independence#verification)):

| Step | Products per run | `8640x4800` | Seconds in SAFETY STOP | Stuck at the end |
| --- | --- | --- | --- | --- |
| 200 | 52.0 | 112.8 | 37.7 | 0 |
| 400 | 51.7 | 113.2 | 19.1 | 1 |
| 800 | 51.6 | 111.8 | 22.4 | 0 |
| 1600 | 52.2 | 112.2 | 15.4 | 2 |

The products agree at every step and on every floor, and no mode touches. Until 2026-11-30 `8640x4800` fell to 23.8 products per run at 1600: near its goal a mover moved less in a step than a float position above 4096 mm can hold, and stood still 0.004 mm short of arriving. A position now keeps what its moves leave over ([invariants](../README.md#invariants-and-contracts)).

`convergence-profiles.json` does the same for the other profiles and policies: Original, RVO, Reciprocal, Reciprocal with parking, junction and corridor traffic, Improved with predictive passing and Improved without SAFETY STOP, each at the four steps, on the same floors and three seeds: 360 runs in about six and a half minutes on the same machine, against a budget of 600 seconds. Products per run at 200, 400, 800 and 1600 steps per second, on `main` before the change and after it:

| Mode | On `main` | After |
| --- | --- | --- |
| Original | 53.8, 53.0, 53.8, 38.3 | 53.7, 52.5, 53.7, 53.9 |
| RVO | 39.3, 38.2, 39.0, 33.2 | 38.3, 39.0, 39.2, 40.6 |
| Reciprocal | 50.1, 50.0, 50.2, 34.3 | 50.9, 49.9, 49.6, 49.7 |
| Reciprocal with traffic | 52.1, 52.1, 52.1, 35.9 | 51.3, 51.8, 50.4, 52.2 |
| Improved with passing | 50.9, 50.8, 50.6, 34.4 | 51.7, 51.3, 51.5, 51.1 |
| Improved without SAFETY STOP | 51.8, 51.1, 51.9, 33.7 | 51.4, 51.5, 51.5, 51.8 |

On `main` every one of them lost its products on `8640x4800` at 1600, for the same reason. Two measures still move with the step while the products do not. Without SAFETY STOP Improved's contacts vary several-fold between steps ([open points](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-step-independence#open-points)). And the mover-seconds waiting grow at finer steps under Original and Reciprocal, for two different reasons ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-convergence-checks#design)):

- **Under Original it is the measure.** A mover waits while it moves slower than 10 mm/s, by the speed of one step. Original's acceleration in a standoff is the full force one way or the other, which changes the velocity by 120 mm/s in a default step: a mover that stands still alternates between -80 and 160 mm/s and does not count. Measured by displacement over windows of 0.1 s, Original waits 1,189, 1,206 and 1,417 mover-seconds at 200, 800 and 1600 steps per second over 30 runs, where the sweep's measure counts 173, 370 and 983.
- **Under Reciprocal it is the movers, at the default step.** Both measures agree: 1,883, 3,454, 3,952 and 3,983 mover-seconds at 200, 400, 800 and 1600 over the same runs, with 58.7, 57.4, 57.6 and 56.7 products per run. The finer steps agree with each other; at 200 steps per second the movers wait half as long. SAFETY STOP is not the cause and the right-hand bias of a mover at rest is a part of it; the rest is not known.

So Original's waiting does not compare across steps, and Reciprocal's at the default step is about half of what a finer step gives. Both sweeps are reports: nothing in them fails when a step does not converge. The cases that fail are the pressure suite's, on its short scenarios ([golden and pressure lines](#golden-and-pressure-lines)).
