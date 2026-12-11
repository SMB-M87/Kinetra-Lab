# Demo

The Demo is Kinetra-Lab's reference application for the public Kinetra engine. Its scenarios show streamed terrain, physics and contacts, route planning and local avoidance. Start it through the bundled launcher or `kinetra_demo`. [Setup and commands](../../README.md#quick-start) are in the root README.

## Table of contents

- [Purpose and scope](#purpose-and-scope)
- [Scenarios](#scenarios)
- [Controls](#controls)
- [On screen](#on-screen)
- [Concepts](#concepts)
- [Structure](#structure)
- [How it works](#how-it-works)
- [Invariants and contracts](#invariants-and-contracts)
- [Changing this module](#changing-this-module)
- [Tests](#tests)
- [Open points](#open-points)

[Parent guide](../README.md) · [Project overview](../../README.md) · [Documentation index](../../docs/README.md)

## Purpose and scope

The Demo owns its policy: world generation, the population and where it spawns, agent decisions (wander, commands, sleep, holding), the showcase scripts, the player's controls, the tuning values and the debug menu's content. The mechanisms come from Kinetra: physics and contacts, `Navigation`, `steer` and reciprocal avoidance (`reciprocal_steer`), passing (`PassingCoordinator`), the spatial grid, chunk residency, the fixed clock, the camera, and the runtime with its overlays.

It is not a collision-free crowd simulation: steering and navigation use conservative envelopes, agents can still touch, and a dense crowd can keep an agent from arriving.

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
| Rally | Forty agents cross between six pillars to a block of slots and back home, the crowd that [flow fields](#flow-fields) serve |

From Maze on every scenario is a **showcase**: a [`Showcase`](include/demo/world/showcase.h) script sends its agents on, so the motion repeats without input, and its agents hold where their travel ends instead of wandering. A script is one of three classes in a `std::variant` ([showcase_scripts.h](include/demo/world/showcase_scripts.h)): `ShuttleScript` (each agent cycles its stops, turning together or alone), `RoamScript` (seeded random points of an area) and `FollowScript` (slots beside lures that travel closed loops). A user's command takes an agent from the script until it holds at that goal; a group that turns together does not wait for it.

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

Demo reads its actions through its own bindings (`demo::bindings()`: the Lab's move, Q and E or Shift with Left and Right to turn, Shift for the click that walks the player) and Kinetra's on-screen controls (`kinetra::ui::TouchControls`, `demo::touch_controls()`). The controls show from the first touch until a key or the mouse is used again; while they show, the statistics line moves from the bottom left to the bottom middle, between them, and the hint strip stays above them. Debug Mode, the debug menu and the inspector stay mouse and keyboard.

The inspector shows the selected agent's state, motion settings, goal, route and steering; LOCKED keeps the camera on it (Ghost wins). `kinetra_demo --scenario doorway --seed N --ticks N --inspect X,Y`, with the coordinates of the inspector's CLI SELECTOR row, writes one JSON record per tick without a window, at the default settings.

The debug menu ([`debug_menu`](include/demo/debug/menu.h), over [`DebugChoices`](include/demo/debug/choices.h), tested without a window) has one section open at a time:

| Section | Rows |
| --- | --- |
| SIMULATION | RUNNING, SINGLE TICK, UPS (120 is real time), FPS, GRAVITY |
| LAYERS | VELOCITY, FORCES (SEEK, AVOIDANCE, SEPARATION, RESULT), AIDS (ENCOUNTER, WANTED, TRAIL, SENSING, ALL BODIES), PATHS, COLLISION SHAPES, ACTIVE AGENTS, HOME RANGE, SHOWCASE |
| MOTION | AVOIDANCE (RECIPROCAL or LEGACY), MAX SPEED, ACCELERATION, RESPONSE, CLEARANCE, then HORIZON and PASSING BIAS, or LOOKAHEAD, SEPARATION and SEP WEIGHT |
| AGENTS | WANDER (STEERING or ROUTE), HOME RANGE, WANDER REACH, WANDER JITTER, CLICK SETS GOAL, PASSING |
| SYSTEMS | SHOWCASE RUNNER, STEER AGENTS, STEER PLAYER, STEP WORLD; all start on |
| Below the rule | ZOOM, GHOST CAMERA, RESET PARAMETERS |

MOTION and AGENTS change the simulation's [`Tuning`](include/demo/world/tuning.h) between ticks, within `tuning_step`. Arrows are a share of MAX SPEED or ACCELERATION and scale with the world ([debug arrows](../../docs/architecture.md#session-ownership-and-frame-flow)). FORCES and AIDS are recorded only while shown, change no motion, and show at once when chosen while paused: the simulation keeps what the last tick's steering read (`SteeringInputs`), and Kinetra's [`RefillDiagnostics`](../../external/Kinetra/src/simulation/README.md#diagnostics-of-a-paused-simulation) with Demo's `ReplaySteering` refills them bit for bit ([screenshot](../../docs/media/demo-aids.png)).

SYSTEMS switches systems of a tick off and on again, a debug function ([switching systems off](../../docs/launcher-overlays.md#switching-systems-off)); while one is off, the session's summary and the `--inspect` trace name it (`systems off: …`), and RESET PARAMETERS switches them all on again. Each with a row may be off because no later system needs its output unguarded: without SHOWCASE RUNNER the script pauses, and `PassingAdapter` forgets the last tick's events itself while PASSING is off; `PrepareTick` takes the last tick's acceleration and turn off the awake agents and the player, so without STEER AGENTS or STEER PLAYER they coast; without STEP WORLD nothing moves. `PrepareTick` (its snapshot) and `NavigateAgents` (the targets per agent, and which agents sleep in the world) have no row, as passing, the steering and physics index what they fill; `PassingAdapter` has none because PASSING is its switch (`demo::tick_systems` in [simulation.h](include/demo/simulation.h)).

## On screen

Everything Demo draws has an explain card: the `?` button at the right of the toolbar turns explain mode on, and resting the pointer on anything for a moment shows what it is, why it behaves so, and what to try. The cards are the blocks in this section, compiled into Demo by Kinetra's [make_cards.py](../../external/Kinetra/tools/README.md#make_cardspy) into [cards.h](src/cards.h); CI fails when the header is stale. After an edit here, regenerate it:

```sh
python3 external/Kinetra/tools/make_cards.py --root . --out labs/demo/src/cards.h \
    --namespace demo --function demo_cards labs/demo/README.md
```

A press on `?` also starts the tour again: one step per layer group but SHOWCASE, which only the showcase scenes draw, each opening the LAYERS section of the debug menu and switching that layer on. A scene without agents, such as Gravity, tours only VELOCITY and COLLISION SHAPES, the layers it has something to show in. The tour starts by itself in Learn's first scene, Gravity, once per run. Its card stands beside the row it outlines, so the rows a step names stay in view. The hint strip at the bottom left shows one thing to try at a time, moving the player first, and goes once it is done or closed; Skip in the tour ends the hints too. Each scene starts a new session, so what the tour and the hints remember lives in a `GuideMemory` ([shared Lab code](../README.md#shared-lab-code)) that the launcher keeps for the run and hands to every Demo session: a skipped tour or a gone hint stays gone in every scene. It is not kept across restarts yet, until saved user data lands (#475). A test runs every scene a few frames and requires that nothing on screen lacks a card (`kinetra_demo_explain_tests`).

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

The debug menu ([Controls](#controls)) has one section open at a time; each row has its own card.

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

## Structure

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

*Takeaway:* ownership runs one way, from the session down; everything names bodies by their stable handle. `Simulation` orders its parts and hands them out only as const views (`bodies()`, `streamer()`, `population()`, `walker()`, `selection()`, `record()`, `passing()`, `showcase()`); every change is one of its commands. Of the tick's systems only `ShowcaseRunner` (the script) and `PassingAdapter` (the plans) keep state. `DebugChoices` is the one store of what the menu chose, and `debug_menu()` builds stateless rows over it. Only `DemoSession` and the renderer need a window ([class split](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-refactor-program#demo)).

`kinetra_demo_logic` holds everything that decides and builds without the runtime; `kinetra_demo_presentation` adds `presentation/`; `kinetra_demo` is `main.cpp`. Headers sit under `include/demo/` by topic, mirrored in `src/`: `world/` (the simulation's parts, agents, showcases, terrain, tuning, the tick), `debug/` (layers, choices, menu, trails), `frame/` (snapshots), `input/` (commands and the window-free key mapping) and `presentation/`; `application.h`, `simulation.h`, `scenario.h` and `zoom.h` at the top.

## How it works

### A frame

The `?` button, the hint strip and the tour's card of last frame keep their presses from the rest (`ui::beside_tour`); the hint strip waits while the settings panel is open. The UI kit's frame uses the camera `render` draws with (`drawn_camera_shift`), so explain mode sees the drawn screen. The settings panel and debug menu take the input first (an open panel pauses through `kinetra::ModalPause`); `DebugChoices::apply` completes the frame's commands with what the menu decided; `Application::advance` then applies toggles and zoom, streams, resolves a click against this frame's camera, streams again, and runs the ticks the clock owes at the UPS rate. Everything that changes the simulation happens before its ticks, in a fixed order. The clock consumes time even while paused, so resuming never replays it.

Drawing blends each body's pose before and after the last tick (`TickSnapshots`, `Application::presented_pose`); a teleported or moved body shows its exact state, and after a pause or a change of UPS the blend starts from the current poses. Last come the UI kit's parts, in its order: `explain_screen` registers every body in view and every overlay with its card, then the `?` button, the hints, the tour and explain mode. They act on the frame's presses at the end of `advance`, and `render` draws them again over everything without the presses. The renderer draws movers in mover order and terrain in loaded order, never in the world's order, which removals shuffle ([drawing between ticks](../../docs/architecture.md#session-ownership-and-frame-flow)).

### Streaming

`Simulation::stream(camera)` runs every frame. Its areas follow the player and the viewport, never the zoom or Ghost, so zooming never wakes distant simulation:

1. **Evict** movers outside the resident area (never the player), after every passing plan ends; `BodyStore::evict` removes them one by one by swap-remove, so the others keep their handles and their order.
2. **Forget** chunks that left, so a revisit populates them afresh; **update** the resident chunks through Kinetra's `ChunkCache`.
3. **Populate** each chunk that reaches the active area for the first time with up to 12 agents, seeded by terrain seed and chunk coordinate, so exploration order does not matter.
4. **Load terrain** if anything changed: a body loaded before keeps its handle, one no longer loaded is removed, a new one appended. Rebuild the navigation over the active area plus a 24-unit margin, and replan every route.
5. **Wake** agents whose body overlaps the active area, and put the rest to sleep.

**A floating origin** (#244's step 9, [#381](https://github.com/SMB-M87/Kinetra-Lab/issues/381)). Before step 1, when the player is more than `Simulation::rebase_chunks` (16) chunks from `Simulation::origin()` on an axis, `stream()` moves the origin to the player's chunk (`Simulation::rebase()`): the movers move by the difference of the two corners, every loaded terrain body becomes its chunk's body in the new frame (`TerrainStreamer::rebase()`), the agents' homes, goals and trips, the player's walk, the selection, the passing plans (`kinetra::PassingCoordinator::translate()`, `kinetra::RouteFollower::translate()`) and the view move with them, and the terrain loads again in step 4. A point near the new origin moves exactly; one nearer the old origin rounds once. The chunks, the preview and the spot kept free at the start stay in world coordinates, which seed the terrain; the streamer and the population convert at that boundary (`TerrainStreamer::local()`), and `Application` moves its camera by the same difference and starts the drawn poses and trails afresh. So far out the simulation still computes in coordinates below a few hundred units.

The world changes only by removal and insertion, so a body keeps its handle for life; only the world's order, which physics visits, moves. Terrain chunks are seeded circles and rotated boxes, the same on every visit; generation keeps the start free but does not guarantee a connected world.

### A tick

`Simulation::update` validates the tuning and runs a `kinetra::Pipeline` over a `TickContext` ([tick.h](include/demo/world/tick.h)), whose type list is the order:

1. `ShowcaseRunner` clears last tick's passing events and advances the script: legs begin, and their plans end, before agents navigate.
2. `PrepareTick` copies the movers into one snapshot: sleeping agents fixed and still, awake ones cooperative. Every mover's steering reads it, so steering order cannot matter.
3. `NavigateAgents` advances each awake agent's navigation to a target and sets its body's sleep flag in the world from its activity.
4. `PassingAdapter` (with PASSING on) replaces the targets of agents in a passing plan.
5. `SteerAgents` turns each target into an acceleration with `local_acceleration`, under the avoidance model, and records forces and aids when asked.
6. `SteerPlayer`: keys drive the player and cancel a walk; a walk follows its route and steers around movers with `steer`.
7. `StepWorld`: `World::step` integrates and resolves contacts; a sleeping body stays bit for bit as it fell asleep.

Agents treat the player and props as non-cooperative and take the whole avoidance. An agent on a route avoids only movers, since the route keeps its own terrain clearance; when avoidance has pushed it so far off the route that terrain blocks a circle of its bounding radius plus the clearance swept straight to its next waypoint, `NavigateAgents` plans its route again from where it stands, at most every `Agent::off_route_replan_seconds` (a quarter second) after the trip's last plan. A steering wanderer also avoids terrain, which reciprocal avoidance meets as turned boxes (Kinetra's `MixedPairs::shapes`), so the space beside a wall stays free. `AVOID LIMIT` counts agents whose avoidance could not meet every constraint.

**Passing.** With PASSING on (off by default), Kinetra's [`PassingCoordinator`](../../external/Kinetra/docs/engine/navigation.md#predictive-passing) gets the snapshot's movers by mover index. Only agents on commanded travel are free: a wanderer's leg is too short and random to agree on lanes. Lanes are checked against the terrain with a box sweep; an agent whose plan ends replans. Every change of mover indices (eviction, `arrange`, `place_agents`, PASSING off) first ends every plan. With PASSING off a tick computes exactly what it did before.

**Rules in seconds** (#244, S5). The rules that once counted in ticks keep their values at 120 ticks per second, the reference tick of 1/120 s (`reference_tick_seconds`), at every tick rate: the passing lane guard samples another mover's path every 4 reference ticks, rounded to whole ticks of the run; a passing plan's progress is a share of one reference tick's travel at the top speed; reciprocal avoidance asks an overlapping pair to come apart within one reference tick (`AvoidanceSettings::overlap_horizon`); a steering wanderer's angle drifts by one draw per reference tick of time; and a follow script (Fleet, Swarm) commands its agents every quarter second, keeping the remainder. Every rounding guard of Kinetra's steering, avoidance and contacts is relative to the magnitudes it compares (`kinetra::ToleranceMode::relative`, D7), so none is scaled with `length_scale`. Demo itself runs at 120 ticks per second; another rate is a bench variant's `ticksPerSecond` ([convergence](#convergence)).

**Geometry switches** (#245, [design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-geometry-guarantee#plan-in-pull-requests)). `MotionTuning::geometry` ([tuning.h](include/demo/world/tuning.h)) holds one switch per step of #245's plan, each off by default, so that a run without them is the run before them bit for bit; only a bench variant's `geometry` object sets them ([the guarantee](#the-guarantee)). `PrepareTick` applies them: `exact_predicates` gives reciprocal avoidance exact signs (`kinetra::Predicates::exact`), `rotational_sweep` lets the world sweep turning boxes and polygons (`kinetra::RotationalSweep::on`), and `guaranteed_avoidance` turns on Kinetra's guaranteed avoidance (`kinetra::AvoidanceGuarantee::hard`) under reciprocal avoidance. With it, awake agents cooperate as circles of their bounding radius, which turning leaves as they are; the player, the props and sleeping agents are noncooperative, the sleeping ones at rest; every agent avoids terrain too, since a contact with a wall would change its velocity in the world's step, outside the guarantee, an agent on a route through the hard constraints alone (`kinetra::AvoidanceAgent::hard_only`), since its route keeps it clear and ORCA planes would trade its progress for a wall it passes; the guarantee computes with the world's own step (`kinetra::StepDisplacement::world_step`); and the neighbor and terrain ranges cover every mover and wall that the agent's `kinetra::guarantee_bounds()` can meet (`TickSnapshot::guarantee_reach`).

**Arrival after the move.** Every awake agent arrives at the end of `StepWorld`, at the state the step left (`Agent::arrive()`), before the `ShowcaseRunner` of the next tick can give its next command (D3's phases).

### Agent lifecycle

The three activities are the states of `Agent::Activity`, a `kinetra::StateMachine<Wandering, Travelling, Holding>`; each state holds the data of one visit.

| From | To | When |
| --- | --- | --- |
| Wandering, Holding | Travelling | `retarget()`: a click, CLICK SETS GOAL or a showcase leg; 20 active seconds at most |
| Travelling | Wandering | Within 0.6 units of the goal, or the 20 seconds passed |
| Travelling, Wandering | Holding | The travel ends for an agent that holds on arrival, or a showcase starts (`hold_on_arrival()`) |

Sleep is no state: it drops a trip's route and keeps activity, goal and timers, and the agent replans on waking.

| Decision | Demo policy |
| --- | --- |
| Wander by steering (default) | No route: aim at a point WANDER REACH ahead whose angle drifts by seeded jitter, blending toward home beyond 60 % of the range; a stalled wanderer turns on the spot to leave a pocket |
| Wander by route | Seeded headings with bounded turns, short reachable goals 4–8 units away, legs of 0.8–1.6 s |
| Commanded travel | Always a planned route, since the goal can lie behind obstacles; an occupied click goes to the nearest free node |
| Replan | Every two seconds and after terrain changes; a replan without a route drops the route and keeps the goal |

Navigation is Kinetra's [planner](../../external/Kinetra/docs/engine/navigation.md) with one-unit spacing and a conservative 0.85-unit envelope; outward recovery lets a body pushed into the margin leave it.

## Invariants and contracts

- **Its look is its theme.** Demo's look is Calm itself (`demo::theme()` in [theme.h](include/demo/presentation/theme.h)), the neutral one among the labs. The session hands it to the Runtime at the start of every render (`kinetra_lab::apply_accessibility()`), so Kinetra's overlays follow it wherever the lab starts, and the launcher's registration passes it for the lab's row. Chrome reads `Runtime::theme()`, never a literal color; the world's own colors stay the lab's ([#482](https://github.com/SMB-M87/Kinetra-Lab/issues/482)).
- **Determinism.** A seed fixes terrain, the population and every agent's random sequence; the same seed, viewport and commands repeat exactly. The characterization lines hold on Linux and Windows because the logic takes `sin`, `cos`, `exp`, `atan2` and `asin` from Kinetra's `math.h` and no length from `std::hypot` ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-golden-tests-on-windows#problem)).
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

- **A tunable value.** Add it to `MotionTuning` or `WanderTuning` with today's literal as default, check it in `validate`, give it a `tuning_step` and a row in [src/debug/menu.cpp](src/debug/menu.cpp), with its card: a card block in [On screen](#on-screen), the row's label and card id in that section's table of `menu.cpp` (`motion_cards`, `agent_cards`), and `make_cards.py` run again (the command is in On screen). The characterization lines stay unchanged.
- **A step in a tick.** A system with `run(TickContext &)` at its place in the `TickPipeline`, and its entry in `tick_systems` (a row, or `false` when a later system needs its output unguarded); hand-offs in the context, state as members. The characterization shows any change of order.
- **A debug layer.** A `Layer` value (and `parent_layer` for a part), a color, a row in `layer_rows`, its drawing, its card (a block in [On screen](#on-screen), an entry in `layer_cards`, and `make_cards.py` run again); what the simulation must record for it, derived in `DebugChoices::apply`. `debug_menu_tests.cpp` checks the rows.
- **A showcase script.** A class with `agent_count` and `update(dt, agents, legs)`, starting legs only through `ShowcaseLegs::send`, as an alternative of `Showcase::Script`; test it alone in `showcase_tests.cpp`.
- **An agent activity.** A state type in `Agent::Activity`, entered with `activity_.change<State>(*this)`, saying what `wandering()` and `holding()` report.
- **A test with exact geometry.** `arrange` the movers and obstacles instead of relying on seeded terrain; `place_agents` and `command_agent` set up agents (`terrain_tests.cpp`, `passing_tests.cpp`).
- **A behavior change.** Print the new characterization lines with `KINETRA_PRINT_GOLDEN=1`, copy them into `crowd_characterization_tests.cpp` and `scene_characterization_tests.cpp`, record [standard.recording.csv](experiments/standard.recording.csv) anew from `recording.csv` of the standard experiment ([experiments](#experiments)), and explain why. A refactor leaves every line as it is; a changed fingerprint behind unchanged counts means changed arithmetic or order.
- **Pitfalls.** Reordering floating-point operations or the world's calls (`add_mover`, `insert_terrain`, `evict`, `remove_terrain`) changes the lines even when it looks equivalent. A reference into the world is valid until the next `stream`, an index until the next removal: hold a handle.

## Tests

All suites but the graphics one run without a window and share [demo/testing/scenes.h](tests/include/demo/testing/scenes.h) (target `kinetra_demo_testing`), so a class split changes the helpers, not the cases.

| Source | CTest suite | Coverage |
| --- | --- | --- |
| [crowd_characterization_tests.cpp](tests/crowd_characterization_tests.cpp) | `kinetra_demo_crowd_characterization` | Dense idle and streamed crowds in both wander modes, pinned to recorded lines with crowd invariants every frame |
| [scene_characterization_tests.cpp](tests/scene_characterization_tests.cpp) | `kinetra_demo_characterization` | Every authored scenario, legacy steering with every force and aid, PASSING, and the player's routes, each 2400 frames pinned to a fingerprint of the whole state plus counts of what it exercised; the SYSTEMS rows: each system off alone, every row clicked twice, PASSING off equal to its system off |
| [crowd_stability_tests.cpp](tests/crowd_stability_tests.cpp) | `kinetra_demo_crowd` (label `soak`) | 60-second dense crowds and 100,000-tick runs: finite motion, the swept-event budget, the population kept |
| [terrain_tests.cpp](tests/terrain_tests.cpp) | `kinetra_demo_terrain` | Streaming, population, sleep and wake, holding, both wander modes, home range, commands, detours, arrival, the player's walk, Ghost isolation, the local origin of an arrangement and Terrain's floating origin, replanning off a route |
| [application_tests.cpp](tests/application_tests.cpp), [debug_menu_tests.cpp](tests/debug_menu_tests.cpp), [scenario_tests.cpp](tests/scenario_tests.cpp), [showcase_tests.cpp](tests/showcase_tests.cpp), [world_classes_tests.cpp](tests/world_classes_tests.cpp) | `kinetra_demo` | The frame, pause, UPS and input; tuning; forces and aids, also refilled while paused; snapshots and trails; the menu's rows and that every one of them has a card; the scenarios; each showcase script and every showcase for 40 s; each part of the simulation on its own, and the rules in seconds at 60 to 480 ticks per second (passing's sample and progress, the overlap horizon, the wander drift, a follow script's commands) |
| [passing_tests.cpp](tests/passing_tests.cpp) | `kinetra_demo_passing` | Plans ending on a new goal, PASSING off and `place_agents`; four pressure situations under both models, asserting outcomes |
| [metamorphic_tests.cpp](tests/metamorphic_tests.cpp) | `kinetra_demo_metamorphic` | Metamorphic relations (#243, steps 10 and 11): a scene scaled by a power of two runs bit for bit scaled; arranged scenes (head-on, a column, a crossing, a doorway) turned about the arena's center, moved by whole chunks and with their agents added in reverse order give each agent's arrival within 6 ticks, the same passing plans, no deep overlap and the closest approach within 0.02 units, under both models; with the local origin (#244, step 9) a move by whole chunks, 1,024 and −3,000 included, bit for bit, and a Terrain run 1,024 chunks out that rebased on its way as one that did not; the relations that fail are `finding:` cases marked `should_fail` ([relations](#metamorphic-relations)) |
| [explain_tests.cpp](tests/explain_tests.cpp) | `kinetra_demo_explain` | Every scene, with explain mode on, the debug menu shown, an agent inspected and the settings panel open, shows nothing without a card ([On screen](#on-screen)); the tour starts by itself only in Gravity, once per run, and a gone hint stays gone in the run's next session, and the move hint goes once the keys move the player, not on a click the debug menu takes; Skip ends the hints and the tour for the rest of the run, also after `?` in another scene; in a scene without agents the tour skips the layers only agents draw; the touch controls have cards and a finger makes the device touch |
| [presentation_tests.cpp](tests/presentation_tests.cpp) | `kinetra_demo_graphics` (label `graphics`) | The inspector, the length and layering of arrows and routes, the aids, play by touch (the controls, the statistics line between them) |
| [bench_adapter_tests.cpp](tests/bench_adapter_tests.cpp) | `kinetra_demo_bench_adapter` | The experiments' adapter: scenarios, variants and their faults, the geometry switches off by default and each on alone, the guarantee experiment's gates, the tick rate and its ticks and seconds, the rules in seconds at 120 ticks per second equal to the rules per tick bit for bit, a run without offsets equal to the `Application`'s, the start offsets, runs equal on one thread and on four, legs and formation, the event log, `runs.csv` and the statistics, the comparison's metrics read from a line of `runs.csv` with the objective's tiers and margins; a variant against itself equivalent on every tier, and legacy steering against reciprocal avoidance decided, through Kinetra's paired statistics ([experiments](#experiments)) |
| [bench_smoke.cmake](tests/bench_smoke.cmake) | `kinetra_demo_bench_smoke` | The smoke experiment through `kinetra_bench` on two threads and on one, equal by runs and event logs; the comparison smoke experiment, the copy *equivalent* and legacy steering *worse* on tier 2, and two outputs of it *equivalent* by `compare`; the convergence smoke experiment, an A/A at 240 ticks per second, *equivalent* on every gate |
| [CMakeLists.txt](CMakeLists.txt) | `kinetra_demo_arguments`, `kinetra_smoke:demo` | Invalid `--frames`; a 120-frame start and exit |

```sh
cmake --preset release
cmake --build --preset release --target kinetra_demo_tests kinetra_demo_terrain_tests kinetra_demo_crowd_tests kinetra_demo_crowd_characterization_tests kinetra_demo_characterization_tests kinetra_demo_passing_tests kinetra_demo_metamorphic_tests
ctest --test-dir build-release -R '^kinetra_demo' -LE soak
cmake --workflow --preset graphics   # adds kinetra_demo_graphics
```

The contact response of whole bodies is tested in Kinetra (`kinetra_contact_response_tests`). Desktop feel and performance need manual checks.

### Metamorphic relations

A metamorphic relation transforms a scene and states what the run must then give ([design, D13](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#metamorphic-tests)). `metamorphic_tests.cpp` arranges scenes as the passing suite does, in the authored arena with PASSING on, and runs each as authored and transformed: turned by quarter turns about the arena's center (the frame turns with it, 28 units wide and 44 high), moved by one and two chunks (32 units each), or with the agents added in reverse order, which reverses their order in the world.

| Relation | Holds | Fails (a `finding:` case) |
| --- | --- | --- |
| Quarter, half and three quarter turns | Every scene under reciprocal avoidance, and head-on, column and crossing under legacy steering, within 0.003 units of the turned path | The doorway under legacy steering: arrivals up to 425 ticks apart and other passing plans |
| Move by whole chunks: one and two, 1,024 and −3,000 | Every scene bit for bit, the legacy doorway too, as long as the world's floats hold the layout exactly | |
| Reverse order | Every scene but the legacy doorway | The legacy doorway: an arrival 8 ticks off |

**The local origin** (#244's step 9, [#381](https://github.com/SMB-M87/Kinetra-Lab/issues/381)): `arrange()` takes its layout in world coordinates and simulates it relative to `Simulation::origin()`, the corner of the terrain chunk that holds the center of its navigation area. When the world's floats hold a layout moved by whole chunks exactly, subtracting its chunk's corner gives back the unmoved layout's coordinates without rounding, so its run is the unmoved run bit for bit, wherever it lies (the doorway's rows at 1.8 units do not once moved along y, so the suite moves it along x). Before it, scenes 32,768 units out arrived 6 to 112 ticks late, as floats stepped by 1/256 of a unit there, more than the contact slop.

In Terrain a moved run is another run, since its chunks seed its terrain. The suite takes the player 1,024 chunks out at once and by way of two stops where the origin moves (600 units east, then 625 chunks the other way): once there, both runs hold the same terrain and agents in the same simulation coordinates and run bit for bit alike, every coordinate below 512 units.

A turn by quarters only swaps and negates coordinates, which floating point does exactly, and every scene but the legacy doorway keeps to its turned path within 0.003 units; the doorway's six agents jostle under legacy steering, so its run amplifies any change in the order of the world's work. Long runs of the relations, the showcases turned, are not in the harness yet: the adapter would have to rebuild a showcase's script from its stops, and Demo has no metrics type for a verdict.

**Power-of-two scaling** is exact (#243, step 10, [D13](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#d13-which-metamorphic-relations-are-exact-gates)): `Simulation`'s `length_scale` multiplies every length and speed of the simulation itself (the world's cell, contact slop and bounce speed, the navigation's resolution and radius, the arrival distances, the route lookahead, the passing geometry, the steering's slow and stop radii, travel speed, the neighbor range), and an arranged scene with its bodies, goals, area and tuning multiplied by 2^k, the scale with them, gives every position, velocity and acceleration times 2^k and every angle, turn and passing event unchanged, bit for bit. The suite runs every scene under both models, with discs and with discs, boxes and pentagons, and the doorway with route wander, at 2^-2, 2^3 and 2^10, and finds no constant that does not scale. The rounding guards are not scaled: Kinetra derives each from the magnitudes it compares (#244, D7). The authored layouts and the generated terrain are not scaled.

### Experiments

Seeded runs are experiments of the harness, [kinetra_bench](../../tools/bench/README.md), through Demo's adapter ([bench_adapter.h](tests/include/demo/testing/bench_adapter.h), target `kinetra_demo_bench_adapter`): Demo's first benchmark. A run is a `Simulation` driven as `Application::advance` drives it without input (the camera follows, the world streams, one tick per frame), with the camera of a new 1280 by 800 session, the default settings but the variant's, and an observer that reads the simulation after every tick; a case checks that it gives the `Application`'s motion bit for bit. It measures [Demo's objective](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#demo), tier by tier: no deep overlap and no exhausted sweep budget, then less contact, then more legs per minute, then less waiting; and in Fleet and Swarm the formation error, which decides nothing ([comparison](#the-comparison)).

| In an experiment | For Demo |
| --- | --- |
| Scenario | A showcase by its `--scenario` name (`maze`, `doorway`, `corridor`, `crossing`, `circle`, `bottleneck`, `chaos`, `fleet`, `swarm`, `rally`), or `terrain-N`: Terrain with N initial agents (0 to 300). Gravity has no agents and is no scenario |
| Variant | The agents' motion: `{}` for the defaults, `"avoidance": "legacy"` for legacy steering instead of reciprocal avoidance, `"passing": true`, `"wander": "route"`; `"ticksPerSecond": N`, the tick rate, a whole number from 60 to 480 (120 by default, Demo's own); `"geometry": {...}`, #245's switches, each `true` or `false` and off by default: `exactPredicates`, `rotationalSweep`, `guaranteedAvoidance` ([a tick](#a-tick)); `"paths": {...}`, #247's switches, off by default: `pathSmoothing`, a method of `kinetra::PathSmoothing` by name (`"none"`, `"shortcut"`, `"funnel"`, `"catmull_rom"`, `"funnel_catmull_rom"`, `"chaikin"`, `"fillet"`), and `pathFollowing`, `"visible"` or `"pursuit"` ([paths](#paths)); `flowFields`, `true` or `false`, with `flowFieldAgents` (2 or more, 2 by default) and `flowFieldRadius` (units, 4 by default) ([flow fields](#flow-fields)); `slotAssignment`, `true` or `false` ([formation slots](#formation-slots)); `"motion": {...}`, `MotionTuning`'s avoidance values, each at its default unless set: `responseTime`, `lookahead`, `clearance`, `separationRadius`, `separationWeight`, `horizon` and `passingBias` ([tuning](#tuning)) |
| Seed | Chaos's roaming points and Terrain's world and crowd, as in Demo, and each showcase agent's start offset; seed 0 runs the authored scene |
| `seconds` | Simulated time at the variant's ticks per second, rounded up to a whole tick |
| `runs.csv` | `agents` at the end; `awake_agent_s`; `deep_overlaps`, pair-ticks in which two moving bodies (agents, the player, props) overlap by more than 0.01 units, and `deepest_overlap`; `sweep_exhausted`, ticks after which the world's swept-event budget was exhausted; `contact_pair_s`, pair-seconds in which two moving bodies touch (`kinetra::collide()`, through Kinetra's broad phase), and `contact_episodes`, the times a pair of them, by handle, begins to touch, split into `agent_contact_episodes` (two agents), `player_contact_episodes` (the player with any of them) and `prop_contact_episodes` (a prop with an agent or a prop); `legs` that arrived and `legs_timed_out` after their 20 seconds, and `legs_per_min`; `formation_error`, the mean distance of a Fleet or Swarm agent from its slot (zero elsewhere); `waiting_agent_s`, waiting by displacement; `avoidance_limited_agent_s`; `fingerprint`, every moving body's position and velocity after every tick; and how the agents' paths look ([paths](#paths)): `turning_per_unit`, `peak_curvature`, `path_length_ratio` over `measured_legs`, and `smoothing_fallbacks`; `route_plans_per_min`, routes planned per simulated minute by the agents and the player, and `field_builds`, flow fields built ([flow fields](#flow-fields)); `slot_error`, the mean distance of a Fleet or Swarm agent from where its slot is now, without the half second `formation_error`'s point leads by (zero elsewhere, [formation slots](#formation-slots)) |
| Output | The mean of each statistic per variant and scenario over its seeds, one column per scenario; `statistics.csv` with `--output` |
| Event log | `events/VARIANT/SCENARIO-SEED.csv`, a line per counted event: `tick,agent,event,detail`, where `event` is `arrive`, `timeout`, `deep_overlap` (no agent; `detail` the two mover indices and the depth) or `sweep_exhausted` (no agent) |

Waiting is Kinetra's `ProgressWindows` with windows of 0.1 simulated seconds and 0.01 units: an awake agent that does not hold and moves at most 0.01 units in a window waits for it, 2.5 % of its top speed, as i4sim's 10 mm/s is of 400 mm/s. A travelling agent's destination is its goal; a wanderer's is its home, since the point it aims at moves every tick, so a wanderer waits when it stands still.

| Experiment | Runs | What for |
| --- | --- | --- |
| [standard.json](experiments/standard.json) | Every showcase and `terrain-48` (the default crowd), 30 seeds of 60 s, reciprocal avoidance | Demo's benchmark; [standard.recording.csv](experiments/standard.recording.csv) is the refactor's check, recorded on Linux with GCC |
| [avoidance.json](experiments/avoidance.json) | The same, reciprocal avoidance and legacy steering, with reciprocal avoidance as the `baseline` | The two avoidance models compared: legacy steering is *worse*, on tier 2 |
| [smoke.json](experiments/smoke.json) | Corridor, Chaos, Fleet and `terrain-24`, 2 seeds of 2 s, both models | `kinetra_demo_bench_smoke`: run on two threads and on one, equal |
| [comparison-smoke.json](experiments/comparison-smoke.json) | Bottleneck, 10 seeds of 10 s: reciprocal avoidance as the `baseline`, a copy of it and legacy steering | `kinetra_demo_bench_smoke`: the copy *equivalent*, legacy steering *worse* on tier 2, and two outputs of it equivalent by `compare` |
| [convergence.json](experiments/convergence.json) | Every showcase and `terrain-48`, 30 seeds of 60 s, reciprocal avoidance at 60, 120 and 240 ticks per second against 480 as the `baseline`, under three `gates` | Demo's convergence check ([#244](https://github.com/SMB-M87/Kinetra-Lab/issues/244), D9; [convergence](#convergence)) |
| [guarantee-mutation.json](experiments/guarantee-mutation.json), [guarantee-mutation-smoke.json](experiments/guarantee-mutation-smoke.json) | Every scenario of `guarantee.json` but Swarm, 30 seeds of 60 s, and Bottleneck with two seeds: reciprocal avoidance as the `baseline`, with the guarantee, and with each of two faults in it, under its contact gate | #245's mutation check ([the guarantee](#the-guarantee)): the guarantee passes, each fault fails; the smoke is `kinetra_bench_guarantee_mutation:demo` |
| [guarantee.json](experiments/guarantee.json) | Every showcase and `terrain-48`, 30 seeds of 60 s, reciprocal avoidance with the guarantee against without as the `baseline`, under two `gates` | #245's acceptance for Demo ([the guarantee](#the-guarantee)): no contact episode between two agents in any run, legs per minute *not worse* within 1 % |
| [paths.json](experiments/paths.json) | Every showcase and `terrain-24`, 30 seeds of 60 s, today's routes (`grid`, the `baseline`) against `smoothed`, Demo's choice (`funnel_catmull_rom` with pursuit), under six `gates` | #247's acceptance for Demo ([paths](#paths)) |
| [flow-fields-rally.json](experiments/flow-fields-rally.json), [flow-fields-bottleneck.json](experiments/flow-fields-bottleneck.json) | Rally or Bottleneck, 30 seeds of 60 s, each agent's own route (`routes`, the `baseline`) against `fields`, under three `gates` each | #247's acceptance of flow fields ([flow fields](#flow-fields)) |
| [formation-slots.json](experiments/formation-slots.json) | Fleet and Swarm, 30 seeds of 60 s, each agent's own slot with its legs (`fixed`, the `baseline`) against `assigned`, under three `gates` | #247's acceptance of slot assignment ([formation slots](#formation-slots)) |
| [motion-tuning.json](experiments/motion-tuning.json), with [tuning/motion.json](experiments/tuning/motion.json) | Every showcase and `terrain-48` on the held-out seeds 101–130, today's `MotionTuning` (`reciprocal`, the `baseline`) against `tuned`, the values `kinetra_bench tune` found, under three `gates` | #248's tuning acceptance for Demo ([tuning](#tuning)) |
| [paths-methods.json](experiments/paths-methods.json) | The same scenarios and seeds, today's routes as the `baseline` against every smoothing method, each with Demo's visible route target and with pure pursuit, by Demo's objective | Every method reported ([paths](#paths)) |
| [convergence-smoke.json](experiments/convergence-smoke.json) | Bottleneck, 10 seeds of 10 s, 240 ticks per second with the rules in seconds against an equal copy | `kinetra_demo_bench_smoke`: an A/A at another tick rate passes every gate |

```sh
cmake --build --preset release --target kinetra_bench
./build-release/kinetra_bench run labs/demo/experiments/standard.json --output /tmp/demo-refactor --events \
    --recorded labs/demo/experiments/standard.recording.csv   # must end with "Every run equals the recording"
```

**Start offsets.** Of the showcases only Chaos draws from the seed (its roaming points); the others hold their agents on arrival from the start and draw nothing, so every seed would run them alike. The adapter therefore moves each showcase agent, before the first tick, from its authored start by at most `start_offset` (0.1 world units) in a direction and by a distance drawn from the seed with Kinetra's random functions; a draw that would make the agent touch a body it did not touch, or overlap one deeper, is drawn again, and after eight draws the agent keeps its start. The benchmark so measures a family of runs near each authored scene, not the scene itself. Seed 0 keeps every authored start, and Terrain, whose world and crowd the seed makes, is never moved.

Not covered: the player's input and clicks, the debug menu's tuning, and a crowd that streams while the player walks.

#### Convergence

Demo's convergence check ([#244](https://github.com/SMB-M87/Kinetra-Lab/issues/244), D9; [several gates](../../tools/bench/README.md#several-gates-the-convergence-check)) runs [convergence.json](experiments/convergence.json): every showcase and `terrain-48`, 30 seeds of 60 s, reciprocal avoidance at 60, 120 and 240 ticks per second against 480. A tick rate converges when every gate is *equivalent*: tier 1, no deep overlap or exhausted sweep, without a margin; contact episodes within 20 %; legs per minute within 1 %. Contact is gated in episodes, not pair-seconds: almost every contact between moving bodies is a touch of one tick at the contact slop's depth (about 0.001 units), and their number is level from 60 to 480 ticks per second, so pair-seconds in contact shrink with the tick by the measure alone (Terrain, 10 seeds: 29 to 33 episodes at every rate, 26 to 32 of them one tick long, 0.14 against 0.013 pair-seconds per run at 60 and 480). For the same reason the objective's tier 2 counts contact episodes since 2026-12-04 ([the comparison](#the-comparison)); pair-seconds in contact stay a descriptive column.

Measured on 2026-12-04 after #244's last step (Linux, GCC, Release, 1,200 runs):

| Ticks per second | Tier 1 | Contact episodes (gate, 20 %) | Legs per minute (gate, 1 %) | Waiting (reported) | Verdict |
| --- | --- | --- | --- | --- | --- |
| 60 | 0 against 0 | −23.6 % [−33.6, −13.4], inconclusive | +0.5 % [−0.3, +1.4], inconclusive | +44.8 % [+19.1, +68.7] | **inconclusive** |
| 120 | 0 against 0 | −15.6 % [−25.5, −6.0], inconclusive | −0.2 % [−0.9, +0.6], equivalent | +13.7 % [−13.2, +40.3] | **inconclusive** |
| 240 | 0 against 0 | −8.5 % [−17.7, +0.9], equivalent | −0.2 % [−0.9, +0.6], equivalent | +1.5 % [−20.1, +17.4] | **equivalent** |

At 120 the contact gate is inconclusive by Maze, Bottleneck and Chaos, with one or two episodes a run; on 100 other seeds (101–200) 120 is *equivalent* to 480 on every gate, contact −0.3 % [−5.0, +4.5]. What still differs, each with its replay (`kinetra_bench run labs/demo/experiments/convergence.json --variant V --scenario S --seed N --events`):

- **Doorway** completes the rounds of 480 at every rate (41.97 against 42 legs at 60). Avoidance pushes an agent off its route before the door at 60; it plans again from where it stands instead of steering into the frame ([a tick](#a-tick)). Letting every route agent avoid terrain locally was measured and rejected: it slowed every rate to 36 legs.
- **Fleet and Swarm's legs** are a formation's arrivals between two commands a quarter second apart, a race against the next command decided by milliseconds: Fleet +1.2 % at 120 in every seed, +4.2 % at 60, from semi-implicit Euler's lead of about half a tick under acceleration (a leg takes 0.1857, 0.1874, 0.1878 and 0.1885 s on average at 60, 120, 240 and 480); Swarm −3.9 % [−7.7, −0.3] at 120. Pooled over the nine scenarios with legs they cancel.
- **Contact episodes fall at coarse ticks** in Maze, Bottleneck and Chaos (−33 % to −54 % at 60), probably because the observer reads the bodies after each tick only, and a touch that begins and ends between two readings is not seen.

The contact gate stays two-sided, *equivalent* within 20 %, and does not take i4sim's one-sided [*not worse*](../../tools/bench/README.md#a-one-sided-gate-not-worse) (checked on 2026-12-04 against the user's rule for i4sim's tier 1): it already has a margin, so it passes while both tick rates touch, and fewer episodes at a coarse tick are the touches it steps over, as above, not a gain, which a one-sided gate would pass unseen. Tier 1 is zero at every tick rate, so without a margin it passes as [0, 0].

#### Paths

[#247](https://github.com/SMB-M87/Kinetra-Lab/issues/247) smooths the routes agents follow; its [acceptance](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-paths-smoothing#acceptance) is measured by [paths.json](experiments/paths.json) with three columns per run, from `kinetra_lab::testing::PathMeasure` in Lab's shared test helpers ([path_measure.h](../shared/tests/include/kinetra_lab/testing/path_measure.h)), which observes and changes nothing:

- **`turning_per_unit`**: the absolute changes of each agent's velocity heading, summed, over the distance it travels, in radians per world unit, over the agent-ticks of agents that follow a route (their trip had waypoints left before the tick) with the velocity above a tenth of the top speed before and after the tick. A move of the simulation's origin is added back to the displacement. Measured on routes alone, settled with the user on 2026-12-04: an agent that wanders by steering, holds or has no route turns for reasons a path does not change, so Terrain, whose agents wander by steering, has none.
- **`peak_curvature`**: the 95th percentile, by nearest rank, of a tick's heading change over its displacement, over the same ticks.
- **`path_length_ratio`**: the distance travelled on the commanded legs that ended by arrival, over the straight lines from where each began to where it ended (`measured_legs`); zero without one, as in Terrain. A leg that timed out, or whose goal the script replaced before arrival, is not measured.
- **`smoothing_fallbacks`**: spans of a smoothed route that failed the clearance test and fell back to the route's segment (`Simulation::smoothing_fallbacks()`).

Turning and peak curvature pool by log ratio over the scenarios with routes, each weighing the same, with a thousandth of a radian per unit as continuity. The experiment gates them [*better*](../../tools/bench/README.md#a-gate-toward-a-gain-better): turning beyond 5 %, peak curvature beyond 10 % (settled with the user on 2026-12-04: turning falls only where a route decides it, so the design's 10 % for it is out of reach pooled over the scenarios, as the tables below show); path length and legs per minute *not worse* within 1 %; tier 1 *not worse* within one per run; contact episodes *not worse* within the larger of one per run and 5 %.

**Smoothing (step 5).** A trip's planner, `route_planner()` of a `RoutePlanning` ([route.h](include/demo/world/route.h)), smooths `Navigation::path()` by `kinetra::smooth_path()` with the variant's method, over the corridor of the navigation's grid points (`TerrainStreamer::corridor_grid()`), samples half a resolution apart, a fillet of the turn radius of the top speed and acceleration, and the navigation's own clearance test. A start inside an obstacle's clearance envelope keeps the outward departure `Navigation::path()` plans, and smoothing starts where it ends: a spline through the departure's kink otherwise bowed a whole leg, and in Corridor held agents against the wall, where they could not give way. Every commanded trip, every route wander leg and the player's walk plan through it. `pathFollowing: "pursuit"` steers by `kinetra::pursuit_target()` with the same look-ahead of 2 units instead of `route_target()`. Demo's choice, settled with the user on 2026-12-04, is `funnel_catmull_rom` with pursuit; the method `none`, the default until step 13, plans as before, bit for bit.

[paths.json](experiments/paths.json), today's routes against Demo's choice, measured on 2026-12-04 (Linux, GCC, Release, 30 seeds of 60 s): every gate passes.

| Gate | Change, 95 % interval | Verdict |
| --- | --- | --- |
| Turning per unit on routes, *better* beyond 5 % | −8.7 % [−9.3, −8.2] | *better* |
| Peak curvature on routes, *better* beyond 10 % | −12.4 % [−13.1, −11.7] | *better* |
| Path length per leg | −0.9 % [−1.0, −0.8] | *not worse* |
| Tier 1 | 0 against 0 | *not worse* |
| Contact episodes | −6.8 % [−17.4, +3.3] | *not worse* |
| Legs per minute | +6.5 % [+5.9, +7.0] | *not worse* |

Waiting by displacement falls 76 %. Per scenario, today's routes → Demo's choice, the means over the seeds:

| Scenario | Turning (rad per unit) | Peak curvature (rad per unit) | Path length per leg | Contact episodes, interval of the difference | Legs per minute |
| --- | --- | --- | --- | --- | --- |
| Maze | 0.297 → 0.240 | 1.264 → 0.802 | 1.549 → 1.511 | 0.90 → 1.33 [−0.13, +0.97] | 22.5 → 24.0 |
| Doorway | 0.056 → 0.048 | 0.317 → 0.190 | 1.012 → 1.007 | 0 → 0 | 42.0 → 42.0 |
| Corridor | 0.033 → 0.028 | 0.095 → 0.122 | 1.004 → 1.002 | 0 → 0 | 48.0 → 60.0 |
| Crossing | 0.009 → 0.009 | 0.027 → 0.027 | 1.001 → 1.001 | 0 → 0 | 66.0 → 66.0 |
| Circle | 0.060 → 0.060 | 0.340 → 0.340 | 1.044 → 1.044 | 0 → 0 | 96.0 → 96.0 |
| Bottleneck | 0.159 → 0.107 | 1.194 → 0.729 | 1.092 → 1.047 | 8.07 → 5.13 [−4.23, −1.53] | 68.0 → 79.9 |
| Chaos | 0.139 → 0.148 | 1.129 → 1.165 | 1.075 → 1.077 | 1.43 → 1.63 [−0.43, +0.80] | 433.8 → 434.2 |
| Fleet | 0.419 → 0.424 | 1.912 → 1.877 | 1.004 → 1.004 | 0 → 0 | 2021.1 → 2065.1 |
| Swarm | 0.250 → 0.261 | 1.036 → 1.038 | 1.001 → 1.001 | 8.40 → 9.23 [−0.80, +2.27] | 3177.8 → 3491.5 |
| Terrain, 24 agents | no routes | no routes | no legs | 2.67 → 2.67 | no legs |

Turning falls where the route decides it, in Maze, Doorway, Corridor and Bottleneck; Crossing and Circle plan straight routes, and in Fleet, Swarm and Chaos agents turn on their routes by avoidance and by their scripts' quarter-second legs, so the pooled gain stays below the design's 10 %, and the gate asks 5 %. No scenario has more contact episodes beyond its interval; Maze, Chaos and Swarm have more on average, within it.

Every method, each with Demo's visible route target and with pure pursuit, by [paths-methods.json](experiments/paths-methods.json) (2026-12-04, 3,900 runs, 400 s), against today's routes, pooled; the last column names the scenarios whose contact episodes rise beyond their interval:

| Method | Turning | Peak curvature | Path length | Contact episodes | Legs per minute | Fallbacks per run | More contact |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `shortcut` | 0.0 % | 0.0 % | 0.0 % | 0.0 % | 0.0 % | 0 | — |
| `funnel` | +1.0 % [+0.4, +1.7] | +1.7 % [+0.8, +2.7] | 0.0 % | +4.8 % [−7.5, +16.6] | −5.1 % [−6.1, −4.2] | 113 | Chaos |
| `catmull_rom` | −1.9 % [−2.5, −1.2] | −7.2 % [−8.1, −6.4] | −0.2 % | +11.5 % [−2.5, +25.9] | +0.8 % [−0.1, +1.7] | 5 | — |
| `funnel_catmull_rom` | −1.9 % [−2.5, −1.3] | −6.9 % [−7.8, −6.1] | −0.3 % | +11.0 % [−1.1, +23.1] | +1.0 % [+0.2, +1.8] | 121 | Bottleneck, Chaos |
| `chaikin` | −3.3 % [−3.9, −2.8] | −3.8 % [−4.5, −3.2] | −0.3 % | +3.3 % [−10.6, +16.9] | +0.6 % [−0.2, +1.3] | 35 | — |
| `fillet` | −1.1 % [−1.7, −0.6] | −1.2 % [−1.9, −0.3] | −0.2 % | +7.0 % [−6.4, +21.7] | 0.0 % [−0.8, +0.7] | 0 | — |
| `none`, pursuit | −6.1 % [−6.7, −5.4] | −10.0 % [−10.8, −9.2] | −1.2 % | −21.6 % [−36.5, −7.8] | +0.1 % [−0.6, +1.0] | 0 | — |
| `shortcut`, pursuit | −6.1 % [−6.7, −5.4] | −10.0 % [−10.8, −9.2] | −1.2 % | −21.6 % [−36.3, −7.9] | +0.1 % [−0.6, +1.0] | 0 | — |
| `funnel`, pursuit | −5.3 % [−5.9, −4.7] | −8.0 % [−8.9, −7.1] | −1.2 % | +2.6 % [−13.4, +18.0] | +4.1 % [+3.0, +5.2] | 138 | Maze |
| `catmull_rom`, pursuit | −10.3 % [−10.8, −9.8] | −13.4 % [−14.1, −12.6] | −0.4 % | −10.2 % [−23.9, +2.6] | +6.0 % [+5.2, +6.8] | 4 | Maze |
| **`funnel_catmull_rom`, pursuit** | −8.7 % [−9.3, −8.2] | −12.4 % [−13.1, −11.7] | −0.9 % | −6.8 % [−22.2, +7.3] | +6.5 % [+5.7, +7.3] | 112 | — |
| `chaikin`, pursuit | −7.7 % [−8.3, −7.1] | −10.2 % [−11.0, −9.4] | −1.3 % | −14.8 % [−27.2, −3.0] | +4.9 % [+3.6, +6.1] | 35 | — |
| `fillet`, pursuit | −7.6 % [−8.2, −7.0] | −9.8 % [−10.6, −9.0] | −1.2 % | −5.9 % [−18.8, +6.5] | +4.9 % [+3.5, +6.1] | 0 | — |

With Demo's visible route target, the smoothed routes turn barely less, since `route_target()` already skips every waypoint in sight, and the splines bring more contact into Bottleneck and Chaos: their agents cut the samples towards the corners of the gap. Pure pursuit follows the curve and removes most of it: Bottleneck turns 33 % less with 36 % fewer contact episodes. `shortcut` changes nothing, since `Navigation::path()` already pulls its route taut by line of sight.

#### Flow fields

[#247](https://github.com/SMB-M87/Kinetra-Lab/issues/247)'s step 11 lets a crowd heading for one place share one flow field instead of a route each ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-paths-smoothing#flow-fields-for-crowds)). `FlowFields` ([flow_fields.h](include/demo/world/flow_fields.h)), behind the variant's `flowFields`, works as follows:

- **The raster.** The fields march over a `kinetra::WeightedGrid` with one cell around each grid point of the navigation. A cell is blocked where the clearance envelope covers its point.
- **The groups.** Destination groups form around anchors, settled with the coordinator and the user on 2026-12-05. The first commanded traveller without a field anchors a group, which takes every later traveller whose goal lies within `flowFieldRadius` of the anchor's goal. A group of at least `flowFieldAgents` gets one `kinetra::DistanceField` that marches from all its goals at once ([several goals](../../external/Kinetra/docs/engine/navigation.md#flow-fields-and-slot-tracking)).
- **Steering.** An agent steers along the field's descent with the look-ahead of a route. It plans a route of its own at the edge of the group, `flowFieldRadius` beyond the goal farthest from the anchor, or at once where it reaches a source, so the crowd spreads over the ways in. On the field it steers without a route, so local avoidance meets the terrain.
- **Lifetime.** A field lasts while its crowd arrives, and is built anew when the navigation changes.
- **D7 and the default.** A radius of zero shares a field among equal goals alone, as the design's D7 says. Off, the default until step 13, Demo plays as before, bit for bit.

The planning work is counted, so the comparison stays deterministic: `route_plans_per_min`, the routes planned by the agents and the player, and `field_builds`. Rally is the new showcase for it: forty agents cross between six pillars to a block of slots and back home. Bottleneck's sixteen mirrored homes beyond the exit form one group too.

Measured on 2026-12-05 (Linux, GCC, Release, 30 seeds of 60 s), routes against fields:

| | Rally | Bottleneck |
| --- | --- | --- |
| Tier 1 | 0 against 0 | 0 against 0 |
| Contact episodes | 8.53 → 0.03, −99.6 % | 8.07 → 0, −100 % |
| Legs per minute | 203 → 174, −14.9 % [−19.1, −10.7] (reported) | 68.0 → 78.8, +16.0 % [+12.2, +19.6] (gate, *not worse*) |
| Routes planned per minute | 998 → 329, −67 % (gate, *better*) | 409 → 184, −55 % (gate, *better*) |
| Fields built per run | 30 | 21 |
| Wall time per tick, `--jobs 1`, median | 123 → 133 µs, +8 % | 29.5 → 33.3 µs, +13 % |

**The gates.**

- **Bottleneck** keeps the design's acceptance: tier 1 and legs per minute *not worse*, routes planned per minute *better* beyond 10 %.
- **Rally** misses the design's throughput: one field leads its crowd through fewer of the gaps between the pillars than forty routes of their own. Before settling, the user had one more attempt measured: the field ending at the group's edge, and kept, not built again, while its crowd arrives. Each source and radius was measured:

| Variant | Rally's legs per minute |
| --- | --- |
| All goals, radius 4 (Demo's choice) | −14.4 % |
| Anchor alone, radius 4 | −20 % |
| Anchor alone, radius 2 | −7.4 % [−10.6, −4.3] |

  None held within 5 %. So, settled with the user on 2026-12-05, Rally's gates are tier 1 and contact episodes *not worse* and routes planned per minute *better* beyond 10 %, and its legs per minute are reported.
- **Wall time:** fewer plans do not make the ticks cheaper. A field's march and its bilinear descent per agent and tick cost more than the routes they replace in arenas this small. The wall time is reported, never a gate (D12).

#### Formation slots

[#247](https://github.com/SMB-M87/Kinetra-Lab/issues/247)'s step 12 lets Fleet's and Swarm's agents take the nearest free slot and hold it by the slot's velocity ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-paths-smoothing#fleets-slots)). Off, agent i owns slot i, and every quarter second it gets a leg to its slot half a second ahead of the lure. The variant's `slotAssignment` (`PathSettings::slot_assignment`) changes three things:

- **Assignment.** At each command, `FollowScript` assigns each lure's slots to the agents of that lure by `kinetra::min_cost_assignment()`, at the squared distance from where an agent stands to where a slot is now. A new assignment replaces the old one only when it lowers the lure's total cost by more than 10 % (`reassign_margin`, the design's D8), so agents do not swap for a hair. An agent never changes lures: Fleet's two arrows stay two.
- **Tracking.** With reciprocal avoidance, the script sends no legs. Each agent holds, and `ShowcaseRunner` gives its steering the velocity of `kinetra::track_slot()`: the slot's own velocity plus `tracking_gain` (2 per second) times the offset, capped at the top speed. The slot's velocity is its displacement over a quarter second centered on now, since a lure's loop is a polyline and a rotated slot jumps at its corners. That velocity is the preferred velocity of `kinetra::avoid_collisions()`, in place of seek's, and the agent avoids the terrain itself, as a holding agent does. Its hold point follows the slot (`Agent::hold_at()`), so its goal, the inspector and a switch turned off follow it too.
- **Legacy steering** seeks a point and has no preferred velocity, so its agents keep their legs, to their assigned slots.

An agent the user commands leaves the formation until it holds, as before, and is tracked again from then on. `formation_error` stays as recorded: the distance to the point half a second ahead, the old leg's goal, which a tracking agent does not head for. `slot_error` measures the distance to the slot itself.

Measured on 2026-12-05 (Linux, GCC, Release, 30 seeds of 60 s), `fixed` against `assigned`:

| | Fleet | Swarm | Pooled |
| --- | --- | --- | --- |
| Tier 1 | 0 against 0 | 0 against 0 | not worse (gate) |
| Contact episodes | 0 → 0 | 8.4 → 2.77 | −67.1 % [−80.6, −54.4] (gate, *not worse*) |
| `slot_error` | 0.382 → 0.300, −21.6 % | 1.096 → 0.448, −59.1 % | −49.4 % [−52.0, −46.9] (gate, *better* beyond 10 %) |
| `formation_error` | 1.300 → 1.458, +12 % | 1.945 → 1.743, −10 % | −1.4 % [−2.7, −0.1] (reported) |
| Legs per minute | 2021 → 12 | 3178 → 30 | reported: only the first legs, to the slots of the start |
| Ticks per wall-clock second | −8 % | −3 % | reported |

**The gate.** The design's gate was the formation error *better* beyond 10 %. `formation_error` cannot judge tracking: in Fleet a tracking agent stands in its slot, 1.25 units (2.5 units per second for half a second) behind the point it measures to. So, settled with the coordinator on 2026-12-05, `formation-slots.json` gates `slot_error` *better* beyond 10 %, with tier 1 and contact episodes *not worse*, and reports `formation_error`. Legs per minute fall because a tracking agent gets no legs: only the first ones, to the slots of the start, are commanded. The ticks cost the tracking velocity and the assignment per command; whether the switch turns on by default is step 13's decision.

#### The comparison

`kinetra_bench` judges a candidate against a baseline by Demo's objective ([the comparison](../../tools/bench/README.md#the-comparison)), through `BenchMetrics` in [bench_adapter.h](tests/include/demo/testing/bench_adapter.h), which reads every value from `runs.csv`: within one output when the experiment names a `baseline`, as `avoidance.json` does, and across two outputs of the same experiment with `kinetra_bench compare`. The tiers and margins were settled with the user on 2026-12-03 ([#377](https://github.com/SMB-M87/Kinetra-Lab/issues/377)); tier 2 counts contact episodes since 2026-12-04 ([#244](https://github.com/SMB-M87/Kinetra-Lab/issues/244)), as the convergence check does, since an episode counts the same at every tick rate where pair-seconds in contact shrink with the tick ([convergence](#convergence)):

| Tier | Metric | Better | Margin |
| --- | --- | --- | --- |
| 1 | `deep_overlaps_and_exhausted_sweeps`: deep overlaps in pair-ticks plus ticks with the sweep budget exhausted | lower | none |
| 2 | `contact_episodes`: the times a pair of moving bodies starts to touch | lower | 5 % of the baseline |
| 3 | `legs_per_min` | higher | 1 % |
| 4 | `waiting_agent_s`, by displacement | lower | 5 % of the baseline |

The verdict rule is the one every lab shares ([rule](../../tools/bench/README.md#the-verdict-rule)): a tier is *worse* when its whole interval lies above zero and reaches past the margin, *better* only when it lies wholly past the negative margin, *equivalent* within the margin, and otherwise *inconclusive*, and the next tier decides. The formation error, a measure of Fleet and Swarm alone, is descriptive: the report shows it, per scenario and pooled, and it never decides, so no tier has to leave scenarios out. The other columns are descriptive too, each with its direction; the deep overlaps, exhausted sweeps and timed-out legs are listed with the rule-of-three bound when no run shows one. Legs per minute is a rate pooled by log ratio over the scenarios that have legs, each weighing the same; Terrain commands no legs, so it leaves tier 3 out, and Fleet's and Swarm's thousands of legs per minute do not outweigh the other showcases' tens (settled with the user on 2026-12-03, [rule](../../tools/bench/README.md#the-verdict-rule)). A seed in which one side completes no leg takes half a leg per run on both sides (`BenchMetrics::continuity`), so that it shows as a loss. An experiment may name `gates` on these tiers; Demo still refuses `warmupSeconds`. Every rate in `runs.csv` is in seconds at the run's own ticks per second; tier 1 counts pair-ticks and ticks, whose goal, zero, is the same at every tick rate.

Measured on 2026-12-03 (Linux, GCC, Release): the standard experiment against itself, two outputs by `compare`, is *equivalent* on every tier, every interval [0, 0]; `avoidance.json` finds legacy steering *worse* on tier 2, contact 0.024 against 1.083 pair-seconds per run, +4508 % [+4024, +5021], after tier 1 equivalent; with tier 2 in episodes (2026-12-04) it is still *worse* there, 2.30 against 10.15 episodes per run, +341 % [+309, +373], and the tiers after it are unchanged (no deep overlap and no exhausted sweep in either); tier 3 is also worse (−37.0 % [−37.6, −36.4] legs per minute over the nine scenarios with legs; −60.3 % [−62.3, −58.4] when it was pooled by difference) and tier 4 better (−27.4 % [−33.7, −21.0] waiting), and the formation error is 0.32 against 0.76 units, +140 %.

**Contacts by pair** ([#245](https://github.com/SMB-M87/Kinetra-Lab/issues/245), step 2 of its [design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-geometry-guarantee#plan-in-pull-requests)): the guarantee covers agent pairs, so the contact episodes are split by the bodies they are between. They are descriptive columns. On the standard experiment, 2026-12-04, 2.16 episodes per run: 1.88 between two agents (Swarm 8.4, Bottleneck 8.07, Chaos 1.43, Maze 0.9 per run, none in the other showcases), 0.28 of props (all in Terrain, 2.8 per run, agents with the passive props) and none of the player, which the runs do not steer. The guarantee's acceptance is zero agent-pair episodes in every run.

#### The guarantee

[guarantee.json](experiments/guarantee.json) is #245's acceptance for Demo ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-geometry-guarantee#acceptance), step 7): reciprocal avoidance with `guaranteedAvoidance` against without, under two gates: no contact episode between two agents in any run, an [absolute gate](../../tools/bench/README.md#an-absolute-gate-at-most) (`"rule": "at_most", "limit": 0`), and legs per minute [*not worse*](../../tools/bench/README.md#a-one-sided-gate-not-worse) within 1 %. Tier 2, every contact episode, which the acceptance asks *better*, is reported as a finding.

Measured on 2026-12-04 with Kinetra `a16bc19` (Linux, GCC, Release, 30 seeds of 60 s per scenario, each switch against the standard experiment):

| Switch | Result |
| --- | --- |
| `exactPredicates` | Every one of the 300 runs equal to the standard run bit for bit (the same fingerprint): no sign that Demo's avoidance decides lies within rounding of zero, so contact with props is unchanged, 0.28 episodes per run; *equivalent* on every tier |
| `rotationalSweep` | Tier 2 *better*, 2.16 against 1.90 episodes per run, −12.0 % [−14.2, −10.0]: episodes with props 0.28 against 0.017 (−94 %, all in Terrain), agent pairs unchanged (1.88), one episode of the player in one Terrain run; tiers 1, 3 and 4 *equivalent* |
| `guaranteedAvoidance` | **Fails the acceptance.** Agent-pair episodes 1.88 against 0.28 per run, −85 %, but not zero: every one in Swarm (all 30 runs), and every one of those in its first two ticks. Tier 2 *better*, −73.9 % [−81.2, −67.0]; tier 1 zero on both sides. Legs per minute *worse*, −29.7 % [−30.5, −28.9] (Swarm 3178 against 1169, Maze 22.5 against 8.4, Circle 96 against 65, Fleet 2021 against 1818), waiting +422 %, and the simulation half as fast (−45 % ticks per second) |

Why the guarantee falls short, found with a trace of each tick's `kinetra::AvoidanceResult::unguarded` and the touching pairs (Swarm, seed 22):

- **Swarm starts outside the guarantee.** Its sunflower slots begin 0.6 units apart for agents of radius 0.45, so the authored agents overlap before the first tick, and the pairs still touch after ticks 1 and 2 while avoidance parts them. A start that overlaps is outside the guarantee by its contract; only a Swarm whose slots lie at least two radii and the clearance apart can pass, which changes the scenario and its recording.
- **Walls changed velocities.** Before every agent avoided terrain, an agent on a route bounced off Swarm's pillar (its velocity fell by 1 unit per second in one tick), its pair became unguarded and touched 14 ticks later; the same in Maze, Bottleneck and Chaos. With terrain in every agent's avoidance those episodes are gone, at a cost: Maze 22.1 against 8.4 legs per minute, Doorway 42 against 36.
- **Braking regions cost throughput** (D2). The hard constraint keeps the pair's swept braking regions apart, each its envelope swept over its stopping distance (0.67 units at 4 units per second), as if the leader stood still: a follower at the same velocity needs 2 × 0.45 + 0.67 + 0.03 + 0.05 ≈ 1.65 units, its stopping distance and its travel over the tick included, where Swarm's slots lie about 1.06 apart, so the formation stretches and Swarm loses 61 % of its legs, Circle 31 %.
- **The world's step is not `position + velocity × dt`.** `World::step`'s two substeps move a body by `v·dt + ¾·a·dt²`, the guarantee assumes `v·dt + a·dt²`: a braking agent overshoots by about 0.0002 units per tick, enough to leave a pair whose constraint binds just outside the guarantee (unguarded) in some ticks, though no contact followed in the runs.

**With Kinetra `d0a82da`** ([Kinetra#200](https://github.com/SMB-M87/Kinetra/pull/200)), which answers the last three: cooperative pairs keep their simultaneous braking trajectories apart, so a follower keeps about two radii, the clearance and twice its travel over the tick; terrain beside a route is `hard_only`; and the guarantee computes with `StepDisplacement::world_step`. Remeasured on 2026-12-04 (`guarantee.json`, Linux, GCC, Release), still **failing** both gates, by much less:

| Scenario | Agent-pair episodes per run, off / on | Legs per minute, off / on |
| --- | --- | --- |
| Maze | 0.9 / 0 | 22.5 / 21.9 |
| Doorway | 0 / 0 | 42 / 36 |
| Corridor, Crossing, Circle | 0 / 0 | 48, 66, 96 / the same |
| Bottleneck | 8.07 / 0 | 68 / 56.6 |
| Chaos | 1.43 / 0 | 433.8 / 407.9 |
| Fleet | 0 / 0 | 2021 / 1960 |
| Swarm | 8.4 / 2.77 | 3178 / 2717 |
| Terrain | 0 / 0 | none |

- Agent pairs: 1.88 against 0.28 episodes per run; every one is in Swarm and falls in its first six ticks (each seed counts as many in 0.05 s as in 60 s), from its authored overlapping start. Every other scenario has none in any run.
- Tier 2 *better*, −73.8 % [−81.0, −66.8]; tier 1 zero on both sides.
- Legs per minute −6.7 % [−7.3, −6.0], against −29.7 % before; waiting +844 %, most of it in Bottleneck (1.3 against 44.8 agent-seconds) and Chaos (3.2 against 31.2), where agents now wait their turn instead of touching.

The switch stays off; [Open points](#open-points) has what remains.

**The mutation check** (#245, step 9): [guarantee-mutation.json](experiments/guarantee-mutation.json) breaks the guarantee on purpose and requires the contact gate to fail. A variant turns a fault on with `"geometry": {"guaranteedAvoidance": true, "guaranteeMutation": "<name>"}` (`GeometrySettings::guarantee_mutation`, `kinetra::GuaranteeMutation`): `drop_hard_constraint` leaves out each solve's tightest hard constraint, `minimax_relaxation` relaxes the hard and ORCA planes alike, as before the guarantee. It runs `guarantee.json`'s contact gate alone over every scenario but Swarm, 30 seeds of 60 s: Swarm's authored start overlaps, outside the guarantee, and legs per minute fail on `main` already, so a check that needs the guarantee to pass can only use the gate that guards it, where it holds. Measured on 2026-12-05 (Kinetra `da55585`, Linux, GCC, Release), agent-pair contact episodes per run:

| Variant | Maze | Bottleneck | Every other scenario | Gate |
| --- | --- | --- | --- | --- |
| Reciprocal avoidance, the `baseline` | 0.9 | 8.07 | Chaos 1.43, the rest 0 | |
| With the guarantee | 0 | 0 | 0 | passes, 0 in all 270 runs |
| `drop_hard_constraint` | 0.033 (1 run) | 0.13 (4 runs) | 0 | fails |
| `minimax_relaxation` | 0 | 1.47 (29 runs) | 0 | fails |

The run exits 1. The dropped constraint touches seldom, as the other hard constraints and the ORCA planes still hold most pairs apart, but the gate asks zero in every run. CTest runs the smoke, [guarantee-mutation-smoke.json](experiments/guarantee-mutation-smoke.json) (Bottleneck, seeds 24 and 27, where both faults touch; about 2 s in Release), as `kinetra_bench_guarantee_mutation:demo`.

#### Tuning

[#248](https://github.com/SMB-M87/Kinetra-Lab/issues/248)'s step 12 tunes `MotionTuning` by `kinetra_bench tune` ([tuning](../../tools/bench/README.md#tuning); [design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-game-theory-tuning#tuning-by-search)). The values stay a variant, `tuned` in [motion-tuning.json](experiments/motion-tuning.json), until step 14 makes them the default with one re-recording; the defaults are untouched, so every recording holds.

[tuning/motion.json](experiments/tuning/motion.json) searches the four values reciprocal avoidance reads, from today's: response time (0.1 to 1 s, logarithmic), horizon (0.5 to 3 s, logarithmic), clearance (0 to 0.25 units) and passing bias (0 to 0.2). Look-ahead and separation are read by legacy steering alone, so they are no direction the search could move in. The tuned metric is contact episodes, tier 2, by the best worst seed, under two constraints: no deep overlap or exhausted sweep in any run, legs per minute *not worse* within 1 %. It trains on every showcase, seeds 1–30; the showcases without contact (Doorway, Corridor, Crossing, Circle, Fleet) are not scored and judge the constraints alone. Terrain is left out: its contact episodes are all of props, which these values do not reach (27 of 30 held-out runs equal in the first tuning), so its worst seed cannot get better.

```sh
cmake --build --preset release --target kinetra_bench
./build-release/kinetra_bench tune labs/demo/experiments/tuning/motion.json --output /tmp/demo-tuning
./build-release/kinetra_bench run labs/demo/experiments/motion-tuning.json --output /tmp/demo-tuned
```

Measured on 2026-12-05 (Linux, GCC, Release, 4 jobs). The search: 20 generations of 8 candidates, 160 evaluations of 300 runs of 60 s, 88 minutes with the validation. The median score of a generation fell from 3.33 to 1.40 and the spread of the horizon from 0.59 to 0.05 s, toward its lower bound; the score counts episodes, so Maze, under one per run, moves it in steps (2.22 is a worst seed of two). Its best, generation 17 candidate 2, has the score 0.714 against the baseline's 5.56:

| Value | Today | `tuned` |
| --- | --- | --- |
| `responseTime` (s) | 0.25 | 0.696 |
| `horizon` (s) | 1.5 | 0.517 |
| `clearance` (units) | 0.05 | 0.194 |
| `passingBias` | 0.05 | 0.059 |

On the held-out seeds, [motion-tuning.json](experiments/motion-tuning.json) passes every gate, and the worst seed in contact episodes is better in every showcase with contact (Maze 3 → 1, Bottleneck 14 → 5, Chaos 5 → 2, Swarm 12 → 6, Rally 12 → 7) and not worse in the others:

| | Today → `tuned` per run | Pooled |
| --- | --- | --- |
| Tier 1 | 0 → 0 in all 330 runs | at most 0 (gate) |
| Contact episodes | Maze 1.6 → 0.03, Bottleneck 8.8 → 2.0, Chaos 1.83 → 0.27, Swarm 8.87 → 3.27, Rally 7.83 → 4.27, Terrain 3.7 → 3.67, the others 0 | −58.6 % [−63.3, −53.8] (gate, *better* beyond 5 %) |
| Legs per minute | Bottleneck +12.6 %, Rally +12.0 %, Chaos +8.2 %, Swarm +3.7 %, Maze +1.9 %, Doorway and Crossing equal, Corridor −0.2 %, Fleet −9.4 %, Circle −16.7 % | +0.8 % [−0.1, +1.6] (gate, *not worse*) |
| Waiting | | −24.2 % [−49.4, +4.1] (reported) |

The legs gate pools, each scenario weighing the same, so it lets Circle (96 → 80, in every seed) and Fleet (2021 → 1831) pay for the gains elsewhere. One value at a time (seeds 101 and 102): Circle's loss is the shorter horizon's alone (80 with it, 96 with each of the others), Fleet's mostly the larger clearance's (1938 against 2020) and the rest the values together; Fleet's legs are a race with the next command a quarter second away ([convergence](#convergence)). Whether step 14 adopts the values with these two losses is its decision, with this table.

**Why every showcase trains.** The first tuning trained on the six scenarios with contact alone, since `tune` then refused a scenario whose baseline mean is zero. It found response time 0.555 s, horizon 0.778 s, clearance 0.132 and passing bias 0.008: on its held-out seeds contact −52.9 % [−57.9, −48.0] and legs per minute +10.1 %, but over every scenario Circle fell from 96 to 31.7 legs per minute and Crossing from 66 to 60, which it never saw. So `tune` now keeps such a scenario for the constraints.

## Open points

- #245's guarantee still fails Demo's acceptance with Kinetra `d0a82da` ([the guarantee](#the-guarantee)): Swarm's authored start overlaps (its slots apart by two radii and the clearance, a scenario change for the re-recording of #245's step 10), and legs per minute fall 6.7 %, most in Doorway (−14 %), Bottleneck (−17 %) and Swarm (−15 %).
- Demo's convergence check is *equivalent* at 240 and *inconclusive* at 60 and 120 ([convergence](#convergence)): at 60 by Fleet's formation race and the contact episodes the observer misses at a coarse tick; 120 is *equivalent* on 100 seeds.
- Metamorphic finding ([relations](#metamorphic-relations)): the doorway under legacy steering parts under every turn and a reorder. Long runs of the relations need the showcases transformed in the adapter.
- A Terrain run that rebases mid-run rounds differently from the move on than one that would not, so the two part as under any change of rounding; only far out, where both evicted everything, are they exact ([relations](#metamorphic-relations)).

- The circular planning envelope can reject narrow gaps, and moving crowds may prevent arrival; an agent near the edge of the active area can walk out and fall asleep there.
- At a UPS the processor cannot reach, the simulation runs slower than asked and the statistics line shows by how much ([performance](../../docs/performance.md#demo)).
- Streaming still drops the last tick's steering record when it changes the movers, although by handle it would stay right; keeping it changes the characterization, so it is left for a change of its own.
- No layer draws passing plans; in the doorway and in a column most plans end obstructed, and agents pass by avoidance alone.
- The experiments measure the showcases with seeded start offsets of up to 0.1 units, a family of runs near the authored scene ([experiments](#experiments)); seed 0 is the authored scene.
- Decisions behind this design: [camera-driven terrain](https://github.com/SMB-M87/Kinetra/wiki/2026-11-15-decision-0002-camera-driven-terrain), [application boundary](https://github.com/SMB-M87/Kinetra/wiki/2026-11-15-decision-0004-sandbox-application-boundaries), [agent lifecycle](https://github.com/SMB-M87/Kinetra/wiki/2026-11-15-decision-0005-sandbox-agent-lifecycle).
