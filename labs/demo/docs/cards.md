# Demo cards

The explain cards of everything Demo draws, as `card` blocks: Kinetra's [make_cards.py](https://github.com/SMB-M87/Kinetra/wiki/Tools#make_cardspy) compiles them into [cards.h](../src/cards.h) ([how](https://github.com/SMB-M87/Kinetra-Lab/wiki/Labs#explain-cards)). The debug menu's rows and tuning sit with their cards. How the guide behaves on screen is in [Demo's guide](https://github.com/SMB-M87/Kinetra-Lab/wiki/Demo#on-screen).

## Table of contents

- [The objects](#the-objects)
- [Layers](#layers)
- [The debug menu](#the-debug-menu)
- [The settings panel](#the-settings-panel)
- [The rest of the screen](#the-rest-of-the-screen)

[Demo](https://github.com/SMB-M87/Kinetra-Lab/wiki/Demo) · [Parent guide](https://github.com/SMB-M87/Kinetra-Lab/wiki/Labs) · [Documentation index](https://github.com/SMB-M87/Kinetra-Lab/wiki/Home)

## The objects

The world holds four kinds of body. The player and the agents steer; props are only pushed; obstacles never move. A scene with rules adds groups that enter and walls that open.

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

```card id=demo.object.group
title: Group agent
what: An agent that a rule let in; its color is its group's color.
why: It walks to the stops of its group, one after the other, and leaves at the last.
try: Follow one color in Rush Hour from its entrance to its last stop.
```

```card id=demo.object.entrance
title: Entrance
what: A ring where a group is about to enter, with the number of agents in it.
why: The ring runs out in the last 5 seconds; when it is gone, the group walks in.
try: Stand the player inside the ring and see the agents enter around it.
```

```card id=demo.object.door
title: Door
what: A wall that opens for a while: red outlined when shut, a green outline when open.
why: The agents plan a new route whenever it opens or shuts, so the shortest way changes.
try: Stand the player in the open doorway: the door waits until it is clear.
```

## Layers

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

## The debug menu

The debug menu ([`debug_menu`](../include/demo/debug/menu.h), over [`DebugChoices`](../include/demo/debug/choices.h), tested without a window) has one section open at a time; each row has its own card. The parts every Lab menu shares are in [the launcher and overlays guide](https://github.com/SMB-M87/Kinetra-Lab/wiki/Launcher-overlays#debug-menu):

| Section | Rows |
| --- | --- |
| SIMULATION | RUNNING, SINGLE TICK, UPS (120 is real time), FPS, GRAVITY, ZOOM, GHOST CAMERA |
| LAYERS | VELOCITY, FORCES (SEEK, AVOIDANCE, SEPARATION, RESULT), AIDS (ENCOUNTER, WANTED, TRAIL, SENSING, ALL BODIES), PATHS, COLLISION SHAPES, ACTIVE AGENTS, HOME RANGE, SHOWCASE |
| MOTION | AVOIDANCE (RECIPROCAL or LEGACY), MAX SPEED, ACCELERATION, RESPONSE, CLEARANCE, then HORIZON and PASSING BIAS, or LOOKAHEAD, SEPARATION and SEP WEIGHT |
| AGENTS | WANDER (STEERING or ROUTE), HOME RANGE, WANDER REACH, WANDER JITTER, CLICK SETS GOAL, PASSING |
| SYSTEMS | SHOWCASE RUNNER, STEER AGENTS, STEER PLAYER, STEP WORLD; all start on |
| Below the rule | RESET PARAMETERS |

MOTION and AGENTS change the simulation's [`Tuning`](../include/demo/world/tuning.h) between ticks, within `tuning_step`. Arrows are a share of MAX SPEED or ACCELERATION and scale with the world ([debug arrows](https://github.com/SMB-M87/Kinetra-Lab/wiki/Shared-architecture#debug-arrows)). FORCES and AIDS are recorded only while shown, change no motion, and show at once when chosen while paused: the simulation keeps what the last tick's steering read (`SteeringInputs`), and Kinetra's [`RefillDiagnostics`](https://github.com/SMB-M87/Kinetra/wiki/Engine-simulation#diagnostics-of-a-paused-simulation) with Demo's `ReplaySteering` refills them bit for bit ([screenshot](../../../docs/media/demo-aids.png)).

SYSTEMS switches systems of a tick off and on again ([switching systems off](https://github.com/SMB-M87/Kinetra-Lab/wiki/Launcher-overlays#switching-systems-off) has what a run then reports and how RESET PARAMETERS ends it). Each with a row may be off because no later system needs its output unguarded: without SHOWCASE RUNNER the script pauses, and `PassingAdapter` forgets the last tick's events itself while PASSING is off; `PrepareTick` takes the last tick's acceleration and turn off the awake agents and the player, so without STEER AGENTS or STEER PLAYER they coast; without STEP WORLD nothing moves. `PrepareTick` (its snapshot) and `NavigateAgents` (the targets per agent, and which agents sleep in the world) have no row, as passing, the steering and physics index what they fill; `PassingAdapter` has none because PASSING is its switch (`demo::tick_systems` in [simulation.h](../include/demo/simulation.h)).


```card id=demo.menu.panel
title: Debug menu
what: The panel of debug rows: time, layers, tuning and systems.
why: Everything here changes the view or the tuning, never the scene's seed.
try: Open LAYERS and switch one layer on at a time.
```

```card id=demo.menu.simulation
title: Simulation
what: Time and view rows: RUNNING, SINGLE TICK, UPS, FPS, GRAVITY, ZOOM, GHOST CAMERA.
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

## The settings panel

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

```card id=demo.settings.gif_button
title: GIF
what: Saves the last ten seconds on screen as a GIF; F9 does the same.
why: The lab keeps those frames while you play, so you press after something has happened.
try: Press it and read in the note where the file is.
```

```card id=demo.settings.debug_button
title: Debug
what: Shows or hides the debug menu; Shift+Ctrl does the same.
why: The menu belongs to debug mode, which also draws the layers.
try: Hide the menu and see that the layers stay on.
```

```card id=demo.settings.view
title: View
what: Shows the world from straight above (2D), tilted (2.5D) or in perspective (3D); TAB switches.
why: Only the camera moves; the agents and their physics run the same in every view.
try: Walk behind a crate and press TAB.
```

```card id=demo.settings.statistics
title: Statistics
what: Shows or hides the statistics strip at the bottom.
why: The strip costs nothing to keep; hide it for a clean picture.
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

```card id=demo.settings.sound
title: Sound
what: Plays short sound effects, at a low volume.
why: Clicks sound when a button takes them; the agents and their physics run the same either way.
try: Turn it off, then open another lab: it stays off for the run.
```

```card id=demo.settings.volume
title: Volume
what: Sets how loud every sound plays, from 0 (silent) to 1; it starts at 0.3.
why: Softer clicks, the same clicks; the agents and their physics run the same at any volume.
try: Drag it to 0: everything is silent while SOUND stays on, and it holds for the run.
```

```card id=demo.settings.data_folder
title: Data folder
what: Names the folder where the launcher keeps your settings, Dotio's records and your scene files.
why: They are plain files: copy the folder to the same place on another computer to take them along.
try: Press it to read how to move or forget them.
```

```card id=demo.settings.export
title: Export
what: Downloads everything this browser keeps for Kinetra-Lab as one file.
why: A browser keeps its data for itself; a file carries it to another browser or computer.
try: Export, then choose IMPORT in another browser.
```

```card id=demo.settings.import
title: Import
what: Takes a file of EXPORT, or a scene file of Demo, from your computer.
why: It replaces what this browser keeps under the same names, then the page starts again.
try: Import the file you exported elsewhere.
```

```card id=demo.settings.this_browser
title: This browser
what: Says whether this browser keeps your data or may clear it, and how much there is.
why: A browser may clear a page's data to make room, a phone's soonest, unless it agreed to keep it.
try: Press it to read what this browser answered, then EXPORT a copy.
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
what: Back to the launcher's page of scenes, at this scene's card.
why: Each scene is built around one mechanism; its card says which.
try: Pick the next scene's card.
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

## The rest of the screen

The statistics strip, the touch controls, the frame-time graph, the inspector and the `?` button.

```card id=demo.hud.statistics
title: Statistics strip
what: Frames, updates reached of the rate set, awake agents, chunks or scene, run state, avoidance.
why: The bar under UPS fills to the share of the rate reached, and the counts say why.
try: Walk through Terrain and watch Agents and Chunks change.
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
what: Turns explain mode on or off.
why: Explain mode only reads the pointer, so the scene keeps running while it is on.
try: Rest the pointer on an agent for a moment.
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
