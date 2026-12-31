# Filming the v0.3.0 video

Every shot of [the v0.3.0 video](Tools-capture-releases-v0_3_0) comes out of the program itself, so anybody can film it again. This page tells how one command makes the film, and what stops it when a line is no longer true. After that it covers the first film of this version and the loose shots.

## Table of contents

- [Two films in one folder](#two-films-in-one-folder)
- [Make the film](#make-the-film)
- [The takes](#the-takes)
- [What stops the film](#what-stops-the-film)
- [Change the film](#change-the-film)
- [The loose shots](#the-loose-shots)
- [Make the first film](#make-the-first-film)
- [Why a shot can go stale](#why-a-shot-can-go-stale)
- [Change the first film](#change-the-first-film)
- [Invariants](#invariants)

[The script](Tools-capture-releases-v0_3_0) · [The first film's shots](Tools-capture-releases-v0_3_0-filming-shots) · [Its shorts](Tools-capture-shorts-v0_3_0) · [A version's video](Tools-capture-video) · [Documentation index](Home)

## Two films in one folder

- **The film, *What I hide from you*,** is made by `hidden/make.sh`.
- **The first film,** the story of one family in Evo, is made by `film.sh`, which the *Video* workflow runs. [A page of its own](Tools-capture-releases-v0_3_0-filming-shots) has its world, its cut and its twelve shots.

Both are in [the version's film folder](https://github.com/SMB-M87/Kinetra-Lab/tree/main/tools/capture/releases/v0_3_0).

## Make the film

```sh
tools/capture/setup_voice.sh                       # once: the voice, into .docs/voice
tools/capture/releases/v0_3_0/hidden/make.sh ~/hidden .docs/voice
```

The first folder is for the work; `film.mp4` and its subtitles, `film.srt`, end up there. You need ffmpeg and the font Inter (`fonts-inter`). From an empty folder it takes about an hour, or 20 minutes if the compiler has built the labs before.

```mermaid
flowchart LR
    Timeline["timeline.py: shots,<br/>lines, moments"] --> Takes["filming.py:<br/>the takes"]
    Timeline --> Voice["voice.py:<br/>the lines"]
    Timeline --> Sound["rhythm.py, score.py,<br/>mixer.py: music, effects, levels"]
    Takes --> Picture["opening.py, worlds.py:<br/>every picture"]
    Voice --> Sound
    Picture --> Film["film.mp4<br/>and film.srt"]
    Sound --> Film
```

*Takeaway:* one file holds the shots, the lines and the moments, and everything else reads it.

- **It films only what is missing.** Delete a folder in `takes`, inside the work folder, to film that take again.
- **It films the last commit.** The labs are built in a copy of the repository, `tree` in the work folder, and that copy is not refreshed. After a change to C++ or to a patch, commit, remove it with `git worktree remove --force ~/hidden/tree` and run the script again.
- **Do not edit the film's Python while it runs.** It reads those files from your own checkout.

## The takes

Each take is a scene of [the capture tool](Tools-capture-scenes) at 30 pictures per second.

| Take | From | What is filmed |
| --- | --- | --- |
| `dive` | Evo, seed 54, at 29:14 | From the whole land down into creature 822 |
| `four`, `five`, `take-six` | Skatepark, seed 1 | Tries 20, 21 and 59 of the riders' first minute |
| `other-jump` | The same minute, at 11.7 s | A ride of another rider |
| `tile-…`, 33 of them | The same minute | Every fall, from beside the place where it ends |
| `world-…`, six | All six labs | A glimpse of 0.7 s, with one slow push of the camera |
| `wrong-guess` | Reversi against STRATEGIST, seed 42 | The game after seven moves |
| `chase` | Dotio on HARD, seed 36, at 3:23 | A player steered by the tool, who cannot die. Halfway, time slows to a quarter |
| `closed-machine` | i4sim, seed 49, at 1:15 | The machine closes after six seconds, and from then on time runs at half speed |
| `night` | Evo, seed 54, at 14:11 | The hand over a creature by the fire. **Being filmed again** |
| `left-alone`, `alone-…` | The launcher and four labs | The launcher, and then each world for almost two seconds |

Two patches of its own are put on the copy only, never on the labs. `skater.patch` writes down what the riders rehearse and plays one try back, from a camera of its own. `clean.patch` takes the names, rings and plates out of Evo's picture. A capture has no mouse pointer, so the film draws one where the take says it was.

## What stops the film

- **The riders:** filming stops if they do not make 33 falls in 246 tries, or if `other-jump` shows a jump that the rider does not land.
- **The hand:** filming stops if Evo counts the world as touched.
- **A take** with more or fewer pictures than the timeline asks for.
- **The voice:** a line that takes longer than planned, or lies less than 12 dB above the other sound.

Tests check the rest before anything is filmed. `test_hidden_film.py` reads the timeline: each line falls inside its shot, cuts fall on the beat, and the numbers that are said are those that are shown. `film_takes_tests.cpp` plays Reversi, Dotio, i4sim and Evo's night without a window and counts what the lines say. `film_motion_tests.cpp` films the takes in a `graphics` build and looks at the dive and at the words that follow Dotio's player. Run them after a change to a lab.

## Change the film

| To | Change |
| --- | --- |
| Say something else | The line in `timeline.py`, with its length in seconds, and [the script](Tools-capture-releases-v0_3_0#the-script) |
| Make a shot longer | Its pictures in `timeline.py`: a multiple of the beat of its act. The take must hold them. The music follows by itself |
| Film something else | The take's scene, `film_….cpp` in the capture tool. If a line speaks of it, its test too |
| Move or restyle the words on the screen | `opening.py` for the first act, `worlds.py` for the others |

## The loose shots

These shots have a script today and can be filmed at once. Neither film has them. `stream`, `two` and the five of Reversi are [shorts](Tools-capture-shorts-v0_3_0); `energy` has no place yet.

**`two`: a child of two parents, an option.** Grazer 69 and grazer 80 stand near a fire, and grazer 94 is born from both. It needs `--bonds`, which only `kinetra_evo` has, not the version you download. Both parents look like everybody else: ring them, or nobody sees who they are.

**`stream`: a group flows around a rock.** Creatures have bodies now, by default: they walk or row, lean into a turn and swing their tails. The shot shows that at a quarter of the normal speed. Twelve creatures are on the move beside a rock when it starts, and they pass it on both sides, while the camera hangs over the rock and slowly moves away. Sixteen seconds of film are four seconds in the world. The world is seed 145, stored after 234 seconds.

**`energy`: where the energy goes.** In a world with `--ecology flow`, energy moves from light to plants, from plants to grazers and from grazers to hunters. A panel sums that up once a minute. The shot follows a hunter while such a minute ends and the panel turns over. It runs at four times the normal speed and slows down toward that moment. Twenty seconds of film are about 63 seconds in the world. The world is founded as the released one is, on seed 25 with hunters, and stored after 480 seconds. On many other seeds the hunters catch nothing in that minute. That way of counting energy is an option, off by default.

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

## Make the first film

The whole first film, into `.docs/video/v0.3.0`:

```sh
cmake --preset graphics
tools/capture/setup_voice.sh                       # once: the voice
tools/capture/capture_video.sh v0.3.0
```

It needs the same programs. The [*Video* workflow](Tools-capture-video#in-the-workflow) runs the same script. On three cores it takes about fourteen minutes, and most of that is filming.

**While you edit the text,** keep the takes and the voice in a folder of your own. A take that is already there is not filmed again, and only changed lines are spoken again. Filming that breaks off leaves no take behind, only a `.part` file that the next run overwrites, so that shot is filmed again:

```sh
KINETRA_FILM_WORK=~/film tools/capture/capture_video.sh v0.3.0
```

After a change to a shot, delete its take from that folder, or the old one is used. To see only when each line falls and over which pictures, without rendering:

```sh
KINETRA_FILM_WORK=~/film KINETRA_FILM_VOICE=.docs/voice \
    .docs/voice/venv/bin/python tools/capture/releases/v0_3_0/cut.py --timing
```

**One shot, or the loose ones,** with the scripts below it:

```sh
tools/capture/releases/v0_3_0/footage.sh build-graphics .docs/v0.3.0 stream      # a shot of Evo
tools/capture/releases/v0_3_0/reversi.sh build-graphics .docs/v0.3.0 take-back   # a shot of Reversi
```

Without a name, each films all of its shots. `footage.sh` refuses a name it does not know before it films anything, and lists the shots there are. Every shot becomes a video of 1920 by 1080 at 30 pictures per second. One of Evo also gets a file with data for every picture, such as `stream.jsonl`. `fifty` needs the font Inter and Pillow, a Python package; name a Python that has it in `KINETRA_FILM_PYTHON`. If either is missing, `footage.sh` says so before it films. The film stays out of Git.

The camera is the one of [the v0.2.0 video](Tools-capture-releases-v0_2_0#how-it-works) with [its own keys](Tools-capture-releases-v0_3_0-filming-shots#the-cameras-own-keys) on top. The script adds both patches to Evo, films, and takes them out again.

## Why a shot can go stale

The worlds of the first film grow from creatures that were taught in Evo's schools, under the rules of the day. If anyone changes a lesson or a rule, another family comes out, and perhaps nobody digs a mine. The change need not be in Evo: its schools also show scenes of other applications, such as Demo's Fleet and Swarm, so a new default there gives other lessons too.

So before filming, `footage.sh` runs checks that live the worlds without a window. Most follow the film's story: Ina's four children, the first night, the stone over the ford, the village, the sixth night, the grazer that the hand moves and the fire that its flood puts out, the fifty-seven, and the line that dies out. They read the takes from `shoot.sh` and see whether each event falls in the pictures that show it. Two more do the same for `stream` and `energy`. If one fails, nothing is filmed, and you are told to pick the scene again.

CI never runs these checks, not even on `main`. They judge a choice of scene and not the code. The [impact table](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/verify/impact.md) names them only for a change to a version's folder or to the checks themselves. To run them by hand, in a `graphics` build, where they take less than a minute (in a `dev` build several minutes):

```sh
cmake --build --preset graphics --target kinetra_evo
ctest --test-dir build-graphics -L release-shot
```

They prove what happens and when, not where it is on the screen. Only looking does that. The one exception is `stream`: a test in the ordinary set works out that its picture ends inside the world.

## Change the first film

| To | Change |
| --- | --- |
| Say something else | The line in `script.py`. The cut tells you when a line no longer fits its pictures |
| Add a shot | A `take` line in `shoot.sh`, with a `camera` line for the extra keys and a `world` line if it starts from a stored world, and a paragraph above |
| Film the stream elsewhere | Its `world` line and the place, `at`, in its `take`; then run `kinetra_capture_release_stream`. Choose a moment that also holds a few seconds earlier and later, at a rock far from the walls, or the picture shows a black strip outside the world |
| Pick the energy scene again | Its `world` line; then run `kinetra_capture_release_energy` |
| Change a shot of Reversi | Its list of beats in [reversi.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/src/scenes/reversi.cpp) |
| Change the camera | `camera.patch` for this film only; `director.patch` of v0.2.0, as [its page](Tools-capture-releases-v0_2_0#change-it) says, for both videos |

[Tests in the ordinary set](https://github.com/SMB-M87/Kinetra-Lab/tree/main/tools/capture/tests) read the shots (`test_release_shots.py`), the camera's keys (`test_release_story.py`) and the cut (`test_release_cut.py`). They fail when a shot uses an option that Evo or the camera does not know, when a patch no longer applies, or when a line cannot fit its pictures.

## Invariants

- **The film is what the lab draws.** Where the edit draws something itself, [the script](Tools-capture-releases-v0_3_0#the-script) says so. In the first film the script only moves the camera and sets the speed; `hand` also moves a grazer and floods a camp.
- **Two runs give the same film** on the same machine.
- **No recording is kept in the repository.**
