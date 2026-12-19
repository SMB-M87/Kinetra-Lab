# System architecture

Kinetra-Lab owns runnable applications and their composition. The Kinetra source dependency supplies reusable mechanisms through public CMake targets and headers.

## Table of contents

- [Build boundaries](#build-boundaries)
- [Session ownership and frame flow](#session-ownership-and-frame-flow)
- [Drawing and debug layers](#drawing-and-debug-layers)
- [Verification boundaries](#verification-boundaries)

[Directory guide](Home) · [Project overview](Project-overview) · [Documentation index](Home)

## Build boundaries

```mermaid
flowchart TD
    Bundled[kinetra] --> Sessions[kinetra_sessions: registrations and camera setup]
    Capture[kinetra_capture: media tool] --> Sessions
    Bench[kinetra_bench: experiment harness] --> FactoryAdapter[kinetra_i4sim_bench_adapter: i4sim's test helpers]
    FactoryAdapter --> FactoryLogic
    Bench --> Experiment[Kinetra::Experiment: runner]
    FactoryAdapter --> Experiment
    Bench --> DotioAdapter[kinetra_dotio_bench_adapter: Dotio's test helpers]
    DotioAdapter --> Logic
    DotioAdapter --> Experiment
    Bench --> DemoAdapter[kinetra_demo_bench_adapter: Demo's test helpers]
    DemoAdapter --> Logic
    DemoAdapter --> Experiment
    Sessions --> Launcher[Kinetra::Launcher: run_launcher, SessionHost, LaunchMenu]
    Sessions --> Demo[kinetra_demo_presentation]
    Sessions --> Dotio[kinetra_dotio_presentation]
    Sessions --> Factory[kinetra_i4sim_presentation]
    Sessions --> Evo
    Sessions -->|founders of Evo's row| EvoSchool
    FactoryExe[kinetra_i4sim] --> Factory
    Factory --> FactoryLogic[kinetra_i4sim_logic]
    Factory -->|blueprint screen| Launcher
    FactoryLogic --> Sim
    Factory --> Runtime
    DemoExe[kinetra_demo] --> Demo
    DotioExe[kinetra_dotio] --> Dotio
    Demo --> DemoLogic[kinetra_demo_logic]
    Dotio --> Logic[kinetra_dotio_logic]
    DemoLogic --> Sim[Kinetra::Simulation]
    EvoExe[kinetra_evo] --> EvoSchool[kinetra_evo_school: watches other labs]
    EvoExe --> Evo[kinetra_evo_presentation]
    Evo --> EvoLogic
    Evo --> Runtime
    Evo --> Common
    Evo --> EvoFilm[kinetra_evo_film: GIF writer]
    EvoSchool --> EvoLogic[kinetra_evo_logic]
    EvoSchool -->|reads| DemoLogic
    EvoSchool -->|reads| Logic
    EvoSchool -->|reads| FactoryLogic
    EvoLogic --> Sim
    Logic --> Sim
    Launcher --> Runtime[Kinetra::Runtime]
    Demo --> Runtime
    Dotio --> Runtime
    Demo --> Common[kinetra_lab: input, pause, settings and debug rows, session base]
    Dotio --> Common
    Factory --> Common
    FactoryLogic -->|kinetra_lab/input.h| Common
    Common --> Sim
    Dotio -->|record file, run's store| Storage[kinetra_lab_storage: stores, versioned documents and scene files]
    Demo -->|run's store| Storage
    Factory -->|run's store| Storage
    Evo -->|run's store| Storage
    Storage --> Common
```

Arrows show target consumption; transitive dependencies are omitted. [Root CMake](https://github.com/SMB-M87/Kinetra-Lab/blob/main/CMakeLists.txt), [labs](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/CMakeLists.txt) and [launcher CMake](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/CMakeLists.txt) define application targets; [tools/capture](Tools-capture) defines the media tool, which starts sessions through the launcher's registrations and is built only where zlib is found; [tools/bench](Tools-bench) defines the experiment harness, built with the tests, which runs i4sim, Dotio and Demo through the adapters in their test helpers on Kinetra's runner. Kinetra defines `Kinetra::Launcher` and `Kinetra::Runtime`. `kinetra_lab` ([labs/shared](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/shared/include/kinetra_lab)) is header-only Lab policy shared by the four presentations. Its `kinetra_lab/input.h` is headless, and i4sim's logic library uses it for the session's controller, which is tested without a window. Presentation libraries do not depend on the bundled launcher, so direct executables reuse the same sessions without menu infrastructure. Evo ([labs/evo](Evo)) runs from its own executable and from the bundled launcher, whose registrations also send its founders to school; its school, `kinetra_evo_school`, is the one target that links another application's logic, to watch its agents without changing them. The i4sim presentation does link `Kinetra::Launcher` itself, for the `LaunchMenu` of its blueprint screen, which the [layer rule](Work-agent-guide#lab-boundaries) allows.

`kinetra_lab_storage` ([storage.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/storage.h)) is what a program keeps between runs: a `Store` of named text entries (`MemoryStore`; `FolderStore`, which writes a file atomically and refuses names outside its folder; `WebStore`, in the browser's `localStorage` under keys starting `kinetra-lab/`, whose write to a full storage returns false) and, on top, a `Document`, a versioned JSON format with its migrations, which leaves a newer build's entry untouched and sets an unreadable one aside as `<name>.unreadable`. It is a library of its own, beside the header-only `kinetra_lab`, so file I/O and JSON stay out of what logic links: only presentation targets and composition roots link it, never a logic target. Dotio's presentation keeps the record there ([Dotio](Dotio)). Large entries (replays, saved worlds, recordings) are bytes in families under a prefix, each kept within a `Budget` that removes the oldest first; `kinetra_evo_saves` ([saves.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/saves.h)) writes Evo's saved generations and worlds that way, beside the logic, which stays without storage ([saved data](Labs#saved-data)). Its [scene_file.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/scene_file.h) reads the scene files a person edits: one envelope for every lab (`format`, `version`, `name`, `summary`, `data`), decoded purely so a broken or newer file stays where the person keeps it, and strict field readers that list every problem with its JSON pointer ([scene files](Labs#scene-files)).

**The run's store.** Each run has one `Store`, which the guide's memory of every lab holds (`GuideMemory::store`, read with `kinetra_lab::store_of()`), so `kinetra_lab/guide.h` and the four presentations link `kinetra_lab_storage`. Only the composition roots a person starts make the store of the data folder, with `kinetra_lab::run_store()` and the `--data DIR|memory` option every Lab executable takes: `kinetra` puts it in `launcher::Options::store`, which the launcher puts into each lab's fresh memory; `kinetra_demo`, `kinetra_dotio`, `kinetra_i4sim` and `kinetra_evo` put it into the one memory they share across their starts (`kinetra_lab::guide_memory()`); `kinetra_evo --record` keeps no memory, so a recording never depends on a person's data. The data folder is `%APPDATA%\Kinetra-Lab` on Windows and `$XDG_DATA_HOME/kinetra-lab` or `~/.local/share/kinetra-lab` elsewhere (`kinetra_lab::data_folder()`); in the web build it is a `WebStore` in the page's `localStorage`. Without a data folder, or when the browser refuses its storage, the run keeps a `MemoryStore`. Everything else keeps a `MemoryStore`, the default of `GuideMemory` and `Options`: the capture tool and its tour (`capture::capture_options()`), `kinetra_bench`, the smoke runs (`--data memory`) and every test, so a person's saved data never changes a capture, a fingerprint or a test.

**The run's saved settings.** CALM MODE and SOUND are kept in the run's store as `settings.json` (`kinetra_lab::RunSettings` in [guide.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/guide.h), its file in [saved_settings.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/saved_settings.h)), Dotio's last difficulty in `dotio/settings.json` and its HUD places in `dotio/hud.json`; one list, `kinetra_lab::saved_settings`, names what is saved ([saved settings](Labs#saved-settings)). The composition roots read them once at the start (`kinetra` into `launcher::Options::settings`, a lab started alone through `kinetra_lab::guide_memory(store, lab)`), every lab's memory shares them, and the guide writes `settings.json` after a frame in which one of them changed; Dotio's session writes `dotio/hud.json` itself, when a grip, a button or RESET HUD changes a place.

With `KINETRA_LAB_BUILD_RUNTIME=OFF`, application logic, its headless tests and the i4sim batch executable are built. Core tests are disabled in the embedded engine build and run independently in Kinetra. `KINETRA_SOURCE_DIR` selects the recorded `external/Kinetra` submodule by default or an explicit development checkout; no installed package is required. [External dependencies](Shared-external) explains the submodule and how its pointer moves.

## Session ownership and frame flow

```mermaid
sequenceDiagram
    participant Main as kinetra main.cpp
    participant Host as kinetra::run_launcher
    participant Session as Application session (kinetra_lab::Session)
    participant App as Application state
    participant Runtime as Kinetra Runtime
    Main->>Host: run_launcher(runtime, launcher::applications(options), initial, frames, launcher::bindings)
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

The bundled launcher calls `kinetra::run_launcher` with Lab's registrations and bindings ([launcher](Launcher)). `SessionHost` owns at most one session. Each session returns its `kinetra::SettingsOverlay`'s request: the panel's first button is the application's own choice of variant, Demo's SCENARIOS or Dotio's DIFFICULTY, which gives `configurations` and returns to the page of the launcher menu that lists the running choice, with it selected; EXIT gives `exit`. On an application's configuration page, a page of cards, LAUNCHER returns to the application list. i4sim's first button, BLUEPRINTS, also asks for `configurations`, which the session serves itself by returning to its blueprint screen; that screen gives its own `menu` request on LAUNCHER, Escape or M.

Runtime outlives every session; sessions own application state. Applications choose timing, bindings, pause behavior and world residency. Debug overlay pointers and callbacks borrow application state and must remain valid during update and draw. The direct executables (`kinetra_demo`, `kinetra_dotio`, `kinetra_i4sim`, `kinetra_evo`) run the core `run_launcher` loop with their own lab as the only application (`launcher::run_alone`), so a session's request for its menu shows that lab's pages instead of ending the program.

[Launcher and overlays](Launcher-overlays) details factory failure and transition isolation. The [Demo README](Demo#how-it-works) and the [Dotio guide](Dotio#structure) describe their different simulation ownership and coordinate policies.

## Drawing and debug layers

How the labs draw their moving bodies between ticks, what the debug layers mean in each, and where a lab's look comes from.

### Drawing between ticks

Each application keeps the state of its moving objects before and after the last fixed tick and draws them at the fraction of the next tick already accumulated (`kinetra::RunClock::interpolation()`), so motion stays even when one frame runs more ticks than the next. The same `RunClock` gives each frame its ticks from the application's pause state: none while paused, when no time passes either, and exactly one for a single tick. A paused scene, and any object that changed outside the last tick (a teleport, a Demo body that streaming's swap-remove moved to another index, a Dotio slot reused by a new enemy), is drawn at its exact state, and so is Dotio's player in a tick that respawned it. The first running frame after a pause (`RunClock::resumed()`) and the first frame after a change of UPS, which starts the blend from the last tick, start from the current state, so drawing never steps back behind what the frame before showed. Demo and Dotio move the camera with the drawn player for the frame through `kinetra::ScopedCameraShift` ([camera.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/view/camera.h)), which restores it afterwards. The snapshots are presentation state: no simulation decision reads them, so seeded runs and characterization fingerprints are unchanged.

| Application | Snapshot | How drawing uses it |
| --- | --- | --- |
| i4sim | `Mover::previous_position`, set at the start of every tick | `Simulation::interpolation()`; the world view draws movers, their labels and debug arrows at the blended position |
| Demo | Every world body's position and angle before and after the last tick, in `TickSnapshots` (`frame/snapshots.h`), which `Application` holds | `presented_pose(id)` positions bodies, routes and markers. In Terrain the camera also follows the drawn player for that frame |
| Dotio | Positions of the player and every enemy, arrow and bolt slot, with the world offset added so a streaming shift cancels out | The ported logic draws itself from `Position`, so the presentation swaps the blended positions in for one frame and restores them afterwards |

### Routes under bodies, arrows over them

The routes and detection ranges of the debug layers never hide a player, an agent, an enemy, a mover or a prop. Each application draws every route before its moving bodies, and right after each body the start of that body's own route, up to where it leaves the body (`kinetra::polyline_within` in [math.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/simulation/math.h); the line's width is Lab's, `kinetra_lab::route_line_pixels` in [labs/shared](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/route.h)). The start shows whose route it is; a body drawn later covers it again where the two overlap. Every route line is `kinetra_lab::route_line_pixels` (2.5) screen pixels wide, in every application and at every zoom. i4sim's target arrows, which end at a place as a route does, go under the moving bodies too, and right after each body the part of its own arrow within the body is drawn again (`kinetra::draw_debug_arrow_within` in [debug_shapes.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/runtime/debug_shapes.h)). The arrows of the motion, VELOCITY, the parts of FORCES and AIDS' WANTED, go over every body, after the bodies, by the user's choice of 2026-11-30: they are short, and one that ends under a neighbor would not say how it ends, while a route is long and loses little under a body ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-debug-arrows-and-motion-aids#decisions)). i4sim's detection ranges go under the moving bodies without such a start: they reach past their body anyway. Demo draws its fixed terrain before all of them, Dotio its walls, i4sim its floor and producers, so they still show across the terrain. Collision and contact outlines, selection markers and labels stay over the bodies ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-27-paths-under-bodies)).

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

### A lab's look

Each lab has one theme, `<lab>::theme()` in its `presentation/theme.h`: Kinetra's Calm with the lab's accent, and for Dotio the pixel font and for i4sim tight metrics (the user's picks, [#482](https://github.com/SMB-M87/Kinetra-Lab/issues/482)). The session sets it on the Runtime at the start of every render with `kinetra_lab::apply_accessibility(runtime, settings, <lab>::theme())`, which also applies calm mode, so every place that starts a lab (the launcher, a lab alone, a capture, the tour) shows it without a list of places to keep in step. Kinetra's overlays draw in `ui::overlay_theme()`, the Runtime's theme, so they follow. A lab's chrome (panels, bars, buttons, their text) reads `Runtime::theme()`, never a literal or `overlay_style.h`'s copies of Calm; the world's art and the debug layers' colors stay the lab's own constants, and legends use the theme's `categories`. The launcher's registrations pass the theme too, and Kinetra's launcher draws each lab's row in its accent.

## Verification boundaries

Headless tests exercise terrain, application command ordering and ported game logic. The shared input policy tests (`kinetra_lab`) link only `Kinetra::Simulation`, so they build and run without the runtime too. The settings overlay and the generic launcher are tested in Kinetra; Lab's registration tests (`kinetra_menu`) run in runtime-enabled builds without opening a window. With `KINETRA_TEST_GRAPHICS=ON`, presentation and launcher integration tests require an actual OpenGL context.

See [Labs verification](Labs#verification) and [graphics commands](Project-overview#tests-and-resources). Engine changes are tested independently; Lab tests validate application integration with the selected engine checkout.
