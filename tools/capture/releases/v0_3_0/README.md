# The v0.3.0 video

The video of version `v0.3.0`, while it is being made: the shots its steps define, filmed the way the [v0.2.0 video](../v0_2_0/README.md) films Evo, with that video's director. The story, the voice, the edit and the music come with the version; until then this folder holds only the footage.

[Capture tool](../../README.md) · [Versions and their videos](../../../../docs/releases/README.md) · [Evo](../../../../labs/evo/README.md)

## Table of contents

- [Make it](#make-it)
- [The shots](#the-shots)
- [Change it](#change-it)
- [Invariants](#invariants)

## Make it

```sh
cmake --preset graphics
cmake --build --preset graphics --target kinetra_evo
tools/capture/releases/v0_3_0/footage.sh build-graphics .docs/v0.3.0 [SHOT...]
```

`footage.sh` applies `../v0_2_0/director.patch` to Evo for this build, builds `kinetra_evo`, records every shot of `shoot.sh` (or the shots named) into the output directory as `<shot>.mp4` with its telemetry `<shot>.jsonl`, and takes the patch off again. It needs ffmpeg. The footage stays out of Git: the user records it.

## The shots

| Shot | Step | What it shows | How |
| --- | --- | --- | --- |
| `stream` | [#652](https://github.com/SMB-M87/Kinetra-Lab/issues/652) | A group streams past a rock in a world of bodies, at a quarter of real time: the creatures glide between ticks, walk and row by their gait, lean into their turns and swing their tails | Seed 7 with `--movement body`, stored at 92 s, when 17 creatures move past the rock at (0.07, −14.32) (picked again in [#713](https://github.com/SMB-M87/Kinetra-Lab/issues/713) after the schools were held: at 84 s on the old schools six passed the rock at (0, 1)); the camera holds on the rock (`follow=point`) and eases from 72 to 56 pixels a unit; `speed=0:0.25` runs 15 ticks a second, so every other frame lies between two ticks. 480 frames, 16 seconds of video and four simulated seconds |
| `energy` | [#653](https://github.com/SMB-M87/Kinetra-Lab/issues/653) | The flows panel of a world of flow: light taken, plants, grazers and hunters with litter, soil and heat beside them, and each level's efficiency, turning over at 540 s to show the whole minute before, while a hunter is followed | The release's world under `--ecology flow` (graduates, open, settling, Demo's hunters, seed 1), stored at 480 s, the start of its ninth minute and the morning of its third day; `stats=1` shows the statistics and the panel, which counts whole minutes from there; `follow=hunter` at zoom 40, four times real time for 420 frames, easing to real time by frame 450 as the minute ends: 600 frames, 20 seconds of video and about 63 of the world |

## Change it

The stream and the energy shot grow from today's founders, so it moves whenever their schools change: [#633](https://github.com/SMB-M87/Kinetra-Lab/issues/633)'s curriculum and [#651](https://github.com/SMB-M87/Kinetra-Lab/issues/651) step 4's holding of the schools change it. [#713](https://github.com/SMB-M87/Kinetra-Lab/issues/713) held the schools and picked the stream's time and rock again on its seed, so `kinetra_capture_release_stream` passes; [#644](https://github.com/SMB-M87/Kinetra-Lab/issues/644) may still pick the stream and the energy scene again with the rest of its scenes, and runs both slow checks before the shots are filmed. The energy check grows the world to the minute that turns over in the shot and requires light taken, meals and catches in it: `ctest --preset dev -R kinetra_capture_release_energy`. That check is labelled `slow` and is not in the default run; the shot tests that read `shoot.sh` always run.

| To | Change |
| --- | --- |
| Add a shot | A `take` line in `shoot.sh`, with a `world` line if it starts from a stored world, and a row above. The [release shot tests](../../tests/test_release_shots.py) hold it to the keys and follow modes the director reads and to the options `kinetra_evo` knows |
| Film the stream elsewhere | Its `world` line and the `at` of its `take`. `kinetra_capture_release_stream` grows the world headless and requires a rock at `at` with five or more creatures moving past it within three units of its edge: `ctest --preset dev -R kinetra_capture_release_stream` |
| Change the director | `../v0_2_0/director.patch`, as its [README](../v0_2_0/README.md#change-it) says; both videos use it |

## Invariants

- Footage is Evo's own drawing: the director only moves the camera and sets the speed.
- Seeds and worlds are fixed, so two runs give the same footage on one machine.
- No recording is kept in the repository.
