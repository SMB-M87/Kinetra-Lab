# i4sim

A local C++20 factory simulation, ported from the C# Industry 4.0 reference. Movers carry products between producers on a grid floor, and optional traffic policies keep them from blocking each other. It runs as a graphical session, from the bundled launcher or on its own, and as a batch program without a window. People use it to watch and compare motion and traffic policies; the [optimization issues](https://github.com/SMB-M87/Kinetra-Lab/issues?q=is%3Aissue+label%3Aarea%3Ai4sim) build on those results. [Setup and commands](Project-overview#quick-start) are in the root README.

![i4sim: movers carry products between producers on a factory floor](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/i4sim-clip.gif)

## Table of contents

- [Purpose and scope](#purpose-and-scope)
- [Concepts](#concepts)
- [Run](#run)
- [Controls](#controls)
- [On screen](#on-screen)
- [Structure](#structure)
- [How it works](#how-it-works)
- [Invariants and contracts](#invariants-and-contracts)
- [Changing this module](#changing-this-module)
- [Tests](#tests)
- [Provenance and differences](#provenance-and-differences)
- [Open points](#open-points)

[Parent guide](Labs) · [Project overview](Project-overview) · [Documentation index](Home)

## Purpose and scope

i4sim answers one question: how does a fleet of movers behave on a given factory layout under a given steering profile and set of traffic policies? It loads a JSON blueprint, generates a product workload, and reports throughput, contacts and waiting.

The reusable mechanisms (weighted grid, A*, steering, reciprocal avoidance, contacts, the traffic gate, route following, stall detection, the launcher menu and overlays) live in [Kinetra](https://github.com/SMB-M87/Kinetra/blob/main/README.md); i4sim chooses when and with which values to use them. The exact rules of every policy are in the [factory simulation architecture](I4sim-architecture), the file formats in the [blueprint guide](I4sim-blueprints), the suites, benchmark and experiments in the [test guide](I4sim-tests).

## Concepts

| Term | Meaning |
| --- | --- |
| Blueprint | A JSON layout: floor, grid cell size, movers, producers, forbidden zones. A data format: changing a field is a contract change |
| Positions in a blueprint | A mover's `position` is the top-left corner of its footprint, which is also its parking place; a producer's `position` is the center of its symbol, and its `processing` the top-left corner of the square a mover stands in while it works. A unit's id is its model, an underscore and the file's id (`APM4220_1`). The simulation works with centers |
| Factory space | Millimeters from the floor's top-left corner, **Y down**. The camera's world has Y up; Kinetra's `flip_y` converts |
| Tick, step, UPS | A tick runs one step of `MotionSettings::steps_per_second` (200, 5 ms, by default). Rules are in seconds, so a finer step simulates the same factory more finely; UPS, ticks per wall-clock second, only sets the pace. Inside, a velocity is in millimeters per step and an acceleration in millimeters per step squared; the inspector shows both per second |
| Mover, route | A rectangular vehicle with a parking place, at most one goal and one product. `Mover::route` is a Kinetra [`RouteFollower`](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation-following) passing waypoints by i4sim's `PassWithinReach` |
| Producer, product, recipe | A station with a processing place and a bounded queue; a product needs a fixed sequence of interactions and keeps one mover until complete |
| Goal source | Who chose a goal (`Mover::goal_source`): `automatic`, `manual`, `parking_staging` or `making_way` |
| Comparison, A and B | Two runs of one blueprint and seed in one window, side by side: A is the run, B the same run with one setting turned the other way ([side by side](#side-by-side)) |
| Disruption | A mover that fails (`Mover::operator_held`, no other state), a producer that stops or an aisle that closes, and its repair, or a product rushed to the front of every queue: an input the simulation applies at a tick boundary and keeps ([disruptions](#disruptions)) |
| Aisle | A strip of free cells through a cell of the floor, along the axis with the longer free run (a tie goes across), reaching `FloorPlan::aisle_reach` (2) cells each way and named by that cell (`AISLE col,row`); strips may overlap. Not the floor plan's corridors, which most blueprints barely have ([disruptions](#disruptions)) |
| Route / corridor recovery | A Navigation route around blocked cells for a mover without progress (`MotionSettings::route_recovery`); backing one of two facing movers out of a corridor (`RETREAT`) |
| Zone, exit pocket | A junction or corridor admitted one mover at a time, and the space behind it reserved with the admission |
| Contact | A mover pair, or mover and wall, that starts touching: counted once, its ticks separately |

Every time the HUD and the inspector show is in simulated seconds, never in ticks: i4sim has a real scale, and its step is a numerical choice that must not show in what it measures (the HUD's TIME and contact DURATION, the inspector's waits, contact time and when a stall was detected). Labs without a scale, Demo and Dotio, may count in ticks.

## Run

Every build needs nlohmann JSON (3.11+); the graphical session also SDL2 and OpenGL. Build as in the root [quick start](Project-overview#quick-start), then from the repository root:

```sh
./build/kinetra --variant i4sim
./build/kinetra_i4sim --blueprint labs/i4sim/blueprints/3840x2400.json --run --ups 200
./build/kinetra_i4sim --blueprint labs/i4sim/blueprints/3840x2400.json --ticks 1000000 --seed 42 --output /tmp/i4sim-results
```

The session opens on the **blueprint screen**, the catalog that CMake copies to `i4sim-blueprints/` beside each executable; a blueprint loads paused behind a RUN button in the middle of the screen. It is a page of cards, the same as i4sim's page in the launcher (`i4sim::catalog_cards()`): first the [showcase scenes](I4sim-blueprints#showcase-scenes), small blueprints whose `scenario` section makes them play and repeat as soon as they load, then the blueprints. Batch mode needs no window and builds with `KINETRA_LAB_BUILD_RUNTIME=OFF`.

| Option | Effect |
| --- | --- |
| `--blueprint FILE`, `--blueprints DIR` | Load one file (and apply its `scenario`); use another catalog |
| `--seed N` | The workload seed of every simulation the run builds, in every mode: the graphical session's blueprints and their restarts, the batch run and the agent channel's (default 42) |
| `--ticks N` | Batch mode: run up to N ticks (at most 100,000,000, or until the time cap) |
| `--output DIR`, `--inspect MOVER` | Batch mode: write `summary.json` ([below](#run)); write the inspector of one mover as one JSON object per tick |
| `--control-port N` | With `--blueprint FILE`: run the factory without a window under the [agent channel](Shared-diagnostics#agent-channel), paused until the agent steps it; `inspect MOVER` there names a mover as `--inspect` does |
| `--record FILE`, `--replay FILE [--to TICK]` | With `--control-port`: record the run; alone: replay a record without a window, from its blueprint, seed and ups, to a tick, and print one JSON line ([run records](Shared-diagnostics#run-records)) |
| `--run`, `--ups N`, `--frames N` | Graphical: start every blueprint running, at N ticks per second (1 to 1,000,000); stop after N frames |
| `--data DIR`, `--data memory` | Graphical: keep the run's saved data in `DIR`, or nothing; omit for the data folder ([saved data](Shared-saved-data)) |

The simulation writes no file: `Simulation::summary()` returns the text, ending in `}\n`, and `kinetra_i4sim` writes it as `DIR/summary.json` through a `kinetra_lab::FolderStore`, an atomic write with `\n` line ends on every system; a folder it cannot write stops the run with `Cannot write simulation summary: DIR (<the store's reason>)` ([#1226](https://github.com/SMB-M87/Kinetra-Lab/pull/1226)). `summary.json` holds the run's [report](#the-run-report), the same numbers the window shows: the totals (`blueprint`, `ticks`, `seconds`, `stepsPerSecond`, `finished` once the time cap is reached, `completed` products, `contactTicks`, `collisions`, the contacts that started, `safetyStops`, `safetyStopTicks`, `waitingShare` of all mover time), `throughput` (`binSeconds` and the products `finished` in each bin), `presence` (the floor grid's `width`, `height`, `cellSize` and its `ticks`, one per mover per tick in each cell, row by row), `stallCount` and the longest `stalls` kept (`mover`, `started` and `ticks`, `startedSeconds` and `seconds`, `ongoing`, `reason`, `blocker` or null, `position`, the producer it was `near`), then one object per mover (`distance` in millimeters, `idleTicks`, `transportTicks`, `interactions`, `blocked` for held, `waitingSeconds`, `contactTicks`), per producer (`interactions`, `processingTicks`, `idleTicks`, its `queue` of product ids, `blocked`) and per product, completed first, then open (`kind`, recipe `step`, `state` as a number in the order waiting, transporting, queued, processing, completed, the ticks it was `created` and `finished`, `transportTicks`, `processingTicks` and its transport `distance`), and, once the run has any, `disruptions`, one per failure or stop ([disruptions](#disruptions)). Counts are in ticks of the run's step; `seconds` and `stepsPerSecond` convert them.

## Controls

| Input | Action |
| --- | --- |
| R, G | Restart with the same seed and settings; toggle the workload |
| Space, T, V, in debug mode | Pause and run, run one tick, and slow motion (1, 1/2, 1/4, 1/8 of the UPS): the [time controls](Launcher-overlays#time-controls) every lab shares, held in `FactoryController::time()`. Space also ends the wait for RUN |
| Q / E | Halve / double the ticks per second, i4sim's own fast-forward; slow motion is a factor on it |
| 1–6 | Toggle the Grid, Heatmap, Paths, Forces, Borders and Detection layers (Debug Mode) |
| Left-button drag, wheel or pinch, F | Pan (the floor under the pointer stays under it), zoom (Debug Mode), fit the floor |
| Left / right click | Inspect a mover or producer, at the release of a press that stayed still / also break or repair the mover, stop or start the producer, as a recorded [disruption](#disruptions); Shift + right click only inspects. A left click on free floor with nothing selected picks the [aisle](#disruptions) there; with a producer or aisle selected it only clears the selection, with a mover selected it picks nothing. The right button never pans |
| B, or a click on the chip | Break or repair the selected mover, stop or start the selected producer, close or open the selected aisle ([disruptions](#disruptions)); the settings panel lists `B  BREAK / REPAIR SELECTED` |
| U, or a click on the second chip | Rush the product the selected mover carries, once; nothing without one ([disruptions](#disruptions)) |
| Shift + left click | Send the selected mover there as a manual goal |
| Click a card, or hover it and press Enter; click the page arrows | On the blueprint screen, load that blueprint; turn the page |
| Escape / M | On the blueprint screen, leave i4sim |
| Enter / Space | On the blueprint screen's error page, retry the load |
| SETTINGS / Ctrl | Open the settings panel, with BLUEPRINTS back to the blueprint screen; the simulation pauses |
| DEBUG / Shift+Ctrl | Open the debug menu, which switches Debug Mode on |
| REPORT / P | Open the [run report](#the-run-report) so far over the paused run; CONTINUE, a click on it or P (after its lock) closes it and the run goes on. At the time cap it opens by itself, once, as RUN COMPLETE with CLOSE; R restarts once it is closed |
| COMPARE / C | Open the chooser of [side by side](#side-by-side): ↑/↓ or a click or tap choose the setting B turns, Enter or START starts, Esc, C or a tap outside closes it. While comparing the cell reads END, and END or C ends the comparison |
| Touch: drag one finger | Pan, as a left-button drag |
| RESTART FLOOR, or R | The debug menu's row under SINGLE TICK in SIMULATION, which shows its key `R`: restart as R does and forget the selection; during a comparison both runs, which wait for RUN. It is how a phone restarts: i4sim shows no on-screen button, so its HUD keeps the full width ([#1231](https://github.com/SMB-M87/Kinetra-Lab/pull/1231)) |
| Touch: tap | As a left click: inspect, pick an aisle, or press RUN; a tap on a chip applies it to the selection |

i4sim moves its camera by the pointer only: WASD, the arrows and a gamepad do nothing there, on the blueprint screen and in its panels too, and there is no move stick ([pointer-only labs](Labs#pointer-only-labs)). A drag pans unless it began on a panel, the debug menu or the inspector, for the mouse and the finger alike, and a press a panel took selects nothing at its release ([#1075](https://github.com/SMB-M87/Kinetra-Lab/issues/1075)). i4sim reads its actions through its own bindings (`i4sim::bindings()`: the left button as Kinetra's drag button, and the keys above, written out) and its on-screen controls (`i4sim::touch_controls()`), which show and hide as in every lab ([touch controls](Labs#touch-controls)); while they show, all the HUD's text moves between them ([the HUD](I4sim-docs-cards#the-hud) says how).

SETTINGS and DEBUG open the [settings panel](Launcher-overlays#settings-policy) and the [debug menu](Launcher-overlays#debug-menu) every lab shares; i4sim's rows are listed with their cards ([cards](I4sim-docs-cards#the-debug-menu)), its own code in [controller_menu.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/src/control/controller_menu.cpp).

A setting or goal the simulation rejects shows its reason on a message card and changes nothing.

## On screen

Everything i4sim draws over a loaded blueprint has an explain card, as in every lab ([explain cards](Labs#explain-cards)): the `?` button at the right of the toolbar turns explain mode on. i4sim's card blocks are on its [cards page](I4sim-docs-cards), compiled into [cards.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/src/cards.h). A test loads blueprints with every layer, section and policy on and requires that nothing on screen lacks a card (`kinetra_i4sim_explain_tests`).

- **Explain mode.** While `?` is lit, Kinetra's kit draws a thin border around the window and a small `?` beside the pointer; the factory keeps running. Nothing starts by itself when a blueprint first runs, and no strip of hints shows (#938).
- **Memory.** The run's CALM MODE, SOUND and store live in the `GuideMemory` that the launcher keeps for the run ([shared Lab code](Labs#shared-lab-code)), so they hold across blueprints.
- **The blueprint screen** registers its rows and buttons too, but Kinetra's launch menu draws a whole frame of its own, so the `?` button and the cards do not show there yet.
- **The inspector and AIDS.** The inspector shows the selected mover's state, route, forces, passing plan and stall diagnosis; LOCKED keeps the camera on it. The AIDS layer shows what its steering took into account in the last tick ([`MoverAids`](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/motion_aids.h), [screenshot](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/i4sim-aids.png)).
- **The run report.** The REPORT button on the toolbar, right of where DEBUG shows and drawn as DEBUG is, opens the [run report](#the-run-report) by mouse or touch, so a phone reaches it too; the world does not take its press. The settings panel lists `P  REPORT`, and the button and the report have their cards.
- **Side by side.** The COMPARE cell on the toolbar, right of REPORT, opens a chooser that hangs from it; during a comparison the window splits into A, B and their measurements between them, each half with a tag naming its settings, and the cell reads END ([side by side](#side-by-side)). The cell, the chooser, the tags and the measurements have their cards ([cards](I4sim-docs-cards#side-by-side)).
- **The chips and the recovery panel.** While a mover, producer or aisle is selected, a text button stands beside it: `B  BREAK` or `B  REPAIR`, `B  STOP` or `B  START`, `B  BLOCK AISLE` or `B  OPEN AISLE`, and under a mover that carries a product a second one, `U  RUSH`, stacked at one width; without the key on a touch screen ([disruptions](#disruptions)). From the first disruption on, a read-only RECOVERY panel at the top right, under the toolbar (full width on a phone held upright), shows the latest one's throughput against before, when the floor was back and what it did to the products, in the theme's text colors only. Both have their cards.
- **A closed aisle and a rushed mover.** A closed aisle is drawn as dark cells with grey hatching and a striped barrier across both ends, a rushed mover with a double frame and a double chevron; shapes carry the meaning, with no yellow or red and no text on the floor ([#1173](https://github.com/SMB-M87/Kinetra-Lab/issues/1173)).
- **The status strip.** The run's totals and its motion settings stand at the bottom left on a dark panel, one row each: grey names and bright values in the interface's colours and sentence case, "Running" or "Paused" with a dot, in the theme's `on` while the run goes and dim while paused. Each row wraps where the window is narrow, so a phone held upright gets more lines, not smaller text; the selected producer and the scenario's description stand above the strip in the theme's text colour. The strip is Kinetra's ([status strip](https://github.com/SMB-M87/Kinetra/wiki/Engine-ui-messages#status-strip)); i4sim fills its rows (`strip_counters`, `status_rows` in [hud.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/src/presentation/hud.cpp), [#1236](https://github.com/SMB-M87/Kinetra-Lab/pull/1236)).
- **The message card.** A rejected setting or goal, a horizon too long or a broken blueprint shows as a small card under the toolbar, at the top centre (full width on a phone), with an amber `!` mark, a bright title and a dim detail. A message in capitals is sentence-cased and split at its first `": "` into title and detail; it holds three seconds and fades over one (at once under calm mode), errors of `report_error` too, and the same message again shows anew (`BlueprintSession::message_revision()`). While the recovery panel would cover it, the card moves below the panel (`HudContent::avoid`). Before [#1173](https://github.com/SMB-M87/Kinetra-Lab/issues/1173) the statistics were a yellow line of capitals and a message a red line that stayed; Demo, Dotio and Evo still draw that style ([#1237](https://github.com/SMB-M87/Kinetra-Lab/issues/1237)).
- **The UPS meter.** Under the `UPS reached/set` value of the status strip lies a thin bar, as wide as the number, filled to the share of the set rate the clock reaches: full when the rate is met, short when the device cannot keep up. Its track takes the theme's border color and its fill the accent, with no warning color; it scales with the HUD and stays between the strip's first two lines, on a phone too (`ups_meter()` in [hud.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/src/presentation/hud.cpp), [#1233](https://github.com/SMB-M87/Kinetra-Lab/pull/1233)). Only i4sim has it: its strip is the only one that always shows both rates. The UPS card names it.
- **Colors.** Every set of colors that carries meaning stays apart for every color vision ([colors](I4sim-docs-cards#colors)).

## Structure

```mermaid
flowchart TD
    Main["main.cpp<br/>arguments, batch loop"] --> Session["FactorySession<br/>frame order, panels"]
    Main --> Simulation
    Main --> Channel["ControlledRun<br/>agent channel, no window"]
    Channel --> Controller
    Session --> Screen["BlueprintScreen"]
    Session --> Controller["FactoryController<br/>input to commands"]
    Session --> Draw["draw_world, draw_hud"]
    Controller --> Blueprint["BlueprintSession<br/>load, restart, run, message"]
    Controller --> View["ViewControl<br/>layers, selection, camera"]
    Controller --> Menu["ControllerMenu<br/>debug-menu rows"]
    Menu --> Blueprint
    Menu --> View
    Blueprint --> Simulation["Simulation<br/>commands, tick order"]
    View --> Simulation
    Draw --> Simulation
    Simulation --> Core["Components<br/>Fleet, Traffic, Production, MotionStep, ..."]
    subgraph headless ["kinetra_i4sim_logic: no window"]
        Channel
        Controller
        Blueprint
        View
        Menu
        Simulation
        Core
    end
    subgraph presentation ["kinetra_i4sim_presentation"]
        Session
        Screen
        Draw
    end
```

*Takeaway:* everything that decides is headless and tested without a window; the presentation orders a frame, shows panels and draws, and the drawing only reads the simulation. `main.cpp` runs one of three: the graphical session, the batch loop over a `Simulation`, or with `--control-port` a `ControlledRun`, which steps the same `FactoryController` from a scripted keyboard and mouse, one tick per frame.

Folders follow the [topic layout](https://github.com/SMB-M87/Kinetra/wiki/Work-conventions#directory-layout), the same under `include/i4sim/` and `src/`:

| Path | Holds |
| --- | --- |
| `include/i4sim/simulation/`, `src/simulation/` | `Simulation`, its data model and its components in `detail/` (listed in the [simulation structure](I4sim-architecture#simulation-structure)) |
| `blueprint/` | The loaders of blueprints and scenarios |
| `controller.h`, `control/` | The headless controller, and B of a comparison (`control/compare.h`) |
| `control.h` | `ControlledRun`, the factory under the agent channel, and the one syntax of a mover that `--inspect` and the channel's `inspect` name (its id, else its index) |
| `presentation/` | The session behind `create_session`, the run report's screen (`end_report.h`), and the comparison's cell, chooser and split (`detail/compare_view.h`) |
| `src/main.cpp` | The arguments and the batch loop |
| [blueprints/](I4sim-blueprints) | The catalog, the showcase scenes and the scenario format |
| [experiments/](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/i4sim/experiments) | The experiment files of `kinetra_bench` |
| [tests/](I4sim-tests) | The suites, the fuzzing target and the experiments' results |
| [docs/cards.md](I4sim-docs-cards) | The explain cards |

## How it works

### A frame of the session

`begin_frame` closes a blueprint after BLUEPRINTS and ages the message; the settings panel and debug menu see the input next (an open panel suspends the simulation and ends the frame); the time keys (in debug mode) act on the run's `kinetra::TimeControl`, as the RUNNING and SINGLE TICK rows do; `handle_input` maps what is left to commands and runs the ticks the time allows, at the UPS times its slow-motion speed; `render` updates the camera and draws.

- **Why a headless controller.** Keys, clicks, messages and the camera fit are rules, tested from a `kinetra::SyntheticInput` in [controller_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/tests/controller_tests.cpp).
- **Three parts.** `BlueprintSession` owns the simulation and its scenario (load, close, restart, replay, RUN, rate, step, message) and the run's time (`time()`: pause, one tick, slow motion), which outlives every blueprint so the toolbar can borrow it, and which the simulation's `RunState` follows each frame; `ViewControl` the view's choices, reading the simulation without commanding it; `ControllerMenu` the rows over both. A selection indexes its simulation, so it is forgotten whenever `BlueprintSession` replaces or closes it.
- **Load, replay, close.** A load builds the new simulation aside, so a blueprint or scenario that fails leaves the loaded one and shows the cause. A scene (a blueprint with a `scenario`) starts running and R replays it running; any other blueprint waits paused behind RUN. R and a scene's replay keep the motion settings and the systems switched off, so a changed setting compares against the original run; a replay that fails closes the blueprint with its cause. BLUEPRINTS closes at the next `begin_frame`, so the frame that asked ends with its simulation. A refused command's message stays four seconds.
- **The fit.** A load, F and FRAME SCENE fit the floor into 90 % of the viewport below the 120 pixels kept for the toolbar and the HUD; the RUN button, 200 by 40 pixels, sits in the middle of it, and a click on it reaches no mover below.
- **Rows act where the state lives.** Each row is a `kinetra::DebugEntry`, rebuilt every frame; motion rows hand a changed copy of the settings to `configure_motion`, which may refuse it.
- **Drawing between ticks.** Movers are drawn between their last two positions (`Simulation::interpolation()`), so motion stays even at 60 frames and 200 ticks per second.

### The run report

`i4sim::run_report(const Simulation &)` ([run_report.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/run_report.h)) is headless: it builds one `RunReport` from the simulation as it stands, and both the window and `Simulation::summary()` read it, so the screen and `summary.json` cannot disagree (#494, [#1140](https://github.com/SMB-M87/Kinetra-Lab/pull/1140)). The window shows it on Kinetra's shared end screen (`kinetra/runtime/ui/end_screen.h`, #476), filled by `end_report_screen` ([end_report.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/presentation/end_report.h)), taken once when it opens:

- **Figures.** FINISHED, PER HOUR, CONTACTS, SAFETY STOPS, STALLS, LONGEST STALL, WAITING (the share of all mover time spent waiting) and MOVERS.
- **Throughput over time** beside the **busiest places**: products finished per bin, the bin the smallest of 10 s, 30 s, 1, 5, 15, 30 min, 1 or 2 h that gives at most 48 bins over the run, and past 96 h a multiple of 2 h that keeps it at 48; the busiest places are the floor's presence counts, summed over the run.
- **The movers that waited most**, four, with their waiting and contact ticks; **the longest stalls**, four, with their clock time, mover, the producer nearest to where they stood and their length.
- **Its fade.** The report fades in over Kinetra's default 0.25 s, read through the theme's motion (`EndScreenState::opacity(theme().motion)`), so in calm mode it shows whole at once ([#1163](https://github.com/SMB-M87/Kinetra-Lab/pull/1163)).
- **Disruptions.** Once the run has any, a DISRUPTIONS section lists the latest four: when, which mover failed, producer stopped, aisle closed or order was rushed, when it was repaired, started, opened or finished, a rush's lead time against the usual one, and whether the floor came back ([disruptions](#disruptions)).
- **Title and action.** Before the cap REPORT SO FAR, badge PAUSED, action CONTINUE; at the cap RUN COMPLETE, badge TIME CAP, action CLOSE. The action is CLOSE rather than RESTART because the end screen counts a click anywhere on its backdrop as its action, and a restart there would wipe the result by accident.

The run collects what the report needs at no choice of a setting: `FloorPlan` counts each mover in its cell every tick (exact and integer, independent of the heatmap and of a step change), and the stall detector keeps a record of every stall, with or without the event log (at most the 64 longest, and a count of all). The clock follows the step: `Simulation` keeps every step change, and `time_at(tick)` gives any tick its simulated time, which the throughput bins and a stall's time and length use. Comparison with an earlier run (#1133) and saving the report as a picture (#1134) are follow-ups.

### Disruptions

The user can break a mover, stop a producer, close an aisle or rush an order while the factory runs and watch it recover ([#493](https://github.com/SMB-M87/Kinetra-Lab/issues/493), [#1166](https://github.com/SMB-M87/Kinetra-Lab/pull/1166); the aisle and the rush [#1169](https://github.com/SMB-M87/Kinetra-Lab/pull/1188), offered on the thing itself as the user chose in its sketch A). A disruption is an input like any other, so a run with one repeats to the same fingerprint.

- **What fails.** A failed mover is a held one (`Mover::operator_held`): it stops, routing treats it as an obstacle, production gives it no goal, the stall detector skips it, it keeps its product and it is drawn in the alert color; after the repair it takes work again. A stopped producer takes no interaction (`Producer::blocked`).
- **A closed aisle.** An [aisle](#concepts) closes by weight, not by blocking its cells: they get a routing weight of 4096 on top of the heatmap's, so a mover inside still has a path and drives out by the nearer end, then on to its goal; blocked cells would strand it. No route enters from outside: a planned route that would is refused, routes that cross the aisle are replanned at the tick it closes, the path follower's shortcut may not skip into it, refinement and route recovery treat its cells as obstacles, and MAKE WAY and corridor recovery take no route through it (MAKE WAY then reports unavailable and the through mover waits). Whether a segment crosses closed cells is asked of Kinetra's `WeightedGrid::clear` on a grid of the closed cells, so Lab samples no segments. A goal aimed at a closed cell is refused, `GOAL REJECTED: AISLE CLOSED`, also when it would snap outside; an automatic goal inside waits until the aisle opens. An aisle that holds a station's processing place keeps that station unserved while closed.
- **A rush order.** The product the selected mover carries goes to the front of each producer queue it joins, behind earlier rushes and never ahead of the product being processed, and its station choice weighs only the rushes ahead of it. A rush cannot be undone: it ends when its product is finished.
- **One entrance.** Every disruption goes through `Simulation::disrupt(Disruption)` ([disruption.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/disruption.h)), called only between ticks; one that would change nothing is not kept. It is kept as an `AppliedDisruption`: what, the first tick that runs with it, and a count `delayed`: the product on the failed mover, the queue at the stopped producer, the routes an aisle rerouted, the products a rush overtook. Its target is a mover or producer index, an aisle's cell, or a product id (sequential, the same for one seed). The window's chips, B, U and the right click (`toggle_mover`, `toggle_producer`), the agent channel and the scenario all call it. A snapshot keeps no closed aisles or rush flags: restore rebuilds them from the recorded disruptions, so its format did not change.
- **Recorded.** The agent channel takes `disrupt <mover|producer> <id or index> [repair]`, `disrupt aisle <x,y in mm, or cell> [repair]` and `disrupt rush <product>` (`ControlledRun` in [control.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/control.h), through Kinetra's `ControlTarget::commands`), so a `--record` file replays it at any window size; the record version stays 1.
- **Scripted.** A blueprint's `scenario` takes `"disruptions": [{"seconds": 20, "mover": "APM4220_1"}, {"seconds": 50, "mover": "APM4220_1", "repair": true}]`, or `"producer": "<id>"`, `"aisle": <cell>` or `"aisle": {"x": mm, "y": mm}`, `"product": <id>` (no `repair`); `load_scenario` checks the names, an aisle must lie on free floor, and a rush of a product that does not exist yet or is finished at its time is skipped, and the simulation applies each at the first tick boundary at or after its time (`Simulation::schedule`). `--ticks` and the bench adapter apply them; the adapter passes only a scenario's disruptions on.
- **The chip.** Of the four sides of the selection it takes the one that covers the fewest other movers and producers and nothing of where the selected mover is heading; it stays inside the viewport, off the toolbar, the HUD and the recovery panel, and shows only while neither the settings panel nor the report is open. On a touch screen it is at least a finger high, and picking uses Kinetra's tap targets (`touch_hit`), by mouse 12 pixels. It takes the press, so the world under it does not. One function places it in `advance` and in `render`, so headless tests see the chip the screen shows ([disruption_view.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/presentation/detail/disruption_view.h)).
- **Recovery, one source.** `recoveries(simulation)` in [run_report.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/run_report.h) gives one `Recovery` per disruption, read by the panel, the report and `summary.json`. Its window is 60 s, or the time before the disruption when that is shorter, at least 5 s; earlier, the panel says it is too early to compare. *Throughput* is products finished per minute over the trailing window against the same window before. *Back after* is the time until the trailing rate is again at least 90 % of the earlier one; it is never shorter than the window, so a floor back in the first window reads *back within* it. With nothing finished before, the panel says so and claims no return. Nothing counts as lost: i4sim never drops a product. The panel names each kind in its own words: `FAILED AT` / `REPAIRED AT` and `DELAYED n`, `STOPPED AT` / `STARTED AT`, `CLOSED AT` / `OPENED AT` and `REROUTED n`, `RUSHED AT` / `FINISHED AT` and `OVERTOOK n`; a rush adds `LEAD TIME`, from its product's creation to its finish, with `USUAL`, the mean lead time of the products of its kind finished before it, when there are any.

`summary.json`'s `disruptions` hold `kind` (`mover_failure`, `producer_stop`, `aisle_block`, `rush_order`), `target` (an id, `AISLE col,row` or `ORDER n`), `tick`, `seconds`, `endedSeconds`, `delayed`, `windowSeconds`, `beforePerMinute`, `nowPerMinute`, `backAfterSeconds`, `leadSeconds` and `usualLeadSeconds`, null where there is no number. Disruptions are not in the event log, whose events are mover events.

### Side by side

The same blueprint and seed run twice in one window, A with the current settings and B with one setting turned the other way, and their measurements stand between them ([#495](https://github.com/SMB-M87/Kinetra-Lab/issues/495), [#1165](https://github.com/SMB-M87/Kinetra-Lab/pull/1165); sketch A, the user's choice of 2026-12-20). Two runs in one process are exact, because `Simulation` has no global mutable state: in lockstep they give the same `store()` snapshots as two separate runs.

- **Choose.** The chooser lists GUARANTEED AVOIDANCE, STEERING (improved and reciprocal), JUNCTION TRAFFIC, CORRIDOR TRAFFIC, PREDICTIVE PASSING, MAKE WAY and SAFETY STOP, each with the value B gets, the opposite of A's; one setting at a time. `compared(MotionSettings, CompareChoice)` ([compare.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/control/compare.h)) turns exactly that one; the guarantee needs RECIPROCAL, so turning it on also sets that profile, and turning STEERING away from reciprocal also turns the guarantee off. While the chooser is open only it takes keys and the pointer.
- **Start.** START restarts A and B at tick 0 on the run's seed. B is built by `BlueprintSession::build(motion)`, the same function a restart uses, from the loaded blueprint, seed, rate, switched systems and scenario, so B is A with one change by construction. Forking B from A's current tick was rejected: their measurements would share a history.
- **Lockstep.** `ComparedRun` owns B. Each frame A advances as a single run does, then `CompareView::advance` calls Lab's `lockstep` ([shared Lab code](Labs#shared-lab-code)) to tick B up to A's tick count within the same timed ticks, so the frame budget counts both runs. `ComparedRun::follow` carries A's rate, workload, pause and running state, the debug menu's system switches and a motion edit (with B's one change on top) over to B, and rebuilds B whenever `BlueprintSession::generation()` changes, which a restart does even when A is already past B's tick. There is one clock: pause, a single tick, Q/E, RUN and the touch R act on both. B is drawn with A's interpolation, so on equal ticks both halves show the same picture between ticks too.
- **Layout.** Lab's `side_by_side(area)` splits the area under the toolbar: on a window wider than high A left, B right and a column of 150 to 190 pixels between them; on an upright phone A on top, B below and a band between them; the measurements never take more than a third. A tag in each half's top-left corner names its settings, and every setting in which the runs differ, the chosen one first (`compare_differences`). Each half has its own camera fitted to its floor; a drag or pinch in either moves both, and F fits both.
- **Measurements.** COMPLETED, COLLISIONS, CONTACT TICKS, SAFETY STOPS and WAITING %, from [`run_report`](#the-run-report) of each run, refreshed twice a second: in the column as two bars in A's and B's colors with the better value bright, on an upright phone as cells of 110 pixels in two lines (`measure_cells`), which below 350 pixels wide show four, WAITING % dropped.
- **Disruptions in both runs.** A click or tap on A selects as in a single run, the selection is drawn there and the chips sit on A; B, U and the chips work as usual ([#1188](https://github.com/SMB-M87/Kinetra-Lab/pull/1188)). B receives every disruption A records, of all four kinds, applied just before it steps to the recorded tick (`ComparedRun::mirror`); one B's scenario already applied changes nothing the second time. Both runs repeat on one seed.
- **What is off.** Clicks on B, and manual goals by Shift on either side, are off, because a goal would differ between the runs; pan and zoom stay. REPORT and the recovery panel are hidden and the report does not open, since the numbers are already on screen. The agent channel has no window, so no comparison.
- **End.** END or C drops B; A goes on as the single run from where it is. Leaving to the blueprint screen ends the comparison too.

Several settings changed at once, and inputs other than disruptions applied to both runs, are not built.

### A tick of the simulation

`Simulation::tick` opens a product, refreshes the heatmap, runs the parking interlock, moves, advances production, turns the shuttle, observes stalls, counts presence, advances MAKE WAY and updates waiting counters ([tick order](I4sim-architecture#simulation-structure)). Two choices explain most of the code:

- **One snapshot per tick.** Every decision reads the same positions, in a stable mover order, so a run is reproducible tick for tick.
- **Policies set targets; steering drives.** A traffic policy puts up a stop line or a temporary target that the existing steering follows; it never moves a body. A stop line only brakes, so it never pushes a mover sideways into a neighbor.

### A motion tick

`MotionStep` ([motion_step.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/motion_step.h)) runs two of Kinetra's [pipelines](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/simulation/pipeline.h), whose type lists are the order: six systems once a tick (`MotionPipeline`), and inside `MoveMovers` eight steps for every mover that moves (`MoverPipeline`).

```mermaid
flowchart TD
    RoW["RightOfWayAdapter<br/>grants and ends rights of way<br/>from the last tick's state"] --> Prep["PrepareRoutes<br/>with coordination on, follows every route first"]
    Prep --> Snap["SnapshotBodies<br/>every body with bounds and a spatial index;<br/>held, standing and right-of-way movers fixed in it"]
    Snap --> Coord["CoordinateTraffic<br/>corridor recovery, predictive passing<br/>and zone admission against the snapshot"]
    Coord --> Move["MoveMovers<br/>the eight steps of every moving mover"]
    Move --> Contact["ContactResolver<br/>counts contacts that started<br/>and pushes touching bodies apart"]
```

*Takeaway:* six systems once a tick, in this order; only `MoveMovers` moves a body, and contacts are counted after every mover moved.

```mermaid
flowchart LR
    NQ["NeighborQuery<br/>movers and borders around"] --> CT["ChooseTarget<br/>waypoint or control"] --> MS["MoverSteering<br/>the profile's acceleration"] --> Acc["Accelerate<br/>new velocity, capped"]
    Acc --> SS["SafetyStop<br/>cut the move"] --> Adv["Advance<br/>move, with the carry"] --> TP["TrackProgress<br/>route progress"] --> Arr["Arrive<br/>snap when clear"]
```

*Takeaway:* every moving mover takes these eight steps; a held or standing mover takes none, and a mover without a product counts an idle tick.

The contexts in [motion_tick.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/motion_tick.h) only carry what one system hands the next; state that outlives a tick is a member of its system, held by value, so a copied simulation carries it. With SAFETY STOP on, the steps run in passes over the fleet (#244, D6): every mover up to `Accelerate`, then SAFETY STOP's plan of every move at once, then every mover's cut and `Advance`, then every mover's `TrackProgress` and `Arrive`, so an arrival's snap checks its neighbors where they ended the tick ([safety stop](#safety-stop)). Without it, movers move in turn, each through all its steps, and a replan sees the fleet as it stands then.

**Switching a system off** is a debug function of the SYSTEMS section, never a setting ([switching systems off](Launcher-overlays#switching-systems-off)); `detail::motion_systems` lists every system with its label. Two have a row: off, `PrepareRoutes` lets each mover follow its route in its own step, after coordination read the routes as the last tick left them, and `ContactResolver` neither counts nor resolves contacts (no mover shows one). RIGHT OF WAY and SAFETY STOP have none: their settings are their switches and give the same run. The others hand later systems what they read without a guard (the snapshot and its spatial index, a mover's surroundings), or would leave the last tick's stop lines and controls in force. R and a scene's replay keep the switches, as they keep the settings; RESET PARAMETERS switches every system on again (`kinetra::enable_systems`), and a new blueprint starts with every system on. While one is off, the session's summary ends in ` | systems off: …`; the command line cannot switch one, so `--inspect` records never name one.

Diagnostic forces and aids are computed only when shown and never change a run; under `keep_steering()`, which the controller turns on (about 4 % of the ticks per second), a choice made while paused refills them at once ([`RefillDiagnostics`](https://github.com/SMB-M87/Kinetra/wiki/Engine-simulation#diagnostics-of-a-paused-simulation)).

### Waiting for a producer

A mover that waited for its producer at its own place in a parking block got shut in by neighbors parking around it, and `test-environment` stopped for good ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-29-i4sim-enclosed-parking)). So a mover with no way out past the parked others has an *enclosed* place (`Fleet::enclosed`): allocation counts it one mover length farther, and while its product waits it holds at a free cell near the producer instead. A departing mover takes a route refined around standing movers (`route_around_boxes`) when there is one. The holding place is the free cell nearest the producer, clear of its processing goal and of other movers and their goals. It is also no passage one cell wide (`FloorPlan::passage_cell`, a free cell closed on both sides along one axis), such as the aisle between two producers on `4320x2400`, where a waiting mover closed the way through.

### Steering profiles

Routes come from A* on the weighted grid, where the heatmap makes crowded cells dearer; a mover without progress for 0.5 s replans. With PLANNER → OFF the route is the destination alone, which suits open floors only: steering cannot leave a concave pocket.

| Profile | How a mover avoids others |
| --- | --- |
| Improved (default) | Priority steering's collision force, then seek-and-avoid with exact rectangular clearance |
| Original | Priority steering alone, as in the reference |
| RVO experiment | Tangent steering around predicted conflicts |
| Reciprocal | Kinetra's reciprocal avoidance, rectangular envelopes, 2 mm clearance; parked and held movers do not cooperate |

Each is an alternative of the `std::variant` `ProfileSteering` ([mover_steering.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/mover_steering.h)); none alone prevents contacts.

**Guaranteed avoidance** (`GeometrySettings::guaranteed_avoidance`, [#245](https://github.com/SMB-M87/Kinetra-Lab/issues/245) step 6, off by default; only a bench variant's `geometry` object turns it on) makes Reciprocal keep movers apart by construction with Kinetra's `AvoidanceGuarantee::hard`, and switches SAFETY STOP off whatever its setting says (`safety_stop_on()`): a contact is counted, not cut. Under it each mover's avoidance takes hard constraints beside the ORCA planes: moving movers brake together, parked, held, waiting movers and a right-of-way holder are fixed, and every nearby border is a fixed box, the segment itself, kept the clearance (2 mm) from as a neighbor is, so that no point of it, ends and corners included, comes closer. The border step and the stop lines shape the velocity the avoidance prefers; the hard constraints bound its result, which no border step changes afterwards. The neighbor query reaches as far as the movers' `kinetra::guarantee_bounds()` do, and a mover that arrives snaps to its destination only when its current neighbors leave room, as with SAFETY STOP on. A pair that starts closer than the guarantee allows is counted in `unguarded_solves()` and only kept from closing further.

### Safety stop

On by default. Before any mover moves, every move is cut where it would come within 0.05 mm of a neighbor or cross a border; only the part toward the obstacle is cut, so movers slide along walls. Movers then never touch unless they start touching. Each stop means steering would have let it touch, so stops are counted (`safety_stops()`), logged and exported; every cut, also one of at most 2 mm/s that only keeps a flush mover at the gap, counts in `safety_cuts()`, and the cuts above 2 mm/s, the stop ticks, are the first tier of the [experiments' objective](I4sim-tests#experiments). Under Reciprocal it costs no throughput and about 2 % of the ticks per second; Improved locks more often on tight floors, because it got past parked neighbors by touching them ([measurements](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-28-i4sim-no-contacts)).

Every mover first takes its velocity, and `SafetyStop::plan()` then cuts every move at once with Kinetra's `box_pair_time_of_impact` (#244, D6): each pair at the time of impact of its relative move, both movers by the same share on the axis of impact and neither on the axis along which it slides, each border as a fixed box. A mover keeps the smallest share per axis over its pairs and borders, and where that cuts it, the farthest of that and its move along each axis alone, each cut so (the corner rule, which keeps a mover flush against a wall that steers a hair into it from stopping at the corner of the next border). The cuts repeat in rounds, each on the last round's moves, until none changes: then every pair is clear, no mover order decides, and a pair closing at any step stops at the gap. A mover still changing after 16 rounds (`most_pair_rounds`) stands, with every mover that then would be cut; none did in the measured runs. Borders keep their 0.001 mm gap. A mover that moves away from its partner on the axis of impact keeps its move, and the partner closing in is cut against where it ends the step: along that axis the gap changes linearly in the step, so the follower never comes closer than at its end. Rounds that cut every pair whole follow, so every pair still ends clear. Cutting both, as D6 first chose, made a faster follower brake its leader, which cost the RVO experiment 31 % more cut ticks. A SAFETY STOP event names as blocker what cut the axis the move lost the most on. A mover that rounding put a hair inside a neighbor or border on one axis, within the flush, counts as leaving it only once it is out to touching (`kinetra::FlushExit::at_touch`): counted as leaving as soon as it moved away by however little, its move on the other axis could slide it into the obstacle on both axes, a contact with SAFETY STOP on. Until #244's last step, each mover was cut in fleet order against its neighbors where they stood when its turn came, which depended on the order and erred by up to a step's travel.

### Traffic policies

Each is off by default, in DEBUG → TRAFFIC; the exact rules are in the [architecture](I4sim-architecture#execution).

- **Junction and corridor traffic.** Two movers entering a one-cell crossing or corridor together block each other. Each detected junction or straight corridor gets a `kinetra::TrafficGate`: first come, first served, and only with a free exit pocket. Corridor recovery backs one of two movers already facing each other inside out to its entrance room.
- **Predictive passing** (Improved and Reciprocal). Two head-on movers on an open floor brake in front of each other; Kinetra's [`PassingCoordinator`](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation#predictive-passing) pairs them early on checked side lanes, guarded every tick ([pressure measurements](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-21-i4sim-passing-under-pressure#step-3-measured-result)).
- **Parking traffic.** A return whose parking footprint lies on another mover's route waits at a staging cell, so it cannot seal in a neighbor about to leave.
- **Make way.** When a parked mover blocks a stall, the policy first looks for a checked route around it, else an idle mover leaves for a refuge and returns on a checked route, keeping its product and reservation ([Kinetra's lifecycle](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation-traffic#making-way)); stranded for 1.2 s, it goes back to the factory ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-27-i4sim-make-way), [standstills](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-make-way-standstills)).
- **Departure check.** Where no refined route exists, a departing mover's plain route can run through a parked neighbor. With the check it waits at its holding place for one, at most 6 s, so a sealed-in mover still moves and MAKE WAY can see its stall. When it came (2026-11-27) it raised products and cut waiting by about 40 % under Reciprocal ([measurements](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-27-stall-remedies-in-the-engine)); the stall remedies since have taken that over. The check stays as it is, opt-in and unchanged ([#374](https://github.com/SMB-M87/Kinetra-Lab/issues/374), 2026-12-03): on the lexicographic objective it never loses a tier, it spares Improved its worst jams, and it leaves fewer movers stuck under both profiles. The figures are in the [test guide](I4sim-tests#departure-check).
- **Right of way.** Under Reciprocal, a neighbor whose route runs through a mover's place drives it back, both giving way; two movers nose to nose lock. Kinetra's [`RightOfWay`](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation-traffic#right-of-way) grants a mover that made no route progress for 0.6 s while pushed back or opposed head-on a window of up to 2.4 s in which the others see it as a fixed body; a head-on neighbor steers aside. Original and RVO cannot use it (`LEGACY`) ([head-on](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-29-i4sim-head-on-standstills)).

## Invariants and contracts

- **Its look is its theme.** i4sim's look (`i4sim::theme()` in [theme.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/presentation/theme.h)) is Calm, tight: a soft amber accent, square corners, no shadow, shorter rows and less padding. The RUN button and the scene description take its colors; the blueprint screen's frame measures with the same theme it draws with. It is handed over as in every lab ([its look is its theme](Labs#its-look-is-its-theme)).
- **Determinism.** The same blueprint, seed, settings and commands give the same run tick for tick; the only randomness is the seeded workload. The [golden and pressure lines](I4sim-tests#golden-and-pressure-lines) pin every position, so they need exact floating point (no fast-math, no FMA contraction), and the logic keeps the Lab's [determinism rules](Labs#determinism).
- **No contacts.** With SAFETY STOP on, no move brings movers into touch or across a border. Under guaranteed avoidance, no move brings a pair that started outside the clearance within it, nor a mover within the clearance of a border; what still touches is counted.
- **Units.** Millimeters and seconds outside; `per_tick_settings()` converts them once per settings change into `PerTickSettings`, per step, for the components and Kinetra. Every rule with a time in it is named in seconds in [simulation_constants.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/detail/simulation_constants.h) and converts at the default step to exactly the count the factory had before. Every length and speed there, and every one a component holds or passes to Kinetra, is multiplied by the blueprint's `length_scale` (1 for every file), so a floor scaled by a power of two runs bit for bit scaled ([relation](I4sim-tests#metamorphic-relations)). The rounding guards among them are not: each is relative to the magnitudes it compares (`kinetra::ToleranceMode::relative`, #244 D7), and Improved's seek and Reciprocal's overlap escape relax their time constants exactly over a step (`kinetra::Relaxation::exact`, D4). Positions are floor coordinates, from the floor's top-left corner; where the floor lies in the world is the blueprint's `origin` ((0, 0) for every file), which only what shows the floor in the world adds, so a floor far from the world's origin simulates as precisely as one at it and a moved floor runs bit for bit ([#381](https://github.com/SMB-M87/Kinetra-Lab/issues/381)). A mover keeps what its float position could not take for its next move (`kinetra::advance`).
- **Views read, commands change.** A component's view (`fleet()`, `traffic()`, `motion()`, ...) is a const reference; only `Simulation`'s commands change state, in tick order. Components hold no references to each other, so copies are deep.
- **Motion tick.** The order is the two type lists; no system references another, and no state outlives a tick in a context.
- **Trips.** `route` follows a trip exactly while the mover is `moving()`; its last waypoint is the destination (within 0.05 mm after a recovery detour). The simulation starts a trip only with a route it found and ends it at arrival; the follower never plans or ends one (`route_settings` in [model.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/include/i4sim/simulation/model.h)).
- **Only goals move goals.** A destination changes only through `Goals`, which cancels what depended on the old one. A queue changes only through `Production::enqueue()` and `dequeue()`, whose count reschedules waiting products.
- **Disruptions.** A disruption changes the run only through `Simulation::disrupt` at a tick boundary, and one that would change nothing is not kept. No route enters a closed aisle from outside, and no goal is accepted on a closed cell; a rushed product never passes the product in process or an earlier rush, and stays rushed until it is finished. While comparing, B holds every disruption A recorded, at the same tick.
- **Observation does not decide.** Stall detection and its records, the presence counts, the event log, `FlowMetrics`, the run report and drawing change no decision.
- **Side by side.** B differs from A only in `compared()`'s setting and keeps A's tick count after every frame (`ComparedRun::ticks() == ` A's ticks); on equal ticks both runs equal two separate runs of the same seed, so a comparison changes neither run.
- **Controller.** Calls that touch the simulation require `loaded()`; a load, restart or close invalidates `simulation()`. A failed load changes nothing.
- **Layers.** The logic library uses `Kinetra::Simulation` and only `input.h` and `debug.h` of `kinetra_lab` ([Lab boundaries](Work-agent-guide#lab-boundaries)).
- **A snapshot is the whole state.** `i4sim::store_snapshot()` writes Kinetra's snapshot header and `Simulation::store()`: the blueprint, the seed and the motion settings, from which `Simulation::restored()` builds the simulation, then what each part changes while it runs (`store_state()` in `src/simulation/state.cpp`, and the engine's mechanisms their own); `i4sim::restored_snapshot()` refuses a result whose `fingerprint()` is not the header's ([snapshots](Shared-diagnostics#snapshots)). The counts the [run report](#the-run-report) reads (presence, stall records and their count, the step changes) are part of that state, so a restored run reports as the run it came from; the fingerprint does not include them. The applied and scheduled [disruptions](#disruptions) are too (version 4, since [#1166](https://github.com/SMB-M87/Kinetra-Lab/pull/1166)), and the fingerprint includes them once there is any, so a run without one keeps its fingerprint and its golden lines. A part that gains a member that changes while running stores it, or the snapshot test, which compares the whole state of the restored run with the original's as both go on, fails.

## Changing this module

| To | Change | Test with |
| --- | --- | --- |
| Add a key or menu row | A `FactoryAction` with its keys in `bindings()` and its use in `FactoryController::handle_keys`, or the section's function in `controller_menu.cpp` (a layer also needs `Layer`, `layer_rows` and drawing in `world_view.cpp`) | `controller_tests.cpp`; the graphics suite clicks rows by label |
| Change simulation behavior | The component that owns it | Golden and pressure lines change: print with `KINETRA_PRINT_GOLDEN=1` and explain why in the commit |
| Restructure | Anything | Golden and pressure lines stay identical, and the standard experiment equals its recording ([experiments](I4sim-tests#experiments)) |
| Add a motion-tick step | A type with `run(MotionTick &)` or `run(MoverStep &)` in its type list; hand-offs in the context, state as members | As above, plus a `MotionBench` case |
| Add a rule with a time | Seconds in `simulation_constants.h`, converted in `per_tick_settings()` | The step cases, then the convergence experiments |
| Add a setting or policy | `MotionSettings`, its component, `configure_motion`, a row, `scenario.cpp` and the [format](I4sim-blueprints#scenario-section-format) | Simulation cases; a scene that shows it becomes a showcase scene |
| Add a setting to compare | A `CompareChoice`, in `compare_choices`, `compared`, `compare_name` and `compare_value`, and its card | `compare_tests.cpp`'s case for each choice; `compare_view_tests.cpp` for the chooser's height |
| Add a blueprint field | `blueprint.cpp` and the blueprint guide; the bundled originals stay unchanged | Loader cases |

Pitfalls: convert Y with `flip_y` at the camera, never in the simulation; divide world-unit line widths by the zoom; the drawing order is the layering. No test is pixel-exact: compare frames saved with `I4SIM_CAPTURE`.

## Tests

The suites (rules, pinned golden and pressure runs, the contact soak, the controller, the agent channel, the explain cards and the graphics), how to run them, the motion benchmark and the experiments of `kinetra_bench` are on the [test guide](I4sim-tests); its [running](I4sim-tests#running) section holds the commands.

## Provenance and differences

Reference: [SMB-M87/i4sim](https://github.com/SMB-M87/i4sim) at `47230111b69c535d59fda4fe8af90fb7aaa80787`. Five of its blueprints are bundled with only the cap changed (`timeCap` in seconds), `MAS-demonstrator` is the test fixture `test-environment`, and `H` became a showcase scene; MIT attribution is in [LICENSE](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/LICENSE), and translated engine algorithms carry the [engine license](https://github.com/SMB-M87/Kinetra/blob/main/LICENSE). Both recipes are implemented: Trimmer with four interactions and TrimmerPersonalized with six, 5 s each. Deterministic ticks replace MQTT and the actors; waypoint paths replace Bezier curves; each mover keeps its own parking place; contacts are episodes instead of a cooldown; one `summary.json` replaces the text logs; `RVODeadlock` became the RVO experiment, and radial-border steering is no mode. Bit-for-bit parity is therefore ruled out.

## Open points

- With every layer on, the debug menu needs about 700 pixels (810 with AIDS).
- A parked mover can still seal an exit that MAKE WAY cannot open; DEPARTURE CHECK only delays the departure into it.
- Predictive passing and RIGHT OF WAY stay off by default: passing is mixed under Improved, and RIGHT OF WAY costs a few products ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-27-stall-remedies-in-the-engine)).
- A free mover whose enclosed place is shut in waits in the aisle, up to 150 s, and RIGHT OF WAY sees a first stall only after a route recovery ([standstills](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-make-way-standstills#open-points)).
- The HUD does not show SAFETY STOP's count, nor which systems are off; only the SYSTEMS rows do.
- Waiting under Original and Reciprocal, and Improved's contacts without SAFETY STOP, still move with the step ([convergence](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-convergence-checks#open-points)).
- No result pins two orders of a motion tick. Route preparation before the snapshot changes no run today: preparation changes only routes and progress counts, which the snapshot does not read, as a moving mover always keeps a waypoint. An arrival ends its trip's count of ticks without progress ([#363](https://github.com/SMB-M87/Kinetra-Lab/issues/363)), so whether progress is tracked before or after it changes nothing either.
