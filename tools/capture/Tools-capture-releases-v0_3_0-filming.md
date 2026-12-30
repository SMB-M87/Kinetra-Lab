# Filming the v0.3.0 video

Every shot of [the v0.3.0 video](Tools-capture-releases-v0_3_0) comes out of the program itself, so anybody can film it again and get the same picture. This page lists the shots with the world, the second and the camera of each. It also tells how to make the shots that already have a script, and how to count the film's figures yourself.

## Table of contents

- [The world of the film](#the-world-of-the-film)
- [The camera's own keys](#the-cameras-own-keys)
- [The shots of the film](#the-shots-of-the-film)
- [Count it yourself](#count-it-yourself)
- [The cut](#the-cut)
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

## The camera's own keys

In a world of one line the game itself selects the oldest of the family and holds the camera on it. The director of [the v0.2.0 video](Tools-capture-releases-v0_2_0#how-it-works) then only zooms: its `follow` does nothing. A second patch, `camera.patch` in [the film's folder](https://github.com/SMB-M87/Kinetra-Lab/tree/main/tools/capture/releases/v0_3_0), goes over that director and adds the keys below. A shot gives them on a line of its own, `camera NAME "…"`, beside its `take` line. The script passes them to Evo in `EVO_CAMERA`.

In every key, F is the number of the picture at which it happens. Give several with commas between them.

| Key | Does |
| --- | --- |
| `free=F` | Lets go of the line. From then on `follow` and `at` work. Use 1 or later, because the game takes hold after picture 0 |
| `take=F:ID` | Holds the camera on creature ID |
| `go=F:X:Y` | Moves the point that `follow=point` looks at |
| `lab=F`, `play=F` | Switches to LAB or back to PLAY |
| `rules=F`, `close=F` | Closes the panel WORLD RULES, or the panel of a creature |
| `click=F:X:Y` | Clicks at that place in the window |
| `move=F:ID:X:Y` | The hand puts creature ID down at a place |
| `flood=F:X:Y` | The hand floods that place |

The hand's menu and its ring do not show this way, only what the hand does. The hand keeps the game's own rules: if the game refuses a `move` or a `flood`, for example because the creature is no longer alive, filming stops and shows the reason.

## The shots of the film

The lines below are those of [shoot.sh](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/releases/v0_3_0/shoot.sh). `$line` is the world above, `$another` the same with seed 1, and `$real` is `--seconds 60 --speed 1`. Pictures are counted from the start of the take, at 30 per second. The first ten run fast to the moment, and the cut leaves them out.

### `founder`: Ina's ninety seconds

```sh
camera founder "free=1158"
take founder "follow=none zoom=0:44 speed=0:1,900:1,901:12,1040:12,1041:1 frames=1290" $line $real
```

- **Seen:** Ina walks alone. The child comes at picture 283. From 900 to 1040 the clock runs twelve times as fast. At 1158 the camera lets go, and at 1160 she is gone; it stays with her body.
- **Carries:** *Ninety seconds*, all of it.

### `night`: the first fire

```sh
camera night "free=1 go=1050:-18.5:18,1400:-12.1:-14"
take night "follow=point at=-12.1,-14.0 smooth=2 zoom=0:30,1050:30,1150:42,1380:42,1440:30 speed=0:660,10:660,11:1,800:1,830:0.62,1130:0.62,1150:0.5,1320:0.5,1380:1 frames=1650" $line $real
```

- **Seen:** the camp in daylight. Night falls at picture 610, and the fire catches at 800. At 1050 the camera goes to the hunters in the dark, in slow motion. All six are caught within the take, five of them in view. From 1430 on it is back at the fire.
- **Carries:** *The first night*.

### `village`: twelve minutes in sixteen seconds

```sh
camera village "free=1"
take village "follow=point at=1.1,-4.8 zoom=0:40,200:40,400:26,500:26,640:54 speed=0:1200,10:1200,11:1,30:48,500:48,501:1 frames=800" $line $real
```

- **Seen:** the camp that later gets the mine. The first field in the world is at picture 122, the first cart at 225 in a camp at the right edge. The camp in the middle gets its kiln at 413, its engine at 441 and its mine at 483. Then the camera goes close. At this speed each creature draws a bar behind it.
- **Carries:** *A village*, up to "That's why I'm showing it to you".

### `backout`: from the village to the land and down to one

```sh
camera backout "free=1 take=510:939,718:942"
take backout "follow=point at=1.1,-4.8 smooth=3 zoom=0:28,70:28,250:4.2,480:4.2,700:200,790:200,900:640,1400:640,1600:200 speed=0:4980,10:4980,11:4,491:4,492:1,716:1,730:0.27 frames=1740" $line $real
```

- **Seen:** the camera backs out until the land is one colored area, holds from 250 to 480, and drops onto grazer 939. At picture 718 its child 942 is born and the camera takes that one. From 730 on, time runs at 0.27 of its speed. The brain on the body can be read from about 900 to 1400. Night falls at 1656.
- **Carries:** "Twenty-three camps" up to "a nice place to stop", and then *One of them*.

### `sixth`: the night

```sh
camera sixth "free=1 take=11:942"
take sixth "follow=point at=0,0 zoom=0:200,60:200,300:13,700:10 speed=0:5195,10:5195,11:1,560:1,570:3,1015:3,1030:1,1077:1,1090:0.5 frames=1255" $line $real
```

- **Seen:** from 942 the camera rises until all camps are in view, and the fires go out one by one. The light goes at picture 260 and the eight hunters walk in. From 570 to 1015 the clock runs three times as fast. The last fire is out at 1077. From 1047 on, eight are alive. Day breaks at about 1226, and the take ends before the next child.
- **Carries:** *The sixth night*. "Eight" falls at 1137.

### `after`: 942 and the ones that come from it

```sh
camera after "free=1 take=11:942"
take after "follow=point at=-10,-5 zoom=0:44,1050:44,1184:10,1420:10,2300:14 speed=0:5370,10:5370,11:1,1054:1,1086:44.5,1416:44.5,1450:0.05,1500:0.05,1510:0.0167,1740:0.0167,1760:0.6 frames=2300" $line $real
```

- **Seen:** the last seconds of the night, then children at pictures 334, 340, 508 and 883. 942 dies at 955, and the camera stays for three seconds. Then more than eight minutes pass in thirteen seconds. From 1486 to 1759 the world almost stands still, with 57 alive. At 1760 night falls, and the count in the film's data jumps to 65: those are the same 57 and eight hunters.
- **Carries:** *Again*, all but the drawing. Say "fifty-seven" while they are 57.

### `tree`: a drawing

- **Seen:** the fifty-seven of minute 39 in a row. From picture 30 on, lines climb to the births of their parents, and in picture 168 the last one reaches grazer 942. From there the tree lights up again, down to all fifty-seven by picture 216. Height is time: the row is minute 39, and the top is 28:51.
- **From:** `tree.py` draws it from `tree.json`: the living at tick 140400 and everyone they descend from, 110 creatures. It is the lineage of the film's hour, [as you can count it yourself](#count-it-yourself).
- **Carries:** "So I looked up their parents" up to "All fifty-seven come from that one".

### `hand`: pick one up, then flood a camp

```sh
camera hand "lab=1 free=1 rules=1 click=12:87:1053,16:171:1053,33:1620:123 take=30:187 close=36 move=120:187:12:-1 go=240:19.8:7.8 flood=330:19.8:7.8"
take hand "follow=point at=7,-2 zoom=0:48 speed=0:1455,10:1455,11:1 frames=600" $line $real
```

- **Seen:** in LAB, grazer 187 stands somewhere else from picture 120 on. The camera goes to the camp beside the ford, and at 330 the water rises and the fire is out. The clicks before picture 60 clear the window, so the cut starts after them.
- **Carries:** "You can interfere".

### `last`: another founder

```sh
take last "follow=none zoom=0:44 speed=0:0.65 frames=315" $another $real
```

- **Seen:** Yara again, alone in an empty meadow. The take runs at 0.65 of the speed and ends before her first child.
- **Carries:** "There. That's yours."

### The other labs

Four shots are filmed by [the capture tool](Tools-capture-scenes), because Evo's camera is not needed. [labs.sh](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/releases/v0_3_0/labs.sh) turns their scenes into takes of 1920 by 1080:

| Shot | Scene | Seen |
| --- | --- | --- |
| `skate` | `film-riders-clip` | Skatepark in [WATCH](Skatepark-watch), from its first second, with the drone behind rider 1. That one jumps off a small ramp at picture 85. At 245 the scene skips to half a minute into the ride, where the rider comes down the bank backwards, clears the wall and a box in one leap, and lands. The film leaves out 245 to 271, in which the rider hardly moves |
| `reversi-inside` | `reversi-inside-clip` | A game against STRATEGIST. LOOK INSIDE goes on at picture 30, your own moves are judged from 165, and SOLVER gives a hint from 300, which the film leaves out |
| `rush` | `film-rush-hour-clip` | Demo's RUSH HOUR from its eleventh second. The door turns green at picture 30, and the crowds pass each other in the gap |
| `end` | `film-end-screen-clip` | Dotio, a second and a half before the player dies. The card is there from about picture 100, and its killcam starts to play. It is filmed at 1280 by 720 and enlarged, or the card is too small to read |

## Count it yourself

The film's hour, with a line in a file for every birth, death, fire and trip:

```sh
kinetra_evo $line --seconds 3600 --observe seed-50
```

`lineage.jsonl` names the parent of everyone who is born, so it answers who descends from grazer 942. `tribes.jsonl` counts the living and `events.jsonl` has the crafts. For the fifty families, run seeds 1 to 50 and add `--start rift` for the ones in the west. An hour takes a few seconds.

## The cut

`script.py` in [the film's folder](https://github.com/SMB-M87/Kinetra-Lab/tree/main/tools/capture/releases/v0_3_0) holds the film: for each scene its take, the pictures it uses, and its lines. The film's length follows from it.

```mermaid
flowchart LR
    Script["script.py: scenes, lines,<br/>the pictures each line speaks of"] --> Timing["timing.py: when<br/>each line starts"]
    Voice["v0.2.0's speak.py:<br/>the voice"] --> Timing
    Takes["the takes, with data<br/>for every picture"] --> Cut
    Timing --> Cut["cut.py"]
    Cut --> Video["video, title, description,<br/>subtitles, transcript"]
```

*Takeaway:* a line knows which pictures show what it says, and the cut stops when the voice misses them.

- **`cuts`** lists the pictures of a scene: first, last and, if it is not one by one, the step. A step of 2 plays twice as fast, 0.5 shows each picture twice.
- **`pause`** is the silence before a line, in seconds. **`at`** makes a line wait for a picture instead.
- **`seen`** gives the pictures in which you can see what the line says. If a longer line runs out of them, `cut.py` says so and renders nothing.
- **`holds`** is what the take's data must say in every picture while the line is spoken, such as 57 alive.

A take must hold every picture of its cut. If it is shorter, the cut stops and names the take, so a scene never freezes on its last picture.

The voice, the reading of the takes and the subtitles are those of [v0.2.0's video](Tools-capture-releases-v0_2_0#how-it-works), imported from its folder. Music, title cards and a thumbnail are not made yet; they come after the user has seen the draft. The description has one marked place, for the link to the version's discussion, which exists only after the tag.

## The loose shots

These shots have a script today and can be filmed at once. None is in the film, except `inside` of Reversi. `stream`, `two` and the five of Reversi are [shorts](Tools-capture-shorts-v0_3_0); `energy` has no place in the film. `walk`, `fifty`, `catch` and `send` were in the first cut, and their descriptions stand here since.

### `fifty`: a drawing

- **Seen:** two groups of fifty dots, one in the meadow and one in the west at the rift. The first are all lit by picture 135, the others by 260. Then forty-seven and three get a hut, and a number above each group counts them. The river appears at about 620.
- **From:** `fifty.py` draws it from `fifty.json`, the first fire and hut of seeds 1 to 50 from both starts. See [below](#count-it-yourself).

### `walk`: the first stone

```sh
camera walk "take=25:124"
take walk "follow=none zoom=0:34 speed=0:850,10:850,11:1 frames=1300" $line $real
```

- **Seen:** grazer 124, just born, walks to the river and slides south along the bank. It is still dark until picture 510. It crosses at 850, has stone at 903 and lays it down at 1245, on the near side by the ford, where a new camp starts.

### `catch`: what CINEMA finds

- **Made by** the scene `evo-catch-clip` of [the capture tool](Tools-capture-scenes#a-moment-in-evo). `footage.sh` turns its pictures into a take.
- **Seen:** a hunter catches a grazer beside the river, and the label that says so is there by picture 180.

### `send`: eight copies in the open world

```sh
code send 416 Yara $another
take send "follow=camp tribe=4 zoom=0:24 speed=0:1,200:1,260:90 frames=600" --open-world --send "$dir/send.evo" $real
```

- **Seen:** blue is Yara's line, seed 1, sent at 6:56 into the open world, with the panel YARA'S LINE. From picture 260 on the clock runs ninety times as fast. The line dies out after 9:57, at picture 440. It is one of the fifteen that [the short on sending](Tools-capture-shorts-v0_3_0#from-evo) speaks of.

**`two`: a child of two parents, an option.** Grazer 69 and grazer 80 stand near a fire, and grazer 94 is born from both. It needs `--bonds`, which only `kinetra_evo` has, not the version you download. Both parents look like everybody else: ring them, or nobody sees who they are.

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

The whole video, into `.docs/video/v0.3.0`:

```sh
cmake --preset graphics
tools/capture/setup_voice.sh                       # once: the voice
tools/capture/capture_video.sh v0.3.0
```

You need ffmpeg and the font Inter (`fonts-inter`). The [*Video* workflow](Tools-capture-video#in-the-workflow) runs the same script. On three cores it takes about fourteen minutes, and most of that is filming.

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

The camera is the one of [the v0.2.0 video](Tools-capture-releases-v0_2_0#how-it-works) with [its own keys](#the-cameras-own-keys) on top. The script adds both patches to Evo, films, and takes them out again.

## Why a shot can go stale

The worlds of the film grow from creatures that were taught in Evo's schools, under the rules of the day. If anyone changes a lesson or a rule, another family comes out, and perhaps nobody digs a mine.

So before filming, `footage.sh` runs checks that live the worlds without a window. Most follow the film's story: Ina's four children, the first night, the stone over the ford, the village, the sixth night, the grazer that the hand moves and the fire that its flood puts out, the fifty-seven and their family tree, and the line that dies out. They read the takes from `shoot.sh` and see whether each event falls in the pictures that show it. Two more do the same for `stream` and `energy`. The shots of the other labs have no such check: `film-end-screen-clip` stops when the player does not die, and `film-riders-clip` when it loses its rider. If one fails, nothing is filmed, and you are told to pick the scene again.

CI never runs these checks, not even on `main`. They judge a choice of scene and not the code. A red `main` because of a scene that nobody is filming yet would only be noise. The [impact table](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/verify/impact.md) names them only for a change to a version's folder or to the checks themselves. To run them by hand, in a `graphics` build, where they take less than a minute (in a `dev` build several minutes):

```sh
cmake --build --preset graphics --target kinetra_evo
ctest --test-dir build-graphics -L release-shot
```

They prove what happens and when, not where it is on the screen. Only looking does that.

## Change it

| To | Change |
| --- | --- |
| Say something else | The line in `script.py`, and [the script page](Tools-capture-releases-v0_3_0#the-script). The cut tells you when a line no longer fits its pictures |
| Add a shot | A `take` line in `shoot.sh`, with a `camera` line for the extra keys and a `world` line if it starts from a stored world, and a paragraph above |
| Film the stream elsewhere | Its `world` line and the place, `at`, in its `take`; then run `kinetra_capture_release_stream`. Choose a moment that also holds a few seconds earlier and later, at a rock far from the walls, or the picture shows a black strip outside the world |
| Pick the energy scene again | Its `world` line; then run `kinetra_capture_release_energy` |
| Change a shot of another lab | Its scene in [film.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/src/scenes/film.cpp), or `dotio_end_screen` in [scenes.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/src/scenes/scenes.cpp) for Dotio |
| Change a shot of Reversi | Its list of beats in [reversi.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/src/scenes/reversi.cpp) |
| Change the camera | `camera.patch` for this film only; `director.patch` of v0.2.0, as [its page](Tools-capture-releases-v0_2_0#change-it) says, for both videos |

[Tests in the ordinary set](https://github.com/SMB-M87/Kinetra-Lab/tree/main/tools/capture/tests) read the shots (`test_release_shots.py`), the camera's keys (`test_release_story.py`) and the cut (`test_release_cut.py`). They fail when a shot uses an option that Evo or the camera does not know, when a patch no longer applies, or when a line cannot fit its pictures.

## Invariants

- **The film is what the lab draws.** In Evo the script only moves the camera and sets the speed. The one exception is `hand`, which shows what a player can do: there it also moves a grazer and floods a camp.
- **Two runs give the same film** on the same machine.
- **No recording is kept in the repository.**
