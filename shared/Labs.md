# Labs

Applications and experiments built on the public Kinetra APIs. Each lab owns its application logic, presentation and tests; reusable engine functionality belongs in Kinetra. The [applications table](Project-overview#applications) lists their targets.

## Table of contents

- [Visual overview](#visual-overview)
- [Shared Lab code](#shared-lab-code)
  - [Explain cards](#explain-cards)
  - [Touch controls](#touch-controls)
  - [Pointer-only labs](#pointer-only-labs)
  - [Its look is its theme](#its-look-is-its-theme)
  - [Determinism](#determinism)
  - [Sound](#sound)
  - [Saved data and diagnostics](#saved-data-and-diagnostics)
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
| `LabAction`, `bindings()`, `actions()`, `direction` | [input.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/input.h) | The shared actions over Kinetra's [actions](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/view/actions.h): where an action every lab shares goes. `direction` is their move, WASD and arrows, in world axes (x right, y up; opposite keys cancel, diagonals are not normalized); `pointer_only` drops those and the gamepad ([pointer-only labs](#pointer-only-labs)). Keys the browser keeps (Escape, Tab, the F-keys) stay unbound, so the web build has the desktop's keys; the time keys are on [launcher and overlays](Launcher-overlays#time-controls). Input and pause need no window |
| `zoom_entry`, `ups_entry`, `add_run_rows`, `name_cards`, `name_rows` | [debug.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/debug.h) | The ZOOM and UPS rows of every debug menu, with Lab's label, rule and UPS limits of 1 to 1,000,000, and `tick_share`, the share of a frame its ticks may use. `add_run_rows` adds a menu's RUNNING and SINGLE TICK rows over the lab's `kinetra::TimeControl`, which its time keys also write in Debug Mode; `name_cards` gives the rows of a section the cards of their labels, and `name_rows` every row its id ([run log](Shared-diagnostics#run-log)). The SYSTEMS rows are Kinetra's (`kinetra::SystemSwitch`, `add_system_rows` in [debug_steer.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/view/debug_steer.h)). Needs no window |
| `settings_rows`, `apply_accessibility`, `with_cards`, `accessibility_of` | [settings.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/settings.h) | The settings panel's rows, Kinetra's CALM MODE among them. `apply_accessibility` sets the lab's own theme on the Runtime under that setting ([its look is its theme](#its-look-is-its-theme)); `with_cards` gives each row the card `<lab>.settings.<label>`; `accessibility_of` is the run's one `kinetra::Accessibility` that every lab shares |
| `Guide`, `GuideMemory`, `Guide::LiveCard`, `RunSettings`, `lab_memory`, `guide_memory` | [guide.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/guide.h) | Runs Kinetra's UI kit for a session: the `?` button beside SETTINGS on the toolbar and explain mode ([explain cards](#explain-cards)); the run's saved settings, which every lab's memory shares and the guide writes back after a frame that changed them ([saved settings](Shared-saved-data#saved-settings)). Every lab uses it; its tests are `kinetra_lab_guide_tests` |
| `draw_route`, `route_line_pixels` | [route.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/route.h) | A route of a PATHS layer at the one route width. Needs no window |
| `number_argument` | [arguments.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/arguments.h) | Reads a number from the command line for every executable, without a locale: the whole text or nothing, with the program's own message. Stricter than `std::stoi`: no space or plus sign before it, nothing after it, no minus sign for an unsigned type, and a value the type cannot hold is refused, not wrapped. Needs no window |
| `Store`, `MemoryStore`, `FolderStore`, `WebStore`, `LineFiles`, `PageStorage`, `Document`, `Budget`, `trim`, `write_within`, `budgets`, `iso_date`, `time_stamp`, `data_folder`, `run_store`, `TextOfFile`, `user_dirs_download`, `downloads_folder`, `save_download`, `read_text_file`, `utf8_text`, `utf8_path`, `utf8_arguments` | [storage.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/storage.h) | What a program keeps between runs: named text entries with checked names, in memory, in a folder with an atomic write or in the browser's `localStorage`, files written line by line for a run's record ([line files](Shared-saved-data#line-files)), and versioned JSON documents with migrations, which keep a newer build's entry and set an unreadable one aside; the data folder and the run's store for `--data` ([saved data](Shared-saved-data)); the command line and its paths in UTF-8, read wide on Windows, for every executable. Target `kinetra_lab_storage`, not header-only; its tests are `kinetra_lab_storage_tests`. Needs no window |
| `SavedSetting`, `SavedSet`, `saved_settings`, `saved`, `Settings`, `load_settings`, `save_settings` | [saved_settings.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/saved_settings.h) | The one list of the settings a run saves, and the run's settings file `settings.json` (format `kinetra-lab.settings`) with its broken and newer files ([saved settings](Shared-saved-data#saved-settings)). Target `kinetra_lab_storage`; its tests are `kinetra_lab_saved_settings_tests`. Needs no window |
| `SceneProblem`, `SceneValue`, `SceneFields`, `decode_scene`, `encode_scene`, `scene_slug`, `scene_entry`, `user_scenes` | [scene_file.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/scene_file.h) | Scene files a person edits: one envelope for every lab, read purely and strictly, every problem with its JSON pointer; a scene's store entry and a person's scenes of one lab ([scene files](Shared-saved-data#scene-files)). Target `kinetra_lab_storage`; its tests are `kinetra_lab_scene_file_tests`. Needs no window |
| `LogOptions`, `log_argument`, `log_usage`, `log_file_name`, `RunLog`, `fault_records`, `guarded_tick` | [run_log.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/run_log.h) | `--log` and `--log-level` for every executable, and the log of one run over Kinetra's `kinetra::Log` ([run log](Shared-diagnostics#run-log)); its ring of the last `fault_records` records, which `RunLog::write_fault()` leaves with a snapshot when a headless tick throws in `guarded_tick()` |
| `ControlOptions`, `control_argument`, `run_controlled` | [control.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/control.h) | `--control-port` for every lab with a run without a window, and that run under Kinetra's agent channel ([agent channel](Shared-diagnostics#agent-channel)) |
| `RecordOptions`, `record_argument`, `check_record_options`, `read_record`, `RecordFile`, `RecordedRun`, `control_and_record`, `replay_and_report` | [record.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/record.h) | `--record FILE`, `--replay FILE` and `--to TICK` for Demo, Dotio and i4sim: a `--control-port` run recorded, and a record replayed to a tick over Kinetra's run record ([run records](Shared-diagnostics#run-records)); its tests are `kinetra_lab_record_tests` |
| `side_by_side`, `SideBySide`, `measure_cells`, `lockstep`, `PairedMeasure`, `better`, `measure_text` | [side_by_side.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/side_by_side.h) | Two runs side by side, without a window: the rectangles of A, B and the measurements between them (side by side on a window wider than high, stacked when upright, the measurements at most a third), the whole-pixel cells of an upright band (only those that fit), `lockstep`, which steps a follower up to a leader's tick count and stops when a step takes no tick, and a pair of measures with its better side. i4sim's [side by side](I4sim#side-by-side) uses it; Demo and the Motion lab (#260) may ([#1165](https://github.com/SMB-M87/Kinetra-Lab/pull/1165)) |
| `draw_paired_measures` | [side_by_side_view.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/side_by_side_view.h) | Draws the paired measures as the column (two bars each) or the upright band (cells). The halves themselves are drawn with Kinetra's `Runtime::draw_into` |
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
- **Who gets the press.** The guide decides which input the world gets under it (`Guide::world_input`): a mouse press on `?` is the guide's, and so is a finger that lands on `?`'s grown target, judged where a tap would land: at the finger while it stays within the tap slop, else where it went down, so a drag that only crosses the top bar stays the world's. On a phone the 18 x 18 `?` answers a finger within 44 x 44 around it, giving way to SETTINGS and DEBUG beside it (`Guide::help_rect`, `help_rivals`, `on_help` over Kinetra's [toolbar targets](https://github.com/SMB-M87/Kinetra/wiki/Engine-launcher-overlays-toolbar#two-shortcuts), [#1153](https://github.com/SMB-M87/Kinetra-Lab/pull/1153)); its look does not change. The target and the tap slop grow with the screen's density (`input.density` to `SettingsOverlay::toolbar_at`, `GestureThresholds::tap_slop_at`), so on a dense phone screen a tap the toolbar calls `?` is the guide's, not the world's ([#1157](https://github.com/SMB-M87/Kinetra-Lab/pull/1157)).
- **The settings panel.** While it is open, the `?` button hides with the rest of the toolbar (`panel` in `Guide::frame` and `world_input`). Explain mode switched on before the panel opens stays on over it.
- **The indicator.** While explain mode is on, Kinetra's `explain_mode()` draws a thin border in the theme's accent around the window and a small `?` beside the pointer (not after a finger); Lab only switches it with `ui::help_button`.
- **Clear of the touch controls.** Each lab calls `guide_.keep_clear(controls_.areas(guide_.theme()))` right before its `Guide::frame`, which hands those areas to Kinetra's `explain_mode()` as the rectangles to [keep clear of](https://github.com/SMB-M87/Kinetra/wiki/Engine-ui-explain): on a phone the card takes the nearest free spot beside the stick or button it explains, not on top of it ([#1157](https://github.com/SMB-M87/Kinetra-Lab/pull/1157)). The areas are empty while the controls are hidden, so with a keyboard and mouse the card stands where it always did. `Session::explaining()` (default `false`, each lab answers from its guide) lets a test see whether explain mode is on.
- **Memory.** `GuideMemory` is what the launcher keeps per application for a run: the run's CALM MODE, SOUND and store, shared by every scene, and on the web the page's files (`files`, a `PageFiles`) for a download or an opened file ([moving it](Shared-saved-data#moving-it)).
- **Frame order.** The session calls `Guide::frame` from `advance` without a runtime, where presses act, and again from `render` over `shown_input()`, where it only draws. `shown_input()` is the remembered input with no press in it (`remember_shown`): the mouse's presses cleared, the fingers that ended dropped and the rest no longer `started`, so the drawn frame sees resting fingers but no new tap; else the lifted finger of a tap on `?` tapped it again and turned explain mode straight back off ([#1167](https://github.com/SMB-M87/Kinetra-Lab/issues/1167)).
- **No card missing.** `Session::explained()` and `cards()` let one test require that nothing on screen lacks a card.

Each lab's guide names its card blocks.

### Touch controls

Each lab reads its actions through its own bindings (`<lab>::bindings()`, over the Lab's move in Demo and Dotio) and Kinetra's on-screen controls (`kinetra::ui::TouchControls`, `<lab>::touch_controls()`). The controls show from the first touch until a key or the mouse is used again. A key the menu, the settings panel or a name field took counts too: each lab hands `controls_.read` the input left over for the world and the frame's whole `input` beside it ([Kinetra's overload](https://github.com/SMB-M87/Kinetra/wiki/Engine-runtime-touch-controls), [#1157](https://github.com/SMB-M87/Kinetra-Lab/pull/1157)), so a digit typed into the debug menu, or text from the phone's soft keyboard, hides the controls until the next touch. While they show, the lab's statistics or HUD move from the bottom left to the bottom middle, between the controls, and start a margin past the left control rather than centred on their widest line, so the text holds still when a statistic gains or loses a digit ([#1178](https://github.com/SMB-M87/Kinetra-Lab/pull/1178)): i4sim's `hud_place()` (since [#1231](https://github.com/SMB-M87/Kinetra-Lab/pull/1231) i4sim's controls hold no button, so its HUD keeps the full width), Demo's `statistics_place()`, Dotio's `hud_layout()` (its rule under [Dotio's controls](Dotio#controls)) and Evo's `statistics_band()`, which already started at the controls. In Evo the settings panel's DEBUG MODE row, the DEBUG button and the debug menu's rows take a tap as a click, so RUNNING and SINGLE TICK pause and step the run by touch ([issue 1053](https://github.com/SMB-M87/Kinetra-Lab/issues/1053)); the other labs share these panels, but only Evo's tests hold it. What stays mouse and keyboard: the debug menu's keys (Shift+Ctrl, the time keys Space, T and V), typing a number into a row, and the inspector. Each lab's controls table lists its own sticks and buttons.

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
- **The drag.** Both labs bind Kinetra's [drag button](https://github.com/SMB-M87/Kinetra/wiki/Engine-runtime-actions#a-button-that-clicks-or-drags) to the left button and empty `point`, `pan` and `move`: a press that stays within the tap slop clicks at its release, one past it pans by the pointer's movement and selects nothing.
- **Where a drag began decides.** Evo pans for a drag that began on the meadow, as for a finger; i4sim pans unless it began on a panel. The engine's panels act at the press and the drag button clicks at the release, so a session clears `Actions::drag_from` at a press its chrome took (Evo's `on_chrome`: the map, the Statistics panel, the overlays' legend, the debug menu; i4sim's `on_panel`: the debug menu and the inspector); else the release would select in the world under a closed panel. A session that adds a panel does the same.
- **Held by tests.** Each lab's explain suite checks that no arrow key, WASD or gamepad button pans and that no card or settings row names them; Demo's and Dotio's check that their keys and gamepad still reach the game; `kinetra_lab` checks `pointer_only` itself.

### Its look is its theme

Each lab's look is a theme, `<lab>::theme()` in its `include/<lab>/presentation/theme.h`: Demo's is Calm itself, the neutral one among the labs; the others are Calm with an accent of their own, Dotio's with the pixel font and i4sim's with tight metrics (the user's picks, [#482](https://github.com/SMB-M87/Kinetra-Lab/issues/482)).

- **Set at every render.** The session sets it on the Runtime at the start of every render with `kinetra_lab::apply_accessibility(runtime, settings, <lab>::theme())`, which also applies calm mode (`kinetra::ui::theme_for()`: calm motion under CALM MODE, the theme's own otherwise), so every place that starts a lab (the launcher, a lab alone, a capture) shows it without a list of places to keep in step, and a toggle of CALM MODE shows in the next frame.
- **Kinetra's overlays follow.** They draw in `ui::overlay_theme()`, the Runtime's theme. The launcher's registrations pass the theme too, and Kinetra's launcher draws each lab's row and preview in it.
- **Chrome reads the theme.** A lab's panels, bars, buttons and their text read `Runtime::theme()`, never a literal or `overlay_style.h`'s copies of Calm; the world's art and the debug layers' colors stay the lab's own constants, and legends use the theme's `categories`. Every set of colors that carries meaning passes Kinetra's color-vision check (`palette_tests.cpp`).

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

### Saved data and diagnostics

Two pages hold the rest of the shared code: [saved data](Shared-saved-data), the run's store, its documents, the saved settings and the scene files; and [diagnostics](Shared-diagnostics), the run log, snapshots, the agent channel and the inspector trace.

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
