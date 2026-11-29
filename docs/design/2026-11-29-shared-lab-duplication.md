# Shared Lab duplication: one copy of what the applications repeat

Status: implemented · Branch: `ccr-658c965c-mx4ax5` (Lab, started on the branch of [#192](https://github.com/SMB-M87/Kinetra-Lab/pull/192), which merged before this pull request opened), `refactor/choice-lists-and-session-step` (Kinetra) · Related: [Kinetra#94](https://github.com/SMB-M87/Kinetra/pull/94), [i4sim convergence](2026-11-29-i4sim-convergence.md), roadmap *Split the large classes*

The user asked to apply coroutines and templates across Lab and Kinetra, because the code feels messy and its parts could be separated better. A survey of both repositories on 2026-11-29 found few places for either technique and the real mess elsewhere: eight classes that each do too much, and about 180 lines that the three applications, the launcher and the capture tool repeat. This first phase removes the repeated lines. The large classes follow in later phases, as roadmap items.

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

Three read-only surveys of `labs/`, `launcher/`, `tools/capture/` and `external/Kinetra` on 2026-11-29, at Lab `81221ea` and Kinetra `3165321`. Line numbers are of that state.

**What repeats between the applications.**

| Group | Copies | Where |
| --- | --- | --- |
| Choice list in a debug menu: a `DebugFolds::list()` heading, then one choice row per enum value that sets the value and closes the list | 5 | `labs/demo/src/debug_panel.cpp:69` and `:102`, `labs/dotio/include/dotio/application.h:154`, `labs/i4sim/src/controller.cpp:464` and `:482` |
| RUNNING and SINGLE TICK rows, the layer row with a swatch, and the dispatch over the open section | 3 each | The same three files |
| Steps of a session's frame: rows only while the menu shows, keys withheld while a number is typed, the inspector's area, update and reset, the tick budget around `advance`, `debug_rows_of` | 3 | `labs/*/src/presentation/session.cpp` |
| A route drawn as a polyline of one width | 3 | `labs/demo/src/presentation/renderer.cpp`, `labs/dotio/src/presentation/presentation.cpp`, `labs/i4sim/src/presentation/world_view.cpp` |
| A whole number read from a command-line argument, with a range | 6, in three kinds (below) | `labs/shared/include/kinetra_lab/inspector_trace.h:15`, `labs/i4sim/tests/sweep_main.cpp:25`, `labs/i4sim/src/main.cpp:14`, `labs/dotio/src/main.cpp:45`, `labs/demo/src/main.cpp:54`, `launcher/src/main.cpp:20` |
| The trace loop of `--inspect` | 3 | The three `main.cpp` files |
| Test helpers: the tally of passing events, and `wall()` and `mover()` | 2 each | `labs/demo/tests/passing_tests.cpp`, `labs/dotio/tests/passing_tests.cpp`, `labs/demo/tests/showcase_tests.cpp` |
| The handling of a session's request (exit, back to the menu, show its configurations) | 2 | `tools/capture/src/tour/tour.cpp:153-163`, with the comment "as in run_launcher", and `external/Kinetra/src/runtime/launcher.cpp:349-360` |

**The six number parsers are three kinds.** Reading them for the change showed that they are not six copies:

| Kind | Where | On `abc` | On `+5` or ` 5` |
| --- | --- | --- | --- |
| Strict, `std::from_chars` | `inspector_argument`, the sweep tool's `number` | The caller's message | Refused |
| Lenient, `std::stoi` or `std::stoull` | `--frames` and `--seed` of Demo, Dotio and i4sim, `--frames` and `--agents` of the launcher | The library's own word: `Demo: stoi`, `stoull` | Accepted |
| Lenient with a catch | The launcher's `--seed` | `Invalid seed` | Accepted |

`std::stoull` also wraps a minus sign: Dotio read `--seed -18446744073709551615` as seed 1. One function cannot copy all three, so merging them changes these edges (*Decisions*).

**What does not repeat, although it looks alike.** The grids of Dotio and Kinetra use different conventions; the passing adapters of Demo, Dotio and i4sim build their movers by application policy; the `*_name` switches keep the compiler's missing-case warning; the launcher's registrations erase a type on purpose. These stay as they are.

**Coroutines.** The code base has none. The state machines in the simulations are reactive: every phase tests its cancel conditions each tick, and other code reads the state from outside. An i4sim simulation must stay a deep copy ([simulation.h](../../labs/i4sim/include/i4sim/simulation/simulation.h), "Copies are deep: tests copy a running simulation to branch off a replay"), and a coroutine frame cannot be copied. The one clean fit was the frame arithmetic of the capture tool's scene scripts, at the cost of a hand-written generator type, because `std::generator` is C++23 and the compilers build C++20.

**Templates.** The existing ones take a callable and live in a `.cpp` or a small header (`WeightedGrid`'s `expand`, `shortest_clear_path`, `inspector_argument`). The survey found about four places where a template removes copies: the choice list (the enum type varies), the argument parser (the number type varies), a walk over Dotio's active pool slots, and the route polyline (the mapping to the screen varies). Everything else is a plain shared function.

**The large classes**, by how much they mix: `dotio::Application`, `dotio::World`, i4sim's `MotionStep`, `demo::Scene`, i4sim's `FactoryController`, `Simulation` and `SimulationCore`, the capture tool's `Tour`, and `kinetra::Runtime`. No include crosses a layer; the mixing is inside the classes.

## Goals and non-goals

Goals:

- Each group of the table above exists once, in the place the [conventions](../../external/Kinetra/docs/conventions.md) give it: a reusable mechanism in Kinetra, application policy in `kinetra_lab`, test helpers in `kinetra_lab_testing`.
- No behavior changes, with one exception the user chose: every golden, fingerprint and characterization test passes without a recorded line changing, and no capture changes. The exception is the command line: every documented error text stays word for word, and a text that is no number is now refused with that text (*Decisions*).
- The engine changes only by additions. No existing public signature changes.
- The conventions say that simulation state stays a value that can be copied, and that coroutines are therefore not used in it.
- The later phases are roadmap items, so the large classes are not lost.

Non-goals:

- Splitting any of the large classes: later phases.
- Coroutines, anywhere (*Decisions*).
- A base class that fixes the order of a session's frame (*Decisions*).
- One wording for the command-line errors (*Decisions*).
- Dotio's `TrackerData`, which calls members that do not exist (`labs/dotio/include/dotio/ai/tracker.h:84-88`) and compiles only because nothing instantiates it, and the virtual functions of Dotio's entities that no call reaches through a base: both go with the Dotio phase.

## Decisions

Settled with the user on 2026-11-29 in three rounds, after the surveys of *Problem*.

| Decision | Choice | Why |
| --- | --- | --- |
| Main goal | Separate responsibilities first; coroutines and templates only where they remove demonstrated duplication or a state machine | As recommended. Chosen over applying the techniques for their own sake, which the rule on abstraction speaks against, and over two separate changes |
| Coroutines | None | **Differs from the recommendation**, which was the capture tool only. Chosen over the capture tool, Dotio's enemies and i4sim's products. The gain in the capture tool does not outweigh a generator type of about 60 lines and a new concept in the code base; in a simulation a frame cannot be copied |
| First phase | The duplication between the applications | **Differs from the recommendation**, which was Dotio. Chosen over Dotio, i4sim and Demo. The large classes follow as later phases |
| Engine | Phase 1 may change Kinetra where the work asks for it | **Differs from the recommendation**, which was Lab only. Chosen over Lab only and over the engine first |
| Groups in phase 1 | All four: debug menus, session steps, test helpers and the command line | The command line **differs from the recommendation**, which left it out because every `main.cpp` is Full verification and the error texts differ |
| Session request handling | One public step in Kinetra that `run_launcher` and the capture tour both call | As recommended. Chosen over leaving it for the phase that splits `Tour` and over keeping the copy |
| Where the coroutine decision is recorded | This table, and one sentence in Kinetra's conventions | As recommended. Chosen over this document alone, which no later session reads at the start of a task, and over an ADR, which is for decisions that are hard to reverse |
| Shape of the shared session steps | Free functions in `kinetra_lab` that each session calls in its own order | As recommended. Chosen over a `LabSession<Derived>` base, which would force one frame order on three sessions that differ on purpose, and over the tick budget alone |
| Command-line error texts | Kept word for word; the shared function takes the range and the message | As recommended. Chosen over one wording, which changes visible text, the launcher's `seed` test and its README |
| Edges of the number parsers | One strict parser for all six, as a `fix` commit of its own with tests: text that is no number gets the program's own message instead of `stoi`, and a plus sign, a space before the number and a minus sign on a seed are refused | As recommended, asked on 2026-11-29 when the three kinds showed. Chosen over merging only the two strict copies, which leaves four, and over dropping the group |
| Pull requests | The agent opens both when the work is done locally and reviewed: Kinetra first, then Lab; the user merges | As recommended. Presentation code, every `main.cpp` and the launcher loop are verified only when CI passes |
| Stack | This branch is built on #192 | The user's instruction of 2026-11-29. #192 merged on the same day, while this branch was verified, so the pull request goes to `main` and shows only its own commits |

## Design

A draft; the names are proposals until the code exists.

### Kinetra

- **Choice list.** `DebugFolds` gains a member template, `choices<Value>(entries, DebugChoices<Value>)`, that appends the heading of a list and, while the list is open, one choice row per value. `DebugChoices<Value>` is a parameter object with named fields, as the conventions ask beyond four parameters: `label`, `values`, and the functions `name` (a value's text), `current` (the value in effect) and `choose` (applies one), plus the heading's `depth`. The member closes the list after `choose`. It belongs with `DebugFolds` because it reads and writes that class's own state.
- **Session request.** `SessionHost::step(elapsed, input, camera, menu)` advances the running session and serves its request. It returns a `SessionStep`: `running`, `menu` (the session was destroyed, on `configurations` with the menu's page of what ran open) or `exit` (left to the caller, the session still alive). It takes the `LaunchMenu` as a parameter, since the host does not own one. `run_launcher` and `capture::Tour` call it in place of their own copies.
- **Conventions.** One sentence under the determinism rule: simulation state is a value that can be copied, so a simulation holds no coroutine frame.

### Lab

- **`kinetra_lab/debug.h`** (headless):
  - `add_run_rows(entries, RunControls)`: the RUNNING and SINGLE TICK rows from three functions, `running`, `toggle` and `single_tick`, since pausing differs per application: Demo asks for a pause on the next frame, Dotio flips a flag, i4sim calls its simulation.
  - `layer_row(label, flag, color, depth)`: Demo's and Dotio's check row with a swatch. i4sim's layer rows read a `ViewLayers` value, not a flag, and stay as they are.
  - `add_sections(entries, folds, {{label, add}, ...})`: every heading in order, and the rows of the open section below its heading.
- **`kinetra_lab/session.h`** (needs the runtime): `rows_while_shown(menu, rows)`, the menu's rows only while it shows, and `timed_ticks(budget, advance)`, which runs a frame's ticks and records in the tick budget the ticks the callable returns and the time it took. i4sim's count, which starts again after a restart, stays in the callable it passes.
- **`kinetra_lab/under_bodies.h`**: `draw_route(runtime, start, route, color, to_world)`, a function template over the mapping to the world: `std::identity` in Demo, `to_world` in Dotio, `flip_y` in i4sim.
- **`kinetra_lab/arguments.h`** (headless, standard library only): `number_argument<Number>(text, message, minimum, maximum)`, the whole text or `std::invalid_argument(message)`. `inspector_argument` and the sweep tool's `number` are calls of it with their own messages, with the behavior they had. Demo, Dotio, i4sim and the launcher pass theirs; i4sim keeps two: `Invalid numeric argument` for a text that is no number and `Argument outside supported range` for a number above what the option takes.
- **Tests:** `PassingTally` in `kinetra_lab/testing/test_support.h`, which Demo's and Dotio's `Run` derive from; Demo's `wall()` and `mover()` in `demo/testing/bodies.h`, through a new `kinetra_demo_testing` target, as i4sim has.
- **i4sim's choice lists** keep their rule that a choice equal to the current value only closes the list, because configuring motion replans every route: the rule is inside the `choose` function i4sim passes.
- **The capture tour** calls `SessionHost::step()` where it held a copy of `run_launcher`'s lines.

### What stayed as it was

Read again for the change, three parts of the plan did not hold:

- **The `--inspect` trace loop.** Demo's and Dotio's are five lines around a different advance and a different inspection, and i4sim's loop also times its ticks and stops with the simulation. A shared loop would need two callables and save no line.
- **More session steps.** The keys a typed number takes (`without_keys`), the inspector's area and drawing (`inspector_area`, `draw_inspector`), the pause (`ModalPause`) and the rows a tool sees (`debug_rows_of`) were shared already. What a session does around them (Dotio's selection and ghost camera, i4sim's early return under a panel) is its own.
- **The section dispatch stays in Lab.** It uses only `DebugFolds`, so it is a mechanism by the conventions' rule, but the engine's part of this phase was settled as the choice list and the session step; it can move to `DebugFolds` when a consumer outside Lab builds sections.

### Order

1. Kinetra: the two additions with their tests, the guides, the sentence in the conventions, the roadmap item.
2. Lab, one step per commit, each built and tested before the next: the choice lists; the run rows, layer row and sections; the test helpers; the shared number parser as a refactor of the two strict copies; the fix of the four lenient ones; the session steps; the route line; the tour.
3. The documentation and the roadmap items for the later phases.

## Affected areas

- Kinetra: `include/kinetra/view/debug_menu.h` (`DebugChoices`, `DebugFolds::choices`), `include/kinetra/runtime/launcher.h` and `src/runtime/launcher.cpp` (`SessionStep`, `SessionHost::step`, `run_launcher` on it), `tests/presentation_tests.cpp`, `tests/launcher_tests.cpp`, `docs/engine/launcher-overlays.md`, `src/runtime/README.md`, `tests/README.md`, `docs/conventions.md`, `docs/roadmap.md`.
- Lab, shared: `labs/shared/include/kinetra_lab/` (`arguments.h` new, `debug.h`, `session.h`, `under_bodies.h`, `inspector_trace.h`), `labs/shared/tests/`.
- Lab, applications: `debug_panel.cpp` (Demo), `application.h` (Dotio), `controller.cpp` (i4sim); the three `presentation/session.cpp`; `renderer.cpp`, `presentation.cpp`, `world_view.cpp`; four `main.cpp`, the launcher's included; `labs/i4sim/tests/sweep_main.cpp`; the passing and showcase tests and `demo/testing/bodies.h` (new).
- Lab, tools and build: `tools/capture/src/tour/tour.cpp`; the root `CMakeLists.txt` (`kinetra_lab_add_argument_check`), the CMake of the three applications and the launcher; three rows in `tools/verify/impact.md`; the `external/Kinetra` pointer.
- Lab, pages: `labs/README.md`, the READMEs of Demo, Dotio, i4sim, the launcher and the capture tool, `docs/launcher-overlays.md`, `docs/roadmap.md`, the functionality index in `AGENTS.md`.
- Public API: additions to `kinetra::DebugFolds` and `kinetra::SessionHost`, and the types `DebugChoices` and `SessionStep`. No blueprint field and no command-line option changes; the command line's edges change as *Decisions* says.
- Media: none. Kinetra's media guide names `ui-launcher` for a change to `SessionHost` or `run_launcher`; this change does not alter what that GIF shows, and no capture is refreshed.

## Test plan

Level: **Full**, since the change holds presentation code, every `main.cpp`, the launcher loop, CMake and the pointer.

| Goal | Scenario | Check |
| --- | --- | --- |
| A choice list from `DebugFolds::choices` | Closed, open, the value in effect marked, a choice applied and the list closed, the value in effect chosen again, a deeper list, a missing function | Kinetra `kinetra_presentation`, two new cases; each fails when `close_list()` is left out |
| The lists of the applications as before | AVOIDANCE and WANDER (Demo), WANDER (Dotio), PROFILE and PLANNER (i4sim): values, marks, a choice, the list closing, i4sim's rule for the value in effect | The existing cases of `kinetra_demo`, `kinetra_dotio` and `kinetra_i4sim_controller`, unchanged |
| A session's request served in one place | No session, a first frame, a later frame, `exit`, `menu`, `configurations` on the page of what ran | Kinetra `kinetra_launcher`, one new case; it fails when the configuration page is not opened. `run_launcher` itself: Kinetra's `kinetra_engine_graphics` and Lab's `kinetra_graphics` |
| Run rows, layer row, sections | Labels, kinds, depths, state and actions of each helper | `kinetra_lab`, three new cases; per application the existing RUNNING, SINGLE TICK and section cases |
| Session steps | No rows and no call while the menu is hidden; ticks run once and their cost recorded; a frame without ticks records nothing | `kinetra_lab`, two new cases; the sessions themselves in the three `*_graphics` suites |
| The route line | Routes in Demo, Dotio and i4sim | The presentation suites, which check routes under and over bodies; six screenshots compared byte for byte before and after |
| The number parser | Whole numbers at and inside the limits; empty, text, a plus sign, spaces, trailing characters, a hexadecimal or exponent form, a minus sign on an unsigned type, overflow, out of range | `kinetra_lab`, two new cases |
| The command line of each executable | Text, a plus sign and a value above the limit for Demo; text and zero frames and a text or negative seed for Dotio; text, a trailing character, a negative number and too many ticks for i4sim; a plus sign on the seed, text frames and too many agents for the launcher | `kinetra_demo_arguments` (3), `kinetra_dotio_arguments` (4), `kinetra_i4sim_arguments` (4), `kinetra_launcher:` (7), window-free; 8 of the 18 fail on the old parsers |
| The passing tally and Demo's bodies | The passing suites of Demo and Dotio and Demo's showcase suite | `kinetra_demo_passing`, `kinetra_demo`, `kinetra_dotio`, unchanged cases |
| The tour on the engine's step | Every request of the tour: scenarios, difficulties, blueprints, LAUNCHER and EXIT | `kinetra_capture` and `kinetra_capture_smoke`; the whole tour played before and after |
| Nothing else moved | Every seeded run | The golden, pressure, contact, fingerprint and characterization suites, with no recorded line changed |

## Review

The author's review of the whole diff against the head of #192 (`git diff 81221ea...HEAD`, the same tree as `main` after its merge) and of Kinetra's against its `main`, on 2026-11-29.

| Finding | Resolution |
| --- | --- |
| The first `DebugFolds::choices` took seven positional parameters, against the conventions' rule beyond four | A parameter object, `DebugChoices<Value>`, with named fields |
| `DebugChoices` without default member initializers warned (`-Wmissing-field-initializers`) wherever a designated initializer left a field out | Every field has one, as `DebugEntry`'s have |
| The six number parsers were planned as one refactor, but they are three kinds with different edges (*Problem*) | Asked the user; split into a refactor of the two strict copies and a `fix` of the four lenient ones, with a check per executable |
| The example given to the user for Dotio's wrapped seed, `-4294967295`, was wrong: `std::stoull` wraps in 64 bits, so that value was already refused | The check uses `-18446744073709551615`, which the old parser read as seed 1; reported to the user |
| The overlay guide's suite table said `kinetra_lab` tests the route line, which needs a `Runtime` | Removed from that row; the presentation suites and the screenshots cover it |
| The planned shared `--inspect` loop and further session steps would have saved no line | Left out, with the reasons under *What stayed as it was* |
| `i4sim` now answers `--seed 42x` with `Invalid numeric argument`, where it said `Argument outside supported range` | Kept: the text is no number. Named in the commit, the README row and the pull request |
| The lines the change saves | The applications lose 129 lines net (143 added, 272 removed); the shared Lab headers gain 122 and the engine's code 69, comments included. The gain is one copy with a contract and a test, not a smaller code base |

Checked without a finding: lifetimes (the functions of a `DebugChoices` are copied into the rows, which borrow what the caller's lambdas borrow, as the hand-built rows did); the order inside `run_launcher` and `Tour::step` (advance, read the request, destroy before the menu draws); headless against runtime (`debug.h` and `arguments.h` include no runtime header; `session.h` and `under_bodies.h` did already); each application's own test for its lists and run rows; the copies search (`check_copies.py` with the removed wordings as terms, and `git grep --recurse-submodules` for the moved names: every hit is a page this change wrote or history).

## Verification

Lab's code at `0ebc0da`, after which the branch changes only this page and its index, with Kinetra at `a84e827`, on the cloud machine (GCC 13.3, four threads, software OpenGL), 2026-11-29.

| Check | Command | Result |
| --- | --- | --- |
| Safety net before the first step | `cmake --build --preset dev`, `ctest --preset dev -j4` at `81221ea` | 461 of 461 passed, no warning |
| After every step | The targeted build and suites of the step, in `dev` | Passed at each of the eight steps; the choice lists also in `release` (177 of 177) |
| Whole branch, `dev` | `cmake --build --preset dev`, `ctest --preset dev -j4` | 482 of 482 passed, the soak, golden, pressure, contact, fingerprint and characterization suites included; 0 warnings |
| Headless | `cmake --build --preset headless`, `ctest --preset headless -LE soak` | 404 of 404 passed |
| Graphics, Lab | `cmake --build --preset graphics`, `ctest --preset graphics -L graphics` | 49 of 49 passed, the three `*_graphics` suites, `kinetra_graphics` and the smoke runs included |
| Kinetra, `dev` | `ctest --preset dev` in `external/Kinetra` | 406 of 406 passed, no warning |
| Kinetra, graphics | `ctest --preset graphics` in `external/Kinetra` | 432 of 432 passed, with `run_launcher returns to the menu on a menu request` and `... to the configuration page on a configurations request` |
| New engine cases fail without their rule | `close_list()` left out of `choices`; `show_configurations` left out of `step` | `kinetra_presentation` failed at "a choice closes its list", `kinetra_launcher` at "the page of what ran is open"; both pass with the rule |
| Command-line checks fail on the old parsers | `ctest --preset dev -R 'arguments:\|^kinetra_launcher:'` before the fix | 8 of 18 failed (text for Demo, Dotio, i4sim and the launcher, a plus sign for Demo and the launcher, a trailing character for i4sim); after the fix 18 of 18. Dotio's negative seed was then changed to the value the old parser wrapped, which that run did not measure |
| The route line draws the same | `kinetra_capture <dir> demo demo-debug dotio dotio-debug i4sim i4sim-debug launcher` before and after `74d1309` | Six files byte for byte the same. `demo-debug.png` differs between two runs of one build, so it proves nothing; after the change it equals the second of them |
| The capture tool | `ctest --preset dev -R '^kinetra_capture'`, `ctest --preset graphics -R kinetra_capture_smoke` | 36 of 36 and 1 of 1 passed |
| The whole tour | `kinetra_capture --tour -` before and after `e5ca67d` | Both play to the end with exit 0: 19,129 frames, 318 s, the same number before and after |
| Format, docs, table | `clang-format --dry-run --Werror` on every `.h` and `.cpp` of both repositories, `check_docs.py` in both, `ctest -R '^kinetra_verify_impact$'` | Clean; all links resolve in 130 and 115 pages; passed |

Not run here: the `windows` job (no MinGW on this machine) and CI as a whole. The change is at the Full level only when the pull requests' checks pass.

## Pull request

**Kinetra** · [Kinetra#94](https://github.com/SMB-M87/Kinetra/pull/94) · `refactor/choice-lists-and-session-step` → `main` · title: `feat(runtime): choice lists and a session step for any loop`

**Lab** · `ccr-658c965c-mx4ax5` → `main` · title: `refactor(labs): one copy of what the applications repeat`

The descriptions follow the workflow's parts and are written from this document: the summary of the first paragraph, the changes of *Affected areas*, this page as the design, the table of *Verification*, the findings of *Review*, and the order below.

Merge order: Kinetra's pull request with a merge commit; then Lab's, with its pointer at `a84e827`; then the pointer-only pull request that Kinetra's `lab-pointer` workflow opens. #192, which this branch started on, merged as `3fa857b`, whose tree is that of `81221ea`.

## Open points

- Later phases, in the roadmap item *Split the large classes* of Lab and of Kinetra: Dotio (`Application`, `World`, `TrackerData`, the unused virtual functions), Demo (`Scene`), the capture tool's `Tour`, i4sim (`MotionStep`, `FactoryController`, `SimulationCore`) after #192 and the two items of *Next*, and the engine (`Runtime`, `World::step`, `debug_view.h`).
- `kinetra_lab::add_sections` uses nothing of Lab. It can move to `DebugFolds` when a consumer outside Lab builds sections.
- `demo-debug.png` differs between two runs of one build. The tick budget follows the wall clock, so the number of ticks in a frame can differ; the roadmap's *Reproducible Dotio captures* looks at the same for Dotio.
