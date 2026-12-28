# Watching the riders in Skatepark

Sometimes you want to see a park being ridden instead of riding it yourself. WATCH shows [riders who find their own way](Skatepark-riders), and gives you the camera: a drone that follows one of them, a view from behind, or one you fly yourself. This page tells how to get there, how the cameras work, how many riders you can have, and what happens to your own ride meanwhile.

## Table of contents

- [Try it](#try-it)
- [The controls](#the-controls)
- [Three cameras](#three-cameras)
- [Choosing a rider](#choosing-a-rider)
- [How many riders](#how-many-riders)
- [Your own ride meanwhile](#your-own-ride-meanwhile)
- [Who does what](#who-does-what)
- [Invariants and contracts](#invariants-and-contracts)
- [Known limits](#known-limits)
- [Tests](#tests)

[Skatepark](Skatepark) · [Other riders](Skatepark-riders) · [Riding the skatepark](Skatepark-riding) · [Documentation index](Home)

## Try it

Start [a ride](Skatepark-riding#start-and-controls) and press V, or the WATCH button at the top right. Four riders set off, and a drone follows the first. Drag to look at it from another side, and click another rider. Press V again to ride on.

The lab's own program can also begin there:

```sh
./build-dev/kinetra_skatepark --watch
```

`--watch` brings its own riders, so it takes no number with `--riders`. Only `--riders auto` goes with it, which lets [the frame time choose how many](Skatepark-watch-riders).

## The controls

| What | Keyboard and mouse | Controller | Touch |
| --- | --- | --- | --- |
| Open WATCH, and ride on | V | Up with A and B | WATCH, then RIDE |
| Next camera | C | B | CAMERA |
| Next rider | Space | A | NEXT |
| Choose a rider | Click | | Tap |
| Turn the camera | Drag, or the arrows | Stick (free camera: B and the stick) | Drag |
| Closer and farther | Wheel, or E and Q | B and the stick | Pinch |
| Fly the free camera | W A S D | Stick | Stick on the left |
| Pause | P | B and A | PAUSE |

A key or finger that is already down when WATCH opens does nothing until you press it again. Otherwise the hand that steered your ride would move the drone.

## Three cameras

C goes from one to the next:

- **Drone.** It hangs near the chosen rider and moves along. It keeps the direction, height and distance you gave it, from 2 to 45 m. When you choose another rider it glides over. In [calm mode](Shared-look#calm-mode), or when that rider is far away, it is there at once.
- **Free.** You fly it yourself, at 9 m/s, from the place where the camera was. It stays within 26 m of the park, because the first trees stand just past that.
- **Behind the rider.** The [camera of your own ride](Skatepark-look#the-camera). It has nothing to turn, so when you drag or zoom, the drone takes over from there.

None of them goes through concrete, and all of them keep moving during a pause.

## Choosing a rider

Each rider wears a shirt of their own color. The chosen one has a number above the head, and the strip at the bottom tells about them: speed, height, what they are doing, and how often they jumped and fell. Click a rider to choose them, also with the free camera. The click chooses whoever is drawn at that pixel, so a rider behind concrete can only be chosen by the part that still shows. A click just beside a rider still counts. Close to the edge of a wall that can pick one who is hidden behind it.

The strip also names the camera, and tells its controls until you have used them.

## How many riders

WATCH opens with 4. RIDERS in the settings offers 8, 4 and 2, and your choice stays until you leave the lab. Eight take [more time than planned](Skatepark-riders#the-time-it-takes), which is why they are not the default. The number does not follow the speed of your device, unless you start the program with [`--riders auto`](Skatepark-watch-riders), a trial that measures the frames.

A large park leaves less room to draw riders, because [a frame has a budget](Skatepark-look-speed#the-budget) of 150,000 triangles:

```mermaid
flowchart TD
    Ask["The number you chose"] --> All{"Room for park, trees,<br/>houses and riders?"}
    All -->|yes| Show["Show them all"]
    All -->|no| Bare{"Room without<br/>trees and houses?"}
    Bare -->|yes| Leave["Leave the trees<br/>and houses out"]
    Bare -->|no| Fewer["Try fewer riders:<br/>4, then 2"]
    Fewer --> All
```

*Takeaway:* the trees and houses go before a rider does.

The strip then says how many the park has room for, and RIDERS offers no more than that. In a park without level ground to start on there are no riders. You then look around with the free camera.

## Your own ride meanwhile

Your ride stands still while you watch and goes on where it was. If you were crouching, you stand up, so you do not jump by accident. A pause in WATCH does not pause your ride, and the riders begin anew each time you open it.

You always watch the park as you built it. HOUR, SHADOWS and the other [choices about the picture](Skatepark-look#what-you-can-choose) hold in both screens. BUILD opens from the ride and not from WATCH.

Two things bring you back to your ride by themselves:

- **A park file you drop on the window.** It then [opens in the builder](Skatepark-parks-sharing#opening-a-park-you-were-given), as from the ride. While the settings or the explain cards are open, it waits.
- **Leaving with a park that is not saved.** You get [the question](Skatepark-parks#changes-you-did-not-save) there. A [copy of that park](Skatepark-parks#after-closing-without-saving) is kept while you watch, too. After a start with `--watch`, a copy from last time is offered when you go to your ride.

## Who does what

`WatchSession` ([watch_session.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/presentation/watch_session.h)) is a screen inside the session of the ride. It borrows the park, its meshes and the look, so opening it builds none of those again. `Crowd` ([crowd.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/presentation/crowd.h)) gives each rider a board and [a body](Skatepark-rider), and finds the one under a click. `WatchCamera` ([watch_camera.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/presentation/watch_camera.h)) holds the three cameras. `room_for` ([frame_room.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/frame_room.h)) decides how many riders fit, without a window.

## Invariants and contracts

- **Watching changes nothing about the ride,** not even in the middle of a jump, except that a crouching rider stands.
- **`open_watch` does nothing while BUILD or PARKS is open.**
- **One rider in each frame looks up at the sky** for its soft shade. The others keep what they had, because eight at once take too long.
- **Cameras and clicks use the park's own scene.** `Riders::scene` has no trees and houses.

## Known limits

- **Opening takes a moment,** because the riders first [look for their lines](Skatepark-riders-planning#finding-lines-in-any-park).
- **The number of riders stays when the picture is slow.** Choose fewer yourself, or try [`--riders auto`](Skatepark-watch-riders).
- **The riders make no sound.**
- **The [launcher](Launcher) has no card for it.** Open WATCH from the ride.

## Tests

`watch_tests.cpp` and `watch_use_tests.cpp` do everything on this page by keys, controller, mouse and finger, without a window. `watch_picture_tests.cpp` reads the drawn picture back. `watch_soak_tests.cpp` flies the cameras for a long time and refuses one that enters concrete. `built_parks_tests.cpp` opens [ten built parks](Skatepark-riders#tests) as files, watches each, and checks the number of riders and the budget of the frame.

```sh
ctest --preset dev -R '^kinetra_skatepark_watch(_soak)?:'
ctest --preset graphics -R 'kinetra_skatepark_graphics'
```
