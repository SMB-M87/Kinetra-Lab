# i4sim

A local C++20 factory simulation, ported from the C# Industry 4.0 reference. Movers carry products between producers on a grid floor, and optional traffic policies keep them from blocking each other. It runs as a graphical session, from the bundled launcher or on its own, and as a batch program without a window. People use it to watch and compare motion and traffic policies; the [optimization issues](https://github.com/SMB-M87/Kinetra-Lab/issues?q=is%3Aissue+label%3Aarea%3Ai4sim) build on those results.

## Table of contents

- [Purpose and scope](#purpose-and-scope)
- [Build and run](#build-and-run)
- [Controls](#controls)
- [On screen](#on-screen)
- [Concepts](#concepts)
- [Structure](#structure)
- [How it works](#how-it-works)
- [Invariants and contracts](#invariants-and-contracts)
- [Changing this module](#changing-this-module)
- [Tests](#tests)
- [Provenance and differences](#provenance-and-differences)
- [Open points](#open-points)

[Parent guide](../README.md) · [Project overview](../../README.md) · [Documentation index](../../docs/README.md)

## Purpose and scope

i4sim answers one question: how does a fleet of movers behave on a given factory layout under a given steering profile and set of traffic policies? It loads a JSON blueprint, generates a product workload, and reports throughput, contacts and waiting.

The reusable mechanisms (weighted grid, A*, steering, reciprocal avoidance, contacts, the traffic gate, route following, stall detection, the launcher menu and overlays) live in [Kinetra](../../external/Kinetra/README.md); i4sim chooses when and with which values to use them. The exact rules of every policy are in the [factory simulation architecture](../../docs/factory-simulation-architecture.md), the file formats in the [blueprint guide](blueprints/README.md), the suites, benchmark and experiments in the [test guide](tests/README.md).

## Build and run

Every build needs nlohmann JSON (3.11+, `nlohmann-json3-dev` on Debian); the graphical session also SDL2 and OpenGL. From the repository root:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j2
./build/kinetra --variant i4sim
./build/kinetra_i4sim --blueprint labs/i4sim/blueprints/3840x2400.json --run --ups 200
./build/kinetra_i4sim --blueprint labs/i4sim/blueprints/3840x2400.json --ticks 1000000 --seed 42 --output /tmp/i4sim-results
```

The session opens on the **blueprint screen**, the catalog that CMake copies to `i4sim-blueprints/` beside each executable; a blueprint loads paused behind a RUN button. Its SHOWCASE page lists the [showcase scenes](blueprints/README.md#showcase-scenes), small blueprints whose `scenario` section makes them play and repeat as soon as they load. Batch mode needs no window and builds with `KINETRA_LAB_BUILD_RUNTIME=OFF`.

| Option | Effect |
| --- | --- |
| `--blueprint FILE`, `--blueprints DIR` | Load one file (and apply its `scenario`); use another catalog |
| `--ticks N`, `--seed N` | Batch mode: run up to N ticks (at most 100,000,000, or until the time cap) with this workload seed (default 42) |
| `--output DIR`, `--inspect MOVER` | Batch mode: write `summary.json`; write the inspector of one mover as one JSON object per tick |
| `--run`, `--ups N`, `--frames N` | Graphical: start every blueprint running, at N ticks per second (1 to 1,000,000); stop after N frames |

## Controls

Ctrl or SETTINGS opens the modal settings panel, with BLUEPRINTS back to the blueprint screen; Shift+Ctrl or DEBUG the debug menu ([controller_menu.cpp](src/control/controller_menu.cpp)):

| Section | Rows |
| --- | --- |
| SIMULATION | RUNNING, SINGLE TICK, UPS, FPS, WORKLOAD |
| LAYERS | GRID, HEATMAP, PATHS, VELOCITY, FORCES, AIDS, BORDERS, DETECTION, CONTACT SHAPES, each with its parts below it while on; arrows are a share of SPEED or FORCE |
| MOTION | PROFILE, PLANNER (HEAT A*, A*, OFF), RECOVERY, SAFETY STOP, SPEED, FORCE, HORIZON, STEP, RESET PARAMETERS |
| TRAFFIC | CORRIDOR, JUNCTION and PARKING TRAFFIC, PREDICTIVE PASS, MAKE WAY, DEPARTURE CHECK, RIGHT OF WAY |
| SYSTEMS | PREPARE ROUTES, RESOLVE CONTACTS: the [motion systems](#a-motion-tick) that may be switched off, a debug function |

| Input | Action |
| --- | --- |
| Space / P, R, G | Pause or run; restart with the same seed and settings; toggle the workload |
| Q / E | Halve / double the ticks per second |
| 1–6 | Toggle the Grid, Heatmap, Paths, Forces, Borders and Detection layers (Debug Mode) |
| WASD / arrows, wheel or pinch, F | Pan, zoom (Debug Mode), fit the floor |
| Left / right click | Inspect a mover or producer / also hold the mover or block the producer; Shift + right click only inspects |
| Shift + left click | Send the selected mover there as a manual goal |
| Escape / M | On the blueprint screen, leave i4sim |
| Touch: left stick | Pan |
| Touch: pause and `R` buttons | Pause or run; restart |
| Touch: tap | As a left click: inspect, or press RUN |

i4sim reads its actions through its own bindings (`i4sim::bindings()`: the Lab's move, and the keys above, written out) and Kinetra's on-screen controls (`kinetra::ui::TouchControls`, `i4sim::touch_controls()`). The controls show from the first touch until a key or the mouse is used again; while they show, all the HUD's text moves from the bottom left to the bottom middle, between them, scaled down where it would not fit (in a narrow portrait window the statistics get small: there is no lower bound, as the lines would otherwise run under the controls), and the hint strip stays above them; a long message starts at the left of that room and wraps at its right. Debug Mode, the debug menu, the layers and the inspector stay mouse and keyboard; a finger that lands on the debug menu or the inspector reaches neither the floor nor a touch control below the panel, and a tap beside them plays as anywhere else. The blueprint screen reads Kinetra's overlay actions: back (Escape) or menu (M) leaves, and on its error page confirm (Enter or Space) retries.

Every time the HUD and the inspector show is in simulated seconds, never in ticks: i4sim has a real scale, and its step is a numerical choice that must not show in what it measures (the HUD's TIME and contact DURATION, the inspector's waits, contact time and when a stall was detected). Labs without a scale, Demo and Dotio, may count in ticks. A setting or goal the simulation rejects shows its reason as a red message and changes nothing. The inspector shows the selected mover's state, route, forces, passing plan and stall diagnosis; LOCKED keeps the camera on it. The AIDS layer shows what its steering took into account in the last tick ([`MoverAids`](include/i4sim/simulation/motion_aids.h), [screenshot](../../docs/media/i4sim-aids.png)).

Every set of colors that carries meaning stays apart for every color vision, which `palette_tests` checks ([#501](https://github.com/SMB-M87/Kinetra-Lab/issues/501)): the arrows on a mover (seek bluish green, collision vermilion, border orange, predictive reddish purple, result white, velocity sky blue, Okabe-Ito hues from the theme), together with the parts of AIDS (encounter green, wanted lavender, trail gray, sensing cream) the route and targets (route blue, retreat mauve, passing purple) and the mover's gray body, all drawn from the same mover; a mover's states; the producers with a blocked one in salmon, beside the route that ends at one; and the traffic zones with the route and targets in them. The HEATMAP runs from the floor's color to orange in OKLab, so a busier cell is lighter under every vision.

## On screen

Everything i4sim draws over a loaded blueprint has an explain card: the `?` button at the right of the toolbar turns explain mode on, and resting the pointer on anything for a moment shows what it is, why it behaves so, and what to try. The cards are the blocks in this section, compiled into i4sim by Kinetra's [make_cards.py](../../external/Kinetra/tools/README.md#make_cardspy) into [cards.h](src/cards.h); CI fails when the header is stale. After an edit here, regenerate it:

```sh
python3 external/Kinetra/tools/make_cards.py --root . --out labs/i4sim/src/cards.h \
    --namespace i4sim --function i4sim_cards labs/i4sim/README.md
```

The cards hold static text. A card about a decision names the inspector row that holds its deciding value, because the inspector shows the values the simulation decided with in the last tick, so the explanation stays true when the code changes.

A press on `?` also starts the tour again: the factory, then one step per mechanism, each opening the section of the debug menu it is about and switching on what it shows. The tour starts by itself the first time a blueprint runs, once per launcher run. The hint strip at the bottom left shows one thing to try at a time and goes once it is done or closed; Skip in the tour ends the hints too. What the tour and the hints remember lives in the `GuideMemory` that the launcher keeps for the run (labs/README.md, "Shared Lab code"), so a skipped tour stays skipped across blueprints. The blueprint screen registers its rows and buttons too, but Kinetra's launch menu draws a whole frame of its own, so the `?` button and the cards do not show there yet. A test loads blueprints with every layer, section and policy on and requires that nothing on screen lacks a card (`kinetra_i4sim_explain_tests`).

### The objects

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
what: A parked mover that drives to a refuge to let a stalled one pass, then returns.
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
try: Turn on HEATMAP and see the cells around it warm up.
```

```card id=i4sim.object.blocked_cell
title: Forbidden cell
what: A grid cell no route may use: a wall, a producer or a forbidden zone of the blueprint.
why: A* searches the free cells only, so routes bend around these.
try: Turn on GRID and PATHS and follow a route around a block.
```

```card id=i4sim.object.floor
title: Floor
what: The factory floor of the blueprint, in millimeters.
why: Every rule is in millimeters and seconds, so a finer STEP simulates the same factory.
try: Press F to fit the floor, then zoom in on a junction.
```

### The HUD

The two statistics lines at the bottom show the run's totals and its motion settings; a counter of a policy shows only while the policy is on.

```card id=i4sim.hud.time
title: Time
what: Simulated seconds since the blueprint started.
why: Time is in seconds, never ticks: the step is a numerical choice, not part of the factory.
try: Halve the ticks per second with Q and watch time slow down.
```

```card id=i4sim.hud.ups
title: Ticks per second
what: The ticks per second the clock reached, then the ones asked for.
why: The first number drops when the processor cannot keep up or the run is paused.
try: Press E a few times and see where the first number stops following.
```

```card id=i4sim.hud.contacts
title: Contacts
what: How many times two movers, or a mover and a wall, started touching.
why: A contact counts once when it starts; SAFETY STOP cuts moves so that none should start.
try: Switch SAFETY STOP off on a busy floor and watch this count.
```

```card id=i4sim.hud.duration
title: Contact duration
what: How long movers were in contact, summed over every contact, in seconds.
why: A long contact is a jam; a short one a graze.
try: Compare it with CONTACTS after switching SAFETY STOP off.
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
what: Why a setting or goal was rejected, in red.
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
try: Open BLUEPRINTS and pick another scene under SHOWCASE.
```

```card id=i4sim.hud.run
title: Run
what: Starts the loaded blueprint, which waits paused until then.
why: A paused start lets you set layers and policies before the first tick.
try: Turn on PATHS first, then press RUN.
```

### Layers

The LAYERS section of the debug menu switches what i4sim draws over the floor; keys 1 to 6 switch the first six. A layer lists its parts only while it is on.

```card id=i4sim.layer.grid
title: Grid
what: The cells of the route grid.
why: Routes are planned on this grid with A*, cell by cell.
try: Zoom in on a narrow aisle and count its cells.
```

```card id=i4sim.layer.heatmap
title: Heatmap
what: Free cells tinted by how busy they are.
why: Under HEAT A* a busy cell costs more, so routes spread over the floor.
try: Switch PLANNER between HEAT A* and A* and watch the routes.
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
try: Switch SAFETY STOP off and look for outlines that overlap.
```

### The debug menu

The debug menu ([Controls](#controls)) has one section open at a time; each row has its own card.

```card id=i4sim.menu.panel
title: Debug menu
what: The panel of debug rows: time, layers, motion, traffic and systems.
why: Everything here changes the view or the settings, never the blueprint or the seed.
try: Open TRAFFIC and switch one policy on at a time.
```

```card id=i4sim.menu.simulation
title: Simulation
what: The rows that run time: RUNNING, SINGLE TICK, UPS, FPS and WORKLOAD.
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
what: How a mover avoids others: Improved, Original, RVO experiment or Reciprocal.
why: Each is another steering rule; none alone prevents contacts.
try: Switch to Reciprocal and turn on AIDS.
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

```card id=i4sim.menu.safety_stop
title: Safety stop
what: Cuts every move where it would touch a neighbor or cross a wall.
why: Movers then never touch unless they start touching; each stop is counted.
try: Switch it off and watch CONTACTS rise.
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
what: The traffic policies, each off by default.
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
what: Pairs two head-on movers early on checked side lanes; LEGACY under profiles without it.
why: Head-on movers on an open floor otherwise brake in front of each other.
try: Inspect a mover in a pass: PASSING shows PARTNER and PHASE.
```

```card id=i4sim.menu.make_way
title: Make way
what: When a parked mover blocks a stall, it leaves for a refuge and comes back.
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
try: Switch PROFILE to Reciprocal and watch a head-on pair.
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
try: Switch SAFETY STOP and this off, then look at CONTACT SHAPES.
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

### The inspector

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

### The settings panel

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

```card id=i4sim.settings.debug_button
title: Debug button
what: Shows or hides the debug menu, as Shift + Ctrl does.
why: The menu changes the view and the settings, never the blueprint.
try: Open it and switch a layer on.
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
try: Pick a scene under SHOWCASE.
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
why: Nothing is saved: a blueprint and a seed give the same run again.
try: Restart with the same seed and see the same run.
```

### The rest of the screen

```card id=i4sim.hud.move_stick
title: Move stick
what: Pans the camera the way you push it, at the speed the keys give.
why: It shows on a touch screen from your first touch, and hides when you use a key or the mouse.
try: Push it toward a producer, then tap the producer.
```

```card id=i4sim.hud.pause_button
title: Pause button
what: Pauses the factory and runs it again, as Space does.
why: A pause stops the ticks, not the drawing: you can still tap movers to inspect them.
try: Pause, tap a mover, and read its state.
```

```card id=i4sim.hud.restart_button
title: Restart button
what: Restarts the blueprint with the same seed and settings, as R does.
why: The same seed gives the same run, so a change of settings shows its own effect.
try: Restart after switching a traffic policy on, and compare the waits.
```

```card id=i4sim.hud.help
title: Help
what: Turns explain mode on or off, and starts the tour again.
why: Explain mode only reads the pointer, so the factory keeps running while it is on.
try: Rest the pointer on a mover for a moment.
```

```card id=i4sim.hud.hints
title: Hints
what: One thing to try at a time; it goes once you did it.
why: A hint reads what you did, so it never repeats what you already know.
try: Do what it says and see the next one.
```

```card id=i4sim.hud.frame_times
title: Frame-time graph
what: How long each recent frame took, newest at the right.
why: A steady line is smooth motion; a spike is a frame that came late.
try: Raise UPS and look for spikes.
```

```card id=i4sim.screen.blueprint
title: Blueprint
what: A factory layout: floor, grid, movers, producers and forbidden zones.
why: It loads paused behind RUN, so you can set layers and policies first.
try: Load 3840x2400 and press RUN.
```

```card id=i4sim.screen.showcase
title: Showcase
what: The page of showcase scenes: small blueprints with their own setup.
why: A scene sets its policies and goals itself and repeats, to show one mechanism.
try: Open it and pick corridor-passing.
```

```card id=i4sim.screen.scene
title: Showcase scene
what: A small blueprint whose scenario plays and repeats as soon as it loads.
why: Its description on the HUD says what to watch.
try: Load it and read the line above the statistics.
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
why: Nothing is saved between runs.
try: Start i4sim again with the same seed.
```

## Concepts

| Term | Meaning |
| --- | --- |
| Blueprint | A JSON layout: floor, grid cell size, movers, producers, forbidden zones. A data format: changing a field is a contract change |
| Factory space | Millimeters from the floor's top-left corner, **Y down**. The camera's world has Y up; Kinetra's `flip_y` converts |
| Tick, step, UPS | A tick runs one step of `MotionSettings::steps_per_second` (200, 5 ms, by default). Rules are in seconds, so a finer step simulates the same factory more finely; UPS, ticks per wall-clock second, only sets the pace |
| Mover, route | A rectangular vehicle with a parking place, at most one goal and one product. `Mover::route` is a Kinetra [`RouteFollower`](../../external/Kinetra/docs/engine/navigation.md#route-following) passing waypoints by i4sim's `PassWithinReach` |
| Producer, product, recipe | A station with a processing place and a bounded queue; a product needs a fixed sequence of interactions and keeps one mover until complete |
| Goal source | Who chose a goal (`Mover::goal_source`): `automatic`, `manual`, `parking_staging` or `making_way` |
| Hold, block | The operator's stop for a mover (`Mover::operator_held`) or a producer |
| Route / corridor recovery | A Navigation route around blocked cells for a mover without progress (`MotionSettings::route_recovery`); backing one of two facing movers out of a corridor (`RETREAT`) |
| Zone, exit pocket | A junction or corridor admitted one mover at a time, and the space behind it reserved with the admission |
| Contact | A mover pair, or mover and wall, that starts touching: counted once, its ticks separately |

## Structure

```mermaid
flowchart TD
    Main["main.cpp<br/>arguments, batch loop"] --> Session["FactorySession<br/>frame order, panels"]
    Main --> Simulation
    Session --> Screen["BlueprintScreen"]
    Session --> Controller["FactoryController<br/>input to commands"]
    Session --> Draw["draw_world, draw_hud"]
    Controller --> Blueprint["BlueprintSession<br/>load, restart, run, message"]
    Controller --> View["ViewControl<br/>layers, selection, camera"]
    Controller --> Menu["ControllerMenu<br/>debug-menu rows"]
    Menu --> Blueprint
    Menu --> View
    Blueprint --> Simulation["Simulation<br/>commands, tick order"]
    View --> Simulation
    Draw --> Simulation
    Simulation --> Core["Components<br/>Fleet, Traffic, Production, MotionStep, ..."]
    subgraph headless ["kinetra_i4sim_logic: no window"]
        Controller
        Blueprint
        View
        Menu
        Simulation
        Core
    end
    subgraph presentation ["kinetra_i4sim_presentation"]
        Session
        Screen
        Draw
    end
```

*Takeaway:* everything that decides is headless and tested without a window; the presentation orders a frame, shows panels and draws, and the drawing only reads the simulation.

By [topic](../../external/Kinetra/docs/conventions.md#directory-layout): `simulation/` holds `Simulation`, its data model and its components in `detail/` (listed in the [simulation structure](../../docs/factory-simulation-architecture.md#simulation-structure)); `blueprint/` the loaders; `controller.h` and `control/` the headless controller; `presentation/` the session behind `create_session`.

## How it works

### A frame of the session

`begin_frame` closes a blueprint after BLUEPRINTS and ages the message; the settings panel and debug menu see the input next (an open panel suspends the simulation and ends the frame); `handle_input` maps what is left to commands and runs the ticks; `render` updates the camera and draws.

- **Why a headless controller.** Keys, clicks, messages and the camera fit are rules, tested from a `kinetra::SyntheticInput` in [controller_tests.cpp](tests/controller_tests.cpp).
- **Three parts.** `BlueprintSession` owns the simulation and its scenario (load, close, restart, replay, RUN, pause, rate, step, message); `ViewControl` the view's choices, reading the simulation without commanding it; `ControllerMenu` the rows over both. A selection indexes its simulation, so it is forgotten whenever `BlueprintSession` replaces or closes it.
- **Rows act where the state lives.** Each row is a `kinetra::DebugEntry`, rebuilt every frame; motion rows hand a changed copy of the settings to `configure_motion`, which may refuse it.
- **Drawing between ticks.** Movers are drawn between their last two positions (`Simulation::interpolation()`), so motion stays even at 60 frames and 200 ticks per second.

### A tick of the simulation

`Simulation::tick` opens a product, refreshes the heatmap, runs the parking interlock, moves, advances production, turns the shuttle, observes stalls, advances MAKE WAY and updates waiting counters ([tick order](../../docs/factory-simulation-architecture.md#simulation-structure)). Two choices explain most of the code:

- **One snapshot per tick.** Every decision reads the same positions, in a stable mover order, so a run is reproducible tick for tick.
- **Policies set targets; steering drives.** A traffic policy puts up a stop line or a temporary target that the existing steering follows; it never moves a body. A stop line only brakes, so it never pushes a mover sideways into a neighbor.

### A motion tick

`MotionStep` ([motion_step.h](include/i4sim/simulation/detail/motion_step.h)) runs two of Kinetra's [pipelines](../../external/Kinetra/include/kinetra/simulation/pipeline.h), whose type lists are the order: six systems once a tick, and inside `MoveMovers` eight steps for every mover that moves.

| System or step | What it does |
| --- | --- |
| `RightOfWayAdapter` | Grants and ends rights of way |
| `PrepareRoutes` | With coordination on, follows every route first |
| `SnapshotBodies` | Copies every body with bounds and a spatial index; held, standing and right-of-way movers are fixed in it |
| `CoordinateTraffic` | Corridor recovery, predictive passing and zone admission against the snapshot |
| `MoveMovers` | For each mover in fleet order: `NeighborQuery`, `ChooseTarget`, `MoverSteering`, `Accelerate`, `SafetyStop`, `Advance`, `TrackProgress`, `Arrive` |
| `ContactResolver` | Counts contacts that started and pushes touching bodies apart |

The contexts in [motion_tick.h](include/i4sim/simulation/detail/motion_tick.h) only carry what one system hands the next; state that outlives a tick is a member of its system, held by value, so a copied simulation carries it. With SAFETY STOP on, the steps run in passes over the fleet (#244, D6): every mover up to `Accelerate`, then SAFETY STOP's plan of every move at once, then every mover's cut and `Advance`, then every mover's `TrackProgress` and `Arrive`, so an arrival's snap checks its neighbors where they ended the tick ([safety stop](#safety-stop)). Without it, movers move in turn, each through all its steps, and a replan sees the fleet as it stands then.

**Switching a system off** is a debug function of the SYSTEMS section, never a setting ([switching systems off](../../docs/launcher-overlays.md#switching-systems-off)); `detail::motion_systems` lists every system with its label. Two have a row: off, `PrepareRoutes` lets each mover follow its route in its own step, after coordination read the routes as the last tick left them, and `ContactResolver` neither counts nor resolves contacts (no mover shows one). RIGHT OF WAY and SAFETY STOP have none: their settings are their switches and give the same run. The others hand later systems what they read without a guard (the snapshot and its spatial index, a mover's surroundings), or would leave the last tick's stop lines and controls in force. R and a scene's replay keep the switches, as they keep the settings; RESET PARAMETERS switches every system on again (`kinetra_lab::enable_systems`), and a new blueprint starts with every system on. While one is off, the session's summary ends in ` | systems off: …`; the command line cannot switch one, so `--inspect` records never name one.

Diagnostic forces and aids are computed only when shown and never change a run; under `keep_steering()`, which the controller turns on (about 4 % of the ticks per second), a choice made while paused refills them at once ([`RefillDiagnostics`](../../external/Kinetra/src/simulation/README.md#diagnostics-of-a-paused-simulation)).

### Waiting for a producer

A mover that waited for its producer at its own place in a parking block got shut in by neighbors parking around it, and `test-environment` stopped for good ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-29-i4sim-enclosed-parking)). So a mover with no way out past the parked others has an *enclosed* place (`Fleet::enclosed`): allocation counts it one mover length farther, and while its product waits it holds at a free cell near the producer instead. A departing mover takes a route refined around standing movers (`route_around_boxes`) when there is one. The holding place is the free cell nearest the producer, clear of its processing goal and of other movers and their goals. It is also no passage one cell wide (`FloorPlan::passage_cell`, a free cell closed on both sides along one axis), such as the aisle between two producers on `4320x2400`, where a waiting mover closed the way through.

### Steering profiles

Routes come from A* on the weighted grid, where the heatmap makes crowded cells dearer; a mover without progress for 0.5 s replans. With PLANNER → OFF the route is the destination alone, which suits open floors only: steering cannot leave a concave pocket.

| Profile | How a mover avoids others |
| --- | --- |
| Improved (default) | Priority steering's collision force, then seek-and-avoid with exact rectangular clearance |
| Original | Priority steering alone, as in the reference |
| RVO experiment | Tangent steering around predicted conflicts |
| Reciprocal | Kinetra's reciprocal avoidance, rectangular envelopes, 2 mm clearance; parked and held movers do not cooperate |

Each is an alternative of the `std::variant` `ProfileSteering` ([mover_steering.h](include/i4sim/simulation/detail/mover_steering.h)); none alone prevents contacts.

**Guaranteed avoidance** (`GeometrySettings::guaranteed_avoidance`, [#245](https://github.com/SMB-M87/Kinetra-Lab/issues/245) step 6, off by default; only a bench variant's `geometry` object turns it on) makes Reciprocal keep movers apart by construction with Kinetra's `AvoidanceGuarantee::hard`, and switches SAFETY STOP off whatever its setting says (`safety_stop_on()`): a contact is counted, not cut. Under it each mover's avoidance takes hard constraints beside the ORCA planes: moving movers brake together, parked, held, waiting movers and a right-of-way holder are fixed, and every nearby border is a fixed box, the segment itself, kept the clearance (2 mm) from as a neighbor is, so that no point of it, ends and corners included, comes closer. The border step and the stop lines shape the velocity the avoidance prefers; the hard constraints bound its result, which no border step changes afterwards. The neighbor query reaches as far as the movers' `kinetra::guarantee_bounds()` do, and a mover that arrives snaps to its destination only when its current neighbors leave room, as with SAFETY STOP on. A pair that starts closer than the guarantee allows is counted in `unguarded_solves()` and only kept from closing further.

### Safety stop

On by default. Before any mover moves, every move is cut where it would come within 0.05 mm of a neighbor or cross a border; only the part toward the obstacle is cut, so movers slide along walls. Movers then never touch unless they start touching. Each stop means steering would have let it touch, so stops are counted (`safety_stops()`), logged and exported; every cut, also one of at most 2 mm/s that only keeps a flush mover at the gap, counts in `safety_cuts()`, and the cuts above 2 mm/s, the stop ticks, are the first tier of the [experiments' objective](tests/README.md#experiments). Under Reciprocal it costs no throughput and about 2 % of the ticks per second; Improved locks more often on tight floors, because it got past parked neighbors by touching them ([measurements](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-28-i4sim-no-contacts)).

Every mover first takes its velocity, and `SafetyStop::plan()` then cuts every move at once with Kinetra's `box_pair_time_of_impact` (#244, D6): each pair at the time of impact of its relative move, both movers by the same share on the axis of impact and neither on the axis along which it slides, each border as a fixed box. A mover keeps the smallest share per axis over its pairs and borders, and where that cuts it, the farthest of that and its move along each axis alone, each cut so (the corner rule, which keeps a mover flush against a wall that steers a hair into it from stopping at the corner of the next border). The cuts repeat in rounds, each on the last round's moves, until none changes: then every pair is clear, no mover order decides, and a pair closing at any step stops at the gap. A mover still changing after 16 rounds (`most_pair_rounds`) stands, with every mover that then would be cut; none did in the measured runs. Borders keep their 0.001 mm gap. A mover that moves away from its partner on the axis of impact keeps its move, and the partner closing in is cut against where it ends the step: along that axis the gap changes linearly in the step, so the follower never comes closer than at its end. Rounds that cut every pair whole follow, so every pair still ends clear. Cutting both, as D6 first chose, made a faster follower brake its leader, which cost the RVO experiment 31 % more cut ticks. A SAFETY STOP event names as blocker what cut the axis the move lost the most on. A mover that rounding put a hair inside a neighbor or border on one axis, within the flush, counts as leaving it only once it is out to touching (`kinetra::FlushExit::at_touch`): counted as leaving as soon as it moved away by however little, its move on the other axis could slide it into the obstacle on both axes, a contact with SAFETY STOP on. Until #244's last step, each mover was cut in fleet order against its neighbors where they stood when its turn came, which depended on the order and erred by up to a step's travel.

### Traffic policies

Each is off by default, in DEBUG → TRAFFIC; the exact rules are in the [architecture](../../docs/factory-simulation-architecture.md#execution).

- **Junction and corridor traffic.** Two movers entering a one-cell crossing or corridor together block each other. Each detected junction or straight corridor gets a `kinetra::TrafficGate`: first come, first served, and only with a free exit pocket. Corridor recovery backs one of two movers already facing each other inside out to its entrance room.
- **Predictive passing** (Improved and Reciprocal). Two head-on movers on an open floor brake in front of each other; Kinetra's [`PassingCoordinator`](../../external/Kinetra/docs/engine/navigation.md#predictive-passing) pairs them early on checked side lanes, guarded every tick ([pressure measurements](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-21-i4sim-passing-under-pressure#step-3-measured-result)).
- **Parking traffic.** A return whose parking footprint lies on another mover's route waits at a staging cell, so it cannot seal in a neighbor about to leave.
- **Make way.** When a parked mover blocks a stall, the policy first looks for a checked route around it, else an idle mover leaves for a refuge and returns on a checked route, keeping its product and reservation ([Kinetra's lifecycle](../../external/Kinetra/docs/engine/navigation.md#making-way)); stranded for 1.2 s, it goes back to the factory ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-27-i4sim-make-way), [standstills](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-make-way-standstills)).
- **Departure check.** Where no refined route exists, a departing mover's plain route can run through a parked neighbor. With the check it waits at its holding place for one, at most 6 s, so a sealed-in mover still moves and MAKE WAY can see its stall. When it came (2026-11-27) it raised products and cut waiting by about 40 % under Reciprocal ([measurements](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-27-stall-remedies-in-the-engine)); the stall remedies since have taken that over. The check stays as it is, opt-in and unchanged ([#374](https://github.com/SMB-M87/Kinetra-Lab/issues/374), 2026-12-03): on the lexicographic objective it never loses a tier, it spares Improved its worst jams, and it leaves fewer movers stuck under both profiles. Measured with `kinetra_bench` on 30 seeds of 600 s with 60 s of warm-up on the five standard floors, each profile without the check against itself with it:

  | Without the check, against with it | Tier 1: cuts and contacts, in mover-seconds | Tier 2: products per hour | Tier 3: waiting per goal-hour | Stuck at the end, of 150 runs | Verdict |
  | --- | --- | --- | --- | --- | --- |
  | Reciprocal ([departure-check.json](experiments/departure-check.json)) | +0.7 % [−3.8, +5.8], inconclusive | +0.1 % [−0.3, +0.4], equivalent | −2.9 % [−5.8, 0.0], inconclusive | 13 in 10 runs, against 7 in 7 | inconclusive |
  | Improved ([departure-check-improved.json](experiments/departure-check-improved.json)) | +43 % [−8, +108], inconclusive | 0.0 % [−0.4, +0.3], equivalent | +58 % [+4, +147], worse | 3, against 2 | **worse** |

  No run of either has a contact or an invariant violation. Improved's loss comes from jams the check prevents: on `1680x960+` seeds 11 and 27 wait 114 and 269 mover-seconds without it against 20 and 11 with it, and seed 27 completes 37 products instead of 44.
- **Right of way.** Under Reciprocal, a neighbor whose route runs through a mover's place drives it back, both giving way; two movers nose to nose lock. Kinetra's [`RightOfWay`](../../external/Kinetra/docs/engine/navigation.md#right-of-way) grants a mover that made no route progress for 0.6 s while pushed back or opposed head-on a window of up to 2.4 s in which the others see it as a fixed body; a head-on neighbor steers aside. Original and RVO cannot use it (`LEGACY`) ([head-on](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-29-i4sim-head-on-standstills)).

## Invariants and contracts

- **Its look is its theme.** i4sim's look (`i4sim::theme()` in [theme.h](include/i4sim/presentation/theme.h)) is Calm, tight: a soft amber accent, square corners, no shadow, shorter rows and less padding. The RUN button and the scene description take its colors; the blueprint screen's frame measures with the same theme it draws with. The session hands it to the Runtime at the start of every render (`kinetra_lab::apply_accessibility()`), so Kinetra's overlays follow it wherever the lab starts, and the launcher's registration passes it for the lab's row. Chrome reads `Runtime::theme()`, never a literal color; the world's own colors stay the lab's ([#482](https://github.com/SMB-M87/Kinetra-Lab/issues/482)).
- **Determinism.** The same blueprint, seed, settings and commands give the same run tick for tick; the only randomness is the seeded workload. The [golden and pressure lines](tests/README.md#golden-and-pressure-lines) pin every position, so they need exact floating point (no fast-math, no FMA contraction).
- **No contacts.** With SAFETY STOP on, no move brings movers into touch or across a border. Under guaranteed avoidance, no move brings a pair that started outside the clearance within it, nor a mover within the clearance of a border; what still touches is counted.
- **Units.** Millimeters and seconds outside; `per_tick_settings()` converts them once per settings change into `PerTickSettings`, per step, for the components and Kinetra. Every rule with a time in it is named in seconds in [simulation_constants.h](include/i4sim/simulation/detail/simulation_constants.h) and converts at the default step to exactly the count the factory had before. Every length and speed there, and every one a component holds or passes to Kinetra, is multiplied by the blueprint's `length_scale` (1 for every file), so a floor scaled by a power of two runs bit for bit scaled ([relation](tests/README.md#metamorphic-relations)). The rounding guards among them are not: each is relative to the magnitudes it compares (`kinetra::ToleranceMode::relative`, #244 D7), and Improved's seek and Reciprocal's overlap escape relax their time constants exactly over a step (`kinetra::Relaxation::exact`, D4). Positions are floor coordinates, from the floor's top-left corner; where the floor lies in the world is the blueprint's `origin` ((0, 0) for every file), which only what shows the floor in the world adds, so a floor far from the world's origin simulates as precisely as one at it and a moved floor runs bit for bit ([#381](https://github.com/SMB-M87/Kinetra-Lab/issues/381)). A mover keeps what its float position could not take for its next move (`kinetra::advance`).
- **Views read, commands change.** A component's view (`fleet()`, `traffic()`, `motion()`, ...) is a const reference; only `Simulation`'s commands change state, in tick order. Components hold no references to each other, so copies are deep.
- **Motion tick.** The order is the two type lists; no system references another, and no state outlives a tick in a context.
- **Trips.** `route` follows a trip exactly while the mover is `moving()`; its last waypoint is the destination (within 0.05 mm after a recovery detour). The simulation starts a trip only with a route it found and ends it at arrival; the follower never plans or ends one (`route_settings` in [model.h](include/i4sim/simulation/model.h)).
- **Only goals move goals.** A destination changes only through `Goals`, which cancels what depended on the old one. A queue changes only through `Production::enqueue()` and `dequeue()`, whose count reschedules waiting products.
- **Observation does not decide.** Stall detection, the event log, `FlowMetrics` and drawing change no decision.
- **Controller.** Calls that touch the simulation require `loaded()`; a load, restart or close invalidates `simulation()`. A failed load changes nothing.
- **Layers.** The logic library uses `Kinetra::Simulation` and only `input.h` and `debug.h` of `kinetra_lab` ([Lab boundaries](../../.agents/README.md#lab-boundaries)).

## Changing this module

| To | Change | Test with |
| --- | --- | --- |
| Add a key or menu row | A `FactoryAction` with its keys in `bindings()` and its use in `FactoryController::handle_keys`, or the section's function in `controller_menu.cpp` (a layer also needs `Layer`, `layer_rows` and drawing in `world_view.cpp`) | `controller_tests.cpp`; the graphics suite clicks rows by label |
| Change simulation behavior | The component that owns it | Golden and pressure lines change: print with `KINETRA_PRINT_GOLDEN=1` and explain why in the commit |
| Restructure | Anything | Golden and pressure lines stay identical, and the standard experiment equals its recording ([experiments](tests/README.md#experiments)) |
| Add a motion-tick step | A type with `run(MotionTick &)` or `run(MoverStep &)` in its type list; hand-offs in the context, state as members | As above, plus a `MotionBench` case |
| Add a rule with a time | Seconds in `simulation_constants.h`, converted in `per_tick_settings()` | The step cases, then the convergence experiments |
| Add a setting or policy | `MotionSettings`, its component, `configure_motion`, a row, `scenario.cpp` and the [format](blueprints/README.md#scenario-section-format) | Simulation cases; a scene that shows it becomes a showcase scene |
| Add a blueprint field | `blueprint.cpp` and the blueprint guide; the bundled originals stay unchanged | Loader cases |

Pitfalls: convert Y with `flip_y` at the camera, never in the simulation; divide world-unit line widths by the zoom; the drawing order is the layering. No test is pixel-exact: compare frames saved with `I4SIM_CAPTURE`.

## Tests

The headless suites are `kinetra_i4sim` (rules), `kinetra_i4sim_golden` and `kinetra_i4sim_pressure` (pinned runs), `kinetra_i4sim_contact` (label `soak`: 100,000 ticks without contact on every factory), `kinetra_i4sim_controller`, `kinetra_i4sim_relocation`, `kinetra_i4sim_arguments`, `kinetra_i4sim_bench_adapter` and `kinetra_i4sim_explain` (the explain cards, [On screen](#on-screen)); `kinetra_i4sim_graphics` and `kinetra_smoke:i4sim*` need OpenGL. The [test guide](tests/README.md) describes each.

```sh
cmake --preset release && cmake --build --preset release
ctest --preset release -R '^kinetra_i4sim'
cmake --workflow --preset graphics   # adds kinetra_i4sim_graphics
```

## Provenance and differences

Reference: [SMB-M87/i4sim](https://github.com/SMB-M87/i4sim) at `47230111b69c535d59fda4fe8af90fb7aaa80787`. Five of its blueprints are bundled with only the cap changed (`timeCap` in seconds), `MAS-demonstrator` is the test fixture `test-environment`, and `H` became a showcase scene; MIT attribution is in [LICENSE](LICENSE), and translated engine algorithms carry the [engine license](../../external/Kinetra/LICENSE). Both recipes are implemented: Trimmer with four interactions and TrimmerPersonalized with six, 5 s each. Deterministic ticks replace MQTT and the actors; waypoint paths replace Bezier curves; each mover keeps its own parking place; contacts are episodes instead of a cooldown; one `summary.json` replaces the text logs; `RVODeadlock` became the RVO experiment, and radial-border steering is no mode. Bit-for-bit parity is therefore ruled out.

## Open points

- With every layer on, the debug menu needs about 700 pixels (810 with AIDS).
- A parked mover can still seal an exit that MAKE WAY cannot open; DEPARTURE CHECK only delays the departure into it.
- Predictive passing and RIGHT OF WAY stay off by default: passing is mixed under Improved, and RIGHT OF WAY costs a few products ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-27-stall-remedies-in-the-engine)).
- A free mover whose enclosed place is shut in waits in the aisle, up to 150 s, and RIGHT OF WAY sees a first stall only after a route recovery ([standstills](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-make-way-standstills#open-points)).
- The HUD does not show SAFETY STOP's count, nor which systems are off; only the SYSTEMS rows do.
- Waiting under Original and Reciprocal, and Improved's contacts without SAFETY STOP, still move with the step ([convergence](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-i4sim-convergence-checks#open-points)).
- Improved's convergence (#244): its plain escape switched on and off at the edge of its look ahead and, at 200 steps per second, chattered there in place; it waited about four times as long as at 1600. Improved now avoids with Kinetra's bounded escape (`kinetra::SteerAvoidance::bounded_escape`), with the floor's borders as its walls ([tests](tests/README.md#convergence-checks)). Measured before the switches were removed: at the default step it cut tier 1 by 98 % against the plain escape and kept throughput and waiting; against 1600 steps per second, 400 and 800 converged on tier 1 and throughput, with waiting's interval just past its 20 % margin, and 200 failed on tier 1, 0.075 against 0.005 mover-seconds per run, where a mover inside the clearance of a neighbor moving away from it accelerated toward that neighbor at the limit every step.
- No result pins two orders of a motion tick. Route preparation before the snapshot changes no run today: preparation changes only routes and progress counts, which the snapshot does not read, as a moving mover always keeps a waypoint. An arrival ends its trip's count of ticks without progress ([#363](https://github.com/SMB-M87/Kinetra-Lab/issues/363)), so whether progress is tracked before or after it changes nothing either.
