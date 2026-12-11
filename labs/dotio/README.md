# Dotio

Dotio is the survival game of Kinetra-Lab: the player walks a seeded, endless maze while enemies wander, attack, pursue, recover and turn kamikaze, decided by a small state machine with fuzzy rules. It was ported from an independent game ([provenance](#provenance)) onto Kinetra's simulation and runtime. The bundled launcher starts it, and so does its own executable `kinetra_dotio`.

## Table of contents

- [Purpose and scope](#purpose-and-scope)
- [Concepts](#concepts)
- [Launch and controls](#launch-and-controls)
- [On screen](#on-screen)
- [Structure](#structure)
- [How it works](#how-it-works)
- [Invariants and contracts](#invariants-and-contracts)
- [Changing this module](#changing-this-module)
- [Tests](#tests)
- [Open points](#open-points)
- [Provenance](#provenance)

[Parent guide](../README.md) · [Project overview](../../README.md) · [Documentation index](../../docs/README.md)

## Purpose and scope

Dotio owns its game rules: the maze, the population, the AI states, combat, difficulty and its debug menu. The mechanisms come from Kinetra: route planning on a `kinetra::WeightedGrid` kept in step with a `kinetra::OccupancyRaster`, route following (`kinetra::RouteFollower`), physics, collision and sweeps, head-on passing (`kinetra::PassingCoordinator`), the event log, the tick's order (`kinetra::Pipeline`, `kinetra::Every`), the enemy's state machine (`kinetra::StateMachine`), the debug layer set, and the window, overlays and session hosting. Dotio does not use `kinetra::Navigation` or Kinetra's steering models: those work on body geometry, while Dotio's world is a raster of square cells.

The logic (`kinetra_dotio_logic`) is headless and builds without the runtime; the presentation (`kinetra_dotio_presentation`) maps input to commands and draws, and holds no game rule.

## Concepts

| Term | Meaning |
| --- | --- |
| Legacy pixels | Dotio's unit: 100 per grid cell, +Y down. A Kinetra world unit is 25 legacy pixels with +Y up (`to_world`, `from_world` in [application.h](include/dotio/application.h)). Both are `kinetra::Vec2`: the names, not the type, say which unit a vector holds |
| Update, decision tick | One fixed step of 1/60 s; every third update (20 Hz) enemies look, decide and plan. Speeds are legacy pixels per update |
| Grid, cell | The 155×155-cell occupancy raster of the resident window (`dotio::Grid`); `GridEntry` is one (row, column) |
| Resident window, district | The part of the endless maze loaded around the player, shifted in 16-cell steps (`Simulation::world_offset()`); a district is a 32×32-cell part generated from the seed and its absolute position |
| Route | The waypoints an enemy follows on the grid's `WeightedGrid`, held by its `kinetra::RouteFollower` (`Enemy::route`) |
| Fear | An enemy's caution, about 2 to 10: the distance it keeps when attacking and how far it runs to a shelter |
| Shelter | A cell out of the player's sight that a recovering enemy runs to (`plan_shelter`) |
| Activity, retention | The rectangles around the player inside which enemies are simulated, and outside which they are retired |
| Pool | Fixed slots for 666 enemies, 666 arrows and 20 bolts (`TrackerData`); slots are reused, never reallocated |

## Launch and controls

The bundled launcher asks for Easy, Medium or Hard ([difficulty page](../../docs/media/launcher-difficulty.png)); DIFFICULTY in the settings panel returns there. `--variant dotio --difficulty hard` skips the menu. `kinetra_dotio` accepts `--difficulty`, `--frames` and `--seed N`; both executables print the seed they play, and the same seed and input give the same game. `kinetra_dotio --seed N --ticks N --inspect SLOT-GENERATION` writes the inspector of one enemy (title ENEMY 0-1 → `--inspect 0-1`) as one JSON record per update, without a window.

| Input | Behavior |
| --- | --- |
| WASD / arrows | Move the player; in Ghost, only the camera |
| Hold left click | Aim and shoot; in Ghost, teleport the player |
| Shift+right-click | Inspect the enemy under the pointer; LOCKED keeps the camera on it (Ghost wins) |
| SETTINGS / Ctrl | Open the settings panel and pause |
| DEBUG / Shift+Ctrl | Open the debug menu, which switches Debug Mode on |
| Wheel, ZOOM row | Zoom in Debug Mode: 2.5–50 px/unit, 25–50 outside it |
| Touch: left stick | Move the player |
| Touch: FIRE stick | Aim along the stick and shoot while it points |

Dotio reads its actions through its own bindings (`dotio::bindings()`: the Lab's move, fire on the left mouse button) and Kinetra's on-screen controls (`kinetra::ui::TouchControls`, `dotio::touch_controls()`). The two sticks show from the first touch until a key or the mouse is used again; while they show, the HEALTH, MANA and BULLET SPEED bars move from the bottom left to the bottom middle, between the sticks, and the hint strip stays above the sticks. Debug Mode, the debug menu and the inspector stay mouse and keyboard.

The debug menu (`Application::debug_entries()`, tested without a window) has one section open at a time:

| Section | Rows |
| --- | --- |
| SIMULATION | RUNNING, SINGLE TICK, UPS (60 is real time), FPS, INVULNERABLE |
| LAYERS | VELOCITY, FORCES, AIDS, PATHS (each with its parts while on), COLLISION SHAPES, ACTIVE AGENTS, AI STATES, HIDING HITS; all start off |
| ENEMIES | WANDER (STEERING or PATH), MOVE SPEED, FIRE INTERVAL, ARROW SPEED, PREDICTION, PURSUIT CYCLES, HITS, each state's FORCE, STRENGTH (0 to 2, the [pursuit search](#pursuit-search)'s level), PASSING |
| SPAWNING | ACTIVE LIMIT, SPAWN RATE, CROWD LOAD, SPACING |
| SYSTEMS | MOVE PLAYER, STREAM WINDOW, CONSTRAIN PLAYER, SHOOT BOLT, DECIDE, MOVE ENEMIES, MOVE CRATES, MOVE BOLTS, MOVE ARROWS, CLAMP PLAYER; all start on |
| Below the rule | ZOOM, GHOST CAMERA, RESET PARAMETERS |

ENEMIES and SPAWNING change the running world's copy of its [difficulty preset](#difficulty) at once (HITS only for later spawns), within the limits the world can run with (`tuning_step`). Arrows are a share of each body's top speed or steering limit and scale with the world ([debug arrows](../../docs/architecture.md#session-ownership-and-frame-flow)); FORCES splits an enemy's change of velocity into STATE, PASSING, SEPARATION and RESULT. AIDS shows what an enemy's last update recorded: its passing partner, wanted velocity, trail and the cells its separation searched ([screenshot](../../docs/media/dotio-aids.png)). Recording changes no motion. Debug Mode also colors each enemy by its AI state.

SYSTEMS switches the systems of a [tick](#a-frame-and-its-ticks) off and on again, a debug function ([switching systems off](../../docs/launcher-overlays.md#switching-systems-off)); while one is off, the session's summary and the `--inspect` trace name it (`systems off: …`), and RESET PARAMETERS switches them all on again. Each may be off because no later system needs its output unguarded: the window also streams once per frame before the ticks; a player inside a wall only makes routes to it fail; bolts sweep from where the enemies stand when they did not move (`Projectiles::record_enemies`); the HUD bars and the player's own update clamp health and mana. `PassEnemies` has no row: PASSING is its switch.

## On screen

Everything Dotio draws has an explain card: the `?` button at the right of the toolbar turns explain mode on, and resting the pointer on anything for a moment shows what it is, why it behaves so, and what to try. The cards are the blocks in this section, compiled into Dotio by Kinetra's [make_cards.py](../../external/Kinetra/tools/README.md#make_cardspy) into [cards.h](src/cards.h); CI fails when the header is stale. After an edit here, regenerate it:

```sh
python3 external/Kinetra/tools/make_cards.py --root . --out labs/dotio/src/cards.h \
    --namespace dotio --function dotio_cards labs/dotio/README.md
```

A press on `?` also starts the tour: AI STATES, PATHS, the pursuit search, FORCES with AIDS, ACTIVE AGENTS, SPAWNING, HIDING HITS and an enemy inspected, each step opening its section of the debug menu and switching its layers on. Dotio is played, so the tour never starts by itself, and the world pauses while it shows, as behind the settings panel; Skip or DONE runs it on as it was. The hint strip at the bottom left, above the bars, shows one thing to try at a time from the first start, moving and shooting first, and goes once it is done or closed; it hides while the debug menu shows, whose lowest rows it would cover; Skip in the tour ends the hints too. What the tour and the hints remember lives in the launcher's `GuideMemory` for Dotio ([shared Lab code](../README.md#shared-lab-code)), so a new difficulty keeps it. A test plays each difficulty with every layer and section on and requires that nothing on screen lacks a card (`kinetra_dotio_explain_tests`).

### The objects

The maze holds the player, the enemies, the crates and the projectiles. An enemy's card is that of its AI state.

```card id=dotio.object.player
title: Player
what: You: the violet dot that walks the maze and shoots bolts.
why: Health and mana regenerate; every kill makes your bolts faster.
try: Walk behind a wall and watch the enemies lose sight of you.
```

```card id=dotio.object.wall
title: Wall
what: A cell of the endless maze, carved from the seed and the cell's position.
why: Walls block bodies, bolts, arrows and sight; enemies plan their routes around them.
try: Switch PATHS on in LAYERS and see the routes bend around the walls.
```

```card id=dotio.object.crate
title: Crate
what: A loose body that anyone pushes and any shot hits.
why: It is simulated like the others but steers by nothing, so it moves only when hit.
try: Push a crate into a corridor and hide behind it.
```

```card id=dotio.object.bolt
title: Bolt
what: Your shot: it flies where you aim and kills the first enemy it hits.
why: Each shot costs mana; kills raise its speed up to the cap of 100 kills.
try: Watch BULLET SPEED fill as you kill.
```

```card id=dotio.object.arrow
title: Arrow
what: An enemy's shot, aimed where you will be.
why: Attackers lead their aim by your velocity (PREDICTION), so a turn dodges it.
try: Change direction when an attacker shoots.
```

### AI states

Each enemy holds one of five states. In Debug Mode it shows its state's color; outside it every enemy is vermilion, the attack color, but a kamikaze. The five colors are Okabe-Ito's sky blue, yellow, vermilion and bluish green and a deep violet: they stay apart for every color vision, which `palette_tests` checks (#501). Each state also draws a glyph inside the body, in the floor's black, so the state reads without its color: a wave (wander), a chevron (pursue), a cross (attack), a plus (recover) and an exclamation mark (kamikaze). The glyph follows the color: outside Debug Mode every enemy but a kamikaze shows ATTACK's cross. At Debug Mode's far zoom, where a body is under six pixels across its radius, the glyph is left out. The AI STATES layer writes the state above each enemy.

```card id=dotio.state.wander
title: Wandering enemy
what: An enemy that has not seen you yet: sky blue with a wave in Debug Mode.
why: It roams by steering or along short routes (WANDER) until it sees you.
try: Step into its line of sight and see it turn vermilion.
```

```card id=dotio.state.attack
title: Attacking enemy
what: An enemy that sees you and shoots: vermilion with a cross.
why: It keeps its distance by its fear and the arrows it used, and leads its aim.
try: Break its sight behind a wall: it starts to pursue.
```

```card id=dotio.state.pursue
title: Pursuing enemy
what: An enemy that lost sight of you and follows a route to you: yellow with a chevron.
why: Each cooldown without sight uses a pursuit cycle; with none left it wanders off.
try: Raise STRENGTH in ENEMIES and watch pursuers cut you off together.
```

```card id=dotio.state.recover
title: Recovering enemy
what: An enemy out of arrows that runs to a shelter to reload: bluish green with a plus.
why: A shelter is a cell you cannot see; a more fearful enemy runs further.
try: Switch HIDING HITS on and see where its cover lies.
```

```card id=dotio.state.kamikaze
title: Kamikaze enemy
what: An enemy at one hit left that charges and explodes on contact: violet with an exclamation mark.
why: A fuzzy rule turns a nearly dead enemy into a kamikaze when nothing else is left to it.
try: Wound an enemy down to one hit and keep your distance.
```

### Layers

The LAYERS section of the debug menu switches what Dotio draws over the maze, in Debug Mode only. FORCES, AIDS and PATHS show their parts only while the layer itself is on.

```card id=dotio.layer.velocity
title: Velocity
what: An arrow from each moving body: where it goes, and how fast.
why: The arrow's length is its share of the body's top speed; a full arrow is the limit.
try: Watch an attacker hold still while a pursuer's arrow stays full.
```

```card id=dotio.layer.forces
title: Forces
what: What changed each enemy's velocity in its last update, in the parts that are on.
why: The state, a planned pass and the push out of neighbors add up to the result.
try: Switch PASSING on in ENEMIES and watch the cyan part replace the pink one.
```

```card id=dotio.layer.state
title: State
what: The pink part of FORCES: the push of the enemy's AI state.
why: Each state has its own force (the FORCE rows of ENEMIES), so it shows in how hard it pushes.
try: Raise PURSUE FORCE and watch pursuers' pink arrows grow.
```

```card id=dotio.layer.passing
title: Passing
what: The cyan part of FORCES: the approach to a passing target, which replaces the state's push.
why: Two enemies that would meet head-on agree on a side and pass each other.
try: Switch PASSING on in ENEMIES and watch two wanderers meet in a corridor.
```

```card id=dotio.layer.separation
title: Separation
what: The violet part of FORCES: the push out of the neighbors the enemy touches.
why: Bodies may not overlap, so a crowd pushes itself apart.
try: Let a crowd pursue you into a corridor.
```

```card id=dotio.layer.result
title: Result
what: The white part of FORCES: the sum of the parts.
why: Only the sum moves the enemy; a part alone shows inside it with a white edge.
try: Compare the result with its parts when an enemy turns.
```

```card id=dotio.layer.aids
title: Aids
what: What the selected enemy's last update recorded, in the parts that are on.
why: The aids show what the enemy saw and wanted, not what it did.
try: Inspect an enemy with Shift+right-click, then switch AIDS on.
```

```card id=dotio.layer.encounter
title: Encounter
what: An orange line to the partner of the enemy's planned pass, and a ring on that partner.
why: A pass is planned for two movers at once, so each knows its partner.
try: Switch PASSING on and look for two enemies joined by a line.
```

```card id=dotio.layer.wanted
title: Wanted
what: A teal arrow: the velocity the enemy wants, as its share of the speed it can reach.
why: Steering pushes the velocity toward the wanted one, so the two differ while it turns.
try: Watch the wanted arrow swing before the velocity follows.
```

```card id=dotio.layer.trail
title: Trail
what: The gray line of where the enemy went.
why: A trail shows a decision over time: a turn, a stop, a detour.
try: Follow a pursuer's trail back to where it lost sight of you.
```

```card id=dotio.layer.sensing
title: Sensing
what: The cells the enemy's separation searched, and the neighbors it touched.
why: Only nearby cells are searched, so a crowd costs little.
try: Watch the cells move with an enemy as it walks.
```

```card id=dotio.layer.all_bodies
title: All bodies
what: Shows the aids of every enemy, not only the selected one.
why: Each enemy records its own aids every update, so they cost nothing to show.
try: Switch it on in a crowd and switch the parts off one by one.
```

```card id=dotio.layer.paths
title: Paths
what: The routes the enemies follow, in the color of their state.
why: Routes are planned on the maze's grid, eight neighbors and no corners cut.
try: Break sight with a pursuer and watch its yellow route reach for you.
```

```card id=dotio.layer.wander
title: Wander paths
what: The routes of wandering enemies, in sky blue.
why: With WANDER on PATH a wanderer walks to random cells nearby; on STEERING it plans none.
try: Switch WANDER to PATH in ENEMIES and watch sky blue routes appear.
```

```card id=dotio.layer.pursue
title: Pursue paths
what: The routes of pursuing enemies, in yellow.
why: A pursuer plans to you, or through its pursuit goal when STRENGTH puts it in the group.
try: Raise STRENGTH and see the routes split around you.
```

```card id=dotio.layer.kamikaze
title: Kamikaze paths
what: The routes of kamikaze enemies, in violet.
why: A kamikaze that cannot see you plans its charge like a pursuer.
try: Hide from a kamikaze and watch its route.
```

```card id=dotio.layer.recovery
title: Recovery paths
what: The routes of recovering enemies to their shelters, in bluish green.
why: A shelter is the first hidden cell far enough for the enemy's fear.
try: Walk toward a recovering enemy and watch it pick a new shelter.
```

```card id=dotio.layer.collision_shapes
title: Collision shapes
what: The outlines collisions use: walls, bodies, crates and bolts.
why: A bolt hits by its visible radius, swept along its flight.
try: Shoot past an enemy's edge and see where the shapes meet.
```

```card id=dotio.layer.active_agents
title: Active agents
what: A yellow dot on every enemy that is simulated.
why: Only enemies in the activity area around you move; far ones freeze, and past retention vanish.
try: Zoom out with the wheel and see the dots stop at a border.
```

```card id=dotio.layer.ai_states
title: AI states
what: Each enemy's state written above it, in the state's color: the legend of the colors.
why: Wander sky blue, attack vermilion, pursue yellow, recover bluish green, kamikaze violet.
try: Watch an enemy's label change as you step in and out of its sight.
```

```card id=dotio.layer.hiding_hits
title: Hiding hits
what: For a recovering enemy, a green line to you and a dot where a wall cuts it.
why: The wall the line meets is the cover the enemy reloads behind.
try: Walk around a recovering enemy's wall and watch the dot move.
```

### The debug menu

The debug menu ([Launch and controls](#launch-and-controls)) has one section open at a time; each row has its own card.

```card id=dotio.menu.panel
title: Debug menu
what: The panel of debug rows: time, layers, enemy tuning, spawning and systems.
why: Everything here changes the running world's copy of its difficulty, never the seed.
try: Open LAYERS and switch one layer on at a time.
```

```card id=dotio.menu.simulation
title: Simulation
what: The rows that run time: RUNNING, SINGLE TICK, UPS, FPS and INVULNERABLE.
why: The game steps in fixed updates, so slowing it down plays the same game.
try: Pause, then press SINGLE TICK a few times.
```

```card id=dotio.menu.running
title: Running
what: Whether the game runs; off pauses it.
why: A pause stops the updates, not the drawing: you can still zoom and inspect.
try: Pause in a fight and look at the FORCES.
```

```card id=dotio.menu.single_tick
title: Single tick
what: Runs exactly one update of the paused game.
why: Enemies decide every third update, so three steps show one decision.
try: Step until an enemy's state label changes.
```

```card id=dotio.menu.ups
title: Updates per second
what: How many updates run per second; 60 is real time.
why: An update is always 1/60 s of game time, so fewer per second is slow motion.
try: Set it low and watch a pursuit unfold.
```

```card id=dotio.menu.fps
title: Frames per second
what: The limit on drawn frames per second.
why: Drawing blends the last two updates, so motion stays smooth at any rate.
try: Lower it and see that the game itself runs on.
```

```card id=dotio.menu.invulnerable
title: Invulnerable
what: In Debug Mode, arrows and explosions no longer hurt you.
why: Watching the AI is easier when it cannot end the game.
try: Switch it on and stand among attackers.
```

```card id=dotio.menu.layers
title: Layers
what: What Dotio draws over the maze in Debug Mode.
why: Each layer shows one thing the AI reads or decides.
try: Switch AI STATES on first: it is the legend of the colors.
```

```card id=dotio.menu.enemies
title: Enemies
what: The enemies' tuning: movement, shooting, pursuit and their state forces.
why: The rows change the running world's copy of the difficulty preset at once.
try: Halve MOVE SPEED and outrun a pursuer.
```

```card id=dotio.menu.wander
title: Wander
what: How wanderers roam: by STEERING with feelers, or along PATHs to nearby cells.
why: Steering plans no route and turns at walls; path wander is the original game's.
try: Switch to PATH with PATHS on.
```

```card id=dotio.menu.move_speed
title: Move speed
what: A factor on every enemy's speed.
why: Each state's force settles at a speed under friction; this scales them all.
try: Raise it and see how soon you get caught.
```

```card id=dotio.menu.fire_interval
title: Fire interval
what: A factor on the time between an enemy's shots.
why: A longer interval gives you time to dodge between arrows.
try: Lower it and face an attacker.
```

```card id=dotio.menu.arrow_speed
title: Arrow speed
what: How fast enemy arrows fly.
why: Slower arrows give a turn more time to dodge.
try: Lower it and dodge arrows by walking.
```

```card id=dotio.menu.prediction
title: Prediction
what: How far ahead attackers aim at where you will be.
why: Leading the aim hits a player who walks straight on.
try: Set it to 0 and walk straight past an attacker.
```

```card id=dotio.menu.pursuit_cycles
title: Pursuit cycles
what: How many cooldowns a pursuer keeps looking for you without sight.
why: With every cycle used, the pursuer gives up and wanders again.
try: Set it to 1 and lose a pursuer behind a corner.
```

```card id=dotio.menu.hits
title: Hits
what: How many hits an enemy takes to die, for enemies spawned from now on.
why: An enemy at one hit left may turn kamikaze.
try: Set it to 2 and watch more kamikazes.
```

```card id=dotio.menu.wander_force
title: Wander force
what: How hard wandering pushes an enemy.
why: Each state's force sets its pace: the FORCES layer's pink part.
try: Raise it and see wanderers rush.
```

```card id=dotio.menu.attack_force
title: Attack force
what: How hard attacking pushes an enemy to keep its distance.
why: An attacker moves to hold its fear's distance from you.
try: Lower it and walk toward an attacker.
```

```card id=dotio.menu.pursue_force
title: Pursue force
what: How hard pursuing pushes an enemy along its route.
why: A faster pursuer reaches you before its cycles run out.
try: Raise it and break sight: they arrive sooner.
```

```card id=dotio.menu.recover_force
title: Recover force
what: How hard recovering pushes an enemy to its shelter.
why: A slow recoverer stays in your sight longer.
try: Lower it and chase a recovering enemy.
```

```card id=dotio.menu.kamikaze_force
title: Kamikaze force
what: How hard a kamikaze charges.
why: A faster charge leaves less time to shoot it down.
try: Raise it and face a kamikaze.
```

```card id=dotio.menu.strength
title: Strength
what: How well the enemies think, from 0 to 4: 0 is the original game's pursuit.
why: From 1 up, the pursuers near you search one game together and cut you off.
try: Set it to 2 with PATHS on and break sight with two pursuers.
```

```card id=dotio.menu.passing
title: Passing
what: Whether enemies that would meet head-on plan to pass each other.
why: Without it, two enemies in a corridor push until one gives way.
try: Switch it on with FORCES and AIDS on.
```

```card id=dotio.menu.spawning
title: Spawning
what: How new enemies come: ACTIVE LIMIT, SPAWN RATE, CROWD LOAD and SPACING.
why: Fuzzy rules over the enemies near you blend one, a quarter or no spawn per second.
try: Raise SPAWN RATE and watch the crowd grow.
```

```card id=dotio.menu.active_limit
title: Active limit
what: The most enemies that may be active at once.
why: Spawning stops at the limit, so a crowd cannot grow without end.
try: Set it low and clear the maze.
```

```card id=dotio.menu.spawn_rate
title: Spawn rate
what: A factor on how many enemies spawn per second.
why: The fuzzy rules give the base rate; this scales it.
try: Double it and count the kills.
```

```card id=dotio.menu.crowd_load
title: Crowd load
what: A factor on how much each nearby enemy weighs in the spawn rules.
why: A heavier crowd counts as more enemies, so fewer new ones come.
try: Raise it and see the spawns slow near a crowd.
```

```card id=dotio.menu.spacing
title: Spacing
what: How far apart new enemies spawn.
why: Spawns keep out of your view and away from each other.
try: Lower it and see enemies arrive in groups.
```

```card id=dotio.menu.systems
title: Systems
what: The systems of an update, in their order; each can be switched off.
why: Switching one off shows what it does by what stops.
try: Switch DECIDE off and see every enemy keep its state.
```

```card id=dotio.menu.move_player
title: Move player
what: The system that moves you by your keys.
why: Off, your keys do nothing but the game runs on.
try: Switch it off and watch the enemies come.
```

```card id=dotio.menu.stream_window
title: Stream window
what: The system that shifts the loaded maze around you.
why: The maze is endless; only a window of it around you is loaded.
try: Switch it off and walk far: the walls end.
```

```card id=dotio.menu.constrain_player
title: Constrain player
what: The system that keeps you out of the walls.
why: Off, you walk through walls; routes to you then fail.
try: Switch it off and walk into a wall.
```

```card id=dotio.menu.shoot_bolt
title: Shoot bolt
what: The system that fires your bolts.
why: Off, a click shoots nothing.
try: Switch it off and click.
```

```card id=dotio.menu.decide
title: Decide
what: The system in which enemies look, decide and plan, every third update.
why: Off, every enemy keeps its state and route.
try: Switch it off in a fight.
```

```card id=dotio.menu.move_enemies
title: Move enemies
what: The system that moves the enemies by their state's force.
why: Off, the enemies stand but still decide.
try: Switch it off and watch the state labels change on standing enemies.
```

```card id=dotio.menu.move_crates
title: Move crates
what: The system that moves the crates.
why: Off, crates stay where they are when pushed.
try: Switch it off and push a crate.
```

```card id=dotio.menu.move_bolts
title: Move bolts
what: The system that flies your bolts and finds their hits.
why: Off, bolts hang in the air.
try: Switch it off, shoot, and switch it on again.
```

```card id=dotio.menu.move_arrows
title: Move arrows
what: The system that flies the enemies' arrows.
why: Off, arrows hang where they were shot.
try: Switch it off near an attacker.
```

```card id=dotio.menu.clamp_player
title: Clamp player
what: The system that keeps your speed within its limit.
why: Off, pushes can carry you faster than you walk.
try: Switch it off in a crowd.
```

```card id=dotio.menu.zoom
title: Zoom
what: The camera's zoom; the wheel changes it in Debug Mode.
why: Outside Debug Mode the zoom stays close, as in the game.
try: Zoom far out and watch the activity border.
```

```card id=dotio.menu.ghost_camera
title: Ghost camera
what: A free camera: the keys move the view and a click teleports you.
why: The ghost moves per frame, apart from the game's updates.
try: Fly to a far fight and teleport into it.
```

```card id=dotio.menu.reset_parameters
title: Reset parameters
what: Puts every tuning row back to the difficulty's preset and every system on.
why: The rows change only the running world's copy, so the preset stays.
try: Change a few rows, then reset.
```

### The settings panel

SETTINGS (or Ctrl) opens the panel and pauses; its rows are Lab's shared ones.

```card id=dotio.settings.panel
title: Settings panel
what: The panel of view settings, help and the way out.
why: The game pauses while it is open, so nothing happens behind it.
try: Open the help rows to read the controls.
```

```card id=dotio.settings.settings_button
title: Settings
what: Opens the settings panel; Ctrl does the same.
why: The panel takes the whole screen, so the game pauses behind it.
try: Open it, turn STATISTICS on and close it again.
```

```card id=dotio.settings.debug_button
title: Debug
what: Shows or hides the debug menu; Shift+Ctrl does the same.
why: The menu belongs to Debug Mode, which also draws the layers and the state colors.
try: Open it and see the enemies take their state's color.
```

```card id=dotio.settings.statistics
title: Statistics
what: Shows or hides the rates at the bottom right.
why: The rates count what costs time, so a slow frame can be traced.
try: Turn it on in a large fight.
```

```card id=dotio.settings.debug_mode
title: Debug mode
what: Switches the debug menu, the layers and the state colors on or off.
why: Outside Debug Mode the game shows as a player sees it.
try: Turn it off, then on again: your layers are kept.
```

```card id=dotio.settings.frame_times
title: Frame times
what: Shows the graph of how long each frame took.
why: A spike is a frame that took longer, such as a search that found no shelter.
try: Turn it on and raise STRENGTH.
```

```card id=dotio.settings.calm_mode
title: Calm mode
what: Plays without flashes, screen shake or quick fades.
why: Flashes and fast motion can cause discomfort or seizures; the enemies still move as before.
try: Turn it on, then open another lab: it stays on for the run.
```

```card id=dotio.settings.sim_controls
title: Sim controls
what: The keys and clicks that move you and shoot.
why: They are the same at every difficulty.
try: Open it and try each line.
```

```card id=dotio.settings.debug_controls
title: Debug controls
what: The keys and clicks of Debug Mode: the ghost camera and inspecting an enemy.
why: Debug Mode adds tools; it changes nothing in the game itself.
try: Shift+right-click an enemy.
```

```card id=dotio.settings.difficulty
title: Difficulty
what: Back to the launcher's page of difficulties.
why: A difficulty is a preset of the enemies' tuning and spawning.
try: Pick HARD and compare the crowd.
```

```card id=dotio.settings.resume
title: Resume
what: Closes the panel and plays on.
why: The pause was only for the panel, so the game goes on where it was.
try: Close the panel with Ctrl instead.
```

```card id=dotio.settings.exit
title: Exit
what: Closes the program.
why: Nothing is saved; the same seed and input play the same game again.
try: Start again with the seed it printed.
```

### The rest of the screen

The bars, the statistics, the touch sticks, the frame-time graph, the inspector, the `?` button and the hint strip.

```card id=dotio.hud.health
title: Health
what: Your health; at zero the game starts over.
why: It regenerates over time, so a retreat behind a wall heals.
try: Hide from attackers and watch it refill.
```

```card id=dotio.hud.mana
title: Mana
what: Your mana; each bolt costs some.
why: It regenerates, so holding fire refills it.
try: Shoot until it runs out and wait.
```

```card id=dotio.hud.bullet_speed
title: Bullet speed
what: How fast your bolts fly, raised by every kill.
why: Kills raise it up to the cap of 100 kills; it resets when you die.
try: Watch it fill as you clear a crowd.
```

```card id=dotio.hud.rates
title: Rates
what: Frames, updates and enemy decisions per second.
why: Decisions run every third update, so TPS is a third of UPS at real time.
try: Lower UPS in SIMULATION and watch TPS follow.
```

```card id=dotio.hud.population
title: Population
what: The enemies loaded, and how many of them are active.
why: Enemies outside the activity area are frozen, and beyond retention they vanish.
try: Zoom out and switch ACTIVE AGENTS on.
```

```card id=dotio.hud.move_stick
title: Move stick
what: Moves the player the way you push it, faster the further you push.
why: It shows on a touch screen from your first touch, and hides when you use a key or the mouse.
try: Push it a little, then all the way, and compare the speed.
```

```card id=dotio.hud.fire_stick
title: Fire stick
what: Aims along the way you point it and fires while it points.
why: A bolt costs mana, so holding it down drains the MANA bar.
try: Walk with the left stick while you fire to the side.
```

```card id=dotio.hud.frame_times
title: Frame-time graph
what: How long each recent frame took, newest at the right.
why: A steady line is smooth motion; a spike is a frame that came late.
try: Raise STRENGTH in a crowd and look for spikes.
```

```card id=dotio.hud.help
title: Help
what: Turns explain mode on or off, and starts the tour.
why: The tour pauses the game while it shows; explain mode only reads the pointer.
try: Rest the pointer on an enemy for a moment.
```

```card id=dotio.hud.hints
title: Hints
what: One thing to try at a time; it goes once you did it.
why: A hint reads what you did, so it never repeats what you already know.
try: Do what it says and see the next one.
```

```card id=dotio.inspector.panel
title: Inspector
what: The inspected enemy's state, activity, motion, route and pursuit search.
why: What its last update read: STATE and HITS LEFT say why it acts, SEARCH if it hunts in a group.
try: Pause and step one tick while watching STATE.
```

```card id=dotio.inspector.close
title: Close inspector
what: Clears the selection and closes the inspector.
why: Only a selected enemy is inspected, so closing it ends the selection.
try: Close it and Shift+right-click another enemy.
```

```card id=dotio.inspector.lock
title: Locked
what: Keeps the camera on the inspected enemy.
why: The camera follows the drawn enemy, so it moves smoothly with it; Ghost wins.
try: Lock on a pursuer and ride along.
```

## Structure

```mermaid
flowchart LR
    Session["Session: input, commands, debug panel"] --> App["Application: fixed clock, commands, debug rows"]
    App --> Simulation["Simulation: residency, population, order of an update"]
    Simulation --> Grid["Grid: kinetra::OccupancyRaster"]
    Simulation --> Enemy["Enemy: AI state, bow and route"]
    Simulation --> Projectiles["Projectiles: arrows, bolts, hits"]
    Simulation --> Crates["Crates"]
    Simulation --> Passing["EnemyPassing: kinetra::PassingCoordinator"]
    Enemy --> Grid
    Simulation --> Physics["Kinetra physics: held bodies, contacts, sweeps"]
    Presentation["Presentation: camera, drawing"] --> App
    Presentation --> Runtime["Kinetra Runtime"]
```

*Takeaway:* only the session and presentation know the runtime and draw; the simulation, its enemies, projectiles, crates and the grid are headless, and the grid is the single owner of walls for collision, sight and planning.

`Application` owns the `Simulation` through a `unique_ptr`, so its address stays stable: enemies and their states keep pointers to it. `dotio::Session` ([session.h](include/dotio/presentation/session.h)) also returns its `Application`, so the [capture tool](../../tools/capture/README.md)'s scripted player reads the world and answers with ordinary input.

| Folder of `include/dotio/` and `src/` | Content |
| --- | --- |
| top level | `Application`, `Simulation`, difficulty presets and the zoom limits |
| `entities/` | Player, enemies, arrows, bolts, crates and their physics; `Neighbors`, the broad phase of enemy separation |
| `ai/` | The five state types and `EnemyStates`, steering wander, fuzzy rules, `EnemyPassing`, the pursuit search (`PursuitPlanner`) and the pool `Tracker` |
| `navigation/` | The grid, `plan_route`, `plan_shelter`, `PassWithin` and grid cells |
| `frame/` | `GameTick`, and the snapshots drawing blends between ticks |
| `debug/` | The layers, the menu rows and the AIDS trails |
| `presentation/` | Session and drawing, and what explain mode registers (`explain_screen`) with the guide's tour and hints; needs `Kinetra::Runtime` |
| `src/cards.h` | The explain cards, generated from [On screen](#on-screen) |

## How it works

### A frame and its ticks

`Application::advance` turns elapsed time into updates with a `kinetra::RunClock` at the UPS rate, at most `tick_limit` per frame. One update is one run of `GameTick` ([tick.h](include/dotio/frame/tick.h)), a `kinetra::Pipeline` whose type list is the order: `MovePlayer`, `StreamWindow`, `ConstrainPlayer`, `ShootBolt`, `Every<3, Decide>`, `PassEnemies`, `MoveEnemies`, `MoveCrates`, `MoveBolts`, `MoveArrows`, `ClampPlayer`. Movement runs every update and decisions every third, on one thread, so a run depends only on its seed and commands. Drawing blends the positions before and after the last update (`PresentedPositions`), except after a respawn, and starts from the current positions after a pause or a change of UPS ([drawing between ticks](../../docs/architecture.md#session-ownership-and-frame-flow)).

### Simulation and residency

`Grid::terrain_cell` carves each 32-cell district by a depth-first search over an 8×8 lattice of jittered nodes, braided with extra links and rooms; its edge ports come from a generator seeded by the edge alone, so both neighbors agree. Every draw is raw `std::mt19937` bits, so a seed carves the same terrain with every standard library, and absolute coordinates keep terrain the same across revisits.

The 155×155-cell window shifts by 16 cells when the player leaves its middle; actors, camera, projectiles and crates rebase together and routes are dropped. `Grid::set_cell` rewrites only the entering strips, and the planner follows every written cell. Enemies simulate inside the activity rectangle (0.9× the largest debug view) and are retired outside retention (1.25×); spawns stay outside 1.1× the largest normal view. These follow the viewport and the fixed zoom limits, never the current zoom or Ghost. Crates are dynamic bodies that actors push and projectiles hit; there is no world save.

### Population and progression

Spawn placement widens from 1.75× the normal view to the activity rectangle over 300 simulated seconds; pause freezes it and death resets it. Fuzzy Sugeno rules over nearby enemies only (full within 500 legacy pixels, none beyond 1,200) blend 1, 0.25 or 0 spawns per second, which the difficulty scales; there are no catch-up bursts, and at most one spawn per update.

### AI states

An enemy holds one of five state types, `Wander`, `Attack`, `Pursue`, `Recover` and `Kamikaze` ([state.h](include/dotio/ai/state.h)), in a `kinetra::StateMachine` (`EnemyStates`). A state's `execute(enemy, delta)` accelerates the enemy every update; its `decide(enemy)` runs at every decision tick and may `enter<Next>()`. What holds for one visit is a member of the state (`Pursue::cycles_used`); what it keeps between visits is its `Memory` (`Recover::Memory`).

| State | Behavior | Leaves for |
| --- | --- | --- |
| Wander | By steering (default) or along routes to random nearby cells, as the original game did | Attack, on sight of the player |
| Attack | Keeps fear × ammunition used (plus half a cell) from the player; shoots with a predictive lead | Pursue on lost sight; Recover when out of ammunition; Kamikaze by the fuzzy rule at one hit left |
| Pursue | Follows a route to the player, through its pursuit goal while in the [pursuit group](#pursuit-search); every cooldown without sight uses a pursuit cycle | Attack on sight; Wander when the cycles are used up |
| Recover | Runs to a shelter and reloads two arrows per cooldown while unseen | Pursue when reloaded; Kamikaze without shelter at one hit left |
| Kamikaze | Runs at the player, shoots what it has left, explodes on contact | – |

Every path out of wander starts with sight of the player, and kamikaze is reachable only at exactly one hit left.

### How the AI states use navigation

All planning goes through the grid ([route.h](include/dotio/navigation/route.h)): its `OccupancyRaster` owns a `WeightedGrid` with one planning cell per raster cell, and `Grid::set_cell` writes both, so a route never disagrees with the walls an enemy collides with. Routes are planned for a point with eight neighbors and no corner cutting. Pursue plans to the player when its route is empty or the player left the route's last cell, and in the pursuit group through its goal when that cell changed; path wander to a random free cell within five cells; Recover with `plan_shelter`; Attack and steering wander never plan.

The AI starts a trip with `follow(route)` only for a route it found, so a failed plan keeps the old trip; the follower never plans by itself (`route_settings`). `PassWithin` passes a waypoint within 0.666 cells (0.1 for a shelter's last), so an enemy turns before a cell center instead of stopping on it.

**Shelter search.** `plan_shelter` runs `WeightedGrid::search` (Dijkstra) from the enemy's cell with the original game's rules: only cells on the enemy's side of the player and more than one cell from it, and the first hidden cell whose count exceeds the enemy's fear, so a more fearful enemy runs further. A search that finds nothing costs about 8 ms, so the enemy remembers its inputs (`Recover::Memory::failed_shelter`: its cell, the player's cell, fear, `Grid::revision()` and its spawn generation) and does not repeat it until one changes ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-28-dotio-shelter-search)).

### Passing

With PASSING on (off by default), the tick's `PassEnemies` (`Simulation::pass_enemies`) hands every pool slot and the player, before the enemies move, to Kinetra's [`PassingCoordinator`](../../external/Kinetra/docs/engine/navigation.md#predictive-passing). Route followers are free, frozen enemies standing, attackers, kamikazes and the player busy; a slot's plan is cancelled when a new lifetime starts in it (`Enemy::generation()`). While an enemy is in a plan, `Enemy::passing_target` replaces its state's movement; when the plan ends it replans to the same destination. `Simulation::passing_events()` reports what happened in the update. The setting is the system's switch: with PASSING off, `PassEnemies` only forgets the last update's events. The tuning is in [passing.cpp](src/ai/passing.cpp). Pursuers converging on the player find no lanes, so passing matters for recovering enemies and path wanderers. With PASSING off an update computes exactly what it did before.

### Steering wander

[wander.h](include/dotio/ai/wander.h): the heading drifts each decision tick; a forward feeler and two side feelers test the grid every update, and a blocked forward feeler turns the heading to the first free direction of a fan, to the enemy's preferred side first. No route is planned, so a wanderer leaves a dead end by turning in it.

### Combat

Enemies carry ten arrows. The player's health and mana regenerate, shooting costs mana, and kills raise bolt speed up to the original 100-kill cap. Bolts sweep against each enemy's movement and their visible radius; the earliest hit among walls, crates and enemies takes the bolt.

### Pursuit search

`EnemyTuning::strength` ([#248](https://github.com/SMB-M87/Kinetra-Lab/issues/248), [pursuit_search.h](include/dotio/ai/pursuit_search.h)) sets how well the enemies think: 0, the default until #248's last step, is the original game's pursuit, every enemy along its own shortest route; from 1 to 4 the pursuers near the player search one game together and cut the player off. A bench variant sets it (`{"strength": 2}`), the debug menu's STRENGTH row changes it.

Each decision tick, before the enemies decide, `Simulation::plan_pursuits` runs the `PursuitPlanner`:

1. **The window.** The free cells within six cells of the player's cell (13 × 13), linked as `plan_route` links them, are the vertices of a `kinetra::PursuitGame` (`SearchWindow`), built once per window with every pair's distance, which each search takes with its own members' speeds (`kinetra::PursuitGame::with_rules`). A pursuer captures the player when its cell center sees the player's by the grid's own sight test, the event that ends a pursuit; each pair is tested once per window. The player's cell is the one the level's reaction time ago, from a ring of a cell per decision tick in the unbounded world.
2. **The group.** The enemies in Pursue, and in Kamikaze without sight, on a cell of the window, the nearest `group_size` by route distance in the window (`kinetra::PursuitEvaluation::distance`), ties by pool slot.
3. **The search.** `PursuitSearch`: a group smaller than the level's `monte_carlo_from` searches by minimax with alpha-beta and iterative deepening by whole rounds (`kinetra::AlphaBetaSearch`) within the level's budget of nodes; a group of three or four, from level 3, by Monte Carlo tree search (UCT, `kinetra::MonteCarloSearch`) within the same budget in iterations, each member's move a level of the tree, a new position evaluated where it stands and its value ranked between the capture and twice the root's evaluation (`NoisyPursuitGame::reward`), the most visited line its line. Never a clock, and always against a player assumed to evade as well as it can. Each piece moves at its speed in quarters of the player's (`speed_quarters`), from where their pushes settle under friction. A position that goes on is worth the members' distances to the player (`pursuit_weights`); a capture sooner is worth more. Noise, where a level has some, moves each member's first move by the sum of two uniform integers from the world's `search` stream (`NoisyPursuitGame`). A group keeps its search while the window, the player's cell it sees and its members (slots, lifetimes, speeds) are the same and each member still stands on its way along the line; otherwise it searches again. Keeping the line spares most searches, and the goals stay steadier.
4. **The goals.** Each member's `Enemy::pursuit_goal` is the center of its cell three rounds down the line of best play, or as far as a shorter line reaches. Pursue and a hidden Kamikaze plan a route to the goal that goes on to the player (`follow_target` in [state.cpp](src/ai/state.cpp)), so the enemy keeps its pace through the goal; a member that leaves the group keeps that route while it still ends at the player. Every other enemy pursues as at level 0. A respawn and a shift of the window clear the goals.

| Level | Group | Method | Budget per search | Noise (evaluation units) | Reaction |
| --- | --- | --- | --- | --- | --- |
| 0 | — | — | — | — | — |
| 1 | 1, the nearest alone | Alpha-beta | 200 nodes | ±2 | 0.10 s |
| 2 | 2 | Alpha-beta | 1,000 nodes | 0 | 0 |
| 3 | 3 | Tree search from three members, alpha-beta below | 2,000 nodes or iterations | 0 | 0 |
| 4 | 4 | Tree search from three members, alpha-beta below | 3,000 nodes or iterations | 0 | 0 |

At level 0 the planner does nothing and keeps no state, so a game plays bit for bit as before ([standard.recording.csv](experiments/standard.recording.csv)). Step 8 measured the values of the levels 1 and 2 against the design's starting values, step 9 those of 3 and 4 ([levels 3 and 4](#levels-3-and-4)); their pull requests hold the figures, and step 11 tunes the weights. `kinetra_dotio_strength_speed` ([strength_speed.cpp](tests/strength_speed.cpp), label `soak`, alone) fails when one of the levels 2 to 4 keeps less than half of level 0's updates per second on Hard; in a build with assertions it skips. The inspector's SEARCH group shows an enemy's strength, the group's slots, whether it is a member, its pursuit goal and, for a member, the search's method, depth and nodes. An experiment can play a level with other settings (`Simulation::override_strength_level`).

### Randomness and seeds

`Simulation::initialize` seeds one stream per purpose from the world's seed and a tag (population, wander, behavior, placement, and the pursuit search's noise), drawn as raw generator bits through Kinetra's [random.h](../../external/Kinetra/include/kinetra/simulation/random.h). Separate streams keep one feature from shifting another's sequence.

### Difficulty

The [presets](include/dotio/difficulty.h) vary hits to kill, spawn admission, rate, spacing and load, enemy speed, shot interval, arrow speed, predictive lead and pursuit cycles; player abilities, the maze and spawn exclusion are shared. A world starts from a copy of its preset, which the debug menu changes while it runs.

## Invariants and contracts

- **Its look is its theme.** Dotio's look (`dotio::theme()` in [theme.h](include/dotio/presentation/theme.h)) is Calm with a rose accent and the 5×7 pixel font for all its text, the HUD's bars, labels and statistics included; `hud_text_width()` measures that font where no `Runtime` is at hand, so `hud_layout()` and the drawing agree. The session hands it to the Runtime at the start of every render (`kinetra_lab::apply_accessibility()`), so Kinetra's overlays follow it wherever the lab starts, and the launcher's registration passes it for the lab's row. Chrome reads `Runtime::theme()`, never a literal color; the world's own colors stay the lab's ([#482](https://github.com/SMB-M87/Kinetra-Lab/issues/482)).
- **One seed, one run.** The same seed, difficulty and commands give the same game; the golden fingerprint pins it, also across Linux and Windows, because the logic takes `sin`, `cos`, `atan2` and `asin` from Kinetra's `math.h`. Nothing reads `std::rand`, `std::random_device`, the clock or an address: separation pushes out of overlapping enemies in pool order (`Simulation::neighbors()`).
- **The grid owns the walls.** Raster and planner change only together (`Grid::set_cell`, `fill`, `generate`); collision, sight, sweeps and routes read the same cells.
- **Stable addresses.** The world lives behind a `unique_ptr` and is not copyable; pool slots never move, so enemies and the neighbor index keep raw pointers. The index is rebuilt every update.
- **Held bodies.** Every entity holds its `kinetra::Body`, which Kinetra's integration, contacts and wall collision change in place; nothing copies state into a body and back.
- **Trips.** An enemy follows a trip exactly while its route has a waypoint left. Only the AI and passing start trips; the follower never plans or arrives by itself.
- **Units.** Logic positions are legacy pixels of the resident window, plus `world_offset()` for anything kept across streaming; `Commands` and the camera are in world units.
- **Tuning within limits.** `settings()` and `enemy_tuning()` are not checked when written; the debug rows stay inside `dotio::validate`.
- **Headless logic.** `kinetra_dotio_logic` includes no runtime header.

## Changing this module

- **Change how an enemy plans or follows a route.** Edit [route.cpp](src/navigation/route.cpp) or the helpers at the top of [state.cpp](src/ai/state.cpp), and keep the **Trips** invariant. Run the route cases, then the golden fingerprint and the characterization: they change, so record the new values and say why. Compare with the [standard experiment](#experiments).
- **Add a random decision.** Draw from the stream of its purpose, or a new stream with its own tag, through Kinetra's random.h; never a standard distribution.
- **Change how the maze is carved.** Edit `Grid::terrain_cell` with raw generator bits only. Every draw it adds or reorders changes every seed's terrain: `a seed carves its recorded terrain` shows it first; record the new values, check that the characterization's seeds still form passing events, and refresh Dotio's captures.
- **Add an AI state.** A state type with its `traits` (label, color, force in `EnemyTuning`) in `EnemyStates`, its `execute()` and `decide()`, members for one visit and `Memory` for what outlives it; its name in the suites' helpers (`AiState`, `name()`, `enter()`, `fingerprint_code()`) and a transition test.
- **Tune a difficulty.** Change the preset, keep it inside `validate`, and update the tests that compare presets.
- **Pitfall:** a constructor parameter with a member's name assigns the parameter to itself (`velocity = velocity`); name parameters differently.

## Tests

| Source | CTest suite | Coverage |
| --- | --- | --- |
| [dotio_tests.cpp](tests/dotio_tests.cpp) | `kinetra_dotio` | Routes and trips, shelters and the remembered failed search, pursuit cycles, determinism, the recorded terrain, fingerprint and a characterization of two Hard games with PASSING, separation order, streaming, combat, fuzzy AI, difficulty, steering wander, the game tick, the debug menu, layers, AIDS and LOCKED |
| [passing_tests.cpp](tests/passing_tests.cpp) | `kinetra_dotio` | PASSING at the extreme speeds and forces, a refilled slot, its events, and passing under pressure (head-on, a column, a frozen enemy on an exit, a one-cell corridor); the FORCES record |
| [pursuit_search_tests.cpp](tests/pursuit_search_tests.cpp) | `kinetra_dotio` | #248's [pursuit search](#pursuit-search): speeds in quarters, the window's cells, links and sight, a search without noise equal to plain alpha-beta and its fixed number of draws, the noise on a first move, a group of three by tree search from level 3 and smaller ones by alpha-beta, the same per search and without draws, the rewards in [0, 1] with captures below every position that goes on, level 0 doing nothing, the group by route distance and slot with its goals, three pursuers in one group at level 3 and a level that overrides it, the kept search and the reaction time, two pursuers that cut the player off around a loop where level 0 queues them, the strength's validation and the inspector's SEARCH group |
| [metamorphic_tests.cpp](tests/metamorphic_tests.cpp) | `kinetra_dotio_metamorphic` | Metamorphic relations (#243, step 11): authored arenas of pursuers turned by quarter turns about the grid's center, moved by a 16-cell window step and by 64 and 80 cells, and with the enemies in reverse pool slots give each enemy's sighting within 3 updates, the same passing plans and contacts, and the closest approach within 2 legacy pixels ([relations](#metamorphic-relations)) |
| [presentation_tests.cpp](tests/presentation_tests.cpp) | `kinetra_dotio_graphics` (label `graphics`) | Drawing between ticks, rendering, statistics, labels, Ghost, the layering and length of arrows and paths, state colors, the aids, play by touch (both sticks, the HUD between them) |
| [explain_tests.cpp](tests/explain_tests.cpp) | `kinetra_dotio_explain` | The explain cards without a window ([On screen](#on-screen)): each difficulty with every layer, section, an inspected enemy, Ghost and the settings panel shows nothing without a card; the hint strip stays clear of the bars and the statistics, and the play hint goes once the player moved and shot; a seeded run shows every AI state's card; the tour starts only from `?`, pauses the world and runs it on at DONE and Skip; every debug row has a card; the touch sticks have cards, clear the HUD and the hint strip, and still show and fire after the settings panel |
| [bench_adapter_tests.cpp](tests/bench_adapter_tests.cpp) | `kinetra_dotio_bench_adapter` | The [experiments](#experiments)' adapter: scenarios, variants and their faults, a variant's state forces taking effect, runs on Kinetra's runner equal at one and four threads and to a game played alone, the event log, the columns of `runs.csv`, the statistics and the bundled experiments; #248's baseline: the mixed player draws each strategy and plays it, the evader never shoots, `strength` 0 plays as today, the slowest decision is timed, a capture arena is a connected maze with symmetric sight and the same per seed, and a capture run never beats the exact value and is the same per seed; its step 8: the strengths 1 and 2 play other games, the same on one and four threads, and in the capture game never beat the exact value, are the same per seed, and level 2 captures sooner than level 0; its step 9: the strengths 3 and 4 too, a variant's search and budget and their faults, and three pursuers against a searching evader, the same per seed, where the tree search and alpha-beta play other games |
| [CMakeLists.txt](CMakeLists.txt) | `kinetra_dotio_arguments`, `kinetra_smoke:dotio`, `kinetra_dotio_bench_smoke`, `kinetra_dotio_bench_soak` and `kinetra_dotio_bench_standard` (label `soak`), `kinetra_dotio_cornered_smoke` | Invalid `--frames` and `--seed`; a 120-frame start and exit; the smoke and soak experiments through `kinetra_bench`, and the standard experiment against its recording; the cornered enemy |

The suites share their worlds and the only access to an enemy's AI state through [dotio/testing/worlds.h](tests/include/dotio/testing/worlds.h), so a change of Dotio's classes changes the helpers, not the cases ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-dotio-classes)).

```sh
cmake --preset headless && cmake --build --preset headless --target kinetra_dotio_tests kinetra_dotio_metamorphic_tests
ctest --preset headless -R '^kinetra_dotio(_metamorphic)?:'
cmake --preset graphics && cmake --build --preset graphics --target kinetra_dotio_presentation_tests
ctest --preset graphics -R '^kinetra_dotio_graphics:'
```

### Metamorphic relations

A metamorphic relation transforms a world and states what the run must then give ([design, D13](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#metamorphic-tests)). `metamorphic_tests.cpp` builds arenas of rooms carved into a grid of walls, with the player standing out of sight, wakes enemies in pursuit and runs them update by update: one pursuer around two corners, two in a column, and two from both ends of a corridor into a bending niche, with PASSING on and off. Each arena runs as authored and transformed, and the pursuit (until every enemy attacks) must agree; each enemy's fear goes with it, not with its slot. Every relation holds: turns and moves keep every enemy within 3 legacy pixels of its transformed path through the pursuit, and reverse slots give the authored run within 0.001 legacy pixels. A move by whole 16-cell steps is what a shift of the resident window does to every position an enemy sees, so it stands for the design's window shift.

One `finding:` case, marked `should_fail`: a path wanderer aims at a random point around its waypoint every update, 100 legacy pixels across and 40 high whatever its heading, drawn from one stream in pool order, so a turned arena of wanderers parts from the third update. It is a rule of the original game; pursuit, recovery and kamikaze are deterministic and turn with the arena.

The relations have no long runs in the harness: the experiments' world is streamed terrain generated per absolute cell, which neither turns nor moves with a transform, and a game fills its pool's slots in its own order, so neither a turned world nor permuted slots can be played without changing the game.

### Experiments

Seeded games run as experiments of the harness, [kinetra_bench](../../tools/bench/README.md), through Dotio's adapter ([bench_adapter.h](tests/include/dotio/testing/bench_adapter.h), target `kinetra_dotio_bench_adapter`). A scripted player walks to random free cells and shoots at the nearest enemy in sight; it plans its walks with Kinetra's `WeightedGrid`, so it does not depend on the enemy route planning it measures. #248 adds two more players and the capture game ([game search baseline](#game-search-baseline)). The adapter took over the statistics of the behavior benchmark, `kinetra_dotio_behavior_benchmark`: the same game per seed, with the same fingerprint, so that benchmark's tables follow from `runs.csv`. Baselines are in [Dotio restructuring](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-21-dotio-restructuring#baseline).

| In an experiment | For Dotio |
| --- | --- |
| Scenario | A difficulty, `easy`, `medium` or `hard`, played by today's walker, or with a player after a colon: `hard:mixed`, `hard:evader`, `hard:kiter`; or the capture game, `capture-1`, `capture-2` or `capture-3` ([game search baseline](#game-search-baseline), [levels 3 and 4](#levels-3-and-4)) |
| Variant | An enemy tuning: `{}`, or `{"wander": "path"}` for wandering by path instead of steering; `"strength": 0`, #248's level of how well enemies think ([pursuit search](#pursuit-search)), 0 to 4, with, on a level above 0, `"search": "alpha-beta"` or `"monte-carlo"` for every group and `"budget"`, the nodes or iterations of each search (1 to 1,000,000), for comparing a level's settings; `"paths": {...}`, #247's switches, off by default: `pathSmoothing`, a method of `kinetra::PathSmoothing` by name (`"none"`, `"shortcut"`, `"funnel"`, `"catmull_rom"`, `"funnel_catmull_rom"`, `"chaikin"`, `"fillet"`), and `pathFollowing`, `"visible"` (`PassWithin`) or `"pursuit"` ([paths](#paths)); `"forces": {...}`, the state forces of `EnemyTuning` that `kinetra_bench tune` searches ([tuning](../../tools/bench/README.md#tuning)): `wander`, `attack`, `pursue`, `recover` and `kamikaze`, each from 0 to `max_state_force`, a force left out keeping its default |
| `seconds` | Simulated time at 60 updates per second, rounded up to a whole update |
| `runs.csv` | Per run the sums the statistics form rates from: ticks, enemy-ticks in each state, spawns, kills, contacts with the player, damage, deaths, arrows, sightings, pursuits found and given up, recoveries, kamikazes, route-following ticks without a route, stuck episodes (two seconds within 25 legacy pixels outside attack), ticks more than 2 legacy pixels into a wall, the attack distance, `fingerprint`, the positions of the player and every enemy once per simulated second, and how the enemies' paths look ([paths](#paths)): `turning_per_cell`, `peak_curvature`, `path_length_ratio` over `measured_legs`, and `smoothing_fallbacks`; last a capture run's `capture_gap`, `capture_optimal` and `uncaptured`, zero in a game. `elapsed_ms` is the time of the simulation updates alone, without the scripted player; a capture run's `ticks` are its moves and its time the whole run's |
| Output | The table of statistics per variant, one column per scenario, and the fingerprints of the scenarios, which combine their seeds as the benchmark did; `statistics.csv` with `--output`, whose `slowest_decision_ms` is the slowest decision of the enemies in any run (wall time, so it is a statistic, not a compared column of `runs.csv`) |
| Event log | `events/VARIANT/SCENARIO-SEED.csv`, a line per counted event: `tick,slot,event,detail`, where `event` is `spawn`, `state` (`detail` `from>to`), `stuck`, `contact`, `killed`, `retired` or `death` (no slot); a capture run's has the header alone |

| Experiment | Runs | What for |
| --- | --- | --- |
| [standard.json](experiments/standard.json) | 12 seeds of 180 s at every difficulty | The behavior benchmark's games; [standard.recording.csv](experiments/standard.recording.csv) is the refactor's check, the same on every platform: `kinetra_dotio_bench_standard` (label `soak`) compares it in CI on Linux and on Windows with GCC and Clang |
| [wander.json](experiments/wander.json) | The same, steering and path wander | The two wander modes side by side |
| [smoke.json](experiments/smoke.json) | 2 seeds of 10 s, both wander modes and the levels 2 and 4, every difficulty, `hard:mixed`, `capture-1` and `capture-3` | `kinetra_dotio_bench_smoke`: run on two threads and on one, equal; `compare` refuses the two outputs, as Dotio has no tiers and the experiment no gates |
| [paths.json](experiments/paths.json) | 30 seeds of 180 s at every difficulty, today's routes (`grid`, the `baseline`) against `smoothed`, Dotio's choice (`fillet` with pursuit), under six `gates` | #247's acceptance for Dotio ([paths](#paths)) |
| [paths-methods.json](experiments/paths-methods.json) | The same games, today's routes against every smoothing method, each with `PassWithin` and with pure pursuit, under the same gates | Every method reported ([paths](#paths)) |
| [soak.json](experiments/soak.json) | Seed 1 for 100,020 ticks | `kinetra_dotio_bench_soak` (label `soak`): every update runs one tick |
| [game-hard.json](experiments/game-hard.json) | 30 seeds of 180 s on `hard` and `hard:mixed`, today's pursuit (`today`, `{"strength": 0}`, the `baseline`) against `level-2`, under four `gates` | #248's acceptance on Hard ([game search baseline](#game-search-baseline)) |
| [game-band.json](experiments/game-band.json) | 30 seeds of 180 s on `easy`, `medium`, `easy:mixed` and `medium:mixed`, the same variants, under four `gates` | #248's band on Easy and Medium |
| [capture.json](experiments/capture.json) | 200 seeds of `capture-1` and `capture-2`, the same variants, under two `gates` | #248's capture gap |
| [strength-hard.json](experiments/strength-hard.json) | 30 seeds of 180 s on `hard` and `hard:mixed`, `level-2` (the `baseline`) against `level-3` and `level-4`, and both by alpha-beta alone, under three of `game-hard.json`'s `gates`; pursuit duration reported | #248's step 9 in play ([levels 3 and 4](#levels-3-and-4)) |
| [strength-capture.json](experiments/strength-capture.json) | 200 seeds of `capture-1`, `capture-2` and `capture-3`, the same variants, the capture gap and uncaptured starts *not worse* | #248's step 9 in the capture game |
| [search-methods.json](experiments/search-methods.json) | 500 seeds of `capture-3` from 501, alpha-beta (the `baseline`) against tree search at level 3's budget, the capture gap *better* | D1's threshold: the tree search keeps it only if it wins |

```sh
cmake --build --preset release --target kinetra_bench
./build-release/kinetra_bench run labs/dotio/experiments/standard.json --output /tmp/dotio-refactor --events \
    --recorded labs/dotio/experiments/standard.recording.csv   # must end with "Every run equals the recording"
```

The game and the scripted player are the same on every platform: the player picks the direction of each walk with Kinetra's `unit_vector` (its `cos` and `sin`), which rounds alike on every C library, where the behavior benchmark took the C library's `sinf` and `cosf`, which differ in the last bit between glibc and Windows' C runtime ([#372](https://github.com/SMB-M87/Kinetra-Lab/issues/372)). On glibc the two give the same goal cell for every one of the player's 3,600 angles and 11 distances, so the switch left [standard.recording.csv](experiments/standard.recording.csv) bit for bit as it was recorded.

`kinetra_dotio_cornered_benchmark [--updates N]` times what the experiments do not: a cornered enemy, recovering two cells from a standing or walking player in an arena without a shelter, so that every shelter search finds nothing. CTest runs it for 600 updates as `kinetra_dotio_cornered_smoke`, which fails when the enemy leaves its recovery.

#### Paths

[#247](https://github.com/SMB-M87/Kinetra-Lab/issues/247) smooths the routes enemies follow; its [acceptance](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-paths-smoothing#acceptance) is measured by [paths.json](experiments/paths.json) with three columns per run, from `kinetra_lab::testing::PathMeasure` in Lab's shared test helpers ([path_measure.h](../shared/tests/include/kinetra_lab/testing/path_measure.h)), which observes and changes nothing:

- **`turning_per_cell`**: the absolute changes of each enemy's velocity heading, summed, over the distance it travels, in radians per grid cell, over the updates of enemies that are not frozen and followed a route after the update before, with their velocity above a tenth of their top speed before and after the update. The top speed is the speed at which the strongest state's push settles under friction. On routes alone, as Demo's (settled with the user on 2026-12-04): an attacking, steering or wandering enemy turns for reasons a route does not change.
- **`peak_curvature`**: the 95th percentile, by nearest rank, of an update's heading change over its displacement, over the same updates.
- **`path_length_ratio`**: the distance travelled in the pursuits that found the player or gave up, over the straight lines from where each began to where it ended (`measured_legs`), zero without one.
- **`smoothing_fallbacks`**: spans of a smoothed route that failed the clearance test and fell back to the route's segment (`Simulation::smoothing_fallbacks()`).

Dotio has no objective of its own ([D10](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#d10-dotios-objective) holds Easy and Medium in a band, which no rule states), so `BenchMetrics` are descriptive and only the experiment's gates decide: turning per cell [*better*](../../tools/bench/README.md#a-gate-toward-a-gain-better) beyond 5 % and peak curvature beyond 10 %, as Demo's (settled with the user on 2026-12-04); path length *not worse* within 1 %; pursuit success (the share of ended pursuits that found the player) and pursuit duration *not worse* within 5 % (settled with the user on 2026-12-05: a pursuit's outcome and time vary so much from seed to seed that 30 seeds bound them only to about ±3 %, which no 1 % margin can pass); wall overlaps *not worse* within one enemy-tick per run.

**Smoothing (step 6).** Every route an enemy follows, a pursuit, a recovery to its shelter, a kamikaze out of sight, a path wander leg and a passing plan's new route, is smoothed by `Enemy::smoothed()`: `smooth_route()` in [route.h](include/dotio/navigation/route.h) runs `kinetra::smooth_path()` with the variant's method over the grid's cells, samples half a cell apart, the clearance of the enemy's footprint (`WeightedGrid::clear` with its radius as half extents) and a fillet of the turn radius of the pursuit push at the speed it settles at. A start whose footprint is not clear keeps its route's first leg and smoothing starts where it ends, as in Demo. With `pathFollowing: "pursuit"`, `FollowRoute` steers by `kinetra::pursuit_target()` one cell ahead while more than one waypoint is left, and passes the last one by `PassWithin` as before, so a trip still ends where it did. Dotio's choice is `fillet` with pursuit; the method `none`, the default until step 13, plays as before, bit for bit.

Every method, measured on 2026-12-04 with [paths-methods.json](experiments/paths-methods.json) (Linux, GCC, Release, 30 seeds of 180 s at every difficulty, 1,170 runs, 167 s), against today's routes, pooled over the difficulties; no run of any method had an enemy-tick in a wall:

| Method | Turning on routes | Peak curvature on routes | Path length | Pursuit success | Pursuit duration | Fallbacks per run |
| --- | --- | --- | --- | --- | --- | --- |
| `shortcut` | +8.2 % [+3.0, +13.5] | +32.7 % [+23.8, +42.3] | −0.2 % [−1.7, +1.3] | −0.9 % [−3.8, +1.7] | +0.8 % [−5.4, +7.4] | 0 |
| `funnel` | +13.1 % [+9.2, +17.4] | +15.2 % [+10.6, +20.2] | −0.1 % [−1.8, +1.6] | −1.4 % [−4.0, +1.0] | +1.3 % [−4.0, +7.0] | 1847 |
| `catmull_rom` | −12.7 % [−16.2, −9.2] | −23.6 % [−26.8, −20.4] | +0.4 % [−1.1, +2.0] | −0.2 % [−3.0, +2.6] | −1.9 % [−7.6, +3.9] | 150 |
| `funnel_catmull_rom` | +6.0 % [+2.1, +10.1] | −10.2 % [−13.5, −6.7] | +0.8 % [−0.8, +2.5] | −1.2 % [−4.1, +1.8] | −1.1 % [−7.9, +5.6] | 1804 |
| `chaikin` | −19.9 % [−23.4, −16.3] | −28.2 % [−31.1, −25.1] | −1.2 % [−2.5, +0.2] | −1.4 % [−4.0, +1.4] | +0.8 % [−5.2, +6.6] | 120 |
| `fillet` | +3.8 % [+0.0, +7.7] | +17.4 % [+9.7, +25.4] | −1.4 % [−2.7, −0.1] | +0.1 % [−2.2, +2.7] | −2.2 % [−8.3, +3.9] | 23 |
| `none`, pursuit | +23.4 % [+19.2, +27.9] | +1.4 % [−2.7, +5.6] | −0.2 % [−1.5, +1.2] | −0.6 % [−2.9, +1.6] | +0.4 % [−5.1, +6.0] | 0 |
| `shortcut`, pursuit | +3.6 % [+0.0, +7.7] | +0.6 % [−5.7, +7.9] | −0.6 % [−2.1, +0.9] | −2.1 % [−4.3, +0.1] | +5.8 % [−0.4, +11.7] | 0 |
| `funnel`, pursuit | +19.2 % [+14.7, +23.9] | +4.1 % [−0.7, +9.0] | −0.6 % [−2.1, +0.8] | −0.3 % [−2.8, +2.3] | −0.7 % [−7.3, +5.8] | 1794 |
| `catmull_rom`, pursuit | −21.7 % [−24.8, −18.2] | −42.3 % [−44.5, −39.8] | +0.3 % [−1.2, +1.7] | −1.0 % [−3.5, +1.4] | +0.9 % [−5.8, +7.5] | 156 |
| `funnel_catmull_rom`, pursuit | −4.0 % [−6.8, −0.8] | −33.6 % [−35.9, −31.0] | −0.1 % [−1.6, +1.4] | −0.5 % [−3.2, +1.9] | −1.5 % [−7.3, +4.4] | 1795 |
| `chaikin`, pursuit | −25.3 % [−28.1, −22.2] | −48.1 % [−50.0, −46.1] | −1.9 % [−3.4, −0.4] | −0.3 % [−2.9, +2.3] | −0.0 % [−5.7, +6.2] | 118 |
| **`fillet`, pursuit** | −31.4 % [−33.6, −28.9] | −45.8 % [−47.3, −44.1] | −1.4 % [−2.8, +0.0] | −0.1 % [−2.8, +2.6] | −3.1 % [−9.7, +3.2] | 23 |

Dotio's routes are cell by cell, so every method that keeps a corner sharp turns more than today's `PassWithin`, which cuts each corner 0.666 cells early: `shortcut`, `funnel` and pursuit alone. The funnel's taut path runs a quarter cell from a wall's corner, inside the enemy's footprint, so about 1,800 of its spans per run fall back. Rounded corners with pursuit turn least: `fillet` −31 % and `chaikin` −25 % on turning, both −46 to −48 % on peak curvature, with paths 1 to 2 % shorter. Per difficulty, today's routes → `fillet` with pursuit:

| Difficulty | Turning (rad per cell) | Peak curvature (rad per cell) | Path length per pursuit | Pursuit success | Pursuit (s) |
| --- | --- | --- | --- | --- | --- |
| Easy | 0.338 → 0.209 | 2.066 → 1.108 | 1.126 → 1.112 | 70.9 % → 69.5 % | 4.00 → 3.89 |
| Medium | 0.383 → 0.276 | 2.259 → 1.244 | 1.183 → 1.160 | 91.5 % → 92.2 % | 2.96 → 2.88 |
| Hard | 0.418 → 0.304 | 2.483 → 1.332 | 1.160 → 1.151 | 98.6 % → 98.9 % | 2.06 → 1.97 |

The metamorphic relations hold with `fillet` and pursuit as well: [metamorphic_tests.cpp](tests/metamorphic_tests.cpp) runs every pursuit arena turned, moved and in reverse slots with them.

Not covered: balance and desktop feel (a playtest), recovery under real play, and a swept teleport route.

#### Game search baseline

[#248](https://github.com/SMB-M87/Kinetra-Lab/issues/248) lets the pursuers decide by game search; its [acceptance](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-game-theory-tuning#acceptance) is measured by three experiments, each with today's AI (`{"strength": 0}`) as the baseline and the default level 2 as the candidate, `{"strength": 2}`, the [pursuit search](#pursuit-search) since step 8. Its figures are [below](#the-pursuit-search-against-the-baseline).

- **The mixed player** (D8). Per seed, from a stream of its own (`mixed_strategy()`), it plays one of three strategies, so a search is not tuned against one habit. The **walker** is today's player. The **evader** decides every third tick, as the enemies do: of its own cell and the linked ones (eight neighbors, a diagonal only past two free cells, as `plan_route` links them) in a 25 × 25-cell window around it, it moves to the one where it keeps the most territory, by one round of `kinetra::PursuitGame` at equal speeds without search, against the enemies it saw in the last two seconds (the nearest four), a cell in their sight last and a tie by the game's order, farthest from them first; it never shoots, and walks while it saw none. The **kiter** moves to the linked cell, or its own, whose distance to the nearest enemy in sight is nearest 0.9 of its shooting range, among those that keep it in sight, and shoots; it walks while it sees none. A scenario names its player, so baseline and candidate always play the same one; `standard.json` keeps today's walker, and a mixed seed that draws the walker plays the walker's game.
- **The capture game** (D7). An arena is the largest connected part, at least 64 cells, of a 16 × 16-cell cut from the seed's terrain, the district and the cut drawn from a stream of their own; its cells are linked as above, and a pursuer captures when its cell's center sees the evader's by the grid's own sight test. `kinetra::retrograde_analysis` solves `kinetra::PursuitGame` on it at equal speeds: about 170 cells give some 60,000 states for one pursuer and 16 million for two, solved in 0.01 and 0.7 to 2.7 s. The start is drawn among those captured in four rounds or more under best play; the evader plays the table's best move, the pursuers the level's policy, level 0's a step along a shortest route (the game's first pursuer move: nearest the evader, ties by vertex). A run ends at a capture or after four times the value plus 20 rounds. `capture_optimal` is the value in rounds, `capture_gap` the rounds beyond it, `uncaptured` 1 for a run that hit the cap. Since the evader plays the table's best move, no policy captures sooner than the value, so the gap is never negative. Three pursuers (`capture-3`, step 9) have some billion states, out of the analysis' reach: the evader there searches by alpha-beta (20,000 nodes per move), the pursuers start at least six moves from it and out of its sight, `capture_optimal` is 0 and `capture_gap` the rounds to capture, at most 60.
- **The slowest decision.** `Application::time_decisions()` times the DECIDE system with Kinetra's `SystemTimes` hook, which reads a clock and changes nothing in the game, and every game run reports its slowest decision.

Gates, as the design's D12: on Hard (`game-hard.json`), pursuit duration *better* beyond 10 %, pursuit success *not worse* within 1 %, wall overlaps within one enemy-tick per run, stuck episodes within 10 %; on Easy and Medium (`game-band.json`), pursuit success and duration *equivalent* within 10 %, overlaps and stuck episodes as on Hard; the capture gap (`capture.json`) *better* beyond 25 %, uncaptured starts *not worse* than one in a hundred.

The baseline, measured on 2026-12-05 (Linux, GCC, Release, four threads; 22, 47 and 157 s), today's AI; in seeds 1 to 30 the mixed player draws 15 walkers, 7 evaders and 8 kiters:

| Scenario | Pursuit success | Pursuit (s) | Spread of a paired difference, success / duration | Player deaths per 10 min | Slowest decision (ms) |
| --- | --- | --- | --- | --- | --- |
| `easy` | 71.3 % | 3.99 | ±7.6 % / ±8.1 % | 0.0 | 0.35 |
| `medium` | 91.6 % | 2.95 | ±3.0 % / ±8.2 % | 14.8 | 0.26 |
| `hard` | 98.6 % | 2.05 | ±0.7 % / ±7.6 % | 33.4 | 0.20 |
| `easy:mixed` | 88.5 % | 2.26 | ±9.9 % / ±22.0 % | 5.1 | 0.31 |
| `medium:mixed` | 97.0 % | 1.80 | ±2.9 % / ±21.8 % | 19.8 | 1.10 |
| `hard:mixed` | 99.5 % | 1.45 | ±0.6 % / ±17.2 % | 37.3 | 0.34 |

| Scenario | Value (rounds per start) | Gap (rounds per start) | Uncaptured |
| --- | --- | --- | --- |
| `capture-1` | 9.45 | 3.50 | 6.5 % |
| `capture-2` | 11.07 | 3.67 | 3.0 % |

Pursuit success and duration are the pooled sums of the statistics; the gates compare the mean of the runs' own shares, such as 0.709 on `easy`. The spread is the half-width of a 95 % interval of the relative paired difference of a scenario's mean, were the candidate's runs independent of the baseline's: 1.96 · √2 · SD / √30 over the mean, an upper bound, since pairing by seed narrows it as far as the two runs stay alike. Today's walker resolves D12's band of 10 % on its own; the mixed player does not, as its strategies differ by seed (the evader breaks sight often and is found within a second: 7.8 pursuits per enemy-minute of 0.91 s on Hard, against the walker's 3.6 of 2.05 s; the kiter keeps its enemy in sight, 1.8 of 1.22 s), so its pursuit duration varies by ±17 to ±22 % per scenario, pooled with the walker's to about ±9 % on Hard and ±8 % over the band's four scenarios. A gain of 10 % in pursuit duration on Hard therefore passes *better* only when the paired interval is narrower than this bound or the gain is near 20 %. Ticks per second on Hard are about 16,500 for both players. The slowest decision is a wall time, the largest of 30 runs, and varied between two runs of the same games from 0.2 to 1.4 ms on a shared machine; D12's 2 ms at level 2 has that margin.

#### The pursuit search against the baseline

Level 2 of the [pursuit search](#pursuit-search) against today's AI, measured on 2026-12-05 (Linux, GCC, Release, four threads), the experiments as bundled:

| Experiment | Gate | Change | 95 % interval | Verdict |
| --- | --- | --- | --- | --- |
| `game-hard.json` | `pursuit_s`, not worse within 10 % | −2.9 % | [−7.8 %, +2.1 %] | not worse |
| | `pursuit_success`, not worse within 1 % | +0.1 % | [−0.3 %, +0.5 %] | not worse |
| | `overlap_ticks`, within one per run | 0 | [0, 0] | not worse |
| | `stuck`, within one per run or 10 % | +40 % (0.17 to 0.23 per run) | [−40 %, +130 %] | not worse |
| `game-band.json` | `pursuit_success`, equivalent within 10 % | +1.7 % | [+0.1 %, +3.4 %] | equivalent |
| | `pursuit_s`, equivalent within 10 % | −7.6 % | [−11.4 %, −3.7 %] | inconclusive, shorter |
| | `overlap_ticks` | 0 | [0, 0] | not worse |
| | `stuck`, within one per run or 10 % | −27.8 % (0.15 to 0.11 per run) | [−88.9 %, +33.3 %] | not worse |
| `capture.json` | `capture_gap`, better beyond 25 % | −48.9 % | [−75.7 %, −26.4 %] | better |
| | `uncaptured`, not worse | −57.9 % | [−94.7 %, −26.3 %] | not worse |

Per scenario, pursuit duration on `hard` −4.0 % [−10.1, +2.1] and on `hard:mixed` −1.6 % [−9.5, +6.9]; the capture gap in rounds per start 2.24 against 3.50 with one pursuer and 1.42 against 3.67 with two, the uncaptured starts 4.0 % against 6.5 % and none against 3.0 %. The paired spread of pursuit duration, same seed and strength alone differing, is ±6 to ±8 % per scenario on Hard, the walker's too, so pairing narrows it little: *better beyond 10 %* would need a gain near 18 %. The stuck episodes are a few per experiment, and their intervals are hundreds of per cent wide at a floor of zero; their gates therefore allow one episode per run. Settled with the user on 2026-12-05 in #248: pursuit duration on Hard is gated *not worse* here and reported, its gain of 10 % moves to step 11's tuning of the weights and is required at the defaults in step 14; the band's pursuit duration on Easy and Medium, shorter than D10's band allows, is step 11's presets' to bring back. The verdicts above under these gates follow from the same measurement's intervals. Speed: about 56 to 65 % of level 0's updates per second on Hard (125 against 70 µs per update over 180 s), and the slowest decision up to 20 ms, against 1 to 15 ms at level 0 on the same shared machine; both are reported, and `kinetra_dotio_strength_speed` holds the floor of 50 %.


#### Levels 3 and 4

Step 9 of #248 adds the levels 3 and 4: the three and the four nearest pursuers search together, a group of three or four by Monte Carlo tree search, a smaller one by alpha-beta, at a budget the speed floor allows. Measured on 2026-12-05 (Linux, GCC, Release, four threads), against level 2:

| Experiment | Candidate | Gate | Change | Interval | Verdict |
| --- | --- | --- | --- | --- | --- |
| `strength-hard.json` (seeds 1–30) | `level-3` | `pursuit_s`, reported (10 % bound) | +6.9 % | [+0.8 %, +13.2 %] | worse |
| | `level-4` | | +6.0 % | [+0.4 %, +12.1 %] | worse |
| | `level-3-alpha-beta` | | +4.1 % | [−1.0 %, +9.5 %] | not worse |
| | `level-4-alpha-beta` | | +7.0 % | [+0.5 %, +14.1 %] | worse |
| | all four | `pursuit_success`, `overlap_ticks`, `stuck` (gates) | | | not worse |
| The same, seeds 1–120 | `level-3` | `pursuit_s`, reported | +2.9 % | [−0.7 %, +6.5 %] | not worse |
| | `level-4` | | +2.0 % | [−1.6 %, +5.6 %] | not worse |
| | `level-3-alpha-beta` | | +2.6 % | [−1.2 %, +6.5 %] | not worse |
| | `level-4-alpha-beta` | | +3.4 % | [−0.3 %, +7.4 %] | not worse |
| `strength-capture.json` | `level-3` | `capture_gap`, not worse within 10 % | −11.2 % | [−23.2 %, −1.8 %] | not worse |
| | `level-4` | | −8.9 % | [−19.6 %, +0.8 %] | not worse |
| `search-methods.json` | `monte-carlo` | `capture_gap`, better | −3.8 % | [−6.9 %, −1.4 %] | better |

- **In play** pursuit success, wall overlaps and stuck episodes pass at both levels; the pursuit duration does not gain from a larger group. Over 120 seeds every candidate lies within +2 to +3.4 % of level 2; on the experiment's 30 seeds the paired spread, ±6 %, puts the same small loss past the 10 % bound for three of the four. Settled with the user on 2026-12-05 in #248: `strength-hard.json` reports the pursuit duration and gates the rest; step 11's tuning of the weights must bring the levels 3 and 4 to *not worse* than level 2 within 10 % on the seeds 1 to 30.
- **In the capture game** the gap in rounds per start is 1.25 and 1.69 against 2.24 with one pursuer, 1.29 and 1.21 against 1.42 with two (both by alpha-beta at the larger budget) and 8.53 and 8.47 against 8.81 with three; the uncaptured starts fall from 1.5 % to 0.5 % and 0.8 %.
- **The methods.** With three pursuers at equal budgets, tree search captures 3.8 % sooner than alpha-beta over 500 seeds no setting was chosen on (8.59 against 8.93 rounds), and 3.6 % at level 4's budget; over the seeds 1 to 200 both are within 1 %. So the threshold stays at three. In play the two are alike (above). Tree search's settings were measured on the seeds 201 to 500: exploration 0.05 to 0.25 capture alike; the design's two greedy playout rounds captured later than none (at 0.25, 9.6 against 8.1 rounds over 100 seeds), since a greedy playout sends every pursuer down the same route; rewards scaled to the root's evaluation alone captured later than to twice it.
- **Speed** (`kinetra_dotio_strength_speed`, alone): level 2 keeps 75 %, level 3 63 to 72 % and level 4 57 to 64 % of level 0's updates per second on Hard. Level 4's budget of 3,000 is the one that keeps a margin: at 4,000 it kept 51 to 52 %. Per update over the experiment's games, 59 and 65 µs at the levels 3 and 4 against 54 at level 2 and 44 at level 0 (four threads); the slowest decision is 2 to 8 ms against 3 to 6 ms at level 2, a wall time on a shared machine. Kinetra's distance table (`pursuit_table_vertices`) made this possible: before it, level 2 alone kept 54 %.


## Open points

- Path wander sways 100 legacy pixels across and 40 high whatever the heading, so a turned arena of wanderers is another game ([metamorphic relations](#metamorphic-relations)); whether that rule of the original game stays, and whether long games get metamorphic relations (a turned terrain generator, slots filled in another order), is the user's decision.

- Route following passes waypoints by distance and does not skip those in sight; Kinetra's `route_target` would, as a target policy of the same follower ([#247](https://github.com/SMB-M87/Kinetra-Lab/issues/247)).
- `Tracker::add_instance` overwrites the next slot whether it is in use or not.
- No layer draws passing plans; in a column the trailing enemy drives into the first plan's lane, which ends obstructed.
- With FORCES, PATHS and AIDS on, the debug menu is 29 rows and runs past a 720-pixel window and over the HUD bars.
- AIDS has no real SENSING range: enemies sense by contact only. SEPARATION is drawn at true length, which can reach far past the ring.
- A failed shelter search still costs about 8 ms once per cell change of the cornered enemy or the player ([performance](../../docs/performance.md#dotio)).
- `GridEntry` keeps three aliases; `Enemy` keeps three independent flags (`line_of_sight`, `debug`, `frozen`), which are no lifecycle.

## Provenance

The game logic (everything outside `presentation/` and `main.cpp`) comes from the independent Dotio repository and keeps its author attribution; Lab's [MIT license](../../LICENSE) applies, as the upstream had none. The Windows window, Direct2D, platform input and update threads are not ported. In phase 6 its own A*, shelter search and path code were replaced by Kinetra's weighted grid and its randomness was seeded ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-21-dotio-restructuring)).
