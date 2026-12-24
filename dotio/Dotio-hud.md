# Dotio's bars, help and sound

Around the maze Dotio shows a few things that belong to you and not to the world: three bars, some numbers, a map and a row of buttons. You can move them out of the way, make them fainter, or ask what they mean. This page also lists what you hear.

## Table of contents

- [The three bars](#the-three-bars)
- [Moving and fading](#moving-and-fading)
- [Asking what something is](#asking-what-something-is)
- [Sound](#sound)

[Dotio](Dotio) · [Documentation index](Home)

## The three bars

- **HEALTH.** At zero the round ends. It refills slowly by itself, and faster when you kill something.
- **MANA.** Every shot takes some. It refills by itself too, much faster than health.
- **BULLET SPEED.** How fast your shots fly. It grows with every kill, up to a hundred kills, and starts again when you die.

How much each thing costs or earns is in [combat and difficulty](Dotio-combat#what-a-hit-costs-and-earns).

Above the bars stand two rows of small numbers. The first tells how many frames, updates and enemy decisions the game makes per second. The second tells how many enemies are loaded and how many of those are active. They always start at the same place, also when a number gets longer, so they do not jump about.

## Moving and fading

Beside the map and beside the bars you see a small **grip**. Drag it, with the mouse or a finger, and the map or the bars come along. They snap to the edges and the middle of the window. There is no separate edit mode; you can do this in the middle of a round, and dragging never fires a shot.

The **`%` button** makes the map or the bars fainter: 70 percent, 40 percent, and back to full. The grips and the buttons themselves never fade, so you can always find them again.

The **`-` button** folds the map to only its title, which slides to the nearest side of the window. Press `+` or the title to open it.

**RESET HUD**, in SETTINGS, puts everything back.

What you change stays, also in the next game and in a window of another size. For that, Dotio does not remember a position in pixels. It remembers which of nine points of the window the thing was closest to, such as the bottom left corner, and how far from that point it stood. In a larger window it then still sits in the same corner.

These places are saved in `dotio/hud.json`, when you let go of a grip or press one of the buttons. [hud_file.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/presentation/hud_file.h) holds what is saved (`HudPlaces`) and [hud_grips.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/presentation/hud_grips.h) the dragging. The grips get to see a press before the map and the world do. That order is the reason a drag never shoots.

## Asking what something is

Press `?` in the bar at the top and rest the pointer on anything: an enemy, a wall, a bar, a button. A card tells what it is, why it is there and what you could try with it. The game runs on meanwhile, so look for a quiet corner first.

Everything Dotio draws has such a card. A test plays every difficulty with all layers switched on and fails when something on screen has none. The texts are on the [cards page](Dotio-docs-cards), and the build turns that page into code. How explain mode works in every lab is under [explain cards](Labs#explain-cards).

## Sound

Dotio plays five sounds:

- **You are hit** by an arrow, a kamikaze or the hunter.
- **You catch an enemy** by walking into it, softly. If your mana is already full you hear nothing, because the game notices a catch by your mana going up.
- **You die.**
- **An enemy turns kamikaze:** a warning, at most once every two seconds. This is the one to listen for, since such an enemy comes straight at you. The same sound, a little louder, announces [a hunter](Dotio-hunter#the-hunter-is-announced).
- **You press a button.** You can switch this one off in SETTINGS.

A kill makes no sound. If you hold the fire button, it would drown out everything else.

The rules of the game know nothing about sound. After each frame, `SoundMoments` in [sound.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/presentation/sound.h) looks at what happened in it and how the world differs from the frame before, and decides from that what to play. Switching the sound off can therefore never change a round.
