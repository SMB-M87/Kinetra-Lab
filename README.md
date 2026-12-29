<p align="center">
  <img src="https://raw.githubusercontent.com/SMB-M87/Kinetra/main/resources/kinetra-icon.png" alt="Kinetra icon" width="128" height="128">
</p>

# Kinetra-Lab

Six labs built on the reusable Kinetra core library. Demo illustrates physics, navigation and steering. Dotio is a survival game with an AI experiment, i4sim simulates a factory, Evo simulates evolution, Reversi is the board game against an opponent, and Skatepark is a ride through a concrete park in 3D. The bundled launcher `kinetra` starts all six. The engine itself lives in [Kinetra](https://github.com/SMB-M87/Kinetra); this repository holds only what the labs add.

## Table of contents

- [The labs](#the-labs)
  - [Demo](#demo)
  - [Dotio](#dotio)
  - [i4sim](#i4sim)
  - [Evo](#evo)
  - [Reversi](#reversi)
  - [Skatepark](#skatepark)
- [Quick start](#quick-start)
- [Applications](#applications)
- [Visual overview](#visual-overview)
- [Kinetra development workflow](#kinetra-development-workflow)
- [Tests and resources](#tests-and-resources)
- [Architecture documentation](#architecture-documentation)
- [License](#license)

[Documentation index](https://github.com/SMB-M87/Kinetra-Lab/wiki/Home) · [Agent rules](https://github.com/SMB-M87/Kinetra-Lab/wiki/Work-agent-guide)

Directory guides: [docs](https://github.com/SMB-M87/Kinetra-Lab/wiki/Home), [external](https://github.com/SMB-M87/Kinetra-Lab/wiki/Shared-external), [labs](https://github.com/SMB-M87/Kinetra-Lab/wiki/Labs), [launcher](https://github.com/SMB-M87/Kinetra-Lab/wiki/Launcher).

## The labs

The videos on YouTube, oldest first. Each newer one shows what its version added, so start with v0.1.0 for the first four labs:

| 2026-11, before v0.1.0 | v0.1.0 | v0.2.0 |
| --- | --- | --- |
| [![Kinetra-Lab tour on YouTube](docs/media/kinetra-lab-tour-2026-11-thumbnail.png)](https://youtu.be/jkPwx831MOU) | [![Kinetra-Lab v0.1.0 on YouTube: the full tour](docs/media/kinetra-lab-v0.1.0-thumbnail.png)](https://youtu.be/ou5pp4i-V_s) | [![Kinetra-Lab v0.2.0 on YouTube: can artificial life build something that outlives it?](docs/media/kinetra-lab-v0.2.0-thumbnail.png)](https://youtu.be/CdoDxhUaR70) |
| [The first tour](https://youtu.be/jkPwx831MOU): the launcher, Demo, Dotio and one i4sim floor, five minutes without a voice | [The full tour](https://youtu.be/ou5pp4i-V_s): the launcher and all four labs with a voice and chapters, fifteen minutes | [Can artificial life build something that outlives it?](https://youtu.be/CdoDxhUaR70) One tribe of Evo from its first fire to a mine, seven minutes |

[Releases and videos](https://github.com/SMB-M87/Kinetra-Lab/wiki/Releases) lists every version with the text that explains it. A video can be older than the code; the clips below are refreshed with each version and when the user asks ([media guide](docs/media/README.md)). The launcher's menu and the overlays every lab shares, the settings panel, the debug menu and the agent inspector, are shown in [Kinetra's README](https://github.com/SMB-M87/Kinetra#shared-ui); which lab starts in Debug Mode and where each settings panel leads back to are in [Lab's launcher and overlays](https://github.com/SMB-M87/Kinetra-Lab/wiki/Launcher-overlays).

### Demo

The reference for Kinetra's mechanisms: physics and contacts, A* navigation, steering and reciprocal avoidance, in thirteen scenarios that the launcher offers when DEMO is chosen. In Terrain a player walks a streamed, seeded world among a crowd of agents that wander around their homes, by steering or by planned routes, and a click sends the player along a planned route. The debug menu tunes the agents' motion and wander while they run. [Demo guide](https://github.com/SMB-M87/Kinetra-Lab/wiki/Demo)

| Normal view | Debug view |
| --- | --- |
| ![Demo: the player walks among physics agents](docs/media/demo-clip.gif) | ![Demo with velocity arrows and paths: agents wander by steering around their homes](docs/media/demo-debug-clip.gif) |

The other scenarios each show one mechanism, from its start, in Debug Mode. From Maze to Rally they are showcases: their agents repeat their motion on their own, as i4sim's showcase scenes do, and a click still commands a selected agent. In Rush Hour new agents keep coming in.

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
| **Rally**: forty agents cross between six pillars to a block of slots and come back | No clip yet |
| **Rush Hour**: two groups keep coming in on a timetable and share one gap, until a second door opens for a while | No clip yet |

### Dotio

A survival game and AI experiment: the player walks a seeded, endless maze and shoots at enemies that wander, pursue, attack, run for shelter to reload and turn kamikaze, decided by a small state machine with fuzzy rules. The launcher asks for Easy, Medium, Hard or Legendary; the debug menu tunes the enemies' balance and spawning while the game runs. [Dotio guide](https://github.com/SMB-M87/Kinetra-Lab/wiki/Dotio)

| Normal view | Debug view |
| --- | --- |
| ![Dotio: the player runs through the corridors and shoots at the enemies in sight](docs/media/dotio-clip.gif) | ![Dotio zoomed out with AI states, paths and steering forces: enemies wander by steering, attack, run for shelter to reload, and come back](docs/media/dotio-debug-clip.gif) |

### i4sim

A local factory simulation: movers carry products between the stations of a floor read from a JSON blueprint, under motion profiles, path planners and traffic policies that can be switched while the factory runs. Its blueprint screen lists your own floors, small scenes that each show one policy at work, and the factory floors. [i4sim guide](https://github.com/SMB-M87/Kinetra-Lab/wiki/I4sim), [architecture](https://github.com/SMB-M87/Kinetra-Lab/wiki/I4sim-architecture)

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

Creatures imitate Demo's agents, Dotio's enemies or i4sim's movers before competing for food and passing on their brains with mutations. Each tribe wears its school's color: orange for Demo, sky blue for Dotio and green for i4sim. EVO in the launcher opens five cards: ONE LINE, MAZE, RIFT and RIVER, each a place where one large world starts, and OPEN WORLD, the release's own world, which goes on and takes in creatures from elsewhere ([how to run it](https://github.com/SMB-M87/Kinetra-Lab/wiki/Evo#run-it)). [Evo guide](https://github.com/SMB-M87/Kinetra-Lab/wiki/Evo)

The meadow and maze clips follow the three tribes for 96 simulated seconds each. A clip's seed is chosen afterwards for a clear picture; other seeds go otherwise.

| Scene | Clip |
| --- | --- |
| **Meadow**. The three tribes fan out around the rocks. Orange families grow, sky blue holds on, and hardly any green ones are left at the end. A thin line joins a growing child to its parent, and the dead stay for a minute while they fade. | ![Evo meadow with orange, sky-blue and green creatures foraging between rocks, and lines from parents to their children](docs/media/evo-meadow-clip.gif) |
| **Maze**. The same three tribes look for food between walls with gaps at alternating ends. In the second half an orange family goes around the last wall and eats that corridor bare. | ![Evo maze with three tribes between the walls, and an orange family that moves up the last corridor](docs/media/evo-maze-clip.gif) |
| **Hunters and calls**. Red rings are hunters, chasing the grazers they smell. What they catch stays behind with a red rim and three scratches. Pale blue circles mark creatures that call: a signal whose meaning is left to evolution. | ![Evo meadow with red-ringed hunters chasing grazers, the bodies of those they caught, and pale blue circles around calling creatures](docs/media/evo-hunters-clip.gif) |
| **Camps, fire and a village**. Grazers carry wood and stone to camps of their tribe and find fire, shown as the lit ground where no hunter catches them. By the fire come huts, and a field as a second ring beside it: eight simulated minutes in twelve seconds. | ![Evo meadow in which camps with fires, huts and fields appear among orange grazers and a few red-ringed hunters](docs/media/evo-camps-clip.gif) |
| **Brain inspector**. In **LAB** a circle around each creature shows how far it sees the others, and the camera follows one of them. The panel at the right shows its senses and its brain at work: the orange and blue lines change as it looks for food. | ![Evo in LAB with a selected green creature in a maze and, at the right, the panel with its senses and its neural network](docs/media/evo-brain-clip.gif) |

The capture tool renders the Demo, Dotio, i4sim and Reversi captures and the shared UI GIFs, and films the versions' videos. Evo records its own clips. [Media guide](docs/media/README.md)

### Reversi

The board game on eight by eight squares: enclose the other side's discs to turn them over, and hold the most when nobody can move. You play Black, or White when you choose it, by mouse or tap; a ring marks every move you can make. The launcher offers six opponents, each one idea stronger than the one below: from Random, which takes any legal move, to Solver, which looks as deep as its budget allows and nearly always plays the last twelve squares perfectly. The ladder beside the board counts your games won, drawn and lost against each of them, and keeps them between runs; a game you give up counts as lost. `kinetra_reversi` on its own starts against Random; `--opponent` and `--color` choose another start. [Reversi guide](https://github.com/SMB-M87/Kinetra-Lab/wiki/Reversi)

It also teaches why a move is good. LOOK INSIDE shows what the opponent looked at and what each of your moves is worth, HINT asks Solver, and TAKE BACK lets you try another move. Afterwards YOUR GAMES keeps the game, and Solver points at the move that cost you most.

| Playing | Looking inside | Looking back |
| --- | --- | --- |
| ![Reversi: a disc beside a corner loses that corner to Strategist, TAKE BACK undoes it, and another move is played](docs/media/reversi-clip.gif) | ![Reversi with every move judged: values on the squares, numbered discs for the expected moves, a frame around the hint, and bars for what the value is made of](docs/media/reversi-look-inside.png) | ![YOUR GAMES in Reversi: a game lost by four discs, at move 50, where another square was better by 26 discs](docs/media/reversi-games.png) |

### Skatepark

A ride on a skateboard through a park of asphalt and concrete, seen from behind the board. Push, brake and lean with the keys, a controller or a thumb; hold POP to crouch and let go to jump. The banks, quarter pipes and the bowl carry you as far as your speed reaches. The camera follows where the board goes, and C shows the whole park as a map. Press B to build your own park, and P there to open the parks you keep. It is the lab's first ride: a rider stands on the board, the board turns under their feet in a trick, and the wheels, pop, grinds, landings and falls sound. `kinetra_skatepark --parts` lists what a park is built from. With `kinetra_skatepark --riders 8` other riders share the park and find their own lines. Press WATCH at the top right of the ride, or V, to leave your board for a moment and watch other riders from a drone; C changes to a camera you fly yourself or one behind the rider, a click or a tap picks another rider, and RIDE or V takes you back. `kinetra_skatepark --watch` starts there.

![Skatepark: the board in the air above a concrete pad, quarter pipes and banks behind it](launcher/previews/skatepark-the-park.png)

## Quick start

**Play it in your browser:** [smb-m87.github.io/Kinetra-Lab](https://smb-m87.github.io/Kinetra-Lab/) runs the launcher with Demo, Dotio, i4sim, Evo, Reversi and Skatepark in a browser tab, with nothing to install. Since v0.2.2 every lab also plays by touch: touch the window, and sticks and buttons appear in the bottom corners. So a phone or a tablet can play the page as well, and add it to its home screen, after which it runs offline. What a phone cannot do yet is type: a park you keep in Skatepark gets its name by itself there ([Kinetra#841](https://github.com/SMB-M87/Kinetra/issues/841)). CI tests the page in a desktop browser only, so a phone's browser is not checked. A link can open one world, such as [Dotio with seed 2026](https://smb-m87.github.io/Kinetra-Lab/?arg=--variant&arg=dotio&arg=--seed&arg=2026). The page shows `main`'s newest merge, with its commit in the corner; each version keeps its own page as a zip on its release ([the web page](https://github.com/SMB-M87/Kinetra-Lab/wiki/Tools-release#the-web-page)).

**Try it on Windows without building:** download [Kinetra-Lab-windows-x64.zip](https://github.com/SMB-M87/Kinetra-Lab/releases/latest/download/Kinetra-Lab-windows-x64.zip) of the newest version, unzip it and start `kinetra.exe`. It needs Windows 10 or later with an OpenGL 3.3 driver and nothing else; the i4sim blueprints are included. Every version is on the [releases page](https://github.com/SMB-M87/Kinetra-Lab/releases) with its zip, a video of what changed since the version before and a text that explains it; `main` between two versions is not published. How the zip is made is in the [release tool](https://github.com/SMB-M87/Kinetra-Lab/wiki/Tools-release).

**Build from source.** Requires a C++20 compiler, CMake 3.16+ and a build tool, SDL2 and OpenGL development files with an OpenGL 3.3 context, and the header-only nlohmann JSON package 3.11+ (i4sim needs it in every build, headless included). The [CMake presets](CMakePresets.json) also need CMake 3.25+, Ninja and ccache. Linux users build from source. Windows builds use a MinGW-w64 cross compiler from WSL or Linux, or a native MSYS2 shell ([Windows](https://github.com/SMB-M87/Kinetra-Lab/wiki/Shared-windows)). Install the dependencies for your distribution. Ubuntu 24.04 LTS is the Linux CI environment.

| Family | Command | Notes |
| --- | --- | --- |
| Arch, Artix | `sudo pacman -S --needed base-devel cmake ninja ccache clang sdl2-compat libglvnd mesa nlohmann-json` | Local installation example with SDL2 provided by `sdl2-compat` |
| Debian, Ubuntu | `sudo apt update && sudo apt install build-essential cmake ninja-build ccache libsdl2-dev libgl-dev libegl-dev libgl1-mesa-dri libegl-mesa0 nlohmann-json3-dev` | The CI environment uses Ubuntu 24.04 LTS with GCC 13, glibc 2.39 and CMake 3.28 |
| Fedora | `sudo dnf install gcc-c++ cmake ninja-build ccache SDL2-devel mesa-libGL-devel mesa-libEGL-devel mesa-dri-drivers json-devel` | Package names may vary by Fedora release |

Every test, the golden fingerprints included, passes with the same recorded values on each tested Linux and in both of CI's Windows entries, GCC with libstdc++ and Clang with libc++ ([Windows tests](https://github.com/SMB-M87/Kinetra-Lab/wiki/Shared-windows#tests)).

Repository layout (every module follows the [directory layout](https://github.com/SMB-M87/Kinetra/wiki/Work-conventions#directory-layout)):

```text
Kinetra-Lab/
├── docs/                # architecture pages, guides, media
├── launcher/            # bundled launcher executable kinetra
├── labs/
│   ├── demo/            # each module: include/<name>/, src/, tests/
│   ├── dotio/
│   ├── evo/
│   ├── i4sim/
│   ├── reversi/
│   ├── skatepark/
│   └── shared/          # shared Lab policy and test helpers (kinetra_lab/)
├── tools/
│   ├── bench/           # kinetra_bench: experiments over seeds, the optimization harness
│   ├── capture/         # media capture tool and the versions' videos
│   ├── coverage/        # the coverage report of the logic
│   ├── evo_observe/     # Evo observed on many seeds at once
│   ├── math_check/      # CI's check that keeps mathematics out of the applications
│   ├── release/         # the Windows zip, the web page and the steps of a version
│   ├── tidy/            # clang-tidy on the changed files
│   ├── verify/          # verification by impact: the table and its script
│   └── web/             # the checks of the web page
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

If an earlier configure failed, remove `build/` before rebuilding. No separate Kinetra installation or build is needed. A Claude Code cloud session does this setup itself ([cloud setup](https://github.com/SMB-M87/Kinetra-Lab/wiki/Work-agent-guide#verification-in-lab)).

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
./build/kinetra_reversi --opponent strategist --color white
./build/kinetra_skatepark
```

`cmake --workflow --preset dev` is a local Debug build and test run, and `tools/build.sh` builds and tests Kinetra and Lab together. The other presets, CI's gate on Ubuntu and on Windows with GCC and Clang, and the smoke runs are in [Verification in Lab](https://github.com/SMB-M87/Kinetra-Lab/wiki/Work-agent-guide#verification-in-lab) · [CI](.github/workflows/ci.yml) · [Windows CI](https://github.com/SMB-M87/Kinetra-Lab/wiki/Shared-windows#continuous-integration) · [Presets](https://github.com/SMB-M87/Kinetra/wiki/Work-development#presets).

In every lab, Ctrl or the SETTINGS button opens the shared settings panel and pauses the run ([its rows](https://github.com/SMB-M87/Kinetra-Lab/wiki/Launcher-overlays#settings-policy)). Demo, Dotio, i4sim and Evo each show their flat world in three ways: from straight above (2D), tilted (2.5D) or in perspective (3D). TAB goes to the next view without stopping the world, the VIEW row in the settings panel picks one, and each lab remembers its choice ([how views work](https://github.com/SMB-M87/Kinetra-Lab/wiki/Shared-views)). The full controls are in the [Demo](https://github.com/SMB-M87/Kinetra-Lab/wiki/Demo#controls), [Dotio](https://github.com/SMB-M87/Kinetra-Lab/wiki/Dotio#controls), [i4sim](https://github.com/SMB-M87/Kinetra-Lab/wiki/I4sim#controls) and [Evo](https://github.com/SMB-M87/Kinetra-Lab/wiki/Evo#controls) guides.

## Applications

See the [Labs overview](https://github.com/SMB-M87/Kinetra-Lab/wiki/Labs) for application sources and headless test commands.

| Directory | Targets | Purpose |
| --- | --- | --- |
| [launcher](https://github.com/SMB-M87/Kinetra-Lab/wiki/Launcher) | `kinetra` | Menu, registration and application switching |
| [labs/demo](https://github.com/SMB-M87/Kinetra-Lab/wiki/Demo) | `kinetra_demo`, `kinetra_demo_presentation`, `kinetra_demo_logic` | Terrain, navigation and physics reference |
| [labs/i4sim](https://github.com/SMB-M87/Kinetra-Lab/wiki/I4sim) | `kinetra_i4sim`, `kinetra_i4sim_logic`, `kinetra_i4sim_presentation` | Local factory simulation and original JSON blueprints |
| [labs/dotio](https://github.com/SMB-M87/Kinetra-Lab/wiki/Dotio) | `kinetra_dotio`, `kinetra_dotio_presentation`, `kinetra_dotio_logic` | Survival game and AI experiment |
| [labs/evo](https://github.com/SMB-M87/Kinetra-Lab/wiki/Evo) | `kinetra_evo`, `kinetra_evo_presentation`, `kinetra_evo_school`, `kinetra_evo_logic` | Evolution lab: creatures with a neural network learn from Demo's agents, Dotio's enemies and i4sim's movers and then evolve, in the launcher, in a window of its own or filmed as a GIF |
| [labs/reversi](https://github.com/SMB-M87/Kinetra-Lab/wiki/Reversi) | `kinetra_reversi`, `kinetra_reversi_presentation`, `kinetra_reversi_logic` | The board game by mouse and tap, against six opponents |
| [labs/skatepark](https://github.com/SMB-M87/Kinetra-Lab/wiki/Skatepark) | `kinetra_skatepark`, `kinetra_skatepark_presentation`, `kinetra_skatepark_logic` | A ride through a skatepark in 3D by key, controller and finger |

## Visual overview

Arrows show which layer consumes another; application rules stay in Lab. The i4sim presentation also uses `Kinetra::Launcher` directly, for its blueprint screen.

```mermaid
flowchart TD
    Launcher["Bundled launcher"] --> Demo["Demo presentation"]
    Launcher --> Dotio["Dotio presentation"]
    Launcher --> Factory["i4sim presentation"]
    Launcher --> Evo["Evo presentation"]
    Launcher --> School["Evo school"]
    Launcher --> Reversi["Reversi presentation"]
    Launcher --> Skatepark["Skatepark presentation"]
    Launcher --> Host["Kinetra::Launcher"]
    Factory --> Host
    Demo --> DemoLogic["Demo application"]
    Dotio --> DotioLogic["Dotio logic"]
    Factory --> FactoryLogic["i4sim simulation"]
    Evo --> EvoLogic["Evo logic"]
    Reversi --> ReversiLogic["Reversi logic"]
    Skatepark --> SkateparkLogic["Skatepark logic"]
    School --> EvoLogic
    School -->|reads| DemoLogic
    School -->|reads| DotioLogic
    School -->|reads| FactoryLogic
    DemoLogic --> Simulation["Kinetra::Simulation"]
    DotioLogic --> Simulation
    FactoryLogic --> Simulation
    EvoLogic --> Simulation
    ReversiLogic --> Simulation
    SkateparkLogic --> Simulation
    Demo --> Runtime["Kinetra::Runtime"]
    Dotio --> Runtime
    Factory --> Runtime
    Evo --> Runtime
    Reversi --> Runtime
    Skatepark --> Runtime
    Host --> Runtime
```

## Kinetra development workflow

Lab records one exact Kinetra commit in the `external/Kinetra` submodule. An engine change is committed and pushed in Kinetra on its own branch first, then Lab commits the new pointer; [External dependencies](https://github.com/SMB-M87/Kinetra-Lab/wiki/Shared-external) has the steps and commands.

## Tests and resources

`BUILD_TESTING` is on by default, and `cmake --workflow --preset graphics` adds the tests that need a window, with software OpenGL and no display. Which preset runs what, the smoke run of every program, the sanitizers, fuzzing, coverage and clang-tidy, and how to select one suite are in [Verification in Lab](https://github.com/SMB-M87/Kinetra-Lab/wiki/Work-agent-guide#verification-in-lab). Each lab's suites are listed in its guide: [Dotio](https://github.com/SMB-M87/Kinetra-Lab/wiki/Dotio-tests#suites), [Evo](https://github.com/SMB-M87/Kinetra-Lab/wiki/Evo#tests), the [Demo](https://github.com/SMB-M87/Kinetra-Lab/wiki/Demo-tests) and [i4sim](https://github.com/SMB-M87/Kinetra-Lab/wiki/I4sim-tests) test guides and the [launcher](https://github.com/SMB-M87/Kinetra-Lab/wiki/Launcher#tests).

i4sim blueprints are copied next to each executable that opens them; see [i4sim usage](https://github.com/SMB-M87/Kinetra-Lab/wiki/I4sim#run). Shaders, bitmap text, terrain and drawing data are embedded or generated in code.

## Architecture documentation

The [documentation index](https://github.com/SMB-M87/Kinetra-Lab/wiki/Home) links system dependencies, application ownership and session/overlay interactions. Usage and controls live alongside each lab.

Changes follow the shared [development workflow](https://github.com/SMB-M87/Kinetra/wiki/Work-workflow): the implementing session plans the affected scenarios, adds and runs regression tests, and reviews the final diff before pushing. A change with a design choice starts with a plan in its pull request ([template](https://github.com/SMB-M87/Kinetra/wiki/Work-workflow#the-pull-request-description)). Each change is verified at the level its impact requires. All documentation can be read in the [wiki](https://github.com/SMB-M87/Kinetra-Lab/wiki), published from this repository after each merge to `main`. [AGENTS.md](AGENTS.md) holds Lab's rules for agents and the [agent guide](https://github.com/SMB-M87/Kinetra-Lab/wiki/Work-agent-guide) their detail; the [issues](https://github.com/SMB-M87/Kinetra-Lab/issues) hold the planned work, by label `now`, `next`, `later` and `idea`.

## License

MIT; see [LICENSE](LICENSE). Dotio attribution and port limits are documented in its [provenance](https://github.com/SMB-M87/Kinetra-Lab/wiki/Dotio#provenance).
