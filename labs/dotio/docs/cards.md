# Dotio cards

The explain cards of everything Dotio draws, as `card` blocks: Kinetra's [make_cards.py](https://github.com/SMB-M87/Kinetra/wiki/Tools#make_cardspy) compiles them into [cards.h](../src/cards.h) ([how](https://github.com/SMB-M87/Kinetra-Lab/wiki/Labs#explain-cards)). The debug menu's rows and tuning sit with their cards. How the guide behaves on screen is in [Dotio's guide](https://github.com/SMB-M87/Kinetra-Lab/wiki/Dotio#on-screen).

## Table of contents

- [The objects](#the-objects)
- [AI states](#ai-states)
- [Layers](#layers)
- [The debug menu](#the-debug-menu)
- [The settings panel](#the-settings-panel)
- [The rest of the screen](#the-rest-of-the-screen)

[Dotio](https://github.com/SMB-M87/Kinetra-Lab/wiki/Dotio) · [Parent guide](https://github.com/SMB-M87/Kinetra-Lab/wiki/Labs) · [Documentation index](https://github.com/SMB-M87/Kinetra-Lab/wiki/Home)

## The objects

The maze holds the player, the ally, the enemies, the crates, the gifts, the cages and the projectiles. An enemy's card is that of its AI state.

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
what: A loose body that you and enemies push and any shot hits; your ally walks through it.
why: It is simulated like the others but steers by nothing, so it moves only when hit.
try: Push a crate into a corridor and hide behind it.
```

```card id=dotio.object.gift_mana
title: Mana gift
what: Walk over it for 30 mana; with a full mana bar it waits for you.
why: Dead ends hold gifts; enemies, cracked crates and your ally drop them till their ring runs out.
try: Spend some mana, then look for a blue ring at the end of a corridor.
```

```card id=dotio.object.gift_health
title: Health gift
what: Walk over it for 25 health; with a full health bar it waits for you.
why: Rarer than mana. Dead ends hold them; a dropped one is gone when its ring has run out.
try: Remember where one lies and come back for it when you are hurt.
```

```card id=dotio.object.cracked_crate
title: Cracked crate
what: A crate with a gift inside: two of your bolts break it, and the gift lies 15 seconds.
why: Its mark tells the gift: a diamond is mana, a cross is health. Other crates never break.
try: Shoot it twice and walk over the gift.
```

```card id=dotio.object.elite
title: Elite
what: A tougher enemy: larger, with a gold ring and a dot for each hit it can still take.
why: It takes three times the hits. A spent hit is a small gray dot. More come as you last longer.
try: Keep your distance, count the dots, and collect the large gift it leaves.
```

```card id=dotio.object.hunter
title: Hunter
what: It comes for you alone, past enemies, crates and your ally, and never gives up.
why: It takes six times the hits; the ring shows what is left. Its touch costs 20 health a second.
try: Break its line of sight, shoot it as it rounds a corner, and take the large gift it leaves.
```

```card id=dotio.object.large_gift
title: Large gift
what: What an elite or the hunter leaves: twice a gift, so 60 mana or 50 health.
why: It is larger, so you reach it sooner. It lies 15 seconds; the ring shows how much is left.
try: Beat an elite near you and walk over its gift before the ring runs out.
```

```card id=dotio.object.cage
title: Cage
what: A creature held in a dead end: walk up to the cage and it becomes your ally.
why: You have one ally at a time; until it falls, every other cage stays closed.
try: Look for a round gray cage in dead ends without a gift. An empty one was opened this round.
```

```card id=dotio.object.ally
title: Ally
what: Follows you and shoots at the nearest enemy it sees, once in three seconds.
why: Its ring shows its health: the tenth arrow fells it. Enemies aim at you, not at it.
try: Keep it beside you: it stops arrows, and now and then it leaves a gift.
```

```card id=dotio.object.ally_bolt
title: Ally's bolt
what: Your ally's shot: one hit on the first enemy it meets. It never hurts you.
why: Its kills count for you, but give no health or mana back, and it breaks no crates.
try: Let your ally start on an enemy and finish it yourself for the health.
```

```card id=dotio.object.bolt
title: Bolt
what: Your shot: it flies where you aim and hits the first enemy it meets.
why: Each shot costs mana; kills raise its speed up to the cap of 100 kills.
try: Watch BULLET SPEED fill as you kill.
```

```card id=dotio.object.arrow
title: Arrow
what: An enemy's shot, aimed where you will be.
why: Attackers lead their aim by your velocity (PREDICTION), so a turn dodges it.
try: Change direction when an attacker shoots.
```

```card id=dotio.object.best_run
title: Best run
what: The ghost of your best run in this maze at this difficulty, at the same moment of its round.
why: It is that run played again from its record; it never touches your round.
try: Turn it off with BEST RUN GHOST in SETTINGS.
```

```card id=dotio.object.best_run_trail
title: Trail of the best run
what: Where the ghost of your best run walked in the last moments.
why: It shows the way your best took through this maze.
try: Follow it, or find a shorter way.
```

```card id=dotio.object.best_run_shot
title: Shot of the best run
what: A bolt the ghost of your best run fires.
why: It aims at the enemies of its own round, which you do not see, and hits nothing in yours.
try: Look where your best aimed when it had more kills.
```

## AI states

Each enemy holds one of five states, each with its color and glyph; what they mean and how an enemy moves between them is in [Dotio's guide](https://github.com/SMB-M87/Kinetra-Lab/wiki/Dotio#ai-states).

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

## Layers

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

```card id=dotio.layer.plan
title: Plan
what: The hunting group, ringed in rose, the way of each to its goal, and your expected way, dashed.
why: From STRENGTH 2 up they search one small game together; equal numbers are the same round.
try: Set STRENGTH to 3, break sight with a few pursuers and see which corridors they close.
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

## The debug menu

The debug menu (`Application::debug_entries()`, tested without a window) has one section open at a time; each row has its own card. The parts every Lab menu shares are in [the launcher and overlays guide](https://github.com/SMB-M87/Kinetra-Lab/wiki/Launcher-overlays#debug-menu):

| Section | Rows |
| --- | --- |
| SIMULATION | RUNNING, SINGLE TICK, UPS (60 is real time), FPS, INVULNERABLE, ZOOM, GHOST CAMERA |
| LAYERS | VELOCITY, FORCES, AIDS, PATHS (each with its parts while on), PLAN, COLLISION SHAPES, ACTIVE AGENTS, AI STATES, HIDING HITS; all start off |
| ENEMIES | WANDER (STEERING or PATH), MOVE SPEED, FIRE INTERVAL, ARROW SPEED, PREDICTION, PURSUIT CYCLES, HITS, each state's FORCE, STRENGTH (0 to 4, the [pursuit search](https://github.com/SMB-M87/Kinetra-Lab/wiki/Dotio#pursuit-search)'s level), PASSING |
| SPAWNING | ACTIVE LIMIT, SPAWN RATE, CROWD LOAD, SPACING |
| SYSTEMS | MOVE PLAYER, STREAM WINDOW, CONSTRAIN PLAYER, SHOOT BOLT, DECIDE, MOVE ENEMIES, MOVE CRATES, MOVE BOLTS, MOVE ARROWS, CLAMP PLAYER; all start on |
| Below the rule | RESET PARAMETERS |

ENEMIES and SPAWNING change the running world's copy of its [difficulty preset](https://github.com/SMB-M87/Kinetra-Lab/wiki/Dotio#combat-and-difficulty) at once (HITS only for later spawns), within the limits the world can run with (`tuning_step`). Arrows are a share of each body's top speed or steering limit and scale with the world ([debug arrows](https://github.com/SMB-M87/Kinetra-Lab/wiki/Shared-architecture#debug-arrows)); FORCES splits an enemy's change of velocity into STATE, PASSING, SEPARATION and RESULT. AIDS shows what an enemy's last update recorded: its passing partner, wanted velocity, trail and the cells its separation searched ([screenshot](../../../docs/media/dotio-aids.png)). Recording changes no motion. Debug Mode also colors each enemy by its AI state.

SYSTEMS switches the systems of a [tick](https://github.com/SMB-M87/Kinetra-Lab/wiki/Dotio#a-frame-and-its-ticks) off and on again, a debug function ([switching systems off](https://github.com/SMB-M87/Kinetra-Lab/wiki/Launcher-overlays#switching-systems-off)); while one is off, the session's summary and the `--inspect` trace name it (`systems off: …`), and RESET PARAMETERS switches them all on again. Each may be off because no later system needs its output unguarded: the window also streams once per frame before the ticks; a player inside a wall only makes routes to it fail; bolts sweep from where the enemies stand when they did not move (`Projectiles::record_enemies`); the HUD bars and the player's own update clamp health and mana. `PassEnemies` has no row: PASSING is its switch. `TakeGifts` has none either: gifts add no control.

```card id=dotio.menu.panel
title: Debug menu
what: The panel of debug rows: time, layers, enemy tuning, spawning and systems.
why: Everything here changes the running world's copy of its difficulty, never the seed.
try: Open LAYERS and switch one layer on at a time.
```

```card id=dotio.menu.simulation
title: Simulation
what: Time and view rows: RUNNING, SINGLE TICK, UPS, FPS, INVULNERABLE, ZOOM, GHOST CAMERA.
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
what: How many hits a new enemy takes to die; an elite takes three times as many.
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

```card id=dotio.menu.hunt_force
title: Hunt force
what: How hard the hunter pushes after you.
why: It is slower than you, so running wins time, but it never gives up.
try: Raise it and see how much less time a corner wins.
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
what: The system in which enemies and your ally look, decide and plan, every third update.
why: Off, each keeps its state and route, and no cage opens.
try: Switch it off in a fight.
```

```card id=dotio.menu.move_enemies
title: Move enemies
what: The system that moves the enemies by their state's force, and your ally.
why: Off, they stand but still decide, and your ally's wait for a shot or gift stops.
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
what: The system that flies your bolts and your ally's, and finds their hits.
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

## The settings panel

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

```card id=dotio.settings.gif_button
title: GIF
what: Saves the last ten seconds on screen as a GIF; F9 does the same.
why: The lab keeps those frames while you play, so you press after a good shot, not before it.
try: Press it and read in the note where the file is.
```

```card id=dotio.settings.debug_button
title: Debug
what: Shows or hides the debug menu; Shift+Ctrl does the same.
why: The menu belongs to Debug Mode, which also draws the layers and the state colors.
try: Open it and see the enemies take their state's color.
```

```card id=dotio.settings.view
title: View
what: Shows the world from straight above (2D), tilted (2.5D) or in perspective (3D); TAB switches.
why: Only the camera moves; the game runs the same in every view, so a run replays equal in each.
try: Press TAB in the middle of a fight; the third press brings you back.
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

```card id=dotio.settings.sound
title: Sound
what: Plays short sound effects, at a low volume.
why: Hits, catches, deaths and a kamikaze's warning sound too; the game runs the same either way.
try: Turn it off, then open another lab: it stays off for the run.
```

```card id=dotio.settings.volume
title: Volume
what: Sets how loud every sound plays, from 0 (silent) to 1; it starts at 0.3.
why: Softer hits and warnings, the same ones; the game runs the same at any volume.
try: Drag it to 0: everything is silent while SOUND stays on, and it holds for the run.
```

```card id=dotio.settings.data_folder
title: Data folder
what: Names the folder where the launcher keeps your settings, Dotio's records and your scene files.
why: They are plain files: copy the folder to the same place on another computer to take them along.
try: Press it to read how to move or forget them.
```

```card id=dotio.settings.export
title: Export
what: Downloads everything this browser keeps for Kinetra-Lab as one file.
why: A browser keeps its data for itself; a file carries it to another browser or computer.
try: Export, then choose IMPORT in another browser.
```

```card id=dotio.settings.import
title: Import
what: Takes a file of EXPORT, or a scene file of Demo, from your computer.
why: It replaces what this browser keeps under the same names, then the page starts again.
try: Import the file you exported elsewhere.
```

```card id=dotio.settings.this_browser
title: This browser
what: Says whether this browser keeps your data or may clear it, and how much there is.
why: A browser may clear a page's data to make room, a phone's soonest, unless it agreed to keep it.
try: Press it to read what this browser answered, then EXPORT a copy.
```

```card id=dotio.settings.best_run_ghost
title: Best run ghost
what: Shows the ghost of your best run when you play its maze again at its difficulty.
why: You see where you are ahead of your best and where you fall behind.
try: Keep the seed of a new best on the end screen and play it again.
```

```card id=dotio.settings.reset_hud
title: Reset HUD
what: Puts the map and the bars back in their own places, at full strength, the map unfolded.
why: A moved or faded HUD stays as you left it in every next game; this undoes all of it at once.
try: Move the map by its grip, then press RESET HUD.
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

## The rest of the screen

The line of the best run, the hunter's warning, the bars, the statistics, the touch sticks, the minimap, the frame-time graph, the inspector, the end screen and the `?` button.

```card id=dotio.hud.best_run
title: Ahead or behind
what: How many kills you are ahead of your best run or behind it, at the same moment of the round.
why: Its ghost plays beside you; with as many kills as your best there is no line.
try: Kill one more enemy than your best had by now.
```

```card id=dotio.hud.hunter
title: A hunter is coming
what: In this many seconds a hunter enters the maze; the arrow points to where it comes from.
why: Only one hunts you at a time, and the next comes minutes after it falls.
try: Fill your mana, then wait at a corner on the arrow's side.
```

```card id=dotio.hud.health
title: Health
what: Your health; at zero the round ends.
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
what: Frames, updates of the rate set and enemy decisions per second, and slow motion's speed.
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
what: Comes to your thumb, then moves the player the way you slide it, faster the further you slide.
why: It shows on a touch screen from your first touch, and hides when you use a key or the mouse.
try: Slide it a little, then all the way, and compare the speed.
```

```card id=dotio.hud.fire_stick
title: Fire stick
what: Comes to where your thumb lands, then aims the way you slide it and fires while it points.
why: A bolt costs mana, so holding it down drains the MANA bar.
try: Walk with the left stick while you fire to the side.
```

```card id=dotio.hud.map
title: Map
what: The maze around you as far as you have seen it in this life; unseen cells stay dark.
why: The maze has no end and no landmarks, so the way back is easy to lose.
try: Press M or click the map to see everything you explored.
```

```card id=dotio.hud.map_minimize
title: Minimize the map
what: Folds the small map down to its title row, or opens it again; the game remembers it.
why: The map covers a corner of the maze; folded, it leaves you more to see.
try: Click - to fold the map, then + or its title to open it.
```

```card id=dotio.hud.map_opacity
title: Map strength
what: Fades the small map to 70 and 40 percent, then back to full; its buttons stay full.
why: A faded map still shows the way while you see the maze through it.
try: Click % three times to go through 70, 40 and back to 100 percent.
```

```card id=dotio.hud.map_grip
title: Move the map
what: Drag this grip to put the small map anywhere; it snaps to the edges and the middle.
why: The map sits where it covers the least of your play, in every next game and window size.
try: Drag the grip to the bottom left; RESET HUD in SETTINGS puts it back.
```

```card id=dotio.hud.bars_grip
title: Move the bars
what: Drag this grip to put health, mana and bullet speed anywhere, as one group.
why: On a phone or a wide screen the bars read best where your eyes already are.
try: Drag the grip to the top middle; RESET HUD in SETTINGS puts them back.
```

```card id=dotio.hud.bars_opacity
title: Bars strength
what: Fades the bars to 70 and 40 percent, then back to full; the grip and this button stay full.
why: Faded bars still warn you while the maze shows through them.
try: Click % under the grip three times to go through 70, 40 and back to 100 percent.
```

```card id=dotio.hud.large_map
title: Map of this life
what: Every cell you have seen since your last death; the game runs on while it shows.
why: A long trip leaves the small map behind; this one shows the whole way back.
try: Press M or click anywhere to close it.
```

```card id=dotio.hud.frame_times
title: Frame-time graph
what: How long each recent frame took, newest at the right.
why: A steady line is smooth motion; a spike is a frame that came late.
try: Raise STRENGTH in a crowd and look for spikes.
```

```card id=dotio.hud.end_screen
title: End screen
what: How the round ended: what hit you, from where, a killcam, your numbers, record and seed.
why: Only rounds without cheats, debug tuning or slow time count for each difficulty's record.
try: Wait half a second, then press Space or tap to play this maze again; LAUNCHER or Esc leaves.
```

```card id=dotio.replay.studio
title: Replay
what: A run played again from its seed and input: PLAY, STEP, speed, FOLLOW, DEBUG, DOWNLOAD.
why: The game runs again tick by tick, checked against its record each second.
try: Pinch or turn the wheel to zoom out, and drag to look around; FOLLOW returns to you.
```

DEBUG opens the debug menu with two sections that only look, so the replayed run stays the same: VIEW with DEBUG VIEW, ZOOM, GHOST CAMERA and FRAME SCENE, and LAYERS with the rows of [the debug menu](#the-debug-menu). In a replay AI STATES and PATHS start on, AIDS shows every enemy, and one group's parts are open at a time, so the panel fits a phone; a closed group keeps its layers on, and a press opens it before a second one switches it off.

```card id=dotio.replay.debug
title: Debug view of a replay
what: The camera and the layers of the replay; Shift+Ctrl opens and closes it.
why: Rows that tune the game are left out: they would change the run that is played again.
try: Press FRAME SCENE, then open LAYERS and switch AIDS on.
```

```card id=dotio.replay.debug_view
title: Debug view
what: Draws the chosen layers and colors each enemy by its AI state.
why: It stays on when the panel closes, so the whole screen shows the fight.
try: Close the panel with DEBUG and watch the enemies change color.
```

```card id=dotio.replay.zoom
title: Zoom
what: The camera's zoom: a pinch or the wheel changes it too.
why: A run is played close up; the replay may look much further.
try: Zoom out until you see the enemies that have not found you yet.
```

```card id=dotio.replay.ghost_camera
title: Ghost camera
what: The camera stays where you leave it while the run plays on, as FREE does.
why: Dragging the view or WASD switches it on; FOLLOW returns to you at the game's zoom.
try: Drag to a corner ahead of you and wait until the fight reaches it.
```

```card id=dotio.replay.frame_scene
title: Frame scene
what: Zooms out to the whole area around you in which enemies move.
why: Beyond it an enemy stands still, so nothing that happens falls outside.
try: Press it, then pinch in on a fight.
```

```card id=dotio.replay.bar
title: Replay bar
what: The whole run, with each kill marked above and each hit you took below.
why: A tall mark is where this build began to play the run differently; the replay stops there.
try: Click or drag on the bar to jump to a moment.
```

```card id=dotio.replay.list
title: Replays
what: The replays kept here: the best run per difficulty first, then the newest ten.
why: Every run that counts for the record keeps one; on the web they share 2 MB.
try: PLAY one or DOWNLOAD it; a file opens when dropped on the window or with OPEN A FILE.
```

```card id=dotio.hud.help
title: Help
what: Turns explain mode on or off.
why: Explain mode only reads the pointer, so the game keeps running while it is on.
try: Rest the pointer on an enemy for a moment.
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
