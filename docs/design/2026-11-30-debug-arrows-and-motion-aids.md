# Debug arrows that read as a share of the limit, and aids that explain motion

Status: implemented · Branch: step 1 `ccr-0a81cc2f-b4z5zb`, Kinetra `feat/proportional-debug-arrows`; step 2 `ccr-e840a28e-m0nysd` in both · Related: [steering force arrows](2026-11-28-steering-force-arrows.md), [roadmap: Aids that explain why an agent deviates](../roadmap.md#next), [Kinetra roadmap: Show the neighbor behind a predicted encounter](https://github.com/SMB-M87/Kinetra/blob/main/docs/roadmap.md#later)

The velocity and force arrows of the debug layers do not say what the user wants to read from them: an arrow has a shortest length, so its length says little; a force at its cap looks like every other force; nothing shows which direction wins; and the arrows grow against the bodies when the camera zooms out. This change gives every arrow one meaning in Demo, Dotio and i4sim, makes its length the share of the agent's own limit, lets it scale with the world, and adds the arrow of the result. A second step adds the aids that explain why an agent deviates: the predicted encounter, the velocity it wants, its trail and its sensing range, and a camera that locks on the selected agent.

## Table of contents

- [Problem](#problem)
- [Goals and non-goals](#goals-and-non-goals)
- [Steps](#steps)
- [Decisions](#decisions)
- [Design](#design)
- [Affected areas](#affected-areas)
- [Test plan](#test-plan)
- [Review](#review)
- [Verification](#verification)
- [Pull request](#pull-request)
- [Open points](#open-points)

[Directory guide](README.md) · [Project overview](../../README.md) · [Documentation index](../README.md)

## Problem

The user's report of 2026-11-30, with what the code shows for each point:

- **Vector and force say the same thing in Dotio.** FORCES draws one arrow per enemy, the velocity change its state applied in the last update (`labs/dotio/src/presentation/presentation.cpp`, `enemy_force`), which points where the velocity points. The push out of the neighbors an enemy overlaps (`Enemy::spatial_partitioning`, `labs/dotio/src/entities/enemy.cpp`) and the approach to a passing target (`Enemy::steer_passing`) change its course too, and nothing draws them apart.
- **A force's length says nothing in Demo.** A force arrow is at least 40 pixels long (`force_arrow`, `external/Kinetra/include/kinetra/view/debug_arrow.h`), and SEEK is the acceleration toward the wanted velocity, which sits at the limit most of the time (`Scene::local_acceleration`, `labs/demo/src/world/scene.cpp`). The parts are drawn, the result is not: `SteerForces::acceleration` is recorded and never shown (`labs/demo/src/presentation/renderer.cpp`, `forces_of`), so no arrow says which direction wins.
- **i4sim has no velocity arrow.** Its VELOCITY and ACCELERATION are bare lines without a head, each with a scale of its own (40 and 100, the four forces 50; `labs/i4sim/src/presentation/world_view.cpp`), so a line's length compares with nothing.
- **Length carries no limit.** A velocity arrow is 0.3 s of motion, but at least 1.5 world units and 24 pixels (`vector_arrow`), so a slow agent and a moderately fast one show the same arrow. No arrow relates to the top speed or the largest acceleration.
- **Zoom changes the picture.** The shortest lengths and every stroke are in screen pixels (`debug_arrow()`), so zoomed out an arrow stays 24 or 40 pixels and grows against the bodies, and zoomed in its 2 or 3 pixel shaft looks thin beside them.
- **Nothing shows why an agent deviates.** An avoidance arrow does not name the neighbor it answers (roadmap item above), and no layer shows the velocity an agent wants, the course it took, or which neighbors it considers.

## Goals and non-goals

Goals of step 1:

1. One meaning per arrow in Demo, Dotio and i4sim: VELOCITY is where the body moves now; the parts of FORCES are what changes that; RESULT, a new part of FORCES, is the change that is applied after all parts and the limit.
2. An arrow's length is the share of the limit: a velocity at the body's top speed and a force at its largest acceleration are one reference length long, half of it is half as long, and no arrow has a shortest length.
3. Arrows scale with the world: at every camera zoom an arrow has the same length and the same strokes in world units, so the picture only grows or shrinks; only a shaft thinner than one pixel is widened to one.
4. Demo and Dotio name the layer VELOCITY, as i4sim does; in i4sim VELOCITY becomes a layer of its own instead of a part of FORCES, and it draws its velocity and its result as arrows in the shared styles.
5. Dotio's FORCES has the parts STATE, PASSING, SEPARATION and RESULT; recording them changes no motion.
6. For the selected agent, enemy or mover, a ring shows where 100% lies while VELOCITY or FORCES is on.

Goals of step 2, detailed with the user on 2026-11-30 ([decisions](#decisions)). In Demo, Dotio and i4sim, for the selected body, or for every body while ALL BODIES is on:

7. ENCOUNTER: a line from the body to the neighbor its steering answers, both bodies outlined where it predicts their first contact, and the time until that contact. In Demo and i4sim the neighbor is the one the solver itself picks: `steer_forces`' nearest hit, `priority_steer`'s earliest predicted overlap, and under reciprocal avoidance, which picks none, the neighbor that touches first at the current velocities within the horizon. Dotio predicts no contact: its ENCOUNTER is the partner of a planned pass, a line and the partner's outline, without a time.
8. WANTED: the velocity the body's steering aims for without neighbors, the arrival toward its target, drawn beside VELOCITY in the velocity style against the same limit.
9. TRAIL: where the body was drawn in the last three simulated seconds.
10. SENSING: the range in which its steering takes neighbors, and a mark on every neighbor it took. In Dotio, which senses only by contact: the four cells of its partition grid that the push out of its neighbors searches, and the enemies it touched.
11. The four aids are parts of one layer row, AIDS, with ALL BODIES as its fifth part.
12. LOCKED: a check in the inspector's title bar keeps the camera centered on the selected body at every zoom; only the view changes. It stays on for the session: another selected body is followed in turn, and when the body goes, the camera returns to what it followed before. GHOST CAMERA wins over it in Demo and Dotio; in i4sim panning by hand, F and FRAME SCENE clear it.
13. In Demo, Shift with a click walks the player to the clicked point and never selects; a click alone keeps what it does (`Scene::select_or_target`, `labs/demo/src/world/scene.cpp`), so the player can be sent while an agent is selected.
14. Kinetra: `SteerForces` and `SteeringForces` carry the encounter and the wanted velocity with every acceleration bit for bit as before, at a cost to a headless run that is measured.

Non-goals:

- Any change of motion: every simulated value stays as it is in all three labs, in both steps.
- The inspector's rows; the numbers there stay as they are.
- `tangent_steer()`, which no lab calls: it names no encounter and no wanted velocity.
- A LOCKED that is saved with the settings: it lasts for the session.

## Steps

| Step | Holds | Branches |
| --- | --- | --- |
| 1 | Goals 1 to 6: the arrow geometry in Kinetra, the three labs, their captures | Kinetra `feat/proportional-debug-arrows`, Lab `ccr-0a81cc2f-b4z5zb` |
| 2 | Goals 7 to 14: the four aids, with the neighbor from Kinetra's solvers; the camera lock, with its check in Kinetra's inspector; Demo's Shift with a click for the player | Kinetra `ccr-e840a28e-m0nysd`, Lab `ccr-e840a28e-m0nysd`, both from `main` after step 1 merged |

## Decisions

Settled with the user on 2026-11-30, in four rounds of forms; the camera lock and the player's click are the user's wishes of the same day, made while reading this document. The user's choice differed from the recommendation only for the steps.

| Decision | Choice | Why |
| --- | --- | --- |
| What the arrows mean | Fixed roles in every lab: VELOCITY, the parts of FORCES, and RESULT (the user's choice, as recommended) | Cause and effect stay side by side; one mode at a time, or forces alone, would hide one of them |
| What an arrow's length means | The share of the limit, without a shortest length (as recommended) | The user wants to read how close a body is to its top speed; a shortest length makes small values lie |
| How arrows behave under zoom | They scale with the world: length, shaft and head are world lengths (as recommended) | The same picture at every zoom; a fixed screen length would reach over the neighbors when zoomed out |
| Which aids | All four: predicted encounter, wanted velocity, trail, sensing range | The user wants as many aids as possible to see why an agent deviates |
| Steps | Two: all of the arrows, then all four aids (recommended: four smaller steps) | The user prefers fewer pull requests to follow |
| For whom the aids draw | The selected body, and one row turns them on for all (as recommended) | A crowd stays readable, and a pattern over the group can still be shown |
| Camera lock: where | A check LOCKED in the title bar of the agent inspector, in step 2 (as recommended) | The user asked for it in the agent overlay; it serves the selected body, as the aids do, and the stack stays at two pull requests |
| Camera lock: what it does | The selected body stays in the middle of the view and zoom stays free; only the view changes, no simulated value | The user wants to follow one agent as if he were it, far zoomed in |
| Camera lock: the player's keys | In Demo and Dotio the player keeps answering its keys, also out of view (as recommended); in i4sim, which has no player, panning by hand clears the check | The lock is a view; stopping the player would change Dotio's game |
| Camera lock: its lifetime | The check is a preference that stays on: another selected body is followed in turn, and when the body goes (killed, asleep, selection cleared) the camera returns to what it followed before | One click per session instead of one per agent |
| Demo: sending the player while an agent is selected | A click keeps what it does (select the agent under the pointer, else command the selected agent, else walk the player); Shift with a click always walks the player and never selects; in step 2 (recommended: a pull request of its own, now) | Nothing the user is used to changes, and the showcases and captures keep their clicks; the user prefers it with the other work on the selection |
| Layer name | VELOCITY in Demo and Dotio, replacing VECTORS | i4sim's name; one name for one thing, and "vector" also describes a force |
| Reference length | One world length per lab, a few times the size of its usual agent: Demo 1.5 units, Dotio 2.4 units (three body radii), i4sim 1.5 times the blueprint's largest mover extent (three half extents) | Arrows of different bodies compare with each other, and a full arrow reaches clear of the body it starts in |
| Which limit is 100% | The body's own limit at that moment: Demo MAX SPEED and ACCELERATION; i4sim SPEED and FORCE per step; Dotio the force of the enemy's state times the movement multiplier and the speed that settles at under friction, the player's own gain and settling speed; a crate, which has no limit, the player's speed (the agent first named the enemies' to the user; the player is what pushes a crate, and the presentation holds the player, not one enemy that stands for all) | The question an arrow answers is how close this body is to what it can do |
| A value above the limit | Drawn at its true length, not clipped | A part before the cap may exceed it, and the excess is what the cap removes |
| A shaft thinner than a pixel | Widened to one screen pixel; no length changes | The rasterizer drops a thinner line, and an arrow must not vanish before its body does |
| Arrows shorter than twice their head | The whole arrow shrinks in proportion, head and shaft | A head longer than the arrow would point past its tip and overstate the value |
| RESULT's look | The force style with a wider shaft and head, white, drawn first, under the parts (the draft said over them) | It is a force like its parts and must stand out among them in every lab's colors; drawn over them it would hide the part that decides it alone, drawn under them that part shows in its own color inside a white edge |
| Dotio's parts | STATE: what the AI state applied; PASSING: the approach to a passing target, which replaces the state's part; SEPARATION: the push out of the neighbors the enemy overlaps, under that name by the user's choice (as recommended; the alternative was CONTACT); RESULT: their sum | These are the three things that change an enemy's velocity in an update besides friction (`Enemy::update`); SEPARATION is the code's own word, and the README says that it is a contact push and no prediction |
| Dotio's taller menu | With FORCES and PATHS both on, LAYERS lists 15 rows and the menu 22, two fewer than i4sim's 24: about 570 pixels from y 32. It covers no control at 1280 × 800 or 1280 × 720; at 1280 × 720 its last row, RESET PARAMETERS, lies over the top of the HEALTH bar, which starts at about y 582, until FORCES or PATHS is switched off or another section is opened | The [review lesson](../wiki/Review-lessons.md#applications) on a panel that grows over an existing screen; a debug menu over a status bar hides no control, and a menu that scrolls is a larger change than these four rows |
| i4sim's rows | ACCELERATION is renamed RESULT (`Layer::acceleration` becomes `Layer::result_force`) and stays the last part of FORCES; VELOCITY moves out of FORCES to a row of its own above it, without a key (keys 1 to 6 keep their layers) | One name and one place for the same thing in every lab: the user missed the velocity in i4sim, where FORCES hid it; the menu keeps its 24 rows |
| The ring | White at 35% opacity, around the selected body only | It must not read as a layer of its own or as the yellow selection marker |
| Internal names | The fields named `vectors` in Demo and Dotio keep their name; only the row's label changes | The fields still hold whether velocity vectors are drawn, and renaming them would touch every test for no change in behavior |
| One design document | Here in Lab, for both steps | Most of the change is in Lab; a stack shares the document of its first branch |

Step 2, settled with the user on 2026-11-30 in two rounds of forms; the user's choice differed from the recommendation only for GHOST CAMERA.

| Decision | Choice | Why |
| --- | --- | --- |
| The neighbor under reciprocal avoidance | The one that touches first at the current velocities within the horizon, from a function of its own, `first_contact()`, which a lab calls only for the bodies it draws (as recommended; the alternative was the neighbor whose constraint binds the chosen velocity most) | ORCA picks no neighbor; a constraint can bind without any contact ahead, and naming it would cost every call of `avoid_collisions` |
| Where ENCOUNTER draws both bodies | Where the solver predicts their first contact (as recommended; the alternative was their closest approach on straight lines) | That is what `steer` and `priority_steer` react to; a closest approach would show a moment neither of them looks at |
| ENCOUNTER and SENSING in Dotio | The partner of a planned pass, and the four partition cells that the push out of neighbors searches with the enemies it touched (as recommended; the alternative was to leave both out of Dotio) | Dotio predicts no contact; these are what its enemies do take into account |
| Where the aids sit in the menu | One layer row AIDS whose parts ENCOUNTER, WANTED, TRAIL, SENSING and ALL BODIES show only while it is on, as FORCES does (as recommended; the alternative was four layer rows and ALL BODIES) | One row when closed, in menus of 22 and 24 rows |
| WANTED | The velocity steering aims for without neighbors: `desired`, the arrival toward the target, from `steer_forces` and `priority_steer`; in Dotio the direction of STATE or PASSING times the speed the enemy settles at (as recommended; the alternative was the velocity a lab hands its solver) | One meaning in every solver; under reciprocal avoidance the velocity handed over is the same arrival |
| TRAIL's length | Three simulated seconds, kept by the presentation in world coordinates, restarted for another body (as recommended; also offered: 2 and 5) | Long enough to show a swerve, short enough for a crowd; simulated seconds stand still while a lab is paused |
| GHOST CAMERA with LOCKED | GHOST CAMERA wins: while it is on, LOCKED does nothing (the user's choice; recommended was that LOCKED wins while a body is selected) | The user keeps the ghost as the stronger, explicit camera mode |
| i4sim's F and FRAME SCENE | Clear LOCKED, as panning by hand does (as recommended; the alternative was that they set only the zoom) | An explicit camera action of the user ends the lock |
| The aids' parts when AIDS is turned on | ENCOUNTER, WANTED, TRAIL and SENSING on, ALL BODIES off | As FORCES opens with its parts on; a crowd stays readable until the user asks for all |
| Where the solver's neighbor and wanted velocity come from | `SteerForces` and `SteeringForces` gain `desired` and `encounter`; `encounter` names the index in the span of neighbors the caller passed | The solvers compute both already: `desired` is seek's target and the nearest hit or first overlap is found by the loop that exists; the caller maps the index to its own bodies |
| Where a trail and a world label live | Kinetra: `kinetra::Trail` (`view/trail.h`) and `draw_debug_trail`, `draw_debug_label` (`runtime/debug_view.h`) | Mechanisms without a game rule that every lab needs ([ADR 0019](../../external/Kinetra/docs/decisions/0019-mechanisms-without-game-rules.md)) |
| How the inspector offers LOCKED | `InspectorSnapshot::lock`, empty for no check, and `InspectorInput::toggle_lock`; the application keeps the state | The inspector is read-only and owns no selection; an application that sets no lock sees no change |
| What `steer()` pays for the encounter | Nothing: `steer()` leaves `desired` and `encounter` out, only `steer_forces()` fills them; `priority_steer()`, which always returns its forces, fills them | Measured with callgrind on i4sim's `3840x2400`, 40,000 ticks, seed 42: filling them in `steer()` too cost 0.81% more instructions in a headless run, leaving them out 0.05%; under Original, `priority_steer()`'s encounter costs 0.32% ([Verification](#verification)) |
| Demo's locked camera and its terrain | A locked camera stops following the player (`Scene::set_following(false)`), so the scene samples the terrain beyond the player's as it does for Ghost; the player's streaming and the agents' lifecycle stay centered on the player | An agent far from the player stays inside the player's retained area, or it is evicted, which ends the selection and returns the camera |
| The menus' height with AIDS open, at the windows the applications open with | Demo: 22 rows, about 600 pixels, clear at 1280 × 720 and 1280 × 800. Dotio with FORCES, AIDS and PATHS open: 28 rows, about 740 pixels; at 1280 × 720 RESET PARAMETERS lies partly below the window's edge, and at both sizes the menu covers the left part of the HEALTH, MANA and BULLET SPEED bars, which hold no control. i4sim with every layer and AIDS open: 30 rows, about 790 pixels; at 1280 × 720 ZOOM and FRAME SCENE fall below the edge, at 1280 × 800 it fits | The [review lesson](../wiki/Review-lessons.md#applications) on a panel that grows over an existing screen; AIDS opens only on request, the cut rows return when a section or layer closes, and a menu that scrolls is a larger change |
| The existing debug captures | AIDS stays off in them; they change only by the menu's new row. Three new screenshots show the aids: Demo's and Dotio's for the selected body, i4sim's for every mover with SENSING off | AIDS draws nothing without a selection, and the existing captures show the default layers; a fleet's SENSING squares cover the whole floor |

The user's corrections of 2026-11-30, after reading the arrows of step 1 and step 2's captures; they change step 1's arrows and are part of step 2's pull requests.

| Decision | Choice | Why |
| --- | --- | --- |
| Arrows over or under the bodies | VELOCITY, the parts of FORCES and AIDS' WANTED are drawn over every body, after the bodies; routes, i4sim's target arrows and the detection ranges stay under them, with the start of a route or target arrow over its own body. This reverses, for these arrows, the order of [steering force arrows](2026-11-28-steering-force-arrows.md) | The user's words: a force is short and it must be clear how it ends, while a route is longer and a missing piece of it is fine |
| i4sim's reference length | The blueprint's largest mover extent, two half extents (was one and a half extents): a full arrow reaches half a mover beyond its own; the strokes, fractions of the reference, become thinner in the same proportion | The user found i4sim's arrows very thick and long; on a crowded floor an arrow at its limit reached past the neighbors |
| The velocity arrow's head | A short filled head, `velocity_arrow` with a head side of 0.16 of the reference at 0.4 rad (was two head lines at 0.6 rad), in every lab | The user asked for a real arrow instead of a shaft with two lines; the head stays shorter than a force's (0.26), and the shaft thinner, so a velocity still reads apart from a force |

## Design

**Kinetra, `kinetra/view/debug_arrow.h`.** `ArrowStyle` holds the shaft's width and the head's side as fractions of the reference length, the head's angle and whether the head is filled; the pixel sizes and both shortest lengths go. Three styles: `velocity_arrow` (thin shaft, two head lines), `force_arrow` (wider shaft, filled head) and `result_arrow` (wider still). `debug_arrow(position, vector, reference, pixels_per_unit, style)` returns the arrow from `position` to exactly `position + vector`, both in world units, or nothing for a zero vector. Its strokes are the style's fractions of `reference`; an arrow shorter than twice its head's length is the same arrow scaled down to that length; `pixels_per_unit` only widens a shaft below one pixel. `arrow_vector(value, limit, reference)` is `value × reference / limit`, the vector to draw for a value with a limit, and zero for a limit that is not positive.

**Kinetra, `kinetra/runtime/debug_view.h`.** `draw_debug_arrow(runtime, position, vector, reference, color, style)` and `draw_debug_arrow_within(…, radius, …)` replace `draw_debug_vector`, `draw_debug_force` and the old `draw_debug_arrow_within`; `draw_debug_arrow(runtime, arrow, color)` stays.

**Demo.** The renderer draws each moving body's velocity as `arrow_vector(velocity, max_speed, arrow_reference)` and each recorded part as `arrow_vector(part, max_acceleration, arrow_reference)`, with the limits of the tuning that the scene steers by. FORCES gets the part RESULT, `SteerForces::acceleration`, on with the other parts and drawn first. The row VECTORS becomes VELOCITY.

**Dotio.** `Enemy` keeps the parts of its last update next to `steering()`: `steered_passing()` says whether the steering was the passing approach, and `separation()` is the velocity change of the separation step, the difference between where the contact loop in `spatial_partitioning` leaves the enemy and where it would have been, measured without changing what the loop computes. `Enemy::steering_limit()` is the state's force times the movement multiplier, and `PhysicsObject::settling_speed(gain)` the speed a gain per update settles at under the body's friction, `gain × (1 − friction) / friction`. The presentation draws the parts against the limit and velocities against its settling speed. FORCES lists STATE, PASSING, SEPARATION and RESULT; VECTORS becomes VELOCITY. The inspector takes its STATE FORCE from the new `Enemy::state_force()` instead of its own chain of conditions.

**i4sim.** `draw_mover_arrows` draws the velocity in the velocity style against `speed_per_step`, the four forces in the force style and RESULT (`SteeringForces::acceleration`) in the result style against `force_per_step`, all with `arrow_reference(simulation)`; the three scale constants go. `parent_layer(Layer::velocity)` is the layer itself.

**The 100% ring.** Each lab draws a circle of the reference length around its selected body while VELOCITY or FORCES is on, white at 35% opacity.

**Capture scripts.** The rows the scripts click follow: Dotio's debug clicks skip the four parts that FORCES opens, the layers clip and the tour click VELOCITY, and the tour's i4sim chapter hides VELOCITY with DETECTION and FORCES to keep its view of routes and borders.

### Step 2

**Kinetra, the solvers.** `kinetra/simulation/encounter.h` holds `Encounter`: the index of the neighbor in the span the caller passed, the time until the predicted first contact in the caller's time unit, and where the agent and the neighbor are then. `SteerForces` and `SteeringForces` gain `desired`, the velocity seek aims for, and `std::optional<Encounter> encounter`. `steer_forces` records the obstacle of its nearest hit, at the hit time along the velocity it looks ahead with and the obstacle's own; `priority_steer` the neighbor whose first overlapping pair of steps `(i, j)` has the smallest `i`, the first in the span on a tie, with the agent at step `i` and the neighbor at step `j`. Neither changes an acceleration: both are values the loops compute already. `first_contact(agent, neighbors, settings)` in `avoidance.h` gives the earliest time in `[0, horizon]` at which the envelopes that `avoid_collisions` uses, with its clearance, touch at the current velocities: zero for a pair that overlaps, nothing when no pair touches within the horizon; it validates its inputs as `avoid_collisions` does.

**Kinetra, the view and the runtime.** `kinetra::Trail` (`view/trail.h`) keeps the points of the last `seconds` of a time the caller supplies, drops older ones on each `add`, and starts again when the time goes back. `draw_debug_trail` draws it as a line that fades with age; `draw_debug_label` draws text in screen pixels beside a world point. `InspectorSnapshot::lock` (`std::optional<bool>`) shows a check LOCKED in the title bar, left of the close button, checked when true; `InspectorInput::toggle_lock` reports a click on it.

**The labs.** Each lab records the aids in its logic for the bodies they are drawn for, the selected one or every one while ALL BODIES is on, and only while AIDS is on, so a headless run computes none of them; recording changes no motion. Demo records them in `Scene` next to its forces: the encounter from `steer_forces` or `first_contact` with the neighbor's body, `desired`, its neighbor range and the neighbors it took. Dotio records in `Enemy` the cells and contacts of `spatial_partitioning` and its wanted velocity, and reads the passing partner from `World::passing_plans()`. i4sim records them in `MotionStep` for the movers whose forces it diagnoses. The presentations keep a `Trail` per body drawn, keyed as each lab keys its selection (Demo by home, Dotio by slot and generation, i4sim by index), in world coordinates, and draw the aids.

**LOCKED.** Each application keeps the check for its session and passes it to its inspector snapshot. While it is on, a body is selected and GHOST CAMERA is off, the camera is centered on the selected body's drawn position, after the application's own camera placement; the draw shift that smooths the player in Demo and Dotio becomes the selected body's. When the selection ends the placement returns to the player, or in i4sim the camera stays where it is. In i4sim panning, F and FRAME SCENE clear the check.

**Demo's Shift with a click.** `read_commands` maps a click with Shift to a new pointer command that walks the player; CLICK SETS GOAL and `select_or_target` leave it alone.

**As built.** Demo records `MotionAids` per body id in `Scene` (`record_aids`, `aids`), and `Application` keeps the trails by agent home, the player's by none, and the lock (`camera_locked`, `camera_target`); a locked camera stops following the player, so `Scene::stream` samples the terrain beyond the player's as Ghost does. Dotio's `Application` marks the aided enemies before each frame's updates (`Enemy::aided`), which record `wanted`, `sensed_cells` and `contacts`; the passing partner comes from `World::passing_plans()` at drawing time. i4sim's `MotionStep` records `MoverAids` through `Simulation::record_aids` and computes priority steering's diagnostics for an aided mover too; `FactoryController` keeps the trails by mover index and the lock, and `draw_world` takes the trails as a lookup. The capture tool clicks a row by its label for the three new screenshots (`Stage::click_debug_label`).

## Affected areas

- Kinetra: `include/kinetra/view/debug_arrow.h`, `include/kinetra/runtime/debug_view.h`, `tests/presentation_tests.cpp`, `tests/runtime_tests.cpp`, `docs/engine/launcher-overlays.md`, `src/runtime/README.md`, `docs/media` (`ui-debug-layers`), roadmap.
- Lab: Demo `debug_panel.*`, `presentation/renderer.cpp`, tests, README; Dotio `entities/enemy.*`, `application.h`, `presentation/presentation.cpp`, tests, README; i4sim `simulation/view.h`, `controller.cpp`, `presentation/world_view.cpp`, tests, README; `tools/capture` (row labels); `docs/architecture.md`, `docs/media`, roadmap.
- Step 2, Kinetra: `include/kinetra/simulation/encounter.h` (new), `steering.h`, `avoidance.h`, `src/simulation/steering.cpp`, `priority_steering.cpp`, `avoidance.cpp`; `include/kinetra/view/trail.h` (new), `inspector.h`, `runtime/inspector_view.h`, `debug_view.h`, `src/runtime/inspector_view.cpp`; tests (`simulation`, `weighted_navigation`, `avoidance`, `presentation`, `runtime`); `docs/engine/navigation.md`, `launcher-overlays.md`, the simulation, runtime and tests READMEs, `docs/media` (`ui-inspector`, `ui-debug-layers`, `ui-debug-menu`), roadmap.
- Step 2, Lab: Demo `world/motion_aids.h` (new), `world/scene.*`, `application.*`, `input/commands.h`, `input/mapping.cpp`, `debug_panel.*`, `presentation/renderer.cpp`, `presentation/session.cpp`; Dotio `entities/enemy.*`, `application.h`, `inspector.cpp`, `presentation/*`; i4sim `simulation/motion_aids.h` (new), `simulation/simulation.*`, `detail/simulation_core.h`, `detail/motion_step.h`, `motion_step.cpp`, `simulation/view.h`, `controller.*`, `presentation/world_view.*`, `presentation/session.cpp`; tests of the three, `launcher/tests/runtime_tests.cpp`; `tools/capture` (`click_debug_label`, the aids scenes, the Dotio debug clicks); `docs/architecture.md`, the module READMEs, `docs/media`, roadmap.

## Test plan

| Goal | Scenario | Check | Level |
| --- | --- | --- | --- |
| 2, 3 | An arrow ends at its vector, at any length; a zero vector gives none; the same geometry at two zooms, under translation and in other units; a shaft below a pixel is one pixel wide; a short arrow is the full arrow scaled down; `arrow_vector` at, below and above the limit and without a positive limit | Kinetra `kinetra_presentation:an arrow is as long as its vector, with strokes that are shares of its reference`, `…an arrow scales with the world, so it is the same at every zoom`, `…an arrow shorter than twice its head is the whole arrow scaled down`, `…arrow_vector draws a value as its share of the limit` | Targeted |
| 2, 3 | A velocity and a force lie on the same pixels at two zooms, a tenth of the value is a tenth of the arrow, a zero vector draws nothing, a shaft far zoomed out is still drawn | Kinetra `kinetra_engine_graphics:input drawing and resizing reach SDL and OpenGL` | Full (graphics) |
| 1, 2, 3 | Demo: the player's velocity arrow and RESULT end at their share of MAX SPEED and ACCELERATION at two zooms, and the arrow halves at twice the limit; RESULT shows only while its part is on | `kinetra_demo_graphics:a velocity arrow and RESULT are as long as their share of the limit at every zoom` | Full (graphics) |
| 1, 4 | Demo: the rows VELOCITY and RESULT, RESULT's color, and a part's row that switches that part alone | `kinetra_demo:a section heading opens its rows…`, `…the layer rows carry their colors…`, `…FORCES lists its parts while it is on…` | Targeted |
| 5 | Dotio: with PASSING steering and friction account for every change of a velocity, the passing approach replaces the state's part, the speed settles at `settling_speed(steering_limit())`; without it a push is recorded only while the pair touches, away from the neighbor; a new lifetime starts without records | `kinetra_dotio:an enemy records what changed its velocity: its state or the passing approach`, `…an enemy records the push out of the neighbors it runs into` | Targeted |
| 5 | Dotio: recording changes no motion | The recorded fingerprint and determinism cases of `kinetra_dotio`, unchanged | Targeted |
| 1, 4, 5 | Dotio: the rows VELOCITY, STATE, PASSING, SEPARATION and RESULT with their colors | `kinetra_dotio:the layers section lists paths…` | Targeted |
| 1, 2, 3 | Dotio: an enemy's velocity, STATE and RESULT end at their share of the limit at two zooms; STATE shows inside RESULT; a part that is off draws nothing; STATE halves at twice the limit | `kinetra_dotio_graphics:an enemy's velocity and forces are as long as their share of the limit at every zoom` | Full (graphics) |
| 1, 4 | i4sim: VELOCITY is a layer of its own that shows with FORCES off, RESULT a part of FORCES | `kinetra_i4sim_controller:the layers section lists every layer…`, `…a layer lists its parts only while it is on` | Targeted |
| 1, 2, 3, 4 | i4sim: a mover's velocity and RESULT are arrows that end at their share of SPEED and FORCE at two zooms | `kinetra_i4sim_graphics:a mover's velocity and RESULT are arrows as long as their share of SPEED and FORCE at every zoom` | Full (graphics) |
| 6 | The ring shows around a selected body with VELOCITY or FORCES on, and not without them | `kinetra_demo_graphics:a ring around the selected agent…`, `kinetra_dotio_graphics:a ring around the selected enemy…`, `kinetra_i4sim_graphics:a ring around the selected mover…` | Full (graphics) |
| 4 | Renamed and added rows: the capture clicks, the launcher's start-up layers and its Dotio menu clicks | `kinetra_capture:the Dotio debug clicks find their rows…`, `kinetra_graphics:demo and i4sim start with their default debug layers on`, `…the debug shortcut opens the menu in dotio and demo…`, `kinetra_smoke` | Targeted, Full |
| 4 | The tour, which finds its rows by label | `kinetra_capture --tour-check`, a whole run | Local run |
| — | Arrows still pass under the bodies they cross and start over their own (step 1; after step 2 the arrows go over the bodies, [Decisions](#decisions)) | The under-bodies cases of each lab; Dotio's force case now places an enemy two and a half radii from the player, because an arrow at its limit is three radii long | Full (graphics) |

Step 2:

| Goal | Scenario | Check | Level |
| --- | --- | --- | --- |
| 14 | `steer_forces` names the obstacle of the nearest hit, its time and both positions, among a nearer and a farther obstacle, a fixed and a moving one, under translation and at another scale; none without a hit; `desired` is seek's target; every acceleration as before | Kinetra `kinetra_simulation` cases on the encounter, and the existing cases that compare `steer` with `steer_forces` bit for bit | Targeted |
| 14 | `priority_steer` names the neighbor of the earliest predicted overlap, the first on a tie, with the agent at step `i` and the neighbor at step `j`; none without a prediction; `desired`; every force as before | Kinetra cases on the encounter, and the existing random-scene cases that compare the forces | Targeted |
| 7 | `first_contact` for circles, two rectangles and a mixed pair, an overlapping pair at zero, a pair beyond the horizon, a tie, a neighbor moving away, invalid input | Kinetra cases on `first_contact` | Targeted |
| 9 | A `Trail` keeps the last seconds, drops older points, restarts when time goes back | Kinetra `kinetra_presentation` case | Targeted |
| 12 | The inspector shows LOCKED only with a lock, reports a click on it, and a click there neither closes nor passes to the world | Kinetra runtime case on `InspectorView` | Full (graphics) |
| 7 to 11 | Each lab: the rows AIDS and its parts; the aids recorded for the selected body only, for all with ALL BODIES, and not at all with AIDS off; the encounter names the neighbor the solver answers; recording changes no motion | Per lab: a logic case on the rows, one on the records, and the recorded fingerprints and characterizations unchanged | Targeted |
| 7 to 10 | Each lab draws the encounter line, WANTED, TRAIL and SENSING for the selected body, and nothing with AIDS off | Per lab: a graphics case | Full (graphics) |
| 12 | Each lab: LOCKED centers the camera on the selected body; GHOST CAMERA wins in Demo and Dotio; the camera returns when the selection ends; i4sim's pan, F and FRAME SCENE clear it | Per lab: application or controller cases | Targeted |
| 13 | Demo: Shift with a click walks the player while an agent is selected, and selects nothing | `kinetra_demo` mapping and application cases | Targeted |
| 14 | The cost to a headless run | callgrind on i4sim's `3840x2400`, 40,000 ticks, seed 42, before and after | Local run |
| — | The added row in each menu: the capture scripts' clicks, the launcher's tests, the tour | `kinetra_capture`, `kinetra_graphics`, `--tour-check` | Targeted, Full |
| Corrections | Velocity, force and wanted arrows go over the bodies they cross, routes and detection ranges still under them; a velocity arrow has a filled head shorter than a force's; i4sim's arrows at their limit are one mover extent long | `kinetra_demo_graphics:steering forces go over…`, `…velocity vectors go over…`, `kinetra_dotio_graphics:an enemy's force goes over the player…`, `…the player's velocity vector goes over…`, `kinetra_i4sim_graphics:a mover's seek arrow goes over…`, the route and detection cases that stay under; Kinetra's arrow-style cases in `kinetra_presentation` and `kinetra_engine_graphics`; `kinetra_i4sim_graphics:a mover's velocity and RESULT are arrows…` | Targeted, Full (graphics) |

## Review

The author's review of step 1, in the implementing session.

| Finding | Resolution |
| --- | --- |
| RESULT drawn over its parts, as the draft said, hid a part that decides the result alone: in Dotio an enemy that nobody pushes showed a white arrow and no STATE | RESULT is drawn first and is the widest, so the part shows inside a white edge; `kinetra_dotio_graphics` checks STATE's color on RESULT, and the mutation that draws RESULT last fails it |
| i4sim's VELOCITY was a part of FORCES, so the velocity the user missed there stayed hidden behind another layer's row | VELOCITY is a layer of its own above FORCES; the tour's i4sim chapter hides it together with DETECTION and FORCES, so its view of routes and borders stays as it was |
| Dotio's arrows took a limit in legacy pixels and a value passed through `to_world()`, which would have scaled the arrow twice | `share_arrow()` gives the reference to `arrow_vector` in legacy pixels and converts once; the graphics case measures the arrow's end against a share computed apart from it |
| A crate's limit was first the fastest enemy state's speed, which needed one enemy to stand for all to read the friction from | The player's top speed, which the presentation holds; recorded under *Decisions* as a change from what the user was told |
| Dotio's force-under-player case found no crossing any more: an arrow at its limit is three radii long and enemies keep their distance | The case places an enemy two and a half radii from the player, wandering at it; the mutation that draws the forces over the bodies fails it again |
| The first check of `steering_limit()` ran at a movement multiplier of 1, where a limit that ignores the multiplier passes | The case sets the multiplier to 2.5 and checks the limit again; the mutation fails it |
| The first decision on Dotio's taller menu said it stays clear of the health bars at 1280 × 720; measured, its last row lies over the top of the HEALTH bar there | The decision and Dotio's open points say so |
| Demo's ring case clicked with the camera where the test had put it, while `advance()` first moves the camera to the player | The click is placed with the camera that `advance()` uses |

Mutations, each built and run against the cases named, then restored (526 of 526 and 479 of 479 pass on the restored trees):

| Mutation | Cases that fail |
| --- | --- |
| Kinetra: `debug_arrow` stretches an arrow to half its reference | `kinetra_presentation` (2 arrow cases), `kinetra_engine_graphics:input drawing and resizing…` |
| Demo: the velocity arrow is 0.3 s of motion again | `kinetra_demo_graphics:a velocity arrow and RESULT are as long as their share…` |
| Demo, i4sim: no ring | The ring case of each |
| Dotio: forces drawn after the bodies | `kinetra_dotio_graphics:an enemy's force passes under the player it crosses` |
| Dotio: RESULT drawn last | `…an enemy's force starts over the enemy itself`, `…an enemy's velocity and forces are as long as their share…` |
| Dotio: the push is not recorded; the passing flag is never set; the limit ignores the multiplier | `kinetra_dotio:an enemy records the push…`; `…an enemy records what changed its velocity…` (twice) |
| i4sim: VELOCITY is a part of FORCES again | Two `kinetra_i4sim_controller` cases and both new `kinetra_i4sim_graphics` cases |
| i4sim: the velocity with the old fixed scale | `kinetra_i4sim_graphics:a mover's velocity and RESULT are arrows…` |

The author's review of step 2, in the implementing session.

| Finding | Resolution |
| --- | --- |
| `steer()` returns the acceleration alone, yet filled the encounter and the wanted velocity for every call: 0.81% more instructions in a headless i4sim run | `steer()` leaves them out; 0.05% remains, under Original 0.32% for `priority_steer()`'s encounter ([Decisions](#decisions)) |
| Demo's trail took the drawn poses as one tick ahead while the scene ran and as the last tick while paused, so its time went back at a pause, which a clamp hid by holding the trail still | The time is one tick back and the share of the next while running, the last tick while paused; the trail case pauses and checks that the trail neither restarts nor grows |
| The encounter's seconds were drawn over the neighbor, where the neighbor's body and outline made them unreadable (seen in `demo-aids`) | The label sits above and right of the agent's predicted outline, in every lab |
| `i4sim-aids` with every layer on, and SENSING's squares for a whole fleet, covered the floor | The screenshot switches the other layers and SENSING off; Demo's and Dotio's show SENSING for one body |
| The first i4sim controller case selected mover 1, which stood for the whole run on `test-environment`, so the case could not see an aided mover | The case runs until a mover drives a route and selects that one |
| Dotio's debug clicks and the launcher's Dotio case clicked rows by number, which the AIDS row moved | The clicks follow; the capture case checks every LAYERS row but AIDS, which the debug captures leave off |
| `demo-debug` came out different on two runs of the same build on this machine, without this change touching what it shows | Kept as committed ([Open points](#open-points)) |
| Dotio's case that the player's velocity arrow passes under the enemies it crosses passed for a reason it did not name: the point it sampled lay under the HUD's HEALTH bar, which covers arrows and enemies alike, so the arrow was absent there either way | Turned into the case that the arrow goes over the enemies, which now requires the point above the HUD; the case fails with the HUD point allowed |
| i4sim's case of the corridor retreat counted the target arrow's pixels against a threshold of 20; with the shorter reference the arrow is about one pixel wide and gives 14 | The threshold is 8, with the reason beside it; the mutation that draws no retreat arrow fails it |

Mutations of step 2, each built and run against the suites named, then restored:

| Mutation | Cases that fail |
| --- | --- |
| Kinetra: `steer_forces` names obstacle 0 | `kinetra_behavior:steer_forces names the obstacle of its nearest hit…` |
| Kinetra: `priority_steer` keeps the last neighbor on a tie | `kinetra_weighted_navigation:priority steering predicts the same first overlap as testing every pair of steps` |
| Kinetra: `first_contact` keeps the last neighbor on a tie | `kinetra_avoidance:first_contact meets an overlapping pair at once…` |
| Kinetra: the inspector reports LOCKED without a lock | `kinetra_engine_graphics:the inspector offers a check LOCKED only with a lock…` |
| Kinetra: a trail keeps every point | `kinetra_presentation:a trail keeps the points of its last seconds…` |
| Demo: every body is aided under AidedBodies::selected | `kinetra_demo:motion aids are recorded for the selected agent alone…` |
| Demo: LOCKED wins over the ghost camera | `kinetra_demo:LOCKED keeps the camera on the selected agent until the ghost camera or the selection ends it` |
| Dotio: a state's wanted velocity is not recorded | `kinetra_dotio:an aided enemy records what it wanted…`, `kinetra_dotio_graphics:the aids of the selected enemy draw…` |
| i4sim: panning keeps LOCKED | `kinetra_i4sim_controller:LOCKED keeps the camera on the selected mover until panning, F or FRAME SCENE clears it` |
| i4sim: Reciprocal's encounter names the agent's place in the span instead of the mover | `kinetra_i4sim:motion aids only observe and name what each profile's steering answers` |

## Verification

Step 1, with the engine at Kinetra `feat/proportional-debug-arrows` (`9c145fc`; its code is `b566cbf`'s), built with the `ci` preset (Release, graphics cases on software OpenGL, engine warnings as errors) and ccache on Ubuntu 24.04. Lab `main` (`c00861e`) passed 518 of 518 without the soak cases before the change.

| Command | Result |
| --- | --- |
| Kinetra: `cmake --build --preset ci && ctest --preset ci` | 479 of 479 passed, the 26 graphics cases among them; no warning |
| Lab: `cmake --build --preset ci && ctest --preset ci` | 541 of 541 passed: 528 unit, 55 graphics, 15 soak; no warning |
| Lab: `cmake --preset headless && cmake --build --preset headless && ctest --preset headless -LE soak` | 407 of 407 passed: the logic builds and passes without the runtime |
| The mutations of [Review](#review), one at a time | Each fails the cases named there; restored, 526 of 526 (without soak) and 479 of 479 pass |
| `kinetra_capture --tour-check 1000000`, the whole tour | Passed: 19,128 frames, 318 s of tour (7 min 51 s here) |
| `tools/capture/capture_media.sh build-ci`, every scene | Changed and committed after a look at each: `demo-debug`, `demo-preview` with `launcher` and the launcher's Demo still, `demo-debug-clip`, Demo's ten scenario clips, `dotio-debug`, `dotio-debug-clip`, `i4sim-debug`, `i4sim-debug-clip`, the six `i4sim-showcase-*-clip`s, and Kinetra's five shared-UI clips on its branch. Byte for byte as committed: `demo`, `dotio`, `dotio-clip`, `dotio-preview`, `dotio-settings`, `i4sim`, `i4sim-clip`, `i4sim-preview`, `launcher-demo-scenarios`, `launcher-difficulty`. `demo-clip`, which shows no arrow, came out with one to three levels of difference in about 90 edge pixels a frame and stays as it is ([open points](#open-points)) |
| `python3 external/Kinetra/tools/check_docs.py` in both repositories | Links resolve in 136 and 116 Markdown files |
| `check_copies.py --term VECTORS --term ACCELERATION --term draw_debug_vector --term draw_debug_force --term vector_arrow --term '0.3 s of motion' --term '80 world units' --term '0.15 units' --term 'at least 40' --term 'velocity vector' --term STEERING`, and `git grep --recurse-submodules -n -i` for `VECTORS`, `ACCELERATION`, `velocity line` and `acceleration line` | The remaining hits are dated design documents, vectors of the mathematics, the MOTION row ACCELERATION and the inspector's rows, which this change leaves |

Goals against checks: goals 1 to 5 hold in each lab by the graphics and headless cases of the [test plan](#test-plan), each lab with its own case for each goal; goal 3's "at every camera zoom" is checked at two zooms per lab, without the one-pixel floor, and the floor in Kinetra's cases alone; goal 6 by one ring case per lab. Not run here: the `windows` job and the Arch container of CI, which the pull requests' checks run.

Step 2, with the engine at Kinetra `ccr-e840a28e-m0nysd` (`348abc6`; its code is `030c756`'s, with the velocity arrow's filled head), from Kinetra `main` `bb5d9c9` and Lab `main` `e0b2ed2`, which passed 526 of 526 without the soak cases before the change; built with the `ci` preset and ccache on Ubuntu 24.04.

| Command | Result |
| --- | --- |
| Kinetra: `cmake --build --preset ci && ctest --preset ci` | 487 of 487 passed, the 27 graphics cases among them; no warning |
| Lab: `cmake --build --preset ci && ctest --preset ci` | 556 of 556 passed: 58 graphics, 15 soak; no warning. Every recorded fingerprint, golden line and characterization of Demo, Dotio and i4sim unchanged |
| Lab: `cmake --preset headless && cmake --build --preset headless && ctest --preset headless -LE soak` | 419 of 419 passed, no warning: the logic builds and passes without the runtime (before the corrections, which changed only drawing, which this preset does not build) |
| The mutations of [Review](#review), one at a time | Each fails the cases named there |
| callgrind, Lab's `headless` preset with `-g`: `kinetra_i4sim --blueprint 3840x2400.json --ticks 40000 --seed 42`, and `kinetra_i4sim_motion_benchmark --profile original` on the same floor, seed and ticks | 1,515.40 million instructions before, 1,527.74 million with the encounter in `steer()`, 1,516.14 million without it (+0.05%); under Original 1,455.29 and 1,459.92 million (+0.32%). The same 41 and 48 products, and every benchmark column but the times equal |
| `kinetra_capture --tour-check 1000000`, the whole tour | Passed after the corrections: 19,128 frames, 318 s of tour, every row it clicks found by its label |
| `tools/capture/capture_media.sh build-ci`, every scene, after the corrections, and `ui-settings` again after Demo's help gained Shift with a click | New after a look at each: `demo-aids`, `dotio-aids`, `i4sim-aids`. Changed and committed after a look at samples of each: every capture that shows an arrow, since velocity arrows have a filled head and go over the bodies and i4sim's are shorter: `demo-debug`, `demo-preview` with `launcher` and the launcher's Demo still, `demo-debug-clip`, Demo's ten scenario clips, `dotio-debug`, `dotio-debug-clip`, `i4sim-debug`, `i4sim-debug-clip`, the six `i4sim-showcase-*-clip`s, and on Kinetra's branch all five shared-UI clips. Byte for byte as committed: `demo`, `dotio`, `dotio-clip`, `dotio-preview`, `dotio-settings`, `i4sim`, `i4sim-clip`, `i4sim-preview`, `launcher-demo-scenarios`, `launcher-difficulty`. `demo-clip`, which shows no arrow, came out with its known edge noise and stays as committed |
| `python3 external/Kinetra/tools/check_docs.py` in both repositories | Links resolve in 136 and 116 Markdown files |
| `check_copies.py --term 'close button' --term steer_forces --term SteeringForces` in Kinetra and `--term VELOCITY --term FORCES --term 'LAYERS' --term 'GHOST CAMERA'` in Lab, and `git grep --recurse-submodules -n -i` for `AIDS`, `LOCKED`, `"PATHS"`, `GHOST CAMERA` and the menu's row numbers in the tests and capture scripts | Every hit read; the copies that name the layers, the inspector or the menu's rows follow |

Goals against checks: goals 7 to 13 hold in each lab by its own logic, controller or application cases and its own graphics case ([Test plan](#test-plan)); goal 12's "at every zoom" rests on the camera being placed at the body's position, which no zoom changes, and is checked at the zoom each case runs at; goal 14 by Kinetra's solver cases, the unchanged recorded runs and callgrind on one floor and two profiles. Not run here: the `windows` job and the Arch container of CI, which the pull requests' checks run, and a playtest on a desktop.

## Pull request

**Kinetra** — `feat(view): debug arrows as long as their vector that scale with the world`

- **Summary.** A debug arrow had a shortest length and strokes in screen pixels, so its length said little and it grew against the bodies when the camera zoomed out. `debug_arrow()` now draws exactly its vector, with strokes that are fractions of a reference length in world units, and `arrow_vector()` gives the vector for a value as its share of a limit.
- **Changes.** `view/debug_arrow.h`: `ArrowStyle` in fractions of the reference, `velocity_arrow` (was `vector_arrow`), `force_arrow`, the new `result_arrow`, `arrow_vector()`, and `debug_arrow(position, vector, reference, pixels_per_unit, style)`. `runtime/debug_view.h`: `draw_debug_arrow(runtime, position, vector, reference, color, style)` replaces `draw_debug_vector` and `draw_debug_force`; `draw_debug_arrow_within` takes the reference. Tests, the presentation-helpers contract, the runtime and tests READMEs, and the five shared-UI clips.
- **Design.** In Kinetra-Lab: `docs/design/2026-11-30-debug-arrows-and-motion-aids.md` on its branch `ccr-0a81cc2f-b4z5zb`.
- **Verification.** `ctest --preset ci`: 479 of 479, the graphics cases among them; a mutation that stretches an arrow to half its reference fails two `kinetra_presentation` cases and the graphics drawing case. Lab against this branch: 541 of 541.
- **Review notes.** The public arrow API changes without a deprecated copy: Kinetra-Lab follows in its pull request, and the external-consumer test names none of it.
- **Dependencies and merge order.** Merges first, with a merge commit; Kinetra-Lab's pull request records this branch.
- **Follow-up.** Step 2 of the design: the neighbor behind a predicted encounter from the solvers, and a check in the inspector for a camera lock.

**Kinetra-Lab** — `feat(labs): debug arrows as shares of their limits, RESULT and a ring at the limit`

- **Summary.** Step 1 of the user's wishes of 2026-11-30. VELOCITY, the parts of FORCES and the new RESULT mean the same in Demo, Dotio and i4sim; an arrow's length is the value's share of the body's own limit, with no shortest length; arrows scale with the world; a ring around the selected body shows where an arrow at its limit ends. No motion changes.
- **Changes.** Demo: VECTORS becomes VELOCITY, RESULT is the recorded acceleration. Dotio: VECTORS becomes VELOCITY, an enemy records the push out of its neighbors and whether it steered to a passing target, FORCES lists STATE, PASSING, SEPARATION and RESULT. i4sim: VELOCITY is a layer of its own and an arrow, ACCELERATION becomes RESULT. The capture scripts, the launcher's tests, the READMEs, the architecture page and the captures follow.
- **Design.** This document; the decisions were settled with the user in four rounds of forms.
- **Verification.** As in [Verification](#verification).
- **Review notes.** As in [Review](#review). At 1280 × 720 Dotio's menu with FORCES and PATHS both on lies over the top of the HEALTH bar.
- **Dependencies and merge order.** Records Kinetra `feat/proportional-debug-arrows`; the Kinetra pull request merges first, with a merge commit, then this one, then the pointer-only pull request that Kinetra's `lab-pointer` workflow opens.
- **Follow-up.** Step 2: the four aids, the camera lock and Demo's Shift with a click ([roadmap](../roadmap.md#next)).

**Kinetra, step 2** — `feat(simulation): name the neighbor behind a predicted contact, and LOCKED in the inspector`

- **Summary.** Step 2 of Kinetra-Lab's motion aids. A predictive or avoidance force did not say which neighbor it answers. `steer_forces` and `priority_steer` now name it, with the time and both positions of the predicted contact, and the velocity their seek aims for; `first_contact()` names the neighbor that touches first under reciprocal avoidance, which picks none. With them a `Trail` of a body's last seconds, two drawing helpers, and a check LOCKED in the inspector's title bar. At the user's request a velocity arrow gets a short filled head instead of two head lines.
- **Changes.** `view/debug_arrow.h`: `velocity_arrow` with a filled head. `simulation/encounter.h` (new): `Encounter`. `SteerForces` and `SteeringForces` gain `desired` and `encounter`; `steer()` leaves both out. `avoidance.h`: `first_contact()`. `view/trail.h` (new): `Trail`. `runtime/debug_view.h`: `draw_debug_trail`, `draw_debug_label`. `InspectorSnapshot::lock` and `InspectorInput::toggle_lock`. Tests, the navigation and overlays pages, the simulation, runtime and tests READMEs, and the shared-UI clips `ui-inspector`, `ui-debug-layers` and `ui-debug-menu`.
- **Design.** In Kinetra-Lab: `docs/design/2026-11-30-debug-arrows-and-motion-aids.md` on its branch `ccr-e840a28e-m0nysd`, step 2.
- **Verification.** `ctest --preset ci`: 487 of 487, the graphics cases among them; five mutations each fail the case meant for them. callgrind on Lab's i4sim: +0.05% instructions under the default profile, +0.32% under Original, every result equal. Lab against this branch: 556 of 556.
- **Review notes.** Adding members to `SteerForces` and `SteeringForces` makes a caller's partial designated initializer warn (`-Wmissing-field-initializers`): Kinetra-Lab's two such places follow in its pull request; the external-consumer test names neither. `steer()` and `steer_forces()` still return the same acceleration bit for bit.
- **Dependencies and merge order.** Merges first, with a merge commit; Kinetra-Lab's pull request records this branch.
- **Follow-up.** None in Kinetra; Lab's follow-up is in its roadmap.

**Kinetra-Lab, step 2** — `feat(labs): motion aids, LOCKED and Shift with a click`

- **Summary.** Step 2 of the user's wishes of 2026-11-30. A new layer AIDS in Demo, Dotio and i4sim explains why the selected body, or every body, deviates: the neighbor behind a predicted encounter with both bodies where they are predicted to touch and the seconds until then, the velocity it wants, its trail of three seconds, and what its steering sensed. A check LOCKED in the inspector keeps the camera on the selected body; in Demo, Shift with a click walks the player while an agent is selected. Recording the aids changes no motion. At the user's request after step 1, velocity and force arrows now go over the bodies, routes stay under them, and i4sim's arrows are a third shorter and thinner.
- **Changes.** Demo: `Scene::record_aids` and `aids`, trails and the lock in `Application`, `PointerAction::walk_player`. Dotio: `Enemy::aided` with `wanted`, `sensed_cells` and `contacts`, trails and the lock in `Application`. i4sim: `Simulation::record_aids` and `aids` per profile, trails and the lock in `FactoryController`, the AIDS layers. The arrows of the motion drawn over the bodies in all three labs, i4sim's reference length of one mover extent. The menus' AIDS rows, the launcher's and the capture tool's row numbers, three new screenshots and every capture that shows an arrow, the module guides and the architecture page.
- **Design.** This document, step 2; the decisions were settled with the user in two rounds of forms.
- **Verification.** As in [Verification](#verification).
- **Review notes.** As in [Review](#review). With AIDS open, Dotio's menu reaches past a 720-pixel window by its last row and i4sim's by ZOOM and FRAME SCENE ([Decisions](#decisions)).
- **Dependencies and merge order.** Records Kinetra `ccr-e840a28e-m0nysd`; the Kinetra pull request merges first, with a merge commit, then this one, then the pointer-only pull request that Kinetra's `lab-pointer` workflow opens.
- **Follow-up.** *A reproducible Demo debug capture* ([roadmap](../roadmap.md#later)); the other open points stay on this page.

## Open points

- Step 2's design: what each solver can name as the neighbor of an encounter and at what cost to a headless run, how a trail is kept without touching the simulation, and how the camera lock meets GHOST CAMERA and the terrain that Demo and Dotio keep around the player.
- Far zoomed out an arrow is as small as its body, by the user's choice; whether a legend or the inspector should then carry the numbers is open.
- The arrow of a part that is drawn over its own body ends at the body's edge when its head starts inside the body and its tip lies outside: the part of the head inside the body stays under it. It was so before; with arrows that are often shorter than three radii it shows more often.
- Seen while measuring Demo's forces under reciprocal avoidance (24 agents, seed 42, five seconds): most agents move at MAX SPEED with SEEK at the full ACCELERATION across their course, and for three of the 24 AVOIDANCE cancels it to within two percent, so RESULT is close to zero while both parts are at the limit. Whether that is the solver holding a velocity that a neighbor's constraint binds, or a fault, is not examined; RESULT now shows it.
- `demo-clip.gif` on `main` differs from what this machine renders by one to three levels in about 90 edge pixels a frame, without this change touching what it shows; a change to Demo's normal view refreshes it.
- Step 2: `demo-debug` comes out different on two runs of the same build on one machine: probably because the Demo session's tick budget is measured in wall-clock time (`kinetra::TickBudget`), so the ticks a captured frame runs can differ; not examined further. The capture stays as committed; a capture that fixes the budget would make it reproducible ([roadmap](../roadmap.md#later)).
- Step 2: with AIDS open, Dotio's and i4sim's menus no longer fit a window 720 pixels high ([Decisions](#decisions)); a menu that scrolls, or one section of layers fewer, would bring the cut rows back.
- Step 2: Demo's and i4sim's SENSING draws the square of each neighbor query, which is what the code takes, and i4sim's square is wider than the DETECTION circle, which shows the prediction's reach; whether a circle would read better is open.
- Step 2: under Original the encounter pairs the mover at its step with the neighbor at another one, as priority steering compares paths, so the two outlines need not be at one moment; the label gives the mover's time.
- Step 2: with LOCKED on an agent far from Demo's player, that agent may fall asleep outside the player's active area, and with ALL BODIES on i4sim's crowded floors the encounter labels can sit under the movers' name labels.
