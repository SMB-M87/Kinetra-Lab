# Debug arrows that read as a share of the limit, and aids that explain motion

Status: implemented (step 1) · Branch: step 1 `ccr-0a81cc2f-b4z5zb`, Kinetra `feat/proportional-debug-arrows`; step 2 not started · Related: [steering force arrows](2026-11-28-steering-force-arrows.md), [roadmap: Aids that explain why an agent deviates](../roadmap.md#next), [Kinetra roadmap: Show the neighbor behind a predicted encounter](https://github.com/SMB-M87/Kinetra/blob/main/docs/roadmap.md#later)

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

Goals of step 2, detailed when it starts: for the selected body, and with one row for all of them, the neighbor behind a predicted encounter with both bodies at their closest approach and the time until it; the velocity the body wants beside the one it has; its trail of the last seconds; and its sensing range with the neighbors it considers. And a check in the agent inspector, LOCKED, that keeps the camera centered on the selected body, so the user can zoom far in without losing it. And in Demo, Shift with a click sends the player to the clicked point also while an agent is selected, which a click alone then commands (`Scene::select_or_target`, `labs/demo/src/world/scene.cpp`), so the player can no longer be sent.

Non-goals:

- Any change of motion: every simulated value stays as it is in all three labs.
- The inspector's rows; the numbers there stay as they are.
- `tangent_steer()`, which no lab calls.

## Steps

| Step | Holds | Branches |
| --- | --- | --- |
| 1 | Goals 1 to 6: the arrow geometry in Kinetra, the three labs, their captures | Kinetra `feat/proportional-debug-arrows`, Lab `ccr-0a81cc2f-b4z5zb` |
| 2 | The four aids, with the neighbor from Kinetra's solvers; the camera lock, with its check in Kinetra's inspector; Demo's Shift with a click for the player | Not started; based on step 1 |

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
| Dotio's taller menu | With FORCES and PATHS both on, LAYERS lists 15 rows and the menu 22, two fewer than i4sim's 24: about 570 pixels from y 32. It covers no control at 1280 × 800 or 1280 × 720; at 1280 × 720 its last row, RESET PARAMETERS, lies over the top of the HEALTH bar, which starts at about y 582, until FORCES or PATHS is switched off or another section is opened | The [review lesson](../review-lessons.md#applications) on a panel that grows over an existing screen; a debug menu over a status bar hides no control, and a menu that scrolls is a larger change than these four rows |
| i4sim's rows | ACCELERATION is renamed RESULT (`Layer::acceleration` becomes `Layer::result_force`) and stays the last part of FORCES; VELOCITY moves out of FORCES to a row of its own above it, without a key (keys 1 to 6 keep their layers) | One name and one place for the same thing in every lab: the user missed the velocity in i4sim, where FORCES hid it; the menu keeps its 24 rows |
| The ring | White at 35% opacity, around the selected body only | It must not read as a layer of its own or as the yellow selection marker |
| Internal names | The fields named `vectors` in Demo and Dotio keep their name; only the row's label changes | The fields still hold whether velocity vectors are drawn, and renaming them would touch every test for no change in behavior |
| One design document | Here in Lab, for both steps | Most of the change is in Lab; a stack shares the document of its first branch |

## Design

**Kinetra, `kinetra/view/debug_arrow.h`.** `ArrowStyle` holds the shaft's width and the head's side as fractions of the reference length, the head's angle and whether the head is filled; the pixel sizes and both shortest lengths go. Three styles: `velocity_arrow` (thin shaft, two head lines), `force_arrow` (wider shaft, filled head) and `result_arrow` (wider still). `debug_arrow(position, vector, reference, pixels_per_unit, style)` returns the arrow from `position` to exactly `position + vector`, both in world units, or nothing for a zero vector. Its strokes are the style's fractions of `reference`; an arrow shorter than twice its head's length is the same arrow scaled down to that length; `pixels_per_unit` only widens a shaft below one pixel. `arrow_vector(value, limit, reference)` is `value × reference / limit`, the vector to draw for a value with a limit, and zero for a limit that is not positive.

**Kinetra, `kinetra/runtime/debug_view.h`.** `draw_debug_arrow(runtime, position, vector, reference, color, style)` and `draw_debug_arrow_within(…, radius, …)` replace `draw_debug_vector`, `draw_debug_force` and the old `draw_debug_arrow_within`; `draw_debug_arrow(runtime, arrow, color)` stays.

**Demo.** The renderer draws each moving body's velocity as `arrow_vector(velocity, max_speed, arrow_reference)` and each recorded part as `arrow_vector(part, max_acceleration, arrow_reference)`, with the limits of the tuning that the scene steers by. FORCES gets the part RESULT, `SteerForces::acceleration`, on with the other parts and drawn first. The row VECTORS becomes VELOCITY.

**Dotio.** `Enemy` keeps the parts of its last update next to `steering()`: `steered_passing()` says whether the steering was the passing approach, and `separation()` is the velocity change of the separation step, the difference between where the contact loop in `spatial_partitioning` leaves the enemy and where it would have been, measured without changing what the loop computes. `Enemy::steering_limit()` is the state's force times the movement multiplier, and `PhysicsObject::settling_speed(gain)` the speed a gain per update settles at under the body's friction, `gain × (1 − friction) / friction`. The presentation draws the parts against the limit and velocities against its settling speed. FORCES lists STATE, PASSING, SEPARATION and RESULT; VECTORS becomes VELOCITY. The inspector takes its STATE FORCE from the new `Enemy::state_force()` instead of its own chain of conditions.

**i4sim.** `draw_mover_arrows` draws the velocity in the velocity style against `speed_per_step`, the four forces in the force style and RESULT (`SteeringForces::acceleration`) in the result style against `force_per_step`, all with `arrow_reference(simulation)`; the three scale constants go. `parent_layer(Layer::velocity)` is the layer itself.

**The 100% ring.** Each lab draws a circle of the reference length around its selected body while VELOCITY or FORCES is on, white at 35% opacity.

**Capture scripts.** The rows the scripts click follow: Dotio's debug clicks skip the four parts that FORCES opens, the layers clip and the tour click VELOCITY, and the tour's i4sim chapter hides VELOCITY with DETECTION and FORCES to keep its view of routes and borders.

## Affected areas

- Kinetra: `include/kinetra/view/debug_arrow.h`, `include/kinetra/runtime/debug_view.h`, `tests/presentation_tests.cpp`, `tests/runtime_tests.cpp`, `docs/engine/launcher-overlays.md`, `src/runtime/README.md`, `docs/media` (`ui-debug-layers`), roadmap.
- Lab: Demo `debug_panel.*`, `presentation/renderer.cpp`, tests, README; Dotio `entities/enemy.*`, `application.h`, `presentation/presentation.cpp`, tests, README; i4sim `simulation/view.h`, `controller.cpp`, `presentation/world_view.cpp`, tests, README; `tools/capture` (row labels); `docs/architecture.md`, `docs/media`, roadmap.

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
| — | Arrows still pass under the bodies they cross and start over their own | The under-bodies cases of each lab; Dotio's force case now places an enemy two and a half radii from the player, because an arrow at its limit is three radii long | Full (graphics) |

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

## Open points

- Step 2's design: what each solver can name as the neighbor of an encounter and at what cost to a headless run, how a trail is kept without touching the simulation, and how the camera lock meets GHOST CAMERA and the terrain that Demo and Dotio keep around the player.
- Far zoomed out an arrow is as small as its body, by the user's choice; whether a legend or the inspector should then carry the numbers is open.
- The arrow of a part that is drawn over its own body ends at the body's edge when its head starts inside the body and its tip lies outside: the part of the head inside the body stays under it. It was so before; with arrows that are often shorter than three radii it shows more often.
- Seen while measuring Demo's forces under reciprocal avoidance (24 agents, seed 42, five seconds): most agents move at MAX SPEED with SEEK at the full ACCELERATION across their course, and for three of the 24 AVOIDANCE cancels it to within two percent, so RESULT is close to zero while both parts are at the limit. Whether that is the solver holding a velocity that a neighbor's constraint binds, or a fault, is not examined; RESULT now shows it.
- `demo-clip.gif` on `main` differs from what this machine renders by one to three levels in about 90 edge pixels a frame, without this change touching what it shows; a change to Demo's normal view refreshes it.
