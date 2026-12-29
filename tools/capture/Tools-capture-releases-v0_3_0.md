# The v0.3.0 video

This video is still being made. While version 0.3.0 grows, each new thing that is worth showing gets a shot, so that the film is ready when the version is. The story, the voice and the music come at the end. This page tells what the film is meant to be, lists the shots so far and how to film them, and says what to do when a shot no longer shows what it should.

## Table of contents

- [The proposal](#the-proposal)
- [The shots](#the-shots)
- [Make it](#make-it)
- [Why a shot can go stale](#why-a-shot-can-go-stale)
- [Change it](#change-it)
- [Invariants](#invariants)

[A version's video](Tools-capture-video) · [Versions and their videos](Releases) · [Evo](Evo) · [Documentation index](Home)

## The proposal

Two things were decided on 29 December, with the user's leave: the question that the film asks, and its voice. That voice is Kokoro, the free one that [every video here](Tools-capture-video) speaks with. The scenes, the script and the turn of the story are still a proposal, until the user has reviewed the version. Until then only the text of the script and loose shots are made.

The question is: **can one creature become a people?** The film would follow one line in [the large world](Evo-habitats-regions), from its founder to a camp, and then show the brain that did it. These are the scenes, in order. None of them has a shot yet, except the last but one, which the capture tool can already make:

1. One founder in the large world, and her first child.
2. The first fire.
3. The first night, with the hunters at the edge of the light.
4. The way through the river.
5. The camp grows.
6. The camera backs out, from the camp to the whole world, with the land in the colors of its tribes and arrows where groups move.
7. The camera comes back down to one creature: its senses, its name plate, and [the brain at work on its body](Evo-window-zoom-brain).
8. The hand moves a creature and floods the ground.
9. Two parents and their bonds. This is an option that is [off by default](Evo-family-and-bonds), and the film says so.
10. A moment that Evo finds by itself: `evo-catch-clip` of [the capture tool](Tools-capture-scenes#a-moment-in-evo).
11. A creature of your own, sent into the open world.

The film shows what the program does when you start it, and names an option as an option. What moved to v0.4.0 is not in it; [the text of the version](Releases-v0.3.0) lists that.

## The shots

These are the shots that a script can film today. In the proposal above `stream` and the five of Reversi would go to [shorts](Tools-capture-shorts) and not into the film; `energy` has no place yet.

**`stream`: a group flows around a rock.** Creatures have bodies now, by default: they walk or row, lean into a turn and swing their tails. The shot shows that at a quarter of the normal speed. A group of 14 parts around a rock, passes on both sides and gathers again below it, while the camera hangs over the rock and slowly moves away. Sixteen seconds of film are four seconds in the world. The world is seed 29, stored after 91 seconds.

**`energy`: where the energy goes.** In a world with `--ecology flow`, energy moves from light to plants, from plants to grazers and from grazers to hunters. A panel sums that up once a minute. The shot follows a hunter while such a minute ends and the panel turns over. It runs at four times the normal speed and slows down toward that moment. Twenty seconds of film are about 63 seconds in the world. The world is founded as the released one is, on seed 1 with hunters, and stored after 480 seconds. That way of counting energy is an option, off by default.

**The `energy` shot has to be repaired first.** The statistics now open as a sheet over the lower part of the window and hide the hunter, and the panel fills only from frame 511 of 601.

Both are described in [shoot.sh](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/releases/v0_3_0/shoot.sh).

**Five shots of [Reversi](Reversi)**, the board game that is new in this version. They have a script of their own, [reversi.sh](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/releases/v0_3_0/reversi.sh), because [the capture tool](Tools-capture-scenes#a-player-for-reversi) films them and Evo's camera is not needed:

| Shot | Shows | About |
| --- | --- | ---: |
| `turn` | Three turns: the enclosed discs turn over one after another, and the opponent thinks | 7 s |
| `take-back` | A disc beside a corner loses the corner; TAKE BACK, and another move | 11 s |
| `inside` | LOOK INSIDE, then your own moves judged, then a hint | 15 s |
| `ladder` | The last moves of a won game, the end screen, and the count on the ladder one higher | 12 s |
| `look-back` | SOLVER goes through a lost game and points at the move that cost most | 16 s |

## Make it

All shots at once, into `.docs/video/v0.3.0`:

```sh
cmake --preset graphics
tools/capture/capture_video.sh v0.3.0
```

The [*Video* workflow](Tools-capture-video#in-the-workflow) runs the same script. Until the video has its story, voice and edit, the draft calls the result footage. While you work on one shot, call the scripts below it yourself. Evo's shots:

```sh
cmake --build --preset graphics --target kinetra_evo
tools/capture/releases/v0_3_0/footage.sh build-graphics .docs/v0.3.0          # all shots
tools/capture/releases/v0_3_0/footage.sh build-graphics .docs/v0.3.0 stream   # one
```

Reversi's shots need only the capture tool:

```sh
cmake --build --preset graphics --target kinetra_capture
tools/capture/releases/v0_3_0/reversi.sh build-graphics .docs/v0.3.0             # all five
tools/capture/releases/v0_3_0/reversi.sh build-graphics .docs/v0.3.0 take-back   # one
```

You need ffmpeg. Each shot of Reversi becomes a video, such as `reversi-turn.mp4`, 1920 by 1080 at 30 pictures per second. Each shot of Evo becomes a video, `stream.mp4`, and a file with data for every picture, `stream.jsonl`. The film stays out of Git.

The camera is the one of [the v0.2.0 video](Tools-capture-releases-v0_2_0#how-it-works). The script adds it to Evo, films, and takes it out again.

## Why a shot can go stale

The two worlds of Evo grow from creatures that were taught in Evo's schools. If anyone changes what those schools teach, other creatures come out, and perhaps nobody passes the rock at second 91.

So before filming, `footage.sh` grows both worlds without a window and looks. Do at least five creatures pass the rock at every second of the shot, and on both sides? Does the minute in the energy shot contain light, meals and a catch? If not, it stops and tells you to pick the scene again.

These two checks run nowhere else, not even on `main`. They judge a choice of scene and not the code. A red `main` because of a scene that nobody is filming yet would only be noise. To run them by hand:

```sh
cmake --build --preset dev --target kinetra_evo
ctest --preset dev -L release-shot
```

## Change it

| To | Change |
| --- | --- |
| Add a shot | A `take` line in `shoot.sh`, with a `world` line if it starts from a stored world, and a paragraph above |
| Film the stream elsewhere | Its `world` line and the place, `at`, in its `take`; then run `kinetra_capture_release_stream`. Choose a moment that also holds a few seconds earlier and later, at a rock far from the walls, or the picture shows a black strip outside the world |
| Pick the energy scene again | Its `world` line; then run `kinetra_capture_release_energy` |
| Change a shot of Reversi | Its list of beats in [reversi.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/src/scenes/reversi.cpp) |
| Change the camera | `director.patch` of v0.2.0, as [its page](Tools-capture-releases-v0_2_0#change-it) says. Both videos use it |

A [test](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/tests/test_release_shots.py) in the ordinary set reads `shoot.sh` and fails when a shot uses an option that Evo or the camera does not know.

## Invariants

- **The film is what the lab draws.** In Evo the camera only moves and sets the speed.
- **Two runs give the same film** on the same machine.
- **No recording is kept in the repository.**
