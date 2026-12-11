# Labs

Applications and experiments built on the public Kinetra APIs. Each lab owns its application logic, presentation and tests; reusable engine functionality belongs in Kinetra. The [applications table](../README.md#applications) lists their targets.

## Table of contents

- [Visual overview](#visual-overview)
- [Shared Lab code](#shared-lab-code)
- [Build and run](#build-and-run)
- [Verification](#verification)

[Parent guide](../README.md) · [Documentation index](../docs/README.md)

Directory guides: [demo](demo/README.md), [dotio](dotio/README.md), [i4sim](i4sim/README.md), [evo](evo/README.md).

## Visual overview

Each application owns its policy and tests while consuming shared engine mechanisms.

```mermaid
flowchart TD
    Launcher["Bundled launcher"] --> Demo["Demo: terrain and agents"]
    Launcher --> Dotio["Dotio: survival and AI"]
    Launcher --> Factory["i4sim: factory simulation"]
    Demo --> Engine["Public Kinetra APIs"]
    Dotio --> Engine
    Factory --> Engine
    Demo -.-> Common["labs/shared: Lab policy"]
    Dotio -.-> Common
    Factory -.-> Common
```

## Shared Lab code

Code shared between applications stays application-neutral ([Lab boundaries](../.agents/README.md#lab-boundaries)):

- [shared/include/kinetra_lab](shared/include/kinetra_lab/) (target `kinetra_lab`, header-only; include as `"kinetra_lab/input.h"`) holds the policy every application shares: `kinetra_lab::Session` (Escape never closes a Lab window, and `frame_tick_limit` bounds a frame's ticks by its `kinetra::TickBudget` unless a tool called `run_every_due_tick()`), `kinetra_lab::settings_rows` (the settings panel's rows, Kinetra's CALM MODE among them) with `kinetra_lab::apply_accessibility` (sets the lab's own theme, `<lab>::theme()`, on the Runtime under that setting), the shared actions over Kinetra's [actions](../external/Kinetra/include/kinetra/view/actions.h) (`kinetra_lab::LabAction`, where an action every lab shares goes, `bindings()` and `actions()`; `kinetra_lab::direction` is their move, WASD and arrows), `kinetra_lab::zoom_entry` and `kinetra_lab::ups_entry` (the ZOOM and UPS rows of every debug menu, with Lab's label, rule and UPS limits of 1 to 1,000,000, and `tick_share`, the share of a frame its ticks may use), `kinetra_lab::add_run_rows` (a menu's RUNNING and SINGLE TICK rows over the application's own pause), `kinetra_lab::statistics_space` (the strip at the bottom of the window that the inspector leaves free) and `kinetra_lab::draw_route` with `route_line_pixels` (a route of a PATHS layer at the one route width, in `kinetra_lab/route.h`). The mechanisms behind them are Kinetra's since 2026-11-30 ([engine or application](../external/Kinetra/docs/conventions.md#engine-or-application)): `without_keys`, `ModalPause`, `ZoomControl`, `debug_layer`, `DebugFolds::sections` and `DebugFolds::choices`, `entries_while_visible`, `timed_ticks`, `ScopedCameraShift`, `polyline_within`, `draw_debug_arrow_within`, `draw_debug_line_within` and the inspector's layout (`inspector_area`, `draw_inspector`). Each application's FPS row is Kinetra's `FrameRateSetting`. `kinetra_lab::Guide` in `kinetra_lab/guide.h` runs Kinetra's UI kit for a session: the `?` button right of DEBUG, the hint strip at the bottom left, the tour and explain mode, in the kit's frame order. Its hint strip shows the words for the device the user acted with last (Kinetra's `ui::hint_device`: touch words after a finger, keys and mouse otherwise). It decides which input the world gets under them (a press on `?`, on the current hint or on the tour's card is the guide's), and `kinetra_lab::GuideMemory` is what the launcher keeps per application for a run, so a skipped tour or a gone hint stays gone in every scene, with the run's one `kinetra::Accessibility` that every lab shares (`kinetra_lab::accessibility_of`); `kinetra_lab::Session::explained()` and `cards()` let one test require that nothing on screen lacks a card. A session may hand `Guide::frame` a `LiveCard`, which gives the card of the world object under the pointer with its values of the moment, as Evo's creatures and camps do; `Guide::shown()` is the card explain mode showed last. The session calls `Guide::frame` from `advance` without a runtime, where presses act, and again from `render` over `shown_input()`, where it only draws. Demo and i4sim use it ([Demo](demo/README.md#on-screen), [i4sim](i4sim/README.md#on-screen)); its tests are `kinetra_lab_guide_tests`. Each row and setting names its card alike in every lab: `kinetra_lab::name_cards` gives the rows of a debug-menu section the cards of their labels (`kinetra_lab/debug.h`), and `kinetra_lab::with_cards` gives each settings row the card `<lab>.settings.<label>` (`kinetra_lab/settings.h`). `kinetra_lab::number_argument` in `kinetra_lab/arguments.h` reads a number from the command line for every executable: the whole text or nothing, with the program's own message. Input and pause are in `kinetra_lab/input.h` and the debug rows in `kinetra_lab/debug.h`; both need no window, so an application's logic library may use them. The route helper and the argument reader need no window. The others need the runtime. The mechanisms behind them are Kinetra's; see [launcher and overlays](../docs/launcher-overlays.md#settings-policy).
- [kinetra_lab/testing/test_support.h](shared/tests/include/kinetra_lab/testing/test_support.h) holds header-only helpers for the test programs (target `kinetra_lab_testing`, built only with `BUILD_TESTING`): the `Fingerprint` of a seeded run and the `PassingTally` of a passing coordinator's events. An application's own test helpers sit in its `tests/include/<name>/testing/`, as Demo's arena bodies and i4sim's recorder do.

## Build and run

Build from the repository root; this directory is included by the top-level CMake project. See the [quick start](../README.md#quick-start) for dependencies and Kinetra setup.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/kinetra_demo --frames 120
./build/kinetra_dotio --difficulty medium --frames 120
./build/kinetra_i4sim --frames 120
```

The [launcher](../launcher/README.md) also provides a shared menu for all applications.

## Verification

For logic tests without graphical applications, run from the repository root:

```sh
cmake --workflow --preset headless
```

It configures, builds and tests in `build-headless/` with `KINETRA_LAB_BUILD_RUNTIME=OFF`. See [tests and resources](../README.md#tests-and-resources) for graphics checks. Application-specific behavior and verification are documented in the guides above.

Use at least 100,000 ticks per run for sustained headless comparisons. The i4sim motion benchmark defaults to 1,000,000 ticks. A fixed simulation tick keeps its duration at every requested UPS. The headless workloads execute without waiting on wall-clock time. Measured UPS depends on the workload and machine. [Performance measurement commands](../docs/performance.md#how-to-measure)
