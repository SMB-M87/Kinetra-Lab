# Running Evo from the command line

The launcher starts one large world of Evo at four places, and opens the world of the release. The lab also has a program of its own, which can do far more: found any world, run it for hours without a window, film it, store it, and let creatures compete. This page shows what you can ask of it, with an example for each, and where its options are listed.

## Table of contents

- [Examples](#examples)
- [Options](#options)
- [What the window draws](#what-the-window-draws)
- [Films](#films)
- [A film of one event](#a-film-of-one-event)
- [The census](#the-census)
- [Files](#files)

[Evo](Evo) · [Parent guide](Labs) · [Project overview](Project-overview) · [Documentation index](Home)

Subpages: [Options for a world](Evo-reference-world) · [Options for a run](Evo-reference-runs) · [Stored generations and worlds](Evo-reference-files) · [Observed runs](Evo-reference-observed) · [Steering Evo from a program](Evo-reference-control)

## Examples

The program is called `kinetra_evo`; [Evo](Evo#run-it) tells how to build it. Without options it sends creatures to school and opens a meadow. The examples below leave out the folder `./build-release/`.

**Watch a world:**

```sh
kinetra_evo --seed 1                               # a meadow
kinetra_evo --open-world                           # the world of the release
kinetra_evo --seed 1 --hunters demo --settle       # hunters, camps and all crafts
kinetra_evo --graduates --settle --one-founder     # one line in a small meadow
kinetra_evo --graduates --settle --one-founder --habitat regions --start maze   # the launcher's MAZE
kinetra_evo --school demo --seed 7 --habitat rift --tools --experience
kinetra_evo --seed 1 --patches                     # food in patches that move
```

**Measure without a window.** With `--seconds` no window opens; the program simulates that many seconds as fast as it can and prints a census. Five simulated minutes, school included, take about two seconds in a Release build.

```sh
kinetra_evo --seed 1 --seconds 300 --report 30
kinetra_evo --seed 1 --unschooled --seconds 300    # the same without school
kinetra_evo --open-world --seconds 7200 --observe observed   # two hours, written to files
kinetra_evo --speed-table                          # how fast a tick runs, by population
```

**Keep a world and go on with it:**

```sh
kinetra_evo --seed 1 --seconds 600 --save generations        # a generation each minute
kinetra_evo --load generations/evo-seed1-600s.evo
kinetra_evo --graduates --habitat open --settle --seed 4 --seconds 600 --save-world open.world
kinetra_evo --load-world open.world
kinetra_evo --open-world --send yara.evo --seconds 1800      # a creature of your own joins it
```

**Steer a run from a program, and play it again:**

```sh
kinetra_evo --graduates --settle --one-founder --control-port 5000 --record family.run
kinetra_evo --replay family.run
```

**Let creatures compete:**

```sh
kinetra_evo --seed 1 --seconds 900 --code | tail -1 > mine.evo
kinetra_evo --seed 7 --duel mine.evo friends.evo --seconds 300
kinetra_evo --seed 7 --duel mine.evo mine.evo --handicap deaf --seconds 600   # against its deaf twin
kinetra_evo --tournament mine.evo alex.evo sam.evo --seed 7 --seconds 120 --habitat maze
```

**Hold a school:**

```sh
kinetra_evo --habitat maze --hold-school maze.school
kinetra_evo --school-exam 8 --seed 1               # examine the pupils of seed 1 on 8 unseen seeds
kinetra_evo --stored-schools                       # the schools of this release
```

## Options

There are over fifty options, on two pages:

- [Options for a world](Evo-reference-world): where creatures live, what is in it, and what they are made of. These change what happens.
- [Options for a run](Evo-reference-runs): schools, competitions, films, files and reports. These change what you do with it.

An option you leave out changes nothing: the world does not even draw a random number for it. So a run with one extra option differs from the same run without it by that option alone. The program refuses a combination that makes no sense and says why.

## What the window draws

The window is described where you play: [Reading the world](Evo-window) for creatures, terrain, camps and a creature's brain, [Statistics and map](Evo-panels) for the panels, and [The hand](Evo-hand) for the tools. A copy of the program that was built without a window needs `--seconds`.

## Films

`--record FILE.gif` films a run as the window shows it and then exits. The film has twenty frames per second at half the window's size. `--speed` says how many simulated seconds go into one second of film, and `--brain` films [LAB](Evo-playing#two-views-play-and-lab) and follows the creature with the most children, so that you see a brain at work.

```sh
kinetra_evo --seed 1 --record evo.gif --seconds 240 --speed 12 --brain
```

Those four minutes become 401 frames, about 6 MB, and took some eight seconds to film. At half size the small text of LAB's panel cannot be read.

The window stays on the screen while it films. On a machine without one, `SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1` films just the same. The GIF is written by the engine's [writer](https://github.com/SMB-M87/Kinetra/wiki/Engine-architecture-libraries#writing-a-gif), which stores a color table per frame and only the pixels that changed. A recording keeps no memory of earlier runs, so it never depends on them.

## A film of one event

The best moment of a run is hard to catch: by the time you see it, it has begun. So the program can first look for the moments worth filming, by the rules of [CINEMA](Evo-playing-cinema). `--scenes` runs the world without a window and prints the scenes it finds; `--record` with `--scene K` then films number K.

```sh
kinetra_evo --graduates --settle --one-founder --habitat regions --seed 3 --scenes --seconds 300
kinetra_evo --graduates --settle --one-founder --habitat regions --seed 3 --record catch.gif --scene 17
```

The list takes about half a second. Two of its twenty lines:

```
scene     tick  seconds  film from   for  kind          place             creature  caption
   16    13962    232.7      228.7  24.0  built         19.0,0.7          -         A hut is raised, the first here.
   17    14864    247.7      243.7  24.0  caught        25.5,11.0         91        A hunter catches a grazer, the first caught here.
```

`seconds` is when it happens, counted from the start of the run. The film begins four seconds earlier, at `film from`, and lasts `for` seconds, 10 to 24. An event in the first four seconds gets a shorter start. A creature of `-` means that the story is about a place.

- **Keep the options that found the world the same**, or number 17 is another scene. How long you look does not matter: a larger `--seconds` only adds lines at the end.
- **With `--scene`, `--seconds` says how far to look**, 600 unless given. If the world has fewer scenes in that time, the program says how many it found.
- **The film runs at the world's own speed**, with the interface, at the size and rate of any other film. The caption appears at the event, not before.
- **The file is written when the film is complete.** An unknown scene or a missing folder leaves no new file, and an old film of that name stays as it was.

[A film that starts before the event](Evo-playing-cinema#a-film-that-starts-before-the-event) explains why this works, and when the window shows other scenes than the list.

## The census

A run without a window prints a line at each report. It counts, in this order:

- the grazers, by the school their founders came from, with a column for each [line you sent in](Evo-schools-and-duels-world#send-a-creature-of-your-own), and the food;
- the mean and highest generation, and the mean energy;
- since the start: births, deaths by hunger and by age, pieces eaten, and newcomers that walked in;
- the hunters, the grazers they caught, and the creatures that are calling;
- the mean factors by which the living mutate, `mut rate` and `mut step`, both 1 unless [`--evolve-mutation`](Evo-bodies-and-ecology#how-fast-a-line-changes) lets them change.

A world of one founder ends with its ladder: the second and the generation at which the family reached each step. A world with a line you sent in ends with how that line fared.

## Files

A run can leave three kinds of files. [Stored generations and worlds](Evo-reference-files) are for going on later, [observed runs](Evo-reference-observed) for analysis. Without an explicit folder, the first two go into the store that every lab shares ([saved data](Shared-saved-data)). To run many seeds and compare them, use [observe_seeds.py](Tools-evo_observe).
