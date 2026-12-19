# Media capture

`kinetra_capture` renders the Demo, Dotio and i4sim screenshots and clips from real sessions offscreen with a fixed seed and scripted input. It also renders the launcher's pages and stills, Evo's among them, the shared UI GIFs in Kinetra's README and the tour video of the launcher and its four labs. Evo records its own clips. The media guides list which captures to refresh on request. [Lab media guide](Media) · [Kinetra media guide](https://github.com/SMB-M87/Kinetra/wiki/Engine-media)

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
tools/capture/setup_voice.sh                  # once: the tour's voice (model and package) into .docs/voice
tools/capture/capture_tour.sh                 # the tour video with its voice and upload texts into .docs/, its thumbnail into docs/media
tools/capture/capture_tour.sh --silent        # a trial of the picture alone
tools/capture/tour_thumbnail.sh [video]       # only the thumbnail
```

It changes nothing an application or the launcher does: it calls the same `Session::advance` and `render` the launcher calls, and reads Dotio's world through `dotio::Session::application` for its scripted player. It is a Linux developer tool; it needs zlib, and the scripts bash and ffmpeg. The tour's voice and texts need Python 3, and the voice one run of `setup_voice.sh`, which downloads the Kokoro model (Apache-2.0) and the `kokoro-onnx` package.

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
| Tour, tour clip | The launcher and its sessions played by a scripted user, with pointer, keycaps and captions; a tour clip is part of it recorded by a `ClipRecorder`, as Kinetra's `ui-*` clips are |
| Part | A stretch of the tour that starts on the launcher's menu and returns to it (`opening`, `demo`, `scenarios`, `dotio`, `i4sim`, `evo`, `closing`), so it plays on its own |
| Chapter | A named stretch of the video with a summary, for everyone or for programmers; a chapter for programmers is marked in the picture and in the chapter list |
| Spoken line, slot | A sentence or two for the voice, and the frames the tour keeps free for it: its characters at fifteen a second plus a breath |
| Term | A word explained on first use: the voice says it and an amber line under the caption repeats it |
| Transcript | The chapters and spoken lines of a played tour with their frames and seconds, as JSON; the title, the description and the voice track are made from it |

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
    Stage -->|launcher::applications, create_session| Sessions[kinetra_sessions: Demo, Dotio, i4sim, Evo]
    Stage -->|Runtime::reader| Png[png.cpp: write_png]
    Png --> Zlib[zlib]
```

*Takeaway:* the scripts know the applications' controls; the stage drives a session and saves a frame; the tour clips borrow the tour's driving and drawing; the two i4sim measurements replay a scene without a window; the scripted player only reads; only `png.cpp` touches zlib.

```mermaid
flowchart LR
    Script[tour_script.cpp: parts, chapters, lines] --> Tour
    Tour -->|frames| Encoder[ffmpeg: H.264]
    Tour -->|Narration| Transcript[transcript.json]
    Transcript --> Text[tour_text.py: title, description]
    Transcript --> Voice[tour_voice.py: Kokoro, WAV]
    Encoder --> Join[ffmpeg: picture and voice]
    Voice --> Join
    Join --> Video[.docs/kinetra-lab-tour.mp4]
```

*Takeaway:* the tour script is the one place that says what is shown and what is said; picture, voice and description all take their times from the frames it played.

`include/capture/` holds what both topics use (`stage.h`, `png.h`, `dotio_player.h`), and `stills.h` the launcher's stills; `scenes/` the scene scripts, the tour clips and the i4sim measurements; `tour/` the tour, its narration, canvas, pointer paths and clip recorder; `src/` mirrors them. `capture_media.sh` runs the tool into a temporary directory, makes the GIFs and copies both galleries; `capture_tour.sh` pipes the tour into ffmpeg, adds the voice of `tour_voice.py`, and writes `.docs/kinetra-lab-tour.mp4` with the texts of `tour_text.py` next to it, in a folder Git ignores; `setup_voice.sh` fetches what the voice needs; `tour_thumbnail.sh` makes `docs/media/kinetra-lab-tour-thumbnail.png`.

## How it works

