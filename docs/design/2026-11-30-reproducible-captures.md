# Reproducible captures: every due tick in the capture tool

Status: accepted · Branch: `ccr-7f42a56e-7o0yt5`, on [#212](https://github.com/SMB-M87/Kinetra-Lab/pull/212)'s `ccr-e4bba5fe-5cvlfa` · Related: [roadmap: A reproducible Demo debug capture](../roadmap.md#now), [motion aids, open points](2026-11-30-debug-arrows-and-motion-aids.md#open-points), [capture tool](../../tools/capture/README.md)

`demo-debug` came out different on two runs of the same build on one machine. The cause is the tick budget of every Lab session: a frame runs at most the ticks that fit in a share of its interval at the wall-clock cost earlier ticks took, so how many ticks a captured frame runs depends on how busy the machine is. This change lets the capture tool switch the budget off for the sessions it starts, so every capture runs exactly the ticks its script's time owes, and refreshes the captures that this changes.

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

Every Lab session limits the ticks of a frame with a `kinetra::TickBudget`: `budget_.ticks(kinetra_lab::tick_share * interval)` divides 75% of the frame's interval by the average wall-clock cost of the earlier ticks, which `kinetra::timed_ticks` measures with `std::chrono::steady_clock` (`labs/demo/src/presentation/session.cpp:80`, `labs/dotio/src/presentation/session.cpp:78`, `labs/i4sim/src/presentation/session.cpp:85`; `external/Kinetra/include/kinetra/view/timing.h:143`). The clock drops whatever the limit cuts off (`kinetra::TickClock::advance`). The capture tool advances a session by a scripted 1/60 s per step (`tools/capture/src/stage.cpp:110`) with the session's own budget, so a captured frame runs as many ticks as this machine managed at that moment.

Measured on this branch's base, with a temporary print of `demo::Application::ticks_run()` after each step of `demo-debug` (Demo at 120 UPS owes 2 ticks a step):

- A single run on an idle machine: steps 1 to 5 ran 1 tick each. The first ticks of Terrain are dear, the budget's cost rises at once and comes down by a quarter per frame, so the start of every Demo capture drops ticks.
- Ten runs at once on four cores: each run dropped a tick in 6 to 15 steps, at other steps in each (for example steps 1–10 and 108 in one, 1–9, 34, 56, 65 and 66 in another). The ten PNGs came out in 7 different versions.

The committed `demo-debug.png` matched none of them.

## Goals and non-goals

Goals:

- A capture of Demo, Dotio or i4sim runs the ticks its script's time owes at the session's UPS, whatever the ticks cost on the machine, in the screenshots and clips (`Stage`) and in the tour and the shared-UI clips (`Tour`).
- Two runs of the capture tool give the same files, also on a busy machine.
- The committed captures that this changes are refreshed.

Non-goals:

- A person's session keeps its budget: on a slow machine the simulation slows down, not the window.
- The graphics tests keep the budget; they check behavior, not pixels.
- *Reproducible Dotio captures* stays an item of its own: its scripts react to the world, and its tour chapter is checked separately.
- No engine change: `TickBudget` and `timed_ticks` stay as they are.

## Decisions

| Decision | Choice | Why |
| --- | --- | --- |
| Where the switch lives | `kinetra_lab::Session::run_every_due_tick()`, with a protected `frame_tick_limit()` that the three sessions call in place of their own `budget_.ticks(tick_share * interval)` | The share and the use of the budget are Lab policy (`kinetra_lab/debug.h`); one switch serves all three labs, and the three copies of the formula become one. Alternatives: a clock the engine's `timed_ticks` would take (an engine change for a tool's need, and a zero cost would leave the budget's first guess of 64 as a cap); a launcher option passed to every `create_session` (more plumbing for the same effect) |
| The limit while it is on | None: every tick the clock owes runs | It is what a machine that is fast enough runs, which is what a capture should show. The script chooses the elapsed time and the UPS, so no frame can owe an unbounded number of ticks; the clock still runs only what is due |
| Which sessions | Every session the capture tool starts: `Stage::start`, `start_dotio`, `start_i4sim`, and the sessions `Tour` starts through the launcher's menu | The same budget decides every lab's ticks; Dotio's and i4sim's captures came out the same so far only because their ticks are cheap enough |
| Media | Render every capture again with the new tool and commit each that changed; the shared-UI GIFs in Kinetra stay | A change to `Stage` makes all captures stale ([media guide](../media/README.md#which-captures-a-change-makes-stale)). Kinetra's table says a Lab change that alters only Demo in those GIFs waits for the next Kinetra change that makes them stale |

## Design

```mermaid
flowchart LR
    Stage["Stage::start / start_dotio / start_i4sim"] --> Switch["capture::run_every_due_tick(session)"]
    Tour["Tour::step: SessionHost::start"] --> Switch
    Switch --> Base["kinetra_lab::Session::run_every_due_tick()"]
    Base --> Limit["frame_tick_limit(budget, interval)"]
    Limit -->|"off (default)"| Budget["TickBudget::ticks(tick_share × interval)"]
    Limit -->|on| Max["no limit"]
```

- `kinetra_lab::Session` gets `run_every_due_tick()`, `runs_every_due_tick()` and the protected `frame_tick_limit(const TickBudget &, double interval)`. Demo, Dotio and i4sim call `frame_tick_limit` where they called `budget_.ticks(tick_share * interval)`; their budgets go on measuring, so nothing else changes in a person's session.
- `capture::run_every_due_tick(kinetra::Session *)` (`stage.h`) sets the switch on a Lab session and leaves any other session, or none, alone. `Stage` calls it after each of its three starts; `Tour::step` calls it right after `SessionHost::start`, before the session's first `advance()`.

## Affected areas

- `labs/shared/include/kinetra_lab/session.h`: the switch and `frame_tick_limit`.
- `labs/demo/src/presentation/session.cpp`, `labs/dotio/src/presentation/session.cpp`, `labs/i4sim/src/presentation/session.cpp`: the limit through `frame_tick_limit`.
- `tools/capture/include/capture/stage.h`, `tools/capture/src/stage.cpp`, `tools/capture/src/tour/tour.cpp`: the switch on every session the tool starts.
- `tools/capture/tests/capture_tests.cpp`: the new case.
- `docs/media/`, `launcher/previews/`: the refreshed captures and stills.
- `tools/capture/README.md`, `docs/media/README.md`, `docs/roadmap.md`.

## Test plan

| Goal | Scenario | Check |
| --- | --- | --- |
| A captured session runs the ticks its time owes | Demo and Dotio sessions advanced by one 2 s frame: with the budget they run its first guess (64); after `capture::run_every_due_tick` all 240 or 120 due ticks, frame after frame; i4sim's session takes the switch; no session (the menu) is accepted | New case in `kinetra_capture_tests`; fails when `frame_tick_limit` ignores the switch or the capture helper does not set it |
| A person's session keeps the budget | The same Demo and Dotio sessions without the switch run 64 ticks | The same case |
| Two runs give the same files under load | Every scene, two runs of the old and two of the new tool at once beside four busy loops on four cores | Compare all files of each pair |
| Existing behavior | The sessions' suites, the capture smoke test and the Lab suites | Targeted and Full levels below |

## Review

## Verification

## Pull request

## Open points
