# Steering force arrows in every lab

Status: implemented · Branch: `feat/steering-force-arrows`, Kinetra `feat/steering-force-diagnostics` · Related: [roadmap: Show steering forces in all labs](../roadmap.md#next), [Kinetra roadmap: Shared steering force diagnostics](https://github.com/SMB-M87/Kinetra/blob/main/docs/roadmap.md#later), [debug layers under bodies](2026-11-27-paths-under-bodies.md)

Demo and Dotio show where an agent goes (VECTORS) and what its old feelers touch (STEERING PROBES), but not what steering does to it. i4sim already draws its steering forces as arrows, in the same thin style as a velocity. Kinetra gets the forces of `steer()` and one arrow geometry for velocities and forces; Demo and Dotio replace their probes with a FORCES layer, and i4sim's forces take the force style, so a force looks the same in every lab and never like a velocity.

## Table of contents

- [Problem](#problem)
- [Goals and non-goals](#goals-and-non-goals)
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

- Kinetra's `steer()` (`external/Kinetra/src/simulation/steering.cpp`) combines arrival, separation and swept-box avoidance, which replaces the other two when it finds an obstacle, but returns only the result. Demo's legacy model calls it (`labs/demo/src/world/scene.cpp`, `Scene::local_acceleration`), so no view can say whether an agent is seeking, separating or avoiding. `priority_steer()` already returns its parts (`SteeringForces`); `avoid_collisions()` returns the bounded acceleration of the velocity it chose, which the caller can compare with the acceleration it asked for.
- Demo's STEERING PROBES (`labs/demo/src/presentation/renderer.cpp`) draws three fixed lines ahead of and behind every mover, 4 and 2 units long, that no steering code tests. Dotio's (`labs/dotio/src/presentation/presentation.cpp`) draws the three feelers steering wander tests, or, for every other enemy, the original game's probes, which nothing tests either.
- Every arrow is `kinetra::draw_debug_vector` (`external/Kinetra/include/kinetra/runtime/debug_view.h`): a 2-pixel shaft and two 5-pixel head lines. i4sim draws its four forces that way (`labs/i4sim/src/presentation/world_view.cpp`, `draw_mover_arrows`), the same as a velocity; the head is hard to see at a distance, and a force looks like a velocity.
- `kinetra_lab::draw_vector_start` (`labs/shared/include/kinetra_lab/under_bodies.h`) repeats the arrow length of `draw_debug_vector` (at least 1.5 units and 24 pixels), a copy that a change on either side must follow ([earlier decision](2026-11-27-paths-under-bodies.md#decisions)).

## Goals and non-goals

Goals:

1. Kinetra: `steer_forces()` returns the parts of `steer()` (seek, separation, avoidance) and its result, which equals `steer()` bit for bit; `steer()` itself is unchanged.
2. Kinetra: one headless arrow geometry (`kinetra/view/debug_arrow.h`) with a velocity style that draws exactly what `draw_debug_vector` draws today and a force style with a thicker, longer shaft and a filled head; `draw_debug_force` in the runtime.
3. Demo: FORCES replaces STEERING PROBES, with the parts SEEK, AVOIDANCE and SEPARATION while it is on. The scene records the forces only while the layer shows them, so a headless run computes nothing extra.
4. Dotio: FORCES replaces STEERING PROBES and draws each active enemy's steering, the velocity change its state applied in the last update, which it already keeps.
5. i4sim: the four FORCES parts use the force style; target arrows and the VELOCITY and ACCELERATION lines stay as they are.
6. Every force arrow goes under the moving bodies, with its start over its own body, as the vectors do; `draw_vector_start` takes the style and uses the shared geometry instead of its copy.

Non-goals:

- Diagnostics for `tangent_steer()`, which no lab calls, and for the neighbor behind a predicted encounter ([open points](#open-points)).
- i4sim's simulation logic, its force values and its VELOCITY and ACCELERATION lines.
- Dotio's wander feelers as steering inputs: the logic keeps them; only their drawing goes.

## Decisions

| Decision | Choice | Why |
| --- | --- | --- |
| Where the parts of `steer()` come from | A new `steer_forces()` beside `steer()`, both on one template; `SteerForces{seek, separation, avoidance, acceleration}` | Callers that only steer keep their call and their cost; a view asks for the parts only when it shows them |
| What the parts mean | `seek`: arrival's capped acceleration; `separation`: the push added for personal space, before the cap; `avoidance`: the acceleration that replaces the others when an obstacle lies ahead, else zero; `acceleration`: the result | The three steps of `steer()` as the code runs them; with avoidance the other two are still shown, as what avoidance overrode |
| Reciprocal avoidance | No engine change: Demo's SEEK is what `avoid_collisions()` returns for the same preferred velocity with no neighbor, AVOIDANCE the result less that | The acceleration toward the preferred velocity is not `steer()`'s seek, because avoidance reaches the preferred velocity within one tick, not within `response_time`; a second call with no neighbors, made only while the layer shows, gives exactly what the agent would do alone |
| Arrow geometry | Headless, in `kinetra/view/debug_arrow.h`: `ArrowStyle` (shaft width, head side and angle, shortest length, filled or open head), `vector_arrow` (2 px shaft, 5 px head lines at 0.6 rad, at least 1.5 units and 24 px: today's arrow, computed the same way, so it draws the same pixels), `force_arrow` (3 px shaft, a filled head of 13 px sides at 0.4 rad, 12 × 10 px, at least 40 px) and `debug_arrow()` | Testable without a window; one definition for Kinetra's drawing and Lab's under-body start |
| Velocity arrows | Unchanged | The roadmap asks to keep velocity and force distinct; changing both would make every capture stale for nothing |
| Layer label | FORCES in Demo, Dotio and i4sim, with parts where there are several | i4sim's label; one name for one thing across the labs |
| Demo's parts | SEEK, AVOIDANCE, SEPARATION, all on when FORCES turns on; colors green, red and violet | i4sim's SEEK is green and its collision red; violet is free in Demo |
| Dotio's force | One row with a swatch, the enemy's steering of the last update, 80 world units per legacy pixel per update (a wandering enemy's push of 0.75 is 2.4 units), pink `{1, 0.4, 0.9}` | It is the one force Dotio's enemies have, and the inspector already shows it as STEERING; pink is no AI state's color, and the old orange is close to the crates' vectors |
| Forces under bodies | As vectors: under every moving body, the start of the own arrow over its body | The rule of [debug layers under bodies](2026-11-27-paths-under-bodies.md); the roadmap item asks it again |
| One design document | Here in Lab | Most of the change is in Lab |

## Design

**Kinetra.** `steer_validated` returns `SteerForces` instead of `Vec2`; `steer()` returns its `acceleration`, `steer_forces()` the whole struct, for a `Body` and for a `ValidBody`. `debug_arrow(position, vector, pixels_per_unit, style)` returns the arrow as `DebugArrow{start, tip, base, left, right, width, filled_head}`, or nothing for a zero vector: the tip lies `max(|vector|, min_length, min_pixels / ppu)` from the start; the head's corners lie `head_length` pixels back from the tip and `head_width / 2` to each side (the velocity style's two lines are 5 pixels at ±0.6 rad, so its corners are those lines' ends). `draw_debug_arrow` draws a shaft from start to tip (velocity) or to the base (force), then two lines or a filled triangle. `draw_debug_vector` and the new `draw_debug_force` call it with their style.

**Lab.** `draw_vector_start` takes an `ArrowStyle` (default the velocity style) and asks `debug_arrow` for the length. Demo's `Scene` gets `record_forces(bool)` and `forces(id)`: while on, `local_acceleration` stores each steered body's `SteerForces`, from `steer_forces()` in the legacy model or from the reciprocal result. The debug panel sets the flag from FORCES and Debug Mode through `FrameCommands`, and the renderer draws the parts that are on with `draw_debug_force`, at 0.15 s² per unit (12 units/s² is 1.8 units). Dotio draws `enemy.steering()`. i4sim's `draw_mover_arrows` uses the force style for the four forces.

## Affected areas

- Kinetra: `include/kinetra/simulation/steering.h`, `src/simulation/steering.cpp`, new `include/kinetra/view/debug_arrow.h`, `include/kinetra/runtime/debug_view.h`, `tests/simulation_tests.cpp` or the steering tests, `tests/presentation_tests.cpp`, `tests/runtime_tests.cpp`, `src/simulation/README.md` (solver diagnostics), roadmap.
- Lab: `labs/shared/include/kinetra_lab/under_bodies.h`; Demo `debug_panel.*`, `input/commands.h`, `application.cpp`, `world/scene.*`, `presentation/renderer.*`, tests, README; Dotio `application.h`, `presentation/presentation.cpp`, tests, README; i4sim `presentation/world_view.cpp`; `tools/capture` (row labels); `docs/architecture.md`, `docs/media`, roadmap.

## Test plan

| Goal | Scenario | Check | Level |
| --- | --- | --- | --- |
| 1 | Seek alone, seek with separation, avoidance that replaces both; `Body` and `ValidBody` give the same parts | Kinetra `kinetra_behavior:steer_forces names the part of steer() that decides its acceleration`; every existing `steer` case unchanged | Targeted |
| 1 | Invalid settings and bodies | `kinetra_behavior:steer_forces rejects what steer rejects` | Targeted |
| 2 | The vector style is the old arrow; the force style's length, width, head and no world minimum | `kinetra_presentation:a vector arrow keeps the shape draw_debug_vector always drew`, `…a force arrow is thicker, at least 40 pixels long and ends in a filled head` | Targeted |
| 2 | A force draws at two zooms with a filled head where a vector draws nothing | `kinetra_engine_graphics:input drawing and resizing reach SDL and OpenGL` | Full (graphics) |
| 3 | Recording changes no motion in either model; the parts add up to the acceleration; asleep agents and the manually steered player have none; turning it off clears them | `kinetra_demo:recorded steering forces explain the acceleration and change no motion` | Targeted |
| 3 | FORCES lists SEEK and AVOIDANCE, SEPARATION only for legacy steering, with swatches; Debug Mode gates the recording | `kinetra_demo:FORCES lists its parts while it is on and makes the scene record the forces`, the updated layer cases | Targeted |
| 3, 6 | The seek force shows at two zooms; forces pass under the agents they cross | `kinetra_demo_graphics:routes and steering forces render at different camera zoom levels`, `…steering forces pass under the agents they cross` | Full (graphics) |
| 4 | FORCES row and swatch; the force passes under the player and starts over its own enemy | `kinetra_dotio:the layers section lists paths…`, `kinetra_dotio_graphics:an enemy's force passes under the player it crosses`, `…an enemy's force starts over the enemy itself` | Targeted, Full (graphics) |
| 5, 6 | i4sim's seek arrow in the force style passes under the movers it crosses | `kinetra_i4sim_graphics` seek-arrow case, its shaft now from `debug_arrow()` | Full (graphics) |
| — | Renamed rows: the capture clicks and the launcher's start-up layers | `kinetra_capture:the Dotio debug clicks find their rows…`, `kinetra_smoke` and launcher graphics cases | Targeted, Full |

## Review

| Finding | Resolution |
| --- | --- |
| The first reciprocal SEEK was `steer()`'s acceleration, which `avoid_collisions()` does not apply: it reaches the preferred velocity within one tick, so an agent alone showed an AVOIDANCE arrow | SEEK is `avoid_collisions()` with no neighbor, made only while recording; the scene test checks that SEEK and AVOIDANCE add up to the result |
| The head corners were first named against the arrow's direction, and `draw_debug_vector` would have drawn its two head lines in the other order | `left` lies to the left of the direction; the head lines are drawn in the old order |
| Bodies are renumbered when terrain streams, so a recorded force could be drawn on another body for a frame | `keep_only()` clears the recorded forces |
| The first Dotio crossing test found no enemy force inside the player in 3000 frames: enemies keep their distance | The player walks to the middle of the nearest enemy's force; the crossing may lie within 0.8 of the player's radius |
| Each new under-bodies test must fail on the old order | Moving the force drawing after the bodies fails both the Demo and the Dotio case; restored, they pass |
| Kinetra's `ui-debug-layers` GIF and its descriptions name STEERING PROBES | Refreshed on the Kinetra branch with the README's alt text and the media guide |

## Verification

Engine at Kinetra `feat/steering-force-diagnostics` (`b14e6aa`) for the rows below; after merging Lab `main` with #175, the pointer is Lab `main`'s, Kinetra `8515179` (`perf/stall-valid-bodies`), which holds this branch's Kinetra commits (merged as Kinetra#87) and Kinetra#88's stall detector on `ValidBody`. Measured again there: `ctest --preset dev -LE soak -R '^kinetra_demo|^kinetra_dotio:|^kinetra_lab:|^kinetra_menu:|^kinetra_capture|^kinetra_i4sim'` 419 of 419, `ctest --preset graphics -L graphics` 48 of 48, `kinetra_capture_smoke` and `kinetra_smoke` 9 of 9, and `i4sim-debug` rendered pixel for pixel as committed. The whole tour (`kinetra_capture --tour-check 1000000`) passed before the merge: 19,129 frames, 318 s.

| Command | Result |
| --- | --- |
| Kinetra: `cmake --build --preset dev && ctest --preset dev` | 393 of 393 passed |
| Kinetra: `cmake --build --preset graphics && ctest --preset graphics -L graphics` | 26 of 26 passed |
| Lab: `cmake --build --preset dev && ctest --preset dev -LE soak -R '^kinetra_demo\|^kinetra_dotio:\|^kinetra_lab:\|^kinetra_menu:\|^kinetra_capture'` | 211 of 211 passed |
| Lab: `cmake --build --preset graphics && ctest --preset graphics -L graphics` | 48 of 48 passed |
| Lab: the changed files rebuilt in `dev` and `graphics` | No warnings |
| Mutation: force drawing moved after the bodies in Demo and Dotio | Both under-bodies cases fail; restored, both pass |
| `tools/capture/capture_media.sh build-graphics` with the Dotio, i4sim and Demo rows of the media guide and `ui-debug-layers` | Changed by this branch and committed after a look: `dotio-debug`, `dotio-debug-clip`, `i4sim-debug`, `i4sim-debug-clip`, the six `i4sim-showcase-*-clip`s and Kinetra's `ui-debug-layers`. `demo`, `demo-clip`, `demo-debug-clip`, `dotio`, `dotio-clip` and `dotio-settings` came out unchanged. `demo-debug`, `i4sim` and `i4sim-clip` differ without showing a force: `demo-debug` differs between a run alone and a run after other scenes in one process, and `i4sim` and `i4sim-clip` show a later moment, picked by the motion that `main` already has; left as they are ([open points](#open-points)) |
| `python3 external/Kinetra/tools/check_docs.py` (both repositories), `check_copies.py --term 'STEERING PROBES' --term 'steering probe' --term probes --term feelers --term draw_debug_vector` | Links resolve; the remaining hits are dated design documents, Dotio's wander feelers (logic, unchanged), `steer`'s obstacle probes and the new mentions of `draw_debug_vector` |

## Pull request

**Kinetra** — `feat(simulation): steering force diagnostics and a shared force arrow`

Summary: `steer_forces()` returns the parts of `steer()` (seek, separation, avoidance) and its result bit for bit; `kinetra/view/debug_arrow.h` gives a debug arrow's geometry without a window, with a vector style that draws exactly what `draw_debug_vector` drew and a force style (3-pixel shaft, filled 12 × 10 head, at least 40 pixels); `draw_debug_force` draws it. The design document is in Kinetra-Lab ([design](https://github.com/SMB-M87/Kinetra-Lab/blob/feat/steering-force-arrows/docs/design/2026-11-28-steering-force-arrows.md)). Merge before Kinetra-Lab's pull request, with a merge commit.

**Kinetra-Lab** — `feat: steering force arrows in every lab`

Summary: FORCES replaces STEERING PROBES in Demo (SEEK, AVOIDANCE, SEPARATION, recorded only while shown) and Dotio (each enemy's steering); i4sim's four forces take the force style; every force goes under the moving bodies with its start over its own body. Captures refreshed per the media guide. Depends on the Kinetra pull request, which merges first with a merge commit.

## Open points

- `tangent_steer()` returns only its acceleration; no lab calls it.
- A force alone does not say which neighbor caused a predicted encounter ([Kinetra's item](https://github.com/SMB-M87/Kinetra/blob/main/docs/roadmap.md#later)).
- `i4sim.png` and `i4sim-clip.gif` on `main` no longer match what the capture tool renders from `main`'s motion (a later moment of the floor's first 150 s), and `demo-debug.png` depends on the scenes captured before it in the same process. Neither shows a force; a change to i4sim's motion or to the capture tool refreshes them.
- A force arrow is at least 40 pixels long, so a very small force looks as long as a moderate one; its direction stays exact.
