# Demo

The Demo is Kinetra-Lab's reference application for the public Kinetra engine. Its scenarios show streamed terrain, physics and contacts, route planning and local avoidance. Start it through the bundled launcher or `kinetra_demo`. [Setup and commands](../../README.md#quick-start) are in the root README.

![Demo: the player walks among physics agents](../../docs/media/demo-clip.gif)

## Table of contents

- [Purpose and scope](#purpose-and-scope)
- [Concepts](#concepts)
- [Scenarios](#scenarios)
- [Controls](#controls)
- [On screen](#on-screen)
- [Structure](#structure)
- [How it works](#how-it-works)
- [Invariants and contracts](#invariants-and-contracts)
- [Changing this module](#changing-this-module)
- [Tests](#tests)
- [Open points](#open-points)

[Parent guide](../README.md) · [Project overview](../../README.md) · [Documentation index](../../docs/README.md)

## Purpose and scope

- **Demo owns** its policy: world generation, the population and where it spawns, agent decisions (wander, commands, sleep, holding), the showcase scripts, the player's controls, the tuning values and the debug menu's content.
- **Kinetra gives** the mechanisms: physics and contacts, `Navigation`, `steer` and reciprocal avoidance (`reciprocal_steer`), passing (`PassingCoordinator`), the spatial grid, chunk residency, the fixed clock, the camera, and the runtime with its overlays.

It is not a collision-free crowd simulation: steering and navigation use conservative envelopes, agents can still touch, and a dense crowd can keep an agent from arriving.

## Concepts

| Term | Meaning |
| --- | --- |
| World unit | The Demo's length: the player is 1.3 by 0.8 units, an agent about 0.64; a terrain chunk is 32 units square |
| Tick | One fixed step of 1/120 s from `kinetra::RunClock`, at most `FrameCommands::tick_limit` per frame |
| Mover, mover index | A moving body: an agent, the player or a prop. `BodyStore` keeps movers in the order they were added; that place is the mover index, by which the tick numbers them |
| Body handle | A `kinetra::BodyHandle`, a body's name for its whole life; a removal changes no other handle. A body's *index* in the world is the order physics visits, which every swap-remove changes |
| Resident / active area | Around the player: 1.25× the widest debug view is kept (terrain, agents); 1.75× the widest normal view is awake and populated |
| Awake / dormant agent | An awake agent steers, plans and takes commands; a dormant one stands as a fixed obstacle, asleep in the world, keeping activity, goal and timers but no route |
| Activity | Wander, commanded travel or hold: a state of `Agent`'s `kinetra::StateMachine`, apart from being awake |
| Home range | Where an agent was placed, and the distance (12 units, tunable) beyond which it turns back |
| Trip, walk | An agent's travel or wander leg, and the player's walk to a click: each a Kinetra [`RouteFollower`](../../external/Kinetra/docs/engine/navigation.md#route-following) |
| Ghost camera | A debug camera free of the player; it streams only a drawing preview, never physics or population |
| Reciprocal / legacy | The two avoidance models: Kinetra's `reciprocal_steer` (velocity obstacles, shared responsibility), or `steer` with obstacle probes and separation |

## Scenarios

DEMO in the launcher opens its page of two sections: LEARN lists the scenes from Gravity on, each built around one mechanism, and PLAY holds Terrain ([the menu](../../docs/media/launcher-demo-scenarios.png)); SCENARIOS in the settings panel returns to the running scene's section. `--scenario <name>` (lowercase) starts one directly, with either executable; Terrain is the default.

| Scenario | What to try |
| --- | --- |
| Terrain | Explore the seeded world and click to plan routes through it; the launcher's `--agents` sets the crowd |
| Gravity | Dynamic shapes fall onto ramps; use GRAVITY, RUNNING and SINGLE TICK to examine contacts |
| Maze | Six agents shuttle across a labyrinth; click a far cell to send the player |
| Doorway | Two groups shuttle through one opening; compare AVOIDANCE RECIPROCAL and LEGACY |
| Corridor, Crossing | Two groups of six swap ends through a corridor, or cross at right angles; try PASSING |
| Circle, Bottleneck | Sixteen agents cross a circle, or leave a room through one 2.4-unit exit, and come back |
| Chaos | Forty agents travel to seeded random points between pillars |
| Fleet, Swarm | Formations follow lures around an oval and meet head-on; a swarm flows along a figure eight |
| Rally | Forty agents cross between six pillars to a block of slots and back home, the crowd that [flow fields](tests/README.md#flow-fields) serve |

From Maze on every scenario is a **showcase**, whose script repeats the motion without input ([showcases](#showcases)).

## Controls

| Input | Behavior |
| --- | --- |
| WASD / arrows, Q/E | Move and rotate the player (cancels a walk); in Ghost, move only the camera |
| Click | Select an agent, command the selected agent, otherwise walk the player; in Ghost, teleport the player |
| Shift+click | Walk the player, never select |
| SETTINGS / Ctrl | Open the settings panel and pause |
| DEBUG / Shift+Ctrl | Open the debug menu, which switches Debug Mode on |
| Wheel, pinch, ZOOM row | Zoom in Debug Mode: 5–100 px/unit, 17–100 outside it |
| Touch: left stick | Move the player |
| Touch: `<` and `>` | Turn the player left and right while held |
| Touch: tap | As a click: select, command or walk |

Demo's bindings (`demo::bindings()`) add Q and E, or Shift with Left and Right, to turn, and Shift for the click that walks the player; its on-screen controls (`demo::touch_controls()`) are the stick and the two buttons above, and show and hide as in every lab ([touch controls](../README.md#touch-controls)).

The inspector shows the selected agent's state, motion settings, goal, route and steering; LOCKED keeps the camera on it (Ghost wins). `kinetra_demo --scenario doorway --seed N --ticks N --inspect X,Y`, with the coordinates of the inspector's CLI SELECTOR row, writes one JSON record per tick without a window, at the default settings.

SETTINGS and DEBUG open the [settings panel](../../docs/launcher-overlays.md#settings-policy) and the [debug menu](../../docs/launcher-overlays.md#debug-menu) every lab shares; Demo's rows and tuning are listed with their cards ([the debug menu](#the-debug-menu)).

## On screen

Everything Demo draws has an explain card, as in every lab ([explain cards](../README.md#explain-cards)): the `?` button at the right of the toolbar turns explain mode on. Demo's card blocks are the sections below, compiled into [cards.h](src/cards.h). A test runs every scene a few frames and requires that nothing on screen lacks a card (`kinetra_demo_explain_tests`).

- **The tour.** A press on `?` also starts the tour again: one step per layer group but SHOWCASE, which only the showcase scenes draw, each opening the LAYERS section of the debug menu and switching that layer on. A scene without agents, such as Gravity, tours only VELOCITY and COLLISION SHAPES, the layers it has something to show in. The tour starts by itself in Learn's first scene, Gravity, once per run. Its card stands beside the row it outlines, so the rows a step names stay in view.
- **The hints.** The hint strip at the bottom left shows one thing to try at a time, moving the player first, and goes once it is done or closed; Skip in the tour ends the hints too.
- **Memory.** Each scene starts a new session, so what the tour and the hints remember lives in a `GuideMemory` ([shared Lab code](../README.md#explain-cards)) that the launcher keeps for the run and hands to every Demo session: a skipped tour or a gone hint stays gone in every scene. It is not kept across restarts yet, until saved user data lands (#475).

```mermaid
flowchart LR
    Start[A scene starts] --> First{"Gravity, and no tour<br/>yet this run?"}
    First -->|yes| Tour["The tour: a step<br/>per layer group"]
    Press["? pressed"] --> Tour
    Tour -->|Skip| Gone["Tour and hints<br/>gone for the run"]
    Start --> Hint["Hint strip: the first hint<br/>not yet gone"]
    Hint -->|"done or closed"| Next[The next hint]
```

*Takeaway:* the tour and the hints each show once per run, not once per scene, because the launcher keeps their memory across Demo's sessions.

### The objects

The world holds four kinds of body. The player and the agents steer; props are only pushed; obstacles never move.

```card id=demo.object.player
title: Player
what: The body you drive, the wider box with a heading mark.
why: Keys set its steering directly; a click plans a route that it follows around obstacles.
try: Click far away behind a wall and watch the route bend around it.
```

```card id=demo.object.agent
title: Agent
what: A body that steers by itself: it wanders, travels to goals and holds.
why: Each tick it seeks its target and avoids the neighbors it predicts to meet.
try: Click an agent to select it, then click elsewhere to send it there.
```

```card id=demo.object.prop
title: Prop
what: A moving body that nobody steers, such as the shapes in Gravity.
why: Only gravity and contacts move it, so it shows the physics without any steering.
try: Switch GRAVITY off in SIMULATION and see the props drift on as they were.
```

```card id=demo.object.obstacle
title: Obstacle
what: Fixed terrain: walls, pillars, ramps and the streamed rocks.
why: A fixed body has no mass to move; contacts push only the body that hits it.
try: Walk the player into a wall at an angle and watch it slide along.
```

### Layers

The LAYERS section of the debug menu switches what Demo draws over the bodies. FORCES and AIDS show their parts only while the layer itself is on.

```card id=demo.layer.velocity
title: Velocity
what: An arrow from each moving body: where it goes, and how fast.
why: The arrow's length is its share of MAX SPEED; a full arrow is the limit.
try: Watch a body speed up from rest: its arrow grows with it.
```

```card id=demo.layer.forces
title: Forces
what: The steering forces of every steered body, in the parts that are on.
why: Steering adds its parts into one acceleration; the parts show why it turns.
try: Watch two agents meet: the red avoidance arrow grows just before they pass.
```

```card id=demo.layer.seek
title: Seek
what: The green arrow: the pull toward the body's target.
why: Seek asks for the velocity that reaches the target, less the velocity it has.
try: Send an agent far away and see seek shrink as it reaches top speed.
```

```card id=demo.layer.avoidance
title: Avoidance
what: The red arrow: the push away from neighbors and obstacles.
why: Steering predicts whom it would touch soon and turns before it happens.
try: Compare AVOIDANCE RECIPROCAL and LEGACY in MOTION in the Doorway scene.
```

```card id=demo.layer.separation
title: Separation
what: The violet arrow: the push away from neighbors that are too close.
why: Legacy steering keeps a distance with it; reciprocal avoidance needs none.
try: Raise SEP WEIGHT in MOTION and watch the crowd spread out.
```

```card id=demo.layer.result
title: Result
what: The white arrow: the acceleration that is applied in the end.
why: It is the sum of the parts, cut to ACCELERATION; a part alone shows in its color.
try: Lower ACCELERATION in MOTION and see the result stop at its new limit.
```

```card id=demo.layer.aids
title: Aids
what: What steering read in the last tick, for the selected agent.
why: Steering decides from these alone, so they show why it chose what it did.
try: Select an agent and pause: the aids stay, as the last tick saw them.
```

```card id=demo.layer.encounter
title: Encounter
what: The pink outlines and time: where the agent and a neighbor would touch.
why: Avoidance answers the first predicted contact; the time says how soon it comes.
try: Watch the time count down as two agents close in, then jump when they turn.
```

```card id=demo.layer.wanted
title: Wanted
what: The teal arrow: the velocity steering wants this tick.
why: The body cannot turn at once; velocity follows wanted within RESPONSE.
try: Raise RESPONSE in MOTION and see velocity lag behind wanted.
```

```card id=demo.layer.trail
title: Trail
what: The gray line behind the agent: where it has been.
why: The trail is kept by the application, so a wobble in the path stays visible.
try: Let an agent pass through a crowd and look for a zigzag in its trail.
```

```card id=demo.layer.sensing
title: Sensing
what: The pale square and circles: the range steering looks at, and who it took.
why: Steering reads only neighbors in range, so the cost stays the same in a big crowd.
try: Lower CLEARANCE and see the circles shrink to the bodies.
```

```card id=demo.layer.all_bodies
title: All bodies
what: Shows the aids of every steered body instead of only the selected one.
why: One agent's aids are clear; all of them at once show where a crowd jams.
try: Turn it on in Bottleneck and look at the exit.
```

```card id=demo.layer.paths
title: Paths
what: The planned routes: blue for agents, its own color for the player.
why: A route goes around the obstacles; steering then only follows it.
try: Click across the Maze and follow the player's route through the cells.
```

```card id=demo.layer.collision_shapes
title: Collision shapes
what: The outlines physics uses for contacts.
why: Physics sees only these shapes, not the drawing, so a contact starts at the outline.
try: Pause in Gravity and look where two shapes touch.
```

```card id=demo.layer.active_agents
title: Active agents
what: A yellow dot on every agent that is awake.
why: Far from the player agents sleep as fixed obstacles, which keeps a big world cheap.
try: Walk away from a crowd in Terrain and watch the dots go out behind you.
```

```card id=demo.layer.home_range
title: Home range
what: A line from each awake agent to its home, and the selected agent's range.
why: An agent that wanders beyond its range turns back, so a crowd stays spread out.
try: Raise HOME RANGE in AGENTS and watch the agents roam further.
```

```card id=demo.layer.showcase
title: Showcase
what: Where the showcase script sends its agents: stops, lures and formation slots.
why: A showcase repeats without input; these points are what its agents steer for.
try: Turn it on in Fleet and watch the agents trail their slots behind the lures.
```

### The debug menu

The debug menu ([`debug_menu`](include/demo/debug/menu.h), over [`DebugChoices`](include/demo/debug/choices.h), tested without a window) has one section open at a time; each row has its own card. The parts every Lab menu shares are in [the launcher and overlays guide](../../docs/launcher-overlays.md#debug-menu):

| Section | Rows |
| --- | --- |
| SIMULATION | RUNNING, SINGLE TICK, UPS (120 is real time), FPS, GRAVITY |
| LAYERS | VELOCITY, FORCES (SEEK, AVOIDANCE, SEPARATION, RESULT), AIDS (ENCOUNTER, WANTED, TRAIL, SENSING, ALL BODIES), PATHS, COLLISION SHAPES, ACTIVE AGENTS, HOME RANGE, SHOWCASE |
| MOTION | AVOIDANCE (RECIPROCAL or LEGACY), MAX SPEED, ACCELERATION, RESPONSE, CLEARANCE, then HORIZON and PASSING BIAS, or LOOKAHEAD, SEPARATION and SEP WEIGHT |
| AGENTS | WANDER (STEERING or ROUTE), HOME RANGE, WANDER REACH, WANDER JITTER, CLICK SETS GOAL, PASSING |
| SYSTEMS | SHOWCASE RUNNER, STEER AGENTS, STEER PLAYER, STEP WORLD; all start on |
| Below the rule | ZOOM, GHOST CAMERA, RESET PARAMETERS |

MOTION and AGENTS change the simulation's [`Tuning`](include/demo/world/tuning.h) between ticks, within `tuning_step`. Arrows are a share of MAX SPEED or ACCELERATION and scale with the world ([debug arrows](../../docs/architecture.md#debug-arrows)). FORCES and AIDS are recorded only while shown, change no motion, and show at once when chosen while paused: the simulation keeps what the last tick's steering read (`SteeringInputs`), and Kinetra's [`RefillDiagnostics`](../../external/Kinetra/src/simulation/README.md#diagnostics-of-a-paused-simulation) with Demo's `ReplaySteering` refills them bit for bit ([screenshot](../../docs/media/demo-aids.png)).

SYSTEMS switches systems of a tick off and on again ([switching systems off](../../docs/launcher-overlays.md#switching-systems-off) has what a run then reports and how RESET PARAMETERS ends it). Each with a row may be off because no later system needs its output unguarded: without SHOWCASE RUNNER the script pauses, and `PassingAdapter` forgets the last tick's events itself while PASSING is off; `PrepareTick` takes the last tick's acceleration and turn off the awake agents and the player, so without STEER AGENTS or STEER PLAYER they coast; without STEP WORLD nothing moves. `PrepareTick` (its snapshot) and `NavigateAgents` (the targets per agent, and which agents sleep in the world) have no row, as passing, the steering and physics index what they fill; `PassingAdapter` has none because PASSING is its switch (`demo::tick_systems` in [simulation.h](include/demo/simulation.h)).


```card id=demo.menu.panel
title: Debug menu
what: The panel of debug rows: time, layers, tuning and systems.
why: Everything here changes the view or the tuning, never the scene's seed.
try: Open LAYERS and switch one layer on at a time.
```

```card id=demo.menu.simulation
title: Simulation
what: The rows that run time: RUNNING, SINGLE TICK, UPS, FPS and GRAVITY.
why: The simulation steps in fixed ticks, so slowing it down shows the same motion.
try: Pause, then press SINGLE TICK a few times.
```

```card id=demo.menu.running
title: Running
what: Whether the simulation runs; off pauses it.
why: A pause stops the ticks, not the drawing: you can still zoom, select and inspect.
try: Pause while two agents meet and look at their FORCES.
```

```card id=demo.menu.single_tick
title: Single tick
what: Runs exactly one tick and stays paused.
why: A tick is 1/120 s, so one step shows how much a body moves at a time.
try: Turn on VELOCITY and step a falling prop in Gravity.
```

```card id=demo.menu.ups
title: UPS
what: Ticks per second; 120 is real time.
why: Each tick is the same fixed step, so fewer per second is slow motion, not new physics.
try: Set UPS to 10 and watch a crossing in slow motion.
```

```card id=demo.menu.fps
title: FPS
what: How many frames per second the window draws.
why: Drawing is apart from ticks: between two ticks a body is drawn where it would be.
try: Set a low FPS and see that the motion keeps its speed.
```

```card id=demo.menu.gravity
title: Gravity
what: Pulls the moving bodies down the screen, as in the Gravity scene.
why: Each tick adds the same pull to every velocity; contacts with the ramps stop and roll them.
try: Switch it off and on while the shapes fall.
```

```card id=demo.menu.layers
title: Layers
what: The rows that switch what is drawn over the bodies.
why: Layers only draw; FORCES and AIDS are recorded only while they show.
try: Switch on FORCES, then switch off its parts one by one.
```

```card id=demo.menu.motion
title: Motion
what: The tuning of steering: the avoidance model and its limits.
why: Every agent reads these values each tick, so a change shows at once.
try: Lower MAX SPEED and watch the crowd slow down.
```

```card id=demo.menu.avoidance
title: Avoidance model
what: RECIPROCAL avoids by velocity obstacles; LEGACY by probes and separation.
why: Reciprocal shares the turn between both agents, so neither has to do it all.
try: Switch the model in Doorway and count how often agents touch.
```

```card id=demo.menu.max_speed
title: Max speed
what: The fastest an agent may move, in units per second.
why: Steering cuts every wanted velocity to this length; VELOCITY arrows are its share.
try: Double it and see who reaches the goal first.
```

```card id=demo.menu.acceleration
title: Acceleration
what: The largest change in velocity per second.
why: Steering cannot turn faster than this, so a low value makes wide turns.
try: Lower it and watch the agents swing wide at corners.
```

```card id=demo.menu.response
title: Response
what: How long, in seconds, velocity takes to follow what steering wants.
why: A short response turns sharply; a long one smooths the motion and turns late.
try: Raise it and compare WANTED with VELOCITY.
```

```card id=demo.menu.clearance
title: Clearance
what: The space an agent keeps around itself beyond its body.
why: Avoidance grows every neighbor by this much, so agents pass further apart.
try: Raise it in Corridor and see the groups need more room.
```

```card id=demo.menu.horizon
title: Horizon
what: How far ahead, in seconds, reciprocal avoidance looks.
why: A contact further away than this is ignored, so a long horizon turns earlier.
try: Set it low and see the agents turn only at the last moment.
```

```card id=demo.menu.passing_bias
title: Passing bias
what: How strongly two agents agree to pass on the same side.
why: Without a bias both may dodge the same way and meet again.
try: Set it to zero in Crossing and look for agents that hesitate.
```

```card id=demo.menu.lookahead
title: Lookahead
what: How far ahead legacy steering probes for obstacles.
why: The probe finds a wall before the body does, so it can turn in time.
try: Shorten it and watch agents brush against the pillars.
```

```card id=demo.menu.separation
title: Separation radius
what: The distance within which legacy steering pushes neighbors apart.
why: Inside it the SEPARATION force grows the closer a neighbor comes.
try: Raise it and see the crowd keep wider gaps.
```

```card id=demo.menu.sep_weight
title: Separation weight
what: How strongly separation counts against seek and avoidance.
why: The forces are added, so a heavy weight wins over the pull to the goal.
try: Set it high and watch agents stall in a dense crowd.
```

```card id=demo.menu.agents
title: Agents
what: The rows that change how agents choose where to go.
why: These are Demo's own decisions; the motion itself comes from MOTION.
try: Switch WANDER to ROUTE and see the agents plan instead of drift.
```

```card id=demo.menu.wander
title: Wander
what: STEERING drifts toward a moving point; ROUTE plans trips to random places.
why: Steering wander is cheap and smooth; routes go around walls but cost planning.
try: Compare both in Terrain, near the rocks.
```

```card id=demo.menu.home_range
title: Home range distance
what: How far, in units, an agent may wander from its home.
why: Beyond it the agent turns back, which keeps each one near where it started.
try: Turn on the HOME RANGE layer and change this value.
```

```card id=demo.menu.wander_reach
title: Wander reach
what: How far ahead of the agent the wander point sits.
why: A far point changes direction slowly, so the agent walks straighter.
try: Raise it and see longer, straighter walks.
```

```card id=demo.menu.wander_jitter
title: Wander jitter
what: How much the wander point moves each second.
why: More jitter moves the point faster, so the agent turns more often.
try: Raise it and watch the agents wobble.
```

```card id=demo.menu.click_sets_goal
title: Click sets goal
what: A click sends the selected agent there, instead of walking the player.
why: A goal takes the agent from its script until it holds at that point.
try: Select an agent in Circle and click across the circle.
```

```card id=demo.menu.passing
title: Passing
what: Lets agents that meet in a narrow place agree who goes first.
why: One agent waits while the other passes, so they do not block each other.
try: Switch it off in Corridor and watch the groups get stuck.
```

```card id=demo.menu.systems
title: Systems
what: The steps of each tick, which can be switched off for debugging.
why: Each step uses what the earlier ones made; switching one off shows its part.
try: Switch off STEER AGENTS and watch the agents coast.
```

```card id=demo.menu.showcase_runner
title: Showcase runner
what: The step that moves a showcase's script on.
why: Without it the script pauses: agents finish their trip and hold.
try: Switch it off in Circle and see the agents stop after one crossing.
```

```card id=demo.menu.steer_agents
title: Steer agents
what: The step that steers every awake agent.
why: Without it agents keep their last acceleration and coast.
try: Switch it off while agents turn and watch them drift on.
```

```card id=demo.menu.steer_player
title: Steer player
what: The step that steers the player from keys or a route.
why: Without it the player coasts and the keys do nothing.
try: Switch it off while walking and press the keys.
```

```card id=demo.menu.step_world
title: Step world
what: The physics step: it moves every body and resolves contacts.
why: Every other step only decides; this one moves, so without it nothing moves.
try: Switch it off and see the whole scene stand still.
```

```card id=demo.menu.zoom
title: Zoom
what: How many screen pixels one world unit takes.
why: The wheel changes the same value; debug mode allows a wider view.
try: Zoom out in Terrain and watch the chunks stream in.
```

```card id=demo.menu.ghost_camera
title: Ghost camera
what: A camera free of the player, for looking around.
why: The ghost only draws a preview; physics and agents stay near the player.
try: Fly far away and click: the player teleports there.
```

```card id=demo.menu.reset_parameters
title: Reset parameters
what: Puts every tuning value and system back to its start.
why: Tuning lives in one place, so one press undoes every experiment.
try: Change a few values, then reset and compare.
```

### The settings panel

SETTINGS (or Ctrl) opens the panel and pauses; its rows are Lab's shared ones.

```card id=demo.settings.panel
title: Settings panel
what: The panel of view settings, help and the way out.
why: The simulation pauses while it is open, so nothing happens behind it.
try: Open the help rows to read the controls.
```

```card id=demo.settings.settings_button
title: Settings
what: Opens the settings panel; Ctrl does the same.
why: The panel takes the whole screen, so the scene pauses behind it.
try: Open it, turn STATISTICS off and close it again.
```

```card id=demo.settings.debug_button
title: Debug
what: Shows or hides the debug menu; Shift+Ctrl does the same.
why: The menu belongs to debug mode, which also draws the layers.
try: Hide the menu and see that the layers stay on.
```

```card id=demo.settings.statistics
title: Statistics
what: Shows or hides the statistics line at the bottom.
why: The line costs nothing to keep; hide it for a clean picture.
try: Turn it off for a screenshot.
```

```card id=demo.settings.debug_mode
title: Debug mode
what: Switches the debug menu and every layer on or off.
why: Outside debug mode no layer is drawn, so the scene shows as a player sees it.
try: Turn it off, then on again: your layers are kept.
```

```card id=demo.settings.frame_times
title: Frame times
what: Shows the graph of how long each frame took.
why: A spike in the graph is a frame that took longer, such as a chunk loading.
try: Turn it on in Terrain and walk to load new chunks.
```

```card id=demo.settings.calm_mode
title: Calm mode
what: Shows every scene without flashes, screen shake or quick fades.
why: Flashes and fast motion can cause discomfort or seizures; the agents still move as before.
try: Turn it on, then open another lab: it stays on for the run.
```

```card id=demo.settings.sim_controls
title: Sim controls
what: The keys and clicks that move the player and command agents.
why: The controls are the same in every scene; only what is there changes.
try: Open it and try each line in Maze.
```

```card id=demo.settings.debug_controls
title: Debug controls
what: The keys and clicks of debug mode, such as the wheel zoom.
why: Debug mode adds tools; it changes nothing in the simulation itself.
try: Open it and try the ghost camera.
```

```card id=demo.settings.scenarios
title: Scenarios
what: Back to the launcher's page of scenes, in this scene's section.
why: Each scene is built around one mechanism; the list says which.
try: Pick the next scene in LEARN.
```

```card id=demo.settings.resume
title: Resume
what: Closes the panel and runs on.
why: The pause was only for the panel, so the simulation goes on where it was.
try: Close the panel with Ctrl instead.
```

```card id=demo.settings.exit
title: Exit
what: Closes the program.
why: Nothing is saved; the next start begins from the scene's seed again.
try: Start the same scene with the same seed and see it repeat.
```

### The rest of the screen

The statistics line, the touch controls, the frame-time graph, the inspector, the `?` button and the hint strip.

```card id=demo.hud.statistics
title: Statistics line
what: Frames per second, awake agents, chunks or scene, and the avoidance model.
why: It counts what costs time, so a slow frame can be traced to its cause.
try: Walk through Terrain and watch AGENTS and CHUNKS change.
```

```card id=demo.hud.move_stick
title: Move stick
what: Moves the player the way you push it, at the speed the keys give.
why: It shows on a touch screen from your first touch, and hides when you use a key or the mouse.
try: Push it while you hold `<` and walk a curve.
```

```card id=demo.hud.turn_left
title: Turn left
what: Turns the player left while you hold it, as Q does.
why: Turning cancels a walk, as moving does, so the player stops where it stands.
try: Hold it and the move stick together to walk in a circle.
```

```card id=demo.hud.turn_right
title: Turn right
what: Turns the player right while you hold it, as E does.
why: Held together with `<`, the two cancel and the player stands still.
try: Hold both buttons and see the player stop turning.
```

```card id=demo.hud.frame_times
title: Frame-time graph
what: How long each recent frame took, newest at the right.
why: A steady line is smooth motion; a spike is a frame that came late.
try: Zoom far out in Terrain and look for spikes.
```

```card id=demo.hud.help
title: Help
what: Turns explain mode on or off, and starts the tour again.
why: Explain mode only reads the pointer, so the scene keeps running while it is on.
try: Rest the pointer on an agent for a moment.
```

```card id=demo.hud.hints
title: Hints
what: One thing to try at a time; it goes once you did it.
why: A hint reads what you did, so it never repeats what you already know.
try: Do what it says and see the next one.
```

```card id=demo.inspector.panel
title: Inspector
what: The selected agent's state, settings, goal, route and steering.
why: These are the values steering read in the last tick, so they explain its choice.
try: Pause and step one tick while watching the numbers.
```

```card id=demo.inspector.close
title: Close inspector
what: Clears the selection and closes the inspector.
why: Only a selected agent is inspected, so closing it ends the selection.
try: Close it and select another agent.
```

```card id=demo.inspector.lock
title: Locked
what: Keeps the camera on the selected agent.
why: The camera follows the drawn agent, so it moves smoothly with it.
try: Lock on an agent in Fleet and ride along.
```

## Structure

*Takeaway:* ownership runs one way, from the session down, and everything names bodies by their stable handle.

```mermaid
classDiagram
    class DemoSession {
        frame order, panels
    }
    class DebugChoices {
        what the menu chose
        apply()
    }
    class Application {
        clock, pause, gravity
        camera, lock, pointer
    }
    class Simulation {
        stream(), update(), commands
        const views of its parts
    }
    DemoSession *-- Application
    DemoSession *-- DebugChoices
    Application *-- Simulation
    Application *-- TickSnapshots : poses around the last tick
    Application *-- AidTrails
    Simulation *-- BodyStore
    Simulation *-- TerrainStreamer
    Simulation *-- PlayerWalker
    Simulation *-- Selection
    Simulation *-- Population
    Simulation *-- SteeringRecord
    Simulation *-- TickPipeline : systems of a tick
    TickPipeline *-- ShowcaseRunner
    TickPipeline *-- PassingAdapter
    Population *-- "0..1200" Agent
    Agent *-- StateMachine : activity
    Agent *-- RouteFollower : trip
    BodyStore *-- World : bodies by handle
    TerrainStreamer *-- Navigation
    Agent ..> BodyStore : body handle
```

`Simulation` orders its parts and hands them out only as const views (`bodies()`, `streamer()`, `population()`, `walker()`, `selection()`, `record()`, `passing()`, `showcase()`); every change is one of its commands. Of the tick's systems only `ShowcaseRunner` (the script) and `PassingAdapter` (the plans) keep state. `DebugChoices` is the one store of what the menu chose, and `debug_menu()` builds stateless rows over it. Only `DemoSession` and the renderer need a window ([class split](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-refactor-program#demo)).

`kinetra_demo_logic` holds everything that decides and builds without the runtime; `kinetra_demo_presentation` adds `presentation/`; `kinetra_demo` is `main.cpp`. Headers sit under `include/demo/` by topic, mirrored in `src/`:

| Folder | Holds |
| --- | --- |
| `world/` | The simulation's parts, agents, showcases, terrain, tuning, the tick |
| `debug/` | Layers, choices, menu, trails |
| `frame/` | Snapshots |
| `input/` | Commands and the window-free key mapping |
| `presentation/` | Drawing, the inspector and the theme (`kinetra_demo_presentation`) |
| The top | `application.h`, `simulation.h`, `scenario.h` and `zoom.h` |
| `tests/` | The suites and their helpers ([test guide](tests/README.md)) |
| `experiments/` | The experiments of `kinetra_bench` ([experiments](tests/README.md#experiments)) |

## How it works

### A frame

The `?` button, the hint strip and the tour's card of last frame keep their presses from the rest (`ui::beside_tour`); the hint strip waits while the settings panel is open. The UI kit's frame uses the camera `render` draws with (`drawn_camera_shift`), so explain mode sees the drawn screen. The settings panel and debug menu take the input first (an open panel pauses through `kinetra::ModalPause`); `DebugChoices::apply` completes the frame's commands with what the menu decided; `Application::advance` then applies toggles and zoom, streams, resolves a click against this frame's camera, streams again, and runs the ticks the clock owes at the UPS rate. Everything that changes the simulation happens before its ticks, in a fixed order. The clock consumes time even while paused, so resuming never replays it.

Drawing blends each body's pose before and after the last tick (`TickSnapshots`, `Application::presented_pose`); a teleported or moved body shows its exact state, and after a pause or a change of UPS the blend starts from the current poses. Last come the UI kit's parts, in its order: `explain_screen` registers every body in view and every overlay with its card, then the `?` button, the hints, the tour and explain mode. They act on the frame's presses at the end of `advance`, and `render` draws them again over everything without the presses. The renderer draws movers in mover order and terrain in loaded order, never in the world's order, which removals shuffle ([drawing between ticks](../../docs/architecture.md#drawing-between-ticks)).

### Streaming

`Simulation::stream(camera)` runs every frame. Its areas follow the player and the viewport, never the zoom or Ghost, so zooming never wakes distant simulation:

```mermaid
flowchart LR
    Far{"Player more than 16 chunks<br/>from the origin?"} -->|yes| Rebase[Rebase the origin]
    Far -->|no| Evict
    Rebase --> Evict[1. Evict movers<br/>outside the resident area]
    Evict --> Chunks[2. Forget and update chunks]
    Chunks --> Populate[3. Populate new active chunks]
    Populate --> Load[4. Load terrain, rebuild<br/>navigation, replan if changed]
    Load --> Wake[5. Wake and sleep agents]
```

*Takeaway:* the areas follow the player, never the zoom, so a step only changes the world near the player.

1. **Evict** movers outside the resident area (never the player), after every passing plan ends; `BodyStore::evict` removes them one by one by swap-remove, so the others keep their handles and their order.
2. **Forget** chunks that left, so a revisit populates them afresh; **update** the resident chunks through Kinetra's `ChunkCache`.
3. **Populate** each chunk that reaches the active area for the first time with up to 12 agents, seeded by terrain seed and chunk coordinate, so exploration order does not matter.
4. **Load terrain** if anything changed: a body loaded before keeps its handle, one no longer loaded is removed, a new one appended. Rebuild the navigation over the active area plus a 24-unit margin, and replan every route.
5. **Wake** agents whose body overlaps the active area, and put the rest to sleep.

**A floating origin** (#244's step 9, [#381](https://github.com/SMB-M87/Kinetra-Lab/issues/381)). Before step 1, when the player is more than `Simulation::rebase_chunks` (16) chunks from `Simulation::origin()` on an axis, `stream()` moves the origin to the player's chunk (`Simulation::rebase()`): the movers move by the difference of the two corners, every loaded terrain body becomes its chunk's body in the new frame (`TerrainStreamer::rebase()`), the agents' homes, goals and trips, the player's walk, the selection, the passing plans (`kinetra::PassingCoordinator::translate()`, `kinetra::RouteFollower::translate()`) and the view move with them, and the terrain loads again in step 4. A point near the new origin moves exactly; one nearer the old origin rounds once. The chunks, the preview and the spot kept free at the start stay in world coordinates, which seed the terrain; the streamer and the population convert at that boundary (`TerrainStreamer::local()`), and `Application` moves its camera by the same difference and starts the drawn poses and trails afresh. So far out the simulation still computes in coordinates below a few hundred units.

The world changes only by removal and insertion, so a body keeps its handle for life; only the world's order, which physics visits, moves. Terrain chunks are seeded circles and rotated boxes, the same on every visit; generation keeps the start free but does not guarantee a connected world.

### A tick

`Simulation::update` validates the tuning and runs a `kinetra::Pipeline` over a `TickContext` ([tick.h](include/demo/world/tick.h)), whose type list is the order:

```mermaid
flowchart LR
    Runner[ShowcaseRunner] --> Prepare[PrepareTick] --> Navigate[NavigateAgents]
    Navigate --> Passing["PassingAdapter<br/>(PASSING on)"] --> SteerA[SteerAgents]
    SteerA --> SteerP[SteerPlayer] --> Step[StepWorld]
```

*Takeaway:* everything that steers reads one snapshot taken before it, so the order of the agents cannot change a result.

1. `ShowcaseRunner` clears last tick's passing events and advances the script: legs begin, and their plans end, before agents navigate.
2. `PrepareTick` copies the movers into one snapshot: sleeping agents fixed and still, awake ones cooperative. Every mover's steering reads it, so steering order cannot matter.
3. `NavigateAgents` advances each awake agent's navigation to a target and sets its body's sleep flag in the world from its activity.
4. `PassingAdapter` (with PASSING on) replaces the targets of agents in a passing plan.
5. `SteerAgents` turns each target into an acceleration with `local_acceleration`, under the avoidance model, and records forces and aids when asked.
6. `SteerPlayer`: keys drive the player and cancel a walk; a walk follows its route and steers around movers with `steer`.
7. `StepWorld`: `World::step` integrates and resolves contacts; a sleeping body stays bit for bit as it fell asleep.

Agents treat the player and props as non-cooperative and take the whole avoidance. An agent on a route avoids only movers, since the route keeps its own terrain clearance; when avoidance has pushed it so far off the route that terrain blocks a circle of its bounding radius plus the clearance swept straight to its next waypoint, `NavigateAgents` plans its route again from where it stands, at most every `Agent::off_route_replan_seconds` (a quarter second) after the trip's last plan. A steering wanderer also avoids terrain, which reciprocal avoidance meets as turned boxes (Kinetra's `MixedPairs::shapes`), so the space beside a wall stays free. `AVOID LIMIT` counts agents whose avoidance could not meet every constraint.

**Geometry switches** (#245, [design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-geometry-guarantee#plan-in-pull-requests)). `MotionTuning::geometry` ([tuning.h](include/demo/world/tuning.h)) holds one switch per step of #245's plan, each off by default, so that a run without them is the run before them bit for bit; only a bench variant's `geometry` object sets them ([the guarantee](tests/README.md#the-guarantee)). `PrepareTick` applies them: `exact_predicates` gives reciprocal avoidance exact signs (`kinetra::Predicates::exact`), `rotational_sweep` lets the world sweep turning boxes and polygons (`kinetra::RotationalSweep::on`), and `guaranteed_avoidance` turns on Kinetra's guaranteed avoidance (`kinetra::AvoidanceGuarantee::hard`) under reciprocal avoidance. With it, awake agents cooperate as circles of their bounding radius, which turning leaves as they are; the player, the props and sleeping agents are noncooperative, the sleeping ones at rest; every agent avoids terrain too, since a contact with a wall would change its velocity in the world's step, outside the guarantee, an agent on a route through the hard constraints alone (`kinetra::AvoidanceAgent::hard_only`), since its route keeps it clear and ORCA planes would trade its progress for a wall it passes; the guarantee computes with the world's own step (`kinetra::StepDisplacement::world_step`); and the neighbor and terrain ranges cover every mover and wall that the agent's `kinetra::guarantee_bounds()` can meet (`TickSnapshot::guarantee_reach`).

**Arrival after the move.** Every awake agent arrives at the end of `StepWorld`, at the state the step left (`Agent::arrive()`), before the `ShowcaseRunner` of the next tick can give its next command (D3's phases).

### Agent lifecycle

The three activities are the states of `Agent::Activity`, a `kinetra::StateMachine<Wandering, Travelling, Holding>`; each state holds the data of one visit.

```mermaid
stateDiagram-v2
    [*] --> Wandering
    Wandering --> Travelling: retarget(), a click, CLICK SETS GOAL or a showcase leg
    Holding --> Travelling: retarget()
    Travelling --> Wandering: within 0.6 units of the goal, or 20 active seconds passed
    Travelling --> Holding: the travel ends for an agent that holds on arrival
    Wandering --> Holding: a showcase starts, hold_on_arrival()
```

*Takeaway:* travel always ends, by arrival or after 20 active seconds, and only a new goal leaves Holding.

Sleep is no state: it drops a trip's route and keeps activity, goal and timers, and the agent replans on waking.

| Decision | Demo policy |
| --- | --- |
| Wander by steering (default) | No route: aim at a point WANDER REACH ahead whose angle drifts by seeded jitter, blending toward home beyond 60 % of the range; a stalled wanderer turns on the spot to leave a pocket |
| Wander by route | Seeded headings with bounded turns, short reachable goals 4–8 units away, legs of 0.8–1.6 s |
| Commanded travel | Always a planned route, since the goal can lie behind obstacles; an occupied click goes to the nearest free node |
| Replan | Every two seconds and after terrain changes; a replan without a route drops the route and keeps the goal |

Navigation is Kinetra's [planner](../../external/Kinetra/docs/engine/navigation.md) with one-unit spacing and a conservative 0.85-unit envelope; outward recovery lets a body pushed into the margin leave it.

### Showcases

From Maze on every scenario is a **showcase**: a [`Showcase`](include/demo/world/showcase.h) script sends its agents on, so the motion repeats without input, and its agents hold where their travel ends instead of wandering. A script is one of three classes in a `std::variant` ([showcase_scripts.h](include/demo/world/showcase_scripts.h)): `ShuttleScript` (each agent cycles its stops, turning together or alone), `RoamScript` (seeded random points of an area) and `FollowScript` (slots beside lures that travel closed loops). A user's command takes an agent from the script until it holds at that goal; a group that turns together does not wait for it.

### Passing and rules in seconds

**Passing.** With PASSING on (off by default), Kinetra's [`PassingCoordinator`](../../external/Kinetra/docs/engine/navigation.md#predictive-passing) gets the snapshot's movers by mover index. Only agents on commanded travel are free: a wanderer's leg is too short and random to agree on lanes. Lanes are checked against the terrain with a box sweep; an agent whose plan ends replans. Every change of mover indices (eviction, `arrange`, `place_agents`, PASSING off) first ends every plan. With PASSING off a tick computes exactly what it did before.

**Rules in seconds** (#244, S5). The rules that once counted in ticks keep their values at 120 ticks per second, the reference tick of 1/120 s (`reference_tick_seconds`), at every tick rate: the passing lane guard samples another mover's path every 4 reference ticks, rounded to whole ticks of the run; a passing plan's progress is a share of one reference tick's travel at the top speed; reciprocal avoidance asks an overlapping pair to come apart within one reference tick (`AvoidanceSettings::overlap_horizon`); a steering wanderer's angle drifts by one draw per reference tick of time; and a follow script (Fleet, Swarm) commands its agents every quarter second, keeping the remainder. Every rounding guard of Kinetra's steering, avoidance and contacts is relative to the magnitudes it compares (`kinetra::ToleranceMode::relative`, D7), so none is scaled with `length_scale`. Demo itself runs at 120 ticks per second; another rate is a bench variant's `ticksPerSecond` ([convergence](tests/README.md#convergence)).

## Invariants and contracts

- **Its look is its theme.** Demo's look is Calm itself (`demo::theme()` in [theme.h](include/demo/presentation/theme.h)), the neutral one among the labs, handed over as in every lab ([its look is its theme](../README.md#its-look-is-its-theme)).
- **Determinism.** A seed fixes terrain, the population and every agent's random sequence, drawn from a seeded `std::mt19937`; the same seed, viewport and commands repeat exactly, on Linux and Windows, by the Lab's [determinism rules](../README.md#determinism).
- **Handles name bodies.** Every world body is a mover of `BodyStore::movers()` or a terrain body of `TerrainStreamer::handles()`; only `BodyStore` changes the world, and a removal changes no other handle.
- **Two orders.** Mover order (the order added, which eviction keeps) drives the snapshot, avoidance ids, passing and the steering record. The world's order is what physics visits and follows only from the order of calls, so a run repeats exactly, but the same bodies in another world order can step differently ([indices and handles](../../external/Kinetra/docs/engine/math-physics.md#bodies-in-a-world-indices-and-handles)).
- **Sleep is the world's.** The sleep flag lives on `kinetra::World` and moves with the body; `NavigateAgents` sets it before every step, and Demo keeps no copy.
- **Trips.** The player's walk and an agent's trip are each a `RouteFollower`, and nothing else changes their goal, route or replan time.
- **Ghost isolation.** A ghost camera changes what is drawn, never what is simulated.
- **One store each.** What the menu chose is `DebugChoices`; gravity is `Application::gravity()`; drawing state (`TickSnapshots`, `AidTrails`) is presentation only and never read by the simulation.
- **Tick order.** The pipeline's type list is the order, and every system is on unless a SYSTEMS row switched it off; a system reads and writes only its context and its own state. Every recorded result is a run of all of them.
- **Views read, commands change.** Parts are handed out as const views; every change is a `Simulation` command, which orders the parts.
- **Origin.** Every position the simulation holds, takes and gives is relative to `Simulation::origin()`, a chunk's corner in the world; only the terrain's chunks and preview are in world coordinates. It moves in `arrange()` and in Terrain's `stream()`, and every kept point moves with it.
- **Tuning.** `Simulation::update` throws `std::invalid_argument` before anything moves for tuning that `validate` rejects. Units are world units, seconds and radians; pointer and zoom in logical pixels.

## Changing this module

**A tunable value:**

1. Add it to `MotionTuning` or `WanderTuning` with today's literal as default, and check it in `validate`.
2. Give it a `tuning_step` and a row in [src/debug/menu.cpp](src/debug/menu.cpp).
3. Give it a card: a card block in [On screen](#on-screen), and the row's label and card id in that section's table of `menu.cpp` (`motion_cards`, `agent_cards`).
4. Run `make_cards.py` again ([the command](../README.md#explain-cards)). The characterization lines stay unchanged.

**A debug layer:**

1. Add a `Layer` value (and `parent_layer` for a part), a color and a row in `layer_rows`.
2. Draw it, and derive in `DebugChoices::apply` what the simulation must record for it.
3. Give it a card: a block in [On screen](#on-screen), an entry in `layer_cards`, and `make_cards.py` run again. `debug_menu_tests.cpp` checks the rows.

**A behavior change:**

1. Print the new characterization lines with `KINETRA_PRINT_GOLDEN=1`, and copy them into `crowd_characterization_tests.cpp` and `scene_characterization_tests.cpp`.
2. Record [standard.recording.csv](experiments/standard.recording.csv) anew from `recording.csv` of the standard experiment ([experiments](tests/README.md#experiments)).
3. Explain why in the pull request. A refactor leaves every line as it is; a changed fingerprint behind unchanged counts means changed arithmetic or order.

**Smaller changes:**

- **A step in a tick.** A system with `run(TickContext &)` at its place in the `TickPipeline`, and its entry in `tick_systems` (a row, or `false` when a later system needs its output unguarded); hand-offs in the context, state as members. The characterization shows any change of order.
- **A showcase script.** A class with `agent_count` and `update(dt, agents, legs)`, starting legs only through `ShowcaseLegs::send`, as an alternative of `Showcase::Script`; test it alone in `showcase_tests.cpp`.
- **An agent activity.** A state type in `Agent::Activity`, entered with `activity_.change<State>(*this)`, saying what `wandering()` and `holding()` report.
- **A test with exact geometry.** `arrange` the movers and obstacles instead of relying on seeded terrain; `place_agents` and `command_agent` set up agents (`terrain_tests.cpp`, `passing_tests.cpp`).

- **Pitfalls.** Reordering floating-point operations or the world's calls (`add_mover`, `insert_terrain`, `evict`, `remove_terrain`) changes the lines even when it looks equivalent. A reference into the world is valid until the next `stream`, an index until the next removal: hold a handle.

## Tests

All suites but the graphics one run without a window. The [test guide](tests/README.md) lists each suite and what it covers, Demo's metamorphic relations, and its experiments with their latest results; the dated measurements are in the [measurement history](../../docs/wiki/Demo-measurement-history.md). Build and run the suites:

```sh
cmake --preset release
cmake --build --preset release --target kinetra_demo_tests kinetra_demo_terrain_tests kinetra_demo_crowd_tests kinetra_demo_crowd_characterization_tests kinetra_demo_characterization_tests kinetra_demo_passing_tests kinetra_demo_metamorphic_tests
ctest --test-dir build-release -R '^kinetra_demo' -LE soak
cmake --workflow --preset graphics   # adds kinetra_demo_graphics
```

The contact response of whole bodies is tested in Kinetra (`kinetra_contact_response_tests`). Desktop feel and performance need manual checks.

## Open points

- #245's guarantee still fails Demo's acceptance with Kinetra `d0a82da` ([the guarantee](tests/README.md#the-guarantee)): Swarm's authored start overlaps (its slots apart by two radii and the clearance, a scenario change for the re-recording of #245's step 10), and legs per minute fall 6.7 %, most in Doorway (−14 %), Bottleneck (−17 %) and Swarm (−15 %).
- Demo's convergence check is *equivalent* at 240 and *inconclusive* at 60 and 120 ([convergence](tests/README.md#convergence)): at 60 by Fleet's formation race and the contact episodes the observer misses at a coarse tick; 120 is *equivalent* on 100 seeds.
- Metamorphic finding ([relations](tests/README.md#metamorphic-relations)): the doorway under legacy steering parts under every turn and a reorder. Long runs of the relations need the showcases transformed in the adapter.
- A Terrain run that rebases mid-run rounds differently from the move on than one that would not, so the two part as under any change of rounding; only far out, where both evicted everything, are they exact ([relations](tests/README.md#metamorphic-relations)).
- The circular planning envelope can reject narrow gaps, and moving crowds may prevent arrival; an agent near the edge of the active area can walk out and fall asleep there.
- At a UPS the processor cannot reach, the simulation runs slower than asked and the statistics line shows by how much ([performance](../../docs/performance.md#demo)).
- Streaming still drops the last tick's steering record when it changes the movers, although by handle it would stay right; keeping it changes the characterization, so it is left for a change of its own.
- No layer draws passing plans; in the doorway and in a column most plans end obstructed, and agents pass by avoidance alone.
- The experiments measure the showcases with seeded start offsets of up to 0.1 units, a family of runs near the authored scene ([experiments](tests/README.md#experiments)); seed 0 is the authored scene.
- Decisions behind this design: [camera-driven terrain](https://github.com/SMB-M87/Kinetra/wiki/2026-11-15-decision-0002-camera-driven-terrain), [application boundary](https://github.com/SMB-M87/Kinetra/wiki/2026-11-15-decision-0004-sandbox-application-boundaries), [agent lifecycle](https://github.com/SMB-M87/Kinetra/wiki/2026-11-15-decision-0005-sandbox-agent-lifecycle).
