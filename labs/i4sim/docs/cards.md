# i4sim cards

The explain cards of everything i4sim draws over a loaded blueprint, as `card` blocks: Kinetra's [make_cards.py](https://github.com/SMB-M87/Kinetra/wiki/Tools#make_cardspy) compiles them into [cards.h](../src/cards.h) ([how](https://github.com/SMB-M87/Kinetra-Lab/wiki/Labs#explain-cards)). The debug menu's sections sit with their cards, and the colors at the end. How the guide behaves on screen is in [i4sim's guide](https://github.com/SMB-M87/Kinetra-Lab/wiki/I4sim#on-screen).

## Table of contents

- [The objects](#the-objects)
- [The HUD](#the-hud)
- [Layers](#layers)
- [The debug menu](#the-debug-menu)
- [The inspector](#the-inspector)
- [The settings panel](#the-settings-panel)
- [The end report](#the-end-report)
- [Disruptions](#disruptions)
- [Side by side](#side-by-side)
- [The floor editor](#the-floor-editor)
- [The rest of the screen](#the-rest-of-the-screen)
- [Colors](#colors)

[i4sim](https://github.com/SMB-M87/Kinetra-Lab/wiki/I4sim) · [Parent guide](https://github.com/SMB-M87/Kinetra-Lab/wiki/Labs) · [Documentation index](https://github.com/SMB-M87/Kinetra-Lab/wiki/Home)

## The objects

```card id=i4sim.object.mover
title: Mover
what: A vehicle that carries one product at a time between producers, then parks.
why: The factory gives it its goals; A* plans the route and steering drives it there.
try: Click a mover and read ROUTE and STATE in the inspector.
```

```card id=i4sim.object.mover_manual
title: Mover with a manual goal
what: A mover the operator sent somewhere with Shift + click.
why: The factory leaves it alone until it arrives; GOAL TYPE in the inspector reads MANUAL.
try: Select a mover and Shift + click an empty cell far away.
```

```card id=i4sim.object.mover_staging
title: Mover at a staging place
what: A mover that waits beside its parking place instead of parking.
why: PARKING TRAFFIC: its place lies on another mover's route, so parking would seal that one in.
try: Switch PARKING TRAFFIC off and watch the parking rows fill.
```

```card id=i4sim.object.mover_making_way
title: Mover making way
what: A parked or waiting mover that drives to a refuge to let a stalled one pass, then returns.
why: MAKE WAY: a stall named it as the blocker; STALL REASON of the stalled mover says why.
try: Inspect the stalled mover and read STALL NEIGHBOR.
```

```card id=i4sim.object.producer
title: Producer
what: A station that processes products: a robot or a manual workplace, in its model's color.
why: A product needs a fixed sequence of producers; a queue holds the products waiting here.
try: Right-click it: the HUD shows QUEUE and REMAINING, and it is blocked until you click again.
```

```card id=i4sim.object.processing
title: Processing place
what: The darker square where a mover stands while its producer works on the product.
why: One mover at a time: the others wait in the queue, which is why routes bunch up here.
try: Turn on RESERVATIONS and see which mover holds this place next.
```

```card id=i4sim.object.blocked_cell
title: Forbidden cell
what: A grid cell no route may use: a wall, a producer or a forbidden zone of the blueprint.
why: A* searches the free cells only, so routes bend around these.
try: Turn on GRID and PATHS and follow a route around a block.
```

```card id=i4sim.object.closed_aisle
title: Closed aisle
what: A strip of floor closed by B: hatched, with a barrier at each end; no route enters it.
why: A mover inside when it closed drives out by the nearer end, then the others go around.
try: Select it and press B again to open it, and see the routes come back.
```

```card id=i4sim.object.mover_rush
title: Rushed order
what: A mover whose product was rushed with U: framed, with a double arrow; it goes first.
why: A rushed product overtakes the queue at each station; the report shows its lead time.
try: Rush an order early and compare its LEAD TIME with the USUAL one in the panel.
```

```card id=i4sim.object.floor
title: Floor
what: The factory floor of the blueprint, in millimeters.
why: Every rule is in millimeters and seconds, so a finer STEP simulates the same factory.
try: Press F to fit the floor, then zoom in on a junction.
```

## The HUD

The status strip at the bottom left shows the run's totals and its motion settings on a panel, each row wrapping where the window is narrow; a counter of a policy shows only while the policy is on.

While the on-screen controls show, all the HUD's text starts a margin past the control on the left and stays in the room between the controls (`hud_place`), scaled down only where a single counter, the selected producer or the scenario's description would not fit; the strip keeps that size and wraps its rows onto more lines, so on a phone it takes more lines rather than smaller text. A message shows on a card under the toolbar, at the top centre (full width on a phone) and below the recovery panel while that panel would cover it, and fades after a few seconds. Debug Mode, the debug menu, the layers and the inspector stay mouse and keyboard; a finger that lands on the debug menu or the inspector reaches neither the floor nor a touch control below the panel, even once it slides off, and a tap beside them plays as anywhere else. A drag pans by where it began: one from the floor, by finger or mouse, keeps panning while it crosses a panel. The blueprint screen reads Kinetra's overlay actions: back (Escape) or menu (M) closes the message about a refused file and else leaves, and on its error page confirm (Enter or Space) retries.

```card id=i4sim.hud.time
title: Time
what: Simulated seconds since the blueprint started.
why: Time is in seconds, never ticks: the step is a numerical choice, not part of the factory.
try: Halve the ticks per second with Q and watch time slow down.
```

```card id=i4sim.hud.ups
title: Ticks per second
what: The ticks per second reached, then the ones asked for, over a bar filled to the share reached.
why: The first number and the bar drop when the processor cannot keep up or the run is paused.
try: Press E a few times and see where the first number stops following.
```

```card id=i4sim.hud.contacts
title: Contacts
what: How many times two movers, or a mover and a wall, started touching.
why: A contact counts once when it starts; SAFETY STOP cuts moves so that none should start.
try: Run a busy floor for a while and see this count stay at 0.
```

```card id=i4sim.hud.duration
title: Contact duration
what: How long movers were in contact, summed over every contact, in seconds.
why: A long contact is a jam; a short one a graze.
try: Look at it next to CONTACTS: both stay 0 as long as SAFETY STOP can prevent it.
```

```card id=i4sim.hud.pass
title: Pass
what: How many pairs agreed a predictive pass.
why: PREDICTIVE PASS pairs two head-on movers early on checked side lanes.
try: Turn on PASSING TARGETS under PATHS to see the side lanes.
```

```card id=i4sim.hud.retreat
title: Retreat
what: How often a mover backed out of a corridor to let a facing one through.
why: CORRIDOR TRAFFIC backs out one of two movers that already face each other inside.
try: Load corridor-passing and turn on RETREAT TARGETS.
```

```card id=i4sim.hud.running
title: Running
what: Whether the simulation runs or is paused.
why: A pause stops the ticks, not the drawing: you can still inspect and change layers.
try: Press Space, then SINGLE TICK in the debug menu.
```

```card id=i4sim.hud.speed
title: Speed
what: The movers' top speed, in millimeters per second.
why: VELOCITY arrows are drawn as a share of this limit.
try: Change SPEED in MOTION and watch the arrows.
```

```card id=i4sim.hud.force
title: Force
what: The largest acceleration steering may take, in mm/s/s.
why: FORCES arrows are drawn as a share of this limit; a low force makes wide turns.
try: Lower FORCE and watch movers overshoot their turns.
```

```card id=i4sim.hud.horizon
title: Horizon
what: How far ahead, in seconds, a mover predicts conflicts.
why: A longer horizon starts avoiding earlier; DETECTION draws the reach it gives.
try: Turn on DETECTION and change HORIZON.
```

```card id=i4sim.hud.step
title: Step
what: Simulation steps per simulated second.
why: Rules are in seconds, so a finer step simulates the same factory more finely.
try: Double STEP and see TIME keep its pace.
```

```card id=i4sim.hud.avoid_limit
title: Avoid limit
what: Under Reciprocal: how often avoidance found no velocity that kept every neighbor clear.
why: The avoidance then takes the least bad one, which SAFETY STOP may still cut.
try: Crowd a junction and watch this count.
```

```card id=i4sim.hud.park_wait
title: Park wait
what: Movers waiting at a staging place for their parking place.
why: PARKING TRAFFIC keeps a return off a place that lies on another mover's route.
try: Switch PARKING TRAFFIC off and on and compare.
```

```card id=i4sim.hud.cross_wait
title: Cross wait
what: Movers waiting before a junction, of the junctions on the floor.
why: JUNCTION TRAFFIC admits one mover at a time, and only with a free exit.
try: Turn on TRAFFIC ZONES under BORDERS to see the junctions.
```

```card id=i4sim.hud.lane_wait
title: Lane wait
what: Movers waiting before a corridor, of the corridors on the floor.
why: CORRIDOR TRAFFIC admits one mover at a time into a one-cell corridor.
try: Load corridor-passing with CORRIDOR TRAFFIC on.
```

```card id=i4sim.hud.exit
title: Exit wait
what: Movers waiting because the exit space behind a junction or corridor is not free.
why: An admission reserves the exit pocket, so a mover never stops inside a zone.
try: Turn on TRAFFIC ZONES and look for the reserved pockets.
```

```card id=i4sim.hud.message
title: Message
what: Why a setting or goal was rejected, on a card at the top that fades.
why: A rejected change changes nothing; the message says what would have broken.
try: Select a mover and Shift + click a forbidden cell.
```

```card id=i4sim.hud.producer
title: Producer inspection
what: The selected producer: its queue, products remaining, tasks done, and BLOCKED.
why: A long queue is a bottleneck; a blocked producer takes no work.
try: Right-click a busy producer to block it and watch the movers reroute.
```

```card id=i4sim.hud.description
title: Scene description
what: What the showcase scene shows.
why: A showcase scene is a small blueprint with its own setup that plays and repeats.
try: Pick another in BLUEPRINTS: the scenes come after NEW FLOOR, OPEN A FILE and your own floors.
```

```card id=i4sim.hud.run
title: Run
what: Starts the loaded blueprint, which waits paused until then.
why: A paused start lets you set layers and policies before the first tick.
try: Turn on PATHS first, then press RUN.
```

```card id=i4sim.hud.edit
title: Edit button
what: Opens this run's floor in the editor. A run that can go on pauses, and CONTINUE resumes it.
why: A finished run, or one at 0:00 or with a scenario, has RUN only. A shipped floor is copied.
try: Add a mover to a floor that runs, then press CONTINUE.
```

## Layers

The LAYERS section of the debug menu switches what i4sim draws over the floor; keys 1 to 6 switch the first six. A layer lists its parts only while it is on.

```card id=i4sim.layer.grid
title: Grid
what: The cells of the route grid.
why: Routes are planned on this grid with A*, cell by cell.
try: Zoom in on a narrow aisle and count its cells.
```

```card id=i4sim.layer.reservations
title: Reservations
what: The floor each moving mover has reserved: a band that fades with time and ends in an outline.
why: Movers that plan ahead hold a place for a time; without planning the layer is empty.
try: Find two bands that cross and watch which mover passes first.
```

```card id=i4sim.layer.paths
title: Paths
what: Each mover's remaining route and its targets, in its parts.
why: A route is the waypoints A* found; the mover passes them one by one.
try: Block a producer and watch the routes change.
```

```card id=i4sim.layer.routes
title: Routes
what: The line along each mover's remaining route.
why: A mover without progress for 0.5 s replans, and its line jumps.
try: Hold a mover with a right click and watch the others replan.
```

```card id=i4sim.layer.retreat_targets
title: Retreat targets
what: The arrow to where a mover backs out of a corridor.
why: CORRIDOR TRAFFIC sends one of two facing movers back to its entrance room.
try: Load corridor-passing with CORRIDOR TRAFFIC on.
```

```card id=i4sim.layer.passing_targets
title: Passing targets
what: The arrow to a mover's side lane in a predictive pass.
why: Two head-on movers agree which side each takes before they meet.
try: Turn PREDICTIVE PASS on and watch two movers meet.
```

```card id=i4sim.layer.velocity
title: Velocity
what: An arrow from each mover: where it goes, as its share of SPEED.
why: A full arrow is the top speed; a short one a mover that brakes or waits.
try: Watch a mover slow down before a junction.
```

```card id=i4sim.layer.forces
title: Forces
what: The steering forces of every mover, in the parts that are on, as shares of FORCE.
why: Steering adds its parts into one acceleration; the parts show why a mover turns.
try: Turn on only COLLISION and watch two movers pass.
```

```card id=i4sim.layer.seek
title: Seek
what: The force toward the next point of the route.
why: Without neighbors it is the only force, so the mover heads straight on.
try: Watch a lone mover on an open floor.
```

```card id=i4sim.layer.collision
title: Collision
what: The force away from movers the mover predicts to meet.
why: The steering profile decides how it avoids: PROFILE in MOTION.
try: Switch PROFILE and compare this arrow.
```

```card id=i4sim.layer.border
title: Border
what: The force away from walls nearby.
why: It keeps a mover off a wall it would otherwise graze.
try: Watch a mover take a tight corner.
```

```card id=i4sim.layer.predictive
title: Predictive
what: The force toward a predictive passing lane.
why: It shows only while a mover is in a pass that PREDICTIVE PASS agreed.
try: Turn PREDICTIVE PASS on and watch a head-on pair.
```

```card id=i4sim.layer.result
title: Result
what: The sum of the forces, the acceleration the mover takes.
why: The parts can cancel; this arrow is what moves the mover.
try: Compare it with SEEK when a neighbor comes close.
```

```card id=i4sim.layer.aids
title: Aids
what: What steering took into account in the last tick, in its parts.
why: It shows the neighbors and walls a mover read, so a strange turn has a visible cause.
try: Pause when two movers meet and look at ENCOUNTER.
```

```card id=i4sim.layer.encounter
title: Encounter
what: Both movers of an encounter where they are predicted to touch, and the seconds until then.
why: Steering answers the soonest encounter first.
try: Pause before two movers meet and step one tick at a time.
```

```card id=i4sim.layer.wanted
title: Wanted
what: The velocity the mover's steering wants, before the limits.
why: The difference to VELOCITY is what FORCE and the stops cut away.
try: Lower FORCE and compare the two arrows.
```

```card id=i4sim.layer.trail
title: Trail
what: Where the mover was in the last seconds.
why: A trail that doubles back shows a mover that gave way or replanned.
try: Watch a trail at a busy junction.
```

```card id=i4sim.layer.sensing
title: Sensing
what: The range in which a mover looks for neighbors and walls, with what it found.
why: A neighbor outside this range is not avoided at all.
try: Lengthen HORIZON and watch the range grow.
```

```card id=i4sim.layer.all_bodies
title: All bodies
what: Draws the aids of every mover instead of the selected one alone.
why: One mover's aids are readable; all of them show where the floor is crowded.
try: Switch it off and click a mover.
```

```card id=i4sim.layer.borders
title: Borders
what: Walls and traffic zones, in its parts.
why: Walls bound steering; zones are where TRAFFIC admits one mover at a time.
try: Turn on JUNCTION TRAFFIC and watch the zones.
```

```card id=i4sim.layer.walls
title: Walls
what: The border segments movers keep away from.
why: They come from the blocked cells and the floor's edge.
try: Turn on BORDER under FORCES and watch a mover near a wall.
```

```card id=i4sim.layer.traffic_zones
title: Traffic zones
what: Junctions and corridors under traffic control, each with the exit space it reserved.
why: A mover enters a zone only with its exit free, so none stops inside.
try: Turn on JUNCTION TRAFFIC and CORRIDOR TRAFFIC.
```

```card id=i4sim.layer.detection
title: Detection
what: The radius within which a mover predicts conflicts.
why: It grows with SPEED and HORIZON: how far a mover gets before it can react.
try: Change HORIZON and watch the circles.
```

```card id=i4sim.layer.contact_shapes
title: Contact shapes
what: The outline of each mover's collision box.
why: Contacts are counted where these boxes touch.
try: Zoom in on two movers that pass and see the gap between the outlines.
```

## The debug menu

The debug menu ([Controls](https://github.com/SMB-M87/Kinetra-Lab/wiki/I4sim#controls)) has one section open at a time; each row has its own card. Shift+Ctrl or DEBUG opens it; its frame and the SYSTEMS section are every lab's ([debug menu](https://github.com/SMB-M87/Kinetra-Lab/wiki/Launcher-overlays#debug-menu)), and i4sim's rows are these ([controller_menu.cpp](../src/control/controller_menu.cpp)):

| Section | Rows |
| --- | --- |
| SIMULATION | RUNNING, SINGLE TICK, RESTART FLOOR, UPS, FPS, WORKLOAD, ZOOM, FRAME SCENE |
| LAYERS | GRID, RESERVATIONS, PATHS, VELOCITY, FORCES, AIDS, BORDERS, DETECTION, CONTACT SHAPES, each with its parts below it while on; arrows are a share of SPEED or FORCE |
| MOTION | PROFILE, PLANNER (HEAT A*, A*, OFF), RECOVERY, SPEED, FORCE, HORIZON, STEP, RESET PARAMETERS |
| TRAFFIC | CORRIDOR, JUNCTION and PARKING TRAFFIC, PREDICTIVE PASS, MAKE WAY, DEPARTURE CHECK, RIGHT OF WAY |
| SYSTEMS | PREPARE ROUTES, RESOLVE CONTACTS: the [motion systems](https://github.com/SMB-M87/Kinetra-Lab/wiki/I4sim#a-motion-tick) that may be switched off, a debug function |

A row that says LEGACY keeps its setting without effect: PREDICTIVE PASS and RIGHT OF WAY under a profile without them, and those two with RECOVERY, CORRIDOR TRAFFIC and JUNCTION TRAFFIC while the movers plan ahead by reservations.

```card id=i4sim.menu.panel
title: Debug menu
what: The panel of debug rows: time, layers, motion, traffic and systems.
why: Everything here changes the view or the settings, never the blueprint or the seed.
try: Open TRAFFIC and switch one policy on at a time.
```

```card id=i4sim.menu.simulation
title: Simulation
what: Time and view rows: RUNNING, SINGLE TICK, RESTART FLOOR, UPS, FPS, WORKLOAD, ZOOM, FRAME SCENE.
why: The simulation steps in fixed ticks, so slowing it down shows the same run.
try: Pause, then press SINGLE TICK a few times.
```

```card id=i4sim.menu.running
title: Running
what: Whether the simulation runs; off pauses it.
why: A pause stops the ticks, not the drawing: you can still zoom, select and inspect.
try: Pause while two movers meet and look at their FORCES.
```

```card id=i4sim.menu.single_tick
title: Single tick
what: Runs exactly one tick and stays paused.
why: A tick is one STEP, so one press shows how far a mover moves at a time.
try: Turn on VELOCITY and step a mover through a turn.
```

```card id=i4sim.menu.restart_floor
title: Restart floor
what: Restarts the blueprint with the same seed and settings, as R does.
why: The same seed gives the same run, so a change of settings shows its own effect.
try: Restart after switching a traffic policy on, and compare the waits.
```

```card id=i4sim.menu.ups
title: UPS
what: The ticks asked for per wall-clock second.
why: It sets the pace only; the run is the same at any UPS.
try: Raise it until the HUD's first number stops following.
```

```card id=i4sim.menu.fps
title: FPS
what: The frames drawn per second.
why: Drawing and ticks are separate: a low FPS still runs every tick.
try: Lower FPS and see the movers jump but keep their pace.
```

```card id=i4sim.menu.workload
title: Workload
what: Whether the factory opens new products.
why: Without a workload the movers finish their products and park.
try: Switch it off and watch the floor empty.
```

```card id=i4sim.menu.layers
title: Layers
what: What i4sim draws over the floor, one row per layer and its parts.
why: Each layer shows one input of the movers' decisions.
try: Switch the layers on one at a time.
```

```card id=i4sim.menu.motion
title: Motion
what: How movers plan and steer: profile, planner, limits and step.
why: A change replans every route, so it takes effect at once.
try: Switch PROFILE on a busy floor and compare CONTACTS.
```

```card id=i4sim.menu.profile
title: Profile
what: How a mover avoids others: Reciprocal or Original.
why: Each is another steering rule; neither alone prevents contacts.
try: Turn on AIDS, switch to Original and compare.
```

```card id=i4sim.menu.planner
title: Planner
what: How routes are planned: HEAT A*, A*, or OFF.
why: HEAT A* makes busy cells dearer; OFF steers straight at the goal and gets stuck in pockets.
try: Choose OFF on a floor with walls.
```

```card id=i4sim.menu.recovery
title: Recovery
what: Plans a route around blocked cells for a mover without progress.
why: A mover pressed against a corner finds a way out instead of waiting.
try: Switch it off and look for movers stuck at corners.
```

```card id=i4sim.menu.speed
title: Speed
what: The movers' top speed, in millimeters per second.
why: A faster mover needs more room to brake, so DETECTION grows with it.
try: Raise SPEED and watch the detection circles.
```

```card id=i4sim.menu.force
title: Force
what: The largest acceleration steering may take.
why: A low force makes wide turns and long stops.
try: Halve FORCE and watch a mover overshoot a corner.
```

```card id=i4sim.menu.horizon
title: Horizon
what: How far ahead, in seconds, a mover predicts conflicts.
why: Too short reacts late; too long avoids movers that would never meet.
try: Turn on DETECTION and change HORIZON.
```

```card id=i4sim.menu.step
title: Step
what: Simulation steps per simulated second; UPS follows it.
why: A finer step simulates the same factory more finely and costs more ticks.
try: Double STEP and compare CONTACTS.
```

```card id=i4sim.menu.reset_parameters
title: Reset parameters
what: Sets SPEED, FORCE, HORIZON and STEP back, and switches every system on.
why: The defaults are the measured ones.
try: Change a few values, then reset.
```

```card id=i4sim.menu.traffic
title: Traffic
what: The traffic policies; PROFILE sets which of them start on.
why: A policy sets a stop line or a temporary target; steering still drives.
try: Switch on JUNCTION TRAFFIC and watch CROSS WAIT.
```

```card id=i4sim.menu.corridor_traffic
title: Corridor traffic
what: Admits one mover at a time into a one-cell corridor, and backs one of two facing movers out.
why: Two movers entering a corridor together block each other.
try: Load corridor-passing and turn on RETREAT TARGETS.
```

```card id=i4sim.menu.junction_traffic
title: Junction traffic
what: Admits one mover at a time into a one-cell crossing, only with a free exit.
why: First come, first served: no mover stops inside, so the crossing never locks.
try: Turn on TRAFFIC ZONES and watch CROSS WAIT.
```

```card id=i4sim.menu.parking_traffic
title: Parking traffic
what: A return whose parking place lies on another mover's route waits at a staging cell.
why: Parking there would seal in a neighbor about to leave.
try: Switch it on and watch PARK WAIT.
```

```card id=i4sim.menu.predictive_pass
title: Predictive pass
what: Pairs two head-on movers early on checked side lanes; LEGACY where it has no effect.
why: Head-on movers on an open floor otherwise brake in front of each other.
try: Inspect a mover in a pass: PASSING shows PARTNER and PHASE.
```

```card id=i4sim.menu.make_way
title: Make way
what: When a parked or waiting mover blocks a stall, it leaves for a refuge and comes back.
why: A stalled mover would otherwise wait for good; STALL REASON names the blocker.
try: Inspect a stalled mover and read its stall rows.
```

```card id=i4sim.menu.departure_check
title: Departure check
what: A departing mover waits at its holding place while its route runs through a parked one.
why: It waits at most 6 s, so a sealed-in mover still moves and MAKE WAY sees its stall.
try: Compare TOTAL WAIT in the inspector with it on and off.
```

```card id=i4sim.menu.right_of_way
title: Right of way
what: Under Reciprocal, a pushed-back mover gets a window in which the others give way.
why: Two movers nose to nose otherwise lock; COORDINATION in the inspector shows it.
try: Switch it on and watch a head-on pair.
```

```card id=i4sim.menu.systems
title: Systems
what: The motion systems that may be switched off, a debug function.
why: Switching one off shows what it does; the summary then names it.
try: Switch RESOLVE CONTACTS off and watch CONTACTS stay at zero.
```

```card id=i4sim.menu.prepare_routes
title: Prepare routes
what: Follows every route before traffic coordination reads them.
why: Off, each mover follows its route in its own step, after coordination read the old ones.
try: Switch it off with JUNCTION TRAFFIC on.
```

```card id=i4sim.menu.resolve_contacts
title: Resolve contacts
what: Counts contacts that started and pushes touching movers apart.
why: Off, touching movers are neither counted nor pushed apart.
try: Switch it off and see that nothing changes as long as CONTACTS stays 0.
```

```card id=i4sim.menu.zoom
title: Zoom
what: How far the camera is zoomed in.
why: The world is in millimeters; zoom only changes how many pixels a millimeter takes.
try: Zoom in on a junction with the wheel.
```

```card id=i4sim.menu.frame_scene
title: Frame scene
what: Fits the whole floor in the window, as F does.
why: The camera keeps its place otherwise, also when a mover leaves the view.
try: Zoom in far, then press it.
```

## The inspector

Click a mover to inspect it; Shift + right click inspects without holding it.

```card id=i4sim.inspector.panel
title: Inspector
what: The selected mover's route, passing plan, state, stall diagnosis and motion settings.
why: These are the values the simulation decided with in the last tick.
try: Pause and step one tick while watching STATE.
```

```card id=i4sim.inspector.close
title: Close inspector
what: Clears the selection and closes the inspector.
why: Only a selected mover is inspected, so closing it ends the selection.
try: Close it and select another mover.
```

```card id=i4sim.inspector.lock
title: Locked
what: Keeps the camera on the selected mover.
why: The camera follows the drawn mover, so it moves smoothly with it.
try: Lock on a mover and ride along through a junction.
```

## The settings panel

The panel and its rows are every lab's ([settings policy](https://github.com/SMB-M87/Kinetra-Lab/wiki/Launcher-overlays#settings-policy)); each row has its card.

```card id=i4sim.settings.panel
title: Settings
what: The settings panel: what shows, the controls, and where to go.
why: While it is open the simulation waits, so nothing happens unseen.
try: Read SIM CONTROLS for the keys.
```

```card id=i4sim.settings.settings_button
title: Settings button
what: Opens the settings panel, as Ctrl does.
why: The panel pauses the run while it is open.
try: Open it while two movers meet; the scene waits.
```

```card id=i4sim.settings.gif_button
title: GIF button
what: Saves the last ten seconds on screen as a GIF; F9 does the same.
why: The lab keeps those frames while you watch, so you press after something has happened.
try: Press it and read in the note where the file is.
```

```card id=i4sim.settings.debug_button
title: Debug button
what: Shows or hides the debug menu, as Shift + Ctrl does.
why: The menu changes the view and the settings, never the blueprint.
try: Open it and switch a layer on.
```

```card id=i4sim.settings.view
title: View
what: Shows the world from straight above (2D), tilted (2.5D) or in perspective (3D); TAB switches.
why: Only the camera moves; the movers run the same in every view.
try: Press TAB to see a producer stand above the movers beside it.
```

```card id=i4sim.settings.statistics
title: Statistics
what: Shows or hides the two HUD lines at the bottom.
why: Hidden, they still keep their place, so the message does not jump.
try: Switch it off for a clean screenshot.
```

```card id=i4sim.settings.debug_mode
title: Debug mode
what: Draws the selected layers, or none.
why: The layers keep their selection while hidden.
try: Switch it off and on: the same layers come back.
```

```card id=i4sim.settings.frame_times
title: Frame times
what: Shows a graph of how long each recent frame took.
why: A spike is a frame that came late; ticks still run on time.
try: Switch it on and raise UPS.
```

```card id=i4sim.settings.calm_mode
title: Calm mode
what: Shows the floor without flashes, screen shake or quick fades.
why: Flashes and fast motion can cause discomfort or seizures; the movers still move as before.
try: Turn it on, then open another lab: it stays on for the run.
```

```card id=i4sim.settings.sound
title: Sound
what: Plays short sound effects, at a low volume.
why: Clicks sound when a button takes them; the movers run the same either way.
try: Turn it off, then open another lab: it stays off for the run.
```

```card id=i4sim.settings.volume
title: Volume
what: Sets how loud every sound plays, from 0 (silent) to 1; it starts at 0.3.
why: Softer clicks, the same clicks; the movers run the same at any volume.
try: Drag it to 0: everything is silent while SOUND stays on, and it holds for the run.
```

```card id=i4sim.settings.data_folder
title: Data folder
what: Names the folder where the launcher keeps your settings, Dotio's records and your scene files.
why: They are plain files: copy the folder to the same place on another computer to take them along.
try: Press it to read how to move or forget them.
```

```card id=i4sim.settings.export
title: Export
what: Downloads everything this browser keeps for Kinetra-Lab as one file.
why: A browser keeps its data for itself; a file carries it to another browser or computer.
try: Export, then choose IMPORT in another browser.
```

```card id=i4sim.settings.import
title: Import
what: Takes a file of EXPORT, or a scene file of Demo, from your computer.
why: It replaces what this browser keeps under the same names, then the page starts again.
try: Import the file you exported elsewhere.
```

```card id=i4sim.settings.this_browser
title: This browser
what: Says whether this browser keeps your data or may clear it, and how much there is.
why: A browser may clear a page's data to make room, a phone's soonest, unless it agreed to keep it.
try: Press it to read what this browser answered, then EXPORT a copy.
```

```card id=i4sim.settings.sim_controls
title: Sim controls
what: The keys and clicks that drive the simulation.
why: Every control is also a row or a button, so the keys are shortcuts.
try: Press Space to pause and R to restart.
```

```card id=i4sim.settings.debug_controls
title: Debug controls
what: The keys of the debug menu: layers, UPS and the workload.
why: 1 to 6 switch the first six layers without opening the menu.
try: Press 3 to switch PATHS.
```

```card id=i4sim.settings.blueprints
title: Blueprints
what: Back to the blueprint screen, to load another blueprint or scene.
why: A blueprint is the whole factory, so another one starts a new simulation.
try: Pick a showcase scene, one of the first cards.
```

```card id=i4sim.settings.resume
title: Resume
what: Closes the panel and lets the run go on.
why: The run waited while the panel was open.
try: Close the panel with Ctrl too.
```

```card id=i4sim.settings.exit
title: Exit
what: Ends the program.
why: A run is not saved: a blueprint and a seed give the same run again.
try: Restart with the same seed and see the same run.
```

## The end report

```card id=i4sim.report.button
title: Report button
what: Opens the run's report so far, as P does; the run waits under it.
why: A run without a time cap never ends by itself, so the report is there on request too.
try: Open the report after a few minutes, then again later, and compare.
```

```card id=i4sim.report.screen
title: End report
what: Products finished, throughput, the busiest places, the longest waits and the stalls.
why: Batch mode writes the same numbers to summary.json. The top says when the floor changed.
try: Run a blueprint to its time cap, or press P at any moment.
```

## Disruptions

```card id=i4sim.disruption.chip
title: Disrupt
what: B breaks a mover, stops a producer, closes an aisle or undoes it. U rushes an order.
why: A disruption is recorded at a tick boundary, so the same run with it repeats exactly.
try: Tap free floor to pick an aisle, close it and watch the routes go around.
```

```card id=i4sim.disruption.recovery
title: Recovery
what: The last disruption, its throughput against the minute before, and when it was back.
why: Back means nine tenths of the earlier throughput; the report and summary.json agree.
try: Break a mover, repair it half a minute later, and wait until it says back.
```

## Side by side

```card id=i4sim.compare.button
title: Compare
what: Opens the list of settings to compare this run with, as C does; while comparing it reads END.
why: One seed, two runs: they differ only by the chosen setting and what it needs.
try: Compare with GUARANTEED AVOIDANCE and watch the collisions between the halves.
```

```card id=i4sim.compare.chooser
title: Compare with
what: One setting that B turns the other way; START restarts both runs at tick 0 on the same seed.
why: Only runs started together compare; the guarantee needs RECIPROCAL, so a tag may name two.
try: Pick a row with a click or a tap, then START or Enter.
```

```card id=i4sim.compare.view
title: Side by side
what: A on one side, B on the other, and their numbers between them; the better value is bright.
why: Both runs advance tick for tick, so at every moment they have run equally long.
try: Drag or pinch in either half: both move together.
```

## The floor editor

The editor opens from NEW FLOOR on the blueprint screen; its state without drawing is [floor_draft.h](../include/i4sim/control/floor_draft.h), its screen [floor_editor.cpp](../src/presentation/floor_editor.cpp).

```card id=i4sim.editor.edit
title: Edit
what: You are editing: the floor stands still, and nothing runs until you press RUN or CONTINUE.
why: A floor is easier to change while nothing moves on it.
try: Change one thing, press RUN and look.
```

```card id=i4sim.editor.name
title: The floor's name
what: The floor you are making, and whether it is saved.
why: Every change saves it by itself. When that fails, this line says why, and i4sim tries again.
try: Make one change and read what stands beside the name.
```

```card id=i4sim.editor.paused
title: The run is paused
what: When you paused the run. Movers and orders stay where they are until you press CONTINUE.
why: The floor changes under a run that keeps its orders. Only the floor is saved, not the run.
try: Draw a wall where the movers drive, then press CONTINUE.
```

```card id=i4sim.editor.stopped
title: The run stopped
what: When you stopped the run. Every mover is back at its start, and nothing of that run is kept.
why: A run that is over or that plays a scenario cannot go on, so the next one starts at 0:00.
try: Change one thing and press RUN FROM 0:00.
```

```card id=i4sim.editor.pieces
title: Pieces
what: Everything you can put on the floor: four kinds of station, movers and walls.
why: An order visits stations in a fixed sequence, so most floors need all four kinds.
try: Choose one and click an empty cell.
```

```card id=i4sim.editor.kuka
title: Kuka
what: A robot that places the housing and the trimmer.
why: Every order starts with a housing, so without a Kuka no order can start.
try: Add a second Kuka and compare how many orders finish.
```

```card id=i4sim.editor.staubli
title: Staubli
what: A robot that places the lever and the card.
why: Only it places the card, which every personalized order needs.
try: Put it far from the Viper and watch the drive between them.
```

```card id=i4sim.editor.viper
title: Viper
what: A robot that personalizes the card.
why: Only personalized orders visit it; without one they never finish.
try: Delete it and read the list of problems.
```

```card id=i4sim.editor.manuel
title: Manuel
what: A place where a person places the lever and takes the finished product off.
why: Every order ends here, so a queue at Manuel holds up the whole floor.
try: Add a second one next to a busy Manuel.
```

```card id=i4sim.editor.mover
title: Mover
what: A vehicle that carries one order at a time from station to station.
why: Too few leave stations waiting; too many get in each other's way.
try: Double the movers and see whether twice as many orders finish.
```

```card id=i4sim.editor.wall
title: Wall
what: A closed cell that no mover can cross.
why: Walls make corridors, and a corridor of one cell lets one mover through at a time.
try: Choose WALL and drag over the floor to draw a line.
```

```card id=i4sim.editor.stop
title: The stop of a station
what: The square where a mover stands while its station works.
why: No other piece can stand here, and a mover must be able to reach it.
try: Select a station and press TURN: its stop moves to another side.
```

```card id=i4sim.editor.mark
title: A problem
what: A red cell: something about this piece stops orders, and the list says what.
why: RUN works anyway, so you can see what goes wrong.
try: Read the list of problems, then move the piece or the wall.
```

```card id=i4sim.editor.floor
title: The floor
what: Your floor from above. Click to place or select, drag to move, two fingers or wheel to zoom.
why: A station works only when a mover can drive to its stop.
try: Drag a station to another cell.
```

```card id=i4sim.editor.columns
title: Width of the floor
what: Takes one column of cells away on the right, or adds one.
why: A wider floor gives movers room to pass and stations room to stand apart.
try: Take a column away: what no longer fits goes, and UNDO brings it back.
```

```card id=i4sim.editor.rows
title: Depth of the floor
what: Takes one row of cells away at the bottom, or adds one.
why: Room between the stations is where movers pass and wait.
try: Add two rows and draw a corridor in them.
```

```card id=i4sim.editor.size
title: Size of the floor
what: How large the floor is: its columns and rows of cells. A wide window also gives millimeters.
why: A floor has at most 10000 cells.
try: Make it one column wider.
```

```card id=i4sim.editor.undo
title: Undo
what: Takes back your last change; a whole drag or wall line is one change. Ctrl+Z does the same.
why: You can try anything: the last 100 changes come back.
try: Delete a station and press UNDO.
```

```card id=i4sim.editor.redo
title: Redo
what: Makes the change again that UNDO took back. Ctrl+Y does the same.
why: Going back and forth shows what one change did.
try: Press UNDO, then REDO, and watch the floor.
```

```card id=i4sim.editor.run
title: Run
what: Starts your floor. It reads RUN ANYWAY while the list shows problems.
why: A floor without a problem in the list can still get stuck: the list does not find everything.
try: Run it for a minute, then come back with EDIT in the top bar.
```

```card id=i4sim.editor.continue
title: Continue
what: Goes on with the paused run on the floor as it is now: same clock, same orders, same movers.
why: You see what one change does to a floor at work, without a wait until it is busy again.
try: Copy the station with the longest queue, then press CONTINUE.
```

```card id=i4sim.editor.from_start
title: From 0:00
what: Starts your floor again at 0:00, with every mover at its start. The paused run is gone.
why: Two floors compare fairly only when both runs start at the beginning.
try: Change one thing, press it and read the report after the same time.
```

```card id=i4sim.editor.piece
title: The selected piece
what: What you selected, what it does, and what you can do with it.
why: The yellow outline shows the piece; a station's dashed square shows where a mover stops.
try: Click another piece.
```

```card id=i4sim.editor.deletion
title: What a deletion does
what: What happens to the orders at this piece of a paused run when you delete it.
why: No order gets lost: it goes to another station or mover, or waits until one can take it.
try: Select a busy station and read where its orders go before you delete it.
```

```card id=i4sim.editor.turn
title: Turn
what: Puts the stop of this station on its next free side.
why: A stop in a quiet place keeps a waiting mover out of the way.
try: Turn a station until its stop points into a corridor.
```

```card id=i4sim.editor.copy
title: Copy
what: Puts a second one on the nearest free cell and selects it.
why: Two of the same station share the work.
try: Copy the station with the longest queue.
```

```card id=i4sim.editor.delete
title: Delete
what: Takes this piece off the floor. The Delete key does the same.
why: UNDO brings it back.
try: Delete a wall and see which way the movers choose.
```

```card id=i4sim.editor.close
title: Close
what: Lets go of the selected piece and closes its card.
why: Without a selection the list of problems has more room.
try: Close it and look at the whole floor.
```

```card id=i4sim.editor.problems
title: Problems
what: What the editor found that keeps orders from finishing. Red blocks a piece, yellow misses one.
why: The list finds the common mistakes, not all of them, and you can always run.
try: Draw walls around a station and read the list.
```

```card id=i4sim.editor.show
title: Show this problem
what: Moves the floor so that you see the cell with this problem.
why: On a large or zoomed floor the cell can be out of sight.
try: Click it and look for the red cell.
```

```card id=i4sim.editor.status
title: What is on the floor
what: Stations, movers and problems; in a wide window also walls, or the orders of a paused run.
why: The numbers explain a run: one Viper for six movers is soon a queue.
try: Copy a mover and watch the number.
```

```card id=i4sim.editor.leave
title: Blueprints
what: Back to the list of floors, with yours once you changed something. A paused run ends here.
why: A floor you only looked at is not saved, so the list holds no copies of the first floor.
try: Go back and find your floor right after OPEN A FILE.
```

```card id=i4sim.editor.back
title: Editor
what: Back to the editor, with the same floor, the same selection and everything you can undo.
why: Change, run, look, change again: that is how a floor gets better.
try: Move the station with the longest queue and run again.
```

```card id=i4sim.editor.exit
title: Exit
what: Ends the program. A floor that is saved is there again the next time.
why: A floor that is not saved is lost. The line beside its name in the editor says which it is.
try: Read that line before you press it.
```

## The rest of the screen

```card id=i4sim.hud.help
title: Help
what: Turns explain mode on or off.
why: Explain mode only reads the pointer, so the factory keeps running while it is on.
try: Rest the pointer on a mover for a moment.
```

```card id=i4sim.hud.frame_times
title: Frame-time graph
what: How long each recent frame took, newest at the right.
why: A steady line is smooth motion; a spike is a frame that came late.
try: Raise UPS and look for spikes.
```

```card id=i4sim.screen.new_floor
title: New floor
what: Opens the editor with a small floor that already runs.
why: You start from something that works and change it, instead of from an empty floor.
try: Open it and press RUN before you change anything.
```

```card id=i4sim.screen.open_file
title: Open a file
what: Makes a floor of your own from a blueprint file. You can also drop the file here.
why: SAVE AS FILE on a floor's panel makes such a file, so you can swap floors.
try: Save a floor as a file and open it again.
```

```card id=i4sim.screen.own
title: Your floor
what: A floor you made, the one you changed last first.
why: Every change saves it, so it is as you left it. When that fails, its card says why.
try: Open it, then run it or go on editing.
```

```card id=i4sim.screen.broken
title: A floor that cannot be opened
what: A saved floor that i4sim cannot read, with the reason and its file.
why: i4sim never changes or deletes such a file, so nothing is lost.
try: Open it with the newer Kinetra-Lab that made it.
```

```card id=i4sim.floor.panel
title: One floor
what: The floor as it is now, and what you can do with it.
why: Looking before you start saves you a run of the wrong floor.
try: Compare the pictures of two floors.
```

```card id=i4sim.floor.run
title: Run
what: Loads this floor in the factory.
why: A run shows how many orders the floor finishes.
try: Run it and read the workload.
```

```card id=i4sim.floor.edit
title: Edit
what: Opens this floor of yours in the editor.
why: Each change is saved in the same floor.
try: Move one station and run it again.
```

```card id=i4sim.floor.copy
title: Edit a copy
what: Makes a floor of your own from this one and opens it in the editor.
why: The floors that come with i4sim never change. A scenario stays out of the copy.
try: Copy a large floor and close one of its aisles.
```

```card id=i4sim.floor.rename
title: Rename
what: Gives your floor another name. This needs a keyboard.
why: MY FLOOR 7 says little once you have ten of them.
try: Name it after what you are trying.
```

```card id=i4sim.floor.name
title: The new name
what: Type the name, at most 30 characters. Enter keeps it, Esc does not.
why: Two of your floors cannot have the same name.
try: Name it after what you changed.
```

```card id=i4sim.floor.save_file
title: Save as file
what: Saves this floor as a blueprint file in your Downloads folder.
why: Anyone with i4sim can drop the file on this screen and has your floor.
try: Send the file to somebody and compare your runs.
```

```card id=i4sim.floor.delete
title: Delete
what: Asks whether this floor of yours may go. This press deletes nothing yet.
why: A deleted floor cannot come back, so KEEP IT takes this place.
try: Press it, then KEEP IT.
```

```card id=i4sim.floor.delete_it
title: Delete it
what: Deletes this floor for good and goes back to the list.
why: Your other floors and the floors that come with i4sim stay.
try: Delete a copy you no longer need.
```

```card id=i4sim.floor.keep
title: Keep it
what: Keeps the floor and brings the other rows back.
why: It stands where DELETE was, so a double press never deletes.
try: Press the same place twice: the floor stays.
```

```card id=i4sim.floor.close
title: Close
what: Back to the list, with nothing changed.
why: Esc does the same.
try: Close it and open another floor.
```

```card id=i4sim.screen.blueprint
title: Blueprint
what: A factory layout: floor, grid, movers, producers and forbidden zones.
why: It loads paused behind RUN, so you can set layers and policies first. You can also edit a copy.
try: Open 3840x2400, then press RUN twice.
```

```card id=i4sim.screen.scene
title: Showcase scene
what: A small blueprint whose scenario plays and repeats as soon as it loads.
why: Its description on the HUD says what to watch. You can also edit a copy of its floor.
try: Press RUN and read the line above the statistics.
```

```card id=i4sim.screen.launcher
title: Launcher
what: Leaves i4sim for the launcher.
why: Each lab is its own session; the launcher starts another.
try: Go back and start Demo.
```

```card id=i4sim.screen.exit
title: Exit
what: Ends the program.
why: Your saved floors stay. A floor whose card says that it is not saved is lost.
try: Start i4sim again with the same seed.
```

## Colors

Every set of colors that carries meaning stays apart for every color vision, which `palette_tests` checks ([#501](https://github.com/SMB-M87/Kinetra-Lab/issues/501)): the arrows on a mover (seek bluish green, collision vermilion, border orange, predictive reddish purple, result white, velocity sky blue, Okabe-Ito hues from the theme), together with the parts of AIDS (encounter green, wanted lavender, trail gray, sensing cream) the route and targets (route blue, retreat mauve, passing purple) and the mover's gray body, all drawn from the same mover; a mover's states; the producers with a blocked one in salmon, beside the route that ends at one; and the traffic zones with the route and targets in them. The end report's picture of the busy cells runs from the floor's color to orange in OKLab, so a busier cell is lighter under every vision. RESERVATIONS gives the movers the theme's eight category colors in turn and mixes each towards the floor's color with the time ahead. Only at full strength, in the outlines, do these eight stay apart for every color vision, which Kinetra's `color_vision_tests` checks. The faded bands do not, so follow a band to its mover or its outline to see whose it is; with more than eight movers a color repeats.
