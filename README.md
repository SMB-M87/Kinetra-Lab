<p align="center">
  <img src="https://raw.githubusercontent.com/SMB-M87/Kinetra/main/resources/kinetra-icon.png" alt="Kinetra icon" width="128" height="128">
</p>

# Kinetra-Lab

Four labs built on the reusable Kinetra core library. Demo illustrates physics, navigation and steering. Dotio is a survival game with an AI experiment, i4sim simulates a factory, and Evo simulates evolution. The bundled launcher `kinetra` starts all four. Engine implementation stays in Kinetra. [Kinetra](https://github.com/SMB-M87/Kinetra)

## Table of contents

- [The labs](#the-labs)
  - [Demo](#demo)
  - [Dotio](#dotio)
  - [i4sim](#i4sim)
  - [Evo](#evo)
- [Quick start](#quick-start)
- [Applications](#applications)
- [Visual overview](#visual-overview)
- [Kinetra development workflow](#kinetra-development-workflow)
- [Tests and resources](#tests-and-resources)
- [Architecture documentation](#architecture-documentation)
- [License](#license)

[Documentation index](docs/README.md) · [Agent rules](.agents/README.md)

Directory guides: [docs](docs/README.md), [external](external/README.md), [labs](labs/README.md), [launcher](launcher/README.md).

## The labs

[![Kinetra-Lab v0.2.0 on YouTube: can artificial life build something that outlives it?](docs/media/kinetra-lab-v0.2.0-thumbnail.png)](https://youtu.be/CdoDxhUaR70)

The video is the newest version's, which shows what it added; the [full tour of v0.1.0](https://youtu.be/ou5pp4i-V_s) shows all four labs, and [releases and videos](docs/releases/README.md) lists every version with the text that explains it and every video. The video can be older than the code; the clips below are refreshed with each version and when the user asks ([media guide](docs/media/README.md)). The launcher's menu and the overlays every lab shares, the settings panel, the debug menu and the agent inspector, are shown in [Kinetra's README](https://github.com/SMB-M87/Kinetra#shared-ui).

Demo and i4sim start in Debug Mode with their default layers on: VELOCITY and PATHS in Demo, every layer but HEATMAP and CONTACT SHAPES in i4sim; Dotio keeps debug opt-in. Shift+Ctrl opens the debug menu in every lab and switches Debug Mode on: layers, zoom, pause, single tick and speed, and the values each simulation runs with change while it runs. The settings panel returns to the lab's own choice, in Debug Mode or not: SCENARIOS in Demo and DIFFICULTY in Dotio go back to the launcher's page for them (Demo's LEARN or PLAY, whose BACK leads to Demo's page), BLUEPRINTS in i4sim to its loadscreen, and each of those pages leads back to the launcher.

### Demo

The reference for Kinetra's mechanisms: physics and contacts, A* navigation, steering and reciprocal avoidance, in twelve scenarios that the launcher offers when DEMO is chosen. In Terrain a player walks a streamed, seeded world among a crowd of agents that wander around their homes, by steering or by planned routes, and a click sends the player along a planned route. The debug menu tunes the agents' motion and wander while they run. [Demo guide](labs/demo/README.md)

| Normal view | Debug view |
| --- | --- |
| ![Demo: the player walks among physics agents](docs/media/demo-clip.gif) | ![Demo with velocity arrows and paths: agents wander by steering around their homes](docs/media/demo-debug-clip.gif) |

The other scenarios each show one mechanism, from its start, in Debug Mode. From Maze on they are showcases: their agents repeat their motion on their own, as i4sim's showcase scenes do, and a click still commands a selected agent.

| Scenario | Clip |
| --- | --- |
| **Gravity**: dynamic shapes fall onto two ramps; some slide off, and all come to rest | ![Demo Gravity: circles and boxes fall onto two ramps and come to rest](docs/media/demo-gravity-clip.gif) |
| **Maze**: six agents shuttle between far cells of a labyrinth and meet in its corridors; a click across the maze sends the player along a planned route | ![Demo Maze: agents and the player follow planned routes through a labyrinth](docs/media/demo-maze-clip.gif) |
| **Doorway**: two groups shuttle through one opening, pass each other by reciprocal avoidance and turn together after two seconds | ![Demo Doorway: two groups of three agents cross through one opening](docs/media/demo-doorway-clip.gif) |
| **Corridor**: two groups of six swap ends through a long corridor and form lanes | ![Demo Corridor: two groups pass each other in a corridor](docs/media/demo-corridor-clip.gif) |
| **Crossing**: two streams cross at right angles between four blocks | ![Demo Crossing: a horizontal and a vertical stream cross at an intersection](docs/media/demo-crossing-clip.gif) |
| **Circle**: sixteen agents on a circle each head for the opposite point, meet in the middle and turn around one another | ![Demo Circle: sixteen agents swap places across a circle](docs/media/demo-circle-clip.gif) |
| **Bottleneck**: sixteen agents leave a room through one narrow exit | ![Demo Bottleneck: a group squeezes through one exit](docs/media/demo-bottleneck-clip.gif) |
| **Chaos**: forty agents travel to random points between five pillars | ![Demo Chaos: forty agents cross the field in every direction](docs/media/demo-chaos-clip.gif) |
| **Fleet**: two arrow formations travel one oval in opposite directions, meet head-on and pass the pillars on their way | ![Demo Fleet: two formations meet head-on](docs/media/demo-fleet-clip.gif) |
| **Swarm**: thirty agents follow one lure along a figure eight and flow around the pillar where it crosses | ![Demo Swarm: a swarm flows around a pillar](docs/media/demo-swarm-clip.gif) |

### Dotio

A survival game and AI experiment: the player walks a seeded, endless maze and shoots at enemies that wander, pursue, attack, run for shelter to reload and turn kamikaze, decided by a small state machine with fuzzy rules. The launcher asks for Easy, Medium or Hard; the debug menu tunes the enemies' balance and spawning while the game runs. [Dotio guide](labs/dotio/README.md)

| Normal view | Debug view |
| --- | --- |
| ![Dotio: the player runs through the corridors and shoots at the enemies in sight](docs/media/dotio-clip.gif) | ![Dotio zoomed out with AI states, paths and steering forces: enemies wander by steering, attack, run for shelter to reload, and come back](docs/media/dotio-debug-clip.gif) |

### i4sim

A local factory simulation: movers carry products between the stations of a floor read from a JSON blueprint, under motion profiles, path planners and traffic policies that can be switched while the factory runs. Its loadscreen lists the floors and a SHOWCASE page of small scenes that each show one policy at work. [i4sim guide](labs/i4sim/README.md), [architecture](docs/factory-simulation-architecture.md)

The `4320x2400` floor, 29 movers and 18 producers, under the Reciprocal profile:

| Normal view | Debug view |
| --- | --- |
| ![i4sim: 29 movers drive between the stations of the 4320x2400 floor under the Reciprocal profile](docs/media/i4sim-clip.gif) | ![i4sim with the debug layers: routes, velocity arrows, forces, borders and detection ranges](docs/media/i4sim-debug-clip.gif) |

The [showcase scenes](labs/i4sim/blueprints/README.md#showcase-scenes), each one full cycle in Debug Mode at 200 ticks per second:

| Showcase scene | Clip |
| --- | --- |
| **Junction crossing**: one mover waits until the other has crossed | ![i4sim junction crossing: two movers reach one crossing, one waits](docs/media/i4sim-showcase-junction-crossing-clip.gif) |
| **Corridor passing**: opposing movers take turns through a one-lane corridor | ![i4sim corridor passing: movers take turns through a one-lane corridor](docs/media/i4sim-showcase-corridor-passing-clip.gif) |
| **Corridor recovery**: movers meet head-on inside the corridor and one backs out; the scene then restarts | ![i4sim corridor recovery: one mover backs out of the corridor](docs/media/i4sim-showcase-corridor-recovery-clip.gif) |
| **Predictive passing**: movers on a head-on course agree on sides | ![i4sim predictive passing: two movers agree on sides and pass](docs/media/i4sim-showcase-predictive-passing-clip.gif) |
| **H crossing**: four movers swap diagonal corners without path planning, straight through the middle bar | ![i4sim H crossing: four movers swap diagonal corners without path planning](docs/media/i4sim-showcase-h-crossing-clip.gif) |
| **Make way**: a parked mover yields into a side bay to clear the lane, then parks again | ![i4sim make way: a parked mover yields into a side bay and parks again](docs/media/i4sim-showcase-make-way-clip.gif) |

### Evo

Creatures imitate Demo's agents, Dotio's enemies or i4sim's movers before competing for food and passing on their brains with mutations. The meadow and maze clips use the same seed and follow the red Demo, blue Dotio and gold i4sim tribes for 96 simulated seconds. EVO in the launcher offers LEARN and PLAY ([page](docs/media/launcher-evo.png)): under LEARN where the creatures learned, with each school's report ([learn](docs/media/launcher-evo-learn.png)); under PLAY the world of the release, the settlers of the release film, a meadow with camps, a meadow or a maze, each with or without hunters, and a rift with or without tools, each with its card ([play](docs/media/launcher-evo-play.png)); a duel, a creature's code and a film come from `kinetra_evo`. [Evo guide](labs/evo/README.md)

| Scene | Clip |
| --- | --- |
| **Meadow**. The three tribes fan out around the rocks. The graph shows the population climbing and then falling. | ![Evo meadow with red, blue and gold creatures foraging between rocks](docs/media/evo-meadow-clip.gif) |
| **Maze**. The same three tribes find food along the walls and through gaps at alternating ends. | ![Evo maze with all three tribes moving through gaps between the corridors](docs/media/evo-maze-clip.gif) |
| **Hunters and calls**. Red rings are hunters schooled at Demo, chasing the grazers they smell. Pale circles mark creatures that call: a signal whose meaning is left to evolution. The graph shows the hunters in red at the foot of each bar. | ![Evo meadow with ringed hunters chasing grazers and pale circles around calling creatures](docs/media/evo-hunters-clip.gif) |
| **Camps, fire and a village**. Grazers carry wood and stone to camps of their tribe and find fire, shown as the lit ground where no hunter catches them. By the fire they find huts, fields and carts, in that order: eight simulated minutes in twelve seconds. | ![Evo meadow in which camps with fires, huts and fields appear among grazers and hunters](docs/media/evo-camps-clip.gif) |
| **Brain inspector**. A circle marks a gold creature's sensing range. The orange and blue squares in the panel show how its neural activations change as it steers. | ![Evo brain inspector with a selected gold creature on the left and its neural network on the right](docs/media/evo-brain-clip.gif) |

The capture tool renders the Demo, Dotio and i4sim clips, the tour and the shared UI GIFs. Evo records its own clips. [Media guide](docs/media/README.md)

## Quick start

**Play it in your browser:** [smb-m87.github.io/Kinetra-Lab](https://smb-m87.github.io/Kinetra-Lab/) runs the launcher with Demo, Dotio, i4sim and Evo in a desktop browser tab, with keyboard and mouse and nothing to install. Phones follow once the labs have touch controls (#802); the page can then be added to the home screen and runs offline. A link can open one world, such as [Dotio with seed 2026](https://smb-m87.github.io/Kinetra-Lab/?arg=--variant&arg=dotio&arg=--seed&arg=2026). The page is published with every version ([the web page](tools/release/README.md#the-web-page)).

**Try it on Windows without building:** download [Kinetra-Lab-windows-x64.zip](https://github.com/SMB-M87/Kinetra-Lab/releases/latest/download/Kinetra-Lab-windows-x64.zip) of the newest version, unzip it and start `kinetra.exe`. It needs Windows 10 or later with an OpenGL 3.3 driver and nothing else; the i4sim blueprints are included. Every version is on the [releases page](https://github.com/SMB-M87/Kinetra-Lab/releases) with its zip, a video of what changed since the version before and a text that explains it; `main` between two versions is not published. How the zip is made is in the [release tool](tools/release/README.md).

**Build from source.** Requires a C++20 compiler, CMake 3.16+ and a build tool, SDL2 and OpenGL development files with an OpenGL 3.3 context, and the header-only nlohmann JSON package 3.11+ (i4sim needs it in every build, headless included). The [CMake presets](CMakePresets.json) also need CMake 3.25+, Ninja and ccache. Linux users build from source. Windows builds use a MinGW-w64 cross compiler from WSL or Linux, or a native MSYS2 shell ([Windows](docs/windows.md)). Install the dependencies for your distribution. Ubuntu 24.04 LTS is the Linux CI environment.

| Family | Command | Notes |
| --- | --- | --- |
| Arch, Artix | `sudo pacman -S --needed base-devel cmake ninja ccache clang sdl2-compat libglvnd mesa nlohmann-json` | Local installation example with SDL2 provided by `sdl2-compat` |
| Debian, Ubuntu | `sudo apt update && sudo apt install build-essential cmake ninja-build ccache libsdl2-dev libgl-dev libegl-dev libgl1-mesa-dri libegl-mesa0 nlohmann-json3-dev` | The CI environment uses Ubuntu 24.04 LTS with GCC 13, glibc 2.39 and CMake 3.28 |
| Fedora | `sudo dnf install gcc-c++ cmake ninja-build ccache SDL2-devel mesa-libGL-devel mesa-libEGL-devel mesa-dri-drivers json-devel` | Package names may vary by Fedora release |

Every test, the golden fingerprints included, passes with the same recorded values on each tested Linux and in both of CI's Windows entries, GCC with libstdc++ and Clang with libc++ ([Windows tests](docs/windows.md#tests)).

Repository layout (every module follows the [directory layout](external/Kinetra/docs/conventions.md#directory-layout)):

```text
Kinetra-Lab/
├── docs/                # architecture pages, guides, media
├── launcher/            # bundled launcher executable kinetra
├── labs/
│   ├── demo/            # each module: include/<name>/, src/, tests/
│   ├── dotio/
│   ├── evo/
│   ├── i4sim/
│   └── shared/          # shared Lab policy and test helpers (kinetra_lab/)
├── tools/bench/         # kinetra_bench: experiments over seeds, the optimization harness
├── tools/capture/       # media capture tool
├── tools/verify/        # verification by impact: the table and its script
├── tools/math_check/    # CI's check that keeps mathematics out of the applications
└── external/
    └── Kinetra/         # engine submodule
```

The build uses the Git submodule at `external/Kinetra`. Clone with its sources:

```sh
git clone --recurse-submodules https://github.com/SMB-M87/Kinetra-Lab.git
cd Kinetra-Lab
```

If you cloned without `--recurse-submodules`, `external/Kinetra` is an empty directory. Load the submodule from Kinetra-Lab before configuring:

```sh
git submodule update --init --recursive
ls external/Kinetra/CMakeLists.txt   # must exist
```

While the directory is empty, `git -C external/Kinetra ...` acts on the Lab repository itself, not the engine; initialize the submodule first. The submodule URL is HTTPS, so no SSH key is needed. A clone made while `.gitmodules` still had an SSH URL picks up the HTTPS URL with `git submodule sync --recursive`.

If an earlier configure failed, remove `build/` before rebuilding. No separate Kinetra installation or build is needed.

A Claude Code cloud session does this setup itself: when it starts, [.claude/settings.json](.claude/settings.json) runs [tools/cloud_setup.sh](tools/cloud_setup.sh), which loads the submodule when it is empty and installs the Debian and Ubuntu packages above and CI's clang-format version ([Kinetra's tools](external/Kinetra/tools/README.md#cloud_setupsh)). Then [tools/agent_maps.sh](tools/agent_maps.sh) writes the agent maps of Lab and Kinetra, which are not committed. Its permission rules let a session attach Kinetra with push access and post an agent review without a prompt, so a review of a change across both repositories reaches both ([review access](external/Kinetra/docs/workflow.md#review)).

Run from Kinetra-Lab:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/kinetra
./build/kinetra --variant demo --agents 12 --frames 120
./build/kinetra --scenario maze
./build/kinetra --variant dotio --difficulty medium --frames 120
./build/kinetra_demo --frames 120
./build/kinetra_dotio --difficulty medium --frames 120
./build/kinetra_i4sim
./build/kinetra_evo --seed 1
```

Run `cmake --workflow --preset dev` for a local Debug build and test run. For pull requests, CI is a fast gate: the `linux` job uses Ubuntu 24.04 LTS to check formatting and docs and run the `headless` and `ci` presets, and in a parallel entry clang-tidy on the changed files; a `windows` job builds and runs the same tests on Windows in MSYS2, once with GCC and once with Clang. The gate's test presets run four tests at a time and leave out the tests labelled `soak` or `slow`; a cheap slice of each lab's standard experiment against its recording keeps the recordings in the gate (`kinetra_bench_standard:<lab>`). A push to `main` and a manual run (*Run workflow*) also run the `asan`, `fuzz` and `coverage` presets and the soak and slow tests (`ci-slow`, `windows-native-slow`); a failure there is fixed in the next pull request. The `ci` preset includes graphics and smoke tests with software OpenGL and treats engine and Lab warnings as errors. The required `checks` status follows the gate's jobs, or the lighter documentation check when `changes` can prove that build inputs are unaffected. [CI](.github/workflows/ci.yml) · [Verification in Lab](.agents/README.md#verification-in-lab) · [Windows CI](docs/windows.md#continuous-integration) · [Presets](external/Kinetra/docs/development.md#presets)

`tools/build.sh` builds and tests both Kinetra and Lab. When the MinGW-w64 cross compiler, Ninja and ccache are installed, it also builds the Windows executables in `build-windows/` without running their tests ([Windows](docs/windows.md#quick-start-from-wsl)); otherwise it says it skipped them. It can be invoked from any working directory and refreshes generated CMake configuration when the checkout has moved. Build outputs are local artifacts; do not copy them between machines.

In every application, Ctrl or the SETTINGS button opens the shared settings panel (statistics, Debug Mode, frame times and limit, calm mode, controls, the lab's Scenarios, Difficulty or Blueprints, and Exit) and pauses the run. The full controls are in the [Demo](labs/demo/README.md#controls), [Dotio](labs/dotio/README.md#launch-and-controls) and [i4sim](labs/i4sim/README.md#controls) guides.

## Applications

See the [Labs overview](labs/README.md) for application sources and headless test commands.

| Directory | Targets | Purpose |
| --- | --- | --- |
| [launcher](launcher/README.md) | `kinetra` | Menu, registration and application switching |
| [labs/demo](labs/demo/README.md) | `kinetra_demo`, `kinetra_demo_presentation`, `kinetra_demo_logic` | Terrain, navigation and physics reference |
| [labs/i4sim](labs/i4sim/README.md) | `kinetra_i4sim`, `kinetra_i4sim_logic`, `kinetra_i4sim_presentation` | Local factory simulation and original JSON blueprints |
| [labs/dotio](labs/dotio/README.md) | `kinetra_dotio`, `kinetra_dotio_presentation`, `kinetra_dotio_logic` | Survival game and AI experiment |
| [labs/evo](labs/evo/README.md) | `kinetra_evo`, `kinetra_evo_presentation`, `kinetra_evo_school`, `kinetra_evo_film`, `kinetra_evo_logic` | Evolution lab: creatures with a neural network learn from Demo's agents, Dotio's enemies and i4sim's movers and then evolve, in the launcher, in a window of its own or filmed as a GIF |

## Visual overview

Arrows show which layer consumes another; application rules stay in Lab. The i4sim presentation also uses `Kinetra::Launcher` directly, for its blueprint screen.

```mermaid
flowchart TD
    Launcher["Bundled launcher"] --> Demo["Demo presentation"]
    Launcher --> Dotio["Dotio presentation"]
    Launcher --> Factory["i4sim presentation"]
    Launcher --> Evo["Evo presentation"]
    Launcher --> School["Evo school"]
    Launcher --> Host["Kinetra::Launcher"]
    Factory --> Host
    Demo --> DemoLogic["Demo application"]
    Dotio --> DotioLogic["Dotio logic"]
    Factory --> FactoryLogic["i4sim simulation"]
    Evo --> EvoLogic["Evo logic"]
    School --> EvoLogic
    School -->|reads| DemoLogic
    School -->|reads| DotioLogic
    School -->|reads| FactoryLogic
    DemoLogic --> Simulation["Kinetra::Simulation"]
    DotioLogic --> Simulation
    FactoryLogic --> Simulation
    EvoLogic --> Simulation
    Demo --> Runtime["Kinetra::Runtime"]
    Dotio --> Runtime
    Factory --> Runtime
    Evo --> Runtime
    Host --> Runtime
```

## Kinetra development workflow

Lab records one exact Kinetra commit in the `external/Kinetra` submodule. An engine change is committed and pushed in Kinetra on its own branch first, then Lab commits the new pointer; [External dependencies](external/README.md) has the steps and commands.

## Tests and resources

`BUILD_TESTING` defaults to ON. `KINETRA_TEST_GRAPHICS=ON` adds presentation and launcher integration tests requiring a real OpenGL context, and a smoke run of every graphical executable: `kinetra_smoke:<name>` starts it with `--frames 120` and passes when it exits with 0 (`launcher`, `launcher-demo`, `launcher-dotio`, `launcher-i4sim`, `launcher-evo`, `launcher-seed`, `demo`, `dotio`, `i4sim`, `i4sim-run`, `evo`, `evo-record`). CTest labels them `graphics`. The `graphics` and `ci` presets turn it on and run CTest with SDL offscreen and software Mesa, so CI runs them on every pull request:

```sh
cmake --workflow --preset graphics      # build-graphics/: everything, including graphics tests and smoke runs
cmake --workflow --preset headless      # build-headless/: logic and its tests, no SDL2/OpenGL
ctest --preset graphics -R '^kinetra_smoke:'   # only the smoke runs
```

Offscreen support depends on SDL/Mesa; alternatively use a desktop or Xvfb. Software rendering does not establish desktop feel or performance.

The `headless` preset builds with `KINETRA_LAB_BUILD_RUNTIME=OFF`, which omits the launcher and graphical executables, and with the Lab warnings on, so code that only the headless build compiles is checked as well. The `dev` and `release` test presets skip the `graphics` label.

`KINETRA_LAB_FUZZ=ON`, which the `fuzz` preset sets with Clang, adds libFuzzer targets and their fixed-time smoke runs, CTest label `fuzz`: so far i4sim's blueprint loaders ([blueprint fuzzing](labs/i4sim/tests/README.md#blueprint-fuzzing)). Other compilers skip them with a warning; CI's `fuzz` entry runs the preset on `main` and by hand.

The `asan` preset builds the headless code at `-O1` with AddressSanitizer and UndefinedBehaviorSanitizer, and the `coverage` preset with GCC's coverage counters for the [coverage report](tools/coverage/README.md); the `tidy` preset only writes the compile commands for [clang-tidy on changed files](tools/tidy/README.md). CI runs the sanitizers and coverage on `main` and by hand, without the soak runs, and clang-tidy on every pull request:

```sh
cmake --preset asan && cmake --build --preset asan && ctest --preset asan -LE 'soak|release-shot' -j 4
cmake --workflow --preset coverage && python3 tools/coverage/coverage_report.py --gcovr <gcovr>
cmake --preset tidy && python3 tools/tidy/tidy_changed.py --base origin/main
```

CTest names [doctest](external/Kinetra/docs/testing.md#writing-a-doctest-suite) cases `<suite>:<case>`. Use `-R` to select a suite or a single case, and the `dev-fast` test preset to skip the Demo crowd, long Dotio behavior and i4sim contact runs (label `soak`) with the graphics tests. Do not add `-LE` to a preset with its own exclude, such as `dev` or `release`: the preset's exclude wins and the labelled tests run anyway, so without a preset name `graphics` in the `-LE` too; the label `slow` marks the other tests that take tens of seconds even in Release (the capture smoke run), which the gate's presets leave out with the soak runs. The label `release-shot` marks the checks that a release's chosen scenes still show what their shots need; no CI run has them, the release shoot runs them ([v0.3.0](tools/capture/releases/v0_3_0/README.md#change-it)).

```sh
ctest --preset release -R '^kinetra_dotio:'
ctest --preset dev-fast -R '^kinetra_dotio:'
ctest --test-dir build-release -LE '^(graphics|soak)$'
```

The test sections of [Demo](labs/demo/README.md#tests) and [Dotio](labs/dotio/README.md#tests) and the [i4sim test guide](labs/i4sim/tests/README.md) list each suite; the launcher's are in its [module guide](launcher/README.md#tests).

i4sim blueprints are copied next to each executable that opens them; see [i4sim usage](labs/i4sim/README.md#build-and-run). Shaders, bitmap text, terrain and drawing data are embedded or generated in code.

## Architecture documentation

The [documentation index](docs/README.md) links system dependencies, application ownership and session/overlay interactions. Usage and controls live alongside each lab.

Changes follow the shared [development workflow](external/Kinetra/docs/workflow.md): the implementing session plans the affected scenarios, adds and runs regression tests, and reviews the final diff before pushing. A change with a design choice starts with a plan in its pull request ([template](external/Kinetra/docs/workflow.md#the-pull-request-description)). Each change is verified at the level its impact requires. All documentation can be read in the [wiki](https://github.com/SMB-M87/Kinetra-Lab/wiki), published from this repository after each merge to `main`. The [agent guide](.agents/README.md) holds the Lab-specific rules; the [issues](https://github.com/SMB-M87/Kinetra-Lab/issues) hold the planned work, by label `now`, `next`, `later` and `idea`.

## License

MIT; see [LICENSE](LICENSE). Dotio attribution and port limits are documented in its [provenance](labs/dotio/README.md#provenance).
