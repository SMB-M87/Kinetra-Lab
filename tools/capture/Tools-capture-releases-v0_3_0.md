# The v0.3.0 video

This video is still being made. While version 0.3.0 grows, each new thing that is worth showing gets a shot, so that the film is ready when the version is. The story, the voice and the music come at the end. This page lists the shots so far, how to film them, and what to do when a shot no longer shows what it should.

## Table of contents

- [The shots](#the-shots)
- [Make it](#make-it)
- [Why a shot can go stale](#why-a-shot-can-go-stale)
- [Change it](#change-it)
- [Invariants](#invariants)

[A version's video](Tools-capture-video) · [Versions and their videos](Releases) · [Evo](Evo) · [Documentation index](Home)

## The shots

**`stream`: a group flows around a rock.** Creatures have bodies now: they walk or row, lean into a turn and swing their tails. The shot shows that at a quarter of the normal speed. The camera hangs over a rock and slowly comes closer while 17 creatures pass it. Sixteen seconds of film are four seconds in the world. The world is seed 7 with `--movement body`, stored after 92 seconds.

**`energy`: where the energy goes.** In a world with `--ecology flow`, energy moves from light to plants, from plants to grazers and from grazers to hunters. A panel sums that up once a minute. The shot follows a hunter while such a minute ends and the panel turns over. It runs at four times the normal speed and slows down toward that moment. Twenty seconds of film are about 63 seconds in the world. The world is the released one, seed 1, stored after 480 seconds.

Both are described in [shoot.sh](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/releases/v0_3_0/shoot.sh).

## Make it

```sh
cmake --preset graphics
cmake --build --preset graphics --target kinetra_evo
tools/capture/releases/v0_3_0/footage.sh build-graphics .docs/v0.3.0          # all shots
tools/capture/releases/v0_3_0/footage.sh build-graphics .docs/v0.3.0 stream   # one
```

You need ffmpeg. Each shot becomes a video, `stream.mp4`, and a file with data for every picture, `stream.jsonl`. The film stays out of Git.

The camera is the one of [the v0.2.0 video](Tools-capture-releases-v0_2_0#how-it-works). The script adds it to Evo, films, and takes it out again.

## Why a shot can go stale

Both worlds grow from creatures that were taught in Evo's schools. If anyone changes what those schools teach, other creatures come out, and perhaps nobody passes the rock at second 92.

So before filming, `footage.sh` grows both worlds without a window and looks. Do at least five creatures pass the rock? Does the minute in the energy shot contain light, meals and a catch? If not, it stops and tells you to pick the scene again.

These two checks run nowhere else, not even on `main`. They judge a choice of scene and not the code. A red `main` because of a scene that nobody is filming yet would only be noise. To run them by hand:

```sh
cmake --build --preset dev --target kinetra_evo
ctest --preset dev -L release-shot
```

## Change it

| To | Change |
| --- | --- |
| Add a shot | A `take` line in `shoot.sh`, with a `world` line if it starts from a stored world, and a paragraph above |
| Film the stream elsewhere | Its `world` line and the place, `at`, in its `take`; then run `kinetra_capture_release_stream` |
| Pick the energy scene again | Its `world` line; then run `kinetra_capture_release_energy` |
| Change the camera | `director.patch` of v0.2.0, as [its page](Tools-capture-releases-v0_2_0#change-it) says. Both videos use it |

A [test](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/tests/test_release_shots.py) in the ordinary set reads `shoot.sh` and fails when a shot uses an option that Evo or the camera does not know.

## Invariants

- **The film is what Evo draws.** The camera only moves and sets the speed.
- **Two runs give the same film** on the same machine.
- **No recording is kept in the repository.**
