# Playing Dotio

You walk through a maze without an end, enemies hunt you with bows, and you try to stay alive as long as you can. There is no exit and no final level: the round is over when your health runs out, and the longest round is your record. This page tells how to start a round and which keys, clicks and touches do what.

## Table of contents

- [Starting a round](#starting-a-round)
- [Saved difficulty](#saved-difficulty)
- [Keyboard and mouse](#keyboard-and-mouse)
- [Touch](#touch)
- [Hits, rings and cleared waves](#hits-rings-and-cleared-waves)
- [Debug mode](#debug-mode)

[Dotio](Dotio) · [Documentation index](Home)

## Starting a round

Choose DOTIO in the launcher and a page with four cards opens: EASY, MEDIUM, HARD and LEGENDARY. Rest on a card and it plays a preview; pick one and the round begins.

![The four difficulty cards, each with a still and one line](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/launcher-difficulty.png)

What the four change is in [combat and difficulty](Dotio-combat#the-four-difficulties). To choose again later, open SETTINGS and press DIFFICULTY.

You can also start Dotio without the launcher, with its own program `kinetra_dotio`. The [quick start](Project-overview#quick-start) shows how to build it. These options are the ones you will use most:

- `--difficulty hard` starts at that difficulty. The words are `easy`, `medium`, `hard` and `legendary`. The launcher takes the same option, after `--variant dotio`.
- `--seed 42` chooses the maze. A *seed* is the number all of the game's chance is drawn from, so the same seed gives the same maze. Without it Dotio picks one at random and prints it.
- `--data DIR` keeps your saved data in that folder, and `--data memory` saves nothing.

## Saved difficulty

Dotio remembers the difficulty you last started, and starts there when you name none. The first time that is MEDIUM. It is kept in `dotio/settings.json`, together with the switch of the [best run's ghost](Dotio-ghost), in the place where [every lab keeps its saved data](Shared-saved-data).

## Keyboard and mouse

| Input | What it does |
| --- | --- |
| WASD or the arrow keys | Walk |
| Hold the left mouse button | Aim at the pointer and shoot |
| TAB | See the maze in the [next view](Shared-views): 2D, 2.5D or 3D |
| M, or a click on the small map | Open the [large map](Dotio-map); M or a click closes it |
| Drag the grip beside the map or the bars | [Move](Dotio-hud#moving-and-fading) the map or the bars |
| `-` and `%` at the map, `%` at the bars | Fold the map, or fade the map or the bars |
| SETTINGS, or Ctrl | Pause and open the settings |
| `?` | Switch [explain mode](Dotio-hud#asking-what-something-is) on or off |
| Shift + right click on an enemy | Open the inspector, which shows what that enemy is thinking |

When a round ends, the [end screen](Dotio-rounds) takes over. Space, Enter or a click plays again, unless the click is on another button; Escape goes back to the launcher. Both wait half a second, so that the key you were still holding does not skip the screen.

Behind the end screen the maze no longer listens to you. M opens no map there, and the walking keys and the mouse wheel do nothing; only TAB still changes the view. If the large map was open when the round ended, it closes, so that it does not lie under the card. In the next round M opens it again.

## Touch

Two sticks appear at your first touch and hide again as soon as you use a key or the mouse.

- **The left half of the screen moves you.** The stick comes to where your thumb lands. Slide from there: the further you slide, the faster you walk.
- **The right half shoots.** The FIRE stick comes to your other thumb. Slide it towards an enemy, and you shoot in that direction for as long as the stick points.

Landing alone does nothing. You never fire a shot just because your thumb happened to come down off the middle of the stick. While the sticks are on screen, the bars for health, mana and bullet speed sit between them, unless you have moved the bars yourself.

Everything else is a tap: the small map, the buttons, the end screen. How the sticks work in every lab is under [touch controls](Shared-controls#on-screen-controls).

## Hits, rings and cleared waves

In a busy corridor you cannot watch your bars as well. So the picture itself tells what just happened, at the place where it happened:

- **You are hit:** the view shakes and flashes red.
- **You hit an enemy and it stays standing:** a white ring grows around it for a moment.
- **You take an enemy down:** the ring has the [color of its state](Dotio-enemies#colors-and-signs), so you learn whether it was still wandering or already after you.
- **You walk into an enemy** that is not a kamikaze or [the hunter](Dotio-hunter): a blue ring, and your own dot swells.
- **You take a [gift](Dotio-gifts):** a ring in its color, and a text such as `+30 MANA` above the place.
- **Your ally falls:** its ring, and ALLY DOWN.
- **A hunter is coming:** the seconds until then, and an arrow at the edge of the screen.
- **You clear a wave:** WAVE CLEARED stands in the upper part of the screen for a second and a half.
- **You die:** the hardest shake, a red flash, and ROUND OVER until the [card](Dotio-rounds#the-last-second) takes its place.

Dotio sends no waves; enemies simply find you. What counts as one is a hunt: from the moment the first enemy comes after you until none is left. You cleared it if at least three different enemies took part and the last one fell to your shot. If the last one gives up, or you walk into it, the hunt just ends. The harder the difficulty, the rarer the text, because somebody is nearly always still after you.

While you are invulnerable, a hit on you shows nothing. The killcam and the replays show none of these effects either.

In calm mode nothing shakes, flashes or grows. A red border around the screen and a red outline around your dot tell that you were hit, the rings stand still, and the texts are there at once.

## Debug mode

DEBUG, or Shift + Ctrl, opens the debug menu and switches debug mode on. It is made for looking inside the game, not for playing it: you can draw the enemies' routes, change their speed, or make yourself invulnerable. A round in which you changed the rules or slowed down time does [not count](Dotio-rounds#which-rounds-count) for your record.

Debug mode adds these keys:

| Input | What it does |
| --- | --- |
| Space | Pause, and go on |
| T | Compute one single step |
| V | Slow motion: full speed, a half, a quarter, an eighth |
| Mouse wheel | Zoom far out or in; outside debug mode the range is smaller |

Two of its switches change what your keys mean. With **Ghost** on, the walking keys move only the camera, and a left click puts the player down at that spot. With **LOCKED** on, the camera follows the enemy you are inspecting; Ghost wins if both are on.

The [debug menu](Launcher-overlays#debug-menu) and the [time keys](Launcher-overlays#time-controls) are the same in every lab. Dotio's own rows are listed with their explanations on its [cards page](Dotio-docs-cards#the-debug-menu).
