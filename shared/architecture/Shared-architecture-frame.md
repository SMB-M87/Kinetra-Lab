# One frame of a lab

A lab on the screen is a loop that runs many times a second: read the input, move the world on, draw it. This page follows one turn of that loop, from the launcher into a lab and back, and then explains why a lab never draws its bodies exactly where the simulation has them.

## Table of contents

- [The calls in order](#the-calls-in-order)
- [Who owns what](#who-owns-what)
- [Drawing between ticks](#drawing-between-ticks)
- [When the in-between position is wrong](#when-the-in-between-position-is-wrong)

[System architecture](Shared-architecture) · [Documentation index](Home)

## The calls in order

```mermaid
sequenceDiagram
    participant Host as The launcher's loop
    participant Session as The lab's session
    participant App as The lab's world
    participant Runtime as The window
    loop every frame
        alt no lab is running
            Host->>Host: show the menu, start the chosen lab
        else a lab is running
            Host->>Session: advance: time passed, input, camera
            Session->>Session: panels take their input first
            Session->>App: commands, then whole ticks
            Host->>Session: request: do you want anything?
            alt nothing
                Host->>Session: render
                Session->>Runtime: world, then panels
            else back to a menu
                Host->>Session: destroy it, draw the menu
            else exit
                Host->>Session: destroy it, end the loop
            end
        end
    end
```

*Takeaway:* the lab never owns the loop. It leaves by answering a question, and the loop does the rest.

Some details behind the arrows:

- **The first frame counts for nothing.** A new session gets zero time and empty input on its first call. Otherwise the click that started the lab in the menu would also be a click in the lab.
- **Panels go first.** An open settings panel or a debug menu takes its presses before the world sees them, so a click on a button never also shoots.
- **A frame may hold no tick, one or several.** The session adds up the time that has passed and runs as many equal ticks as fit in it.
- **A request ends the frame.** The host asks before drawing. A lab you leave is not drawn once more.

The loop is `kinetra::run_launcher`, and the piece that holds the running session is `SessionHost`; both are the engine's. Lab only passes in which labs exist and which keys the loop itself may use, which is none: see [leaving a lab](Launcher-overlays-navigation).

## Who owns what

The window lives longest: it is made before the first lab and closed after the last. The host owns the session, and the session owns the lab's world. Two labs are never alive at the same time. The old one is destroyed before the next is made, and for Dotio that is a must, because its world exists only once in the program.

The debug menu and its layers do not own anything. They point into the world and change it there. So whatever they point at has to stay in place for as long as the panel is updated and drawn.

The labs differ in how they arrange their world inside. [Demo](Demo) and [Dotio](Dotio-code) each describe theirs.

## Drawing between ticks

Say a lab runs 60 ticks a second and your screen shows 144 pictures. Then most pictures fall between two ticks. Draw every body at its last known place and it stands still for a picture or two and then jumps. The numbers would be right and the motion would look rough.

So each lab remembers where its bodies were before the last tick and where they are after it. It draws them in between, at the share of the next tick that has already passed (`kinetra::RunClock::interpolation()`). The picture runs less than one tick behind the simulation, and motion is even.

How the before and after are kept differs, because the worlds do:

- **i4sim** stores the previous position in each mover at the start of a tick. Its labels and arrows move along.
- **Demo** keeps position and angle of every body before and after the tick, in one table.
- **Dotio** keeps the positions of the player, the enemies, the arrows and the bolts. Its older drawing code reads positions straight from the world, so the presentation puts the in-between positions there for one frame and restores the real ones afterwards.

In Demo and Dotio the camera follows the drawn player, not the real one, or the world would tremble around it. That shift too lasts one frame (`kinetra::ScopedCameraShift`).

No rule of a game ever reads these positions. They exist for the eye, so a run gives the same fingerprint whether it is drawn or not.

## When the in-between position is wrong

Drawing in between assumes that a body *moved* from the one place to the other. When it did not, the lab draws its exact place instead:

- **While paused.** No time passes, so there is nothing in between. After a pause the first picture starts from the current state, so a body never steps back behind where you last saw it.
- **After a jump.** A teleport, a Dotio player who has just come back to life, a new enemy that takes over the place of a dead one in memory: drawing in between would let it streak across the screen.
- **After the world shifted under it.** Demo and Dotio load and drop pieces of the world as you walk. Demo's bodies can change their place in the table by that. Dotio moves its whole coordinate system, and keeps positions with that shift added, so that it cancels out.
- **After a change of speed.** The first picture after a new number of ticks per second starts from the last tick again.

A single step with T runs exactly one tick and shows where it ended.
