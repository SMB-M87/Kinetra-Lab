# Shorts

Vertical videos of 20 to 60 seconds for X and YouTube Shorts, one idea each, told by Kinetra in the first person, that bring viewers to the repository and its release. One MP4 per short works on both platforms: 1080 × 1920, 30 frames per second, H.264 `yuv420p` with fast start, AAC, the master at -14 LUFS, with every spoken word burned in as a caption because X plays without sound. The *Shorts* workflow renders them on a runner and attaches them to the draft release *Shorts week 1*, whose text is the posting schedule with every text to post.

They are made the way the [video of v0.2.0](../releases/v0_2_0/README.md) is made, and from its parts: Evo films itself with that video's director, the edit imports its drawing, its timeline rules and its score, and the voice is its Kokoro voice. What is new is the upright frame, the captions, two meadows stacked frame for frame, the zones the apps' buttons cover, and a measurement that runs with the render.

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
tools/capture/shorts/film.sh build-graphics .docs/shorts 01     # or several: 01 02 05
```

It needs ffmpeg, Python 3, the voice of `setup_voice.sh`, and the Inter and JetBrains Mono fonts (`fonts-inter`, `fonts-jetbrains-mono`). Short 01 films for about a minute, measures in half a minute and edits in a few minutes on four cores. Set `KINETRA_FILM_WORK` to a directory to keep the footage, the measurement and the voice between runs. The MP4s go into the given directory, never into Git.

To publish, run the [*Shorts* workflow](../../../.github/workflows/shorts.yml) by hand (`shorts`: `01`, `01 02 05` or `all`): it renders each short in a job of its own and attaches the files to the **draft** release *Shorts week 1* (tag `shorts-week-1`), which only people with push access see and which it never publishes. A second run replaces the files of the shorts it rendered and the release's text.

## Concepts

| Term | Meaning |
| --- | --- |
| Short | One idea in 20 to 60 seconds (the documentary up to 2:15, under X's 2:20), with a number and a slug that name its files: `NN-slug.mp4`, `NN-slug-cover.png`, `NN-slug.srt` |
| Script | `shortNN.py`: the shots, the scenes with their lines and overlays, the hook, and the claims with where each is checked |
| Catalog | `catalog.py`: every short's title, hook, layout and the texts of its posts, and the posting schedule |
| Hook | The first sentence, said and shown over the most surprising picture in the first one to two seconds |
| Layout | How a short fills the upright frame: *native* (Evo filmed at 1080 × 1920), *stacked* (two shots of one seed, frame for frame, one above the other) or *crop-follow* (a 9:16 window that follows its subject) |
| Safe zone | Where text may go: above the lowest 20 % of the frame and left of the right edge, where the apps draw their buttons |
| Claim | A sentence of the voice that states a fact; each names a quote from the findings, the README or the code, or the measurement of the run |
| Measurement | Headless runs that a script asks for before the edit, whose numbers the voice says (short 01: food eaten in 30 simulated seconds on eight seeds, before and after school) |

## How it works

```mermaid
flowchart LR
    Patch[director.patch and shorts.patch on Evo] --> Shoot[shoot.py: footage, telemetry, measurement]
    Script[shortNN.py: shots, scenes, claims] --> Shoot
    Script --> Voice[voice.py: the v0.2.0 speak.py]
    Script --> Cut[cut.py: checks, timeline, captions, labels]
    Shoot --> Cut
    Voice --> Cut
    Music[v0.2.0 music.py] --> Cut
    Cut --> Files[NN-slug.mp4, cover, .srt]
    Catalog[catalog.py] --> Release[release.py: schedule and post texts]
