# Media capture

`kinetra_capture` renders every screenshot and clip in [docs/media](../../docs/media/README.md) from the current code: it runs the real Demo, Dotio and i4sim sessions offscreen with a fixed seed and scripted input. It also renders the shared-UI GIFs of Kinetra's README ([Kinetra's media guide](../../external/Kinetra/docs/media/README.md)), played in Demo with a visible pointer, and the tour video of the launcher and all three applications. A pull request that changes what a capture shows refreshes the captures that a media guide's table names for it ([Lab's](../../docs/media/README.md#which-captures-a-change-makes-stale), [Kinetra's](../../external/Kinetra/docs/media/README.md#which-gifs-a-change-makes-stale)); the tour is rendered only when the user asks for a new video.

## Table of contents

- [Purpose and scope](#purpose-and-scope)
- [Concepts](#concepts)
- [Structure](#structure)
- [How it works](#how-it-works)
- [Invariants and contracts](#invariants-and-contracts)
- [Changing this module](#changing-this-module)
- [Tests](#tests)
- [Open points](#open-points)

[Media guide](../../docs/media/README.md) · [Project overview](../../README.md) · [Documentation index](../../docs/README.md)

## Purpose and scope

The gallery used to be hand-made window captures from different days, with seeds and options nobody recorded. This tool makes a refresh one command and the same pixels every run:

```sh
cmake --preset graphics
cmake --build --preset graphics --target kinetra_capture
tools/capture/capture_media.sh                # all scenes, into docs/media and external/Kinetra/docs/media
tools/capture/capture_media.sh build-graphics dotio dotio-clip   # only these
tools/capture/capture_tour.sh                 # the tour video into .docs/, its thumbnail into docs/media
tools/capture/tour_thumbnail.sh [video]       # only the thumbnail
```

It changes nothing an application or the launcher does: it calls the same `Session::advance` and `render` the launcher calls, and reads Dotio's world through `dotio::Session::application` for its scripted player. It is a Linux developer tool; it needs zlib, and the scripts bash and ffmpeg.

## Concepts

| Term | Meaning |
| --- | --- |
| Scene | One capture with a name (its file name in `docs/media`), a kind, a window size and a script |
| Screenshot, clip | A scene that writes `<scene>.png` (1920 × 1080, launcher previews 960 × 540), or numbered frames at 960 × 540 that the script turns into `<scene>.gif` |
| Launcher preview | A screenshot the script scales by a whole factor to a lab's 480 × 270 still in the launcher |
| Gallery | Lab's `docs/media` or Kinetra's `external/Kinetra/docs/media`; Kinetra's scenes go into the `kinetra/` subdirectory of the output |
| Step, clip frame | One `advance` by 1/60 s, as one frame of a 60 Hz display; a clip frame is four steps, so clips play at 15 frames per second |
| Stage | The driver of one session: steps, keys, clicks on overlay rows, frames written |
| Scripted player | Dotio's player in the captures: it reads the running world between frames and answers with a pointer and the fire button |
| Menu click | A debug-menu or settings row a script clicks by its label, found among the rows the session lists at that moment (`kinetra_lab::debug_row_point`, `kinetra_lab::settings_row`) |
| Tour, tour clip | The launcher and its sessions played by a scripted user, with pointer, keycaps and captions; a tour clip is part of it recorded by a `ClipRecorder`, as Kinetra's `ui-*` clips are |

## Structure

```mermaid
flowchart LR
    Main[main.cpp: CLI] --> Scenes[scenes.cpp: scene list and scripts]
    Scenes --> Stage[stage.cpp: Stage]
    Scenes --> Showcase[showcase.cpp: cycle length]
    Scenes --> Busy[busy_stretch.cpp: busiest stretch]
    Scenes --> Player[dotio_player.cpp: target and aim]
    Scenes --> Ui[ui_clips.cpp: tour clips]
    Ui --> Tour[Tour, with a ClipRecorder as its sink]
    Showcase -->|headless| Controller[i4sim FactoryController]
    Busy -->|headless| Controller
    Player -->|reads| World[Dotio Application and World]
    Stage -->|launcher::applications, create_session| Sessions[kinetra_sessions: Demo, Dotio, i4sim]
    Stage -->|Runtime::reader| Png[png.cpp: write_png]
    Png --> Zlib[zlib]
```

*Takeaway:* the scripts know the applications' controls; the stage drives a session and saves a frame; the tour clips borrow the tour's driving and drawing; the two i4sim measurements replay a scene without a window; the scripted player only reads; only `png.cpp` touches zlib.

`include/capture/` holds what both topics use (`stage.h`, `png.h`, `dotio_player.h`); `scenes/` the scene scripts, the tour clips and the i4sim measurements; `tour/` the tour, its canvas, pointer paths and clip recorder; `src/` mirrors them. `capture_media.sh` runs the tool into a temporary directory, makes the GIFs and copies both galleries; `capture_tour.sh` pipes the tour into ffmpeg and writes `.docs/kinetra-lab-tour.mp4`, which Git ignores; `tour_thumbnail.sh` makes `docs/media/kinetra-lab-tour-thumbnail.png`.

## How it works

`kinetra_capture <output-directory> [scene...]` creates one `Runtime` per scene at the scene's size, with SDL offscreen and software Mesa; the stage creates the session as the launcher does (seed 42), steps it with scripted input, and after `render` writes the frame that `Runtime::reader()` read back. Every pixel comes from the applications' own drawing; the tool only chooses the input and the moment.

- **Every due tick.** The stage and tour call `run_every_due_tick` on each session, so it runs every tick its UPS owes for the scripted time. A person's session runs only what fits in its tick budget, which depends on how busy the machine is and made captures differ between runs ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-reproducible-captures)).
- **Frame pacing.** The tool switches the frame limit off and fixes the recorded frame time at one 60 Hz step (`runtime.pacer().fix_frame_times`), so a frame-time graph reads 16.7 ms in every capture.
- **Input.** Every `Input` comes from a `kinetra::SyntheticInput`, so a key or click acts once and nothing is down that never went down. Rows are clicked by label: the stage and the tour find a debug-menu row in the session's `debug_rows()` and a settings row in `kinetra_lab::settings_rows`, and take its point from the panel itself (`kinetra_lab::debug_row_point` over `DebugMenu::row_point` at `SettingsOverlay::debug_menu_origin`, `SettingsOverlay::row_point`), never from a copied layout ([rule for tests](../../external/Kinetra/docs/testing.md#rules-for-tests)). A missing label, or a row below the window's edge, stops the scene and names the rows that were there. Scripts park the pointer in a corner before a shot, so no row is highlighted.
- **Scripts.** Normal scenes turn Debug Mode off; debug scenes open the menu with Shift+Ctrl. Demo's showcase clips last until their groups turn back, so the GIF loops as the scenario repeats; these lengths are measured constants in `scenes.cpp`.
- **Dotio's player.** Before every clip frame `dotio_aim` picks the nearest live enemy on screen that a bolt can reach in a straight line (no wall, no crate), leads it by its velocity for the bolt's flight time (Kinetra's `intercept_time`), and holds fire for the first half of every second. It reacts to the world instead of following a timeline, because a timeline would have to be rewritten at every AI change. The debug clip first waits until `dotio_recovery_in_view` finds a recovering enemy, which needs the player to hold fire at first.
- **i4sim.** The screenshots and clips load `4320x2400.json` and click Reciprocal with plain A* (`i4sim_motion_clicks`). They record the floor's **busiest stretch**: `driving_movers` replays the floor headless in a `FactoryController` for 150 s, and `busiest_window_start` picks the twelve seconds with most movers driving. Each **showcase clip** records exactly one cycle, which `showcase_cycle_steps` measures the same way, so the GIF loops like the application.
- **Aids screenshots** open LAYERS and AIDS (`Stage::click_debug_label`), select a body and wait for a full trail and an encounter.
- **GIFs.** One palette per clip, no dithering (the applications draw flat colors), and only the changed rectangle per frame.
- **Tour clips** (`ui_clips.cpp`) build a `Tour` at clip size with a `ClipRecorder` as its frame sink: they go through the launcher to a Demo scenario unrecorded, check that it runs, then keep every fourth frame. Doorway's calm background keeps them small.

### The tour video

`Tour` owns the engine's `SessionHost` and `LaunchMenu` with Lab's registrations and drives them as `kinetra::run_launcher` does; `tour_script.cpp` (`play_tour`) is one function per chapter. It shows every application, the settings panel's SCENARIOS, DIFFICULTY and BLUEPRINTS, and EXIT.

- **The pointer** is the tool's: sessions only get a position. `plan_pointer_path` bends each move by a seeded amount and times it by Fitts' law along a minimum-jerk profile, so a move starts and ends at rest. `click_on` follows a moving target; in Dotio the pointer tracks the scripted player's aim as a hand does.
- **Rows by label.** `click_row("WANDER")` and `step_row` find the label in the session's `debug_rows()`, as the stage does; a missing label stops the tour and names the rows that were there.
- **Overlays** (click rings, caption, keycaps, pointer, fades) are drawn on the read-back frame on a `Canvas`; the applications draw nothing of this.
- **Frames** are 1920 × 1080 at 60 per second, about 100 MB/s of raw RGB, so they go through a pipe to ffmpeg, never to disk.
- **The thumbnail.** GitHub plays a README video only up to 10 MB and the tour is about 90 MB, so the README links a picture to the YouTube copy: `tour_thumbnail.sh` takes four fixed moments (`moments`), stacks them 2 × 2 and draws a play button.

## Invariants and contracts

- **Determinism.** Same code, same pixels: seed 42, fixed steps, every due tick, software rendering. Two runs of every scene on a busy machine give the same files, and two renders of the tour the same frames ([verification](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-reproducible-captures#verification), [Dotio](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-reproducible-dotio-captures#verification)). Dotio's reactive player is reproducible because its world draws from its seed (`capture_seed`) and orders separation by pool slot.
- **Input only.** A script changes a session through `kinetra::Input` alone; the scripted player and the tour only read.
- **One Runtime at a time.** Each scene creates and destroys its own `Runtime`, and a session is released before the next starts, because Dotio's world is a singleton.
- **Names are file names.** A scene's name is its file name in its gallery; Lab's clip names end in `-clip`, Kinetra's are `ui-*`. Each README and media guide refers to these names, which a test checks.
- **Captions** use only characters of the engine's bitmap font.

## Changing this module

The script converts the three `*-preview.png` screenshots to the 480 × 270 stills in [launcher/previews](../../launcher/previews/); with `launcher` or `ui-launcher` requested, it rebuilds the tool after refreshing the stills, so `capture_media.sh build-graphics demo-preview launcher ui-launcher` updates a still and both launcher captures together. A new still size changes `EmbedPreviews.cmake`, `capture_media.sh` and the size checks of `kinetra_capture_tests` and `kinetra_menu_tests`.

| To | Change | Test with |
| --- | --- | --- |
| Add a capture | A script and an entry in `scenes()` (`ui_clip` or `clip` for a tour clip); the gallery's README and media guide | The scene-list case in `capture_tests.cpp`; run `capture_media.sh <build> <name>` and look at the result |
| Add a showcase clip | An entry that calls `i4sim_showcase` with the file name | The scene-list and cycle cases; look at the first and last frames |
| Change what a capture or the Dotio player does | Its script in `scenes.cpp`, or `dotio_player.cpp` | The player cases, which place enemies by hand; then look at a clip |
| Change the i4sim floor or settings | `i4sim_capture_blueprint` and `i4sim_motion_clicks`; the busiest stretch follows | The menu-click cases |
| Follow a renamed menu or settings row | Its label in `scenes.h` or in the script | The menu cases name the label and list the rows; then the smoke test and a full refresh |
| Change the tour or its thumbnail | Its chapter in `tour_script.cpp`, or `moments` in `tour_thumbnail.sh` | Only when the user asks for a video: `capture_tour.sh`, and a look at every chapter and the thumbnail |

Pitfall: no test sees a picture, so look at every refreshed capture before committing it.

## Tests

| Suite | Covers | Needs |
| --- | --- | --- |
| `kinetra_capture` (`kinetra_capture_tests`) | `write_png`; the scene list against each gallery's files, media guide and README; the i4sim measurements; the menu clicks against the applications' own rows; the scripted player; the tour's canvas, pointer paths and row lookup; the clip recorder; every due tick | Nothing |
| `kinetra_capture_smoke` | Renders `launcher`, `i4sim-debug-clip`, `dotio-debug-clip`, a showcase clip, `ui-settings` and `ui-launcher` and checks the files; renders `dotio-debug-clip` twice and requires the same frames. It does not play the tour | Graphics |

```sh
cmake --build --preset dev --target kinetra_capture_tests && ctest --preset dev -R '^kinetra_capture'
cmake --build --preset graphics --target kinetra_capture && ctest --preset graphics -R kinetra_capture_smoke
```

## Open points

- The tour is checked only by looking at it, when the user asks for a video ([decisions](https://github.com/SMB-M87/Kinetra-Lab/pull/227)); a change can break it unnoticed, and the thumbnail's fixed moments can drift onto another scene.
- The two i4sim measurements repeat the session's frame order (`begin_frame`, `suspend`, `handle_input`) by hand; a helper in i4sim's logic that runs one frame would serve both.
