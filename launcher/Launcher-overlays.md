# Launcher and overlays

How Lab composes Kinetra's launcher, session requests and settings overlay into one program, and which overlay policy every Lab application shares. The mechanisms themselves (menu, `SessionHost`, `run_launcher`, `SettingsOverlay`, `DebugMenu`) are Kinetra's; their contracts are in [launcher, sessions and overlays](https://github.com/SMB-M87/Kinetra/wiki/Engine-launcher-overlays).

## Table of contents

- [Composition](#composition)
- [Navigation](#navigation)
- [Settings policy](#settings-policy)
- [Time controls](#time-controls)
- [Debug menu](#debug-menu)
- [Tests](#tests)

[Directory guide](Home) · [Project overview](Project-overview) · [Documentation index](Home)

## Composition

```mermaid
flowchart LR
    Main["launcher/src/main.cpp<br/>arguments, seed"] --> Apps["launcher::applications()<br/>registrations in menu order"]
    Apps --> Demo["demo::create_session"]
    Apps --> Dotio["dotio::create_session<br/>difficulty index"]
    Apps --> I4sim["i4sim::create_session"]
    Apps --> Evo["evo::create_session<br/>habitat, school"]
    Main --> Run["kinetra::run_launcher<br/>launcher::bindings"]
    Run --> Apps
```

*Takeaway:* the launcher only decides which applications exist, in which order and with which camera; each application owns its session.

- [applications.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/src/applications.cpp) registers Demo, Dotio, i4sim and Evo in `launcher::Variant` order. Each factory resets the camera to the origin at the application's initial zoom (`demo::initial_zoom`, `dotio::initial_zoom`, `i4sim::initial_zoom`) and creates a fresh session; Evo's resets the position only, because its session fits the camera to the habitat on its first frame.
- Demo and Dotio supply their configuration names through `demo::scenario_labels()` and `dotio::difficulty_names()`. The launcher passes the selected index to the application's factory. The launcher defines Evo's ten worlds in `launcher::EvoHabitat`; its worlds' cards are described in [Evo's run it](Evo#run-it). Its factory sends the founders to school at the first start and keeps them ([launcher](Launcher#how-it-works)).
- `--variant` starts an application directly through `launcher::selection()`. `--scenario` selects a Demo layout, `--difficulty` a Dotio difficulty and `--habitat` one of Evo's worlds.
- The application list is a shelf of four cards, each with its lab's still and a two-line description; the highlighted card grows an overlay with its text over the card. The pointer and arrow keys use the same selection.
- Dotio's world is a singleton. `SessionHost` destroys the old session before the factory creates the next one, so two Dotio worlds never coexist.
- **Previews.** A highlighted card's overlay plays its configuration on a memory that writes nothing; which configurations play and which keep the card's still is on [the launcher's page](Launcher#how-it-works).

## Navigation

Lab runs `kinetra::run_launcher` with `launcher::launcher_bindings(options)`: `launcher::bindings` = `{.menu_action = false, .escape_closes_menu = false}` with the run's `kinetra::Accessibility` (the guide memory's, else the settings'). `UiAction::menu` does not return to the menu, and Escape never closes the window. Because the bindings point at the run's one CALM MODE, the menu, the card overlay and the fade between screens follow it; a switch made inside a lab reaches the menu on its next frame ([#1163](https://github.com/SMB-M87/Kinetra-Lab/pull/1163)). Every Lab session derives from `kinetra_lab::Session`, whose `close_on_escape()` is false, because Escape belongs to the applications (i4sim's blueprint screen uses it).

The window title is "Launcher" in the menu and the application's name in a session: "Demo", "Dotio", "i4sim" or "Evo". State such as pause, counters or the loaded blueprint is drawn in the window, not put in the title. `kinetra_lab::Session::status()` returns that state as one line for tests and diagnostics; the graphics tests read pause state and screen changes from it. `kinetra_lab::Session::debug_rows()` returns the labels and depths of the session's debug-menu rows as they stand, so a tool or a test clicks a row by its label instead of by a number kept up to date by hand: `kinetra_lab::debug_row` finds the row, and `kinetra_lab::debug_row_point` gives the point where a click acts on it, or reports that it lies below the window. The capture tool and the graphics suites click this way, and settings rows by their label in `kinetra_lab::settings_rows` (`kinetra_lab::settings_row`).

A direct executable (`kinetra_demo`, `kinetra_dotio`, `kinetra_i4sim`, `kinetra_evo`) runs the same loop with its own lab as the only application (`launcher::run_alone`, [launcher](Launcher#how-it-works)), so its buttons lead where the launcher's do.

| Action | In the launcher | In a direct executable |
| --- | --- | --- |
| Settings SCENARIOS (Demo) or DIFFICULTY (Dotio) (`SessionRequest::configurations`), in place of Kinetra's default LAUNCHER | Back to the page that lists the running configuration, with it selected: Dotio's or Demo's configuration page, a page of cards. On a configuration page LAUNCHER or M returns to the application list | The same; LAUNCHER leads to an application list with the lab as its only entry |
| Settings BLUEPRINTS (i4sim, `SessionRequest::configurations` that the session serves itself) | Back to i4sim's blueprint screen | The same |
| Settings HABITATS (Evo, `SessionRequest::configurations`) | Back to Evo's page of worlds, with the running world selected | Evo's own page |
| Settings EXIT (`SessionRequest::exit`), i4sim's screen EXIT, Evo's Escape | Ends the program; on the web, back to the menu (SMB-M87/Kinetra#607, #1158) | The same |
| i4sim blueprint screen: LAUNCHER on either page, or Escape or M (`menu`) | Back to the menu | An application list with I4SIM as its only entry |
| Dotio's end screen: its LAUNCHER, or Escape while the card shows (`menu`, #1056) | Back to the menu | An application list with DOTIO as its only entry |
| Window close button | Ends the program | Ends the program |

## Settings policy

Each session owns a `kinetra::SettingsOverlay` built by `kinetra_lab::settings_rows()` ([labs/shared](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/settings.h)), so every Lab panel has the same rows in the same order: STATISTICS, DEBUG MODE, FRAME TIMES, CALM MODE, SOUND, VOLUME, SIM CONTROLS and DEBUG CONTROLS. Applications supply only their help lines; DEBUG CONTROLS always starts with `SHIFT + CTRL  DEBUG MENU` and `WHEEL  ZOOM`.

| Row | Effect |
| --- | --- |
| STATISTICS | The application's statistics lines, in the yellow of Kinetra's [HUD style](https://github.com/SMB-M87/Kinetra/wiki/Engine-launcher-overlays#hud-text-and-errors); Demo also uses its scale and lines, while Dotio keeps its own window-fitted scale and right alignment; i4sim shows them on Kinetra's [status strip](https://github.com/SMB-M87/Kinetra/wiki/Engine-ui#status-strip-and-message-card) instead ([i4sim on screen](I4sim#on-screen)). In Evo it opens and closes the statistics sheet that STATS opens ([Evo's panels](Evo-reference#panels)). i4sim, the only application with messages so far, shows them on a card at the top that fades, no longer in red above the lines |
| DEBUG MODE | The debug layers, the DEBUG toolbar button and the debug zoom range. Shift+Ctrl switches it on as well |
| FRAME TIMES | Off by default. Draws Kinetra's frame-time graph in the top-right corner: the time between the last 240 presented frames and what paces them, to tell a stalled frame from uneven presentation by the compositor ([runtime guide](https://github.com/SMB-M87/Kinetra/wiki/Engine-runtime#sessions-and-timing)) |
| CALM MODE | Off by default. Kinetra's row (`kinetra::calm_mode_row`) over the run's `kinetra::Accessibility`: no flashes, no screen shake and no fast transitions (SMB-M87/Kinetra-Lab#501). The launcher keeps one value for the run in every lab's `kinetra_lab::GuideMemory`, so the setting holds in every lab it starts; the session applies it with the lab's theme ([its look is its theme](Labs#its-look-is-its-theme)), and drawings read `Runtime::theme().motion`, as the launcher's menu, its card overlay and its screen fade do ([navigation](#navigation)). With it on, Dotio's end card and i4sim's run report show at once instead of fading in, Evo's census bars jump to their values, and Demo's sparks and shake stay off ([#1163](https://github.com/SMB-M87/Kinetra-Lab/pull/1163)). In Evo the campfires burn steady and the brain panel's surprise frame holds its full color. The capture tool's flash check (`kinetra_capture_flash_tests`) draws every lab's first seconds with it on and fails on more than three flashes a second |
| SOUND | On by default, at volume 0.3: Kinetra's row (`kinetra::sound_row`) over the run's one `kinetra::SoundSettings`, shared like CALM MODE. What it switches, the UI sounds without a row, and when the labs play: [sound](Labs#sound) |
| VOLUME | Below SOUND: Kinetra's slider row (`kinetra::volume_row`) over the same settings' volume, 0 to 1 in steps of 0.05, applied at once ([sound](Labs#sound)) |

| Application | Zoom limits (pixels per unit) | Sim controls lines |
| --- | --- | --- |
| Demo | 17–100, 5–100 in Debug Mode | 5 |
| Dotio | 25–50, 2.5–50 in Debug Mode | 4 |
| i4sim | 0.005–10 (pixels per millimeter) | 5 |
| Evo | From half the zoom that fits the habitat to 120 | 5 |

While the panel is open:
- the application is paused by `kinetra::ModalPause`, which restores the earlier pause state on close (the application may have been paused before);
- every gameplay input is suppressed, including the click that closes the panel;
- the debug menu is hidden.

Ctrl opens and closes the panel when the key is released. Movement keys come from the Lab's shared actions, `kinetra_lab::actions()` and its `move`, read alone by `kinetra_lab::direction` (WASD or arrows).

### Tick and frame rates

Every application's debug menu has a UPS and an FPS row in its SIMULATION section, below SINGLE TICK; Evo's are at the top of its menu.

- **UPS** is the ticks per wall-clock second, 1 to 1,000,000 (`kinetra_lab::ups_entry`); a tick keeps its length in simulated time (Demo 1/120 s, Dotio and Evo 1/60 s, i4sim one tick of its millimeter-per-tick motion), so the rate changes how fast the simulation runs, never what it computes, and Demo's 120 and the 60 of Dotio and Evo are real time.
- **FPS** is VSYNC, a limit of 1 to 1000 frames per second, or UNCAPPED (Kinetra's `FrameRateSetting`; a click on the label moves to the next). The FPS choice belongs to the window: the first frame of a session adopts what the runtime's pacer does, so it carries over to the next application started from the launcher, and the capture tool's uncapped frames stay uncapped.
- **Typing a value.** On both rows `[-]` and `[+]` halve and double the value, and a number typed with the pointer on the row replaces it on Enter; Escape or moving the pointer off the row discards it, and while it is typed the application gets no keys (`kinetra::without_keys`).
- **The tick budget.** Each frame runs at most the ticks that fit in `kinetra_lab::tick_share` (three quarters) of the frame's interval, by a `kinetra::TickBudget` that the session feeds with the measured time of its ticks; a backlog beyond that is dropped, so a UPS the processor cannot reach slows the simulation down while the window stays responsive. The session takes that limit from `kinetra_lab::Session::frame_tick_limit`; after `run_every_due_tick()` it lifts it, and every tick that falls due runs, so the ticks of a frame no longer depend on how busy the machine is: the capture tool does this for every session it starts ([capture tool](Tools-capture#how-it-works)).

## Time controls

A lab's simulation time is paused, stepped and slowed by one headless state, Kinetra's `kinetra::TimeControl` ([its guide](https://github.com/SMB-M87/Kinetra/wiki/Engine-runtime#sessions-and-timing)), which the lab owns next to its `RunClock`. Each frame passes `time.mode()` and `time.rate(base)` to the clock, where `base` is the lab's UPS: the speed is a factor on that rate, so a tick keeps its length and a run at ¼ shows in four times the frames exactly the ticks of a run at 1. A rule given in seconds keeps `ticks_in(seconds, base)` on the base rate, never on `time.rate(base)`. A pause stops the ticks, not the drawing: the camera, pan, zoom, hints and the inspector keep working.

Three writers share that one state, so they never disagree:

| Writer | What it does |
| --- | --- |
| Keys | **Space** pauses and plays, **T** runs one tick and leaves the run paused, **V** cycles the speed 1 → ½ → ¼ → ⅛ → 1, which a slowed run's statistics line shows as `1/4x`. They are `kinetra_lab::LabAction`s (`pause`, `step`, `slow_motion`) in `kinetra_lab::bindings()` ([input.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/input.h)), the same in every lab and in the web build, where no key the browser keeps (Escape, Tab, the F-keys) is used and the page cannot scroll. They are debug controls: `kinetra_lab::read_time_keys()` applies them only while Debug Mode, its `debug` argument, is on, and with it off they change nothing (#939). A session reads them from the input its own keys see: none behind the open settings panel or while the debug menu takes typed keys. `kinetra_lab::settings_rows()` lists their help lines (`kinetra_lab::time_controls_help`) under DEBUG CONTROLS |
| RUNNING and SINGLE TICK | The debug menu's rows over the `TimeControl` (`kinetra_lab::add_run_rows(entries, time)`), acting at once; UPS stays the base rate |
| The settings panel | `kinetra::ModalPause` pauses while the panel is open and restores the state from before, through `TimeControl::set_paused()` |

Demo holds its time this way (`demo::Application::time()`); its statistics line shows PAUSED and a slowed speed, as `SLOW 1/4x`. Dotio does too (`dotio::Application::time()`), with `SLOW 1/4x` after its rates; everything slows there, the player too, because a frame's commands apply to each tick it runs, a stepped one included. i4sim holds it in `FactoryController::time()`, kept in its `BlueprintSession` because the simulation is rebuilt on every load, restart and replay; the simulation's `RunState` follows it each frame. Evo holds it in `evo::Application::time()`; its statistics line shows PAUSED, and the hand still works while paused. Every lab now holds its time in a `TimeControl`, so `add_run_rows()` takes only that.

## Debug menu

Shift+Ctrl opens and closes the application's `kinetra::DebugMenu` at screen pixels (8, 32), and switches Debug Mode on when it was off. The toolbar holds SETTINGS and the guide's `?` button beside it, always; with Debug Mode on it also shows a DEBUG button beside `?` (`kinetra::SettingsOverlay::help_button_right` to `debug_button_right`). It has no time buttons (#939): the row ends at `debug_button_right`, where Evo's hand row starts. The menu captures pointer input inside its panel, including held shooting and the wheel; the session drops captured pointer commands before they reach the application. Demo and i4sim start with Debug Mode and their default layers on (VELOCITY and PATHS in Demo, every layer but HEATMAP and CONTACT SHAPES in i4sim); Dotio starts with them off.

The agent inspector uses the application's current selection and opens at the top right while the debug menu stays usable on the left. Wheel input over the inspector scrolls its rows. Its X clears the selection, and its check LOCKED keeps the camera on the selected body for the session ([motion aids](Shared-architecture#motion-aids)). The optional frame-time graph moves below the inspector. An open settings panel takes input priority.

Every application builds its rows in its logic layer, as `kinetra::DebugEntry` values, so the menu is tested without a window. The menus of Demo, Dotio and i4sim have the same shape; Evo's has RUNNING, SINGLE TICK, UPS, FPS, RESTART and ZOOM at the top, then LAYERS and OVERLAYS, and no tuning sections or SYSTEMS ([Evo's debug menu](Evo-docs-cards#the-debug-menu)):

| Part | Content |
| --- | --- |
| SIMULATION | RUNNING, SINGLE TICK, in i4sim RESTART FLOOR, then UPS and FPS ([tick and frame rates](#tick-and-frame-rates) above), the application's own switches, then ZOOM and the view commands: GHOST CAMERA in Demo and Dotio, FRAME SCENE in i4sim |
| LAYERS | What Debug Mode draws, each row with the color it is drawn in |
| Tuning sections | Values the simulation reads while it runs: MOTION and AGENTS in Demo, ENEMIES and SPAWNING in Dotio, MOTION and TRAFFIC in i4sim |
| SYSTEMS | The last section, in Demo, Dotio and i4sim: a check per system of the application's tick pipeline (`kinetra::Pipeline`) that may be switched off, in tick order, all on at the start. A system whose behavior a setting already switches has no row: the setting is its switch. See [switching systems off](#switching-systems-off) |
| Below the rule | RESET PARAMETERS, in Demo and Dotio (i4sim's is a row of MOTION). The way back to the application's own choice of variant is the settings panel's first button, not a row |

One section is open at a time (`kinetra::DebugFolds`). The rows of each application are listed with its cards or in its README: [Demo](Demo-docs-cards#the-debug-menu), [Dotio](Dotio-docs-cards#the-debug-menu), [i4sim](I4sim-docs-cards#the-debug-menu), [Evo](Evo-docs-cards#the-debug-menu).

### Switching systems off

Switching a system of a tick off is a debug function, never a setting: only the SYSTEMS rows do it, not a blueprint, a sweep or the command line ([refactor program](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-refactor-program#the-pipeline)). An application lists its systems once as `kinetra::SystemSwitch` values (label, index in the pipeline, whether it has a row) and builds the section with `kinetra::add_system_rows` ([debug_steer.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/view/debug_steer.h)), whose rows have the ids `<lab>.systems.<name>`, by which a program also switches a system (`kinetra::switch_system`). A system gets a row when the systems after it read nothing of its output without a guard; the application's README says why each may be off. While at least one is off, the run says so, and only then, so ordinary runs and their recordings stay as they were:

- its summary, `Session::status()`, ends in ` | systems off: ` and the labels in tick order (`kinetra::systems_off_line`);
- each record of its `--inspect` trace holds `"systems off"`, the same labels as a JSON array (`kinetra_lab::write_inspector_tick`).

RESET PARAMETERS switches every system of the list on again (`kinetra::enable_systems`), those without a row included, so after a reset the run names no system off.

**Zoom** is a debug tool. The ZOOM row (`kinetra::ZoomControl` in [zoom_control.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/view/zoom_control.h), with Lab's label and depth from `kinetra_lab::zoom_entry` in [kinetra_lab/debug.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/debug.h)) and the wheel both zoom through `kinetra::zoom` with the application's limits; the wheel only in Debug Mode and not over a panel. Leaving Debug Mode clamps the zoom to the normal range.

## Tests

| Behavior | Test |
| --- | --- |
| Overlay layout, rows, capture and actions, Ctrl and Shift+Ctrl | Kinetra `kinetra_settings_view` |
| Debug-menu clicks and buttons | Kinetra `kinetra_launcher` |
| `run_launcher` requests, the configuration page, menu action and Escape policy | Kinetra `kinetra_engine_graphics` |
| The settings panel's SCENARIOS and DIFFICULTY ask for the configuration page, with Debug Mode off | `kinetra_graphics` |
| The settings panel's BLUEPRINTS returns to the blueprint screen; LAUNCHER on its two pages leaves | `kinetra_i4sim_graphics` |
| Movement mapping, the time keys, the settings rows, Lab's ZOOM and UPS rows and run rows, numbers from the command line | `kinetra_lab` |
| Demo's time keys in debug mode only, and no time buttons on the toolbar; slow motion reaching the states of full speed | `kinetra_demo_explain`, `kinetra_demo` |
| Input without keys, modal pause, the zoom control, a menu's sections and layer rows, a frame's entries and timed ticks, the inspector's area | Kinetra's `kinetra_presentation` |
| Each application's menu rows and what they change | `kinetra_demo_logic`, `kinetra_dotio`, `kinetra_i4sim_controller` |
| The registrations: names, order, Dotio difficulties and default | `kinetra_menu` |
| Real sessions: settings, zoom, debug gating and navigation with an OpenGL context | `kinetra_graphics` and the application `*_graphics` suites |
