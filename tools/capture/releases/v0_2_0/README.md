# The v0.2.0 video

The video of version `v0.2.0`: just under four minutes that pitch what is new in Evo, told by Kinetra as one story. Its thread is the question of the version, *can these creatures build something that outlives them?* The hook asks it over a mine. The goal card splits it into three parts: a camp, know-how and a world. Each chapter answers one part, and the first two follow the same tribe from its first fire to that mine, 45 generations later. The shared world turns it around: the best-trained tribe loses. The brain and the experiments are the search for why. An answer card closes the question part by part, and the next version raises the stakes before the viewer gets their turn. Labels follow the creatures and camps they name ([issue 487](https://github.com/SMB-M87/Kinetra-Lab/issues/487)).

[Capture tool](../../README.md) · [Versions and their videos](../../../../docs/releases/README.md) · [Evo](../../../../labs/evo/README.md)

## Table of contents

- [Make it](#make-it)
- [How it works](#how-it-works)
- [Change it](#change-it)
- [Invariants](#invariants)

## Make it

```sh
cmake --preset graphics
tools/capture/setup_voice.sh                       # once: the voice
tools/capture/capture_tour.sh --version v0.2.0     # or: tools/capture/releases/v0_2_0/film.sh BUILD OUT.mp4 VOICE
```

It needs ffmpeg, the voice of `setup_voice.sh`, and the Inter and JetBrains Mono fonts (`fonts-inter`, `fonts-jetbrains-mono`). On four cores the footage takes about three minutes, the voice one and the edit ten. Set `KINETRA_FILM_WORK` to a directory to keep the footage and the voice between runs; `edit.py --preview SCENE...` then renders only those scenes into `preview.mp4` there. The [*Tour* workflow](../../../../.github/workflows/tour.yml) runs it for a run with the version `v0.2.0` and for the tag.

Next to the video it writes the title, the description with its chapter list, the transcript (`tour_text.py` reads the upload texts from its `youtube` key), subtitles as `.srt` for the upload, and the thumbnail.

## How it works

```mermaid
flowchart LR
    Patch[director.patch on Evo's recording loop] --> Shoot[shoot.sh: footage and telemetry]
    Story[story.py: scenes, lines, labels] --> Speak[speak.py: Kokoro voice]
    Story --> Edit[edit.py: timeline, motion graphics]
    Shoot --> Edit
    Speak --> Edit
    Music[music.py: score, ducked under the voice] --> Edit
    Edit --> Video[video, texts, subtitles]
    Shoot --> Thumb[thumbnail.py]
```

*Takeaway:* Evo films itself, directed; the story is the one place that says what is said and labeled; the edit takes every time from the spoken lines and every position from the telemetry.

- **The director.** `director.patch` adds `labs/evo/include/evo/film/director.inc` and hooks it into `evo::record` and the window size: while `EVO_FILM` is set, Evo films 1920 × 1080 at 30 frames per second, moves the camera after each frame so that it follows a subject smoothly (a creature that carries, pulls a cart, knows the most crafts, or a camp with a fire or an industry), eases zoom and speed between keyframes, clicks where a shot asks (select, name, the hand), and writes one JSON line per frame with where the subject and the camps nearby are on screen, what they hold, the census and the tally. `film.sh` applies the patch for the render and takes it off again, so Evo's code stays as it is.
- **The shots.** `shoot.sh` stores three worlds (seed 1 at 85 s, just before its first fire; seed 1 at 1650 s, an industrial camp; the open world ten minutes on) and records eleven shots from them and from the open world as released.
- **The timeline.** A scene lasts as long as its lines, spoken one after another with a short pause. `sync` puts a frame of the footage under a line, so "and then, a fire catches" falls on the frame the camp's fire starts in the telemetry.
- **Motion graphics.** Labels are drawn where the telemetry puts their subject in that frame, so they move with it: what a grazer carries and that it delivered, the camp's pile counting up, the parts of a camp, the crafts a grazer knows. Chapter cards, a lower third, the tribes' bars that morph from minute 10 to minute 20, the craft ladder, a push-in on the brain panel with what goes in and what comes out, and drawn cards for the title, the question, the launcher, the experiments, the answer, the roadmap and the end. Labels point away from their camp's center, so they never cross.
- **Sound.** `music.py` synthesizes a slow progression in A minor (pad, bass, pluck, a light pulse after the title, a swell and a low hit on each chapter card) and ducks it by about 12 dB under the voice; the result is brought to -14 LUFS.
- **What the voice claims, the edit checks** before it renders: a grazer of generation 45 that knows all seven crafts when the voice says so, the open world's 107 grazers in tribes of 51, 6, 29 and 21 at minute 10 and 117 in 0, 0, 20 and 97 at minute 20, the fire inside the build scene, a creature selected and the camera locked while the brain is explained, and food scattered by the hand. The numbers of the duels, the calls and diligence come from [Evo's findings](../../../../labs/evo/findings.md).

## Change it

| To | Change |
| --- | --- |
| Change what is said or labeled | `story.py`; the voice of a changed line is made again, the others are kept. A new line should answer the question of the video or lead to the next scene; a card that times its parts by lines (`goal`, `answer`, `next`) shows one part per line |
| Film a shot otherwise | Its line in `shoot.sh` (`follow`, `zoom`, `speed`, `subject`, clicks, `frames`); a new way to choose a subject is a mode in `director.inc` |
| Change the look | The drawing functions and colors in `edit.py`; the thumbnail in `thumbnail.py` |
| Update the patch | Apply it, change `labs/evo`, and write it again with `git diff -- labs/evo > director.patch` (with `director.inc` added with `git add -N`) |

Pitfall: no test sees the picture. Render the scenes you changed with `--preview` and look at their frames.

## Invariants

- Footage is Evo's own drawing; the edit adds only what is drawn over it and cuts. A label shows what the telemetry says is there in that frame.
- Seeds and worlds are fixed, so two runs give the same footage on one machine.
- No recording or font is kept in the repository: the music is synthesized and the fonts are installed.
