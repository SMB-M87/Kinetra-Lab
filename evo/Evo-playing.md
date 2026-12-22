# Playing Evo

You follow a family of small creatures and try to help it become a village. Nobody obeys you: every creature does what its own brain decides. What you can do is watch, move around, and give a hand with food, wood and stone. This page tells how to begin, which worlds there are, and what every key and gesture does.

## Table of contents

- [Three worlds](#three-worlds)
- [One line](#one-line)
- [Two views: PLAY and LAB](#two-views-play-and-lab)
- [Moving around](#moving-around)
- [Following a creature](#following-a-creature)
- [On a phone](#on-a-phone)
- [Settings and debug mode](#settings-and-debug-mode)
- [Behind the controls](#behind-the-controls)

[Evo](Evo) · [Documentation index](Home)

Subpages: [The hand](Evo-hand) · [Reading the world](Evo-window) · [Statistics and map](Evo-panels) · [Changing the rules while it runs](Evo-rules)

## Three worlds

Start the [launcher](Launcher) and choose EVO. Its page has a card for each world.

![Evo's page in the launcher: its three worlds as cards with their stills](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/launcher-evo.png)

- **ONE LINE** begins with a single creature in a sparse meadow. Begin here.
- **OPEN WORLD** goes on from a world with a past: four tribes with fifty camps, on land that never ends ([where it comes from](Evo-schools-and-duels-world)).
- **RIVER** is ONE LINE on a meadow divided by a river, with all the stone on the far side ([the river](Evo-habitats-river)).

You can skip the menu: `kinetra --variant evo` starts ONE LINE, and `kinetra --habitat river` or `open-world` another. The lab's own program, `kinetra_evo`, can found many more kinds of worlds ([the command line](Evo-reference)).

## One line

![ONE LINE as the launcher's still shows it: the founder in the middle of the meadow, its ring half full](https://github.com/SMB-M87/Kinetra-Lab/raw/main/launcher/previews/evo-one-line.png)

The game gives the founder a name that depends on the seed; on seed 1 it is YARA. The camera follows her. The ring around her fills as she eats, and when it is full she has her first child, BO. From then on it is a family. When the creature you follow dies, the camera passes to the oldest one alive.

Nobody else walks into this world. If the family dies out, that is the end of it.

The five chips at the top are your goals: CHILD, CAMP, FIRE, HUT and FIELD. Each fills in with the time at which the family got there. Below them a clock counts down to the night. After four minutes it falls, for one minute, and hunters come. Only the light of a fire or a hut [keeps them off](Evo-habitats-night#night-and-day). So the first real question is whether your family finds fire in time.

You cannot light it for them. You can drop food so that there are more hands, and later wood so that the fire lasts.

## Two views: PLAY and LAB

You see BO turn sharply, away from the food. Why? Press **LAB** in the top row. It is the same world at the same moment, but now you see how far each creature senses, what it is heading for, and what goes on in its brain.

- **PLAY** is for following the story: the world, the ladder and a hand with three tools. The game starts here.
- **LAB** is for finding out why. It adds the panel of the creature you follow, a row of buttons called SEE, [the world's rules as sliders](Evo-rules), and [three stronger tools](Evo-hand#three-more-in-lab).

Switching changes only what you see. The time, the camera, the creature you follow and the charges of your hand stay as they were.

Each button of the SEE row draws one thing over the world. SENSES and GOALS start lit.

| SEE | What it draws |
| --- | --- |
| SENSES | A circle around each creature: how far it sees others, rocks and hunters. It smells food from three times as far |
| GOALS | A line from each creature to what it is after |
| TRAILS | Where each creature walked in the last six seconds |
| FAMILY | Lines between living parents and their children, gold for the creature you follow |
| DENSITY | Squares, brighter where more creatures stand |

## Moving around

Evo is played with the pointer. The arrow keys, WASD and a gamepad do nothing here.

| Do this | To |
| --- | --- |
| Drag with the left button | Move the camera |
| Wheel, or pinch | Zoom |
| Click a creature | Follow it; in LAB also open its panel |
| Click empty ground | Let go of it |
| Right-click | Use the tool in [your hand](Evo-hand) |
| 1, 2, 3 | Pick FOOD, WOOD or STONE |
| 4, 5, 6 | In LAB: pick FIRE, DROUGHT or HUNTERS |
| PLAY, LAB | Switch the view; there is no key for it |
| G | In the open world: go to the next group of creatures |
| STATS | Show or hide the [statistics](Evo-panels) |
| RULES | In LAB: show or hide the [rules](Evo-rules); TAB picks one, Q and E move it |
| `?` | Explain whatever you point at |

## Following a creature

A click selects at the moment you let go, and only if the pointer hardly moved. So you can drag starting on a creature without selecting it.

In PLAY the creature you follow gets a ring, and its name if it has one. In LAB a panel opens as well, with its goal, its senses and [its brain at work](Evo-window#a-brain-at-work). Going to LAB while you already follow a creature opens its panel at once. The `×` closes the panel and you keep following; the next click on a creature opens it again.

Dragging the ground releases the camera and leaves the panel open. FOLLOW in the panel is lit while the camera follows, and switches that on and off. RENAME gives the creature a name.

When you let go of a creature in a walled world, the camera returns to the overview if that is where you came from, unless you moved it in between.

## On a phone

Tap instead of click, drag with one finger to move, pinch to zoom, and [hold one finger still](Evo-hand#by-touch) to use the tool you picked. The buttons 1, 2 and 3 are your hand. In the open world the G button jumps to the next group, and the map folds to one line with its `-`.

The top row is too short for everything, so the ladder moves to a second row. In LAB the SEE buttons form a strip below it, which you drag sideways. A creature's panel comes up as a sheet from the bottom, one part at a time behind the tabs SENSES, GOAL and BRAIN; FOLLOW and RENAME are behind GOAL. In landscape it stands between the thumb buttons. STATS and RULES need the same room, so each takes the place of the other two; tap a creature and its panel comes back.

Typing a name needs a keyboard. If you pressed RENAME without one, a tap beside the field cancels it.

## Settings and debug mode

Ctrl or SETTINGS opens the panel that every lab has, with sound, calm mode and the way back. HABITATS there returns to Evo's page in the launcher.

Debug mode is for whoever works on Evo. It works in both views and adds:

- **Time.** Space pauses, T runs one step and V switches slow motion ([time controls](Launcher-overlays#time-controls)). Your hand still works while time stands still.
- **The debug menu**, under Shift+Ctrl: the speed of the world, up to a million steps per second to let generations fly by, a restart, LAYERS with lines for speed, sight and goals, and SYSTEMS, where you [switch off a part of the tick](Launcher-overlays-debug#switching-systems-off).
- **OVERLAYS**, colors over the ground for territory, food, firelight, smoke, hearing or energy. Click a row of the legend to hide its color.
- **The whole brain** of the creature you clicked, with [every input on a row of its own](Evo-window#the-whole-brain). In LAB it takes the place of the creature's panel.

SENSES and GOALS under LAYERS are the same two switches as in the SEE row.

RESTART begins again on the next seed. In a stored world it goes back to the moment that was stored. The rules you changed and the systems you switched off stay that way.

## Behind the controls

Which view is on, and which layers are lit, is kept in the `Application` ([application.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/application.h)), beside the world and never in it. The session in [session.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/presentation/session.h) turns input into actions through Evo's own table of keys (`evo::bindings()`) and touch buttons (`evo::touch_controls()`). The [labs' guide](Shared-controls#one-button-that-clicks-and-drags) explains why some labs are played by pointer only. ONE LINE's rules, names and food are in [configuration.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/configuration.h), its ladder in [ladder.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/ladder.h). The ladder and the tool that measures many runs read the same events, so the chips show what the [findings](Evo-findings) report.
