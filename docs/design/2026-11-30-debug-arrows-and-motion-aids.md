# Debug arrows that read as a share of the limit, and aids that explain motion

Status: draft · Branch: step 1 `ccr-0a81cc2f-b4z5zb`, Kinetra `feat/proportional-debug-arrows`; step 2 not started · Related: [steering force arrows](2026-11-28-steering-force-arrows.md), [roadmap: Aids that explain why an agent deviates](../roadmap.md#next), [Kinetra roadmap: Show the neighbor behind a predicted encounter](https://github.com/SMB-M87/Kinetra/blob/main/docs/roadmap.md#later)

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
4. Demo and Dotio name the layer VELOCITY, as i4sim does; i4sim draws its velocity and its result as arrows in the shared styles.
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
| Reference length | One world length per lab, about three times the radius of its usual agent: Demo 1.5 units, Dotio 3 units, i4sim 1.5 times the blueprint's largest mover extent | Arrows of different bodies compare with each other, and a full arrow reaches clear of the body it starts in |
| Which limit is 100% | The body's own limit at that moment: Demo MAX SPEED and ACCELERATION; i4sim SPEED and FORCE per step; Dotio the force of the enemy's state and the speed that force settles at, the player's own gain and settling speed; a crate, which has no limit, the fastest enemy state's speed | The question an arrow answers is how close this body is to what it can do |
| A value above the limit | Drawn at its true length, not clipped | A part before the cap may exceed it, and the excess is what the cap removes |
| A shaft thinner than a pixel | Widened to one screen pixel; no length changes | The rasterizer drops a thinner line, and an arrow must not vanish before its body does |
| Arrows shorter than twice their head | The whole arrow shrinks in proportion, head and shaft | A head longer than the arrow would point past its tip and overstate the value |
| RESULT's look | The force style with a wider shaft and head, white, drawn over the parts | It is a force like its parts and must stand out among them in every lab's colors |
| Dotio's parts | STATE: what the AI state applied; PASSING: the approach to a passing target, which replaces the state's part; SEPARATION: the push out of the neighbors the enemy overlaps; RESULT: their sum | These are the three things that change an enemy's velocity in an update besides friction (`Enemy::update`) |
| i4sim's ACCELERATION row | Renamed RESULT; `Layer::acceleration` becomes `Layer::result` | One name for the applied change in every lab |
| One design document | Here in Lab, for both steps | Most of the change is in Lab; a stack shares the document of its first branch |

## Design

**Kinetra, `kinetra/view/debug_arrow.h`.** `ArrowStyle` holds the shaft's width and the head's side as fractions of the reference length, the head's angle and whether the head is filled; the pixel sizes and both shortest lengths go. Three styles: `velocity_arrow` (thin shaft, two head lines), `force_arrow` (wider shaft, filled head) and `result_arrow` (wider still). `debug_arrow(position, vector, reference, pixels_per_unit, style)` returns the arrow from `position` to exactly `position + vector`, both in world units, or nothing for a zero vector. Its strokes are the style's fractions of `reference`; an arrow shorter than twice its head's length is the same arrow scaled down to that length; `pixels_per_unit` only widens a shaft below one pixel. `arrow_vector(value, limit, reference)` is `value × reference / limit`, the vector to draw for a value with a limit, and zero for a limit that is not positive.

**Kinetra, `kinetra/runtime/debug_view.h`.** `draw_debug_arrow(runtime, position, vector, reference, color, style)` and `draw_debug_arrow_within(…, radius, …)` replace `draw_debug_vector`, `draw_debug_force` and the old `draw_debug_arrow_within`; `draw_debug_arrow(runtime, arrow, color)` stays.

**Demo.** The renderer draws each moving body's velocity as `arrow_vector(velocity, max_speed, 1.5)` and each recorded part as `arrow_vector(part, max_acceleration, 1.5)`, with the limits of the tuning that the scene steers by. FORCES gets the part RESULT, `SteerForces::acceleration`, on with the other parts. The row VECTORS becomes VELOCITY.

**Dotio.** `Enemy` keeps the parts of its last update next to `steering()`: the state's or the passing approach's velocity change, as today, and the velocity change of the separation step, measured around the contact loop in `spatial_partitioning` without changing what it computes. The presentation draws them against the state's force times the difficulty's movement multiplier, and velocities against the speed that force settles at under friction. FORCES lists STATE, PASSING, SEPARATION and RESULT; VECTORS becomes VELOCITY.

**i4sim.** `draw_mover_arrows` draws the velocity in the velocity style against `speed_per_step`, the four forces in the force style and RESULT (`SteeringForces::acceleration`) in the result style against `force_per_step`, all with one reference length from the blueprint's mover extent; the three scale constants go.

**The 100% ring.** Each lab draws a circle of the reference length around its selected body while VELOCITY or FORCES is on, in the layer's color at low opacity.

## Affected areas

- Kinetra: `include/kinetra/view/debug_arrow.h`, `include/kinetra/runtime/debug_view.h`, `tests/presentation_tests.cpp`, `tests/runtime_tests.cpp`, `docs/engine/launcher-overlays.md`, `src/runtime/README.md`, `docs/media` (`ui-debug-layers`), roadmap.
- Lab: Demo `debug_panel.*`, `presentation/renderer.cpp`, tests, README; Dotio `entities/enemy.*`, `application.h`, `presentation/presentation.cpp`, tests, README; i4sim `simulation/view.h`, `controller.cpp`, `presentation/world_view.cpp`, tests, README; `tools/capture` (row labels); `docs/architecture.md`, `docs/media`, roadmap.

## Test plan

| Goal | Scenario | Check | Level |
| --- | --- | --- | --- |
| 2, 3 | An arrow ends at its vector, at any length; a zero vector gives none; the same world geometry at two zooms; a shaft below a pixel is one pixel wide; a short arrow is the full arrow scaled down; `arrow_vector` at, below and above the limit and for a limit of zero | Kinetra `kinetra_presentation` arrow cases | Targeted |
| 2, 3 | Each style draws through the runtime at two zooms | Kinetra `kinetra_engine_graphics` drawing case | Full (graphics) |
| 1, 2 | Demo: a body at top speed draws a velocity arrow one reference long, at half speed half; RESULT equals the recorded acceleration and shows with the parts | `kinetra_demo` layer cases, `kinetra_demo_graphics` arrow cases at two zooms | Targeted, Full (graphics) |
| 1, 5 | Dotio: the parts add up to the velocity change of the update; a passing enemy has PASSING and no STATE; recording changes no motion | `kinetra_dotio` enemy cases, the fingerprint cases unchanged | Targeted |
| 2, 3 | Dotio: an enemy's arrows have their share of the reference at two zooms | `kinetra_dotio_graphics` arrow cases | Full (graphics) |
| 1, 4 | i4sim: velocity and RESULT are arrows of the shared styles; a mover at full speed draws one reference length | `kinetra_i4sim` layer cases, `kinetra_i4sim_graphics` arrow cases | Targeted, Full (graphics) |
| 4 | Renamed rows: the capture clicks, the tour's labels and the launcher's start-up layers | `kinetra_capture`, `kinetra_smoke` and launcher cases | Targeted, Full |
| 6 | The ring shows for a selected body with a layer on, and not without a selection | One graphics case per lab | Full (graphics) |
| — | Arrows still pass under the bodies they cross and start over their own | The existing under-bodies cases of each lab | Full (graphics) |

## Review

## Verification

## Pull request

## Open points

- Step 2's design: what each solver can name as the neighbor of an encounter and at what cost to a headless run, how a trail is kept without touching the simulation, and how the camera lock meets GHOST CAMERA and the terrain that Demo and Dotio keep around the player.
- Far zoomed out an arrow is as small as its body, by the user's choice; whether a legend or the inspector should then carry the numbers is open.
