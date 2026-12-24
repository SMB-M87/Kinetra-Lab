# Watching a round of Dotio again

Dotio keeps your rounds so that you can watch them again later: from start to end, faster or slower, and from another angle than you played them. A round of twenty minutes fits in a small text file that you can also send to someone else.

## Table of contents

- [In the studio](#in-the-studio)
- [Which rounds are kept](#which-rounds-are-kept)
- [Sending one to someone](#sending-one-to-someone)
- [What is in the file](#what-is-in-the-file)
- [When the game has changed](#when-the-game-has-changed)

[Dotio](Dotio) · [Documentation index](Home)

## In the studio

On the [end screen](Dotio-rounds), WATCH plays the round you have just finished, and REPLAYS lists the ones that were kept. Those two buttons are the only way in; the start menu has none, so you have to end a round first.

The list tells of each round its difficulty, length, kills, seed and date. On a narrow screen, such as a phone, that takes two lines per round; tap either one to select it.

A replay opens in the *studio*, with a bar along the bottom that shows the whole round. Kills are marked above it and hits below. Press on the bar to jump to a moment, or drag along it to search. While you hold it, the replay stands still at the moment under your finger or pointer; let go, and it plays on if it was playing.

| Input | What it does |
| --- | --- |
| Space, or PLAY and PAUSE | Run or stand still |
| Left and right arrow, or the STEP buttons | One frame back or forward |
| The speed button | From a quarter of the speed to eight times |
| Pinch, or the wheel | Zoom; the camera keeps following the player |
| Drag the view, or WASD | Look around yourself |
| F, or FOLLOW and FREE | Back to the player at the zoom of the game, or let the camera go |
| TAB | See the round in the [next view](Shared-views): 2D, 2.5D or 3D |
| Shift+Ctrl, or DEBUG | Open or close the [debug panel](#what-an-enemy-was-up-to) |
| DOWNLOAD | Save the replay as a file |
| Escape, or BACK | Back to the end screen |

The button between speed and DEBUG names what the camera does. On FOLLOW it stays with the player. As soon as you drag the view it reads FREE, and the camera waits at that place in the maze while the round plays on. So you can stand at a corner and let the fight come to you.

### What an enemy was up to

DEBUG opens a small version of the [debug menu](Launcher-overlays-debug), and switches on the drawing of what normally stays hidden. That is allowed here, because the round is already over. The panel has two sections:

- **VIEW** is about the camera. FRAME SCENE is the row to try first: it zooms out, in the view that is on, to the whole area around the player in which enemies move. Beyond that area an enemy stands still, so you miss nothing. DEBUG VIEW switches all the extra drawing on or off, ZOOM does what a pinch does, and GHOST CAMERA is the same switch as FREE.
- **LAYERS** chooses [what is drawn](Shared-architecture-layers). It starts with the state of every enemy and the routes. AIDS shows every enemy here, since you cannot pick one in a replay.

To fit on a phone, LAYERS unfolds one group at a time. The layers of a folded group stay on; press the group once to unfold it, and again to switch it off. What you chose also stays on the screen when you close the panel.

The rows that tune the game are missing on purpose. They would change the round that is being [computed again](#what-is-in-the-file), and then it would no longer be yours.

FRAME SCENE has one limit. It fits the largest screen the round was played on, up to 2560 pixels in each direction, or your own screen if that is larger. A round played on a 4K screen therefore does not fit whole on a phone.

## Which rounds are kept

A round is kept when it [counts](Dotio-rounds#which-rounds-count) for the record, the debug menu stayed closed, and it lasted no longer than twenty minutes. Dotio keeps the newest ten and throws the oldest away. Your best round per difficulty stays apart from that, marked BEST; it is also the one whose [ghost](Dotio-ghost) you can race.

In the browser there is room for 2 MB in all. If a replay no longer fits, you can still watch and download it until you play the next round, and Dotio tells you so.

## Sending one to someone

DOWNLOAD saves the replay. On a desktop it goes into your Downloads folder, and the studio tells you under which name. In the browser it is an ordinary download.

To open one, press REPLAYS and then OPEN A FILE, and choose it in the window of your computer or browser. A good file is added to your own and plays at once. For any other, the list says what is wrong with it.

On a desktop you can also drop the file on the window while the end screen, the list or the studio is showing. On a Linux computer [without a file dialog](https://github.com/SMB-M87/Kinetra/wiki/Engine-runtime-file-dialog#which-dialog-appears) that is the only way: the button is not there, and the list tells you to drop the file.

Opening a replay would end a round you are playing, so that never happens. A file you *drop* during a round is ignored. A file you *choose* during one, because you started to play with the dialog still open, waits and opens the next time you press REPLAYS.

In the code this is a [`FilePicker`](Shared-saved-data-moving#taking-a-file-in), and `take_files()` in Dotio's session decides when a file may open.

## What is in the file

There are no positions in it and no pictures. A replay is the seed, plus what you did: which way you walked, when you shot and where you aimed. Each is written down only when it changes. That is why a minute takes only about 10 to 20 kilobytes.

To play it, Dotio [computes the round again](Dotio-ticks), exactly as the [killcam](Dotio-killcam) does with the last five seconds.

```mermaid
flowchart LR
    Round["Your round"] --> Rec["Seed, input,<br/>a check each second"]
    Rec --> File["Kept file"]
    File --> Again["The game plays<br/>the input again"]
    Again --> Check{"Check still<br/>right?"}
    Check -->|yes| Again
    Check -->|no| Stop["Stop there,<br/>mark on the bar"]
```

*Takeaway:* a replay is the game playing itself again, so it is small, and it notices by itself when something is not right.

This also explains why going back is harder than going forward: a computation has no reverse. So the studio takes a snapshot every fifteen seconds of play. To go back it returns to the last one before that moment and computes forward from there.

The recording and the playing are in [replay.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/replay.h), in a library of their own that needs no window. It uses Kinetra's [run records](https://github.com/SMB-M87/Kinetra/wiki/Engine-control#run-records-and-replay), the same thing that records a program playing a game.

## When the game has changed

A replay is only right as long as the game still follows the same rules. If an enemy thinks differently in a newer version, the old input leads to another round. Two things protect you from watching something that never happened.

**A check each second.** The file holds a fingerprint of the world for every second. If a replay differs from it, the studio stops at that second and puts a tall mark on the bar.

**A version number.** Every file says for which version of the rules it was made. If that is another than this Dotio plays, it refuses the file and says so: `Made by Dotio replay version 1; this Dotio plays version 2.` The list leaves out kept rounds of another version without a word. The same goes for a damaged file, or one that is something else altogether.

For whoever changes the rules this is a contract. A test plays a kept replay, [replay-v2-seed-42.txt](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/tests/data/replay-v2-seed-42.txt), against every new version of the code. When it no longer comes out right, there are two possibilities. Either you broke something, or you changed the game on purpose. In the second case raise `replay_version` and record a new file with the test case `write the kept replay of this version`, which is normally skipped.

Two things are not tested: a replay of the full twenty minutes, which would make the tests too slow, and the kept replay in the web version.
