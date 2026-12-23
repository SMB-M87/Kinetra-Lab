# Kinetra-Lab's libraries and build targets

Which library may use which other library is decided in the build files, and the compiler enforces it. This page is the map of those libraries for someone who adds code to a lab: what each one is for, where a lab differs from the standard, and how the programs are put together from them.

## Table of contents

- [The layers of one lab](#the-layers-of-one-lab)
- [Where a lab differs](#where-a-lab-differs)
- [The composition roots](#the-composition-roots)
- [The bench](#the-bench)
- [Built without the runtime](#built-without-the-runtime)

[System architecture](Shared-architecture) · [Documentation index](Home)

## The layers of one lab

```mermaid
flowchart TD
    Exe["kinetra_*: a lab's program"] --> Sessions["kinetra_sessions"]
    Exe --> Presentation["kinetra_*_presentation"]
    Sessions --> Presentation
    Presentation --> Logic["kinetra_*_logic"]
    Presentation --> Storage["kinetra_lab_storage"]
    Presentation --> Runtime["Kinetra::Runtime"]
    Logic --> Common["kinetra_lab: shared headers"]
    Logic --> Sim["Kinetra::Simulation"]
    Storage --> Common
    Common --> Sim
```

*Takeaway:* logic sees only the simulation and the shared headers; files and the window come in one layer up.

- **Logic** links `Kinetra::Simulation` and `kinetra_lab`. It never links the storage library or the runtime.
- **Presentation** adds `Kinetra::Runtime` for the window and `kinetra_lab_storage` for files and JSON. It is built only when the runtime is.
- **The program** links its logic, the storage library and `Kinetra::Control`, through which another program can drive it. With a runtime it also links its presentation and `kinetra_sessions`, so that it can show its own menu ([a lab started alone](Launcher-code#a-lab-started-alone)).

`kinetra_lab` is a folder of headers, and that leaves a gap the compiler does not guard. Some of those headers, such as `guide.h`, `route.h` and `sound.h`, need the window and are for presentations only. Which ones logic may include is a rule you keep yourself: [lab boundaries](Work-agent-guide#lab-boundaries) names them.

A second oddity is the order of the folders. `labs/` is added to the build before `launcher/`, so a lab's own build file cannot name `kinetra_sessions` yet. The launcher's [CMakeLists.txt](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/CMakeLists.txt) therefore links it into the labs' programs afterwards.

## Where a lab differs

Demo is the picture above and nothing more. The others add something, each for a reason.

**i4sim** links the engine's launcher library into its presentation. Its screen for choosing a blueprint uses the same menu as the launcher.

**Dotio** has two more libraries without a window:

- `kinetra_dotio_replay` records a round and plays it back. It needs the engine's record format from `Kinetra::Control`, which logic may not link, so it stands beside the logic. The presentation uses it for [the replay](Dotio-replay).
- `kinetra_dotio_agent_logic` is [the player that plays by itself](Dotio-agent). It builds on the replay library and on `Kinetra::Experiment`, and has a program of its own, `kinetra_dotio_agent`.

**Evo** has two more:

- `kinetra_evo_school` watches agents of Demo, Dotio and i4sim to teach creatures. It is the only library that links another lab's logic. It does so privately and changes nothing there.
- `kinetra_evo_saves` writes generations and worlds to disk, beside the logic, which stays free of files.

Evo's program links the school and the saves as well. Its presentation links the engine's [`Kinetra::Film`](https://github.com/SMB-M87/Kinetra/wiki/Engine-architecture-libraries#writing-a-gif) to write a GIF of a run.

**Reversi** leaves something out: its program has no control channel, so it does not link `Kinetra::Control`.

**Skatepark** has its logic, a presentation and a program, but no place in the launcher. Its program starts its own session without `kinetra_sessions`. One library more, `kinetra_skatepark_saves`, writes [a park to a file](Skatepark-park-file) beside the logic; no program links it yet.

## The composition roots

```mermaid
flowchart TD
    Kinetra["kinetra: the launcher"] --> Sessions["kinetra_sessions:<br/>how each lab is started"]
    Capture["kinetra_capture"] --> CaptureCore["kinetra_capture_core"]
    CaptureCore --> Sessions
    CaptureCore --> School["kinetra_evo_school"]
    Sessions --> Presentations["the labs' presentations"]
    Sessions --> School
    Sessions --> Launcher["Kinetra::Launcher"]
```

*Takeaway:* the launcher and the capture tool start sessions through the same registrations, so a capture shows what the launcher starts.

`kinetra_sessions` is the one place where all labs of the launcher meet. A presentation never links it back. Because of that a lab's session can be reused by any program without dragging a menu along.

The [capture tool](Tools-capture) is built only where zlib is found.

## The bench

```mermaid
flowchart LR
    Bench["kinetra_bench"] --> Core["kinetra_bench_core"]
    Bench --> Adapters["an adapter per lab:<br/>i4sim, Dotio, Demo, Evo"]
    Core --> Experiment["Kinetra::Experiment"]
    Adapters --> Experiment
    Adapters --> Testing["kinetra_*_testing:<br/>logic and test helpers"]
```

*Takeaway:* the bench runs a lab's logic on the engine's experiment runner and never sees a window.

An *adapter* translates between the two: it tells the runner how to start one run of this lab and which numbers to read when it ends. The adapters live among a lab's test helpers, so the [bench](Tools-bench) is built together with the tests.

## Built without the runtime

Set `KINETRA_LAB_BUILD_RUNTIME=OFF` and everything that needs a window is left out: no presentation, no launcher, no capture tool. What remains is the logic of the labs, its tests and the programs in the form that runs without a window. A server without a screen can run all of it.

The engine is built along with Lab from the source in `external/Kinetra`, or from another checkout that you name with `KINETRA_SOURCE_DIR`. There is no installed package to find. The engine's own tests are switched off in that build, because they run in Kinetra. [Using the engine](Shared-external) explains that folder and how it moves on.
