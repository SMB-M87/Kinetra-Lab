# Filming the v0.3.0 video

Every shot of [the v0.3.0 video](Tools-capture-releases-v0_3_0) comes out of the program itself, so anybody can film it again and get the same picture. This page lists the shots with the world, the second and the camera of each. It also tells how to make the shots that already have a script, and how to count the film's figures yourself.

## Table of contents

- [The world of the film](#the-world-of-the-film)
- [What the camera cannot do yet](#what-the-camera-cannot-do-yet)
- [The shots of the film](#the-shots-of-the-film)
- [Count it yourself](#count-it-yourself)
- [The loose shots](#the-loose-shots)
- [Make it](#make-it)
- [Why a shot can go stale](#why-a-shot-can-go-stale)
- [Change it](#change-it)
- [Invariants](#invariants)

[The script](Tools-capture-releases-v0_3_0) · [Its shorts](Tools-capture-shorts-v0_3_0) · [A version's video](Tools-capture-video) · [Documentation index](Home)

## The world of the film

Almost the whole film is one hour in one world. It is the world that ONE LINE in the launcher starts, with one seed chosen. A run you play [stops at the first field](Evo-playing-end#which-worlds-end), at 9:17 in this world; a film goes on past it.

```sh
line="--graduates --settle --one-founder --habitat regions --seed 50"
```

The founder is Ina. These are the moments the film needs, in minutes and seconds of the world's time. One second is 60 ticks.

| When | What |
| --- | --- |
| 0:09.4 | Her first child |
| 1:30.0 | She dies |
| 4:00 and 4:06.3 | Nightfall, and the first fire |
| 5:13.1 and 5:24.5 | Grazer 124 picks up stone, and starts a camp with it at (19.8, 7.8), by the ford |
| 7:26.6, 9:17.0, 11:27.6 | The first hut, field and cart |
| 17:02.1, 17:46.1, 18:54.0 | Kiln, engine and mine, all in the camp at (1.1, −4.8) |
| 28:51.5 | Grazer 942 is born |
| 29:00 to 30:00 | The sixth night, with eight hunters. The last fire goes out at 29:57.4 |
| 30:21.5 | 942 dies |
| 39:00 | Fifty-seven alive, all from 942 |

**Never store this world and load it again.** A loaded world gets newcomers and is no longer the story of one line. So each shot starts at zero and runs fast to its moment: `speed=0:705,10:705,11:1` spends ten pictures on almost four minutes and then goes on at normal speed. Cut those first pictures off. A film of 33 minutes made this way had as many grazers at each of 201 moments as the same hour without a window.

## What the camera cannot do yet

In a world of one line the game itself selects the oldest of the family and holds the camera on it. The director of [the v0.2.0 video](Tools-capture-releases-v0_2_0#how-it-works) then only zooms: its `follow` does nothing. These keys have to be added to `director.inc` in `director.patch` first. Each was tried out for this list, in a copy that is not in the repository.

| Key | Does | Calls |
| --- | --- | --- |
| `free=F` | Lets go of the line at picture F. From then on `follow` and `at` work. Use 1 or later, because the game takes hold after picture 0 | `clear_selection()` |
| `take=F:ID,…` | Holds the camera on creature ID from picture F | `follow(id)` |
| `go=F:X:Y` | Moves the point that `follow=point` looks at | the director's own point |
| `lab=F`, `play=F` | Switches to LAB or back to PLAY | `set_view` |
| `move=F:ID:X:Y` | The hand puts creature ID down at a place | `touch(HandTool::move, …)` |
| `flood=F:X:Y` | The hand floods that place | `touch(HandTool::flood, …)` |

The hand's menu and its ring do not show this way, only what the hand does.

## The shots of the film

Every `take` below is written as in [shoot.sh](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/releases/v0_3_0/shoot.sh): a name, the camera, and what Evo gets. Add `--seconds 60 --speed 1` to each. A number of pictures counts from the start of the take, at 30 per second. Unless it says otherwise, the take was run once and looked at in a few stills, not as a film.

### `founder`: Ina's ninety seconds

```sh
take founder "follow=none zoom=0:44 speed=0:1,900:1,901:12,1040:12,1041:1 frames=1200" $line
```

- **Seen:** Ina walks alone. The child comes at picture 283. From 900 to 1040 the clock runs twelve times as fast. At 1160 she is gone, and the name passes to her first child, so cut there or the plate changes under the voice.
- **Carries:** *Ninety seconds*, all of it.

### `night`: the first fire

```sh
take night "follow=point at=-12.1,-14.0 free=1 zoom=0:30 speed=0:660,10:660,11:1 frames=1350" $line
```

- **Seen:** the camp in daylight. Night falls at picture 610 and the fire catches at 800. The six are caught between about 834 and 1091; not every one of them is inside the picture.
- **Carries:** *The first night*, and "So that's it" over the last seconds.

### `fifty`: a drawing

- **Seen:** two groups of fifty dots on a drawn map, in Evo's colors: one in the meadow, one in the west at the rift. All of them light up, then forty-seven and three get a hut. The river appears at the word.
- **From:** the counts of `--start meadow` and `--start rift`, seeds 1 to 50. See [below](#count-it-yourself).
- **Carries:** "I started fifty families" up to "across the river". It has not been made.

### `walk`: the first stone

```sh
take walk "follow=none zoom=0:34 speed=0:850,10:850,11:1 take=25:124 frames=1300" $line
```

- **Seen:** grazer 124, just born, walks to the river and slides south along the bank. It is still dark until picture 510. It has stone at 903 and lays it down at 1245, on the near side by the ford, where a new camp starts.
- **Carries:** "This one is ten seconds old" from picture 300 on, and "home knows the way" after 1245. Between them the shot can run at double speed.

### `village`: fifteen minutes in sixteen seconds

```sh
take village "follow=point at=1.1,-4.8 free=1 zoom=0:40,200:40,400:26 speed=0:1200,10:1200,11:1,30:48,500:48,501:1 frames=560" $line
```

- **Seen:** the camp that later gets the mine. Huts, a field, a cart, and at picture 482 the mine. At this speed each creature draws a bar behind it. If that disturbs, film slower and drop pictures in the edit.
- **Carries:** *A village*, up to "That's why I'm showing it to you".

### `backout`: from the village to the land and down to one

```sh
take backout "follow=point at=1.1,-4.8 free=1 smooth=3 zoom=0:28,70:28,250:2.4,480:2.4,700:200 speed=0:4980,10:4980,11:4,491:4,492:1,716:1,730:0.33 take=510:939,718:942 frames=1500" $line
```

- **Seen:** the camera backs out until the land is one colored area, holds, and drops onto grazer 939. At picture 718 its child 942 is born and the camera takes that one. From 730 on, time runs at a third. The lines, the plate and the brain on the body are all there. Night falls near 1470.
- **Uses no click:** the zoom is the camera's, not a press on the bar with WORLD, REGION, CAMP and CREATURE. A press there glides by itself in a second and a half, which is too fast for this.
- **Carries:** "Twenty-three camps" up to "a nice place to stop", and then *One of them*.

### `sixth`: the night

```sh
take sixth "follow=point at=0,0 free=1 zoom=0:200,60:200,280:28,560:28,800:9 speed=0:5195,10:5195,11:1,560:1,570:3,1015:3,1030:1 take=11:942 frames=1200" $line
```

- **Seen:** from 942 the camera rises until all camps are in view, and the fires go out one by one. The eight hunters walk in at picture 260. From 570 to 1015 the clock runs three times as fast. A fire is out at 468, one is lit again at 630, and then they go for good: three left at 740, two at 861, one at 990, none at 1077. Day breaks at 1154.
- **Carries:** *The sixth night*. The word "Eight" falls between 1077 and 1170: by then only eight are alive, and at 1178 the next child is born.

### `after`: 942 and the ones that come from it

```sh
take after "follow=point at=-10,-5 free=1 zoom=0:44,970:44,1100:9 speed=0:5370,10:5370,11:1,975:1,1000:36,1440:36,1441:1 take=11:942 frames=1500" $line
```

- **Seen:** the last seconds of the night, then children at pictures 334, 340, 508 and 883. 942 dies at 955. From 1000 on, eight minutes pass in fifteen seconds. Picture 1423 is minute 39; at the end of the take there are 49, because the number falls again.
- **Say "fifty-seven" at picture 1423**, or draw the number there.
- **Carries:** *Again*, all of it.

### `hand`: pick one up, then flood a camp

```sh
take hand "follow=point at=2.5,-6.3 free=1,241 lab=1 zoom=0:40 speed=0:1455,10:1455,11:1 take=30:187 move=90:187:8:10 go=240:19.8:7.8 flood=330:19.8:7.8 frames=700" $line
```

- **Seen:** in LAB, grazer 187 stands somewhere else from picture 90 on. The camera goes to the camp beside the ford, and at 330 the water rises and the fire is out. The panel WORLD RULES covers a corner; `close_panel()` closes it.
- **Carries:** "You can interfere".

### `catch`: what CINEMA finds

- **Made by** the scene `evo-catch-clip` of [the capture tool](Tools-capture-scenes#a-moment-in-evo), which exists. It was not filmed again for this list.
- **Carries:** "press C".

### `two`: a child of two parents, an option

```sh
take two "follow=none zoom=0:60 speed=0:940,10:940,11:1 take=12:69,130:94 frames=420" $line --bonds
```

- **Seen:** grazer 69 and grazer 80 near a fire. At picture 61 grazer 94 is born from both. With `--bonds` this is another life than the rest of the film, so the caption OPTION, OFF BY DEFAULT stays on the whole shot. Both parents look like everybody else: ring them in the edit, or nobody sees who they are.
- **Carries:** "There's an option for two".

### `send`: eight copies in the open world

```sh
echo "Ina $(kinetra_evo $line --seconds 2400 --code | tail -1)" > ina.evo
take send "follow=camp tribe=4 zoom=0:24 frames=300" --open-world --send ina.evo
```

- **Seen:** blue is Ina's line, among four other colors, with the panel INA'S LINE. This line is the one of eight tries that did last: 30 alive after half an hour. Sent at minutes 10, 15, 19, 30 and 60, and twice near 9:17, it was gone within seven minutes. Without `free` the camera may hold on to the newcomer.
- **Carries:** "send one of yours".

### `last`: another founder

```sh
take last "follow=none zoom=0:44 speed=0:1 frames=240" --graduates --settle --one-founder --habitat regions --seed 1
```

- **Seen:** another founder in an empty meadow. Her name shows; cover it or let it stand.
- **Carries:** "There. That's yours."

## Count it yourself

The film's hour, with a line in a file for every birth, death, fire and trip:

```sh
kinetra_evo $line --seconds 3600 --observe seed-50
```

`lineage.jsonl` names the parent of everyone who is born, so it answers who descends from grazer 942. `tribes.jsonl` counts the living and `events.jsonl` has the crafts. For the fifty families, run seeds 1 to 50 and add `--start rift` for the ones in the west. An hour takes a few seconds.

## The loose shots

These shots have a script today and can be filmed at once. None is in the film. `stream` and the five of Reversi are [shorts](Tools-capture-shorts-v0_3_0); `energy` has no place in the film.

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

The [*Video* workflow](Tools-capture-video#in-the-workflow) runs the same script. Until the video has its voice and edit, the draft calls the result footage. While you work on one shot, call the scripts below it yourself. Evo's shots:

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
