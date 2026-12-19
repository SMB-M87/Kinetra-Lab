# UI study: what works in the other labs

This study looked at what Demo, Dotio, i4sim and the launcher show on screen, and how, with each debug layer group on and off. Every frame was captured offscreen with the [capture tool](https://github.com/SMB-M87/Kinetra-Lab/wiki/Tools-capture). The study chooses five things for Evo to adopt and lists what the UI kit should own. It feeds the UI kit ([#701](https://github.com/SMB-M87/Kinetra-Lab/issues/701)) and Evo's overlays ([#629](https://github.com/SMB-M87/Kinetra-Lab/issues/629)), clusters ([#631](https://github.com/SMB-M87/Kinetra-Lab/issues/631)) and zoom ([#630](https://github.com/SMB-M87/Kinetra-Lab/issues/630)). Issue: [#646](https://github.com/SMB-M87/Kinetra-Lab/issues/646).

It judges layout and information, not glyphs: the frames predate the UI font and show the 5 × 7 bitmap font, which Nunito has since replaced (#741) ([Text and the font](#text-and-the-font)).

*Snapshot of v0.2.1, made for [#646](https://github.com/SMB-M87/Kinetra-Lab/issues/646) on 2026-12-10.* What "Evo today" and the tables below describe is Evo as it was then. Since then:

- **The census panel** ([#629](https://github.com/SMB-M87/Kinetra-Lab/issues/629)) replaced the rows of yellow text at the bottom left: a row per tribe with its color, school, grazers and a bar of its share (pick 1).
- **The legend** (#629) names each overlay's colors while the overlay is on (pick 2).
- **The map** ([#631](https://github.com/SMB-M87/Kinetra-Lab/issues/631)) shows the open world's explored squares and its groups of creatures, with NEXT GROUP to jump between them.
- **Still open:** the state word, the explanation for the selected creature and the inspector (picks 3 to 5) wait for the zoom of [#630](https://github.com/SMB-M87/Kinetra-Lab/issues/630) and the kit of [#701](https://github.com/SMB-M87/Kinetra-Lab/issues/701).

What the window draws now is in [Evo's reference](https://github.com/SMB-M87/Kinetra-Lab/wiki/Evo-reference#what-the-window-draws).

## Table of contents

- [How the frames are made](#how-the-frames-are-made)
- [Evo today](#evo-today)
- [Demo](#demo)
- [Dotio](#dotio)
- [i4sim](#i4sim)
- [The launcher](#the-launcher)
- [Across the labs](#across-the-labs)
- [Text and the font](#text-and-the-font)
- [Five to adopt](#five-to-adopt)
- [A newcomer's check](#a-newcomers-check)
- [What goes where](#what-goes-where)

[Evo](https://github.com/SMB-M87/Kinetra-Lab/wiki/Evo) · [Decisions](https://github.com/SMB-M87/Kinetra-Lab/wiki/Evo-decisions) · [Documentation index](https://github.com/SMB-M87/Kinetra-Lab/wiki/Home)

## How the frames are made

Each frame is a scene of `kinetra_capture`: the same session, seed (42) and moment as the gallery's screenshot of that lab, with one layer group or panel switched. Its frame stays the same from run to run. The gallery's own scenes are linked from [docs/media](../../../docs/media/README.md). The study's scenes are called `study-*` and are stored in [ui-study/](ui-study/) at 1920 × 1080. They are rendered only by name, never by `capture_media.sh`:

```sh
cmake --preset graphics && cmake --build --preset graphics --target kinetra_capture
build-graphics/kinetra_capture <dir> study-demo-forces study-i4sim-paths   # any study-* or gallery scene
```

The scripts are in [scenes.cpp](../../../tools/capture/src/scenes/scenes.cpp), section *The UI study*. They click rows by label. A renamed row stops the scene and lists the rows that were there; then follow the label and render it again. Each lab starts with its own layers on: Demo with VELOCITY and PATHS, Dotio with none, and i4sim with GRID, PATHS, VELOCITY, FORCES, BORDERS and DETECTION. A frame of one group switches the others off.

## Evo today

The frame every pick was measured against: the meadow with camps after 90 seconds, in v0.2.1.

![Evo's meadow with camps after 90 s](ui-study/study-evo.png)

| Element | What it shows | How | Works for a newcomer? |
| --- | --- | --- | --- |
| HUD rows (bottom left), since replaced by the census panel (#629) | Census, crafts, camps, chronicle line | Five rows of yellow and orange text: `CREATURES 144  T0 133  HUNTERS 11 …`, `KNOW FIRE 45  BUILDING 0 …` | No: abbreviations (`T0`), no units, and a row of zeros for crafts not yet found. It is the problem #629 names |
| Population graph (bottom right) | Creatures over the last ten minutes | Small line graph with a title | Yes: titled, with a time span |
| Hand toolbar (top) | `1 FOOD`, `2 FIRE` | Buttons with their key | Yes: the key is on the button |
| World | Tribes by color, sight rings, camps with fire glow and smoke reach, food | Flat shapes and rings | Partly: the colors and rings carry meaning that nothing names |
| Debug menu | RUNNING, SINGLE TICK, UPS, FPS, RESTART, ZOOM, and LAYERS: VELOCITY, SENSES, GOALS, TERRAIN | The shared debug menu; no swatches | Then, the layers had no swatch (#629's legend has since named their colors), so nothing ties a layer to its color ([frame](ui-study/study-evo-debug.png)) |
| Brain panel | The selected creature's brain, live | Panel on click, with LOCK CAMERA ([clip](../../../docs/media/evo-brain-clip.gif)) | Yes, for a curious viewer; it has no plain-language line |

## Demo

![Demo's debug view with LAYERS open](../../../docs/media/demo-aids.png)

| Element | What it shows | How | Works for a newcomer? | Frame |
| --- | --- | --- | --- | --- |
| Normal view | Agents, obstacles, the player | Flat shapes, one HUD line | Calm, but the HUD line (`CHUNKS 144 AVOID LIMIT 0`) is for programmers | [demo](../../../docs/media/demo.png) |
| Debug menu, LAYERS | Every layer as a check row with a color swatch; parts indented under their layer | Rows with a check mark, label, swatch at the right edge | Yes: the swatch is a legend that sits where the switch is | [layers off](ui-study/study-demo-layers-off.png) |
| VELOCITY | Where each agent goes, how fast | A yellow-green arrow, as long as its share of MAX SPEED | Yes, once the swatch is seen | [velocity](ui-study/study-demo-velocity.png) |
| FORCES | Why it turns: SEEK, AVOIDANCE, RESULT | One arrow per part, each in its own color | Too much at once for a whole crowd; fine for one agent | [forces](ui-study/study-demo-forces.png) |
| PATHS | The route an agent follows | Blue line with dots at its waypoints | Yes where routes exist; in Terrain no agent has one, so switching it on shows nothing and does not say why | [Terrain](ui-study/study-demo-paths.png), [Bottleneck](ui-study/study-demo-bottleneck.png) |
| COLLISION SHAPES, ACTIVE AGENTS, HOME RANGE | Outlines, awake agents, each agent's home | Red outlines, yellow rings, a purple line to home | Readable together because each has its own color and shape | [shapes](ui-study/study-demo-shapes.png) |
| AIDS for one agent | Whom it answers (ENCOUNTER), the velocity it wants, its trail and what it senses | A pink line to the neighbor with the time to contact on it (`1.5 S`), rings, a fading trail, sensing cells | The best explanation in the labs: drawn on the world, for the selected one only, with a number and its unit where it applies | [aids](../../../docs/media/demo-aids.png) |
| Inspector | The selected agent's state, motion and route | Panel at the top right: sections, label and value columns, units (`UNIT/S`), LOCKED, close X | Yes: grouped and with units; long raw values (`6.65384674`) are noise | [aids](../../../docs/media/demo-aids.png), [design shot](../../../docs/media/demo-agent-inspector.png) |
| Debug menu, MOTION | The tunable values | Number rows with `−` and `+` | For programmers; the rows have no explanation | [debug](../../../docs/media/demo-debug.png) |
| Settings panel | STATISTICS, DEBUG MODE, FRAME TIMES; folded SIM CONTROLS and DEBUG CONTROLS; SCENARIOS, RESUME, EXIT | Centered panel, its key (`CTRL`) in the header | Yes: the controls are one click away and the panel names its own key | [settings](ui-study/study-demo-settings.png) |

## Dotio

![Dotio's AI states, collision shapes and active agents](ui-study/study-dotio-states.png)

| Element | What it shows | How | Works for a newcomer? | Frame |
| --- | --- | --- | --- | --- |
| Normal view | The player, enemies, bolts, the maze | Flat shapes; bars for HEALTH, MANA, BULLET SPEED | Yes: each bar carries its name inside it | [dotio](../../../docs/media/dotio.png) |
| AI STATES | What each enemy is doing | A small word over the enemy (`ATTACK`, `WANDER`) in the color of its state | Yes: the clearest "what is it doing now" in the labs, and it costs one word | [states](ui-study/study-dotio-states.png) |
| VELOCITY, FORCES | Motion and steering: STATE, PASSING, SEPARATION, RESULT | Arrows, as in Demo, in other colors | As in Demo | [velocity and forces](ui-study/study-dotio-velocity-forces.png) |
| PATHS | WANDER, PURSUE, KAMIKAZE, RECOVERY routes | Lines in the color of the state | At this moment no enemy follows a route, so the layer draws nothing and does not say so | [paths](ui-study/study-dotio-paths.png), [clip](../../../docs/media/dotio-debug-clip.gif) |
| COLLISION SHAPES | The maze's cells and the bodies | Light-blue outlines over the walls | Useful for a programmer, noise for a viewer | [states](ui-study/study-dotio-states.png) |
| AIDS for one enemy, inspector | As in Demo, with the camera LOCKED on the enemy | The same panel and drawing as Demo's: shared code | Yes; the same look in two labs is already the kit's first widget | [aids](../../../docs/media/dotio-aids.png) |
| Settings panel | As in Demo, with DIFFICULTY; SIM CONTROLS open lists `WASD / ARROWS  MOVE`, `HOLD CLICK  SHOOT`, `MOUSE  AIM` | Key and action in two columns, dimmed | Yes: a first-start guide in miniature | [settings](../../../docs/media/dotio-settings.png) |

## i4sim

![i4sim's debug view with every default layer](../../../docs/media/i4sim-debug.png)

| Element | What it shows | How | Works for a newcomer? | Frame |
| --- | --- | --- | --- | --- |
| Normal view | The floor, producers and movers | Each object has its name on a black tag (`KUKA_4`, `APM4230_7`); two yellow HUD lines | The name tags answer "what is this" at a glance; the HUD lines (`HORIZON 0.16 STEP 200`) do not | [i4sim](../../../docs/media/i4sim.png) |
| All layers off | The floor in Debug Mode | Rows without swatches for GRID, HEATMAP, PATHS, FORCES, AIDS, BORDERS | Some rows have a swatch and some do not, so the legend is incomplete | [off](ui-study/study-i4sim-layers-off.png) |
| GRID, HEATMAP | Route cells, and their weight | Outlines; a tint by weight | HEATMAP is empty with the plain A* planner the captures use, and does not say why | [grid and heatmap](ui-study/study-i4sim-grid-heatmap.png) |
| PATHS | ROUTES, RETREAT TARGETS, PASSING TARGETS | Purple polylines from each mover to its goal | Yes: the clearest overview of "where is everyone going" | [paths](ui-study/study-i4sim-paths.png) |
| VELOCITY, FORCES | Motion; SEEK, COLLISION, BORDER, PREDICTIVE, RESULT | Arrows in five colors | Busy over a fleet: five arrows per mover | [forces](ui-study/study-i4sim-forces.png) |
| BORDERS, DETECTION, CONTACT SHAPES | Walls, traffic zones, each mover's detection radius, contact boxes | Orange outlines, blue circles, red boxes | Readable, because each is a different shape as well as a color | [borders](ui-study/study-i4sim-borders.png) |
| AIDS, ALL BODIES | Encounters, wanted velocity and trails of every mover | As in Demo, for the whole fleet, with times to contact | For a crowd it is a picture of the traffic, not of one decision | [aids](../../../docs/media/i4sim-aids.png) |
| Inspector | A stalled mover | The shared panel | Yes | [design shot](../../../docs/media/2026-11-26-i4sim-stall-inspector.png) |
| Settings panel | As in Demo, with BLUEPRINTS | The shared panel | As in Demo | [settings](ui-study/study-i4sim-settings.png) |
| Showcases | One rule in a small scene | A scene that loops, with the default layers | Yes: one idea at a time | [make way](../../../docs/media/i4sim-showcase-make-way-clip.gif) |

## The launcher

| Element | What it shows | How | Works for a newcomer? | Frame |
| --- | --- | --- | --- | --- |
| Application list | DEMO, DOTIO, I4SIM, EVO, EXIT | Wide rows; the selected one lighter | Yes | [launcher](../../../docs/media/launcher.png) |
| Preview card | A still of the selected lab and one sentence about it | Picture over text in a card at the right | Yes: what it is and what it looks like before choosing | [launcher](../../../docs/media/launcher.png) |
| Configuration pages | Demo's scenarios, Dotio's difficulty, Evo's HABITATS, SCHOOLS, OPEN WORLD | A list with a subtitle (`SELECT CONFIGURATION`) | Evo's page has no preview and no sentence, so HABITATS, SCHOOLS and OPEN WORLD say nothing to a newcomer (v0.2.1; #636 made it LEARN and PLAY with a card per world, and #937 a page of picture cards per lab, which the links show) | [Evo](../../../docs/media/launcher-evo.png), [Demo](../../../docs/media/launcher-demo-scenarios.png) |

## Across the labs

| Kind | Where it works best | What goes wrong elsewhere |
| --- | --- | --- |
| Inspectors | Demo and Dotio share one panel: sections, two columns, units, LOCKED, close X | Raw values with eight decimals; no line that says what the object is |
| Path previews | i4sim's PATHS over the whole floor; Demo's in its showcases | In Terrain and in Dotio the layer is often empty, with no hint |
| Avoidance shapes | AIDS for one selected body: the encounter line with its time to contact | FORCES for every body at once becomes a tangle of arrows |
| Labels on objects | Dotio's state word over each enemy; i4sim's name tags | Demo and Evo drew no label at all (Evo's state word waits for #630) |
| Legends | The swatch at the end of each layer row | Group rows lack it in all three labs, Evo's layers had none then (#629's legend since), and the same layer (VELOCITY) is yellow-green in Demo and Dotio but cyan in i4sim |
| Menus | The shared debug menu: sections, swatches, `−`/`+` values, its key in the header | Value rows carry no explanation |
| HUD lines | Dotio's named bars | Yellow lines of abbreviations in Demo, i4sim and most of all Evo (replaced there by #629's census panel) |
| Controls help | The settings panel's folded SIM CONTROLS | It is hidden until the panel is opened |
| Minimap | None then: Dotio's is planned in [#489](https://github.com/SMB-M87/Kinetra-Lab/issues/489) | Nothing to learn from then; Evo's map has since landed with #631, Dotio's waits for #489 |
| End report | None yet: i4sim's is planned in [#494](https://github.com/SMB-M87/Kinetra-Lab/issues/494) | Nearest today: Evo's population graph and i4sim's statistics lines |

## Text and the font

When the study was made, all text was the uppercase 5 × 7 bitmap font in three sizes: small for HUD lines and tags, medium for menus and panels, large for the launcher's title. Nunito replaces it in every overlay (decided with the user on 2026-12-10). That changes the glyphs and makes widths proportional, but not what is shown or where. Three places depend on the fixed width today, and the kit has to lay them out instead of spacing them: the inspector's value column, the key and action columns of SIM CONTROLS, and HUD lines joined with double spaces. Lowercase makes the state words and tags quieter than today's capitals. The study keeps its frames from before the font; only frames whose point is text width are rendered again by name once Nunito is on `main`, as part of #701's style screenshots.

## Five to adopt

Each candidate is scored by which of a newcomer's questions it answers, taken from [#643](https://github.com/SMB-M87/Kinetra-Lab/issues/643):

- **a**: what is this?
- **b**: what do the colors mean?
- **c**: what is it doing now, and why?
- **d**: what does this number mean?
- **e**: what can I do here?

The cost in Evo is 0 when it is there already, 1 when it is a widget of the kit, and 2 when it is new drawing in Evo. The five with the most answers win, and a lower cost breaks a tie.

| Candidate | From | Answers | Cost | Lands in |
| --- | --- | --- | --- | --- |
| **Legend from swatches**, always visible, every row with its color | All debug menus | a, b | 1 | #701's legend widget; #629's overlays |
| **Inspector panel** with sections, units and a one-line "what is it" | Demo, Dotio | a, d | 1 | #701's panel; #630's creature level; #629's hover |
| **A state word over the object** | Dotio's AI STATES | a, c | 2 | #630's creature level; #629 |
| **The explanation for the selected one**: its sight, whom it answers, and the time or distance on the line | Demo's and Dotio's AIDS | c, d | 2 | #629's hearing overlay; #630 |
| Preview card with one sentence for each choice | The launcher's list | a, e | 1 | #636 (Evo's launcher page); #701's card |
| Name tags on objects | i4sim | a | 2 | #631's cluster labels |
| **Bars with their name inside**, and a unit | Dotio's HUD | d | 1 | #629's census panel |
| Controls help in the settings panel | All labs | e | 0 | Already in Evo's panel; #701's hints |
| HUD lines of abbreviations | Demo, i4sim, Evo | none | | Replaced by #629's census panel |

By the score, the preview card was fifth. The [newcomer's check](#a-newcomers-check) found that it answers nothing on the play screen, and that the numbers (d) stay the hardest question. So named bars take its place: of the candidates that answer (d), they alone answer it on the play screen without a selection. The preview card stays a task of #636.

The five, in the order a newcomer meets them:

1. **Bars with their name and unit** instead of the HUD rows: one bar per tribe with its color, name and count, then food, births and deaths per minute ([Dotio's bars](../../../docs/media/dotio.png) against [Evo's rows](ui-study/study-evo.png)). It is the census panel of #629, shaped as Dotio's HUD.
2. **A legend from swatches** that stays visible while an overlay is on. Every Evo layer and overlay gets its color, the group rows too, and VELOCITY gets one color across the labs ([Demo's rows](ui-study/study-demo-shapes.png) beside [Evo's](ui-study/study-evo-debug.png)).
3. **A state word over a creature** at close zoom: eating, carrying, fleeing, hunting, in the tribe's color ([Dotio](ui-study/study-dotio-states.png)).
4. **The explanation for the selected creature**: its sight ring, the creature it reacts to, with a line and the distance or time on it, and its trail. It is drawn for the selected one by default, and for all only on request ([Demo's AIDS](../../../docs/media/demo-aids.png)).
5. **The inspector panel** for a creature and a camp: sections, rounded values with units, and a first line that says what it is ([Dotio's](../../../docs/media/dotio-aids.png)). Evo's brain panel becomes one section of it.

Not adopted: HUD lines of abbreviations (#629 replaces them), and a layer that draws nothing without saying why. The kit should show "nothing to draw: no creature has a route" on such a row.

## A newcomer's check

A fresh session without any context received Evo's [frame](ui-study/study-evo.png) and the frames of the five picks, and was asked #643's questions. It is the [newcomer test](https://github.com/SMB-M87/Kinetra-Lab/issues/643) in small. It found:

- **Evo alone.** It saw creatures, food and fires, but could only guess what the colors, rings, grey discs and dashes mean. It could not tell what any creature is doing or why. It read the bottom rows as counts, but did not know `T0`, `CALLING`, `DILIGENCE`, `DELIVERED` or `4.4 / 9`. It guessed that `1 FOOD` and `2 FIRE` place food or fire, but nothing confirms that.
- **The legend** answers what each mark is and what the colors mean.
- **The state word** answers what a creature is doing, but not why.
- **The explanation for the selected one** shows where one creature is heading and what it senses.
- **The inspector** goes deepest on what one creature is doing and partly on what it is, but says nothing about the crowd.
- **The preview card** helps with the big picture, but answers none of the questions on the play screen.
- **Hardest left:** the numbers at the bottom, then what the toolbar's buttons do.

What follows from it:

- Named bars replace the preview card among the five ([above](#five-to-adopt)).
- Every number that stays gets #701's explain card. The hover text of #629 is its content.
- The toolbar gets a hint line from #701's hints: "right click: scatter food".
- The "why" of a state word is the inspector's first line: "eating: energy 0.4, food in sight".

## What goes where

**To the UI kit (#701)**, every mechanism seen in two or more labs, with the lab where it works best:

| Mechanism | Best today | Note for the kit |
| --- | --- | --- |
| Panel with sections and two columns | Demo's and Dotio's inspector | Columns by layout, not by spaces, for Nunito; rounded values with units; a first line in words |
| Legend | The swatch on a debug-menu row | A widget that also stands alone, outside the menu; every row with a color has one; one color per concept across the labs |
| Toggle row with swatch and parts | The shared debug menu | A row that draws nothing says why |
| Label on an object | Dotio's state word, i4sim's name tag | One style for tags in the world, in the object's color, legible at every zoom |
| Card with a picture and one sentence | The launcher's preview | The explain card of #701 can be the same widget |
| Key hints | SIM CONTROLS, the toolbar's `1 FOOD` | Key and action in two columns; feeds #701's hints |
| Named bar | Dotio's HUD | For #629's census panel |

**To Evo**, the five picks, by issue:

| Pick | Issue |
| --- | --- |
| Named bars with units instead of the HUD rows | #629 (census panel) |
| Legend from swatches | #629 (overlays and legend) |
| State word over a creature | #630 (zoom: the creature level) |
| Explanation for the selected creature | #629 (hearing overlay), #630 |
| Inspector panel for a creature and a camp | #630, #629 (hover), #631 (a cluster's panel) |
