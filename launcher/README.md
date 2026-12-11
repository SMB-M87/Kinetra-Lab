# Bundled launcher

The `kinetra` executable: one window with a menu from which Demo, Dotio, i4sim and Evo are started. It is a composition root. It decides which applications exist and how they start, and contains no menu, session or overlay mechanics of its own; those come from Kinetra.

## Table of contents

- [Purpose and scope](#purpose-and-scope)
- [Structure](#structure)
- [How it works](#how-it-works)
- [Arguments](#arguments)
- [Changing this module](#changing-this-module)
- [Tests](#tests)

[Parent guide](../README.md) · [Project overview](../README.md) · [Documentation index](../docs/README.md)

## Purpose and scope

The launcher lets a user try every Lab application without restarting, and gives the Lab one place that composes all four. Not here: application behavior (each application's session), the menu and the loop (`kinetra::LaunchMenu`, `kinetra::run_launcher`), and the shared Lab settings policy (`labs/shared`, described in [launcher and overlays](../docs/launcher-overlays.md)).

## Structure

| File | Responsibility |
| --- | --- |
| [include/launcher/applications.h](include/launcher/applications.h) | `Variant`, `EvoHabitat`, `EvoPage`, `evo_play_rows`, `Options`, Lab's `LauncherBindings`, and the `applications()` and `selection()` declarations |
| [src/applications.cpp](src/applications.cpp) | Registrations, Demo scenarios, Dotio difficulties, Evo's pages and the founders it keeps, camera resets and session factories |
| [previews](previews/) and [EmbedPreviews.cmake](EmbedPreviews.cmake) | Captured stills and their build-time embedding |
| [src/main.cpp](src/main.cpp) | Arguments, the world seed and the call to `kinetra::run_launcher` |
| [include/launcher/school_wait.h](include/launcher/school_wait.h), [src/school_wait.cpp](src/school_wait.cpp) | `SchoolWait`: the window while Evo's founders are at school on a thread (`evo::school::SchoolRun`), a bar per pupil and the seconds left at most, then the world they found; Escape goes back to the page. On the web, without a thread (`evo::school::Start::on_wait`), it draws PREPARING EVO for two frames and then holds the page while the schools run in its `advance()`. `schooled()` and `shown()` give a caller that films frames or casts to the lab's type (the capture tool, the tests) the world without drawing the wait |
| [include/launcher/alone.h](include/launcher/alone.h), [src/alone.cpp](src/alone.cpp) | `alone()` and `run_alone()`: one lab started by its direct executable, in the launcher's loop with only its own registration |

`kinetra_sessions` builds `applications.cpp`, `alone.cpp` and `school_wait.cpp` and links the four presentation libraries, Evo's school (`kinetra_evo_school`) and `Kinetra::Launcher`. The `kinetra` executable uses it, and so do the labs' direct executables (`kinetra_demo`, `kinetra_dotio`, `kinetra_i4sim`, `kinetra_evo`), linked to it in [CMakeLists.txt](CMakeLists.txt) because `labs/` is added before `launcher/`. The [capture tool](../tools/capture/README.md) starts its sessions through the same registrations, so its screenshots show what the launcher starts.

## How it works

```mermaid
stateDiagram-v2
    direction LR
    [*] --> Menu
    Menu --> Configuration: DEMO, DOTIO or EVO
    Configuration --> Menu: cancel
    Menu --> Running: I4SIM
    Configuration --> Running: confirm
    Running --> Menu: LAUNCHER, Escape or M on the i4sim blueprint screen
    Running --> Configuration: DIFFICULTY in Dotio's settings panel
    Configuration --> Page: Demo's or Evo's LEARN or PLAY
    Page --> Configuration: BACK or M
    Page --> Running: a scene or a habitat
    Running --> Page: SCENARIOS in Demo, HABITATS in a habitat's settings panel
    Configuration --> Menu: LAUNCHER or M
    Running --> [*]: Settings EXIT or window closed
    Menu --> [*]: EXIT or window closed
```

*Takeaway:* sessions leave through their own requests; the launcher binds no keys. Demo's and Evo's configuration pages have pages below them.

1. `main` reads the arguments and takes the world seed from `--seed`, or draws a random one, and prints it, so `--seed` can start the same world again.
2. `launcher::applications(options)` builds the registrations. Each factory resets the camera and creates a fresh session from the options.
3. `kinetra::run_launcher` shows the menu, or starts `--variant` directly, and hosts one session at a time with `launcher::bindings` (no menu action, no Escape shutdown).

Moving the pointer or using the arrow keys on the application list updates the preview with a capture and a short description of the highlighted lab ([screenshot](../docs/media/launcher.png)). Demo scenarios, Dotio difficulties and Evo habitats appear on their own pages after confirmation. Every row there, and each of Demo's sections LEARN and PLAY, says in a line on the preview card where it leads; Dotio's line per difficulty comes from `dotio::difficulty_summaries()`. The first button of Demo's, Dotio's and Evo's settings panel, SCENARIOS, DIFFICULTY or HABITATS in place of LAUNCHER, returns to the page that lists the running choice, with it selected (`kinetra::SessionRequest::configurations`). On a configuration page, LAUNCHER or M returns to the application list; on a page below one, such as Demo's LEARN, BACK or M returns to the configuration page first.

DEMO's configuration page is arranged in Kinetra's sections (`kinetra::LaunchChoice::sections`, `DemoPage`): LEARN lists the scenes from Gravity on, each built around one mechanism, and PLAY holds Terrain; `demo_scene_row()` says where a scene is listed. BUILD stays hidden until a lab has an editor.

EVO offers nine configurations (`EvoHabitat`), in Kinetra's sections (`kinetra::LaunchChoice::sections`), as Demo's: its configuration page has LEARN and PLAY (`EvoPage`, [page](../docs/media/launcher-evo.png)). LEARN opens a row per school with its report and starts nothing ([page](../docs/media/launcher-evo-learn.png), `evo::school_summaries()`): how the founders learned from Demo, Dotio and i4sim, or in a habitat of their own. PLAY opens the worlds in `evo_play_rows`' order ([page](../docs/media/launcher-evo-play.png)): OPEN WORLD, SETTLERS and MEADOW WITH CAMPS first, then the meadow, maze and rift. Each world's row shows its explain card on the preview card, what the world is, why, and what to try (`evo::configuration_explain_card()`), the same card the world shows in its panel, so the launcher and Evo say it from one source. Choose a meadow or maze with or without hunters, RIFT for the breakable gate, RIFT WITH TOOLS for crafting and learning from experience, MEADOW WITH CAMPS for a meadow with hunters where the grazers settle: they carry wood and stone to camps, find fire and then huts, fields and carts, and later kilns and engines (`kinetra_evo --hunters demo --settle`), SETTLERS for the same without hunters on seed 1 whatever the launcher's seed, the run of the release film (`kinetra_evo --seed 1 --settle`), or OPEN WORLD for the world of the release: terrain that expands as you move, with settling enabled, where a tribe per school that Evo held in its own habitats lives. It is one world, the same for everyone: the release stored it after its first ten simulated minutes, and OPEN WORLD goes on from there whatever the launcher's seed (`kinetra_evo --open-world`). The stored world is compiled in, so OPEN WORLD starts at once, and RESTART in its debug menu goes back to the world as it was stored. The creatures of the other rows are the ones of `kinetra_evo --school all`, and with hunters of `--hunters demo`: before the first habitat shows, a pupil goes to school with the AI of Demo, of Dotio and of i4sim, and for a habitat with hunters one more with Demo (`evo::school::grazer_founders`, `hunter_founder`). That takes about two seconds in a Release build and half a minute in a Debug build, in which the window stands still. The founders follow from the seed alone, so the registration keeps them per seed and a later start of Evo on that seed in the same run is immediate; SETTLERS, on seed 1, go to school once more unless the launcher's seed is 1. For a custom school, duel, tournament, imitation, saved population or recording, use the command line of [`kinetra_evo`](../labs/evo/README.md#run-it).

Selecting an application always creates a new session, so returning to the menu discards the old run. A factory that throws reports the error and ends the program.

**A lab started alone.** A lab's direct executable builds its first session from its own command line and hands it to `launcher::run_alone()`, which runs `kinetra::run_launcher` with only that lab's registration (`launcher::alone()`) and Lab's bindings, starting the session at once. The first button of the settings panel (SCENARIOS, DIFFICULTY, HABITATS) and i4sim's LAUNCHER therefore open the lab's own pages as in the launcher, and the application list has the lab as its only entry; a start from there creates a fresh session from the same seed, as the launcher's does. The executable puts one helper memory in `Options::guide` and builds its first session with it, so a skipped tour or a gone hint stays gone in every later start, as in the launcher. Evo's HABITATS selects the meadow whatever `--habitat` or a loaded world started, and a habitat started there takes `--seed`, not a loaded world's seed. Before SMB-M87/Kinetra-Lab#777 the executables ran `kinetra::run_session`, which has no menu: those buttons closed the window without a word, which looked like a crash.

## Arguments

| Argument | Accepted values |
| --- | --- |
| `--variant` | `demo`, `dotio`, `i4sim`, `evo` (the meadow without hunters); omit for the menu |
| `--difficulty` | `easy`, `medium`, `hard` for Dotio; default `medium` |
| `--scenario` | `terrain`, `gravity`, `maze`, `doorway`, `corridor`, `crossing`, `circle`, `bottleneck`, `chaos`, `fleet`, `swarm`, `rally`. Starts Demo directly. The default for `--variant demo` is `terrain` |
| `--agents` | 0–300 initial agents in Demo's Terrain scenario. Default 48 |
| `--seed` | 0–4294967295, the world seed of every session the run starts, as with `kinetra_dotio`, `kinetra_i4sim` and `kinetra_evo`; omit for a random seed. The seed fixes the world, not the input |
| `--frames` | 1–100000 rendered frames; omit for unlimited |

Controls are in the [Demo](../labs/demo/README.md), [Dotio](../labs/dotio/README.md), [i4sim](../labs/i4sim/README.md) and [Evo](../labs/evo/README.md) guides.

## Changing this module

- **Add an application:** add its value to `Variant` (menu order), a registration in `applications()`, and its presentation library to `kinetra_sessions` in [CMakeLists.txt](CMakeLists.txt). Its session derives from `kinetra_lab::Session`, returns its settings overlay's request (with configurations, it passes `kinetra::LeaveAction{label, SessionRequest::configurations}` to its `SettingsOverlay`, as Demo does with SCENARIOS, so the panel's first button asks for its page), titles the window with the application's name and reports its state through `status()`. Extend `kinetra_menu` with the new name, and add its scenes to the [capture tool](../tools/capture/README.md#changing-this-module).
- **Add an application option:** add it to `Options`, parse it in `main.cpp`, and capture it in the factory. Configurations shown in the menu come from the application (as Dotio's difficulties do), not from the launcher. Evo's rows are the exception: they combine two of its settings, the habitat and the hunters, and which combinations the menu offers is the launcher's choice.

To refresh a preview, pass the lab's preview scene (`demo-preview`, `dotio-preview`, `i4sim-preview` or `evo-preview`), `launcher` and `ui-launcher` to the [capture script](../tools/capture/README.md) in one command. It embeds the new still before capturing the launcher.

## Tests

| CTest | Covers | Needs |
| --- | --- | --- |
| `kinetra_menu` | Registration order and previews, Demo scenarios, Dotio difficulties, Evo's LEARN and PLAY pages and each world's card, defaults, and configuration picking at resized viewports | Runtime build, no window |
| `kinetra_graphics` | Every application through the real launcher sessions: settings toggles, pause and resume, debug gating, the Shift+Ctrl shortcut and debug-menu rows (RUNNING, layers, ZOOM, GHOST CAMERA), the FPS row, the settings panel's SCENARIOS, DIFFICULTY, HABITATS and EXIT requests; each lab started alone (`run_alone`), whose first button or i4sim's Escape opens its own menu without ending the run, and `alone()`'s single registration; Evo's nine configurations, including the Rift's gate, tools and experience settings, the world of the release with a tribe per habitat's school on the open world's seed, the settlers as `kinetra_evo --seed 1 --settle` whatever the launcher's seed, and repeat starts from cached founders | `KINETRA_TEST_GRAPHICS`, an OpenGL context |
| `kinetra_launcher:seed-*` | A negative, too large, textual or trailing-character `--seed`, or one with a plus sign, stops `kinetra` with `Invalid seed` before a window opens | Runtime build, no window |
| `kinetra_launcher:frames-text`, `kinetra_launcher:agents-too-many` | A `--frames` that is text and an `--agents` above 300 stop `kinetra` with `Argument outside supported range` before a window opens | Runtime build, no window |
| `kinetra_smoke:launcher*` | `kinetra` starts in the menu and with each `--variant` at seed 42, draws 120 frames and exits with 0; `launcher-seed` checks that `--seed 4294967295` is the printed world seed | `KINETRA_TEST_GRAPHICS`, an OpenGL context |

```sh
ctest --preset dev -R '^kinetra_(menu|launcher):'
cmake --workflow --preset graphics
```
