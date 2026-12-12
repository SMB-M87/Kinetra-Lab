# Bundled launcher

The `kinetra` executable: one window with a menu from which Demo, Dotio, i4sim and Evo are started. It is a composition root. It decides which applications exist and how they start, and contains no menu, session or overlay mechanics of its own; those come from Kinetra.

## Table of contents

- [Purpose and scope](#purpose-and-scope)
- [Structure](#structure)
- [How it works](#how-it-works)
- [Arguments](#arguments)
- [Changing this module](#changing-this-module)
- [Tests](#tests)

[Parent guide](../README.md) · [Documentation index](../docs/README.md)

## Purpose and scope

The launcher lets a user try every Lab application without restarting, and gives the Lab one place that composes all four. Not here: application behavior (each application's session), the menu and the loop (`kinetra::LaunchMenu`, `kinetra::run_launcher`), and the shared Lab settings policy (`labs/shared`, described in [launcher and overlays](../docs/launcher-overlays.md)).

## Structure

| File | Responsibility |
| --- | --- |
| [include/launcher/applications.h](include/launcher/applications.h) | `Variant`, `EvoHabitat`, `EvoPage`, `evo_play_rows`, `DemoPage`, `dotio_page_rows`, `Options`, Lab's `LauncherBindings`, and the `applications()`, `selection()`, `scene_selection()`, `free_scene_entry()` and `scene_place()` declarations |
| [src/applications.cpp](src/applications.cpp) | Registrations, Demo scenarios, Dotio difficulties, MY SCENES and SAVE AS FILE, Evo's pages and the founders it keeps, camera resets and session factories |
| [include/launcher/my_data.h](include/launcher/my_data.h), [src/my_data.cpp](src/my_data.cpp) | MY DATA, the row after the labs: DATA FOLDER on the desktop; EXPORT and IMPORT in the web build, with `ImportWait`, which waits for the browser's file picker |
| [include/launcher/notice.h](include/launcher/notice.h), [src/notice.cpp](src/notice.cpp) | `Notice`: a panel that says what a row did or why it could not start (where SAVE AS FILE wrote a scene, a scene file broken since the launcher started), until Enter, Space, Escape or a click goes back to the lab's page |
| [previews](previews/) and [EmbedPreviews.cmake](EmbedPreviews.cmake) | Captured stills and their build-time embedding |
| [src/main.cpp](src/main.cpp) | Arguments, the world seed and the call to `kinetra::run_launcher` |
| [include/launcher/school_wait.h](include/launcher/school_wait.h), [src/school_wait.cpp](src/school_wait.cpp) | `SchoolWait`: the window while Evo's founders are at school on a thread (`evo::school::SchoolRun`), a bar per pupil and the seconds left at most, then the world they found; Escape goes back to the page. On the web, without a thread (`evo::school::Start::on_wait`), it draws PREPARING EVO for two frames and then holds the page while the schools run in its `advance()`. `schooled()` and `shown()` give a caller that films frames or casts to the lab's type (the capture tool, the tests) the world without drawing the wait |
| [include/launcher/alone.h](include/launcher/alone.h), [src/alone.cpp](src/alone.cpp) | `alone()` and `run_alone()`: one lab started by its direct executable, in the launcher's loop with only its own registration |

`kinetra_sessions` builds `applications.cpp`, `alone.cpp`, `my_data.cpp`, `notice.cpp` and `school_wait.cpp` and links the four presentation libraries, Evo's school (`kinetra_evo_school`) and `Kinetra::Launcher`. The `kinetra` executable uses it, and so do the labs' direct executables (`kinetra_demo`, `kinetra_dotio`, `kinetra_i4sim`, `kinetra_evo`), linked to it in [CMakeLists.txt](CMakeLists.txt) because `labs/` is added before `launcher/`. The [capture tool](../tools/capture/README.md) starts its sessions through the same registrations, so its screenshots show what the launcher starts.

## How it works

```mermaid
stateDiagram-v2
    direction LR
    [*] --> Menu
    Menu --> Configuration: DEMO, DOTIO, EVO or MY DATA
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

DEMO's configuration page is arranged in Kinetra's sections (`kinetra::LaunchChoice::sections`, `DemoPage`): LEARN lists the scenes from Gravity on, each built around one mechanism, PLAY holds Terrain, and BUILD holds MY SCENES and SAVE AS FILE; `demo_scene_row()` says where a built-in scene is listed.

**A person's scenes** (#502). Demo's BUILD page and Dotio's page, after its difficulties, have two rows. MY SCENES opens the person's scene files of the run's store (`kinetra_lab::user_scenes()`: `demo/scenes/*.json`, `dotio/scenes/*.json`), read when `applications()` builds the registrations: a playable one starts from its file, read again at the start, and a broken one is a row that informs, its preview card listing at most `listed_problems` problems and then how many more. SAVE AS FILE opens a page of the built-ins; confirming one writes it as a scene file under `free_scene_entry()`, which adds a number until the entry is free, so a person's file is never written over, and shows a `Notice` that names the file (`scene_place()`). A saved scene is listed when the launcher starts again, since the menu's rows are fixed for a run. A store that cannot list, read or write (a read-only or vanished data folder) never ends the launcher: MY SCENES says why it could not list, and a start or a save shows a CANNOT START or NOT SAVED notice. The web page sets `Options::scene_files` false, which leaves both rows out until a page can upload and download a scene file (#502, step 6). The configurations after the built-ins are one per playable scene, then one per SAVE AS FILE row, then the scene file of `--scene`, which no row lists (`scene_selection()`). A round on a person's balance counts for no record (`own_scene`). Captures and tests keep a `MemoryStore`, so they list none. The person's guide is [Your own scenes](../docs/scenes.md).

EVO offers nine configurations (`EvoHabitat`) on a LEARN and PLAY page (`EvoPage`), in Kinetra's sections as Demo's: LEARN shows each school's report (`evo::school_summaries()`), PLAY the worlds in `evo_play_rows`' order, each row's preview card with the world's own explain card (`evo::configuration_explain_card()`), so the launcher and Evo say it from one source. The registration keeps the founders per seed (`evo::school::grazer_founders`, `hunter_founder`), so a later start of Evo on that seed in the same run is immediate; OPEN WORLD's stored world is compiled in, and RESTART in its debug menu returns to it.

What each row is, with its screenshots and the `kinetra_evo` command line behind it: [Evo, run it](../labs/evo/README.md#run-it).

Selecting an application always creates a new session, so returning to the menu discards the old run. A factory that throws reports the error and ends the program.

**A lab started alone.** A lab's direct executable builds its first session from its own command line and hands it to `launcher::run_alone()`, which runs `kinetra::run_launcher` with only that lab's registration (`launcher::alone()`) and Lab's bindings, starting the session at once. The first button of the settings panel (SCENARIOS, DIFFICULTY, HABITATS) and i4sim's LAUNCHER therefore open the lab's own pages as in the launcher, and the application list has the lab as its only entry; a start from there creates a fresh session from the same seed, as the launcher's does. The executable puts one helper memory in `Options::guide`, holding the run's store and saved settings (`kinetra_lab::guide_memory(store, lab)`), and builds its first session with it, so a skipped tour or a gone hint stays gone in every later start, as in the launcher. Evo's HABITATS selects the meadow whatever `--habitat` or a loaded world started, and a habitat started there takes `--seed`, not a loaded world's seed. Before SMB-M87/Kinetra-Lab#777 the executables ran `kinetra::run_session`, which has no menu: those buttons closed the window without a word, which looked like a crash.

### MY DATA

The row after the labs is about what the launcher keeps between runs ([saved data](../labs/README.md#saved-data); #475 step 5, where the user picked this look, option C of decision O5). Its page differs by build, by `Options::page_files`:

- **The desktop** (no page files): one row, DATA FOLDER, that only informs. Its card names the folder of the run's store (`data_place()`: the data folder, or that `--data memory` keeps nothing) and says to copy that folder to move to another computer, and to delete a file to forget it.
- **The web page** (`kinetra_lab::page_files()`): EXPORT downloads every entry of the store as one bundle, `kinetra-lab-data.json` (`export_data()`), and a `Notice` says how many entries went; IMPORT opens the browser's file picker in the frame of the click (a browser opens it only then) and starts an `ImportWait`, which shows a notice while the picker is open, imports the file (`kinetra_lab::import_bundle()`) and says what it did. When it wrote an entry, leaving it loads the page again, so every lab reads its settings and records anew instead of keeping the values it read at the start; a refused file (a newer build's, or no bundle), a closed picker or Escape go back to the page.

The capture tool and the tour count five rows in the launcher's list (`launcher_rows`).

## Arguments

| Argument | Accepted values |
| --- | --- |
| `--variant` | `demo`, `dotio`, `i4sim`, `evo` (the meadow without hunters); omit for the menu |
| `--difficulty` | `easy`, `medium`, `hard` for Dotio; default `medium` |
| `--scenario` | `terrain`, `gravity`, `maze`, `doorway`, `corridor`, `crossing`, `circle`, `bottleneck`, `chaos`, `fleet`, `swarm`, `rally`. Starts Demo directly. The default for `--variant demo` is `terrain` |
| `--agents` | 0–300 initial agents in Demo's Terrain scenario. Default 48 |
| `--seed` | 0–4294967295, the world seed of every session the run starts, as with `kinetra_dotio`, `kinetra_i4sim` and `kinetra_evo`; omit for a random seed. The seed fixes the world, not the input |
| `--frames` | 1–100000 rendered frames; omit for unlimited |
| `--scene` | A scene file to start: Demo's (`demo.scene`) or Dotio's (`dotio.balance`), by the format it names ([Your own scenes](../docs/scenes.md)). A broken one prints every problem as `<file><where>: <message>` and exits with 2 before a window opens. Excludes `--variant`, `--scenario` and `--difficulty` |
| `--data` | A directory to keep the run's saved data in, or `memory` to keep nothing; omit for the data folder (`%APPDATA%\Kinetra-Lab` on Windows, `$XDG_DATA_HOME/kinetra-lab` or `~/.local/share/kinetra-lab` elsewhere). Every lab executable takes it too ([saved data](../labs/README.md#saved-data)). The run reads its saved settings there at the start (`Options::settings`): CALM MODE, SOUND, each lab's tour and hints, and, without `--difficulty`, Dotio's last difficulty ([saved settings](../labs/README.md#saved-settings)) |

Controls are in the [Demo](../labs/demo/README.md), [Dotio](../labs/dotio/README.md), [i4sim](../labs/i4sim/README.md) and [Evo](../labs/evo/README.md) guides.

## Changing this module

- **Add an application:** add its value to `Variant` (menu order), a registration in `applications()`, and its presentation library to `kinetra_sessions` in [CMakeLists.txt](CMakeLists.txt). Its session derives from `kinetra_lab::Session`, returns its settings overlay's request (with configurations, it passes `kinetra::LeaveAction{label, SessionRequest::configurations}` to its `SettingsOverlay`, as Demo does with SCENARIOS, so the panel's first button asks for its page), titles the window with the application's name and reports its state through `status()`. Extend `kinetra_menu` with the new name, and add its scenes to the [capture tool](../tools/capture/README.md#changing-this-module).
- **Add an application option:** add it to `Options`, parse it in `main.cpp`, and capture it in the factory. Configurations shown in the menu come from the application (as Dotio's difficulties do), not from the launcher. Evo's rows are the exception: they combine two of its settings, the habitat and the hunters, and which combinations the menu offers is the launcher's choice.

To refresh a preview, pass the lab's preview scene (`demo-preview`, `dotio-preview`, `i4sim-preview` or `evo-preview`), `launcher` and `ui-launcher` to the [capture script](../tools/capture/README.md) in one command. It embeds the new still before capturing the launcher.

## Tests

| CTest | Covers | Needs |
| --- | --- | --- |
| `kinetra_menu` | Registration order and previews, Demo scenarios, Dotio difficulties, Evo's LEARN and PLAY pages and each world's card, defaults, configuration picking at resized viewports, and a restart over one data folder that keeps CALM MODE, SOUND and Dotio's last difficulty; MY SCENES with a good and a broken scene per lab, SAVE AS FILE that never writes over a file, names that share a slug, no scene of a person in a memory store, a `--scene` file's configuration, and a scene saved in one run listed in the next; MY DATA's DATA FOLDER row, and its EXPORT and IMPORT over a fake page (a bundle brought back elsewhere, a newer one refused, a closed picker) | Runtime build, no window |
| `kinetra_graphics` | Every application through the real launcher sessions: settings toggles, pause and resume, debug gating, the Shift+Ctrl shortcut and debug-menu rows (RUNNING, layers, ZOOM, GHOST CAMERA), the FPS row, the settings panel's SCENARIOS, DIFFICULTY, HABITATS and EXIT requests; each lab started alone (`run_alone`), whose first button or i4sim's Escape opens its own menu without ending the run, and `alone()`'s single registration; Evo's nine configurations, including the Rift's gate, tools and experience settings, the world of the release with a tribe per habitat's school on the open world's seed, the settlers as `kinetra_evo --seed 1 --settle` whatever the launcher's seed, and repeat starts from cached founders | `KINETRA_TEST_GRAPHICS`, an OpenGL context |
| `kinetra_launcher:seed-*` | A negative, too large, textual or trailing-character `--seed`, or one with a plus sign, stops `kinetra` with `Invalid seed` before a window opens | Runtime build, no window |
| `kinetra_launcher:scene-*` | `--scene` with a broken Demo or Dotio file prints its problems and exits with 2, a missing file says it could not be read, and `--scene` with `--variant` is refused | Runtime build, no window |
| `kinetra_launcher:frames-text`, `kinetra_launcher:agents-too-many` | A `--frames` that is text and an `--agents` above 300 stop `kinetra` with `Argument outside supported range` before a window opens | Runtime build, no window |
| `kinetra_smoke:launcher*` | `kinetra` starts in the menu and with each `--variant` at seed 42, draws 120 frames and exits with 0, with `--data memory` as every smoke run; `launcher-seed` checks that `--seed 4294967295` is the printed world seed; `launcher-data-memory` that a run with `--data memory` under a fresh home folder makes no data folder there; `launcher-restart` runs it twice over one `--data` folder, and Dotio's last difficulty outlives the first run; `launcher-scene-demo` and `launcher-scene-dotio` start a scene file of each lab with `--scene` | `KINETRA_TEST_GRAPHICS`, an OpenGL context |

```sh
ctest --preset dev -R '^kinetra_(menu|launcher):'
cmake --workflow --preset graphics
```
