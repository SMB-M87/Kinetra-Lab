# Media capture

`kinetra_capture` renders the Demo, Dotio and i4sim screenshots and clips from real sessions offscreen with a fixed seed and scripted input. It also renders the launcher's pages and stills, Evo's among them, the shared UI GIFs in Kinetra's README and, with its own scripts, the footage of a version's video. Evo records its own clips. The general tour video goes ([#1005](https://github.com/SMB-M87/Kinetra-Lab/issues/1005)); this page no longer describes it. The media guides list which captures to refresh on request. [Lab media guide](Media) · [Kinetra media guide](https://github.com/SMB-M87/Kinetra/wiki/Engine-media)

## Table of contents

- [Purpose and scope](#purpose-and-scope)
- [Concepts](#concepts)
- [Structure](#structure)
- [How it works](#how-it-works)
- [Invariants and contracts](#invariants-and-contracts)
- [Changing this module](#changing-this-module)
- [Tests](#tests)
- [Open points](#open-points)

[Media guide](Media) · [Project overview](Project-overview) · [Documentation index](Home)

## Purpose and scope

The gallery used to be hand-made window captures from different days, with seeds and options nobody recorded. This tool makes a refresh one command and the same pixels every run:

```sh
cmake --preset graphics
cmake --build --preset graphics --target kinetra_capture
tools/capture/capture_media.sh                # all scenes, into docs/media and external/Kinetra/docs/media
tools/capture/capture_media.sh build-graphics dotio dotio-clip   # only these
tools/capture/capture_stills.sh               # the launcher's card stills, into launcher/previews
tools/capture/setup_voice.sh                  # once: the voice (model and package) of a version's video into .docs/voice
tools/capture/capture_tour.sh --version v0.2.0 # a version's video, with its voice and upload texts into .docs/
```

It changes nothing an application or the launcher does: it calls the same `Session::advance` and `render` the launcher calls, and reads Dotio's world through `dotio::Session::application` for its scripted player. It is a Linux developer tool; it needs zlib, and the scripts bash and ffmpeg. A version's video needs Python 3 and ffmpeg, and its voice one run of `setup_voice.sh`: a Python environment with the `kokoro-onnx` package and the Kokoro model (Apache-2.0, some 500 MB, checked by SHA-256) in the ignored `.docs/voice`, never in Git; it needs bash, `python3` with venv, curl and sha256sum, and access to pypi.org and github.com.

## Concepts

| Term | Meaning |
| --- | --- |
| Scene | One capture with a name (its file name in `docs/media`), a kind, a window size and a script |
| Screenshot, clip | A scene that writes `<scene>.png` (1920 × 1080), or numbered frames at 960 × 540 that the script turns into `<scene>.gif` |
| Launcher still | A card's 480 × 270 picture in the launcher: `kinetra_capture --stills` (`stills.h`) starts the card's configuration at seed 42, runs it a few seconds and keeps the middle of the frame, where no UI of the lab sits, at half size; `capture_stills.sh` writes them into [launcher/previews](https://github.com/SMB-M87/Kinetra-Lab/tree/main/launcher/previews) |
| Gallery | Lab's `docs/media` or Kinetra's `external/Kinetra/docs/media`; Kinetra's scenes go into the `kinetra/` subdirectory of the output. A third, *shorts*, has no folder: its clips (`short-*-clip`, `scenes/shorts.h`) are only for the [shorts](Tools-capture-shorts), rendered by name and never by `capture_media.sh`. A fourth, *study*, has no folder in the output either: its screenshots (`study-*`) are the frames of Evo's [UI study](Evo-docs-ui-study), stored next to it in `labs/evo/docs/ui-study/` and also rendered only by name. A fifth, *style*, has no folder either: its screenshot `style-calm` (`scenes/style.h`) draws one screen of Kinetra's UI kit in the Calm look, the user's pick from three mockups (#701, #745), its clips `demo-explain-clip`, `i4sim-explain-clip` and `dotio-explain-clip` show explain mode in Demo's Doorway, on i4sim's 3840x2400 floor and in a Dotio game for the release video, its clip `dotio-end-screen-clip` a Dotio round's end, from the last arrow through the slow-down to the end screen, for the same video (#476), and its screenshots `evo-explain-brain` the card of Evo's brain panel on a followed grazer and `evo-explain-camp` the card of a camp in Evo's open world, the oldest, brought into view (#643), and the mockup `dotio-enemy-states`, Dotio's five enemy states in their palette alone, with a glyph and with an outline pattern (#501), and the mockups of a look per lab (#482): `lab-accents-a`, `-b` and `-c`, Calm with each lab's accent in three sets (the user picked B), and `lab-extras`, Dotio in the pixel font and i4sim tight, and the mockups of the launcher as cards (#937, `scenes/launcher_cards.h`), `launcher-cards-a-labs` to `launcher-cards-c-demo`: three layouts, each as the first page and Demo's page, all rendered only by name |
| Step, clip frame | One `advance` by 1/60 s, as one frame of a 60 Hz display; a clip frame is four steps, so clips play at 15 frames per second |
| Stage | The driver of one session: steps, keys, clicks on overlay rows, frames written |
| Scripted player | Dotio's player in the captures: it reads the running world between frames and answers with a pointer and the fire button |
| Menu click | A debug-menu or settings row a script clicks by its label, found among the rows the session lists at that moment (`kinetra_lab::debug_row_point`, `kinetra_lab::settings_row`) |
| Tour clip | A clip that a scripted user plays through the launcher to a Demo scenario, recorded by a `ClipRecorder` as Kinetra's `ui-*` clips are; it borrows the pointer, keycaps and captions of `Tour`, the code the general tour video used and that goes with it (#1005) |

## Structure

```mermaid
flowchart LR
    Main[main.cpp: CLI] --> Scenes[scenes.cpp: scene list and scripts]
    Scenes --> Stage[stage.cpp: Stage]
    Scenes --> Ui[ui_clips.cpp: tour clips]
    Scenes --> Player[dotio_player.cpp: target and aim]
    Ui -->|drives| Tour[Tour, with a ClipRecorder as its sink]
    Player -->|reads| World[Dotio Application and World]
    Stage -->|launcher::applications, create_session| Sessions[kinetra_sessions: Demo, Dotio, i4sim, Evo]
    Stage -->|Runtime::reader| Png[png.cpp: write_png]
    Png --> Zlib[zlib]
```

*Takeaway:* the scripts know the applications' controls; the stage drives a session and saves a frame; the tour clips borrow the tour's driving and drawing; the scripted player only reads; only `png.cpp` touches zlib.

```mermaid
flowchart LR
    Scenes[scenes.cpp: i4sim scenes] --> Showcase[showcase.cpp: cycle length]
    Scenes --> Busy[busy_stretch.cpp: busiest stretch]
    Showcase -->|headless| Controller[i4sim FactoryController]
    Busy -->|headless| Controller
```

*Takeaway:* the two i4sim measurements replay a scene without a window, in the same controller the application uses, and only choose when the stage records.

`include/capture/` holds what the scenes use (`stage.h`, `png.h`, `dotio_player.h`), and `stills.h` the launcher's stills; `scenes/` the scene scripts, the tour clips and the i4sim measurements; `tour/` the pointer paths, canvas, narration and clip recorder that the tour clips and the version videos' footage still use; `src/` mirrors them. `capture_media.sh` runs the tool into a temporary directory, makes the GIFs and copies both galleries; `capture_tour.sh` and `setup_voice.sh` make a version's video; `tour_thumbnail.sh` makes `docs/media/kinetra-lab-tour-thumbnail.png`, the picture the README links to the video.

## How it works

`kinetra_capture [--color-vision <protan|deutan|tritan>] <output-directory> [scene...]` creates one `Runtime` per scene at the scene's size, with SDL offscreen and software Mesa; the stage creates the session as the launcher does (seed 42), steps it with scripted input, and after `render` writes the frame that `Runtime::reader()` read back. Every pixel comes from the applications' own drawing; the tool only chooses the input and the moment.

- **Every due tick.** The stage and the tour clips call `run_every_due_tick` on each session, so it runs every tick its UPS owes for the scripted time. A person's session runs only what fits in its tick budget, which depends on how busy the machine is and made captures differ between runs ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-reproducible-captures)).
- **Frame pacing.** The tool switches the frame limit off and fixes the recorded frame time at one 60 Hz step (`runtime.pacer().fix_frame_times`), so a frame-time graph reads 16.7 ms in every capture.
- **Input.** Every `Input` comes from a `kinetra::SyntheticInput`, so a key or click acts once and nothing is down that never went down.
- **Rows by label.** Rows are clicked by label: the stage and the tour clips find a debug-menu row in the session's `debug_rows()` and a settings row in `kinetra_lab::settings_rows`, and take its point from the panel itself (`kinetra_lab::debug_row_point` over `DebugMenu::row_point` at `SettingsOverlay::debug_menu_origin`, `SettingsOverlay::row_point`), never from a copied layout ([rule for tests](https://github.com/SMB-M87/Kinetra/wiki/Tools-testing#rules-for-tests)).
- **A missing row**, a label not found or a row below the window's edge, stops the scene and names the rows that were there.
- **The pointer** is parked in a corner before a shot, so no row is highlighted.
- **Color vision.** With `--color-vision`, every picture the stage writes passes through Kinetra's `simulate` (`simulate_vision` in `png.h`) before it is saved, so a scene shows what a protan, deutan or tritan sees (#501): the whole frame, background and neighbors included, for review and the release video. Normal vision needs no option.
- **Scripts.** Normal scenes turn Debug Mode off; debug scenes open the menu with Shift+Ctrl. Demo's showcase clips last until their groups turn back, so the GIF loops as the scenario repeats; these lengths are measured constants in `scenes.cpp`. The Demo scenario clips run from their start: Gravity until its shapes rest (8 s), Maze until the player has walked the route to its goal (32 s); a scenario whose groups turn together lasts its first leg and the pause (Doorway 8 s, Corridor 13.6 s, Crossing 11 s, Circle 9.6 s, Bottleneck 13.6 s); Chaos, Fleet and Swarm run 12 s, as Fleet's formations meet once and Swarm's lure crosses its pillar.
- **Dotio's player.** Before every clip frame `dotio_aim` picks the nearest live enemy on screen that a bolt can reach in a straight line (no wall, no crate), leads it by its velocity for the bolt's flight time (Kinetra's `intercept_time`), and holds fire for the first half of every second. It reacts to the world instead of following a timeline, because a timeline would have to be rewritten at every AI change. The debug clip first waits until `dotio_recovery_in_view` finds a recovering enemy, which needs the player to hold fire at first.
- **i4sim.** The screenshots and clips load `4320x2400.json` and click Reciprocal with plain A* (`i4sim_motion_clicks`). They record the floor's **busiest stretch**: `driving_movers` replays the floor headless in a `FactoryController` (`run_frame`, the session's frame without panels) for 150 s, and `busiest_window_start` picks the twelve seconds with most movers driving. Each **showcase clip** records exactly one cycle, which `showcase_cycle_steps` measures the same way, so the GIF loops like the application.
- **Aids screenshots** open LAYERS and AIDS (`Stage::click_debug_label`), select a body and wait for a full trail and an encounter.
- **The Dotio end screen** (`dotio-end-screen-clip`, #476): the player walks its square and shoots as in `dotio-clip` with one arrow's worth of health left (an arrow takes 10), set with the wait at death before the first frame so the [killcam](Dotio#the-killcam)'s proof holds (#1116), until an arrow ends the round in `AfterDeath::wait`. The run is played once to find the death, then again from the start to record, which the seed and the script make alike; the clip starts `dotio_end_lead_seconds` before the death and shows 1.3 s of slow-down and freeze, the fade and the card with the killcam looping in it.
- **GIFs.** One palette per clip, no dithering (the applications draw flat colors), and only the changed rectangle per frame.
- **Tour clips** (`ui_clips.cpp`) build a `Tour` at clip size with a `ClipRecorder` as its frame sink: they go through the launcher to a Demo scenario unrecorded, check that it runs, then keep every fourth frame. Doorway's calm background keeps them small.
- **Launcher stills.** `--stills` takes each lab's framing from `framing()` in `src/stills.cpp`: at 20 s on the capture seed LEGENDARY's player has just died and starts again where HARD's does, so the two stills were the same frame, and at 14 s two enemies close in (#941).

### The tour video

The general tour video (the section keeps its name for the links that point here), a scripted walk through the launcher and its four labs with a voice, goes with its workflow (#1005); its script, narration, transcript, title and description tools are not described here. What stays is the video of a version.

- **A version's video.** From `v0.2.0` on, a version has a video of only what is new, told by Kinetra (#487). `capture_tour.sh --version v0.2.0` renders it with [its own pipeline](Tools-capture-releases-v0_2_0): Evo films itself with a directed camera, and an edit adds labels that follow the creatures, chapter cards, the voice and music. The shots of `v0.3.0` so far are in [releases/v0_3_0](Tools-capture-releases-v0_3_0), filmed with the same director; `tests/test_release_shots.py` holds every version's shots to what the director reads and what `kinetra_evo` accepts.
- **Shorts.** Vertical videos of 20 to 60 seconds for X and YouTube Shorts, one idea each, are made [from the same parts](Tools-capture-shorts): the v0.2.0 director films Evo upright, and an edit adds burned-in captions, labels from the telemetry and checks of every claim. Each version has its own; the *Shorts* workflow attaches them to the version's draft *Video vX.Y.Z*, beside the version's video.
- **Publishing.** The [*Tour* workflow](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/tour.yml) builds the tool, sets the voice up and runs `capture_tour.sh` on a runner, then attaches the video, its texts and its thumbnail to the version's draft release *Video vX.Y.Z*, which only people with push access see: for a run by hand, the preview to approve; for a tag, unless the draft already holds the video of the tagged commit ([versions](Tools-release#versions)). The public release holds no video, and nothing uploads to YouTube: the user does that from the download.
- **The thumbnail.** GitHub plays a README video only up to 10 MB, so the README links a picture to the YouTube copy: `tour_thumbnail.sh` takes four fixed moments (`moments`), stacks them 2 × 2 and draws a play button. Alone, it refreshes only the thumbnail, from a video in `.docs/` or one passed as its first argument. Its default output, `docs/media/kinetra-lab-tour-thumbnail.png`, gets the version's name (`kinetra-lab-<version>-thumbnail.png`) in the pull request that adds the video to the README, so every video keeps its own picture ([media guide](Media#files)).
- **A local render** is for looking at the video while changing it; a video for publishing comes from the workflow, whose release a phone can download too. It needs ffmpeg with libx264 and Python 3, and writes into `.docs/`, a folder Git ignores: the MP4 (H.264 with `yuv420p` and MP4 fast start, the voice as AAC) and the upload texts. `--version v0.1.0` names the release in the title and the description.
- **Not in Git.** The video goes to YouTube, not into the repository, where every render would stay in the history of each clone (the user's decision of 2026-11-23; `.gitignore` keeps `*.mp4` out). Two renders give the same frames, Dotio's chapter included ([Dotio captures](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-reproducible-dotio-captures#verification)).
- **Before the upload**, look at frames from every chapter and listen to it: a click that went wrong shows as a scene that does not match its caption or its voice. Look at the thumbnail too: its four moments are fixed times, so a changed chapter can move another scene into a tile. The user uploads the video by hand when they ask for a new one, from the workflow's release; YouTube makes its chapters from the list in the description. Then the README's row of videos gets the new one ([step 7 of a version](Tools-release#versions)).

## Invariants and contracts

- **Determinism.** Same code, same pixels: seed 42, fixed steps, every due tick, software rendering. Two runs of every scene on a busy machine give the same files ([verification](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-reproducible-captures#verification), [Dotio](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-reproducible-dotio-captures#verification)). Dotio's reactive player is reproducible because its world draws from its seed (`capture_seed`) and orders separation by pool slot.
- **Input only.** A script changes a session through `kinetra::Input` alone; the scripted player and the tour clips only read.
- **One Runtime at a time.** Each scene creates and destroys its own `Runtime`, and a session is released before the next starts, because Dotio's world is a singleton.
- **Names are file names.** A scene's name is its file name in its gallery; Lab's clip names end in `-clip`, Kinetra's are `ui-*`, the shorts' `short-*-clip`, in pairs `-on-clip` and `-off-clip` that click as many debug-menu rows. Each README and media guide refers to these names, which a test checks.

## Changing this module

`capture_stills.sh` renders the launcher's stills into [launcher/previews](https://github.com/SMB-M87/Kinetra-Lab/tree/main/launcher/previews), every card's or the named ones (`capture_stills.sh build-graphics demo-gravity`), and rebuilds the tool, so `capture_media.sh build-graphics launcher ui-launcher` then records the launcher with them. A new card gets its still from the next run, and `kinetra_menu_tests` fails until it has one; a lab's framing (how large a window, the camera's scale, how many seconds) is `framing()` in `src/stills.cpp`. A new still size changes `stills.h` and the size checks of `kinetra_menu_tests`.

| To | Change | Test with |
| --- | --- | --- |
| Add a capture | A script and an entry in `scenes()` (`ui_clip` or `clip` for a tour clip); the gallery's README and media guide | The scene-list case in `capture_tests.cpp`; run `capture_media.sh <build> <name>` and look at the result |
| Add a showcase clip | An entry that calls `i4sim_showcase` with the file name | The scene-list and cycle cases; look at the first and last frames |
| Change what a capture or the Dotio player does | Its script in `scenes.cpp`, or `dotio_player.cpp` | The player cases, which place enemies by hand; then look at a clip |
| Change the i4sim floor or settings | `i4sim_capture_blueprint` and `i4sim_motion_clicks`; the busiest stretch follows | The menu-click cases |
| Follow a renamed menu or settings row | Its label in `scenes.h` or in the script | The menu cases name the label and list the rows; then the smoke test and a full refresh |
| Change the thumbnail | `moments` in `tour_thumbnail.sh` | A look at the picture; `capture_tour.sh` only when the user asks for a video |

Pitfall: no test sees a picture, so look at every refreshed capture before committing it.

## Tests

| Suite | Covers | Needs |
| --- | --- | --- |
| `kinetra_capture` (`kinetra_capture_tests`) | `write_png`, and the launcher's `read_png` reading back what it writes, zlib's stored, fixed and dynamic blocks at every level; the cards of `--stills`, each with a committed still, and an unknown still refused; the scene list against each gallery's files, media guide and README, and the UI study's against its page and frames; the i4sim measurements; the menu clicks against the applications' own rows; the scripted player; the tour's canvas, pointer paths and row lookup, the narration's slots and the clip recorder; `capture_options()`, whose run keeps a `MemoryStore`; every due tick | Nothing |
| `kinetra_capture_tour_tools` (`tests/test_tour_tools.py`, `tests/test_release_shots.py`) | The upload texts and the voice tool with a stand-in voice (timestamps, the chapter list, refused transcripts, each line at its second, a line spoken faster or refused, the track's length and WAV format), until #1005 takes them out. Every version's shots (`releases/*/shoot.sh`): keys and follow modes the director reads, options `kinetra_evo` knows, worlds that are stored before they are loaded; v0.3.0's stream is slow motion in a world of bodies | Python 3; no voice model |
| `kinetra_capture_release_stream`, `kinetra_capture_release_energy` (label `release-shot`) | v0.3.0's stream grown with `kinetra_evo`: its first frame shows five creatures or more moving past the rock it looks at. The energy shot's world grown to the minute that turns over in it, with light taken, meals and catches. They follow the founders' schools and test a choice of scene, not code, so no CI run has them: the release shoot runs them first ([v0.3.0](Tools-capture-releases-v0_3_0#change-it)), and so does a scene picked again | Python 3, `kinetra_evo` |
| `kinetra_capture_arguments` | The executable's tour arguments: an unknown part, a frame limit of 0 or of text, and an option without its value each end with their message, before a window opens | Nothing |
| `kinetra_capture_smoke` | Renders `launcher`, `i4sim-debug-clip`, `dotio-debug-clip`, a showcase clip, `ui-settings` and `ui-launcher` and checks the files; renders `dotio-debug-clip` twice and requires the same frames. It does not play a tour | Graphics |
| `kinetra_capture_flash` (`kinetra_capture_flash_tests`) | The flash check of calm mode (SMB-M87/Kinetra-Lab#501): Demo, Dotio, i4sim (on its captured blueprint) and Evo, started through the stage with CALM MODE clicked on, draw their first three seconds with the Runtime's theme in calm motion and with no more than `kinetra::calm_flashes_per_second` flashes in any second; a flash is a rise and a fall of the frame's mean luminance by more than a tenth. The counting itself on made-up frames | Graphics (`graphics` preset; headless works) |

```sh
cmake --build --preset dev --target kinetra_capture_tests && ctest --preset dev-fast -R '^kinetra_capture'
cmake --build --preset dev --target kinetra_evo && ctest --preset dev -L release-shot
cmake --build --preset graphics --target kinetra_capture && ctest --preset graphics -R kinetra_capture_smoke
```

## Open points
- A version's video is checked only by looking at it, when the user asks for one ([decisions](https://github.com/SMB-M87/Kinetra-Lab/pull/227)); a change can break it unnoticed, and the thumbnail's fixed moments can drift onto another scene.
- Whether voice and picture agree is checked by ear and eye: the tools prove that a line fits its time, not that it describes what shows.
- The general tour's code, tests and workflow are still in the repository until #1005; then the tour clips need `Tour`'s pointer and overlays kept or moved.
