# How Kinetra-Lab is put together

Kinetra-Lab holds four playable labs, a launcher that starts them, and tools that look at them. All of it is built on the Kinetra engine. This page shows how those parts fit together: the three layers inside a lab, what starts a lab, and what happens in one frame.

## Table of contents

- [Build boundaries](#build-boundaries)
- [What starts a lab](#what-starts-a-lab)
- [Session ownership and frame flow](#session-ownership-and-frame-flow)
- [Drawing and debug layers](#drawing-and-debug-layers)
- [Verification boundaries](#verification-boundaries)

[Directory guide](Home) · [Project overview](Project-overview) · [Documentation index](Home)

Subpages: [Build targets](Shared-architecture-targets) · [One frame](Shared-architecture-frame) · [Reading the debug layers](Shared-architecture-layers)

## Build boundaries

Every lab is built in the same layers. Take Dotio. Its **logic** knows the maze, the enemies and what an arrow costs. Its **presentation** opens the settings panel, draws the enemies and plays the sound of a hit. And its **program** reads the command line and starts the whole.

```mermaid
flowchart TD
    Exe["The program:<br/>reads the command line"] --> Presentation["Presentation:<br/>session, panels, drawing"]
    Presentation --> Logic["Logic:<br/>rules and state"]
    Presentation --> Storage["Saved files"]
    Presentation --> Runtime["Kinetra's window,<br/>drawing and sound"]
    Logic --> Common["Lab's shared headers"]
    Logic --> Sim["Kinetra's simulation"]
    Storage --> Common
    Common --> Sim
```

*Takeaway:* logic has no arrow to the window or to files. Every rule of a lab can therefore be tested without a screen, and thousands of rounds can be played overnight.

In the build each layer is a library of its own: `kinetra_dotio_logic`, `kinetra_dotio_presentation`, and the program `kinetra_dotio`. That makes the border real. Logic that tries to draw does not compile, because the library that draws is not there to link.

Logic does have to know a little about keys and about the debug menu: which key steers, which rows there are. Those are plain data, so they are shared headers that need no window.

Two things may never happen: a lab that includes another lab's code, and a lab that depends on the launcher. [Lab boundaries](Work-agent-guide#lab-boundaries) has the exact rule per layer with its one exception, and [build targets](Shared-architecture-targets) shows every library and where a lab differs from the picture.

## What starts a lab

A program that puts the parts together is called a *composition root*. There are more of them than you might expect, because a lab is started in several ways:

- **the launcher**, `kinetra`, where you pick a lab from a menu;
- **each lab's own program**, which starts that lab at once, in the launcher's loop but with only itself on the menu;
- **the capture tool**, which starts a lab to make screenshots and videos;
- **the bench**, which runs only a lab's logic, many times, to compare two versions.

The first three share one list of *registrations*: how each lab is called, and how to make a session of it. So a screenshot shows exactly what the launcher starts. The [launcher's code](Launcher-code) explains that list.

## Session ownership and frame flow

A running lab is a *session*. The launcher owns at most one at a time and calls it every frame, first to move on and then to draw. When you press a button that leaves the lab, the session does not stop itself; it answers the launcher's question "do you want anything?" with a request, and the launcher acts on it.

The window outlives every session, and a session outlives nothing: leave a lab and its whole world is gone. Start it again and you get a fresh one.

How fast the simulation runs, what the pause does and which keys exist is up to the lab. That the loop never belongs to the lab is what lets one session run in the launcher, on its own, in a browser and in a test. [One frame](Shared-architecture-frame) follows the calls in order, and [leaving a lab](Launcher-overlays-navigation) tells which button leads where.

## Drawing and debug layers

The simulation moves in equal steps and the screen refreshes at its own pace. So a lab draws each moving thing a little between its last two steps, which keeps motion even ([drawing between ticks](Shared-architecture-frame#drawing-between-ticks)).

In debug mode the labs draw what a body is thinking: its route, its speed, the forces on it. The meaning of each mark is the same in every lab, so that once you can read Demo you can read i4sim.

### Debug arrows

An arrow shows how much of its own limit a body uses. At its limit the arrow is one fixed length, at half of it half as long. [Reading the debug layers](Shared-architecture-layers#debug-arrows) explains the arrows, the routes and the marks that tell why a body steps aside.

## Verification boundaries

What a test needs follows from the layers:

- **Logic** is tested without a window: terrain, the order of commands, the rules of a game. That is most of the tests, and they run in a build that has no window at all.
- **The list of labs** in the launcher needs the drawing code to be built, but opens no window either.
- **Drawing and the launcher itself** need a real OpenGL context. Those tests are built only with `KINETRA_TEST_GRAPHICS=ON`.

The settings panel, the menu and the engine have their own tests in Kinetra. Lab's tests check that the labs use them well, against the engine that Lab was built with. The commands are under [verification](Labs#verification) and [tests and resources](Project-overview#tests-and-resources).
