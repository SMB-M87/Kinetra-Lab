# Riding the skatepark

You ride a skateboard through the park with one direction and two buttons: push, lean, brake, jump and do tricks. You see it from behind the board. This page tells how to ride, what happens when you fall, how the work is divided in the code, and how a program can ride and record a run.

## Table of contents

- [Start and controls](#start-and-controls)
- [How a ride works](#how-a-ride-works)
- [Falling and getting up](#falling-and-getting-up)
- [Who does what](#who-does-what)
- [Riding from a program](#riding-from-a-program)
- [Common changes](#common-changes)
- [Known limits](#known-limits)
- [Tests](#tests)

[Skatepark](Skatepark) · [Tricks and grinding](Skatepark-tricks) · [Documentation index](Home)

Subpages: [Staying on, falling and getting up](Skatepark-riding-falling) · [Starting on a slope](Skatepark-riding-starts)

## Start and controls

Pick SKATEPARK and then THE PARK in the [launcher](Launcher), or start [its own program](Skatepark#looking-at-the-park).

| What | Keyboard | Controller | Touch |
| --- | --- | --- | --- |
| Ride: push, brake, lean | W A S D or arrows | Left stick or direction pad | Stick on the left |
| Pop, a jump | Space | A | POP, on the right |
| [Trick](Skatepark-tricks), with a direction in the air | F | B | TRICK, on the right |
| The map, and back | C | | CAMERA |
| Zoom the map | Mouse wheel | | Pinch |
| Back to the start | R | | RESTART |
| Pause | P | | PAUSE |
| [Build](Skatepark-build), and ride on | B | Down with A and B | BUILD |
| [Watch other riders](Skatepark-watch), and ride on | V | Up with A and B | WATCH |

The mouse can press BUILD, WATCH, CAMERA, RESTART and PAUSE as well. Space jumps here, so it does not pause as in other labs.

The strip on the screen shows your speed, whether time runs, what the rider is doing and the last trick that counted. The speed is the one along the ground, so a standing rider who crouches reads 0 km/h; in the air it is the full speed. Until you first roll, a second line tells how to start.

## How a ride works

**Up pushes.** One push from standstill gives about 15 km/h. Hold up and the rider keeps pushing, up to about 18 km/h. More speed comes from rolling down a slope.

**Left and right lean**, and a leaning board turns. The faster you ride, the less the rider leans. They are the rider's own left and right, also when rolling backwards; up then pushes on in the way you are going. In the air they turn the board; land with it across the way you fly, and it [slides a little](Skatepark-riding-falling#landing-crosswise).

**Down brakes.** Keep holding it at a standstill and after half a second the rider rolls slowly back. That is how you get away from a wall.

**Pop on release.** Hold the button and the rider crouches; let go and the board jumps, about 0.7 m high. At 4 m/s that is enough for a ledge of 0.4 m.

**Hold up in the bowl to pump.** Without help a ride through a bowl dies down. A rider gains height by bending the knees on the slope and stretching hard where the ground curves up. The key that pushes on flat ground does this for you: from the floor of the bowl it carries you up to the metal edge, the coping, 1.8 m higher.

On a touch screen a thumb held to the side is never exactly level. Up and down therefore count only from a tilt of 0.35, so you can steer without pushing.

## Falling and getting up

Roll into a ledge at pushing speed and the rider rolls back from it and stays on. Hit it faster than 5.5 m/s, land halfway through a flip or bump the body hard, and it is a fall. The rider lies for 1.2 seconds and gets up by itself at a safe place passed shortly before. [Staying on, falling and getting up](Skatepark-riding-falling) has every case, and tells where a ride can start.

## Who does what

A rider decides, a board obeys the laws of motion. The two are kept apart:

```mermaid
flowchart LR
    Input["Keys, controller,<br/>touch, commands"] --> Controls["RideControls:<br/>direction, pop, trick, restart"]
    Controls --> Rider["Rider: what a<br/>person decides"]
    Feel["feel.h: every value"] --> Rider
    Rider -->|"push, brake, lean,<br/>where the weight goes"| Body["Kinetra's RollingBody:<br/>moves the board"]
    Scene["The park's solids"] --> Body
    Body -->|"wheels, speed, tilt"| Rider
    Rider -->|"state and events"| Seen["The body, tricks,<br/>picture and sound"]
```

*Takeaway:* the lab holds the decisions, the engine holds the motion, and what you see and hear only follows.

- [controls.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/controls.h) has every key.
- [rider.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/src/rider.cpp) decides: when to push, when to crouch, whether this is a fall. It computes no motion.
- [feel.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/feel.h) has every value of the feel, such as the force of a push and the depth of a crouch.
- Kinetra's [rolling body](https://github.com/SMB-M87/Kinetra/wiki/Engine-math-physics-rolling-body) moves the board, 120 steps a second.
- [The body](Skatepark-rider) you see on the board, the [tricks](Skatepark-tricks), and the [picture and sound](Skatepark-look) have pages of their own.

One value in `feel.h`, `help`, says how much the engine [helps to keep the balance](https://github.com/SMB-M87/Kinetra/wiki/Engine-math-physics-rolling-body-help) and how hard a bump may be. It is 1; 0 is strict. A fallen rider gets no help.

The solids are handed to each step and do not belong to the rider, so [several riders](Skatepark-riders) can share one park. `RiderState` is everything that changes during a ride. It can be stored and restored, and the ride then goes on exactly the same.

## Riding from a program

A program can ride without a window, as in the [other labs](Shared-diagnostics-control):

```sh
./build-dev/kinetra_skatepark --control-port 0 --record ride.run
./build-dev/kinetra_skatepark --replay ride.run
```

Beside the shared commands such as `step` and `quit`, the lab has its own ([control.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/control.h)):

- `go <x> <y>` holds the direction, each from -1 to 1. `go 0 1` is up, `go 0 0` lets go.
- `hold pop` and `release pop` press and release the button; `trick` in place of `pop` is the other one.
- `restart` goes back to the start.
- `observe` answers with the place, height, speed, stance, whether the rider is in the air (a board that lies on an edge is not), grinds or rides backwards, the last trick, and the number of tricks, pops and falls.

This pushes off and jumps:

```text
step 20
go 0 1
step 120
hold pop
step 30
release pop
step 40
observe
quit
```

What a [run record](Shared-diagnostics-records) holds and how a replay ends is the same for every lab.

## Common changes

**Change the feel.** Change the value in `feel.h` and run the tests. The recorded ride `first-ride.run` then differs, as it also does when the engine's rolling body changes. Look whether the ride is what you meant, and [record it again](Shared-diagnostics-records#when-behavior-changes-on-purpose):

```sh
./build-dev/kinetra_skatepark --replay labs/skatepark/tests/records/first-ride.run --record new.run
```

**Change a key.** Change `bindings()` in `controls.h`, and the table on this page.

**Add something the rider does.** Put the decision in `rider.cpp` and its values in `feel.h`. Something new that has to last from one step to the next goes into `RiderState`, and then also into its `store`, `restored` and `fingerprint`. A trick that lifts an axle on purpose has to switch off `settle_help` while it lasts, or the engine pushes the axle down again. A rule that changes a setting of the board belongs in `Rider::board_under`. Do not count anything in `Rider::roll`: a crosswise landing rolls the same step twice.

## Known limits

Those that end in a fall are on [the page about falling](Skatepark-riding-falling#known-limits).

- **Pumping on a low, tight quarter.** On one of 0.5 or 0.6 m high with a radius of 1 m, holding up often throws you off. The park has no quarter that low.
- **Pumping with POP.** Crouching and letting go in the curve works too, but how high it brings you is hard to predict.
- **Free height.** Leaning can lift the rider a little, because the engine's [help with balance](https://github.com/SMB-M87/Kinetra/wiki/Engine-math-physics-rolling-body-help#what-adds-energy) adds energy.

## Tests

The tests of the rider check what this page promises: the speed of a push, the height of a pop, the pumped bowl, falling and getting up. `first-ride.run` is [replayed as a test](Shared-diagnostics-records#a-record-as-a-test) to tick 1200, and `play_tests.cpp` rides the whole session by keys, controller, mouse and fingers without a window.

```sh
ctest --preset dev -R '^kinetra_skatepark(_play)?:|^kinetra_skatepark_control_'
ctest --preset graphics -R 'kinetra_skatepark_graphics'
```