```

*Takeaway:* a short is a script; the footage, the numbers and the voice are made from it, and nothing renders until every claim holds.

- **The director.** `film.sh` applies the v0.2.0 video's `director.patch` and then `shorts.patch`, builds `kinetra_evo`, and takes both off again when it ends, so Evo's code stays as it is. `shorts.patch` adds three things: the window's size from `EVO_FILM_SIZE` (Evo films 1080 × 1920 itself instead of a wide frame cut down), `keep_in`, which keeps the camera inside the world because an upright frame is taller than the meadow, and in the telemetry the food eaten and the subject's goal: the food it heads for, `World::attractor_of`.
- **The shots.** `shoot.py` films each shot of the script as the v0.2.0 `shoot.sh` does, through a pipe into ffmpeg with a JSON line per frame, and runs the script's measurement without a window.
- **The timeline.** A scene lasts as long as its lines, one after another with a short pause. A scene is footage of one shot, two shots stacked, or a card. `start` puts a frame of the footage under the scene; `start="loop"` ends the short on the frame before the one it opens with, so a platform that loops it shows one movement.
- **Captions** are the spoken lines in pieces of a few words, each shown while its share of the line's letters is spoken, in the safe zone; the same pieces go into the `.srt`.
- **Labels** follow their subject from the telemetry: the pupil, its goal, the food eaten in each stacked meadow. A label, the hook, the lower third and the end card are refused when their box leaves the safe zone.
- **Sound.** The v0.2.0 `music.py` score with its groove from the first frame, ducked under the voice, brought to -14 LUFS.
- **The cover** is the hook's frame, without its caption, at 1080 × 1920.
- **What the voice claims, `cut.py` checks** before it renders: each quote is still in its file, the measurement says what the voice says, the stacked meadows show the measured numbers at the moment the voice says them, the pupil has a goal while the label says it is food, and the subject lives through the hook and the end. The texts of the posts are checked by `catalog.py`: titles of at most 60 characters, X posts of at most 240 that end with a question and carry one or two hashtags.

## The shorts

| Short | Layout | What it shows |
| --- | --- | --- |
| 01 *They learned to eat from a crowd simulation* | native, then stacked | Demo's crowd teaches walking to a goal; in the meadow food takes the goal's place. The proof is the same random brain on one seed, before school (`--unschooled`) and after Demo's (`--school demo`), stacked, with the food each eats; and the tally of eight seeds |
| 02 to 10 | in `catalog.py` | Planned; their hooks wait for the user's approval |

**Short 01's measurement** (2026-12-08, `kinetra_evo --seed N --unschooled` and `--school demo`, `--seconds 30`): food eaten in 30 simulated seconds, before and after school. School gains on five seeds and loses on three; the short shows seed 5, the largest gain, and says that it was picked.

| Seed | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Before school | 447 | 526 | 19 | 336 | 14 | 107 | 338 | 447 |
| After school | 389 | 474 | 231 | 548 | 544 | 237 | 520 | 213 |

## Invariants

- Footage is the simulation's own drawing: Evo's, or a lab's clip in `docs/media`. No stock and no generated pictures; the edit draws only labels, captions and cards over it.
- Every number the voice says is checked against the findings, the code, the telemetry or the run's measurement, and a failed check stops the render. A null result may be said.
- Seeds and worlds are fixed, so two runs give the same footage and the same numbers on one machine.
- No MP4, recording or font is kept in the repository.

## Change it

| To | Change |
| --- | --- |
| Change what a short says or shows | Its `shortNN.py`; a changed line is spoken again, the others are kept. A new number gets a claim |
| Add a short | `shortNN.py` with `SHOTS`, `SCENES`, `HOOK`, `LOOP_FRAME`, `CLAIMS`, and its row in `catalog.py`; a new kind of scene or overlay is a function in `cut.py` |
| Film another lab | A shot from `kinetra_capture`, or a lab's clip in `docs/media` as the teacher card does |
| Change a text to post or the schedule | `catalog.py`; `python3 catalog.py` checks it |
| Change the look | The drawing functions in `cut.py`; the shared helpers are the v0.2.0 `edit.py`'s |
| Update the patch | Apply both patches, change `labs/evo`, and write `shorts.patch` again as the difference to the state after `director.patch` |

Pitfall: no test sees the picture. Look at a contact sheet of every scene and listen to the whole short before it goes out: a click or a subject that went wrong shows as a scene that does not match its caption.

## Tests

`python3 tools/capture/shorts/catalog.py` checks the texts to post. A render checks its claims and its safe zones before and while it draws, and stops on the first that fails. The workflow's run is the test of the release calls.

## Open points

- Shorts 02 to 10 have no script yet.
- Only Evo films with a camera that follows telemetry; the other labs' shots are their clips in `docs/media`. A later documentary camera that finds its own scenes (#647) could direct these shorts too.