`kinetra_capture [--color-vision <protan|deutan|tritan>] <output-directory> [scene...]` creates one `Runtime` per scene at the scene's size, with SDL offscreen and software Mesa; the stage creates the session as the launcher does (seed 42), steps it with scripted input, and after `render` writes the frame that `Runtime::reader()` read back. Every pixel comes from the applications' own drawing; the tool only chooses the input and the moment.

- **Every due tick.** The stage and tour call `run_every_due_tick` on each session, so it runs every tick its UPS owes for the scripted time. A person's session runs only what fits in its tick budget, which depends on how busy the machine is and made captures differ between runs ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-reproducible-captures)).
- **Frame pacing.** The tool switches the frame limit off and fixes the recorded frame time at one 60 Hz step (`runtime.pacer().fix_frame_times`), so a frame-time graph reads 16.7 ms in every capture.
- **Input.** Every `Input` comes from a `kinetra::SyntheticInput`, so a key or click acts once and nothing is down that never went down.
- **Rows by label.** Rows are clicked by label: the stage and the tour find a debug-menu row in the session's `debug_rows()` and a settings row in `kinetra_lab::settings_rows`, and take its point from the panel itself (`kinetra_lab::debug_row_point` over `DebugMenu::row_point` at `SettingsOverlay::debug_menu_origin`, `SettingsOverlay::row_point`), never from a copied layout ([rule for tests](https://github.com/SMB-M87/Kinetra/wiki/Tools-testing#rules-for-tests)).
- **A missing row**, a label not found or a row below the window's edge, stops the scene and names the rows that were there.
- **The pointer** is parked in a corner before a shot, so no row is highlighted.
- **Color vision.** With `--color-vision`, every picture the stage writes passes through Kinetra's `simulate` (`simulate_vision` in `png.h`) before it is saved, so a scene shows what a protan, deutan or tritan sees (#501): the whole frame, background and neighbors included, for review and the release video. Normal vision needs no option.
- **Scripts.** Normal scenes turn Debug Mode off; debug scenes open the menu with Shift+Ctrl. Demo's showcase clips last until their groups turn back, so the GIF loops as the scenario repeats; these lengths are measured constants in `scenes.cpp`.
- **Dotio's player.** Before every clip frame `dotio_aim` picks the nearest live enemy on screen that a bolt can reach in a straight line (no wall, no crate), leads it by its velocity for the bolt's flight time (Kinetra's `intercept_time`), and holds fire for the first half of every second. It reacts to the world instead of following a timeline, because a timeline would have to be rewritten at every AI change. The debug clip first waits until `dotio_recovery_in_view` finds a recovering enemy, which needs the player to hold fire at first.
- **i4sim.** The screenshots and clips load `4320x2400.json` and click Reciprocal with plain A* (`i4sim_motion_clicks`). They record the floor's **busiest stretch**: `driving_movers` replays the floor headless in a `FactoryController` (`run_frame`, the session's frame without panels) for 150 s, and `busiest_window_start` picks the twelve seconds with most movers driving. Each **showcase clip** records exactly one cycle, which `showcase_cycle_steps` measures the same way, so the GIF loops like the application.
- **Aids screenshots** open LAYERS and AIDS (`Stage::click_debug_label`), select a body and wait for a full trail and an encounter.
- **GIFs.** One palette per clip, no dithering (the applications draw flat colors), and only the changed rectangle per frame.
- **Tour clips** (`ui_clips.cpp`) build a `Tour` at clip size with a `ClipRecorder` as its frame sink: they go through the launcher to a Demo scenario unrecorded, check that it runs, then keep every fourth frame. Doorway's calm background keeps them small.

### The tour video

`Tour` owns the engine's `SessionHost` and `LaunchMenu` with Lab's registrations and drives them as `kinetra::run_launcher` does; `tour_script.cpp` (`play_tour`) is one function per part: `opening`, `demo`, `scenarios`, `dotio`, `i4sim`, `evo` and `closing`. It shows every application, Demo's twelve scenarios, two of i4sim's showcase scenes, the settings panel's SCENARIOS, DIFFICULTY, BLUEPRINTS and HABITATS, two of Evo's habitats, how the project is made, and EXIT. `kinetra_capture --tour - demo` plays one part for a trial.

