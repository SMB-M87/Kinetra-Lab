# Labs

Applications and experiments built on the public Kinetra APIs. Each lab owns its application logic, presentation and tests; reusable engine functionality belongs in Kinetra. The [applications table](Project-overview#applications) lists their targets.

## Table of contents

- [Visual overview](#visual-overview)
- [Shared Lab code](#shared-lab-code)
  - [Explain cards](#explain-cards)
  - [Touch controls](#touch-controls)
  - [Its look is its theme](#its-look-is-its-theme)
  - [Determinism](#determinism)
  - [Sound](#sound)
  - [Saved data](#saved-data)
  - [Scene files](#scene-files)
  - [Run log](#run-log)
  - [Snapshots](#snapshots)
  - [Agent channel](#agent-channel)
- [Build and run](#build-and-run)
- [Verification](#verification)

[Parent guide](Project-overview) · [Documentation index](Home)

Directory guides: [demo](Demo), [dotio](Dotio), [i4sim](I4sim), [evo](Evo).

## Visual overview

Each application owns its policy and tests while consuming shared engine mechanisms.

```mermaid
flowchart TD
    Launcher["Bundled launcher"] --> Demo["Demo: terrain and agents"]
    Launcher --> Dotio["Dotio: survival and AI"]
    Launcher --> Factory["i4sim: factory simulation"]
    Launcher --> Evo["Evo: artificial life"]
    Demo --> Engine["Public Kinetra APIs"]
    Dotio --> Engine
    Factory --> Engine
    Evo --> Engine
    Demo -.-> Common["labs/shared: Lab policy"]
    Dotio -.-> Common
    Factory -.-> Common
    Evo -.-> Common
```

*Takeaway:* the four labs share the engine and one small layer of Lab policy, and nothing else.

## Shared Lab code

Code shared between applications stays application-neutral ([Lab boundaries](Work-agent-guide#lab-boundaries)). [shared/include/kinetra_lab](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/shared/include/kinetra_lab) is target `kinetra_lab`, header-only, except `storage.h`, `scene_file.h` and `saved_settings.h`, whose target is the static library `kinetra_lab_storage` (`shared/src/storage.cpp`, `shared/src/storage_web.cpp`, `shared/src/scene_file.cpp`, `shared/src/saved_settings.cpp`), which only presentation targets and composition roots link; include a header as `"kinetra_lab/input.h"`.

| Helper | Header | Purpose |
| --- | --- | --- |
| `kinetra_lab::Session`, `statistics_space` | [session.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/session.h) | The base of every Lab session: Escape never closes a Lab window, and `frame_tick_limit` bounds a frame's ticks by its `kinetra::TickBudget` unless a tool called `run_every_due_tick()`. `statistics_space` is the strip at the bottom of the window that the inspector leaves free. `Session::explained()` and `cards()` let one test require that nothing on screen lacks a card |
| `LabAction`, `bindings()`, `actions()`, `direction` | [input.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/input.h) | The shared actions over Kinetra's [actions](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/view/actions.h): where an action every lab shares goes. `direction` is their move, WASD and arrows; `pointer_only` drops those and the gamepad ([pointer-only labs](#pointer-only-labs)). Input and pause need no window |
| `zoom_entry`, `ups_entry`, `add_run_rows`, `name_cards`, `name_rows` | [debug.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/debug.h) | The ZOOM and UPS rows of every debug menu, with Lab's label, rule and UPS limits of 1 to 1,000,000, and `tick_share`, the share of a frame its ticks may use. `add_run_rows` adds a menu's RUNNING and SINGLE TICK rows over the lab's `kinetra::TimeControl`, which its time keys also write in Debug Mode; `name_cards` gives the rows of a section the cards of their labels, and `name_rows` every row its id ([run log](#run-log)). The SYSTEMS rows are Kinetra's (`kinetra::SystemSwitch`, `add_system_rows` in [debug_steer.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/view/debug_steer.h)). Needs no window |
| `settings_rows`, `apply_accessibility`, `with_cards`, `accessibility_of` | [settings.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/settings.h) | The settings panel's rows, Kinetra's CALM MODE among them. `apply_accessibility` sets the lab's own theme on the Runtime under that setting ([its look is its theme](#its-look-is-its-theme)); `with_cards` gives each row the card `<lab>.settings.<label>`; `accessibility_of` is the run's one `kinetra::Accessibility` that every lab shares |
| `Guide`, `GuideMemory`, `Guide::LiveCard`, `RunSettings`, `lab_memory`, `guide_memory` | [guide.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/guide.h) | Runs Kinetra's UI kit for a session: the `?` button beside SETTINGS on the toolbar and explain mode ([explain cards](#explain-cards)); the run's saved settings, which every lab's memory shares and the guide writes back after a frame that changed them ([saved settings](#saved-settings)). Every lab uses it; its tests are `kinetra_lab_guide_tests` |
| `draw_route`, `route_line_pixels` | [route.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/route.h) | A route of a PATHS layer at the one route width. Needs no window |
| `number_argument` | [arguments.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/arguments.h) | Reads a number from the command line for every executable: the whole text or nothing, with the program's own message. Needs no window |
| `Store`, `MemoryStore`, `FolderStore`, `WebStore`, `PageStorage`, `Document`, `Budget`, `trim`, `write_within`, `budgets`, `iso_date`, `time_stamp`, `data_folder`, `run_store`, `utf8_text`, `utf8_path`, `utf8_arguments` | [storage.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/storage.h) | What a program keeps between runs: named text entries with checked names, in memory, in a folder with an atomic write or in the browser's `localStorage`, and versioned JSON documents with migrations, which keep a newer build's entry and set an unreadable one aside; the data folder and the run's store for `--data` ([saved data](#saved-data)); the command line and its paths in UTF-8, read wide on Windows, for every executable. Target `kinetra_lab_storage`, not header-only; its tests are `kinetra_lab_storage_tests`. Needs no window |
| `SavedSetting`, `SavedSet`, `saved_settings`, `saved`, `Settings`, `load_settings`, `save_settings` | [saved_settings.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/saved_settings.h) | The one list of the settings a run saves, and the run's settings file `settings.json` (format `kinetra-lab.settings`) with its broken and newer files ([saved settings](#saved-settings)). Target `kinetra_lab_storage`; its tests are `kinetra_lab_saved_settings_tests`. Needs no window |
| `SceneProblem`, `SceneValue`, `SceneFields`, `decode_scene`, `encode_scene`, `scene_slug`, `scene_entry`, `user_scenes` | [scene_file.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/scene_file.h) | Scene files a person edits: one envelope for every lab, read purely and strictly, every problem with its JSON pointer; a scene's store entry and a person's scenes of one lab ([scene files](#scene-files)). Target `kinetra_lab_storage`; its tests are `kinetra_lab_scene_file_tests`. Needs no window |
| `LogOptions`, `log_argument`, `log_usage`, `log_file_name`, `RunLog`, `fault_records`, `guarded_tick` | [run_log.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/run_log.h) | `--log` and `--log-level` for every executable, and the log of one run over Kinetra's `kinetra::Log` ([run log](#run-log)); its ring of the last `fault_records` records, which `RunLog::write_fault()` leaves with a snapshot when a headless tick throws in `guarded_tick()` |
| `ControlOptions`, `control_argument`, `run_controlled` | [control.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/control.h) | `--control-port` for every lab with a run without a window, and that run under Kinetra's agent channel ([agent channel](#agent-channel)) |
| `write_inspector_tick` | [inspector_trace.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/inspector_trace.h) | One JSON record per tick for `--inspect`, with null groups for an agent absent at that tick |

The mechanisms behind these helpers are Kinetra's since 2026-11-30 ([engine or application](https://github.com/SMB-M87/Kinetra/wiki/Work-conventions#engine-or-application)): `without_keys`, `ModalPause`, `ZoomControl`, `debug_layer`, `DebugFolds::sections` and `DebugFolds::choices`, `entries_while_visible`, `timed_ticks`, `ScopedCameraShift`, `polyline_within`, `draw_debug_arrow_within`, `draw_debug_line_within` and the inspector's layout (`inspector_area`, `draw_inspector`). Each application's FPS row is Kinetra's `FrameRateSetting`. The settings rows, back paths and generic debug-menu rows are described in [launcher and overlays](Launcher-overlays#settings-policy).

The test programs share header-only helpers in [shared/tests/include/kinetra_lab/testing](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/shared/tests/include/kinetra_lab/testing) (target `kinetra_lab_testing`, built only with `BUILD_TESTING`):

| Header | Purpose |
| --- | --- |
| [test_support.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/tests/include/kinetra_lab/testing/test_support.h) | The `PassingTally` of a passing coordinator's events, and Kinetra's `kinetra::Fingerprint` included for the tests that hash a seeded run |
| [path_measure.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/tests/include/kinetra_lab/testing/path_measure.h) | How a run's paths look for the [bench](Tools-bench): turning per length, peak curvature and path length per leg |
| [guarantee_mutation_names.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/tests/include/kinetra_lab/testing/guarantee_mutation_names.h) | `kinetra::GuaranteeMutation`'s values by the names a bench variant gives them (i4sim and Demo) |
| [path_smoothing_names.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/tests/include/kinetra_lab/testing/path_smoothing_names.h) | `kinetra::PathSmoothing`'s values by the names a bench variant gives them (Demo and Dotio) |

An application's own test helpers sit in its `tests/include/<name>/testing/`, as Demo's arena bodies and i4sim's recorder do.

### Explain cards

Everything a lab draws has an explain card: the `?` button beside SETTINGS on the toolbar turns explain mode on, and resting the pointer on anything for a moment shows what it is, why it behaves so, and what to try. The cards are `card id=<lab>.<kind>.<name>` blocks in the lab's Markdown, compiled into the lab by Kinetra's [make_cards.py](https://github.com/SMB-M87/Kinetra/wiki/Tools#make_cardspy) into its `src/cards.h`; CI's "Explain cards are current" step fails when the header is stale. After an edit to a card, regenerate the header from the repository root, with the page that holds the lab's card blocks:

```sh
python3 external/Kinetra/tools/make_cards.py --root . --out labs/<lab>/src/cards.h \
    --namespace <lab> --function <lab>_cards <page with the card blocks>
```

How the guide behaves:

- **Nothing unasked.** The guide shows nothing the user did not ask for: no dialog, no tour and no strip of tips. Help is the `?` button alone, and while it is on, the screen says so at once without words ([#938](https://github.com/SMB-M87/Kinetra-Lab/issues/938), decided with the user on 2026-12-16): a new help aid is a card behind `?`, never a pop-up.
- **The card.** A card holds static text. A card about a decision names the inspector row that holds its deciding value, because the inspector shows the values the simulation decided with in the last tick, so the explanation stays true when the code changes.
- **Live cards.** A session may hand `Guide::frame` a `LiveCard`, which gives the card of the world object under the pointer with its values of the moment, as Evo's creatures and camps do. `Guide::shown()` is the card explain mode showed last.
- **Rows and settings.** Each row and setting names its card alike in every lab: `name_cards` gives a debug-menu section's rows the cards of their labels, and `with_cards` gives each settings row the card `<lab>.settings.<label>`.
- **Who gets the press.** The guide decides which input the world gets under it: a press or a finger that went down on `?` is the guide's (`Guide::world_input`).
- **The settings panel.** While it is open, the `?` button hides with the rest of the toolbar (`panel` in `Guide::frame` and `world_input`). Explain mode switched on before the panel opens stays on over it.
- **The indicator.** While explain mode is on, Kinetra's `explain_mode()` draws a thin border in the theme's accent around the window and a small `?` beside the pointer (not after a finger); Lab only switches it with `ui::help_button`.
- **Memory.** `GuideMemory` is what the launcher keeps per application for a run: the run's CALM MODE, SOUND and store, shared by every scene.
- **Frame order.** The session calls `Guide::frame` from `advance` without a runtime, where presses act, and again from `render` over `shown_input()`, where it only draws.
- **No card missing.** `Session::explained()` and `cards()` let one test require that nothing on screen lacks a card.

Each lab's guide names its card blocks.

### Touch controls

Each lab reads its actions through its own bindings (`<lab>::bindings()`, over the Lab's move in Demo and Dotio) and Kinetra's on-screen controls (`kinetra::ui::TouchControls`, `<lab>::touch_controls()`). The controls show from the first touch until a key or the mouse is used again. While they show, the lab's statistics or HUD move from the bottom left to the bottom middle, between the controls. In Evo the settings panel's DEBUG MODE row, the DEBUG button and the debug menu's rows take a tap as a click, so RUNNING and SINGLE TICK pause and step the run by touch ([issue 1053](https://github.com/SMB-M87/Kinetra-Lab/issues/1053)); the other labs share these panels, but only Evo's tests hold it. What stays mouse and keyboard: the debug menu's keys (Shift+Ctrl, the time keys Space, T and V), typing a number into a row, and the inspector. Each lab's controls table lists its own sticks and buttons.

### Pointer-only labs

Only Demo and Dotio steer a player, so only they keep WASD, the arrows, a gamepad and a move stick. In Evo and i4sim nobody is steered: the camera moves by a left-button drag or a finger's drag, and a click without a drag keeps its meaning ([#1075](https://github.com/SMB-M87/Kinetra-Lab/issues/1075), the user's decision). The launcher keeps its keys and pad.

```mermaid
flowchart LR
    W["the window's Input"] -->|"pointer_only()"| S["Evo's or i4sim's session"]
    S --> P["its panels, settings<br/>and debug menu"]
    S --> R["read_actions() with drag on the left button"]
    R -->|"still: click at the release"| C["select, follow, inspect"]
    R -->|"past the tap slop: pan"| M["the camera"]
```

*Takeaway:* the keys are dropped once, at the session's door, so no panel of the lab sees them, and one button both clicks and drags.

- **The keys.** `kinetra_lab::pointer_only(input)` ([input.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/input.h)) clears the fourteen `steering_keys` (WASD, the arrows and the six `pad_` keys) with Kinetra's `without_keys(input, keys)` and keeps every other key, the mouse and the text: the wheel, pinch, F, Space, T, V, Q, E, R, G, 1 to 6, Ctrl and Enter still work. Kinetra's panels read the arrows and the pad through `ui_actions`, which a lab's bindings do not reach, so the filter goes before them. The MY DATA notice and the import wait over a lab are the launcher's screens and keep the pad.
- **The drag.** Both labs bind Kinetra's [drag button](https://github.com/SMB-M87/Kinetra/wiki/Engine-runtime#a-button-that-clicks-or-drags) to the left button and empty `point`, `pan` and `move`: a press that stays within the tap slop clicks at its release, one past it pans by the pointer's movement and selects nothing.
- **Where a drag began decides.** Evo pans for a drag that began on the meadow, as for a finger; i4sim pans unless it began on a panel. The engine's panels act at the press and the drag button clicks at the release, so a session clears `Actions::drag_from` at a press its chrome took (Evo's `on_chrome`: the map, the Statistics panel, the overlays' legend, the debug menu; i4sim's `on_panel`: the debug menu and the inspector); else the release would select in the world under a closed panel. A session that adds a panel does the same.
- **Held by tests.** Each lab's explain suite checks that no arrow key, WASD or gamepad button pans and that no card or settings row names them; Demo's and Dotio's check that their keys and gamepad still reach the game; `kinetra_lab` checks `pointer_only` itself.

### Its look is its theme

Each lab's look is a theme, `<lab>::theme()` in its `include/<lab>/presentation/theme.h`: Demo's is Calm itself, the neutral one among the labs; the others are Calm with an accent of their own. The session hands it to the Runtime at the start of every render (`kinetra_lab::apply_accessibility()`), so Kinetra's overlays follow it wherever the lab starts, and the launcher's registration passes it for the lab's row. Chrome reads `Runtime::theme()`, never a literal color; the world's own colors stay the lab's ([#482](https://github.com/SMB-M87/Kinetra-Lab/issues/482)).

### Determinism

The same seed, settings and commands repeat a run exactly, on every platform, and a recorded fingerprint holds CI's compilers to it. Two rules keep it so:

- **Math from Kinetra.** A lab's logic takes `sin`, `cos`, `exp`, `atan2`, `asin` and every length from Kinetra's `math.h`, never from the standard library (no `std::hypot`): the standard functions differ between Linux and Windows ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-golden-tests-on-windows#problem)). Drawing code, which no fingerprint reads, may use the standard ones.
- **Draws from the seed.** Every random draw of the logic comes from the seed: Kinetra's `random.h` (Evo) or a seeded `std::mt19937` (Demo, Dotio). The logic reads no `std::rand`, `std::random_device`, clock or address; `std::random_device` only picks a seed when none is given.

### Sound

The labs play Kinetra's procedural effects (`kinetra::sounds::`, through `Runtime::audio()`) at their moments, from presentation code only: a session watches what its application did in a frame and plays an effect in render(), so the simulation never knows about sound, and a run with sound reaches the same state as one without ([#828](https://github.com/SMB-M87/Kinetra-Lab/issues/828)).

- **One setting for the run.** `kinetra::SoundSettings` (sound on, volume 0.3, UI sounds on) lives in the guide's memory like the accessibility settings, so the launcher shares one value with every lab, and the SOUND row of every settings panel (`kinetra::sound_row()`, after CALM MODE) switches it everywhere, with the VOLUME slider below it (`kinetra::volume_row()`, 0 to 1 in steps of 0.05; 0 is silent with SOUND on, SMB-M87/Kinetra#355).
- **UI sounds on by default.** `SoundSettings::ui` is on (Kinetra's default since the user chose the felt set by ear on 2026-12-18, [#946](https://github.com/SMB-M87/Kinetra-Lab/issues/946)), and the interface plays Kinetra's UI sounds (`kinetra::sounds::ui::`). No settings row shows it; while a run switches it off, `kinetra_lab::SoundCues::click_if()` queues nothing, and the launcher's menu plays nothing. Game cues do not look at it.
- **The moments.** With `ui` on, every lab plays `ui::click()` for a click or tap its interface takes: the settings toolbar and panel, the debug menu, and the guide's `?` button (`kinetra_lab::pointer_pressed()`). i4sim's blueprint screen and the inspectors play nothing yet. Dotio also plays `hit()`, `pickup()`, `death()` and `warning()`; its README's "Sound" lists when.
- **Captures and tests stay silent.** The capture tool and the graphics test presets (`software-gl` in `CMakePresets.json`) run SDL's `dummy` audio driver, so neither plays on a machine with speakers; captures and the release video carry no sound.

### Saved data

What a lab keeps between runs goes through `kinetra_lab_storage` ([storage.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/storage.h)): a `Store` of named text entries, and versioned JSON documents on it ([architecture](Shared-architecture)).

- **One store for the run.** The guide's memory holds it (`GuideMemory::store`), like the accessibility and sound settings, so the launcher shares one store with every lab; a session reads it with `kinetra_lab::store_of()`, which gives a session made without a memory (a test) a `MemoryStore` of its own.
- **The data folder.** A run a person started keeps its entries in `%APPDATA%\Kinetra-Lab` on Windows, and in `$XDG_DATA_HOME/kinetra-lab` or `~/.local/share/kinetra-lab` elsewhere (`kinetra_lab::data_folder()`). `--data DIR` keeps them in `DIR`, and `--data memory` keeps nothing; every Lab executable takes the option.
- **Paths outside ASCII.** Every Lab executable reads its command line with `kinetra_lab::utf8_arguments()`, which on Windows takes the wide command line, since the narrow `argv` holds the code page and turns a letter outside it into `?` (#925); its paths are UTF-8 text, opened with `kinetra_lab::utf8_path()` and shown with `kinetra_lab::utf8_text()`. So `--data C:\Users\Zoë\data` and `--scene` with such a path work, and the data folder in `%APPDATA%` too (#920). The checks whose names end in `-non-ascii` (`ctest -R non-ascii`: `--scene` in the launcher and Demo, `--data` in the launcher and Dotio, `--blueprint` in i4sim, `--save` in Evo) run the programs with a folder named `Zoë` and one named `Zoë Ζωή 東京` (`labs/shared/tests/non_ascii_arguments.cmake`).
- **The web page.** The web build keeps its entries in the browser's `localStorage` (a `WebStore`, `labs/shared/src/storage_web.cpp`), each under the key `kinetra-lab/<name>`, so the page's other keys are never touched; about 5 MB per origin, which on GitHub Pages every project page of the account shares (Chromium had room for 4.8 MiB more in the check), and a write to a full storage returns false and keeps the old entry. When the browser refuses the storage, the page keeps a `MemoryStore`. `tools/web/web_store.mjs` checks that an entry survives a reload ([web checks](Tools-web)).
- **Moving it.** MY DATA, rows of every lab's settings panel in the launcher (#475 step 5, #937, [launcher](Launcher#my-data)), names the data folder on the desktop (DATA FOLDER), which a person copies to another computer; the web page, whose storage is no folder, has EXPORT, a download of every entry as one file `kinetra-lab-data.json` (`kinetra_lab::export_bundle()`, format `kinetra-lab.export` version 1, each entry's text byte for byte), and IMPORT, which takes such a file back through the browser's file picker (`kinetra_lab::import_bundle()`: an entry replaces one of the same name, the others stay; a bundle of a newer build, or no bundle, changes nothing; a scene file of Demo is kept under Demo's `scenes/` instead, `launcher::import_file()`, #502 step 6) and starts the page again, so every lab reads its settings anew. The page's download, picker and reload are `kinetra_lab::PageFiles` (`page_files()` in `storage_web.cpp`).
- **Large entries.** Replays, saved worlds and recordings are bytes, not documents, in families of entries under one prefix, each with a `kinetra_lab::Budget` (#475 step 6): at most so many bytes and, where set, so many entries; `write_within()` stores an entry and then removes the family's oldest first (`trim()`), never a pinned one nor the entry just written, and refuses an entry larger than the whole budget. The oldest is the first by file name (after the last `/`), then by whole name, so such file names begin with `kinetra_lab::time_stamp()` (`YYYYMMDD-HHMMSS`, UTC). The numbers live in one place, `kinetra_lab::budgets`, as O4's advice: Evo's saved generations and worlds share 200 MB under `evo/` ([Evo's reference](Evo-reference#options)); Dotio's replays keep the last 10 and the best per difficulty pinned, in 2 MB in a browser, for #477 to write.
- **Captures and tests keep nothing.** The capture tool and its tour (`capture::capture_options()`), `kinetra_bench`, the smoke runs (`--data memory`) and every test keep a `MemoryStore`, so a person's record or setting never changes a picture, a fingerprint or a test.

### Saved settings

A run keeps some settings for the next one ([#475](https://github.com/SMB-M87/Kinetra-Lab/issues/475), step 4), so a person who turned SOUND off need not do it again.

- **One list.** `kinetra_lab::saved_settings` in [saved_settings.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/saved_settings.h), a `SavedSet`, names what is saved: CALM MODE, SOUND (on and volume), Dotio's last difficulty and Dotio's HUD places. A setting left out of it is neither read nor written: every function that reads or writes one takes the set as a parameter with this list as its default, and a test leaves each setting out. Never saved, so a restart is a clean start for debugging: VSync, STATISTICS, DEBUG MODE, FRAME TIMES, the debug menu's overlay rows and its cheats.
- **One file for the run's settings.** `settings.json` in the run's store, format `kinetra-lab.settings` version 1: `calm_mode` and `sound` (`on`, `volume`). A file of an earlier build may also hold `guides` by lab (`tour_seen`, `hints_gone`): reading ignores it, and the next write leaves it out (#938). Dotio keeps its last difficulty in its own `dotio/settings.json` ([Dotio](Dotio#saved-difficulty)) and its HUD places in `dotio/hud.json` ([Dotio](Dotio#hud-places)).
- **Read once, written on a change.** `kinetra_lab::RunSettings` reads the file when the run starts: `kinetra` makes it in `main.cpp` (and gives the menu's clicks the saved SOUND), and `launcher::applications()` gives each lab a memory in it (`lab_memory(settings, lab)`) that shares the run's accessibility, sound and store; a lab started alone does the same with `guide_memory(store, lab)` (`kinetra_evo --record` keeps no memory). After every frame the guide calls `RunSettings::keep()`, which compares in place and writes the file only when CALM MODE or SOUND differs from what it holds: one write per change, whatever row changed it. Two runs over one data folder, such as `kinetra` and `kinetra_dotio` side by side or two tabs of the web page, each write their own; CALM MODE and SOUND are the last writer's. A write the store refuses (a newer build's file, a full browser storage) counts as kept, so it is not tried again every frame.
- **Broken and newer files** follow the `Document` rules: a file that does not read or decode is set aside as `settings.json.unreadable` and the run starts from Kinetra's defaults; a newer build's file is kept untouched, and nothing is saved this run.
- **Kept by a person's run only.** A memory without `RunSettings` (`GuideMemory::settings` null: every test that makes its own) writes nothing, Dotio's difficulty and HUD places included, and captures and the capture tool's video tour keep a `MemoryStore`, so their pictures never depend on a person's settings.

### Scene files

A person changes a lab's scene or balance in a JSON file and runs it without a build ([scene_file.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/scene_file.h), SMB-M87/Kinetra-Lab#502). Every lab's file has one envelope; its `data` is the lab's own, because a maze and a factory share no fields:

```json
{
  "format": "demo.scene",
  "version": 1,
  "name": "Big maze",
  "summary": "Walls everywhere",
  "data": { "...": "the lab's own fields" }
}
```

```mermaid
flowchart LR
    Text[file text] -->|decode_scene| Envelope["DecodedScene: name, summary,<br/>data, status, problems"]
    Envelope -->|"data, '/data'"| Fields["the lab's reader<br/>on SceneFields"]
    Fields --> Values["logic values<br/>(DifficultySettings, …)"]
    Fields -->|every problem| Problems["SceneProblem:<br/>/data/agents/3/radius: 0.05 is below 0.2"]
    Envelope -->|envelope problems| Problems
```

*Takeaway:* the envelope and the lab's fields add to one list of problems, and a scene plays only when that list is empty.

- **Reading never moves a file.** `decode_scene(text, format, migrations)` is pure: it takes text, not a store. An older version is migrated as a `Document`'s is (the current version is one more than the number of migrations); a newer one is `newer`, with its name but no data; broken JSON, another format, no `data` object or a failed migration is `unreadable`. Nothing is set aside as `.unreadable`, because the person is editing that file.
- **Strict fields, every problem.** A lab reads `data` with `SceneFields(&data, "/data", problems)`: `number`, `integer`, `boolean`, `text`, `choice`, `vec2` (a point `[x, y]` inside an area), `object` and `array`, each with its range and the fallback an absent field takes, then `finish()`, which reports every field not asked for. A wrong type, a non-finite number or a value out of range is a problem and takes the fallback; reading goes on, so a person fixes the whole file in one go. `where` is a JSON pointer: the object's pointer, `/`, the field's name (`~` and `/` as `~0` and `~1`), and `/<index>` for an array's element.
- **One text per value.** `encode_scene` writes the envelope's keys in a fixed order and those of `data` sorted, two-space indented, so a written file diffs well and a built-in written and read back is equal.
- **Where a person's scenes live.** `scene_entry(lab, name)` is `<lab>/scenes/<slug>.json` in the run's store; the slug is the name in `a-z 0-9` with every other run of characters one `-`, at most 40 characters. `user_scenes(store, lab, format, migrations, check)` lists them by name with their problems, the lab's `check` adding those of the data; captures and tests keep a `MemoryStore`, so no person's scene reaches them. The launcher lists them under MY SCENES and writes a built-in with SAVE AS FILE, never over an entry that exists ([launcher](Launcher#how-it-works)); the person's guide is [Your own scenes](Demo-scenes).

### Run log

Every Lab executable (`kinetra`, `kinetra_demo`, `kinetra_dotio`, `kinetra_i4sim`, `kinetra_evo`) keeps a log of its run by level and category ([SMB-M87/Kinetra#402](https://github.com/SMB-M87/Kinetra/issues/402)): the log, its levels, sinks and record format are Kinetra's `kinetra::Log` ([log.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/simulation/log.h)); the options, the file and its folder are Lab's `kinetra_lab::RunLog` ([run_log.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/run_log.h)).

```sh
./build-dev/kinetra_i4sim --blueprint labs/i4sim/blueprints/3840x2400.json --ticks 4000 --log /tmp/logs
./build-dev/kinetra_evo --seconds 600 --settle --observe /tmp/meadow --log data --log-level evo=debug
```

| Option | Effect |
| --- | --- |
| `--log DIR` | Writes the run's records as JSON lines to a new file in `DIR`, made if missing: `<lab>-<seed>-<YYYYMMDD-HHMMSS>.jsonl` (UTC, `-2`, `-3`, ... when two runs start in the same second). `--log data` writes to `logs` in the default [data folder](#saved-data), not in `--data`'s folder; `./data` names a folder `data` |
| `--log-level LEVEL` | The level of every category without its own: `off`, `error`, `warn`, `info` (the default), `debug` or `trace` |
| `--log-level CATEGORY=LEVEL` | The level of a category and those below it: `i4sim=debug` covers `i4sim.events`; repeatable, the longest matching category wins |

- **Off by default.** Without `--log` the run writes no file; warnings and errors go to the standard error as readable lines, as before, unless `--log-level` sets their category to `error` or `off`. A record below the levels costs one comparison and is never formatted (D7).
- **One record per line**, with the keys `tick`, `frame`, `level`, `category`, `message` and `fields` in that order; `tick` is the simulation's tick where a headless run has one (the tick an event carries), 0 before the first. In a window, each lab session sets it every frame to the ticks it has run, before the frame's input acts, and `frame` to the session's frame count (`kinetra_lab::Session::log_time()`): Demo and Dotio count the ticks the session has run, which go on counting across a RESTART, while i4sim and Evo give their simulation's tick, which starts at 0 again; the launcher gives every lab session the log (`launcher::attach_log()`).
- **Categories.** `<lab>.run` (`demo`, `dotio`, `i4sim`, `evo`, `launcher`): `started` with the seed and the file, `configuration` with the options that shape the run (the mode, scenario, difficulty, blueprint, habitat, seconds or ticks), and `ended` in a headless run. `<lab>.session`: `started` for every lab session a window starts, with its configuration and seed. `runtime.window` and `runtime.pacer`: the runtime's warnings. `debug.swap`: in a window, every change made through a debug menu's row, at the tick it takes effect before (swaps, below). A lab's own events:

| Category | Level | What |
| --- | --- | --- |
| `i4sim.events` | info | Every event of the simulation's event log (passing, contact, stall, MAKE WAY, right of way, SAFETY STOP) at its tick, the kind as the message and its movers, plan, end and stall reason as fields (`i4sim::log_entry()`); `--ticks` turns the event log on only when this category is at `info` or below, and the events then stay in memory for the whole run (the simulation's event log is never cleared): for a run of many millions of ticks, `--log-level i4sim.events=off` keeps it off. The windowed session logs them the same way after each frame, and records them only while this category is on |
| `evo.observatory` | info, debug | With `--observe DIR`, every line of the observatory's `events.jsonl` again (its kind, tribe, school and craft), and each observation at `debug`; the observatory's files stay as they are |
| `evo.world` | info | The rift's opening, with its hits and useful wedges; in a window too, again after a RESTART whose world opens it |
| `demo.inspect`, `dotio.inspect` | info | With `--inspect`: whether the agent or enemy is there at the first tick (`agent present`, `agent absent`, `enemy present`, `enemy absent`), then each change, once, not every tick |

- **Never global.** The program owns its `RunLog` and passes `kinetra::Log &` down: to `kinetra::Runtime`, to `launcher::Options::log`, to `evo::Observatory`, and in the bench to i4sim's `MotionRunOptions::log`.
- **Swaps in the log.** Every row of every lab's debug menu has an id, `<lab>.<section>.<name>` (`kinetra::DebugEntry::id`), which `kinetra_lab::name_rows()` derives from the row's place and label: `demo.sections.motion` for a section heading, `dotio.commands.reset_parameters` below the sections, `dotio.systems.move_enemies` in a section, `demo.motion.avoidance.reciprocal` for a list's value. A session wraps the rows a click acts on with `kinetra::log_swaps()` (`kinetra_lab::Session::logged()`), so RESET PARAMETERS, a layer, a list's pick and a system switched off each write a `swap` record: its `id`, `label`, `op`, and the `old` and `new` value ([Kinetra's swap record](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/view/debug_steer.h)). A difficulty is no row: a new one starts a session, which `dotio.session` `started` names. A test per lab walks every section and list and requires every id to be valid and unique (`kinetra_lab::testing::menu_ids()`).
- **A fault leaves the state behind** (SMB-M87/Kinetra#426). A `RunLog` keeps its last 1000 records in a ring; when a tick of a headless run throws (`kinetra_lab::guarded_tick()`, `kinetra_evo --seconds`, `kinetra_i4sim --ticks`, and the `--ticks N --inspect` runs of `kinetra_demo` and `kinetra_dotio`), `RunLog::write_fault()` writes `<run file stem>.fault.jsonl` (the ring, then a `simulation.fault` error record with the exception's text) and `<run file stem>.snapshot.txt` (the lab's [snapshot](#snapshots) as the throw left it) beside the run's file, or in the data folder's `logs` without `--log`, and an `<lab>.run` `fault` error record names both; the exception then ends the run as before.
- **The bench.** `kinetra_bench run ... --log DIR` writes each run's log for a lab whose adapter takes one (i4sim), to measure what a log turned on costs ([bench](Tools-bench#use)).

### Snapshots

Every lab's state keeps Kinetra's snapshot contract (`kinetra::Snapshot`, [workbench](https://github.com/SMB-M87/Kinetra/wiki/Work-workbench#fingerprints-and-snapshots)): `fingerprint()`, `store()` and `restored()`, so that store, restore and run on gives the same fingerprints as running on. A snapshot's first line is `kinetra-snapshot 1 <lab> <version> tick <tick> fingerprint <16 hex>`; the lab's `restored_snapshot()` refuses another lab, another version, or a restored state whose fingerprint is not the header's. Each lab stores its whole state, never a replay: what each part changes while it runs, in Kinetra's state text (`kinetra::StateWriter`, one tagged line of exact numbers per record), and the engine's mechanisms a lab holds store their own (`store_state()`, `restore_state()`). What only shows or diagnoses (trails, layers, Dotio's selection and explored map, i4sim's event log and steering diagnosis, Demo's steering record and passing events, Dotio's pursuit group) is not stored, nor what each tick refills before it reads it.

| Lab | Snapshot | Stored as |
| --- | --- | --- |
| Evo | `evo` 1, `evo::store_snapshot()` | the header line, then `World::store()`: the whole world |
| Demo | `demo` 1, `demo::store_snapshot()` | the header line, then `Simulation::store()`: `demo-state 1`, the length scale and seed it is built from, then the tuning, the settings, the view the terrain last streamed for, the systems, every body with its world slot, the terrain, the population, the player's walk, the selection, the flow fields' raster, the showcase and the passing plans, and `end`; navigation and the flow fields' distances are rebuilt from the stored raster |
| Dotio | `dotio` 1, `dotio::store_snapshot()` | the header line, then `Application::store()`: the seed and the ticks, the systems, the phase of the every-third-tick decision, the run clock, then `Simulation::store()`: `dotio-state 1`, the seed, the balance, the run's counts, the resident window, the health trace and the last round's end, the five random engines, the player and its ghost, every enemy, the grid, the crates, the projectiles, the passing plans and the pursuit planner, and `end`; the pursuit search's window is rebuilt from the grid at its stored center and revision |
| i4sim | `i4sim` 2, `i4sim::store_snapshot()` | the header line, then `Simulation::store()`: `i4sim-state 2`, the seed, the blueprint, the motion settings, then the state of the run, the clock, the heatmap, every mover, the traffic, the passing plans, the production with its random engine, the motion systems, the shuttle, the stalls, the waiting and make-way, and `end` |

### Agent channel

A program drives a lab without pixels through Kinetra's agent channel ([Control](https://github.com/SMB-M87/Kinetra/wiki/Engine-control), SMB-M87/Kinetra#425): one command per line, one JSON line per answer, over a socket on 127.0.0.1. The commands and the answer's keys are written once, in the table of `kinetra::ControlInterpreter` ([interpreter.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/control/interpreter.h)).

```bash
./build-dev/kinetra_demo --seed 42 --scenario doorway --control-port 0    # prints "Control port: N" on stderr
./build-dev/kinetra_dotio --seed 42 --control-port 7400
./build-dev/kinetra_i4sim --blueprint labs/i4sim/blueprints/showcase/corridor-passing.json --control-port 7400
```

- **Without a window, paused.** `--control-port N` runs the lab without a window (in every build, the `headless` preset included) and starts paused: nothing ticks until the agent sends `step N`, `run-to TICK` or `resume`. It ends on `quit`. Port 0 lets the system choose; the run prints the port it listens on.
- **Each lab's part** is `<lab>/control.h`: a `ControlledRun` that fills a `kinetra::ControlTarget` with the lab's debug rows (by the ids above, each change a `swap` record), its `TimeControl`, its tick, its inspector and a `kinetra::SyntheticInput` its frame reads (Demo, i4sim; Dotio's run without a window takes no input, because its keys become commands in its presentation layer). Evo joins with step 7 of [the plan](https://github.com/SMB-M87/Kinetra/pull/422).
- **One `--inspect` syntax.** `inspect OBJECT` names an object in the words `--inspect OBJECT` takes: Demo `X,Y` (an agent's home), Dotio `SLOT-GENERATION`, i4sim a mover's id or index; one function per lab reads both.
- **Tests.** A scripted session per lab (`kinetra_<lab>_control`) pauses, steps, sets a row, inspects and runs to a tick through the C++ API; `kinetra_lab_control` drives `run_controlled()` over a real socket. `kinetra_<lab>_control_session` starts each executable with `--control-port 0`, reads its port, sends `step 1` and `quit` over the socket and checks both answers and exit 0 (`labs/shared/tests/control_session.py`; Linux and macOS, like Lab's other Python tests).

## Build and run

Build from the repository root; this directory is included by the top-level CMake project. See the [quick start](Project-overview#quick-start) for dependencies and Kinetra setup.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/kinetra_demo --frames 120
./build/kinetra_dotio --difficulty medium --frames 120
./build/kinetra_i4sim --frames 120
./build/kinetra_evo --seed 1 --frames 120
```

The [launcher](Launcher) also provides a shared menu for all applications.

## Verification

For logic tests without graphical applications, run from the repository root:

```sh
cmake --workflow --preset headless
```

It configures, builds and tests in `build-headless/` with `KINETRA_LAB_BUILD_RUNTIME=OFF`. See [tests and resources](Project-overview#tests-and-resources) for graphics checks. Application-specific behavior and verification are documented in the guides above.

Use at least 100,000 ticks per run for sustained headless comparisons. The i4sim motion benchmark defaults to 1,000,000 ticks. A fixed simulation tick keeps its duration at every requested UPS. The headless workloads execute without waiting on wall-clock time. Measured UPS depends on the workload and machine. [Performance measurement commands](Shared-performance#how-to-measure)
