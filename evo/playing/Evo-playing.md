# Playing Evo

You follow a family of small creatures and try to help it become a village. Nobody obeys you: every creature does what its own brain decides. What you can do is watch, move around, and give a hand with food, wood and stone. This page tells how to begin, where you can start, and what every key and gesture does.

## Table of contents

- [Where to start](#where-to-start)
- [One line](#one-line)
- [Two views: PLAY and LAB](#two-views-play-and-lab)
- [Moving around](#moving-around)
- [Following a creature](#following-a-creature)
- [On a phone](#on-a-phone)
- [Settings and debug mode](#settings-and-debug-mode)
- [Behind the controls](#behind-the-controls)

[Evo](Evo) · [Documentation index](Home)

Subpages: [CINEMA](Evo-playing-cinema) · [How a run ends](Evo-playing-end) · [Sending a creature into the open world](Evo-playing-newcomer) · [The hand](Evo-hand) · [Reading the world](Evo-window) · [Statistics and map](Evo-panels) · [Changing the rules while it runs](Evo-rules)

## Where to start

Start the [launcher](Launcher) and choose EVO. Four of its five cards begin with a single creature, in the same [large world](Evo-habitats-regions) but at another place.

- **ONE LINE** begins in a sparse meadow. Begin here.
- **MAZE** begins between walls, where food may lie out of reach behind one.
- **RIFT** begins before a closed gate. Twelve bumps open it, and food lies behind it.
- **RIVER** begins on the near bank of a river, with all the stone on the far side ([the river](Evo-habitats-river)).

The fifth, **OPEN WORLD**, is behind `>`. It goes on with [the world of the release](Evo-schools-and-duels-world), where four tribes already live and to which you can [send a creature of your own](Evo-playing-newcomer).

You can skip the menu: `kinetra --variant evo` starts ONE LINE, and `kinetra --habitat maze`, `rift`, `river` or `release-world` another card. `kinetra_evo` can found [many more worlds](Evo-reference).

## One line

![ONE LINE as the launcher's still shows it: the founder in the middle of the meadow, its ring half full](https://github.com/SMB-M87/Kinetra-Lab/raw/main/launcher/previews/evo-one-line.png)

The game gives the founder a name that depends on the seed; on seed 1 it is YARA. The camera follows her. The ring around her fills as she eats, and when it is full she has her first child, BO. From then on it is a family. When she dies, the camera passes to the oldest one alive, and so on down the family.

You can click her to give her food, or zoom with the wheel: the camera still passes on when she dies. That ends when you take the camera yourself. Click another creature and the camera stays with that one, also after it has died. A click on a camp or the ground, a drag, a press on the map, G, WORLD, REGION or CAMP, FOLLOW in the panel and CINEMA end it too, and a new click on the same creature does not bring it back. To help elsewhere and keep following the family, right-click: it opens the same menu and leaves the camera alone.

Nobody else walks into this world. If the family dies out, you have lost. From ONE LINE and RIVER you win with the first field, from MAZE and RIFT by reaching the river. [A card](Evo-playing-end) then tells how the run went.

The six chips at the top are your goals: CHILD, CAMP, FIRE, HUT, FIELD, and ACROSS for the first stone carried over the river. Each fills in with the time at which the family got there. Below them a clock counts down to the night. After four minutes it falls, for one minute, and hunters come. Only the light of a fire or a hut [keeps them off](Evo-habitats-night#night-and-day). So the first real question is whether your family finds fire in time.

You cannot light it for them. You can drop food so that there are more hands, and later wood so that the fire lasts. The [map](Evo-panels#the-map) at the top left shows which places are still to be found.

## Two views: PLAY and LAB

You see BO turn sharply, away from the food. Why? Press **LAB** in the top row. It is the same world at the same moment, but now you see how far each creature senses, what it is heading for, and what goes on in its brain.

- **PLAY** is for following the story: the world, the ladder and [a hand](Evo-hand) with three tools. The game starts here.
- **LAB** is for finding out why. It adds the panel of the creature you follow, a row of buttons called SEE, [the world's rules as sliders](Evo-rules), and [five stronger tools](Evo-hand#five-more-in-lab).

Switching changes only what you see. The time, the camera, the creature you follow and the charges of your hand stay as they were.

Each button of the SEE row draws one thing over the world. SENSES and GOALS start lit.

| SEE | What it draws |
| --- | --- |
| SENSES | A circle around each creature: how far it sees others, rocks and hunters. It smells food from three times as far |
| GOALS | A line from each creature to what it is after |
| TRAILS | Where each creature walked in the last six seconds |
| FAMILY | Lines between living parents and their children, gold for the creature you follow |
| DENSITY | Squares, brighter where more creatures stand |
| BONDS | Everybody's [family and bonds](Evo-family-and-bonds#seeing-it-in-lab), in gold and pink; only in a world with `--bonds` |
| GROUND | How rich the soil is, [in percent](Evo-window-traces#how-rich-exactly); only in a world with `--ground on` |

## Moving around

Evo is played with the pointer. The arrow keys, WASD and a gamepad do nothing in the world.

| Do this | To |
| --- | --- |
| Drag with the left button | Move the camera |
| Wheel, or pinch | Zoom, from [the whole world to one creature](Evo-window-zoom) |
| WORLD, REGION, CAMP, CREATURE | On land without an edge: [glide to that distance](Evo-window-zoom#the-bar) |
| Click a creature | Follow it, and open [the menu of your hand](Evo-hand) beside it; in LAB also open its panel |
| Click a camp or the ground | Let go of the creature, and open the menu there |
| Click the ground while a menu is open | Only close the menu |
| Right-click | Open the menu and keep following whom you followed |
| TAB | See the world in the [next view](Shared-views): 2D, 2.5D or 3D |
| PLAY, LAB | Switch between the two; there is no key for it |
| G | On land without an edge: go to the next group of creatures |
| STATS | Show or hide the [statistics](Evo-panels) |
| C, or CINEMA | Let the camera [find the story by itself](Evo-playing-cinema); any press in the world takes it back |
| RULES | In LAB: show or hide the [rules](Evo-rules); R picks one, Q and E move it |
| `?` | Explain whatever you point at |

## Following a creature

A click selects at the moment you let go, and only if the pointer hardly moved. So you can drag starting on a creature without selecting it.

In PLAY the creature you follow gets a ring, and its name if it has one. In LAB a panel opens as well, with its goal, its senses, [its family](Evo-family-and-bonds#seeing-it-in-lab) and [its brain at work](Evo-window#a-brain-at-work). Going to LAB while you already follow a creature opens its panel at once. The `×` closes the panel and you keep following; the next click on a creature opens it again.

Dragging the ground releases the camera and leaves the panel open. FOLLOW in the panel is lit while the camera follows, and switches that on and off. RENAME gives the creature a name, and KEEP saves a grazer [as a file](Evo-playing-newcomer#a-creature-as-a-file).

When you let go of a creature in a walled world, the camera returns to the overview if that is where you came from, unless you moved it in between.

## On a phone

Tap instead of click, drag with one finger to move, pinch to zoom, and [hold one finger still](Evo-hand#by-touch) for a right click. The G button jumps to the next group, and the map folds to one line with its `-`.

The top row is too short for everything, so the ladder moves to a second row. In LAB the SEE buttons form a strip below it, which you drag sideways. A creature's panel comes up as a sheet from the bottom, one part at a time behind the tabs SENSES, GOAL and BRAIN; FOLLOW, RENAME and its family are behind GOAL. In landscape it stands beside the G button, and where the window is wide enough it leaves a strip free for the menu of your hand. STATS and RULES need the same room, so each takes the place of the other two; tap a creature and its panel comes back.

Typing a name needs a keyboard. If you pressed RENAME without one, a tap beside the field cancels it.

## Settings and debug mode

Ctrl or SETTINGS opens the panel that every lab has, with the [view](Shared-views), sound, calm mode and the way back. HABITATS there returns to Evo's page in the launcher. In an open world, LET ONE IN takes [a creature from a file](Evo-playing-newcomer#a-creature-as-a-file).

Debug mode is for whoever works on Evo. It works in PLAY and in LAB and adds:

- **Time.** Space pauses, T runs one step and V switches slow motion ([time controls](Launcher-overlays#time-controls)). Your hand still works while time stands still.
- **The debug menu**, under Shift+Ctrl: the speed of the world, up to a million steps per second to let generations fly by, a restart, LAYERS with lines for speed, sight and goals, and SYSTEMS, where you [switch off a part of the tick](Launcher-overlays-debug#switching-systems-off).
- **OVERLAYS**, colors over the ground for territory, food, firelight, smoke, hearing or energy. Click a row of the legend to hide its color.
- **The whole brain** of the creature you clicked, with [every input on a row of its own](Evo-window#the-whole-brain). In LAB it takes the place of the creature's panel.
- **Exact numbers under STATS**, with the census and the chronicle where [the window has room](Evo-panels#what-debug-mode-adds).

SENSES and GOALS under LAYERS are the same two switches as in the SEE row.

RESTART begins again on the next seed. In a stored world it goes back to the moment that was stored. The rules you changed and the systems you switched off stay that way.

## Behind the controls

Whether you look at PLAY or LAB, and which layers are lit, is kept in the `Application` ([application.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/application.h)), beside the world and never in it. The session in [session.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/presentation/session.h) turns input into actions through Evo's own table of keys (`evo::bindings()`) and touch buttons (`evo::touch_controls()`). The [labs' guide](Shared-controls#one-button-that-clicks-and-drags) explains why some labs are played by pointer only. A line's rules, names and food are in [configuration.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/configuration.h), its ladder in [ladder.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/ladder.h). The ladder and the tool that measures many runs read the same events, so the chips show what the [findings](Evo-findings) report.
