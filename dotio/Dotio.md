# Dotio

Dotio is the survival game of Kinetra-Lab: the player walks a seeded, endless maze while enemies wander, attack, pursue, recover and turn kamikaze, decided by a small state machine with fuzzy rules. It was ported from an independent game ([provenance](#provenance)) onto Kinetra's simulation and runtime. The bundled launcher starts it, and so does its own executable `kinetra_dotio`. [Setup and commands](Project-overview#quick-start) are in the root README.

![Dotio: the player walks the maze while enemies wander, attack and pursue](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/dotio-clip.gif)

## Table of contents

- [Purpose and scope](#purpose-and-scope)
- [Concepts](#concepts)
- [Start](#start)
- [Controls](#controls)
- [On screen](#on-screen)
- [Structure](#structure)
- [How it works](#how-it-works)
- [Invariants and contracts](#invariants-and-contracts)
- [Changing this module](#changing-this-module)
- [Tests](#tests)
- [Open points](#open-points)
- [Provenance](#provenance)

[Parent guide](Labs) · [Project overview](Project-overview) · [Documentation index](Home)

## Purpose and scope

Dotio owns its game rules: the maze, the population, the AI states, combat, difficulty and its debug menu. The mechanisms come from Kinetra: route planning on a `kinetra::WeightedGrid` kept in step with a `kinetra::OccupancyRaster`, route following (`kinetra::RouteFollower`), physics, collision and sweeps, head-on passing (`kinetra::PassingCoordinator`), the event log, the tick's order (`kinetra::Pipeline`, `kinetra::Every`), the enemy's state machine (`kinetra::StateMachine`), the debug layer set, and the window, overlays and session hosting. Dotio does not use `kinetra::Navigation` or Kinetra's steering models: those work on body geometry, while Dotio's world is a raster of square cells.

The logic (`kinetra_dotio_logic`) is headless and builds without the runtime; the replay (`kinetra_dotio_replay`), headless too, records a run and plays it again over the logic and `Kinetra::Control`; the agent player (`kinetra_dotio_agent_logic`, executable `kinetra_dotio_agent`), headless too, plays Dotio through its agent channel and scores the rounds; the presentation (`kinetra_dotio_presentation`) maps input to commands and draws, and holds no game rule.

## Concepts

| Term | Meaning |
| --- | --- |
| Legacy pixels | The game logic's unit, from the original game: 100 per grid cell, +Y down the screen, speeds per update |
| World units | Kinetra's unit, which the commands, the camera and the drawing use: 25 legacy pixels, +Y up. `to_world` and `from_world` in [application.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/application.h) are the only conversion; both units are `kinetra::Vec2`, so a vector's name says which it holds |
| Update, decision tick | One fixed step of 1/60 s; every third update (20 Hz) enemies look, decide and plan. Speeds are legacy pixels per update |
| Grid, cell | The 155×155-cell occupancy raster of the resident window (`dotio::Grid`); `GridEntry` is one (row, column) |
| Resident window, district | The part of the endless maze loaded around the player, shifted in 16-cell steps (`Simulation::world_offset()`); a district is a 32×32-cell part generated from the seed and its absolute position |
| Route | The waypoints an enemy follows on the grid's `WeightedGrid`, held by its `kinetra::RouteFollower` (`Enemy::route`) |
| Fear | An enemy's caution, about 2 to 10: the distance it keeps when attacking and how far it runs to a shelter |
| Shelter | A cell out of the player's sight that a recovering enemy runs to (`plan_shelter`) |
| Activity, retention | The rectangles around the player inside which enemies are simulated, and outside which they are retired |
| Explored map | The cells the player has seen in this life, one bit and the wall per cell by district (`ExploredMap`, `Application::explored()`); what the minimap shows |
| Pool | Fixed slots for 666 enemies, 666 arrows and 20 bolts (`TrackerData`); slots are reused, never reallocated |
| Replay | A finished run kept as its seed and the input that changed, played again by running the game again ([the replay](#the-replay)) |

## Start

The bundled launcher's DOTIO card opens a page of four cards, EASY, MEDIUM, HARD and LEGENDARY, each with its still and its line, and a pick plays: Dotio has no scenes or files to choose (#941) ([difficulty page](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/launcher-difficulty.png)); resting on one plays it in the card's overlay, and DIFFICULTY in the settings panel returns there. `--variant dotio --difficulty hard` skips the menu. `kinetra_dotio` accepts `--difficulty easy|medium|hard|legendary`, `--frames`, `--seed N` and `--data DIR|memory` (where the run keeps its saved data, [saved data](Shared-saved-data)); both executables print the seed they play, and the same seed and input give the same game.

`kinetra_dotio --seed N --ticks N --inspect SLOT-GENERATION` writes the inspector of one enemy (title ENEMY 0-1 → `--inspect 0-1`) as one JSON record per update, without a window. `kinetra_dotio --seed N --control-port N` runs it without a window under the [agent channel](Shared-diagnostics#agent-channel); `inspect 0-1` there names the same enemy, and `go`, `shoot`, `observe` and `outcome` let an agent play it ([the agent channel](#the-agent-channel)). Both work in a build without the runtime too.

## Controls

| Input | Behavior |
| --- | --- |
| WASD / arrows | Move the player; in Ghost, only the camera |
| Hold left click | Aim and shoot; in Ghost, teleport the player |
| Shift+right-click | Inspect the enemy under the pointer; LOCKED keeps the camera on it (Ghost wins) |
| SETTINGS / Ctrl | Open the settings panel and pause |
| Space, T, V, in debug mode | Pause and play, run one update, and slow motion (1, 1/2, 1/4, 1/8 of the UPS): the [time controls](Launcher-overlays#time-controls) every lab shares, held in `Application::time()`. Everything slows, the player too: a held key acts on each update that runs, a stepped one included |
| DEBUG / Shift+Ctrl | Open the debug menu, which switches Debug Mode on |
| Wheel, ZOOM row | Zoom in Debug Mode: 2.5–50 px/unit, 25–50 outside it |
| M, click or tap on the small map | Open the large map of this life, while the world runs on; M or any click closes it ([minimap](#the-minimap)) |
| Click or tap - on the small map's title | Fold the small map to its title row, against the nearest side edge; + or its title opens it again ([HUD places](#hud-places)) |
| Drag the grip beside the small map or the bars | Move it anywhere in the window, with the mouse or a finger; it snaps to the margin and the middle and stays there in every next game ([HUD places](#hud-places)) |
| Click or tap % on the map's title or under the bars' grip | Fade the map or the bars to 70 and 40 percent, then back to full |
| SETTINGS → RESET HUD | Put the map and the bars back in their own places, at full opacity, the map unfolded |
| Touch: left stick | Comes to where the thumb lands on the left half, near the stick; slide from there to move the player, faster the further you slide; nothing moves on the landing |
| Touch: FIRE stick | Comes to where the thumb lands on the right half, near the stick; slide from there to aim and shoot while it points; nothing fires on the landing |
| Space, Enter, click or tap, on the end screen | Start a fresh run on the seed in the card's SEED field, half a second after the card shows; NEW or an empty field takes a random seed ([the end screen](#the-end-screen)) |
| LAUNCHER or Escape, on the end screen | Back to the launcher's front page, half a second after the card shows; the settings panel does not open over the card ([the end screen](#the-end-screen)) |

Dotio's bindings (`dotio::bindings()`: the Lab's move, fire on the left mouse button) and its on-screen controls (`dotio::touch_controls()`, the two sticks above, both Kinetra's floating sticks, so a shot never goes off where the thumb happened to land: [#1072](https://github.com/SMB-M87/Kinetra-Lab/issues/1072)) show and hide as in every lab ([touch controls](Labs#touch-controls)); while the sticks show, the HEALTH, MANA and BULLET SPEED bars sit between them. The rates and population rows above them start where the bars are placed, also after the player moved them, or further left where the widest row would not fit right-aligned; that start and the text's scale come from a width that holds every frame, the widest statistics at four-digit rates with the longest slow label of Kinetra's `TimeControl`, or the live width when wider, so the rows hold still as the numbers change and never slide into the move stick ([#1178](https://github.com/SMB-M87/Kinetra-Lab/pull/1178)). On a phone the statistics are therefore a little smaller, also at normal speed.

SETTINGS and DEBUG open the [settings panel](Launcher-overlays#settings-policy) and the [debug menu](Launcher-overlays#debug-menu) every lab shares; Dotio's rows, its enemy tuning and its SYSTEMS switches are listed with their cards ([cards](Dotio-docs-cards#the-debug-menu)).

## On screen

Everything Dotio draws has an explain card, as in every lab ([explain cards](Labs#explain-cards)): the `?` button at the right of the toolbar turns explain mode on. Dotio's card blocks are on its [cards page](Dotio-docs-cards), compiled into [cards.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/src/cards.h). A test plays each difficulty with every layer and section on and requires that nothing on screen lacks a card (`kinetra_dotio_explain_tests`).

- **The minimap.** A small map top right shows the cells around the camera as far as they were seen in this life, the enemies on screen and the player; M or a press on it opens the large map of every cell seen since the last death ([the minimap](#the-minimap)).
- **The end screen.** At a death the world slows to a stop and a card says how the round ended, plays the last five seconds again as a killcam beside the health of those seconds, and shows the maze's seed; Space, Enter, a click or a tap plays that maze again from its start, or the seed typed into the card ([the end screen](#the-end-screen)). WATCH plays the whole run again in the replay studio and REPLAYS lists the kept ones ([the replay](#the-replay)).
- **Explain mode.** While `?` is lit, Kinetra's kit draws a thin border around the window and a small `?` beside the pointer; the game keeps running. Nothing starts by itself at a first start, and no strip of hints shows (#938).
- **Memory.** The run's CALM MODE, SOUND and store live in the launcher's `GuideMemory` for Dotio ([shared Lab code](Labs#shared-lab-code)), so a new difficulty keeps them.

What an enemy's color and glyph say is in [AI states](#ai-states).

## Structure

```mermaid
flowchart LR
    Session["Session: input, commands, debug panel"] --> App["Application: run clock, GameTick, explored map, debug rows"]
    App --> Simulation["Simulation: residency, population, order of an update"]
    Simulation --> Grid["Grid: kinetra::OccupancyRaster"]
    Simulation --> Enemy["Enemy: AI state, bow and route"]
    Simulation --> Projectiles["Projectiles: arrows, bolts, hits"]
    Simulation --> Crates["Crates"]
    Simulation --> Passing["EnemyPassing: kinetra::PassingCoordinator"]
    Simulation --> Pursuit["PursuitPlanner: the pursuit group's search"]
    Enemy --> Grid
    Simulation --> Physics["Kinetra physics: held bodies, contacts, sweeps"]
    Presentation["Presentation: camera, drawing"] --> App
    Presentation --> Runtime["Kinetra Runtime"]
```

*Takeaway:* only the session and presentation know the runtime and draw; the simulation, its enemies, projectiles, crates, passing, pursuit search and the grid are headless, and the grid is the single owner of walls for collision, sight and planning.

`Application` owns the `Simulation` through a `unique_ptr`, so its address stays stable: enemies and their states keep pointers to it. `dotio::Session` ([session.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/presentation/session.h)) also returns its `Application`, so the [capture tool](Tools-capture)'s scripted player reads the world and answers with ordinary input.

| Folder of `include/dotio/` and `src/` | Content |
| --- | --- |
| top level | `Application`, `Simulation`, difficulty presets and the zoom limits |
| `entities/` | Player, enemies, arrows, bolts, crates and their physics; `Neighbors`, the broad phase of enemy separation |
| `ai/` | The five state types and `EnemyStates`, steering wander, fuzzy rules, `EnemyPassing`, the pursuit search (`PursuitPlanner`) and the pool `Tracker` |
| `navigation/` | The grid, `plan_route`, `plan_shelter`, `PassWithin`, grid cells and the `ExploredMap` |
| `frame/` | `GameTick`, and the snapshots drawing blends between ticks |
| `debug/` | The layers, the menu rows and the AIDS trails |
| top level: `killcam.h` | The killcam: a ring of snapshots and frame inputs that re-runs the last seconds before a death ([the killcam](#the-killcam)) |
| top level: `replay.h` | The replay, library `kinetra_dotio_replay`: `ReplayRecorder`, `open_replay` and `ReplayPlayer` over Kinetra's run record ([the replay](#the-replay)) |
| top level: `agent.h`, `src/agent/` | The agent player, library `kinetra_dotio_agent_logic`: the policies, the rules player's weights, the episodes, their scores and the watchable replay; `main.cpp` is `kinetra_dotio_agent` ([the agent player](#the-agent-player)) |
| `agent/` (beside `include/`) | The rules player's committed weights, `weights-<difficulty>.json`, built into the library |
| top level: `record.h` | The record: the best round per difficulty (`RecordBook`) and when a round (`RoundNumbers`) beats it |
| `presentation/` | Session and drawing, the minimap (`map.cpp`), the record's file (`record_file.h`), the HUD's places (`hud_file.h`), the end screen's card and slow-down (`end_screen.h`), the kept replays (`replay_file.h`) and the replay studio and its list (`replay_studio.h`), and what explain mode registers (`explain_screen`) with the guide; needs `Kinetra::Runtime` |
| `src/cards.h` | The explain cards, generated from its [cards page](Dotio-docs-cards) |

## How it works

### A frame and its ticks

`Application::advance` turns elapsed time into updates with a `kinetra::RunClock` at the UPS rate times the slow-motion speed of its `kinetra::TimeControl` (`Application::time()`, which the time keys in debug mode, the RUNNING and SINGLE TICK rows and the settings panel's pause share), at most `tick_limit` per frame, and hands the frame to `Application::run_frame(FrameInput)`: the commands, the viewport, the ticks it runs, Ghost and INVULNERABLE, all a frame's world work depends on (`last_frame()` returns it). The killcam re-runs frames through the same call. The frame's commands are read every frame and applied on each update it runs, so at 1/4 the player moves at 1/4 and a slowed run reaches exactly the states of a run at full speed. One update is one run of `GameTick` ([tick.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/frame/tick.h)), a `kinetra::Pipeline` whose type list is the order: `MovePlayer`, `StreamWindow`, `ConstrainPlayer`, `ShootBolt`, `Every<3, Decide>`, `PassEnemies`, `MoveEnemies`, `MoveCrates`, `MoveBolts`, `MoveArrows`, `ClampPlayer`. Movement runs every update and decisions every third, on one thread, so a run depends only on its seed and commands. Drawing blends the positions before and after the last update (`PresentedPositions`), except after a respawn, and starts from the current positions after a pause or a change of UPS ([drawing between ticks](Shared-architecture#drawing-between-ticks)).

### Residency and population

`Grid::terrain_cell` carves each 32-cell district by a depth-first search over an 8×8 lattice of jittered nodes, braided with extra links and rooms; its edge ports come from a generator seeded by the edge alone, so both neighbors agree. Every draw is raw `std::mt19937` bits, so a seed carves the same terrain with every standard library, and absolute coordinates keep terrain the same across revisits.

The 155×155-cell window shifts by whole 16-cell steps when the player leaves its cells 48 to 106 on an axis; actors, camera, projectiles and crates rebase together and routes are dropped. `Grid::set_cell` rewrites only the entering strips, and the planner follows every written cell. Enemies simulate inside the activity rectangle (0.9× the largest debug view) and are retired outside retention (1.25×); spawns stay outside 1.1× the largest normal view. These follow the viewport and the fixed zoom limits, never the current zoom or Ghost. Crates are dynamic bodies that actors push and projectiles hit, one per room: rooms lie 32 cells apart with the crate at cell 18 of each, placed at least six cells inside the window and kept by the room's absolute cell, so a room loaded again gets no second crate; an update resolves their contacts with the player, the near enemies, each other and the walls in six passes. There is no world save.

Spawn placement widens from 1.75× the normal view to the activity rectangle over 300 simulated seconds; pause freezes it and death resets it. Fuzzy Sugeno rules over nearby enemies only (full within 500 legacy pixels, none beyond 1,200) blend 1, 0.25 or 0 spawns per second, which the difficulty scales; there are no catch-up bursts, and at most one spawn per update.

### The minimap

Dotio's minimap (#489) is the UI kit's `kinetra::ui::minimap` (`runtime/ui/minimap.h`), which Evo's open world also uses (#631); Dotio supplies the cells, the fog and the dots ([map.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/src/presentation/map.cpp)).

```mermaid
flowchart LR
    Advance["Application::advance"] -->|"the player's normal view"| Explored["ExploredMap: a bit and a wall per cell, by district"]
    Explored -->|"runs of wall and floor"| Content["map_content: areas, dots, camera"]
    Style["map_style: placement, enemies, fog"] --> Content
    Content --> Kit["kinetra::ui::minimap"]
    Session["Session: press_map, M"] -->|"large_map"| Advance
```

*Takeaway:* the map remembers only what was seen, and draws it without asking the maze generator again; what it shows and where is one constant.

- **What counts as seen.** Every `advance()` marks the cells of the player's normal view: the window's size around the player at the outermost zoom of play, rounded out to whole cells (`Application::explored_half`), whatever the zoom or the Ghost camera. The terrain is a function of the seed and a cell's absolute position, so a seen cell never changes: the shuffle of a district happens once, when it is generated, and the same cell comes back the same.
- **How much is kept.** Every cell seen since the last death, in absolute cells, so streaming does not move them: per 32 x 32 district one bit for seen and one for the wall, 256 bytes, allocated when its first cell is seen. A death forgets them; a new world starts with a new `Application`.
- **The style.** `dotio::map_style` holds the three picks of the mockups, one line each: where the map shows (`MapPlacement`: the small map, the large one on M, or both), which enemies show (`MapEnemies`: none, those on screen, or every simulated one) and the fog (`MapFog`: dark, fading for cells out of view, or the maze's own colors). The values are the advised ones until the user picks (#489).
- **The small map** shows `corner_columns` x `corner_rows` cells (40 x 28) around the camera, top right below the toolbar, below the frame-time graph while it shows; it gives way to the inspector, which takes that corner. In a small window it takes at most 40% of the width and 35% of the height.
- **Minimize.** The - button at the right of the small map's title folds it to its title row; + or a press elsewhere on the title opens it again. The button takes its press: it never opens the large map or shoots. M still opens the large map. Folded, the title row slides against the window's side edge nearest the map's center, with MAP on that side, at the map's top, or its bottom for a map in the lower half, so the bar stays in the corner the map was in; opened again, the map is back at its own place (`MapLayout::name_right`). The state is saved ([HUD places](#hud-places)).
- **Opacity.** The % button left of - fades the map ([HUD places](#hud-places)).
- **The large map** shows every cell seen in this life and the camera's view, in 80% of the window over the darkened world. It is part of play: the world runs on while it shows (#942), and a world paused in debug mode stays paused; M or any press closes it, and no press on a map reaches the world as a shot.
- **The dots.** Enemies in the color of their [AI state](#ai-states), 2.5 panel pixels; the player last, in the player's color, 3.5. The camera's view is the kit's accent outline.

### HUD places

The small map and the bars (health, mana and bullet speed as one group) can each sit elsewhere and fade (#943). `dotio::HudPlaces` ([hud_file.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/presentation/hud_file.h)) holds, for each, a `kinetra::ui::Placement` or none for its automatic place, and an opacity from 0.3 to 1; for the map also whether it is minimized.

- **A place is an anchor and an offset** (Kinetra's `kinetra/view/ui/placement.h`): the element ties to one of nine points of the window and keeps its offset from there in panel pixels (`DebugMenu::scale()`), so it stays against the same edge in another window. `map_layout()` and `hud_layout()` take the places; each frame the element is kept inside the window below the settings toolbar (`hud_area()`, `hud_bounds()`). `HudLayout::bars_group` is the rectangle the bars' placement moves.
- **Unmoved, an element keeps today's place:** the map top right, the bars bottom left, one grip right of the margin so their grip stands beside them (`hud_grip_size()`), or between the touch sticks, centered together with their grip, which never reaches a stick. A moved element keeps its place in both input modes.
- **Grips, without an edit mode** (mockup C): a small grip beside the map and one beside the bars (Kinetra's `kinetra::ui::grip()`) move them in play ([hud_grips.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/presentation/hud_grips.h)). The session calls `press_hud()` first in its frame, before the map and the world: a press on a grip takes the pointer, so it never shoots, moves the player or opens the large map, and the drag moves the element, snapped to the window's margin and middle within 12 pixels. On the release, `kinetra::ui::placement_of()` ties it to its nearest anchor in `HudPlaces`; a click or a tap whose pointer stayed within `grip_dead_zone` (3 pixels) drops nothing, also where the snap would move the element, so it keeps the automatic place. A mouse press a grip or a button took stays the HUD's until the button goes up, and only the fingers on the HUD's controls are kept from the touch sticks. The inspector takes presses on itself first; a drag that runs over the debug menu or the inspector goes on (both report the pointer over them, not a press), and one under the settings panel lets go without a drop. While the drag runs, `shown_places()` gives render() and explain mode the dragged place. The grips hide behind the settings panel, under the large map, and the map's while the inspector shows or the map is folded.
- **Opacity** steps by a % button, 100, 70 and 40 percent and back (`next_hud_opacity()`, three `hud_opacity_step`): the map's in its title row left of -, the bars' under their grip. It fades the whole element, panel, map and text, through one `kinetra::ScopedOpacity` in `draw_map()` and `render()`; the grips and the buttons stay at full opacity, so a faded element can always be found.
- **RESET HUD**, an action row after MY DATA's in the settings panel (`dotio::settings_action_rows`), returns both to their automatic places, full opacity and the map unfolded, and saves that.
- **Kept in `dotio/hud.json`**, format `dotio.hud` version 1, while `kinetra_lab::saved_settings` holds `SavedSetting::dotio_hud`: `map` and `bars` each with `opacity` and, when moved, `anchor` and `offset`; `map` with `minimized`. The session reads it from the run's store when it starts, only when the run keeps its settings (`GuideMemory::settings`), and writes it on a grip's release that moved an element, a press of a minimize or opacity button and RESET HUD, never per frame. A file that does not decode is set aside and the automatic places are used; a newer build's file is kept untouched. Captures, the tour, the bench and the tests keep their own memory, so they show the automatic places.

### AI states

An enemy holds one of five state types, `Wander`, `Attack`, `Pursue`, `Recover` and `Kamikaze` ([state.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/ai/state.h)), in a `kinetra::StateMachine` (`EnemyStates`). A state's `execute(enemy, delta)` accelerates the enemy every update; its `decide(enemy)` runs at every decision tick and may `enter<Next>()`. What holds for one visit is a member of the state (`Pursue::cycles_used`); what it keeps between visits is its `Memory` (`Recover::Memory`).

```mermaid
stateDiagram-v2
    [*] --> Wander
    Wander --> Attack: sees the player
    Attack --> Pursue: loses sight
    Attack --> Recover: out of arrows
    Attack --> Kamikaze: fuzzy rule, one hit left
    Pursue --> Attack: sees the player
    Pursue --> Wander: pursuit cycles used up
    Recover --> Pursue: reloaded
    Recover --> Kamikaze: no shelter, one hit left
```

*Takeaway:* every path out of wander starts with sight of the player, and kamikaze is reachable only at exactly one hit left.

An attacker checks in this order each decision tick: the kamikaze rule, an empty bow, then sight. The kamikaze rule is the original game's fuzzy rule ([fuzzy.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/ai/fuzzy.h)): each input takes the class of its highest membership (triangles and trapezoids), and the enemy turns kamikaze only when all three hit:

| Input | Class the rule needs | Where it holds |
| --- | --- | --- |
| Distance, the larger axis distance to the player (`Enemy::distance`) | close | Up to about 4⅓ cells; neutral takes over toward 5, far from 10 |
| Fear | warrior | Below about 4.5; neutral from there to 7, anxious from 6.5 |
| Arrows fired since the reload (the bow counts from 1) | midway | A count of 2 to 6; 1 is full, 7 and more empty |

| State | Behavior | Leaves for |
| --- | --- | --- |
| Wander | By steering (default) or along routes to random nearby cells, as the original game did | Attack, on sight of the player |
| Attack | Keeps fear × ammunition used (plus half a cell) from the player; shoots with a predictive lead | Pursue on lost sight; Recover when out of ammunition; Kamikaze by the fuzzy rule at one hit left |
| Pursue | Follows a route to the player, through its pursuit goal while in the [pursuit group](#pursuit-search); every cooldown without sight uses a pursuit cycle, and reloads two arrows while more than six are fired | Attack on sight; Wander when the cycles are used up |
| Recover | Runs to a shelter and reloads two arrows per cooldown while unseen; searches for a shelter only when seen without a route or with the player within 2.5 cells | Pursue when reloaded, with a new fear of 2 to 6 (a fresh enemy draws 2 to 10); Kamikaze without shelter at one hit left |
| Kamikaze | Runs at the player, shoots what it has left, explodes on contact | – |

**Colors and glyphs.** In Debug Mode an enemy shows its state's color; outside it every enemy is vermilion, the attack color, but a kamikaze. The five colors are Okabe-Ito's sky blue, yellow, vermilion and bluish green and a deep violet: they stay apart for every color vision, which `palette_tests` checks (#501). Each state also draws a glyph inside the body, in the floor's black, so the state reads without its color: a wave (wander), a chevron (pursue), a cross (attack), a plus (recover) and an exclamation mark (kamikaze). The glyph follows the color: outside Debug Mode every enemy but a kamikaze shows ATTACK's cross. At Debug Mode's far zoom, where a body is under six pixels across its radius, the glyph is left out. The AI STATES layer writes the state above each enemy.

### Bodies and movement

Every entity is a circle that holds its `kinetra::Body` in legacy pixels; time counts in updates of 1/60 s ([physics_object.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/entities/physics_object.h)).

- **A push, not a force.** A state's force (`EnemyTuning`) is the speed an enemy gains per update, times the difficulty's `movement_multiplier`; friction then takes a fifth of the speed, so a constant push settles at four times its size (`settling_speed`), the enemy's top speed. The player gains 1 per update along its heading, diagonal input no faster than straight. Near a target the wanted speed shrinks with the distance, so an enemy comes to rest there instead of circling it.
- **Why the limits.** `validate` caps the multiplier and every state force so the top speed stays at most 48 legacy pixels per update, below half a cell: wall contact is resolved after the move by pushing a body out through the nearest face of the cell, so a body that moved more than half a cell into a wall would come out on its far side.
- **Separation.** After its move each enemy is pushed out of every simulated enemy its body overlaps, one at a time in pool order, each push moving it before the next test and moving the neighbor too; its displacement becomes its velocity. `Neighbors` is the broad phase: a `kinetra::SpatialGrid` with cells of an enemy's diameter, indexed once per update before the enemies move; a query widens by the farthest an indexed enemy has moved since, and the index is rebuilt once one moves more than a cell. It returns pool slots ascending, whatever the cell size or the moment of the rebuild, so the order of the pushes depends on the slots alone.
- **Projectiles sweep.** Arrows and bolts fly at constant velocity. A bolt's sweep takes each enemy's own movement in the update, including what separation did to it, and the bolt's visible radius, and only the earliest hit among walls, crates and enemies counts, so a bolt neither tunnels through a wall nor hits an enemy behind one.

### Navigation, passing and wander

All planning goes through the grid ([route.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/navigation/route.h)): its `OccupancyRaster` owns a `WeightedGrid` with one planning cell per raster cell, and `Grid::set_cell` writes both, so a route never disagrees with the walls an enemy collides with. Routes are planned for a point with eight neighbors and no corner cutting. Pursue plans to the player when its route is empty or the player left the route's last cell, and in the pursuit group through its goal when that cell changed; path wander to a random free cell within five cells; Recover with `plan_shelter`; Attack and steering wander never plan.

The AI starts a trip with `follow(route)` only for a route it found, so a failed plan keeps the old trip; the follower never plans by itself (`route_settings`). `PassWithin` passes a waypoint within 0.666 cells (0.1 for a shelter's last), so an enemy turns before a cell center instead of stopping on it.

**Shelter search.** `plan_shelter` runs `WeightedGrid::search` (Dijkstra) from the enemy's cell with the original game's rules: only cells on the enemy's side of the player and more than one cell from it, and the first hidden cell whose count exceeds the enemy's fear, so a more fearful enemy runs further. A search that finds nothing costs about 8 ms, so the enemy remembers its inputs (`Recover::Memory::failed_shelter`: its cell, the player's cell, fear, `Grid::revision()` and its spawn generation) and does not repeat it until one changes ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-28-dotio-shelter-search)).

**Passing.** With PASSING on (off by default), the tick's `PassEnemies` (`Simulation::pass_enemies`) hands every pool slot and the player, before the enemies move, to Kinetra's [`PassingCoordinator`](https://github.com/SMB-M87/Kinetra/wiki/Engine-navigation#predictive-passing). Route followers are free, frozen enemies standing, attackers, kamikazes and the player busy; a slot's plan is cancelled when a new lifetime starts in it (`Enemy::generation()`). While an enemy is in a plan, `Enemy::passing_target` replaces its state's movement; when the plan ends it replans to the same destination. `Simulation::passing_events()` reports what happened in the update. The setting is the system's switch: with PASSING off, `PassEnemies` only forgets the last update's events. The tuning is in [passing.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/src/ai/passing.cpp). Pursuers converging on the player find no lanes, so passing matters for recovering enemies and path wanderers. With PASSING off an update computes exactly what it did before.

**Steering wander.** In [wander.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/ai/wander.h) the heading drifts each decision tick; a forward feeler and two side feelers test the grid every update, and a blocked forward feeler turns the heading to the first free direction of a fan, to the enemy's preferred side first. No route is planned, so a wanderer leaves a dead end by turning in it.

### Pursuit search

`EnemyTuning::strength` ([#248](https://github.com/SMB-M87/Kinetra-Lab/issues/248), [pursuit_search.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/ai/pursuit_search.h)) sets how well the enemies think: 0, the default until #248's last step, is the original game's pursuit, every enemy along its own shortest route; from 1 to 4 the pursuers near the player search one game together and cut the player off. A bench variant sets it (`{"strength": 2}`), the debug menu's STRENGTH row changes it.

```mermaid
flowchart LR
    Window["The window: free cells<br/>within six of the player"] --> Group["The group: the nearest<br/>group_size pursuers"]
    Group --> Same{"Window, player's cell and<br/>members unchanged, each<br/>still on its line?"}
    Same -->|yes| Goals
    Same -->|no| Search["The search: alpha-beta,<br/>or tree search from three"]
    Search --> Goals["The goals: each member's cell<br/>three rounds down the line"]
```

*Takeaway:* each decision tick the pursuers near the player share one search, kept while nothing it saw has changed, and each follows its own goal from that search's line.

Each decision tick, before the enemies decide, `Simulation::plan_pursuits` runs the `PursuitPlanner`:

1. **The window.** The free cells within six cells of the player's cell (13 × 13), linked as `plan_route` links them, are the vertices of a `kinetra::PursuitGame` (`SearchWindow`), built once per window with every pair's distance, which each search takes with its own members' speeds (`kinetra::PursuitGame::with_rules`). A pursuer captures the player when its cell center sees the player's by the grid's own sight test, the event that ends a pursuit; each pair is tested once per window. The player's cell is the one the level's reaction time ago, from a ring of a cell per decision tick in the unbounded world.
2. **The group.** The enemies in Pursue, and in Kamikaze without sight, on a cell of the window, the nearest `group_size` by route distance in the window (`kinetra::PursuitEvaluation::distance`), ties by pool slot.
3. **The search.** `PursuitSearch`: a group smaller than the level's `monte_carlo_from` searches by minimax with alpha-beta and iterative deepening by whole rounds (`kinetra::AlphaBetaSearch`) within the level's budget of nodes; a group of three or four, from level 3, by Monte Carlo tree search (UCT, `kinetra::MonteCarloSearch`) within the same budget in iterations, each member's move a level of the tree, a new position evaluated where it stands and its value ranked between the capture and twice the root's evaluation (`NoisyPursuitGame::reward`), the most visited line its line. Never a clock, and always against a player assumed to evade as well as it can. Each piece moves at its speed in quarters of the player's (`speed_quarters`), from where their pushes settle under friction. A position that goes on is worth the members' distances to the player (`pursuit_weights`); a capture sooner is worth more. Noise, where a level has some, moves each member's first move by the sum of two uniform integers from the world's `search` stream (`NoisyPursuitGame`). A group keeps its search while the window, the player's cell it sees and its members (slots, lifetimes, speeds) are the same and each member still stands on its way along the line; otherwise it searches again. Keeping the line spares most searches, and the goals stay steadier.
4. **The goals.** Each member's `Enemy::pursuit_goal` is the center of its cell three rounds down the line of best play, or as far as a shorter line reaches. Pursue and a hidden Kamikaze plan a route to the goal that goes on to the player (`follow_target` in [state.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/src/ai/state.cpp)), so the enemy keeps its pace through the goal; a member that leaves the group keeps that route while it still ends at the player. Every other enemy pursues as at level 0. A respawn and a shift of the window clear the goals.

| Level | Group | Method | Budget per search | Noise (evaluation units) | Reaction |
| --- | --- | --- | --- | --- | --- |
| 0 | — | — | — | — | — |
| 1 | 1, the nearest alone | Alpha-beta | 200 nodes | ±2 | 0.10 s |
| 2 | 2 | Alpha-beta | 1,000 nodes | 0 | 0 |
| 3 | 3 | Tree search from three members, alpha-beta below | 2,000 nodes or iterations | 0 | 0 |
| 4 | 4 | Tree search from three members, alpha-beta below | 3,000 nodes or iterations | 0 | 0 |

At level 0 the planner does nothing and keeps no state, so a game plays bit for bit as before ([standard.recording.csv](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/experiments/standard.recording.csv)). Step 8 measured the values of the levels 1 and 2 against the design's starting values, step 9 those of 3 and 4 ([levels 3 and 4](Dotio-tests#levels-3-and-4)); their pull requests hold the figures, and step 11 tunes the weights. Every searching level must keep half of level 0's updates per second on Hard, a floor `kinetra_dotio_strength_speed` holds ([suites](Dotio-tests#suites)). The inspector's SEARCH group shows an enemy's strength, the group's slots, whether it is a member, its pursuit goal and, for a member, the search's method, depth and nodes. An experiment can play a level with other settings (`Simulation::override_strength_level`).

### Combat and difficulty

The numbers of the original game, in legacy pixels and updates ([player.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/entities/player.h), [weapon.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/entities/weapon.h)):

| What | Amount |
| --- | --- |
| The player's health | 100; regenerates 0.01 per update; an arrow takes 10, a kamikaze's contact 30 |
| The player's mana | 100; regenerates 0.1 per update; a bolt costs 10 |
| The player's bolt | At most one per 20 updates; speed 6 plus 10 × kills / 100, so 6.1 to 16 at the original 100-kill cap |
| A bolt's kill | Health +10; a recovering enemy +40 health and mana, a kamikaze +20 of both |
| An enemy caught by contact | Any but a kamikaze is caught and gone: mana +20, or +40 mana and +40 health from a recovering one |
| An enemy's bow | Ten arrows a reload, reloaded two at a time; one shot or reload step per cooldown of 1 s times the fire interval multiplier, counted down at the decision ticks |

The [presets](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/difficulty.h) vary hits to kill, spawn admission, rate, spacing and load, enemy speed, shot interval, arrow speed, predictive lead and pursuit cycles; player abilities, the maze and spawn exclusion are shared. A world starts from a copy of its preset, which the debug menu changes while it runs.

LEGENDARY (#941) continues HARD's steps from EASY to HARD: 24 enemies at once (8, 12, 18), spawn rate 2.5 and crowd load 0.4, spacing 250, movement 1.2, fire interval 0.65, arrows at 17, pursuit search over 22 cycles and 4 hits to kill; prediction stays at HARD's full lead of 1. On the bench (12 seeds of 300 s, Release) the scripted walker dies 0, 16, 32.7 and 54.5 times per 10 minutes on EASY to LEGENDARY, and the mixed player 2, 18.2, 35.8 and 55.3: each step about as large as HARD's over MEDIUM. [standard.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/experiments/standard.json) records LEGENDARY's games too.

### The round's end

At health zero an arrow (`Simulation::update_arrows`) or a kamikaze's bump (`Enemy::player_bumped_into_enemy`) calls `Simulation::end_round(cause, from)`. It records the round in a `RoundEnd` ([round.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/round.h)): its `RoundNumbers` (difficulty, simulated seconds survived, the enemies its bolts killed without the 100-kill cap of `Player::kills`, the speed of the fastest bolt in legacy pixels per update), the cause, the unit direction from the player toward the hit (against the arrow's velocity, or toward the kamikaze), the health of the last 5 simulated seconds at 10 samples a second ending at 0, and whether INVULNERABLE was on or the balance left its preset in any tick; `RoundEnd::counts()` is neither. `Simulation::last_round()` keeps it.

What follows is the world's `AfterDeath`:

- **`restart`**, the default: `reset()` at once, at the point of the tick where the player died, as before the round's end existed. The bench, Evo's teacher, the captures and the tour play their rounds this way, and the fingerprints hold bit for bit.
- **`wait`**: the round stays over (`round_over()` returns the `RoundEnd`) until `continue_round()`, which calls `reset()`. Meanwhile the world runs on and the player is inert, the dying ticks: it does not move, shoot, regenerate, take damage or bump, its bolts in flight earn nothing, and `survival_seconds()` stands. Dotio's interactive session (`dotio::create_session`: the program, the launcher and the web build) sets it for [the end screen](#the-end-screen); the launcher's previews and the capture tool's stages set `restart` back, because nobody plays them.

`reset_count()` counts the rounds that ended and were followed by a new one, in either mode.

### The end screen

In the session ([session.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/src/presentation/session.cpp), [end_screen.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/presentation/end_screen.h)) a death in `wait` goes through three phases, then the next round:

```mermaid
flowchart LR
    D["death:<br/>round_over() set"] --> S["slow-down, 1.0 s:<br/>run_factor (1 - t)²"]
    S --> F["freeze, 0.3 s:<br/>run_factor 0"]
    F --> E["end screen:<br/>fades in, 0.5 s lock"]
    E -->|"Space, Enter,<br/>click or tap"| C["start_run(seed):<br/>a fresh world"]
```

*Takeaway:* the world plays on through the dying ticks while it slows down, so the hit lands on screen before the card covers it.

- **The slow-down.** Kinetra's `Slowdown` (1.0 s, then a 0.3 s hold) gives `Application::run_factor` each frame, a factor on the real time the world runs for; about a third of a second of the world passes. A factor of zero runs no tick, as a pause. It scales the time, not the tick rate, because a new rate drops the fraction of a tick already accumulated (`kinetra::TickClock::rate`). In calm mode the world freezes at the death (`end_slowdown(calm)`) and the card shows without a fade: the card's fade (`end_screen_state()`, 0.25 s) is read through the theme's motion (`EndScreenState::opacity(theme().motion)`), and the calm theme's motion makes it whole at once, so the end screen has no case of its own for calm ([#1163](https://github.com/SMB-M87/Kinetra-Lab/pull/1163)).
- **The card.** `end_screen_of()` fills Kinetra's `ui::end_screen()` from the `RoundEnd`: the cause and its side (`An arrow from the left took your last health.`), four figures (SURVIVED, KILLS, TOP BULLET SPEED in legacy pixels per update, DIFFICULTY), the health of the last 5 seconds with the [killcam](#the-killcam) beside it and, when the round does not count, why. The session adds its own reasons to `RoundEnd::counts()`: time ran slower than real time (a slower speed or a lower UPS) or was stepped one tick at a time, at any moment of the round; pausing is allowed. The card covers the whole window over the frozen maze, dimmed to about 45 %.
- **The seed (#477).** Under the health the card shows the world's seed, and once it has faded in the session draws a text field over it, holding the seed, with NEW beside it (`seed_entry_layout()`). A press on the field gives it the keys: while it has them, the game, the debug menu and the settings panel get none, Space types a space instead of playing (Enter or a click plays), and Escape ends the edit. `parse_seed_entry()` reads it: an empty field asks for a random seed; one to ten digits up to 4294967295 are that seed; anything else is refused, and the line under the field says `Not a seed: a whole number from 0 to 4294967295.` until the next edit, while nothing starts. NEW starts a random seed at once, after the same lock.
- **The continue.** After a 0.5 s lock, a fresh press of Space or Enter, or a click or tap anywhere, calls `start_run()` with the field's seed; a key or button held since before the death does not count. `start_run()` calls `Application::restart()`: a fresh world for the seed with the balance the session started with, as a new session on that seed would have, at the same address (`reset_count()` starts over at zero). So the field left as it is plays the same maze again from its start, and the same play gives the same round; debug tuning of the balance is dropped. The first run takes the launcher's seed (`--seed`, random otherwise). SETTINGS (Ctrl) opens the settings panel only before the card shows, where it holds the slow-down; under the card it opens nothing (*The way out* below). The continue resumes a paused run and drops a queued single step, so the new round starts at full speed and counts. While the card shows it is the only widget that takes a press: the minimap and the time keys wait.
- **The way out (#1056).** While the card shows, the settings panel and the debug menu get nothing but the pointer's place: Ctrl and the SETTINGS button, drawn dimmed under the backdrop, open nothing (a press on that button does not play again either), so no row of the panel (DIFFICULTY, EXIT) leaves the run behind the card. The card offers the ways on itself: PLAY AGAIN, NEW, and LAUNCHER left of PLAY AGAIN in the action's row (`launcher_layout()`), with WATCH and REPLAYS beside it ([the replay](#the-replay); where, in *Every button on a phone* below), which, as Escape does when the seed field is not being edited, makes `request()` ask for the launcher's front page; both only after the lock. After PLAY AGAIN the panel is there again.
- **Every button on a phone ([#1176](https://github.com/SMB-M87/Kinetra-Lab/pull/1176)).** `fit_end_screen()` fits the card to the window every frame, before it is laid out (one call in `end_screen_frame`), so a turned phone gets its new layout at once, on the desktop and the web alike. The card counts as narrow (`EndScreen::narrow_width`) by its width in theme units, `end_narrow_width` (480) times the frame's scale, not in pixels, so a phone's small scale does not stack the figures and push the killcam off the card. REPLAYS, WATCH (after a run with a replay), LAUNCHER and PLAY AGAIN stand as one row centred on the card, in that order ([#1190](https://github.com/SMB-M87/Kinetra-Lab/pull/1190)): `fit_end_screen()` sets Kinetra's `EndScreen::row` with the side buttons' widths, and `launcher_layout()` and `replay_buttons_layout()` read their rectangles from `EndScreenLayout::row` ([end screen](https://github.com/SMB-M87/Kinetra/wiki/Engine-ui#end-screen)), so touch, desktop and web draw and hit-test the same rectangles. Each button keeps PLAY AGAIN's height and its whole label; only the padding beside the label shrinks, from two theme paddings per side down to half of one, until the row fits within the card's inner edge (7.1 px per side at 360 by 640; a desktop window keeps two). Only when even that does not fit, which phone scaling never reaches but a forced large scale does, the buttons go into a row the card reserves above PLAY AGAIN: a blank `EndNotes` section (`button_row_section()` finds it), placed at the lowest place among the bottom notes where it gets a button's height, else above them all. Kinetra drops every section after the first that does not fit; with one row nothing is reserved, so the not-counted reason and the save note show again on a phone.
- **The record on the card.** When the card is built, once per round, `DotioSession::keep_record()` offers the round to the record book, saves the book when the round became its difficulty's record, and passes the record as it was to `end_screen_of()` (`RecordShown`). The card then compares each figure but the difficulty with that record (`39 s short of 4:21`, `ties 4:21` at the same whole second, `+11 s`, `record 61`) and shows NEW RECORD beside the title for a new record. A save that fails (no room, a newer build's book) adds the note `The new record could not be saved.`; the round still ends.
- **What counts** (`dotio::counts()`): from the round's start to its death, INVULNERABLE was never on, the balance stayed its difficulty's preset (the logic's `RoundEnd::counts()`), and time ran at full speed, without a single step (the session's `RoundTime`); pausing is allowed. A round that does not count leaves the book as it is, and the card says why.
- **Whose book.** The session reads the book from the run's store when it starts. A capture's or the tour's memory, which reads no saved settings, gets a store in memory of its own, so its rounds never touch a person's record.
- **One place.** `DotioSession::start_run()` ends a round on screen and `keep_record()` is the one place a round's end reaches the record. `Session::end_screen()` returns the card while it shows and `Session::seed()` the seed of the world that runs, for tests and tools.

### The killcam

[killcam.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/killcam.h), [killcam.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/src/killcam.cpp) (#477, [#1116](https://github.com/SMB-M87/Kinetra-Lab/pull/1116)). At a death the end card plays the run's own last five seconds again in a panel beside the health line of the same seconds, with a playhead on that line, so the player sees what hit them. It is a re-run, not a recording of pictures: `dotio::Killcam`, headless logic, restores an in-memory [snapshot](Shared-diagnostics#snapshots) and runs the frames' own inputs again, and Dotio's ordinary world drawing draws the restored `Application`.

```mermaid
flowchart LR
    F["each frame:<br/>before_frame, run_frame, after_frame"] --> R["ring: a snapshot every 60 ticks,<br/>the FrameInput of each frame"]
    R -->|"death"| P["start(): restore, re-run to the death,<br/>compare fingerprints"]
    P -->|"equal"| L["loop on the card:<br/>real time, 0.6 s hold at the death"]
    P -->|"not equal"| N["the card as before,<br/>no killcam"]
```

*Takeaway:* the killcam shows only what the fingerprint proves is the run's own; anything else shows no killcam, never a wrong one.

- **What it keeps.** The session calls `before_frame()` and `after_frame()` around each frame while the round is not over. Every 60 ticks (one second) it stores a snapshot; it keeps the newest one at least 5 s before now and those after it, at most seven, and the `FrameInput` of each frame since the oldest. Paused frames, which run no tick, fold into one entry, so a long pause adds nothing. A new round (`reset_count()` changes) clears it. In Release a snapshot is about 600 KB of text and 1.8 ms to store: about 4 MB, and one such frame a second.
- **The proof.** `start()` at the death picks the newest snapshot at most 5 s before it, restores it, runs the kept frames to the death once, and requires the death's tick and `Application::fingerprint()` of the live run; then `ready()` is true. About 25 ms in Release, at the start of the slow-down. A death within the first 5 s shows the whole run, labelled KILLCAM, THE WHOLE RUN.
- **What breaks it.** A change to the world between two frames, or inside `Application::advance` but outside `run_frame`: a debug teleport or Ghost pan, a balance change from the settings, a test's direct `end_round()`. The proof then fails and the card shows no killcam, as before #1116. New world work belongs in `run_frame`, or the killcam is refused after it.
- **The loop.** `advance(elapsed)` plays the re-run's ticks at real time, holds 0.6 s on the death and starts again from the window's first tick; it waits while the settings panel is open. `progress()` moves the playhead (`killcam_marker()`).
- **On the card** (`end_screen.cpp`). `show_killcam()` gives the health section Kinetra's `EndView` (16:9, beside the plot; above it on a narrow card, narrow by its width in theme units) and a `marker` ([end screen](https://github.com/SMB-M87/Kinetra/wiki/Engine-ui#end-screen)). The session draws the restored world into `killcam_view()` with `Runtime::draw_into` under `ScopedOpacity(end_state_.opacity())`, so it fades in with the card ([#1124](https://github.com/SMB-M87/Kinetra-Lab/pull/1124)), without the HUD, at a zoom that shows 60 % of the game's width, with a KILLCAM chip in the danger color and a progress bar along the bottom. Nothing is saved, so it needs no storage.

### The replay

[replay.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/replay.h), [replay.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/src/replay.cpp) (#477, [#1126](https://github.com/SMB-M87/Kinetra-Lab/pull/1126)). A run that counts for the record is kept as a replay: its seed and the input that changed, which the replay studio plays again by running the game again, tick by tick, and checks against the record each second. It lives in its own headless library, `kinetra_dotio_replay`, which links the logic and `Kinetra::Control` for Kinetra's [run record and `RunReplayer`](https://github.com/SMB-M87/Kinetra/wiki/Engine-control#run-records-and-replay) ([Kinetra#589](https://github.com/SMB-M87/Kinetra/pull/589)); the logic itself still links only `Kinetra::Simulation`.

```mermaid
flowchart LR
    L["live run:<br/>before_frame, run_frame, after_frame"] --> R["ReplayRecorder:<br/>input that changed,<br/>a checkpoint a second"]
    R -->|"death"| K["keep_replay:<br/>dotio/replays/, best pinned"]
    K --> O["open_replay:<br/>kind, version, refusals"]
    D["a dropped or opened file"] --> O
    O --> P["ReplayPlayer:<br/>RunReplayer, snapshots,<br/>speed, seek, step"]
    P --> S["ReplayStudio:<br/>its own camera, LAYERS, bar"]
```

*Takeaway:* a replay is a run record of the game's own input, played through the same `run_frame` as the live run, so a build that plays it otherwise stops at the second it went wrong, never shows a wrong run.

- **What a replay is.** Kinetra's run record, sparse (`checks sparse`, a checkpoint every `replay_checkpoint_ticks`, one second), kind `dotio-replay`, version `dotio::replay_version` (1). Its commands are Dotio's own (`kinetra::ControlCommand`, `replay_commands()`): `steps`, `view`, `go`, `shoot` and `cease`, each written only when it changes. Numbers are a float's bits in 8 hex digits, exact and short. The aim is written only on a frame that fired a bolt (`Simulation::bolts_shot()`), since only `Player::shoot` reads it: a run takes 10 to 11 KB a minute at 60 frames a second, 22 KB at 144. A frame of no tick is written only when the next frame's view differs, because a view change at 0 steps loads and unloads enemies. When the run ends, config lines `kills`, `kill-ticks`, `hit-ticks` and `date` are added, so the list and the bar read them without playing it. A replay of another kind (such as the agent channel's `dotio` record), another version or a damaged file is refused by `open_replay()` with its reason (`Made by Dotio replay version 7; this Dotio plays version 1.`, `Not a Dotio replay: ...`).
- **Which runs keep one.** `ReplayRecorder` records every run up to 20 minutes (`replay_longest_ticks`). The debug menu on at any frame, GHOST or INVULNERABLE drops it (`No replay: the debug menu was on.`), since the debug menu's teleport and tuning act outside `run_frame`; a run that does not count for the record keeps none; `restart` starts a new one.
- **Where they are kept** ([replay_file.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/presentation/replay_file.h)). `dotio/replays/<time stamp>-<seed>.txt` through `write_within(budgets::dotio_replays)` ([large entries](Shared-saved-data#large-entries)): the newest ten, the oldest trimmed first, in 2 MB on the web. A new record also writes `best-<difficulty>.txt`, pinned, and the list shows that run once, first, as BEST. A replay that does not fit stays in memory until the next run, WATCH and DOWNLOAD still work, and the studio and the list say `Not kept: it does not fit with the other replays; DOWNLOAD keeps it.`
- **The studio** ([replay_studio.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/presentation/replay_studio.h)). WATCH on the end screen plays the run just ended, while the live run stays at its death; REPLAYS opens the list of kept replays, with PLAY, DOWNLOAD and, on the web, OPEN A FILE; Escape goes back to the end screen with the camera as it was. The studio's row: BACK, PLAY or PAUSE (Space), a frame back and forth (the arrows), the speed (0.25 to 8 times), FOLLOW or FREE (F: WASD pans and the wheel zooms around the replayed player, apart from the run's input), LAYERS (the debug layers on the replayed `Application`, display only) and DOWNLOAD. The bar shows the whole run with kills above and hits below; a click or drag on it seeks, and a divergence is a tall mark where the replay stopped.
- **Stepping and seeking.** `ReplayPlayer` runs Kinetra's `RunReplayer` a frame at a time and takes a snapshot every 15 seconds of play with its `ReplayPosition`; a step or seek back restores the snapshot before and runs forward, at most 900 frames per drawn frame (`replay_frames_per_advance`).
- **Download and upload.** On the web DOWNLOAD is the browser's download (`kinetra_lab::PageFiles`, which the launcher hands the session in `GuideMemory::files`), and OPEN A FILE its picker. On the desktop DOWNLOAD writes to `kinetra_lab::downloads_folder()` (`USERPROFILE\Downloads`; on Linux `XDG_DOWNLOAD_DIR` from the environment or the desktop's `user-dirs.dirs`, else `~/Downloads`, [a file of the desktop](Shared-saved-data#moving-it)) through `save_download()`, never over a file of the same name (`-2`, `-3`), and the studio names the path; a file dropped on the window (Kinetra's `Input::dropped`) while the end screen, the list or the studio shows opens it, read with `read_text_file()` up to 8 MB. A good file is kept under the time it was opened; a refused one is not kept and the list says why. During a live run a drop is ignored, since opening it would end the run.

### The agent channel

[control.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/control.h) ([#1196](https://github.com/SMB-M87/Kinetra-Lab/pull/1196), step L1 of [#1189](https://github.com/SMB-M87/Kinetra-Lab/issues/1189)). Over `--control-port`, or in the process through `ControlledRun::target()`, an agent steers the player, sees the game and reads the round's end, besides the time and debug rows every lab offers ([agent channel](Shared-diagnostics#agent-channel)). Steering fills the same `Commands` the keys and sticks fill, so a steered run is played by the same `run_frame` and recorded like any other.

```text
view 1280 720        # fix the viewport first: enemies stream by its size
go 0.6 -0.8          # walk; held until changed
shoot 3.5 2          # aim at a world point and fire; held until cease
step 30
observe              # the player, enemies, arrows and the round, as JSON
outcome              # open, or how the first life ended
```

| Command | Takes | Does |
| --- | --- | --- |
| `go X Y` | Two decimals, each in [-1, 1] | The move stick's direction, held until the next `go`. Outside the stick's range is refused, since the player maps the square stick onto a disc |
| `shoot X Y` | A world point, in the frame `observe` answers in | Aims there and fires, held until `cease`. The aim stays absolute: across a recenter of the world it still points at the same place |
| `cease` | Nothing | Stops firing and clears the aim |
| `view W H` | Two decimals, 0 to 65536 | The headless viewport. The default stays 0 by 0, so the committed records replay unchanged |
| `observe` | Nothing; a query, never recorded | `player` (`x`, `y`, `vx`, `vy`, `radius`, `health`, `max_health`, and `bolt_speed`, the speed of a bolt it fires, in world units like the velocities, from `Player::shot_speed()`, the one place `shoot` reads it too), `enemies` (each active one with its `id` as `inspect` takes it, its body, `state` label and `frozen`), `arrows` (bodies), `walls` (up to 8 points where a feeler from the player meets a wall within 8 world units: east first, then every 45° counterclockwise, built from `Grid::is_intersecting_any_cell`; [#1218](https://github.com/SMB-M87/Kinetra-Lab/pull/1218)) and `round` (`seconds`, `kills`, `over`) |
| `outcome` | Nothing; Kinetra's built-in | Open while no round has ended, with the round's `numbers` so far (`seconds`, `kills`, and `counts` from `Simulation::round_counts()`, so a capped clean run counts); after the first death `reason` `arrow` or `kamikaze`, and `numbers` `seconds`, `kills` and `counts` (1 when the round [counts](#the-end-screen)) |

- **Numbers** are decimals in the C form (`0.6`, `-0.8`), finite only; a malformed line (out of range, `nan`, `inf`, hex, a comma, a word too many or too few) answers `ok:false` and changes nothing held. The run record keeps the line as sent, so a replay parses the same float; the [replay](#the-replay)'s own file keeps its hex words.
- **One frame for everything.** Positions are absolute world units (`to_world(position + world_offset())`), and `radius` too (`world_length()`), the frame `shoot` aims in, so they do not jump when the world recenters and an agent aims at what it sees. Every active enemy is listed: choosing the near ones is the agent's work, which keeps mathematics out of the channel.
- **An episode is one life.** `ControlledRun` restarts after a death by default (`AfterDeath::restart`), so `round_over()` is gone a frame later; the outcome reads `Simulation::last_round()` and is latched after the frame the first life ends in, and `round.over` follows that latch, so a later death never overwrites it.
- **Fix the view in an evaluation.** Enemies are brought in and dropped by the viewport's size, so a run at 0 by 0 meets other enemies than one at 1280 by 720: set `view` first and keep it in the record.

### The agent player

[agent.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/agent.h) ([#1209](https://github.com/SMB-M87/Kinetra-Lab/pull/1209), step L2 of [#1189](https://github.com/SMB-M87/Kinetra-Lab/issues/1189)). An agent plays Dotio in the process: Kinetra's episode runner (`Kinetra::Control`'s episodes, [SMB-M87/Kinetra#633](https://github.com/SMB-M87/Kinetra/pull/633)) runs one `ControlledRun` per seed, and a policy sends it the same lines a socket client sends over the [agent channel](#the-agent-channel). An episode is one life, capped at 20 minutes.

```sh
kinetra_dotio_agent --out out          # rules, legendary, seeds 1001-1032, cap 1200 s, the committed weights
kinetra_dotio_agent --policy flee --difficulty easy --seeds 1-16 --cap-seconds 300 --jobs 4
```

| Policy | Plays |
| --- | --- |
| `idle` | Sends nothing: the floor to beat |
| `flee` | Walks away from the enemies it sees |
| `rules` | Arrows that close in push the player out of their line, enemies push by distance and a KAMIKAZE more, every enemy within `crowd_reach` adds a flee direction, a wall within `wall_reach` pushes by `wall_push` over its distance, and `momentum` keeps the last stick; it shoots where the enemy it reaches soonest (`kinetra::intercept_time` at `bolt_speed`) will be, scaled by `aim_lead`. Its 16 named weights (`RuleWeights`) come from `--weights FILE`, or else from the committed `labs/dotio/agent/weights-<difficulty>.json` (`committed_rule_weights`) |

- **A turn.** Every `--decision-ticks` (default 6) the runner steps the run; the policy reads `observe` and sends only what changed since its last turn (`go`, `shoot`, `cease`), which keeps the record small. A policy never sends `step` or `run-to`.
- **The view is in the record.** Each policy's first line is `view 1280 720`, so the episode's record carries it and `kinetra_dotio --replay` plays it; the record's `config` also names `view`, `policy` and `difficulty`.
- **Output.** A JSON line per seed (`seed`, `seconds`, `kills`, `reason`, `counts`, `capped`, `ticks`, the fingerprint as 16 hex digits) and a summary through `kinetra::describe()` and `kinetra::quantile()` (median, 10th percentile, best and worst seed). With `--out DIR` it writes `<policy>-<difficulty>-episodes.jsonl`, `-summary.json`, each episode's run record under `records/`, and the best and the worst seed's watchable replay, `<policy>-<difficulty>-best-<seed>.txt` and `-worst-<seed>.txt`, which Dotio's [replay](#the-replay) window opens.
- **The watchable replay.** An episode runs with `AfterDeath::restart`, the `ControlledRun` default, while the game and the replay window wait at death; so the episode's record is played again with `AfterDeath::wait` under `ReplayRecorder`. It must arrive, may differ only in the fingerprint of the record's last frame after a death, and must end with the episode's outcome; else `watchable_replay` throws with the seed and the reason, and the executable writes neither replay and exits 2.
- **Refusals.** A cap under one tick or over 1200 s (the longest run a replay holds), `--weights` with another policy than `rules`, and an unknown or missing weight name exit 2 with the reason.

### Training the agent

[training.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/src/agent/training.cpp), [dotio-agent.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/dotio-agent.yml) ([#1218](https://github.com/SMB-M87/Kinetra-Lab/pull/1218), step L3 of [#1189](https://github.com/SMB-M87/Kinetra-Lab/issues/1189)). The rules player's weights are tuned per difficulty by Kinetra's CMA-ES (`experiment/cma_es.h`): `train_rule_weights` searches the unit cube CMA-ES keeps, a weight being `point × most` with `most` per weight in `rule_weight_fields`, so every weight stays non-negative and no mathematics is added in Lab. The objective is the mean seconds survived over training seeds 1–16, an episode capped at 300 s; the evaluation plays other seeds, 1001–1032, to 1200 s, so it measures what generalizes.

- **What training returns.** The search's final mean, when it beats the start on the training seeds; else the start. The best single candidate is only reported (`best_candidate_mean_seconds`): it overfits the training seeds (on LEGENDARY 31.0 s in training, a median of 18.1 s on the evaluation seeds, against 26.2 s and 18.3 s for the mean).
- **Where it starts.** `--start hand-set` (the default, as the committed files were trained), `committed` to continue their tuning, or a weights file.
- **Where it runs.** Not in CI, and not in a worker's container: in the *Dotio agent* workflow, dispatched by hand from `main` (Actions, *Dotio agent*, *Run workflow*). Its inputs:

| Input | Default | Means |
| --- | --- | --- |
| `difficulty` | `legendary` | One difficulty, or `all` for four parallel jobs |
| `generations` | `60` | CMA-ES generations; the committed files used 60 for LEGENDARY and HARD, 20 for MEDIUM, 5 for EASY |
| `seeds` | `1-16` | Training seeds, `A-B`; the evaluation always plays 1001–1032 |
| `cap_seconds` | `300` | Seconds a training episode runs at most |
| `start` | `hand-set` | `hand-set` or `committed` |

  A job builds the `headless` preset (Release), trains, evaluates `idle`, `flee` and the tuned `rules` on 1001–1032, writes the table to the job summary, and uploads the artifact `dotio-agent-<difficulty>`: `weights-<difficulty>.json`, `training-<difficulty>.jsonl` (a line per generation, then a summary) and `evaluation/` with each policy's episodes, summary, run records under `records/` and its best and worst watchable replays.
- **Locally**, the same training, about 4 minutes for LEGENDARY at 60 generations on 4 cores (HARD 12 at 60, MEDIUM 14 at 20, EASY 8 at 5):

```sh
cmake --preset headless
cmake --build --preset headless --target kinetra_dotio_agent_train kinetra_dotio_agent
build-headless/kinetra_dotio_agent_train --difficulty legendary --generations 60 --start hand-set --jobs 4 --out out
build-headless/kinetra_dotio_agent --weights out/weights-legendary.json --difficulty legendary --jobs 4 --out out/evaluation
```

- **Committing tuned weights.** Copy `weights-<difficulty>.json` into `labs/dotio/agent/`, then record the check table again: `kinetra_dotio_agent_check` plays the committed weights on seeds 1001–1004 of every difficulty, capped at 60 s, and compares each episode's seconds, kills, reason, ticks and fingerprint with `labs/dotio/agent/check.jsonl`, compiled in; CTest runs it on Linux and Windows, CI's web job under node. `build-dev/kinetra_dotio_agent_check --write > labs/dotio/agent/check.jsonl` writes it.

### How far the agent gets

Seconds survived on evaluation seeds 1001–1032, cap 1200 s (20 minutes), median / 10th percentile / best ([#1218](https://github.com/SMB-M87/Kinetra-Lab/pull/1218)):

| Difficulty | `idle` | `flee` | `rules`, hand-set with walls | `rules`, tuned |
| --- | --- | --- | --- | --- |
| EASY | 13.5 / 9.2 / 35.1 | 20.5 / 14.5 / 37.8 | 1200 / 1200 / 1200 (32 capped) | the same weights |
| MEDIUM | 8.6 / 7.3 / 19.8 | 14.3 / 10.7 / 27.6 | 149.0 / 54.9 / 1200 (3 capped) | **1200 / 1200 / 1200** (30 capped; worst 738.1, seed 1003) |
| HARD | 7.2 / 5.6 / 13.1 | 10.4 / 7.8 / 21.7 | 25.1 / 20.1 / 38.7 | **47.4 / 28.4 / 356.7** (seed 1008) |
| LEGENDARY | 5.6 / 4.4 / 10.1 | 8.1 / 6.5 / 14.6 | 17.0 / 12.4 / 25.2 | **18.3 / 13.2 / 26.7** |

*Takeaway:* tuning carries MEDIUM to the cap and doubles HARD's median, but LEGENDARY moves little. **The user's bar is not reached:** the bar is that the best LEGENDARY evaluation seed reaches the 20-minute cap, and it survives 26.7 s ([decisions of #1191](https://github.com/SMB-M87/Kinetra-Lab/pull/1191)). The levers not tried yet (more training seeds, a longer `observe`, a learned policy) are in [#1221](https://github.com/SMB-M87/Kinetra-Lab/issues/1221). Without walls in `observe`, L2's hand-set rules scored 14.5 / 11.0 / 25.3 on LEGENDARY.

### Watching an agent's round

An agent's round is watched in Dotio's own [replay](#the-replay) window; there is no screen of its own.

1. Download the run's artifact: the workflow run's page, *Artifacts*, `dotio-agent-<difficulty>`, or `gh run download <run id> -n dotio-agent-<difficulty>`, and unpack it.
2. Its `evaluation/` holds each policy's watchable replays, `<policy>-<difficulty>-best-<seed>.txt` and `-worst-<seed>.txt`, `dotio-replay` files; `rules-legendary-best-<seed>.txt` is the tuned player's longest round. Replays written locally with `--out` are the same files.
3. Open Dotio and end a round, so the end screen shows. On the desktop drop the file on the window (also on the REPLAYS list or in the studio); on the web, REPLAYS, OPEN A FILE picks it with the browser's file chooser. The file is kept with the other replays and plays at once, with the studio's speed, seek, step and LAYERS.

A replay of another Dotio version, or one whose run this build plays otherwise, is refused with its reason, as any [replay](#the-replay) is.

### The record

[record.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/record.h) keeps the best round per difficulty. `RecordBook::offer` takes a finished round's numbers (`RoundNumbers`: difficulty, seconds survived, kills, highest bolt speed) and makes it its difficulty's record when it counts and beats the record: a longer time survived, or the same time with more kills; an equal round keeps the old record and its date. The caller decides whether a round counts ([what counts](#the-end-screen)) and passes the day, because logic has no clock. Each difficulty has its own record, and the card compares a round only with its own difficulty's.

The record is kept in a Lab store ([storage.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/storage.h)) by [record_file.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/presentation/record_file.h), in presentation, so logic stays without JSON and files: the entry `dotio/record.json`, format `dotio.record` version 1, its `data` an object per difficulty with a record (`easy`, `medium`, `hard`, `legendary`), each with `seconds_survived`, `kills`, `highest_bolt_speed` and `date`. A file that does not decode is set aside as `dotio/record.json.unreadable` and the book starts empty; a newer build's file is kept untouched, and the book is then not saved this run.

### Saved difficulty

[settings_file.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/presentation/settings_file.h) keeps the difficulty last started, while `kinetra_lab::saved_settings` names it ([saved settings](Shared-saved-data#saved-settings)): `create_session()` at a difficulty saves it in the run's store when the run keeps its settings (`GuideMemory::settings`), and `kinetra` and `kinetra_dotio` start Dotio at it when no `--difficulty` is given. The entry is `dotio/settings.json`, format `dotio.settings` version 1, its `data` holding `difficulty` (`easy`, `medium`, `hard` or `legendary`); it is written only when the difficulty changes. A file that does not decode is set aside and the default, MEDIUM, is used; a newer build's file is kept untouched.

### Sound

The session plays Kinetra's effects (`kinetra::sounds::`) from presentation code only: after the ticks of a frame, [`SoundMoments`](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/presentation/sound.h) compares the world with the frame before and queues an effect, which render() plays ([labs](Labs#sound), [#828](https://github.com/SMB-M87/Kinetra-Lab/issues/828)). Decided by the orchestrator on 2026-12-12:

| Moment | Seen as | Effect |
| --- | --- | --- |
| The player is hit | health fell, with no reset in between | `hit()` |
| An enemy caught by contact | mana rose by more than 5 in one frame (+20, or +40 from a recovering enemy) | `pickup()` at 0.8 |
| Death | the round ended (`Simulation::round_over()`), or the world reset in `restart`; the reset of a continue is silent | `death()` |
| A hunter: an enemy turns kamikaze | more simulated enemies are kamikaze than the frame before; at most once per 2 s | `warning()` at 0.8 |
| A click the interface takes | the guide, the settings toolbar or panel, the debug menu; with UI sounds on (`SoundSettings::ui`, on by default, [#946](https://github.com/SMB-M87/Kinetra-Lab/issues/946)) | `ui::click()` |

A bolt's kill plays nothing: with the fire button held it would drown the rest. A full mana bar hides a catch.

### Seeds

`Simulation::initialize` seeds one stream per purpose from the world's seed and a tag (population, wander, behavior, placement, and the pursuit search's noise), drawn as raw generator bits through Kinetra's [random.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/simulation/random.h). Separate streams keep one feature from shifting another's sequence.

## Invariants and contracts

- **Its look is its theme.** Dotio's look (`dotio::theme()` in [theme.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/presentation/theme.h)) is Calm with a rose accent and the 5×7 pixel font for all its text, the HUD's bars, labels and statistics included; `hud_text_width()` measures that font where no `Runtime` is at hand, so `hud_layout()` and the drawing agree. It is handed over as in every lab ([its look is its theme](Labs#its-look-is-its-theme)).
- **One seed, one run.** The same seed, difficulty and commands give the same game; the golden fingerprint pins it, also across Linux and Windows, by the Lab's [determinism rules](Labs#determinism). Separation pushes out of overlapping enemies in pool order (`Simulation::neighbors()`), never by address.
- **The grid owns the walls.** Raster and planner change only together (`Grid::set_cell`, `fill`, `generate`); collision, sight, sweeps and routes read the same cells.
- **Stable addresses.** The world lives behind a `unique_ptr` and is not copyable; pool slots never move, so enemies and the neighbor index keep raw pointers. The index is rebuilt every update.
- **Held bodies.** Every entity holds its `kinetra::Body`, which Kinetra's integration, contacts and wall collision change in place; nothing copies state into a body and back.
- **Trips.** An enemy follows a trip exactly while its route has a waypoint left. Only the AI and passing start trips; the follower never plans or arrives by itself.
- **Units.** Logic positions are legacy pixels of the resident window, plus `world_offset()` for anything kept across streaming; `Commands` and the camera are in world units. A heading in radians points along (cos h, sin h) with +Y down, so a positive turn is clockwise on screen.
- **Tuning within limits.** `settings()` and `enemy_tuning()` are not checked when written; the debug rows stay inside `dotio::validate`.
- **Headless logic.** `kinetra_dotio_logic` includes no runtime header, and links no storage: the record's rule is logic, its file presentation. `kinetra_dotio_replay` links the logic and `Kinetra::Control`, never storage or the runtime: a replay's file is presentation.
- **A death ends the round once.** `end_round()` draws no random number before `reset()`, so `AfterDeath::restart` keeps every recorded run; while `round_over()` it does nothing, and nothing harms the inert player.
- **The killcam is the run's own.** `Killcam::ready()` only after its re-run reached the death's tick with the live run's fingerprint; a frame's world work goes through `Application::run_frame(FrameInput)`, the one path of play and re-run.
- **Every button stays on the card.** After `fit_end_screen()` PLAY AGAIN, LAUNCHER and, when shown, WATCH and REPLAYS lie inside the card without overlap at every window size from 360 by 640 up, upright or on its side; notes give way to buttons, never the reverse ([#1176](https://github.com/SMB-M87/Kinetra-Lab/pull/1176)). At phone scale they form one row centred on the card, the same height and top as PLAY AGAIN, each at least its label plus half a padding wide ([#1190](https://github.com/SMB-M87/Kinetra-Lab/pull/1190)).
- **The channel's steering is held input.** `ControlledRun::frame()` hands the held `Commands` to `advance`; a run that sends no `go`, `shoot`, `cease` or `view` hands the empty `Commands` and 0-by-0 view it always did and keeps its fingerprint. `observe` and `outcome` change nothing in the run.
- **The agent player is headless.** `kinetra_dotio_agent_logic` links no runtime and no storage; the executables write their files. Its cap fits a replay (`agent_cap_seconds` times the ticks a second is at most `replay_longest_ticks`, checked when it compiles), and a best or worst replay is written only when it plays the episode's own round. Training is the same on any number of threads, and the committed weights play `labs/dotio/agent/check.jsonl` on Linux, Windows and the web.
- **A replay is the run's own.** A replay plays through `Application::run_frame`, as the killcam does, and its checkpoints stop it at the first second a build plays otherwise (`ReplayPlayer::divergence()`), never showing a wrong run. A change to the logic must still play `labs/dotio/tests/data/replay-v1-seed-42.txt` without divergence; a change that plays it otherwise raises `replay_version`, so a kept replay of the old version is refused with its reason, and writes the new version's kept replay with the skipped test case `write the kept replay of this version`.
- **The record's format is a contract.** A change to the fields of `dotio.record` adds a version with its migration to `record_format()`; a saved record is never dropped silently.
- **The map only reads.** `ExploredMap` and the minimap read the world and change nothing in it, so the fingerprint and the recordings do not see them; the large map holds no time either, and the world runs on while it shows.
- **A snapshot is the whole state.** `dotio::store_snapshot()` writes Kinetra's snapshot header and `Application::store()`, because the every-third-tick decision's phase and the run clock live in the `Application`: then `Simulation::store()`, what each part changes while it runs (`store_state()` in `src/snapshot.cpp`, and the engine's mechanisms their own); `dotio::restored_snapshot()` refuses a result whose `fingerprint()` is not the header's ([snapshots](Shared-diagnostics#snapshots)). A part that gains a member that changes while running stores it, or `snapshot_tests.cpp`, which compares the whole state of the restored run with the original's as both go on, fails.

## Changing this module

- **Change how an enemy plans or follows a route.** Edit [route.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/src/navigation/route.cpp) or the helpers at the top of [state.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/src/ai/state.cpp), and keep the **Trips** invariant. Run the route cases, then the golden fingerprint and the characterization: they change, so record the new values and say why. Compare with the [standard experiment](Dotio-tests#experiments).
- **Add a random decision.** Draw from the stream of its purpose, or a new stream with its own tag, through Kinetra's random.h; never a standard distribution.
- **Change how the maze is carved.** Edit `Grid::terrain_cell` with raw generator bits only. Every draw it adds or reorders changes every seed's terrain: `a seed carves its recorded terrain` shows it first; record the new values, check that the characterization's seeds still form passing events, and refresh Dotio's captures.
- **Add an AI state.** A state type with its `traits` (label, color, force in `EnemyTuning`) in `EnemyStates`, its `execute()` and `decide()`, members for one visit and `Memory` for what outlives it; its name in the suites' helpers (`AiState`, `name()`, `enter()`, `fingerprint_code()`) and a transition test.
- **Change what the minimap shows.** The user's picks are `dotio::map_style` in [presentation.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/presentation/presentation.h), one line each; every option is drawn and tested in [map_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/tests/map_tests.cpp), so a pick changes that line alone. A new option adds its case there.
- **Change what a frame does.** World work goes in `run_frame`, which the killcam and the replay re-run; work outside it changes the run behind the replay's back, and its checkpoint stops the replay there. A new input of `FrameInput` needs its command in `replay_commands()`.
- **Change the rules player.** A weight is a member of `RuleWeights` and a line of `rule_weight_fields`, in file order, which the weights file and a tuner read by name; add it to the four `labs/dotio/agent/weights-<difficulty>.json` too, since a missing name is refused. CMake builds the committed files into `committed_rule_weights` on the next build, so the executable's default follows them. A new number the policy needs goes into `observe` first. Any change to the order or arithmetic of `observe` or the rules player moves the check table: record it again with `--write`, and retrain with `--start hand-set` when the weights must stay reproducible ([training](#training-the-agent)).
- **Tune a difficulty.** Change the preset, keep it inside `validate`, and update the tests that compare presets.
- **Pitfall:** a constructor parameter with a member's name assigns the parameter to itself (`velocity = velocity`); name parameters differently.

## Tests

All suites but the graphics one run without a window. The [test guide](Dotio-tests) lists each suite and what it guards, how to [run them](Dotio-tests#running), Dotio's metamorphic relations, and its experiments with their latest results; the dated measurements are in the [measurement history](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-dotio-measurements).

## Open points

- Path wander sways 100 legacy pixels across and 40 high whatever the heading, so a turned arena of wanderers is another game ([metamorphic relations](Dotio-tests#metamorphic-relations)); whether that rule of the original game stays, and whether long games get metamorphic relations (a turned terrain generator, slots filled in another order), is the user's decision.
- Route following passes waypoints by distance and does not skip those in sight; Kinetra's `route_target` would, as a target policy of the same follower ([#247](https://github.com/SMB-M87/Kinetra-Lab/issues/247)).
- `Tracker::add_instance` overwrites the next slot whether it is in use or not.
- No layer draws passing plans; in a column the trailing enemy drives into the first plan's lane, which ends obstructed.
- With FORCES, PATHS and AIDS on, the debug menu is 29 rows and runs past a 720-pixel window and over the HUD bars.
- AIDS has no real SENSING range: enemies sense by contact only. SEPARATION is drawn at true length, which can reach far past the ring.
- A failed shelter search still costs about 8 ms once per cell change of the cornered enemy or the player ([performance](Shared-performance#dotio)).
- The large map draws one box per run of wall or floor in a row: a very long life is thousands of boxes a frame while it shows; merging runs down the columns, as Evo's map does for its squares, would cut that.
- The killcam's costs (a snapshot 1.8 ms, the proof 25 ms) are measured in a native Release build, not on the web.
- A replay of the longest run, 20 minutes or 72,000 ticks, is not run in a test, too slow for `dev-fast`; the size case bounds the bytes a minute instead. The web build does not play the kept replay of version 1.
- The list opens only from the end screen: Dotio has no start screen, and a REPLAYS row in SETTINGS makes its panel too tall for 640 by 480. A way in before the first death belongs to the ghost of the best run ([#1120](https://github.com/SMB-M87/Kinetra-Lab/issues/1120)), which reads the pinned best replays.
- The tuned rules player is far from the user's bar on LEGENDARY: its best of 32 seeds survives 26.7 s of 1200 ([how far](#how-far-the-agent-gets)); the next levers are in [#1221](https://github.com/SMB-M87/Kinetra-Lab/issues/1221).
- That a dispatch of *Dotio agent* with start `hand-set` reproduces each committed weights file is expected but not yet shown: a `workflow_dispatch` workflow runs only from `main`.
- `GridEntry` keeps three aliases; `Enemy` keeps three independent flags (`line_of_sight`, `debug`, `frozen`), which are no lifecycle.

## Provenance

The game logic (everything outside `presentation/` and `main.cpp`) comes from the independent Dotio repository and keeps its author attribution; Lab's [MIT license](https://github.com/SMB-M87/Kinetra-Lab/blob/main/LICENSE) applies, as the upstream had none. The Windows window, Direct2D, platform input and update threads are not ported. In phase 6 its own A*, shelter search and path code were replaced by Kinetra's weighted grid and its randomness was seeded ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-21-dotio-restructuring)).
