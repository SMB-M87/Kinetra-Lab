# System architecture

Kinetra-Lab owns runnable applications and their composition. The Kinetra source dependency supplies reusable mechanisms through public CMake targets and headers.

## Table of contents

- [Build boundaries](#build-boundaries)
- [Session ownership and frame flow](#session-ownership-and-frame-flow)
- [Drawing and debug layers](#drawing-and-debug-layers)
- [Verification boundaries](#verification-boundaries)

[Directory guide](Home) · [Project overview](Project-overview) · [Documentation index](Home)

## Build boundaries

Every lab is built in the same three layers, and three composition roots put the labs together. The pictures below show who links whom, read from each target's `target_link_libraries` in the [root CMake](https://github.com/SMB-M87/Kinetra-Lab/blob/main/CMakeLists.txt), [labs](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/CMakeLists.txt), each lab's `CMakeLists.txt`, the [launcher's](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/CMakeLists.txt) and the tools'. Arrows show target consumption; transitive dependencies are omitted.

### The layers of one lab

```mermaid
flowchart TD
    Exe["kinetra_*: the direct executable"] --> Sessions["kinetra_sessions"]
    Exe --> Presentation["kinetra_*_presentation"]
    Sessions --> Presentation
    Presentation --> Logic["kinetra_*_logic"]
    Presentation --> Storage["kinetra_lab_storage"]
    Presentation --> Runtime["Kinetra::Runtime"]
    Logic --> Common["kinetra_lab: header-only Lab policy"]
    Logic --> Sim["Kinetra::Simulation"]
    Storage --> Common
    Common --> Sim
```

*Takeaway:* logic sees only the simulation and Lab's header-only policy; drawing, files and the window come in one layer up, so every rule of a lab is tested without a window.

- **Logic** (`kinetra_<lab>_logic`) links `Kinetra::Simulation` and `kinetra_lab`, never `kinetra_lab_storage` or the runtime. `kinetra_lab` ([labs/shared](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/shared/include/kinetra_lab)) is header-only: logic includes only its headless headers (input, debug rows, arguments), while `guide.h`, `route.h` and `sound.h` need the runtime and only presentations include them. i4sim's logic uses `input.h` for the session's controller, which is tested without a window.
- **Presentation** (`kinetra_<lab>_presentation`, built only with the runtime) adds `Kinetra::Runtime` and `kinetra_lab_storage`, the library of files and JSON ([saved data](Shared-saved-data)), which only presentations and composition roots link.
- **The direct executable** (`kinetra_demo`, `kinetra_dotio`, `kinetra_i4sim`, `kinetra_evo`) links its logic, `kinetra_lab_storage` and `Kinetra::Control` (Evo's its school and saves, below, and no channel), and with the runtime its presentation and `kinetra_sessions`, so it runs its lab alone in the launcher's loop ([launcher](Launcher#how-it-works)). The launcher's CMake links `kinetra_sessions` into them, because `labs/` is added before `launcher/`.

Where a lab differs from the picture:

| Lab | Differs by |
| --- | --- |
| Demo | Nothing |
| Dotio | Two more libraries. `kinetra_dotio_replay`, the replay's recorder and player, links `kinetra_dotio_logic` and `Kinetra::Control` for Kinetra's run record and `RunReplayer`, beside the logic, which still links only `Kinetra::Simulation`; the presentation links it ([the replay](Dotio#the-replay), [#1126](https://github.com/SMB-M87/Kinetra-Lab/pull/1126)). `kinetra_dotio_agent_logic`, the agent player, links `kinetra_dotio_replay` and `Kinetra::Control`, and `Kinetra::Experiment` privately, and stays headless; its executable `kinetra_dotio_agent` adds `kinetra_lab_storage` ([the agent player](Dotio#the-agent-player), [#1209](https://github.com/SMB-M87/Kinetra-Lab/pull/1209)) |
| i4sim | The presentation links `Kinetra::Launcher` (which brings `Kinetra::Runtime`) for the `LaunchMenu` of its blueprint screen, which the [layer rule](Work-agent-guide#lab-boundaries) allows |
| Evo | Three more libraries. `kinetra_evo_school` links `kinetra_evo_logic` and, privately, the logic of Demo, Dotio and i4sim: the one target that links another application's logic, to watch its agents without changing them. `kinetra_evo_saves` writes saved generations and worlds over `kinetra_lab_storage`, beside the logic, which stays without storage. `kinetra_evo_film`, the GIF writer, is linked privately by the presentation. The executable links the school, the saves, `kinetra_lab` and `kinetra_lab_storage` |

### The composition roots

```mermaid
flowchart TD
    Kinetra["kinetra: the launcher"] --> Sessions["kinetra_sessions: registrations"]
    Capture["kinetra_capture"] --> CaptureCore["kinetra_capture_core"]
    CaptureCore --> Sessions
    CaptureCore --> School["kinetra_evo_school"]
    Sessions --> Presentations["the four presentations"]
    Sessions --> School
    Sessions --> Launcher["Kinetra::Launcher: run_launcher, SessionHost, LaunchMenu"]
```

*Takeaway:* the launcher and the capture tool start sessions through the same registrations, so a capture shows what the launcher starts.

`kinetra_sessions` ([launcher](Launcher#structure)) builds the registrations and links the four presentation libraries, Evo's school and `Kinetra::Launcher`. Presentation libraries never link the launcher's targets, so a direct executable reuses the same session without menu code of its own. [tools/capture](Tools-capture) is built only where zlib is found.

### The bench

```mermaid
flowchart LR
    Bench["kinetra_bench"] --> Core["kinetra_bench_core"]
    Bench --> Adapters["kinetra_*_bench_adapter: i4sim, Dotio, Demo"]
    Core --> Experiment["Kinetra::Experiment: runner"]
    Adapters --> Experiment
    Adapters --> Testing["kinetra_*_testing: logic and test helpers"]
```

*Takeaway:* the [bench](Tools-bench) runs a lab's logic headless on Kinetra's runner, through an adapter in the lab's test helpers; it is built with the tests and never sees a window.

### Built without the runtime

With `KINETRA_LAB_BUILD_RUNTIME=OFF`, application logic, its headless tests and the i4sim batch executable are built. Core tests are disabled in the embedded engine build and run independently in Kinetra. `KINETRA_SOURCE_DIR` selects the recorded `external/Kinetra` submodule by default or an explicit development checkout; no installed package is required. [External dependencies](Shared-external) explains the submodule and how its pointer moves.

## Session ownership and frame flow

```mermaid
sequenceDiagram
    participant Main as kinetra main.cpp
    participant Host as kinetra::run_launcher
    participant Session as Application session (kinetra_lab::Session)
    participant App as Application state
    participant Runtime as Kinetra Runtime
    Main->>Host: run_launcher(runtime, launcher::applications(options), initial, frames, launcher::launcher_bindings(options))
    loop every frame while runtime.poll(Escape policy)
        alt no session
            Host->>Host: LaunchMenu.update, then SessionHost.start runs the registered factory
        else session running
            Host->>Session: advance(elapsed, input, camera), zero time and empty input on the first update
            Session->>Session: settings and debug capture, modal pause, map commands
            Session->>App: commands and fixed ticks
            Host->>Session: request()
            alt none
                Host->>Session: render(runtime)
                Session->>Runtime: draw world and overlays through renderer()
            else menu or configurations
                Host->>Session: destroy, draw the menu (for configurations, the application's page)
            else exit
                Host->>Session: destroy, end the loop
            end
        end
    end
```

*Takeaway:* the launcher owns no loop of its own; a session leaves by returning a request from its settings overlay, or from a screen of its own such as i4sim's blueprint screen.

The bundled launcher calls `kinetra::run_launcher` with Lab's registrations and bindings ([launcher](Launcher)). `SessionHost` owns at most one session. Each session returns its `kinetra::SettingsOverlay`'s request, or one of a screen of its own; which button gives which request, and where it leads, is on [launcher and overlays](Launcher-overlays#navigation).

Runtime outlives every session; sessions own application state. Applications choose timing, bindings, pause behavior and world residency. Debug overlay pointers and callbacks borrow application state and must remain valid during update and draw. The direct executables run the same loop with their own lab as the only application (`launcher::run_alone`).

[Launcher and overlays](Launcher-overlays) details factory failure and transition isolation. The [Demo README](Demo#how-it-works) and the [Dotio guide](Dotio#structure) describe their different simulation ownership and coordinate policies.

## Drawing and debug layers

How the labs draw their moving bodies between ticks, and what the debug layers mean in each.

### Drawing between ticks

Each application keeps the state of its moving objects before and after the last fixed tick and draws them at the fraction of the next tick already accumulated (`kinetra::RunClock::interpolation()`), so motion stays even when one frame runs more ticks than the next. The same `RunClock` gives each frame its ticks from the application's pause state: none while paused, when no time passes either, and exactly one for a single tick. A paused scene, and any object that changed outside the last tick (a teleport, a Demo body that streaming's swap-remove moved to another index, a Dotio slot reused by a new enemy), is drawn at its exact state, and so is Dotio's player in a tick that respawned it. The first running frame after a pause (`RunClock::resumed()`) and the first frame after a change of UPS, which starts the blend from the last tick, start from the current state, so drawing never steps back behind what the frame before showed. Demo and Dotio move the camera with the drawn player for the frame through `kinetra::ScopedCameraShift` ([camera.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/view/camera.h)), which restores it afterwards. The snapshots are presentation state: no simulation decision reads them, so seeded runs and characterization fingerprints are unchanged.

| Application | Snapshot | How drawing uses it |
| --- | --- | --- |
| i4sim | `Mover::previous_position`, set at the start of every tick | `Simulation::interpolation()`; the world view draws movers, their labels and debug arrows at the blended position |
| Demo | Every world body's position and angle before and after the last tick, in `TickSnapshots` (`frame/snapshots.h`), which `Application` holds | `presented_pose(id)` positions bodies, routes and markers. In Terrain the camera also follows the drawn player for that frame |
| Dotio | Positions of the player and every enemy, arrow and bolt slot, with the world offset added so a streaming shift cancels out | The ported logic draws itself from `Position`, so the presentation swaps the blended positions in for one frame and restores them afterwards |

### Routes under bodies, arrows over them

The routes and detection ranges of the debug layers never hide a player, an agent, an enemy, a mover or a prop. Each application draws every route before its moving bodies, and right after each body the start of that body's own route, up to where it leaves the body (`kinetra::polyline_within` in [math.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/simulation/math.h); the line's width is Lab's, `kinetra_lab::route_line_pixels` in [labs/shared](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/route.h)). The start shows whose route it is; a body drawn later covers it again where the two overlap. `kinetra_lab::draw_route` takes a map from the lab's own space to the runtime's world, for Dotio's legacy pixels and i4sim's factory with y down. Every route line is `kinetra_lab::route_line_pixels` (2.5) screen pixels wide, in every application and at every zoom. i4sim's target arrows, which end at a place as a route does, go under the moving bodies too, and right after each body the part of its own arrow within the body is drawn again (`kinetra::draw_debug_arrow_within` in [debug_shapes.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/runtime/debug_shapes.h)). The arrows of the motion, VELOCITY, the parts of FORCES and AIDS' WANTED, go over every body, after the bodies, by the user's choice of 2026-11-30: they are short, and one that ends under a neighbor would not say how it ends, while a route is long and loses little under a body ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-debug-arrows-and-motion-aids#decisions)). i4sim's detection ranges go under the moving bodies without such a start: they reach past their body anyway. Demo draws its fixed terrain before all of them, Dotio its walls, i4sim its floor and producers, so they still show across the terrain. Collision and contact outlines, selection markers and labels stay over the bodies ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-27-paths-under-bodies)).

### Debug arrows

An arrow means the same in every application ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-debug-arrows-and-motion-aids)). VELOCITY is where a body moves now. The parts of FORCES are what changes that, one arrow each, and RESULT, the last part, is the change that is applied after all of them and the limit; it is white in every application and drawn first and widest, so a part that decides the result alone shows in its own color inside a white edge. An arrow's length is the value's share of the body's own limit (`kinetra::arrow_vector`): at the limit it is one reference length long, at half of it half as long, and no arrow is stretched to a shortest length or clipped at the limit, so a part that exceeds the limit before the cap shows by how much.

| Application | VELOCITY reads against | FORCES reads against | Parts of FORCES | Reference length |
| --- | --- | --- | --- | --- |
| Demo | MAX SPEED | ACCELERATION | SEEK, AVOIDANCE, SEPARATION (legacy steering), RESULT | 1.5 units (`demo::arrow_reference`) |
| Dotio | The speed the enemy's steering limit settles at under friction; the player's own; a crate, which has no limit, the player's | The enemy's steering limit: its state's force times the movement multiplier | STATE, PASSING, SEPARATION, RESULT | 2.4 units, three body radii (`dotio::arrow_reference`) |
| i4sim | SPEED | FORCE | SEEK, COLLISION, BORDER, PREDICTIVE, RESULT | The blueprint's largest mover extent (`i4sim::arrow_reference`) |

Arrows scale with the world: their length and their strokes are world lengths (Kinetra's [arrow styles](https://github.com/SMB-M87/Kinetra/wiki/Engine-launcher-overlays#presentation-helpers)), so the picture is the same at every zoom and far zoomed out an arrow is as small as its body; only a shaft thinner than one pixel is widened to one. While VELOCITY or FORCES is on, a ring of the reference length around the selected agent, enemy or mover shows where an arrow at its limit ends. i4sim's target arrows are not shares of a limit: they end at their target.

### Motion aids

AIDS explains why a body deviates, for the selected one or, with ALL BODIES, for every one, with the same parts in every application: ENCOUNTER, the neighbor its steering answers, both bodies where they are predicted to touch and the seconds until then; WANTED, the velocity its steering aims for without neighbors, against VELOCITY's limit and in its style; TRAIL, where it was drawn in the last three simulated seconds (`kinetra::Trail`); and SENSING, what its steering took into account. The logic records them only for the bodies a view draws them for, and recording changes no motion; the presentation keeps the trails, in coordinates that streaming does not move.

| Application | ENCOUNTER | SENSING | Recorded by |
| --- | --- | --- | --- |
| Demo | Legacy steering: `steer_forces`' nearest hit; reciprocal avoidance: `first_contact` | The squares of the neighbor and terrain queries, with a ring on each body taken | `SteeringRecord::aids()` (`Simulation::record()`), the trails in `AidTrails` (`debug/trails.h`), which `Application` holds |
| Dotio | The partner of a planned pass, without a time: Dotio predicts no contact | The neighbor cells of the push out of neighbors, with a ring on each enemy touched | `Enemy::aided` and its records, the trails in `Application` |
| i4sim | Per profile: priority steering's soonest overlap, `steer_forces`' nearest hit or `first_contact`; none under Experimental RVO | The square of the mover query and the circle of the border search, with every mover and border taken | `Simulation::motion().aids()`, the trails in `ViewControl` (`control/view_control.h`), which `FactoryController` holds |

### The inspector's lock

The check LOCKED in each application's inspector (`kinetra::InspectorSnapshot::lock`) keeps the camera centered on the selected body, for the session: the drawn position, after the application's own camera placement. Demo's and Dotio's ghost camera wins over it; i4sim's panning, F and FRAME SCENE clear it.

## Verification boundaries

Headless tests exercise terrain, application command ordering and ported game logic. The shared input policy tests (`kinetra_lab`) link only `Kinetra::Simulation`, so they build and run without the runtime too. The settings overlay and the generic launcher are tested in Kinetra; Lab's registration tests (`kinetra_menu`) run in runtime-enabled builds without opening a window. With `KINETRA_TEST_GRAPHICS=ON`, presentation and launcher integration tests require an actual OpenGL context.

See [Labs verification](Labs#verification) and [graphics commands](Project-overview#tests-and-resources). Engine changes are tested independently; Lab tests validate application integration with the selected engine checkout.
