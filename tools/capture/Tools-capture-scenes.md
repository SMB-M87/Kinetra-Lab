# How a scene of a lab is filmed

Every clip in the documentation is a small script: open this lab, press these keys, film from here to there. This page follows one clip from script to picture and then explains the tricks behind the harder ones, such as a player that aims by itself.

## Table of contents

- [One clip from start to end](#one-clip-from-start-to-end)
- [Why two runs give the same pixels](#why-two-runs-give-the-same-pixels)
- [Pressing buttons by name](#pressing-buttons-by-name)
- [Choosing the moment](#choosing-the-moment)
- [A player for Dotio](#a-player-for-dotio)
- [A player for Reversi](#a-player-for-reversi)
- [A moment in Evo](#a-moment-in-evo)
- [Clips through the launcher](#clips-through-the-launcher)
- [Pictures for the launcher's cards](#pictures-for-the-launchers-cards)
- [Seeing with other eyes](#seeing-with-other-eyes)

[Media capture](Tools-capture) · [Documentation index](Home)

## One clip from start to end

Take a clip of Demo's Doorway, in which two groups of bodies pass through one opening.

1. The tool opens a window that nobody sees, 960 by 540, and starts Doorway as the launcher would, with seed 42.
2. The script switches off what should not be in the picture and moves the pointer into a corner, so that no row lights up.
3. The *stage* (`Stage`) lets time pass in steps of 1/60 second, as on an ordinary screen, and saves every fourth picture. The clip thus plays at 15 pictures per second.
4. After eight seconds both groups have crossed and paused. The clip ends there, so that it can start again without a jump.
5. The shell script turns the pictures into a GIF, with one palette for the whole clip and only the part of each picture that changed.

A screenshot works the same way, except that it is 1920 by 1080 and saves one moment. Those of Reversi are 1280 by 800, and one has the size of a phone. The tool only chooses what is pressed and when. The lab itself draws everything you see.

## Why two runs give the same pixels

A normal session depends on the machine. If it is busy, a lab skips simulation steps to keep up, and the next capture shows something slightly different. The tool removes such differences:

- **Every step is computed**, however long it takes (`run_every_due_tick`).
- **Each picture counts as 1/60 second**, also in the graph of frame times, which therefore shows a flat 16.7 ms in every capture.
- **Drawing is done by software** (Mesa), and not by whatever graphics card there is.
- **All input is made up** by the script through `kinetra::SyntheticInput`. A key works once, and nothing is ever stuck.

## Pressing buttons by name

A script that clicks at pixel 340, 210 breaks as soon as a menu gets one more row. So scripts name the row they want, such as AVOIDANCE. The tool asks the running lab which rows it shows and where, and clicks there.

If the row does not exist, or lies below the edge of the window, the capture stops and prints the rows that were there. A renamed row thus gives a clear message and not a wrong picture.

## Choosing the moment

A clip should show something happening and should loop well. How long it takes differs per scene:

- **Demo's scenes** last until the groups turn back. These lengths are measured numbers in `scenes.cpp`, for instance 32 seconds for the walk through Maze.
- **i4sim's demonstrations** repeat by themselves. The tool first plays one without a window to measure its cycle, and then films exactly one.
- **i4sim's large factory floor** has quiet and busy stretches. The tool plays 150 seconds without a window, counts how many robots drive at each moment, and films the busiest twelve seconds (`busiest_window_start`).

The measuring uses the same controller as the lab itself, so it finds what the film will show.

## A player for Dotio

In Dotio something has to shoot back. A fixed list of moves would need rewriting at every change of the enemies, since they would no longer stand where the list expects them. So Dotio has a player that looks, in [scripted_player.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/presentation/scripted_player.h). It belongs to the lab and not to this tool, because the launcher uses it too, for [Dotio's scene over an untouched menu](Launcher#when-nobody-is-there).

Before each picture it picks the nearest living enemy on screen that an arrow can reach in a straight line. It aims a little ahead of it, by the time the arrow needs to get there. It fires only in the first 0.45 of every second, so that enemies also get to do something. Because it reacts to the world, and the world is the same for the same seed, the clip is too.

Some clips wait for a situation. The debug clip starts when an enemy is running for cover. The clip of a round's end is played twice: once to find the second in which the player dies, and once more from the start to film the moments around it.

## A player for Reversi

Reversi needs somebody on your side of the board. The lab already has [opponents that can choose a move](Reversi-opponents), so one of them, ALPHA-BETA 4, plays for you. The tool asks it for a move and clicks that square, once the screen says that it is your turn. It never waits a fixed time, because SOLVER thinks longer about one move than about another.

A ladder full of zeros and an empty list of games would show little. So before the lab opens, the tool plays six whole games without a window and stores them with their results, as if you had played them on the days before (`earlier_games` in [reversi.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/src/scenes/reversi.cpp)). Their dates are fixed, because today's date would make every refresh differ.

A clip is a list of *beats*: place a disc, press a button, press a key, or rest, each with the seconds that follow it. For the clip of a taken-back move, the tool searches the game for the first disc of yours that would give a corner away, and plays that one on purpose.

## A moment in Evo

Nobody can write down in advance where a hunter will catch its prey. Evo's own camera rules can find it, so the script names only the *kind* of moment. `Stage::record_scene` gets a world, how many seconds to search and a test that says which scene is wanted. It [runs the world twice](Evo-playing-cinema#a-film-that-starts-before-the-event), once to find the first such scene and once to film it, and stops with a message when there is none.

`evo-catch-clip` films the first catch in a world of one founder this way, at 1920 by 1080. A change to Evo's rules moves the moment, and the clip moves with it.

## Clips through the launcher

Kinetra's README shows how to go from the start menu into a scene. For those clips a scripted user moves the pointer through the launcher, with the pressed keys and a caption drawn over the picture. Nothing is saved until the script has checked that the scene is really running. Demo's Doorway serves as the example there, because its calm background keeps the file small.

## Pictures for the launcher's cards

Each card in the launcher shows a still of its scene, 480 by 270. They come from `kinetra_capture --stills`: start the card's scene with seed 42, let it run for a few seconds, and keep the middle of the picture, where no panel of the lab lies.

How long to wait and how far to zoom out is set per lab in `framing()` in [stills.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/src/stills.cpp). The moment matters more than it seems. At 20 seconds, Dotio's LEGENDARY player has just died and started again exactly where HARD starts, and both cards would show the same picture. Reversi's board does not move by itself, so there the tool plays 26 moves and shows the board after them (`play_reversi_until()`).

## Seeing with other eyes

With `--color-vision protan`, `deutan` or `tritan`, every saved picture is converted to what a person with that kind of color vision sees. This is for checking whether two colors stay apart, and it takes in the whole picture, with the background.

```sh
build-graphics/kinetra_capture --color-vision deutan /tmp/seen dotio
```