```mermaid
flowchart LR
    Script["tour_script.cpp: play_tour"] --> Tour["Tour: SessionHost and LaunchMenu"]
    Tour --> Frames["1920 × 1080 frames with overlays"]
    Frames -->|pipe| Ffmpeg["ffmpeg: H.264"]
    Tour --> Transcript["Narration: --transcript JSON"]
    Transcript --> Voice["tour_voice.py: Kokoro, one WAV"]
    Transcript --> Text["tour_text.py: title and description"]
    Ffmpeg --> Join["capture_tour.sh: -16 LUFS, joined"]
    Voice --> Join
    Join --> Thumb["tour_thumbnail.sh"]
    Join --> Release["Tour workflow: draft release Video vX.Y.Z"]
    Text --> Release
    Thumb --> Release
```

*Takeaway:* the picture never waits for the voice: the script keeps a slot per line, the voice is made afterwards from the transcript, and only `capture_tour.sh` joins the two.

**The script.**

- **One video for two audiences.** Every part starts in plain language. What names the algorithm, the choice and the measurement is a chapter of its own for programmers (`Audience::programmers`): the lower right corner shows the chapter's name with `FOR PROGRAMMERS` over it, and the description's chapter list marks it, so a viewer can skip it ([decisions](https://github.com/SMB-M87/Kinetra-Lab/issues/259)).
- **Evo starts from its card.** The tour clicks EVO and a world's card as it clicks the other applications: the meadow, then through HABITATS the maze with hunters, which is on the page's second page of cards, and then the meadow with camps, back on its first. A start sends the founders to school in the launcher's factory, which takes seconds and no frame, so the meadow shows on the frame after the click.
- **What the voice claims, the script checks** where it can: the Evo part says which tribe takes over the meadow, and stops the render when the meadow went otherwise. It explains a creature's brain for three lines, and stops at the end of a line when the brain panel is closed or shows another creature. In the meadow with camps it stops when no fire burns, no hut or field stands or no cart was made by the time the picture points at them.
- **The creature whose brain is explained** has to live for as long as the voice explains it. The meadow is deterministic and nothing a viewer does reaches it, so the script looks ahead: `lasting_evo_creature` runs a copy of the world on for a minute and takes the best fed grazer in the middle of the window that is still alive then. The tour clicks that one, and clicks again when Evo selected a creature that passed over it.
- **The camera.** A click also locks the camera on the creature ([Evo](Evo#run-it)); the tour keeps the lock and turns the wheel to come closer, so the creature stays in the middle with its sight around it. In the maze the pointer follows a hunter and does not click it: while the lock lasts it slides a habitat that fits the window out of it. The overview comes back only when the lock ends.
- **The pointer** is the tool's: sessions only get a position. `plan_pointer_path` bends each move by a seeded amount and times it by Fitts' law along a minimum-jerk profile, so a move starts and ends at rest. `click_on` follows a moving target; in Dotio the pointer tracks the scripted player's aim as a hand does, and holds its fire over the open debug menu, where a press would click a row.
- **Rows by label.** `click_row("WANDER")` and `step_row` find the label in the session's `debug_rows()`, as the stage does; a missing label stops the tour and names the rows that were there.
- **Overlays** (click rings, caption, term line, chapter card and corner label, slide, keycaps, pointer, fades) are drawn on the read-back frame on a `Canvas`; the applications draw nothing of this.
- **Frames** are 1920 × 1080 at 60 per second, about 100 MB/s of raw RGB, so they go through a pipe to ffmpeg, never to disk.

**The voice and the texts.**

- **Narration.** `tour.chapter(title, summary)` starts a chapter and shows its card; `tour.say(text)` gives the voice a line and returns at once, so the clicks that follow play while it speaks; `tour.listen()` waits for the voice, and `say` and `chapter` wait for it too, so two lines never overlap. `tour.term(text)` explains a term. A `Narration` collects chapters and lines with the frame each starts at; the text spells names and numbers as they are spoken ("i four sim", "A star"), because the slot counts characters.
- **The slot.** The tour does not hear the voice: it keeps `speech_seconds(text)` free for a line, fifteen characters a second plus a breath, the pace of the slowest voice tried. So the frames do not depend on the voice engine, and a voice can be replaced without a new picture. `tour_voice.py` checks afterwards that each recording fits the time until the next line, speaks a line up to 1.15 times as fast when it does not, and stops beyond that with the line's text.
- **The transcript.** `--transcript FILE` writes the chapters and lines as JSON. A whole tour has to make a chapter list a video platform shows: a first chapter at frame 0, at least three chapters, none under ten seconds (`Narration::finish`); a tour of some parts or of `--frames` writes what it has.
- **Title and description.** `tour_text.py` writes them from the transcript: the chapter list with the times of the picture, a paragraph per chapter from its summary, how the project is made, and the links. It refuses what the platform would: a description over 5000 characters or with an angle bracket, a title over 100. With the eighteen chapters of v0.2.0 the description is 4,979 characters, so a new chapter needs a short summary and room made in the others.
- **The voice.** `tour_voice.py` lets Kokoro (voice `af_heart`) speak each line and places the recordings at their seconds in one WAV as long as the video. `capture_tour.sh` brings it to -16 LUFS, because the model's output is some 8 dB quieter than videos usually are, and joins it with the picture, which is copied, not encoded again.
- **Pronunciation.** A name the model says otherwise is spoken from `PRONUNCIATIONS` in `tour_voice.py`, as Kokoro's phonemes, while the transcript and the description keep the written name: *Kinetra* as the user says it, chosen by ear ([issue 541](https://github.com/SMB-M87/Kinetra-Lab/issues/541)); the model alone says "KAIN-tra". The model files stay out of Git: `setup_voice.sh` downloads them into `.docs/voice` and checks their SHA-256.

**Publishing.**

- **Publishing.** The [*Tour* workflow](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/tour.yml) builds the tool, sets the voice up and runs `capture_tour.sh` on a runner, then attaches the video, its texts, the transcript and the thumbnail to the version's draft release *Video vX.Y.Z*, which only people with push access see: for a run by hand, the preview to approve; for a tag, unless the draft already holds the tour of the tagged commit ([versions](Tools-release#versions)).
- **Where it goes.** The public release holds no video. Nothing uploads to YouTube; the user does that from the download.
- **A version's video.** From `v0.2.0` on, a version has a video of only what is new, told by Kinetra (#487). `capture_tour.sh --version v0.2.0` renders it with [its own pipeline](Tools-capture-releases-v0_2_0): Evo films itself with a directed camera, and an edit adds labels that follow the creatures, chapter cards, the voice and music. The shots of `v0.3.0` so far are in [releases/v0_3_0](Tools-capture-releases-v0_3_0), filmed with the same director; `tests/test_release_shots.py` holds every version's shots to what the director reads and what `kinetra_evo` accepts.
- **Shorts.** Vertical videos of 20 to 60 seconds for X and YouTube Shorts, one idea each, are made [from the same parts](Tools-capture-shorts): the v0.2.0 director films Evo upright, and an edit adds burned-in captions, labels from the telemetry and checks of every claim. Each version has its own; the *Shorts* workflow attaches them to the version's draft *Video vX.Y.Z*, beside the tour.
- **The thumbnail.** GitHub plays a README video only up to 10 MB and the tour is far larger, so the README links a picture to the YouTube copy: `tour_thumbnail.sh` takes four fixed moments (`moments`), stacks them 2 × 2 and draws a play button. `capture_tour.sh` runs it on the new video; alone, it refreshes only the thumbnail, from a video in `.docs/` or one passed as its first argument. Its default output, `docs/media/kinetra-lab-tour-thumbnail.png`, gets the version's name (`kinetra-lab-<version>-thumbnail.png`) in the pull request that adds the video to the README, so every video keeps its own picture ([media guide](Media#files)).
- **A local render** is for looking at the tour while changing it; a video for publishing comes from the workflow, whose release a phone can download too. It needs ffmpeg with libx264 and Python 3, and writes into `.docs/`, a folder Git ignores: `kinetra-lab-tour.mp4` (H.264 with `yuv420p` and MP4 fast start for broad playback, the voice as AAC), `kinetra-lab-tour-title.txt` and `kinetra-lab-tour-description.txt` (the texts for the upload; the description holds the chapter list with the times of this render), and `kinetra-lab-tour-transcript.json`. `--version v0.1.0` names the release in the title and the description.
- **Not in Git.** The video goes to YouTube, not into the repository, where every render would stay in the history of each clone (the user's decision of 2026-11-23; `.gitignore` keeps `*.mp4` out). Two renders give the same frames, Dotio's chapter included ([Dotio captures](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-reproducible-dotio-captures#verification)).
- **Before the upload**, look at frames from every chapter and listen to it: a click that went wrong shows as a scene that does not match its caption or its voice. Look at the thumbnail too: its four moments are fixed times in the tour, so a changed chapter can move another scene into a tile. The user uploads the video by hand when they ask for a new one, from the workflow's release, pasting the title and the description from its page or the two text files; YouTube makes its chapters from the list in the description. Then the README's row of videos gets the new one ([step 7 of a version](Tools-release#versions)).

## Invariants and contracts

- **Determinism.** Same code, same pixels: seed 42, fixed steps, every due tick, software rendering. Two runs of every scene on a busy machine give the same files, and two renders of the tour the same frames ([verification](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-reproducible-captures#verification), [Dotio](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-reproducible-dotio-captures#verification)). Dotio's reactive player is reproducible because its world draws from its seed (`capture_seed`) and orders separation by pool slot.
- **Input only.** A script changes a session through `kinetra::Input` alone; the scripted player and the tour only read.
- **One Runtime at a time.** Each scene creates and destroys its own `Runtime`, and a session is released before the next starts, because Dotio's world is a singleton.
- **Names are file names.** A scene's name is its file name in its gallery; Lab's clip names end in `-clip`, Kinetra's are `ui-*`, the shorts' `short-*-clip`, in pairs `-on-clip` and `-off-clip` that click as many debug-menu rows. Each README and media guide refers to these names, which a test checks.
- **Captions**, terms and chapter titles are drawn on the CPU in the engine's 5x7 bitmap font (`glyph()`, measured with `bitmap_text_width()`), not the UI font the applications draw, and use only its characters; a chapter title with another one stops the tour (`drawable`). Spoken lines and summaries are printable ASCII.
- **The voice follows the picture.** A line starts at the frame the tour gave it and ends before the next one starts, or the voice tool fails; nothing shifts a line to make it fit.

## Changing this module

`capture_stills.sh` renders the launcher's stills into [launcher/previews](https://github.com/SMB-M87/Kinetra-Lab/tree/main/launcher/previews), every card's or the named ones (`capture_stills.sh build-graphics demo-gravity`), and rebuilds the tool, so `capture_media.sh build-graphics launcher ui-launcher` then records the launcher with them. A new card gets its still from the next run, and `kinetra_menu_tests` fails until it has one; a lab's framing (how large a window, the camera's scale, how many seconds) is `framing()` in `src/stills.cpp`. A new still size changes `stills.h` and the size checks of `kinetra_menu_tests`.

| To | Change | Test with |
| --- | --- | --- |
| Add a capture | A script and an entry in `scenes()` (`ui_clip` or `clip` for a tour clip); the gallery's README and media guide | The scene-list case in `capture_tests.cpp`; run `capture_media.sh <build> <name>` and look at the result |
| Add a showcase clip | An entry that calls `i4sim_showcase` with the file name | The scene-list and cycle cases; look at the first and last frames |
| Change what a capture or the Dotio player does | Its script in `scenes.cpp`, or `dotio_player.cpp` | The player cases, which place enemies by hand; then look at a clip |
| Change the i4sim floor or settings | `i4sim_capture_blueprint` and `i4sim_motion_clicks`; the busiest stretch follows | The menu-click cases |
| Follow a renamed menu or settings row | Its label in `scenes.h` or in the script | The menu cases name the label and list the rows; then the smoke test and a full refresh |
| Change the tour or its thumbnail | Its part in `tour_script.cpp`, with the line the voice says about it, or `moments` in `tour_thumbnail.sh` | A trial of the part: `kinetra_capture --tour - --transcript t.json <part>` into ffmpeg, and a look at its frames. Only when the user asks for a video: `capture_tour.sh`, and a look at every chapter and the thumbnail |
| Change the voice | `DEFAULT_VOICE` in `tour_voice.py`; another engine is a new `Synthesizer` there. A slower voice may need a lower `characters_per_second` in `narration.cpp`, which moves every frame after the first line | `kinetra_capture_tour_tools`; then `capture_tour.sh`, whose report lists every line with its length and its time |
| Change the description | The fixed paragraphs in `tour_text.py`; a chapter's paragraph is its summary in `tour_script.cpp` | `kinetra_capture_tour_tools` |

Pitfall: no test sees a picture, so look at every refreshed capture before committing it.

## Tests

| Suite | Covers | Needs |
| --- | --- | --- |
| `kinetra_capture` (`kinetra_capture_tests`) | `write_png`, and the launcher's `read_png` reading back what it writes, zlib's stored, fixed and dynamic blocks at every level; the cards of `--stills`, each with a committed still, and an unknown still refused; the scene list against each gallery's files, media guide and README, and the UI study's against its page and frames; the i4sim measurements; the menu clicks against the applications' own rows; the scripted player; the tour's canvas, pointer paths, row lookup and part names, and the creature that outlives a given time; the narration: slots, refused text, the chapter-list rules and the transcript's JSON; the clip recorder; `capture_options()`, whose run keeps a `MemoryStore`; every due tick | Nothing |
| `kinetra_capture_tour_tools` (`tests/test_tour_tools.py`, `tests/test_release_shots.py`) | `tour_text.py`: timestamps, the chapter list, refused transcripts and texts. `tour_voice.py` with a stand-in voice: each line at its second, a line spoken faster or refused, the track's length and WAV format. Every version's shots (`releases/*/shoot.sh`): keys and follow modes the director reads, options `kinetra_evo` knows, worlds that are stored before they are loaded; v0.3.0's stream is slow motion in a world of bodies | Python 3; no voice model |
| `kinetra_capture_release_stream`, `kinetra_capture_release_energy` (label `release-shot`) | v0.3.0's stream grown with `kinetra_evo`: its first frame shows five creatures or more moving past the rock it looks at. The energy shot's world grown to the minute that turns over in it, with light taken, meals and catches. They follow the founders' schools and test a choice of scene, not code, so no CI run has them: the release shoot runs them first ([v0.3.0](Tools-capture-releases-v0_3_0#change-it)), and so does a scene picked again | Python 3, `kinetra_evo` |
| `kinetra_capture_arguments` | The tour's arguments, through the executable: an unknown part, a frame limit of 0 or of text, and an option without its value each end with their message, before a window opens | Nothing |
| `kinetra_capture_smoke` | Renders `launcher`, `i4sim-debug-clip`, `dotio-debug-clip`, a showcase clip, `ui-settings` and `ui-launcher` and checks the files; renders `dotio-debug-clip` twice and requires the same frames. It does not play the tour | Graphics |
| `kinetra_capture_flash` (`kinetra_capture_flash_tests`) | The flash check of calm mode (SMB-M87/Kinetra-Lab#501): Demo, Dotio, i4sim (on its captured blueprint) and Evo, started through the stage with CALM MODE clicked on, draw their first three seconds with the Runtime's theme in calm motion and with no more than `kinetra::calm_flashes_per_second` flashes in any second; a flash is a rise and a fall of the frame's mean luminance by more than a tenth. The counting itself on made-up frames | Graphics (`graphics` preset; headless works) |

```sh
cmake --build --preset dev --target kinetra_capture_tests && ctest --preset dev-fast -R '^kinetra_capture'
cmake --build --preset dev --target kinetra_evo && ctest --preset dev -L release-shot
cmake --build --preset graphics --target kinetra_capture && ctest --preset graphics -R kinetra_capture_smoke
```

## Open points

- The tour is checked only by looking at it, when the user asks for a video ([decisions](https://github.com/SMB-M87/Kinetra-Lab/pull/227)); a change can break it unnoticed, and the thumbnail's fixed moments can drift onto another scene.
- A part played alone is not frame for frame what it is in the whole tour: the pointer starts elsewhere and the seeded pauses differ, so Dotio's game takes another course. A trial of one part shows its scenes and its timing; only the whole tour proves a click that depends on the game.
- The tour cannot close an inspector: the engine's `InspectorView` gives a tool no point for its close button, as the debug menu does for its rows, so i4sim's view with Debug Mode off keeps the panel of the mover that was picked.
- Whether voice and picture agree is checked by ear and eye: the tools prove that a line fits its time, not that it describes what shows.
