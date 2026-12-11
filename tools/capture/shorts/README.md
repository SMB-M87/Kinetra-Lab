# Shorts

Vertical videos of 20 to 60 seconds for X and YouTube Shorts, one idea each, told by Kinetra in the first person, that bring viewers to the repository and its release. One MP4 per short works on both platforms: 1080 × 1920, 30 frames per second, H.264 `yuv420p` with fast start, AAC, the master at -14 LUFS, with every spoken word burned in as a caption because X plays without sound. Every version has its own shorts, ten or more when it has that much to show (v0.2.0 has 36: ten about the release and one or two about every showcase of Demo and i4sim), written in the pull request that prepares it, in a folder of their own (`v0_2_0/`). The *Shorts* workflow renders them on a runner into the version's draft release *Video vX.Y.Z*, beside its tour; the draft's text holds the posting schedule with every text to post, and the public release holds no video ([versions](../../release/README.md#versions)).

They are made the way the [video of v0.2.0](../releases/v0_2_0/README.md) is made, and from its parts: Evo films itself with that video's director, the edit imports its drawing, its timeline rules and its score, and the voice is its Kokoro voice. What is new is the upright frame, the captions, two meadows or two runs of a showcase stacked frame for frame, the other labs' own scenes from the [capture tool](../README.md) on the upright frame, the zones the apps' buttons cover, and the checks of every claim that run with the render.

[Capture tool](../README.md) · [The v0.2.0 video](../releases/v0_2_0/README.md) · [Evo](../../../labs/evo/README.md) · [Evo's findings](../../../labs/evo/findings.md)

## Table of contents

- [Make it](#make-it)
- [Concepts](#concepts)
- [How it works](#how-it-works)
- [The shorts](#the-shorts)
- [Invariants](#invariants)
- [Change it](#change-it)
- [Tests](#tests)
- [Open points](#open-points)

## Make it

```sh
cmake --preset graphics
tools/capture/setup_voice.sh                                    # once: the voice, into .docs/voice
tools/capture/shorts/film.sh build-graphics .docs/shorts v0.2.0 01   # or several: 01 02 05, or all
```

It needs ffmpeg, Python 3, the voice of `setup_voice.sh`, and the Inter and JetBrains Mono fonts (`fonts-inter`, `fonts-jetbrains-mono`). A short films for one to three minutes and edits in a few minutes on four cores; short 10, the longest, edits in about ten. Set `KINETRA_FILM_WORK` to a directory to keep the footage, the measurement and the voice between runs. The MP4s go into the given directory, never into Git.

To publish, run the [*Shorts* workflow](../../../.github/workflows/shorts.yml) by hand (`version`: `v0.2.0`; `shorts`: `01`, `01 02 05` or `all`): it renders each short in a job of its own and attaches the files to the **draft** release *Video v0.2.0*, which only people with push access see and which it never publishes. A second run replaces the files of the shorts it rendered and the shorts' section of the draft's text; the tour's stay. A version's tag runs it too, for all of that version's shorts, from the tagged commit. The captions are burned into the picture, which serves X and YouTube alike, so the shorts ship without `.srt` files: an uploaded `.srt` would show them twice.

## Concepts

| Term | Meaning |
| --- | --- |
| Short | One idea in 20 to 60 seconds (the documentary up to 2:15, under X's 2:20), with a number and a slug that name its files: `NN-slug.mp4`, `NN-slug-cover.png` |
| Version folder | `v0_2_0/`: one version's `catalog.py` and `shortNN.py`. `film.sh` takes the version and sets `KINETRA_SHORTS_VERSION`; `shorts_version.py` puts that folder on the import path |
| Script | `<version>/shortNN.py`: the shots, the scenes with their lines and overlays, the hook, the claims with where each is checked, and what the short draws and checks of its own (`OVERLAYS`, `CARDS`, `check`) |
| Catalog | `<version>/catalog.py`: every short's title, hook, layout and the texts of its posts, and the posting schedule |
| Hook | The first sentence, said and shown over the most surprising picture in the first one to two seconds |
| Layout | How a short fills the upright frame: *native* (Evo filmed at 1080 × 1920), *stacked* (two shots of one seed, or two captures of one showcase, frame for frame, one above the other) or *panel* (a lab's wide scene from `kinetra_capture`, cropped, across the frame on its own blurred copy) |
| Capture | A scene of Demo, Dotio or i4sim that `kinetra_capture` renders as the gallery's clips are made, as lossless frames at 15 per second (`CAPTURES`) |
| Cue | A footage frame at which a scene's first line starts, so the voice names a moment when it is on screen (`cue`); `start="on"` goes on where the scene before ended, `start="last"` opens on the frames after the last scene's, so the short loops |
| Safe zone | Where text may go: above the lowest 20 % of the frame and left of the right edge, where the apps draw their buttons |
| Claim | A sentence of the voice that states a fact; each names a quote from the findings, the README or the code, or the measurement of the run |
| Showcase short | One of 11 to 36: an *explainer* shows the gallery's clip of one showcase as a panel and says what it is about; a *comparison* stacks the showcase as it runs and the same showcase with one rule switched off, both from the same step, in one of two series (*Guess which one is my old code*, *I deleted one rule*). Their shared parts and facts are in `v0_2_0/showcases.py` |
| Measurement | What a script measures itself, whose numbers the voice says: headless runs before the edit (`measure`, short 01: food eaten on eight seeds, before and after school), or the telemetry of its own shots (the times of short 08, the tribes of 09, the life of 10, the two takes of 05) |

## How it works

```mermaid
flowchart LR
    Patch[director.patch and shorts.patch on Evo] --> Shoot[shoot.py: footage, telemetry, measurement]
    Capture[kinetra_capture: Demo, Dotio, i4sim] --> Shoot
    Script[shortNN.py: shots, scenes, claims] --> Shoot
    Script --> Voice[voice.py: the v0.2.0 speak.py]
    Script --> Cut[cut.py: checks, timeline, captions, labels]
    Shoot --> Cut
    Voice --> Cut
    Music[v0.2.0 music.py] --> Cut
    Cut --> Files[NN-slug.mp4, cover]
    Catalog[catalog.py] --> Release[release.py: schedule and post texts]
```

*Takeaway:* a short is a script; the footage, the numbers and the voice are made from it, and nothing renders until every claim holds.

- **The showcase pairs.** A comparison takes its two clips from the capture tool's *shorts* gallery (`tools/capture/src/scenes/shorts.cpp`), which no README shows: `short-<lab>-<scene>-on-clip` and `-off-clip` start the same session, click the same number of debug-menu rows and record as many frames, so they differ only in the rule. Demo's pairs switch AVOIDANCE from RECIPROCAL to LEGACY, Demo's earlier steering; i4sim's switch the scene's TRAFFIC rule off, or H crossing's PROFILE to ORIGINAL. Doorway, Corridor, Crossing and the i4sim pairs also turn on the AIDS layer for every body, without SENSING: the trails and the pink rings of encounters in Demo, and in i4sim the pink frame of the neighbor each mover watches, which the voice names. A stacked scene shows them from its `start` frame, like a single shot; `STACK_Y` in a script sets where the two panels sit (`showcases.stack_y` fits two clips of one height under the hook).
- **The director.** `film.sh` applies the v0.2.0 video's `director.patch` and then `shorts.patch`, builds `kinetra_evo`, and takes both off again when it ends, so Evo's code stays as it is. `shorts.patch` adds three things: the window's size from `EVO_FILM_SIZE` (Evo films 1080 × 1920 itself instead of a wide frame cut down), `keep_in`, which keeps the camera inside the world because an upright frame is taller than the meadow, and in the telemetry the food eaten and the subject's goal: the food it heads for, `World::attractor_of`.
- **The shots.** `shoot.py` films each shot of the script as the v0.2.0 `shoot.sh` does, through a pipe into ffmpeg with a JSON line per frame, after the worlds the shots go on from (`WORLDS`, run without a window and stored), and runs the script's measurement. A capture is `kinetra_capture`'s scene, cropped, scaled to the frame's width and played at 30 frames per second; its telemetry is a frame number.
- **The timeline.** A scene lasts as long as its lines, one after another with a short pause; a number among the lines is a longer pause of that many seconds, a beat before the next line. A scene is footage of one shot, two shots stacked, a lab's capture as a panel, or a card. `start` puts a frame of the footage under the scene; `start="loop"` ends the short on the frame before the one it opens with, so a platform that loops it shows one movement; a capture loops by itself. A `cue` holds a scene's first line until its footage frame, so a time-lapse or a life can be told in one take.
- **Captions** are the spoken lines in pieces of a few words, each shown while its share of the line's letters is spoken, in the safe zone, burned into the picture; no `.srt` is written.
- **Labels** follow their subject from the telemetry: the pupil, its goal, the food eaten in each stacked meadow, a fire's light, the ladder of crafts, the tribes' census, a creature's age and energy. The generic ones are `cut.py`'s (`ov_hook`, `ov_label`, `ov_tag`, `ov_timer`, a label that counts up from a footage frame, and more); what only one short draws is in its script. A label, the hook, the lower third and the end card are refused when their box leaves the safe zone.
- **Sound.** The v0.2.0 `music.py` score with its groove from the first frame, ducked under the voice, brought to -14 LUFS by `loudnorm`; the master is measured after (EBU R128) and corrected with a gain, its lifted peaks caught by a limiter at -2 dBFS, when it is more than 0.3 LU off; and a master off by more than 0.5 LU, or with a true peak above -1 dBTP, stops the render.
- **The cover** is the hook's frame, without its caption, at 1080 × 1920.
- **What the voice claims, `cut.py` checks** before it renders: each quote is still in its file and the length is within bounds, and then the script's own `check` holds the footage to what the voice says: in short 01 the stacked meadows show the measured numbers when the voice says them, in 08 every time on either clock is the telemetry's and on screen when said, in 09 the minute each tribe is gone, in 10 every moment of the creature's life, in 05 that two takes gave the same telemetry, in 04 and 06 that the fire and the work the voice speaks of are in the picture. The texts of the posts are checked by `catalog.py`: titles of at most 60 characters, X posts of at most 240 that end with a question and carry one or two hashtags.

## The shorts

| Short | Layout | What it shows |
| --- | --- | --- |
| 01 *They learned to eat from a crowd simulation* | native, then stacked | Demo's crowd teaches walking to a goal; in the meadow food takes the goal's place. The proof is the same random brain on one seed, before school (`--unschooled`) and after Demo's (`--school demo`), stacked, with the food each eats; and the tally of eight seeds |
| 02 *Sixteen strangers* | panel | Demo's Circle with its route lines: nobody talks, each takes half of every dodge, and a preference to pass on the right makes the spiral |
| 03 *What an enemy thinks* | panel | Dotio's debug clip: the five AI states and what moves an enemy from one to the next |
| 04 *Fire is a wall* | native, on a camp | A camp's fire among Demo's hunters, its light's reach drawn from the telemetry; the findings' eight seeds: 56 grazers without fire, 82 with it |
| 05 *Directed itself* | native, with its telemetry line | The line of telemetry of every frame, threaded to the subject; the shot filmed twice, the same telemetry |
| 06 *The lazy ones win* | native, on a carrier | Work pays the tribe (110 against 78 grazers) and not the worker (diligence fell in 45 of 48 runs) |
| 07 *Who backs out* | panel | i4sim's Corridor retreat: the rule that picks the mover that reverses, and its limit of two movers |
| 08 *Fire to mine* | native, time-lapse | Seed 1's tribe 0 from its first second: the ladder of crafts as it is climbed, with their clock and ours |
| 09 *Four tribes* | native, with bars | The release's open world from minute ten to twenty, the census of each tribe from the telemetry |
| 10 *The life of* | native, one take | Founder number ten of seed 1, from second 0 to its death at 90, and its tribe's first fire after it |

**The showcase shorts.** 11 to 36 give each showcase an explainer, a comparison or both; 02 and 07 were already the explainers of Circle and Corridor retreat. The comparisons come in two series, each with a question for the comments. *Guess which one is my old code* (Demo) shows the clips as A and B until a beat reveals which runs legacy steering; the old code is above in some and below in others. *I deleted one rule* (i4sim) shows the showcase as it ships above and the same robots with one traffic rule off below, with a counter that runs while they stand stuck. The voice is dry and a little playful, in the first person, with pauses (a number among a scene's lines); the facts it says are checked like every other short's. The posting order is in the [schedule](v0_2_0/catalog.py).

| Showcase | Explainer | Comparison |
| --- | --- | --- |
| Demo · Maze | 11 *I broke my own maze*, 12 *One click* (the player's route) | |
| Demo · Doorway | 13 *Two groups, one door* | 14 guess: they jostle in the door (old code below) |
| Demo · Corridor | | 15 guess: head-on, they push (old code above) |
| Demo · Crossing | | 16 guess: one agent left behind at a corner (old code below) |
| Demo · Circle | 02 *Sixteen strangers* | 17 guess: spiral or knot (old code above) |
| Demo · Bottleneck | 18 *Sixteen agents, one narrow exit* | 19 guess: the pile-up at the door (old code below) |
| Demo · Chaos | 20 *How often do they bump?* (the measured touches) | |
| Demo · Fleet | 21 *Two fleets, one track* | 22 guess: the arrows scatter (old code above) |
| Demo · Swarm | | 23 guess: ball or comet (old code below) |
| Demo · Rally | 24 *Forty agents, one parking lot* | 25 guess: they never settle (old code above) |
| i4sim · Junction crossing | 26 *Who waits?* | 27 deleted: deadlock in the crossing |
| i4sim · Corridor passing | 28 *One lane, traffic from both ends* | 29 deleted: nose to nose for good |
| i4sim · Corridor retreat | 07 *Who backs out* | 30 deleted: nobody backs out |
| i4sim · Predictive passing | 31 *Agree on sides* | 32 deleted: brake nose to nose, then squeeze past |
| i4sim · H crossing | 33 *Four robots, no map* | 34 the original profile: a knot in the middle |
| i4sim · Make way | 35 *A parked robot steps aside* | 36 deleted: the parked robot never moves |

**Short 01's measurement** (2026-12-08, `kinetra_evo --seed N --unschooled` and `--school demo`, `--seconds 30`): food eaten in 30 simulated seconds, before and after school. School gains on five seeds and loses on three; the short shows seed 5, the largest gain, and says that it was picked.

| Seed | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Before school | 447 | 526 | 19 | 336 | 14 | 107 | 338 | 447 |
| After school | 389 | 474 | 231 | 548 | 544 | 237 | 520 | 213 |

**What the telemetry of the other shorts says** (2026-12-08, on the build of this branch):

| Short | Measured | Said |
| --- | --- | --- |
| 08 | Tribe 0 of `--seed 1 --settle`: fire lit at 1:41, huts 4:47, fields 7:17, the wheel 8:04, kilns 10:18, engines 13:13, the mine 15:26 (the frame's time; the v0.2.0 video said 7:16, 10:16 and 13:11 from its census) | Fire at 1:41, the mine at 15:26 on their clock and 0:23 on ours |
| 09 | The stored open world: 51, 6, 29 and 21 at minute 10; the maze's tribe gone in minute 13, the meadow's in minute 18; at minute 20, 117 grazers: 0, 0, 21 and 96 (the v0.2.0 video said 20 and 97) | Minutes 13 and 18; two tribes gone |
| 10 | Founder 10 of `--seed 1 --settle`: a child at second 33, a piece of wood picked up at 60 and delivered at 68, dead of age at 90 with energy left; tribe 0's first fire at 101 | Seconds 33, 60, 90 and eleven seconds later |
| 05 | The shot filmed twice from `--open-world`: the same 1,501 lines of telemetry | The same telemetry, line for line |

## Invariants

- Footage is the simulation's own drawing: Evo's, or a lab's scene rendered by `kinetra_capture`. No stock and no generated pictures; the edit draws only labels, captions and cards over it.
- Every number the voice says is checked against the findings, the code, the telemetry or the run's measurement, and a failed check stops the render. A null result may be said.
- Seeds and worlds are fixed, so two runs give the same footage and the same numbers on one machine.
- No MP4, recording or font is kept in the repository.

## Change it

| To | Change |
| --- | --- |
| Change what a short says or shows | Its `shortNN.py`; a changed line is spoken again, the others are kept. A new number gets a claim |
| Add a short | `shortNN.py` with `SHOTS` or `CAPTURES`, `SCENES`, `HOOK`, `CLAIMS` and `check(cut, scenes)`, and its row in `catalog.py`; an overlay or card of its own goes in its `OVERLAYS` or `CARDS`, one that several shorts use in `cut.py` (`ov_<name>`) |
| Add a showcase short | An explainer or a comparison from `showcases.py` (`explainer`, `comparison`); a comparison needs a pair of clips in `tools/capture/src/scenes/shorts.cpp` that click as many rows, and a look at both before the script is written |
| Film another lab | A `CAPTURES` entry: a `kinetra_capture` scene and its crop (ffmpeg's `w:h:x:y` on its 960 × 540 frames) |
| Change a text to post or the schedule | The version's `catalog.py`; `python3 v0_2_0/catalog.py` checks it |
| Make the shorts of a new version | In the pull request that prepares it ([making a version](../../../docs/releases/README.md#making-a-version), step 1): a folder `v0_3_0/` with its `catalog.py` (texts, schedule, the release's link) and ten or more `shortNN.py` about what the version shows, fewer when it shows less; a short of an earlier version may be copied when its claims still hold |
| Change the look | The drawing functions in `cut.py`; the shared helpers are the v0.2.0 `edit.py`'s |
| Update the patch | Apply both patches, change `labs/evo`, and write `shorts.patch` again as the difference to the state after `director.patch` |

Pitfall: no test sees the picture. Look at a contact sheet of every scene and listen to the whole short before it goes out: a click or a subject that went wrong shows as a scene that does not match its caption.

## Tests

`python3 tools/capture/shorts/v0_2_0/catalog.py` checks the texts to post. A render checks its claims and its safe zones before and while it draws, and stops on the first that fails. The workflow's run is the test of the release calls.

## Open points

- The hook frame of a showcase short, where its picture says most, is chosen by eye from a contact sheet; a changed showcase moves it.
- Only Evo films with a camera that follows telemetry; the other labs' shots are `kinetra_capture`'s scenes at 960 × 540, cropped and scaled up, with no telemetry to put labels on.
- A time in the telemetry is the time of the frame in which an event shows, so at a time-lapse's speed it can be up to a second after the event. A later documentary camera that finds its own scenes (#647) could direct these shorts too.
