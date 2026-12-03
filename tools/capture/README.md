# Media capture

`kinetra_capture` renders every screenshot and clip in [docs/media](../../docs/media/README.md) from the current code: it runs the real Demo, Dotio and i4sim sessions offscreen with a fixed seed and scripted input. It also renders the shared-UI GIFs of Kinetra's README ([Kinetra's media guide](../../external/Kinetra/docs/media/README.md)): the launcher and the overlays, played in Demo with a visible pointer. `capture_media.sh` turns the clips into looping GIFs with ffmpeg and copies everything into `docs/media`, and the shared-UI GIFs into `external/Kinetra/docs/media`. `capture_tour.sh` renders the tour video: the launcher and all three applications played by a scripted user, with a visible pointer, keycaps and captions, and `tour_thumbnail.sh` makes the README's thumbnail of it. A pull request that changes what a capture shows runs `capture_media.sh` for the captures a media guide's table names for it ([Lab's](../../docs/media/README.md#which-captures-a-change-makes-stale), [Kinetra's](../../external/Kinetra/docs/media/README.md#which-gifs-a-change-makes-stale)); the tour is rendered when the user asks for a new video.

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
tools/capture/tour_thumbnail.sh [video]       # only the thumbnail, from .docs/ or the given video
```

It does not record from a running application, and it changes nothing an application or the launcher does: it calls the same `Session::advance` and `render` the launcher calls. The one thing an application offers it is `dotio::Session::application`, through which the scripted player sees Dotio's world. It is a Linux developer tool; it builds wherever zlib is found, and the script needs bash and ffmpeg.

## Concepts

| Term | Meaning |
| --- | --- |
| Scene | One capture with a name, a kind, a window size and a script. The name is the file name in `docs/media` |
| Screenshot | A scene that writes `<scene>.png`, at 1920 × 1080; Demo's and i4sim's launcher previews at 960 × 540 |
| Launcher preview | A screenshot that the script scales down to a lab's 480 × 270 still in the launcher, by a whole factor: `demo-preview` (Doorway as its groups cross) and `i4sim-preview` (the small floor `1680x960+`, whole) at 960 × 540, and `dotio-preview` (the game at its closest zoom) at 1920 × 1080, where Dotio's HUD stays small |
| Clip | A scene that writes `<scene>/frame-0001.png` onwards, at 960 × 540; the script makes `<scene>.gif` of it |
| Gallery | The README a scene belongs to: Lab's (`docs/media`) or Kinetra's (`external/Kinetra/docs/media`). The tool writes Kinetra's scenes into the `kinetra/` subdirectory of its output |
| Tour clip | A clip that a tour plays through the launcher, with the pointer, of which a `ClipRecorder` keeps every fourth frame from the moment the script starts it: Kinetra's shared-UI clips, named `ui-*`, which go into Demo |
| Step | One `advance` of the session by 1/60 s, as one frame of a 60 Hz display, so the statistics show real rates |
| Clip frame | Four steps; clips play at 15 frames per second. Demo's Terrain clips and Dotio's gameplay clip last four seconds (60 frames), Demo's Gravity and Doorway clips eight (120), its Maze clip thirty-two (480), its Corridor and Bottleneck clips 13.6 (204), Crossing 11 (165) and Circle 9.6 (144), the Dotio debug clip, the i4sim clips and Demo's Chaos, Fleet and Swarm clips twelve (180), an i4sim showcase clip one cycle |
| Scripted player | Dotio's player in the captures. It reads the world of the running session between frames and answers with a pointer position and the fire button, because a timeline written in advance would have to know where every enemy goes |
| Menu click | A debug-menu row a script clicks, by number, with the label the row must have at that moment (`MenuClick`). `apply_menu_click` runs it on an application's rows without a window, so a test and the headless measurement can replay it |
| Busiest stretch | The twelve seconds of the captured i4sim floor in which most movers drive; the i4sim clips record them |
| Showcase cycle | One round of an i4sim showcase scene: out, pause, back and pause for a shuttle; run, pause and restart for corridor recovery. A showcase clip lasts exactly one |
| Stage | The driver of one session: steps, key presses, clicks on overlay rows, and writing frames |
| Tour | The launcher and its sessions played by a scripted user for the video: a pointer that travels, keys and buttons that go down and up, and a caption for what is shown |
| Canvas | A frame of the tour as pixels, on which the tool draws what a screen recording would show: the pointer, click rings, the keys that are down, the caption |
| Pointer path | One move of the tour's pointer: a slightly bent curve, traveled slowly at both ends, lasting longer for a longer way |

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
    Stage -->|dotio::Session::application| World
    Stage -->|FrameReader::frame| Png[png.cpp: write_png]
    Png --> Zlib[zlib]
```

*Takeaway:* the scripts know the applications' controls; the stage knows how to drive a session and save a frame; the tour clips borrow the tour's driving and drawing; the two i4sim measurements replay a scene without a window; the scripted player only reads Dotio's world; only `png.cpp` touches zlib.

The files follow the [directory layout](../../external/Kinetra/docs/conventions.md#directory-layout). At the top of `include/capture/` are what both topics use: `stage.h` (and the `png.h` it writes with) and `dotio_player.h`. `scenes/` holds the screenshot and clip scripts, the tour clips and the i4sim measurements; `tour/` holds the tour, its drawing, its pointer motion and the recorder that turns its frames into a clip. `src/` mirrors both folders.

| File | Responsibility |
| --- | --- |
| [src/main.cpp](src/main.cpp) | `kinetra_capture <output-directory> [scene...]`: one `Runtime` per scene, at the scene's size, with Kinetra's scenes in `<output-directory>/kinetra/`. `--tour <file \| -> [frame-limit]` writes the tour's raw frames, `--tour-format` prints frame size and rate |
| [include/capture/scenes/scenes.h](include/capture/scenes/scenes.h), [src/scenes/scenes.cpp](src/scenes/scenes.cpp) | `Scene`, `Gallery`, `output_subdirectory`, `scenes()`, `select_scenes()`, the script of every scene, and the menu rows the scripts click (`MenuClick`, `apply_menu_click`, `demo_motion_click`, `dotio_debug_clicks`, `i4sim_motion_clicks`) |
| [include/capture/scenes/ui_clips.h](include/capture/scenes/ui_clips.h), [src/scenes/ui_clips.cpp](src/scenes/ui_clips.cpp) | The tour clips: Kinetra's shared-UI clips `ui_launcher`, `ui_settings`, `ui_debug_menu`, `ui_inspector`, `ui_debug_layers` |
| [include/capture/dotio_player.h](include/capture/dotio_player.h), [src/dotio_player.cpp](src/dotio_player.cpp) | The scripted Dotio player: `dotio_target`, `dotio_bolt_speed`, `lead_offset`, `dotio_aim`, `dotio_recovery_in_view` |
| [include/capture/scenes/showcase.h](include/capture/scenes/showcase.h), [src/scenes/showcase.cpp](src/scenes/showcase.cpp) | `showcase_cycle_steps`: the steps of one showcase cycle, measured in a headless `FactoryController` |
| [include/capture/scenes/busy_stretch.h](include/capture/scenes/busy_stretch.h), [src/scenes/busy_stretch.cpp](src/scenes/busy_stretch.cpp) | Where the busiest stretch of the captured i4sim floor begins: `apply_menu_clicks`, `driving_movers`, `busiest_window_start` |
| [include/capture/stage.h](include/capture/stage.h), [src/stage.cpp](src/stage.cpp) | `Stage`: starting sessions as the launcher does, steps, `play_until()` a condition, the Ctrl and Shift+Ctrl shortcuts, clicks on settings and debug rows, `shot()`, `record()` |
| [include/capture/png.h](include/capture/png.h), [src/png.cpp](src/png.cpp) | `write_png`: eight-bit RGB, rows filtered "none" or "up", one zlib stream |
| [include/capture/tour/tour.h](include/capture/tour/tour.h), [src/tour/tour.cpp](src/tour/tour.cpp) | `Tour`: the launcher host and menu driven frame by frame, the verbs of the tour script (`move_to`, `click_at`, `hold`, `scroll`, `caption`, `click_row`, `step_row`, `click_setting`), and the overlays; `row_with_label` |
| [src/tour/tour_script.cpp](src/tour/tour_script.cpp) | `play_tour`: what the tour shows, one function per chapter; `demo_application` and `nearest_demo_agent`, which the shared-UI clips use too |
| [include/capture/tour/clip_recorder.h](include/capture/tour/clip_recorder.h), [src/tour/clip_recorder.cpp](src/tour/clip_recorder.cpp) | `ClipRecorder`: a tour's frames from `start()` on, every n-th as the numbered PNG files of a clip, with its `framerate` |
| [include/capture/tour/canvas.h](include/capture/tour/canvas.h), [src/tour/canvas.cpp](src/tour/canvas.cpp) | `Canvas` and its drawing: blended rectangles, bitmap text, ring, pointer, keycap, dimming |
| [include/capture/tour/pointer_path.h](include/capture/tour/pointer_path.h), [src/tour/pointer_path.cpp](src/tour/pointer_path.cpp) | `plan_pointer_path`, `PointerPath::at`, `minimum_jerk` |
| [capture_media.sh](capture_media.sh) | Runs the tool offscreen into a temporary directory, makes the GIFs, copies into `docs/media`, and Kinetra's gallery into `external/Kinetra/docs/media` |
| [capture_tour.sh](capture_tour.sh) | Pipes the tour's raw frames into ffmpeg and writes `.docs/kinetra-lab-tour.mp4`, a folder Git ignores, for YouTube, then runs `tour_thumbnail.sh` |
| [tour_thumbnail.sh](tour_thumbnail.sh) | Four frames of the tour video in a 2 × 2 mosaic with a play button: `docs/media/kinetra-lab-tour-thumbnail.png`, which the README links to the YouTube copy |
| [tests/](tests/) | Window-free tests and the graphics smoke test |

## How it works

```mermaid
sequenceDiagram
    participant Sh as capture_media.sh
    participant T as kinetra_capture
    participant St as Stage
    participant S as Session
    participant F as ffmpeg
    Sh->>T: SDL offscreen, software Mesa
    loop every scene
        T->>St: new Runtime at the scene's size
        St->>S: create as the launcher does (seed 42)
        St->>S: advance(1/60 s, SyntheticInput frame) ...
        St->>S: render, then FrameReader::frame and write_png
    end
    Sh->>F: frames to GIF (one palette, no dithering, changed rectangles only)
    Sh->>Sh: copy PNGs and GIFs into docs/media
```

*Takeaway:* every pixel comes from the applications' own drawing; the tool only chooses the input and the moment.

- **Every due tick.** `Stage` and `Tour` call `run_every_due_tick` on each session they start (`kinetra_lab::Session::run_every_due_tick()`). A session then runs every tick that its UPS owes for the scripted time, where a person's session runs at most what fits in three quarters of a frame at the wall-clock cost of its earlier ticks (`kinetra::TickBudget`). That budget differs with how busy the machine is, and before this switch it made captures of Demo and i4sim differ between runs ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-reproducible-captures)).
- **Scripts.** Demo and i4sim start in Debug Mode, so their normal scenes turn DEBUG MODE off in the settings panel. Debug scenes open the menu with Shift+Ctrl, which in Dotio also switches Debug Mode on. Demo's debug screenshot opens the MOTION section, to show the values that can be tuned. Demo's scenario clips, Gravity to Swarm, start their scenario and record from its first step; the Maze clip clicks a cell across the labyrinth in its first frame (`demo_maze_goal`) and lasts until the player has arrived. A Demo showcase whose groups turn together is recorded until the groups turn back, so its GIF loops as the scenario repeats; these lengths are measured constants in `scenes.cpp`, so a change to a layout or to the motion checks them again. Dotio's debug scenes click `dotio_debug_clicks`: INVULNERABLE, then the LAYERS section and every layer in it; PATHS opens its four parts right below it, so the rows after it are clicked in their new places.
- **Dotio's player.** `Stage::start_dotio` creates the session as the launcher's entry does and keeps its `Application` (`dotio::Session::application`). Before every clip frame `dotio_aim` picks the nearest live enemy on screen that a bolt can reach in a straight line: no wall between it and the player, the sight line the enemies' own AI uses, and no crate, because crates stop bolts. It leads that enemy by its velocity for the bolt's flight time (`lead_offset`, on Kinetra's `intercept_time`); the script puts the pointer there and holds the button for the first half of every second. Without an enemy in sight the player holds fire. The screenshots and the gameplay clip run a square through the corridors with it; a screenshot plays on after the warm-up, 20 s at most, until an enemy is in sight and a bolt is on its way.
- **The Dotio debug clip** closes the menu again, zooms out nine wheel notches and lets the player hold its ground with a sidestep every two seconds. It first waits without firing (`Stage::play_until`, 60 s at most) until `dotio_recovery_in_view` finds an enemy in Recover a fifth of the window's height inside the view: an enemy recovers only after nine shots at the player, and one that is shot at from the start dies before. Then it records twelve seconds in which the player shoots back.
- **i4sim's screenshots and clips** load `4320x2400.json` and click `i4sim_motion_clicks` in the debug menu (MOTION, PROFILE, RECIPROCAL, PLANNER, A*) before Space; the normal view turns Debug Mode off afterwards, because the menu needs it. The clips record twelve seconds at the session's 200 ticks per second with the menu closed; the debug screenshot opens LAYERS instead.
- **The aids screenshots** open LAYERS and AIDS by their labels (`Stage::click_debug_label`). `demo-aids` zooms in six notches, selects the awake agent nearest the middle of the view, waits three seconds for a whole trail and then steps until the scene records an encounter for it, a minute at most. `dotio-aids` plays the warm-up, selects the awake enemy nearest the player through the session's `Application` and turns LOCKED on there, and waits three seconds. `i4sim-aids` starts as the debug screenshot, switches every other layer and SENSING off, AIDS and ALL BODIES on, and waits three seconds.
- **Launcher previews.** `demo-preview` starts Doorway, zooms in seven wheel notches while Debug Mode lets the wheel zoom, turns STATISTICS off and waits 2.3 s, until the groups meet in the opening. `i4sim-preview` loads `1680x960+.json` with `i4sim_motion_clicks`, zooms in two notches from the session's fit before it turns DEBUG MODE and STATISTICS off, and runs to the first step of its first minute with the most movers driving, from `driving_movers`. `dotio-preview` turns DEBUG MODE on, which lets the wheel zoom, zooms in eight notches to Dotio's closest zoom of 50 pixels per unit, and plays as the `dotio` screenshot does, in a full-size window.
- **The busiest stretch.** How long this floor takes to get busy depends on the simulation, so the scenes measure it: `driving_movers` runs the same floor in a `FactoryController` with the same clicks, seed, rate and step for 150 s and counts the movers that drive after every step, and `busiest_window_start` picks the twelve seconds, starting on a whole second, with the most of them. The clips start there and the screenshots are taken halfway. `apply_menu_clicks`, which the measurement uses for the clicks, stops the tool with the row's name when the menu no longer matches them.
- **Showcase scenes.** Each loads its file from the catalog's `showcase/` directory and keeps Debug Mode and the default layers on, with the debug menu closed. Before recording, `showcase_cycle_steps` runs the same scene in a `FactoryController`, the headless half of the i4sim session, with the stage's seed, rate (`i4sim_updates_per_second`) and step, running from the load as in the session, and counts the steps until a mover sets off again after the last standstill of the cycle. The clip records that many steps, rounded down to whole clip frames, so its last frame is in the final pause and the GIF loops like the application.
- **Clicks and keys.** Every `Input` the stage and the tour hand a session comes from a `kinetra::SyntheticInput` they hold, so a key or click acts once and nothing is down that never went down ([scripted input](../../external/Kinetra/docs/engine/runtime.md#scripted-input)). A settings row's point comes from `SettingsOverlay::row_point` of a panel with the same Lab rows, and a debug-menu row's from `DebugMenu::row_point` of a menu at `SettingsOverlay::debug_menu_origin`, where the session's panel places it; neither copies the panels' layout ([rule for tests](../../external/Kinetra/docs/testing.md#rules-for-tests)). The older scenes click a row by its number, the aids screenshots by its label in the session's `debug_rows()`. The panel opens on a tap of Ctrl and the debug menu on a tap of Shift and Ctrl together, a press that is not held, which the overlay treats as complete. A clip frame's script says where the pointer is and what is down (`Stage::aim`, `hold`, `hold_button`); a key or the button that goes down acts in the frame's first step, and what is down stays down until a script changes it. Every other stage call releases what a script held first.
- **Frame pacing.** The tool switches the runtime's frame limit off: its frames go to files, so nothing has to wait for a display. It also fixes the frame time the runtime records at one 60 Hz step (`FramePacer::fix_frame_times`), so a frame-time graph reads 16.7 ms in every capture instead of the time software rendering took.
- **Frames.** The stage switches on the read-back of the Runtime's `FrameReader`, so `Runtime::end()` copies each frame before it presents it, with rows from the top as PNG stores them, in the same way offscreen and in a window ([runtime contract](../../external/Kinetra/docs/engine/runtime.md#input-and-drawing)): the launcher screenshot comes out byte-identical with SDL's offscreen driver and in an X11 window under Xvfb, and a composited desktop or Windows, where the tool renders in a real window, is not yet checked. The stage drops alpha, which is always 255, and writes the PNG. The tour copies the frame into its canvas of the window's logical size, so it needs a drawable of that size, without display scaling, and stops otherwise.
- **GIFs.** One palette per clip (`palettegen`), no dithering, because the applications draw flat colors, and only the changed rectangle per frame (`diff_mode=rectangle`). The six GIFs of the normal and debug views are about 5.0 MB together, the ten Demo scenario GIFs about 9.4 MB, the six showcase GIFs about 2.9 MB, the five shared-UI GIFs about 2.6 MB.
- **Tour clips.** Each script in `ui_clips.cpp` builds a `Tour` on the stage's window, at clip size, with a `ClipRecorder` as its frame sink, so the GIF shows the tour's pointer, click rings and keycaps, without captions. It first goes through the launcher to its Demo scenario unrecorded, by clicks on DEMO and the scenario, and checks that the scenario runs; then it starts the recorder, which keeps every fourth frame of the tour's 60 per second, the 15 of a clip. Doorway, with six agents on a calm background, keeps the launcher, settings, debug-menu and inspector GIFs small; the layers clip runs in Terrain with agents that wander by planned routes, and the player stands still, so the camera does not move. The inspector clip finds its X button through the inspector's own layout (`kinetra::inspector_area`, `InspectorView::bounds`). The launcher clip ends with SCENARIOS in Demo's settings panel and the page's LAUNCHER button, and checks that the launcher shows Demo's page with DOORWAY selected and then the application list.

### The tour video

```mermaid
sequenceDiagram
    participant Sh as capture_tour.sh
    participant Sc as tour_script.cpp
    participant T as Tour
    participant H as SessionHost / LaunchMenu
    participant F as ffmpeg
    Sh->>Sc: kinetra_capture --tour -
    loop every verb of the script
        Sc->>T: move_to, click_row("MOTION"), hold({W}, 0.8), caption(...)
        loop every 1/60 s
            T->>H: advance or menu update with the pointer, buttons and keys
            T->>H: render, then FrameReader::frame
            T->>T: draw click rings, caption, keycaps and pointer on the frame
            T->>F: raw RGB frame through the pipe
        end
    end
    F->>Sh: kinetra-lab-tour.mp4 (H.264, yuv420p, fast start)
    Sh->>F: tour_thumbnail.sh: four moments of the video
    F->>Sh: kinetra-lab-tour-thumbnail.png (2 × 2 mosaic, play button)
```

*Takeaway:* the script names what a viewer should see; the tour gives the input a person would give and draws on each frame what a screen recording would show.

- **A real launcher.** `Tour` owns the engine's `SessionHost` and `LaunchMenu`, with Lab's registrations, and drives them as `kinetra::run_launcher` does: both call `SessionHost::step()`, which advances the session and serves its request. The script opens Demo's scenario page, chooses Terrain, and later shows Dotio's difficulty page, i4sim's loadscreen, the settings panel's SCENARIOS, DIFFICULTY and BLUEPRINTS, the LAUNCHER button of those pages, and EXIT. The tour has no checks of its own and no test plays it: it only has to compile. A click that no longer finds its row stops it with the row's message, and a click that starts another session than the next chapter expects stops it with a failed cast.
- **The pointer** is the tool's: sessions only ever get a position. `plan_pointer_path` bends each move sideways by a random amount of at most 12 % of its length and times it by Fitts' law; the position follows the minimum-jerk profile, so a move starts and ends at rest. Before a click the pointer rests a moment; pauses between actions vary. Both draw from one seeded generator.
- **Moving targets.** `click_on` follows a point that moves, such as a Demo agent, and clicks when the pointer is on it. In Dotio the pointer tracks the aim point of the scripted player (`dotio_aim`) a part of the way per frame, as a hand does.
- **Rows by label.** `click_row("WANDER")` and `step_row("MAX SPEED", true, 3)` ask the session for its rows (`kinetra_lab::Session::debug_rows()`), find the label and click its place in the engine's public menu layout. A missing label stops the tour and names the rows that were there. Settings rows are found through a mirror panel with the session's rows that takes the same clicks, so an opened help section moves the rows below it in both; the tour asks it for its points (`SettingsOverlay::screen_point`) and the debug menu for its row points at `SettingsOverlay::debug_menu_origin`.
- **Overlays** are drawn on the frame after it was read back (`Canvas`): rings where a button went down, a caption at the top, a row of caps for the keys that are down or were a moment ago, the pointer, and a fade at the start and the end. The applications draw nothing of this and do not know they are filmed.
- **Frames.** 1920 × 1080 at 60 per second, about a hundred megabytes per second as raw RGB, so they go through a pipe and never to disk. The tool switches the frame limit off; rendering takes about as long as the video lasts.
- **The thumbnail.** GitHub plays a video in a README only when it is uploaded as an attachment of at most 10 MB on a free plan, and the tour is about 90 MB, so the README shows a picture that links to the YouTube copy. `tour_thumbnail.sh` takes four fixed moments of the video (`moments`: the launcher, Demo, Dotio and i4sim), scales each to 640 × 360, stacks them 2 × 2 and draws a play button in the middle with ffmpeg's `geq` filter. It checks the moments against the video's length first and replaces the PNG only when ffmpeg wrote one.

## Invariants and contracts

- **Determinism.** Same code, same pixels: seed 42, fixed steps, every due tick, software rendering. Two runs of every scene at once on a busy machine give the same files ([design, verification](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-reproducible-captures#verification)). Two renders of the whole tour give the same frames, its Dotio chapter included, and the smoke test renders the Dotio debug clip twice and requires the same frames ([Dotio captures, verification](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-reproducible-dotio-captures#verification)). Dotio's scripts react to the world instead of following a timeline, and that is reproducible: its world draws from its seed (`capture_seed`) and pushes an enemy out of its neighbors in pool order, so the world and the player's answers to it are the same on every run. A timeline would have to be written again by hand at every change to the AI; the reactive player follows it (the user's choice of 2026-11-30).
- **Input only.** A script changes a session through `kinetra::Input` alone. The scripted player reads Dotio's `Application` between frames and never writes to it.
- **One Runtime at a time.** Each scene creates and destroys its own `Runtime`; the stage releases a session before it starts the next, because Dotio's world is a singleton.
- **Names are file names.** A scene's name is its file name in its gallery's `docs/media`. Lab's clip names end in `-clip`, apart from the screenshots of the same view; Kinetra's gallery holds only clips, named `ui-*` for the part they show. Each README and media guide refers to these names.
- **The tour reads, it does not write.** Besides input, the tour only reads from a session: its debug rows and title, Demo's scenario and agents, and Dotio's world. Its captions use only characters of the engine's bitmap font.

## Changing this module

The capture script converts `demo-preview.png`, `dotio-preview.png` and `i4sim-preview.png` to 480 × 270 RGBA stills in [launcher/previews](../../launcher/previews/). If `launcher` or `ui-launcher` is requested, the script rebuilds the capture tool with CMake after refreshing the stills, then records the requested launcher scenes. For example, `tools/capture/capture_media.sh build-graphics demo-preview launcher ui-launcher` updates the Demo still and both launcher captures together. To change the still's size, change it in `EmbedPreviews.cmake`, `capture_media.sh` and the size checks of `kinetra_capture_tests` and `kinetra_menu_tests`. The capture tool links the launcher, so first scale the three old stills to the new size with ffmpeg, then build and run the script, which replaces them.

| To | Change | Test with |
| --- | --- | --- |
| Add a capture | A script function and an entry in `scenes()`; the gallery in the root README and the [media guide](../../docs/media/README.md) | Add the name to the scene-list case in `capture_tests.cpp`; run `capture_media.sh <build> <name>` and look at the result |
| Add a showcase clip | An entry in `scenes()` that calls `i4sim_showcase` with the file name, the gallery and the media guide | The scene-list case and the scene list of the cycle case in `capture_tests.cpp`; look at the first and last frames |
| Change what a capture shows | Its script in `scenes.cpp` | Run the scene and inspect the PNG or the frames |
| Change what the Dotio player does | `dotio_player.cpp` for target and aim, `dotio_shoot` and the movement functions in `scenes.cpp` for fire and steps | The player cases in `capture_tests.cpp`, which place enemies by hand in a world without walls; then look at a clip |
| Change the i4sim floor or motion settings | `i4sim_capture_blueprint` and `i4sim_motion_clicks` in `scenes.h`; the busiest stretch follows by itself | The menu-click cases; look at the clips |
| Add or change a shared-UI clip | Its script in `ui_clips.cpp`, an entry made with `ui_clip` in `scenes()`, Kinetra's README and [media guide](../../external/Kinetra/docs/media/README.md), whose table says which change makes it stale | The scene-list cases in `capture_tests.cpp`; run `capture_media.sh <build> <name>`, look at the frames, and commit the GIF on the Kinetra branch |
| Add a tour clip to Lab's gallery | Its script in `ui_clips.cpp`, an entry made with `clip` in `scenes()`, the README and the [media guide](../../docs/media/README.md) | As a shared-UI clip, with the GIF on the Lab branch |
| Show something new in the tour, or follow a renamed row | The chapter in `tour_script.cpp`; rows are named by label there | When the user asks for a new video: `capture_tour.sh` and a look at frames of every chapter and at the thumbnail. No test plays the tour |
| Show other moments in the thumbnail | `moments` in `tour_thumbnail.sh`, in seconds | Run `tour_thumbnail.sh` and look at the PNG |
| Follow a changed menu or settings layout | The rows in `scenes.h` (`demo_motion_click`, `dotio_debug_clicks`, `i4sim_motion_clicks`, `i4sim_layers_click`), or `SettingsRow` in `stage.h` | The menu cases in `capture_tests.cpp` name the row that moved; then the smoke test and a full refresh |

Pitfalls: a script clicks rows by number. The debug-menu rows are checked by tests, but the settings rows are not, and no test sees a picture, so look at every refreshed capture. A pointer left on a menu highlights a row; scripts park it in the bottom-right corner before a shot. Every capture is reproducible, Dotio's and the tour included ([media guide](../../docs/media/README.md#capture-details)).

## Tests

| Suite | Covers | Needs |
| --- | --- | --- |
| `kinetra_capture` (`kinetra_capture_tests`) | `write_png`: signature, header, CRCs and decoded pixels; invalid input; the scene list matches the files, media guide and README of each gallery, Lab's and Kinetra's; Kinetra's scenes go into their own subdirectory; `select_scenes`; `showcase_cycle_steps` holds each scene's pauses, repeats exactly and rejects a blueprint without a repeating scenario; the i4sim menu clicks find the rows they name and leave Reciprocal with plain A*; the Dotio debug clicks turn on every layer but not the ghost camera; the Demo click opens MOTION; a click on a renamed or missing row, or on one without an action, is rejected; the count of driving movers repeats exactly, and the busiest window is the one with the largest sum; the scripted player's target (walls, crates, the edge of the screen), bolt speed, lead, aim point and recovery check; the tour's canvas (blending, clipping, text, pointer, ring, keycap), pointer path (end points, forward motion, bend, duration, seed), row lookup; the clip recorder's frames from its start, every n-th, numbered from 1, and its rate; a captured Demo or Dotio session runs every tick its time owes, where one without the switch runs its tick budget's first guess, and i4sim's session takes the switch | Nothing |
| `kinetra_capture_smoke` | Runs `launcher`, `i4sim-debug-clip`, `dotio-debug-clip`, `i4sim-showcase-junction-crossing-clip` and the shared-UI clips `ui-settings` and `ui-launcher`, and checks the files, the last two in `kinetra/`; `ui-launcher` stops the tool unless Demo's SCENARIOS returns to the scenario page with DOORWAY selected. It renders `dotio-debug-clip` a second time in another process and requires every frame byte for byte, since its player reacts to the world. It does not play the tour | Graphics (`KINETRA_TEST_GRAPHICS`) |

```sh
cmake --build --preset dev --target kinetra_capture_tests && ctest --preset dev -R '^kinetra_capture'
cmake --build --preset graphics --target kinetra_capture && ctest --preset graphics -R kinetra_capture_smoke
```

## Open points

- The tour is checked only by looking at it, when the user asks for a new video (decided on 2026-11-30, [decisions](https://github.com/SMB-M87/Kinetra-Lab/pull/227)): a change to the launcher or an application can break it unnoticed, and a wrong click shows as a scene that does not match its caption. A missing row stops it.
- The thumbnail's moments are fixed times. When a tour change moves a chapter, a tile can show another scene than intended; only a look at the thumbnail catches that.
- The clip and screenshot scripts click rows by number, unlike the tour. Tests check the debug-menu clicks against the applications' own rows, and the i4sim clicks are checked again at capture time; the settings rows still follow `kinetra_lab::settings_rows` by hand.
- The two i4sim measurements repeat the session's frame order (`begin_frame`, `suspend`, `handle_input`) by hand. A helper in the i4sim logic that runs one session frame would serve both.
