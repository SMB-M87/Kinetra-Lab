# Bundled launcher

The `kinetra` executable: one window with a menu from which Demo, Dotio, i4sim and Evo are started. It is a composition root. It decides which applications exist and how they start, and contains no menu, session or overlay mechanics of its own; those come from Kinetra.

## Table of contents

- [Purpose and scope](#purpose-and-scope)
- [Structure](#structure)
- [How it works](#how-it-works)
- [Arguments](#arguments)
- [Changing this module](#changing-this-module)
- [Tests](#tests)

[Parent guide](Project-overview) · [Documentation index](Home)

## Purpose and scope

The launcher lets a user try every Lab application without restarting, and gives the Lab one place that composes all four. Not here: application behavior (each application's session), the menu and the loop (`kinetra::LaunchMenu`, `kinetra::run_launcher`), and the shared Lab settings policy (`labs/shared`, described in [launcher and overlays](Launcher-overlays)).

## Structure

| File | Responsibility |
| --- | --- |
| [include/launcher/applications.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/include/launcher/applications.h) | `Variant`, `EvoHabitat`, `evo_cards`, `demo_card()`, `Options`, Lab's `LauncherBindings` (`bindings`, and `launcher_bindings()`, which adds the run's calm mode), and the `applications()`, `selection()`, `scene_selection()`, `free_scene_entry()` and `scene_place()` declarations |
| [src/applications.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/src/applications.cpp) | Registrations, a page of cards per lab (Demo's scenes, Dotio's difficulties, i4sim's catalog, Evo's worlds), MY SCENES and SAVE AS FILE behind `Options::scene_files`, the founders Evo keeps, camera resets and session factories |
| [include/launcher/my_data.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/include/launcher/my_data.h), [src/my_data.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/src/my_data.cpp) | MY DATA, rows of every lab's settings panel (`MyData`): DATA FOLDER on the desktop; EXPORT and IMPORT in the web build, with `ImportWait`, which waits for the browser's file picker; `WithMyData` shows a press's notice in the lab's place |
| [include/launcher/notice.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/include/launcher/notice.h), [src/notice.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/src/notice.cpp) | `Notice`: a panel that says what a row did or why it could not start (where SAVE AS FILE wrote a scene, a scene file broken since MY SCENES listed it), until Enter, Space, Escape or a click goes back to the lab's page |
| [previews](https://github.com/SMB-M87/Kinetra-Lab/tree/main/launcher/previews) and [EmbedPreviews.cmake](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/EmbedPreviews.cmake) | The cards' captured stills, one PNG per card that starts a configuration (`<lab>-<configuration>.png`), and their build-time embedding |
| [include/launcher/stills.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/include/launcher/stills.h), [src/stills.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/src/stills.cpp) | `still()`: an embedded still by name, decoded on first use and kept for the run, so every card that shows it shares one image (safe from several threads, as the web build and tests ask); `still_name()`: a card's still name, `<lab>-<label>` in lower case with the words joined by `-`, where a `+` or `-` ending the label is a word of its own (i4sim's `1680x960+` and `1680x960-` differ). A lab's card on the application list shows the still of one of its configurations |
| [include/launcher/png_reader.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/include/launcher/png_reader.h), [src/png_reader.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/src/png_reader.cpp) | `read_png()`: eight-bit RGB and RGBA PNG files without interlacing, every row filter, at most 8192 pixels a side, with the launcher's own inflate (RFC 1950 and 1951) and a check of every chunk's CRC, so no build needs zlib; an RGB image gets opaque alpha |
| [src/main.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/src/main.cpp) | Arguments, the world seed and the call to `kinetra::run_launcher` |
| [include/launcher/alone.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/include/launcher/alone.h), [src/alone.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/src/alone.cpp) | `alone()` and `run_alone()`: one lab started by its direct executable, in the launcher's loop with only its own registration |

`kinetra_sessions` builds `applications.cpp`, `alone.cpp`, `my_data.cpp` and `notice.cpp` and links the four presentation libraries, Evo's school (`kinetra_evo_school`) and `Kinetra::Launcher`. The `kinetra` executable uses it, and so do the labs' direct executables (`kinetra_demo`, `kinetra_dotio`, `kinetra_i4sim`, `kinetra_evo`), linked to it in [CMakeLists.txt](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/CMakeLists.txt) because `labs/` is added before `launcher/`. The [capture tool](Tools-capture) starts its sessions through the same registrations, so its screenshots show what the launcher starts.

## How it works

```mermaid
stateDiagram-v2
    direction LR
    [*] --> Menu
    Menu --> Configuration: a lab's card
    Configuration --> Running: a card
    Running --> Menu: LAUNCHER, Escape or M on the i4sim blueprint screen
    Running --> Configuration: SCENARIOS, DIFFICULTY or HABITATS in the settings panel
    Configuration --> Menu: LAUNCHER or M
    Running --> [*]: Settings EXIT or window closed
    Menu --> [*]: EXIT or window closed
```

On the web the program cannot end itself (Kinetra's `program_exits`): the menu shows no EXIT, and every EXIT of a lab, and Evo's Escape, returns to the menu (#1158); `web_smoke.mjs` leaves Demo through its settings EXIT and checks the menu is back.

*Takeaway:* sessions leave through their own requests; the launcher binds no keys. Every lab's configuration page is one list of cards, with no page below it.

1. `main` reads the arguments and takes the world seed from `--seed`, or draws a random one, and prints it, so `--seed` can start the same world again.
2. `launcher::applications(options)` builds the registrations. Each factory resets the camera and creates a fresh session from the options.
3. `kinetra::run_launcher` shows the menu, or starts `--variant` directly, and hosts one session at a time with `launcher::launcher_bindings(options)` (no menu action, no Escape shutdown, and the run's calm mode for the menu and its fades); `launcher::run_alone()` passes the same.

Every page is a shelf of picture cards (`kinetra::LaunchMenu`, four to a page with `<` and `>`): the pointer or the focus grows a card's overlay with its text, and a click or Enter starts it. Each lab's card opens its configuration page, a card per configuration (`kinetra::LaunchChoice::entries`): Demo's scenes from Gravity on, each built around one mechanism, then Terrain (`demo_card()` says where a scene is); Dotio's four difficulties, EASY to LEGENDARY, each with its line from `dotio::difficulty_summaries()` and nothing else, so a pick plays (#941); i4sim's showcase scenes, then its blueprints (`i4sim::catalog_cards()`, the cards of its own blueprint screen), while its configuration 0, on no card, opens that screen; and Evo's worlds. The first button of Demo's, Dotio's and Evo's settings panel, SCENARIOS, DIFFICULTY or HABITATS in place of LAUNCHER, returns to the page that lists the running choice, with it selected (`kinetra::SessionRequest::configurations`). On a configuration page, LAUNCHER or M returns to the application list.

A highlighted card's overlay plays its configuration (`kinetra::ApplicationRegistration::preview`): each registration's preview factory starts the session without input on a preview memory (`kinetra_lab::preview_memory()`): the run's CALM MODE, a copy of its SOUND, a store of its own and no saved settings, so a preview writes nothing a person keeps, never becomes Dotio's last difficulty, and is silent (`GuideMemory::silent`: its sound cues play nothing and leave the menu's audio alone). Demo's built-ins, Dotio's difficulties (whose rounds start over at once, since nobody plays them) and i4sim's blueprints (running) play; a person's scenes, SAVE AS FILE (which writes), i4sim's blueprint screen and Evo's worlds, whose schools take seconds, return null and keep the card's still, and so does a factory that throws. The scene file of `--scene` is on no card, so it has no still and no preview. The host releases the preview before it starts a session, so a preview and a session never coexist: Dotio's world is a singleton. A lab started alone keeps its registration's preview.

**A person's scenes** (#502). With `Options::scene_files`, off by default until the `+` card (#919), Demo's page ends with two cards; Dotio has no scenes (#941). MY SCENES opens the person's scene files of the run's store (`kinetra_lab::user_scenes()`: `demo/scenes/*.json`), listed anew whenever Demo's page opens and whenever a session of Demo returns to it (`ApplicationRegistration::refresh`, #919), so a scene SAVE AS FILE wrote, or a file added, changed or removed in the data folder, shows at once: a playable one starts from its file, read again at the start, and a broken one is a card that informs, its overlay listing at most `listed_problems` problems and then how many more. SAVE AS FILE, on the desktop only, opens a page of the built-ins; confirming one writes it as a scene file under `free_scene_entry()`, which adds a number until the entry is free, so a person's file is never written over, and shows a `Notice` that names the file (`scene_place()`). Its notice goes back to Demo's page, which lists the new scene. On the web page SAVE AS FILE is left out: it would write into the browser's storage, from which only EXPORT gets a file out, so there is no file to change in a text editor; MY SCENES lists the scenes that IMPORT took in instead. A store that cannot list, read or write (a read-only or vanished data folder) never ends the launcher: MY SCENES says why it could not list, and a start or a save shows a CANNOT START or NOT SAVED notice. The configurations after the built-ins keep their indices for the run, since the menu's focus follows an index: the scene file of `--scene`, which no card lists and which keeps Demo's still on the card that would show it (`scene_selection()`), then one per SAVE AS FILE row, then one per scene in the order the run first listed them, so a new scene is appended, and MY SCENES shows its cards in that order: the menu's focus follows a card's place as well. A scene gone from the store keeps its configuration, which says the file no longer exists, and its card's place, where a card now says so until the launcher starts again; a broken scene has one too, which a card starts once the file is fixed. Captures and tests keep a `MemoryStore`, so they list none. The person's guide is [Your own scenes](Demo-scenes).

EVO offers ten configurations (`EvoHabitat`), a card per world in `evo_cards`' order, ONE LINE first and selected, which `--variant evo` starts; each card's overlay with the world's own explain card (`evo::configuration_explain_card()`), so the launcher and Evo say it from one source. The registration keeps the founders per seed (`evo::school::grazer_founders`, `hunter_founder`), so a later start of Evo on that seed in the same run is immediate; OPEN WORLD's stored world is compiled in, and RESTART in its debug menu returns to it; ONE LINE is founded by the first graduate of the stored schools, also compiled in, so it starts without a school and its hand has no hunters (#1032).

What each row is, with its screenshots and the `kinetra_evo` command line behind it: [Evo, run it](Evo#run-it).

Selecting an application always creates a new session, so returning to the menu discards the old run. A factory that throws reports the error and ends the program.

**A lab started alone.** A lab's direct executable builds its first session from its own command line and hands it to `launcher::run_alone()`, which runs `kinetra::run_launcher` with only that lab's registration (`launcher::alone()`) and Lab's bindings, starting the session at once. The first button of the settings panel (SCENARIOS, DIFFICULTY, HABITATS) and i4sim's LAUNCHER therefore open the lab's own pages as in the launcher, and the application list has the lab as its only entry; a start from there creates a fresh session from the same seed, as the launcher's does. The executable puts one helper memory in `Options::guide`, holding the run's store and saved settings (`kinetra_lab::guide_memory(store, lab)`), and builds its first session with it, so CALM MODE and SOUND hold in every later start, as in the launcher. Evo's HABITATS selects the meadow whatever `--habitat` or a loaded world started, and a habitat started there takes `--seed`, not a loaded world's seed. Before SMB-M87/Kinetra-Lab#777 the executables ran `kinetra::run_session`, which has no menu: those buttons closed the window without a word, which looked like a crash.

### MY DATA

What the launcher keeps between runs ([saved data](Shared-saved-data); #475 step 5) is no card of the list but action rows (`kinetra::ActionRow`) of every lab's settings panel, after SOUND and VOLUME (#937, step 3b; SMB-M87/Kinetra#355). `Options::my_data`, which the `kinetra` program sets, has `applications()` make one `MyData` for the run, put its rows into the helper memory of every lab (`GuideMemory::data_rows`, which `kinetra_lab::settings_rows()` places before the help sections), and wrap every session a registration starts in a `WithMyData`. A press acts in the frame of the press, inside the panel's update, and leaves a notice that `WithMyData` takes after the lab's frame and runs in the lab's place until it asks to leave; the lab then runs on with its panel still open. Captures, tests and the labs started alone leave `my_data` off: their panels have no MY DATA and their sessions are the labs' own, so a tool that casts a session to its lab's class keeps working. With `my_data` on, a registration's session is the wrapper, which hides the lab's class: code that casts a session a registration created looks through `WithMyData::lab()`. The rows differ by build, by `Options::page_files`:

- **The desktop** (no page files): DATA FOLDER, its text the folder of the run's store (`data_place()`), or NOT KEPT for `--data memory`. Its press shows a `Notice` that names the folder and says to copy it to move to another computer, and to delete a file to forget it.
- **The web page** (`kinetra_lab::page_files()`): EXPORT downloads every entry of the store as one bundle, `kinetra-lab-data.json` (`export_data()`), and a `Notice` says how many entries went; IMPORT opens the browser's file picker in the frame of the press (a browser opens it only then) and starts an `ImportWait`, which shows a notice while the picker is open, imports the file (`import_file()`: an export bundle through `kinetra_lab::import_bundle()`; a scene file of Demo, by its envelope's `format`, as it is under Demo's `scenes/` at `free_scene_entry()` of its name, #502 step 6) and says what it did. When it wrote an entry, leaving it loads the page again, so every lab reads its settings and records anew instead of keeping the values it read at the start; a refused file (a newer build's, or neither a bundle nor a scene file) or a full browser, a closed picker or Escape go back to the lab.

Each lab's cards page has the rows' cards (`<lab>.settings.data_folder`, `.export`, `.import`). The capture tool and the tour count four cards in the launcher's list (`launcher_cards`).

**The panel's height.** `kinetra::SettingsOverlay::scale()` sizes the panel for 228 x 440 panel pixels (SMB-M87/Kinetra#411, SMB-M87/Kinetra#468). i4sim's panel, Lab's tallest, is 361 high with both help sections open without MY DATA and VOLUME, and 415 (web) or 425 (desktop, the folder's path wraps under its button) with them; so it fits in every window, and the scale never changes when a section opens (`menu_tests.cpp` measures it).

## Arguments

| Argument | Accepted values |
| --- | --- |
| `--variant` | `demo`, `dotio`, `i4sim`, `evo` (ONE LINE); omit for the menu |
| `--difficulty` | `easy`, `medium`, `hard`, `legendary` for Dotio; default `medium` |
| `--scenario` | `terrain`, `gravity`, `maze`, `doorway`, `corridor`, `crossing`, `circle`, `bottleneck`, `chaos`, `fleet`, `swarm`, `rally`. Starts Demo directly. The default for `--variant demo` is `terrain` |
| `--habitat` | One of Evo's three worlds by name (`evo_habitat_name()`, `launcher::EvoHabitat`): `one-line`, `open-world`, `river`; `ada-s-line`, ONE LINE's name before the seed named the founder (#1050), still starts it. Starts Evo directly. The default for `--variant evo` is `one-line`; the eight school worlds left the launcher in [#1212](https://github.com/SMB-M87/Kinetra-Lab/pull/1212) and stay in `kinetra_evo` |
| `--agents` | 0–300 initial agents in Demo's Terrain scenario. Default 48 |
| `--seed` | 0–4294967295, the world seed of every session the run starts, as with `kinetra_dotio`, `kinetra_i4sim` and `kinetra_evo`; omit for a random seed. The seed fixes the world, not the input |
| `--frames` | 1–100000 rendered frames; omit for unlimited |
| `--scene` | Demo's scene file to start (`demo.scene`, [Your own scenes](Demo-scenes)); any other format, Dotio's old balance file included, is a problem. A broken one prints every problem as `<file><where>: <message>` and exits with 2 before a window opens. Excludes `--variant`, `--scenario` and `--difficulty` |
| `--data` | A directory to keep the run's saved data in, or `memory` to keep nothing; omit for the data folder (`%APPDATA%\Kinetra-Lab` on Windows, `$XDG_DATA_HOME/kinetra-lab` or `~/.local/share/kinetra-lab` elsewhere). Every lab executable takes it too ([saved data](Shared-saved-data)). The run reads its saved settings there at the start (`Options::settings`): CALM MODE, SOUND and, without `--difficulty`, Dotio's last difficulty ([saved settings](Shared-saved-data#saved-settings)) |

Controls are in the [Demo](Demo), [Dotio](Dotio), [i4sim](I4sim) and [Evo](Evo) guides.

## Changing this module

- **Add an application:** add its value to `Variant` (menu order), a registration in `applications()`, and its presentation library to `kinetra_sessions` in [CMakeLists.txt](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/CMakeLists.txt). Its session derives from `kinetra_lab::Session`, returns its settings overlay's request (with configurations, it passes `kinetra::LeaveAction{label, SessionRequest::configurations}` to its `SettingsOverlay`, as Demo does with SCENARIOS, so the panel's first button asks for its page), titles the window with the application's name and reports its state through `status()`. Extend `kinetra_menu` with the new name, and add its scenes to the [capture tool](Tools-capture#changing-this-module).
- **Add an application option:** add it to `Options`, parse it in `main.cpp`, and capture it in the factory. Configurations shown in the menu come from the application (as Dotio's difficulties do), not from the launcher. Evo's rows are the exception: they combine two of its settings, the habitat and the hunters, and which combinations the menu offers is the launcher's choice.

To refresh the stills, run [capture_stills.sh](Tools-capture#changing-this-module), with the names of stills to refresh only those; a new card gets its still from it, and `kinetra_menu` fails until it has one. Then capture `launcher` and `ui-launcher` again.

## Tests

| CTest | Covers | Needs |
| --- | --- | --- |
| `kinetra_menu` | Registration order and previews; the PNG reader (`png_reader_tests.cpp`) on a committed still (size, pixels) and on hand-made and broken files; still names; a still for every card that starts a configuration, one image per still, and a card for every embedded still; Demo scenarios, Dotio difficulties, a page of cards per lab and each of Evo's worlds' text, i4sim's catalog, defaults, a newcomer picking every card with the mouse at resized viewports, and a restart over one data folder that keeps CALM MODE, SOUND and Dotio's last difficulty; each lab's preview of every configuration (which play, which keep the still) writing nothing to a remembered store, and a preview's memory; with `Options::scene_files`, MY SCENES with a good and a broken scene per lab, SAVE AS FILE that never writes over a file, a saved scene listed on Demo's page at once and running (through a `SessionHost`), a page that lists the data folder anew on each opening with every configuration kept, the web page's MY SCENES without SAVE AS FILE, names that share a slug, no scene of a person in a memory store, a `--scene` file's configuration, and a scene saved in one run listed in the next; MY DATA's DATA FOLDER row, and its EXPORT and IMPORT over a fake page (a bundle brought back elsewhere, a newer one refused, a closed picker; a scene file of each lab under its `scenes/`, never written over, another format refused, a full store); with `Options::my_data`, MY DATA's row in each lab's settings panel pressed by key, its notice in the lab's place and back, closed by Enter or the gamepad's A or B, and B ending the wait for IMPORT's file; the tallest panel's height against `scale()` | Runtime build, no window |
| `kinetra_graphics` | Every application through the real launcher sessions: settings toggles, pause and resume, debug gating, the Shift+Ctrl shortcut and debug-menu rows (RUNNING, layers, ZOOM, GHOST CAMERA), the FPS row, the settings panel's SCENARIOS, DIFFICULTY, HABITATS and EXIT requests; each lab started alone (`run_alone`), whose first button or i4sim's Escape opens its own menu without ending the run, and `alone()`'s single registration; Evo's ten configurations, including the Rift's gate, tools and experience settings, the world of the release with a tribe per habitat's school on the open world's seed, the settlers as `kinetra_evo --seed 1 --settle` whatever the launcher's seed, and repeat starts from cached founders; a preview rendered through the runtime that leaves the menu's audio alone; SAVE AS FILE, then Demo's page through a `SessionHost`: the saved scene listed and running (#919) | `KINETRA_TEST_GRAPHICS`, an OpenGL context |
| `kinetra_launcher:seed-*` | A negative, too large, textual or trailing-character `--seed`, or one with a plus sign, stops `kinetra` with `Invalid seed` before a window opens | Runtime build, no window |
| `kinetra_launcher:scene-*` | `--scene` with a broken Demo file or Dotio's old balance file (`tests/data/dotio-balance.json`, of a format Demo does not read) prints its problems and exits with 2, a missing file says it could not be read, and `--scene` with `--variant` is refused | Runtime build, no window |
| `kinetra_launcher:frames-text`, `kinetra_launcher:agents-too-many` | A `--frames` that is text and an `--agents` above 300 stop `kinetra` with `Argument outside supported range` before a window opens | Runtime build, no window |
| `kinetra_launcher:habitat-*` | A `--habitat` that names no world lists them all, and `--habitat` with another `--variant` than `evo` is refused, before a window opens | Runtime build, no window |
| `kinetra_smoke:launcher*` | `kinetra` starts in the menu and with each `--variant` at seed 42, draws 120 frames and exits with 0, with `--data memory` as every smoke run; `launcher-seed` checks that `--seed 4294967295` is the printed world seed; `launcher-data-memory` that a run with `--data memory` under a fresh home folder makes no data folder there; `launcher-restart` runs it twice over one `--data` folder, and Dotio's last difficulty outlives the first run; `launcher-scene-demo` starts Demo's scene file with `--scene` and `launcher-dotio-legendary` Dotio at LEGENDARY | `KINETRA_TEST_GRAPHICS`, an OpenGL context |

```sh
ctest --preset dev -R '^kinetra_(menu|launcher):'
cmake --workflow --preset graphics
```
