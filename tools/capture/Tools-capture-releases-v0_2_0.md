# The v0.2.0 video

The video of version 0.2.0 takes about seven minutes and shows what was new in Evo, the lab in which small creatures live, learn and settle. It tells one story, around one question: *can these creatures build something that outlives them?* Everything in it is made by scripts, from the film to the voice and the music. This page explains how, because later videos and the [shorts](Tools-capture-shorts) build on the same parts.

## Table of contents

- [The story](#the-story)
- [Make it](#make-it)
- [How it works](#how-it-works)
- [Change it](#change-it)
- [Invariants](#invariants)

[A version's video](Tools-capture-video) · [Versions and their videos](Releases) · [Evo](Evo) · [Documentation index](Home)

## The story

The video opens above a mine and asks its question there. Then it splits the question in three: a camp, knowledge, and a world. Each chapter answers one part. The first two follow the same tribe from its first fire to that mine, 45 generations later.

Whatever you need to follow along is explained at the moment you would ask. Where do their brains come from? From lessons in the other labs, and then from evolution. What outlives a creature at all? Its genes, what it taught others, and the saved world.

Then the story turns. In the shared world every school sends its best, and luck decides who survives. The last part looks for reasons, in the brain and in experiments, and answers the question piece by piece. It ends with what is still open and asks what the viewer would try.

## Make it

```sh
cmake --preset graphics
tools/capture/setup_voice.sh                       # once: the voice
tools/capture/capture_tour.sh --version v0.2.0
```

You need ffmpeg and the fonts Inter and JetBrains Mono (`fonts-inter`, `fonts-jetbrains-mono`). On four cores the filming takes about four minutes, the voice one and the edit about twenty.

While you work on it, set `KINETRA_FILM_WORK` to a folder, so that film and voice are kept between runs. `edit.py --preview SCENE...` then renders only the scenes you name.

Beside the video you get its title, a description with the chapters, a transcript, subtitles and a thumbnail.

## How it works

```mermaid
flowchart LR
    Patch["director: moves<br/>Evo's camera"] --> Shoot["film, with data<br/>for every picture"]
    Story["story: scenes,<br/>lines, labels"] --> Speak["voice"]
    Story --> Edit["edit"]
    Shoot --> Edit
    Speak --> Edit
    Music["music, softer<br/>under the voice"] --> Edit
    Edit --> Video["video, texts,<br/>subtitles"]
```

*Takeaway:* `story.py` is the only place that says what is told. The edit takes every moment from the spoken lines and every position from the film's data.

**The camera.** Nobody knows beforehand where a creature will walk, so the camera has to follow by itself. A patch on Evo, `director.patch`, adds such a camera for the time of filming only. It follows a subject, for instance a creature that carries something or a camp with a fire. It zooms smoothly and clicks where a shot asks for it. For every picture it also writes down what is where. `film.sh` puts the patch on and takes it off again.

**The shots.** `shoot.sh` first makes three worlds and stores them: one just before its first fire, one with a working mine, and the open world after ten minutes. It films twelve shots from those and from the open world as released. One plays at normal speed and then ninety times as fast; the clocks in the picture show both times.

**The timing.** A scene lasts as long as what is said in it. When a word must meet a moment, `sync` puts that moment under it. So "and then, a fire catches" is heard when the data says that the fire was lit.

**The labels** stand where the data says that their subject is, so they move with it. They show what a creature carries, how a camp's pile grows, and what each part of a camp is.

**The music** is computed too (`music.py`): slow chords with a light pulse, made quieter under the voice.

**The facts.** Before it renders, the edit checks what the voice claims against the data. If the voice says that a creature of generation 45 knows all seven crafts, there must be one at that moment. Numbers from experiments come from [Evo's findings](Evo-findings).

## Change it

| To | Change |
| --- | --- |
| Say or label something else | `story.py`; only changed lines are spoken again |
| Film a shot differently | Its line in `shoot.sh`: what to follow, how close, how fast, where to click |
| Choose a subject in a new way | A new mode in `director.inc`, which the patch adds |
| Change the look | The drawing functions and colors in `edit.py`; the thumbnail in `thumbnail.py` |
| Update the patch | Apply it, change `labs/evo`, add `director.inc` with `git add -N`, and write it again with `git diff -- labs/evo > director.patch` |

A new line should answer the video's question or lead to the next scene. Some title cards show one part per line, so an extra line there needs an extra part.

**A change to Evo can break the patch.** It changes Evo's own files, `main.cpp` and `recording.cpp` among them, so it only fits as long as the lines around its changes stay the same. A [test](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/tests/test_release_shots.py) in the ordinary set puts this patch and then the [shorts' patch](Tools-capture-shorts-script#filming-evo) on a copy of the files, and another compiles the changed files with both. When one fails, repair the patch in the same pull request as the change to Evo. Otherwise the next video cannot be filmed.

No test sees the picture. Render the scenes you changed with `--preview` and look at them.

## Invariants

- **The film is what Evo draws.** The edit cuts it and draws labels over it. A label only says what the data shows for that moment.
- **Two runs give the same film** on the same machine, because the worlds and their random starts are fixed.
- **No recording or font is kept in the repository.**
