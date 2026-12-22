# Pausing a lab and changing its speed

You can pause a lab, take it one step further, watch it at an eighth of its speed or let it run a thousand times faster than real time. In none of those cases does it compute anything else than it would have done. This page explains how that is possible, and what the two rates in the debug menu mean.

## Table of contents

- [Ticks and frames](#ticks-and-frames)
- [Pause, one step, slow motion](#pause-one-step-slow-motion)
- [Setting the rates](#setting-the-rates)
- [When the computer cannot keep up](#when-the-computer-cannot-keep-up)
- [For whoever writes a lab](#for-whoever-writes-a-lab)

[Panels in every lab](Launcher-overlays) · [Documentation index](Home)

## Ticks and frames

A lab computes its world in equal steps called *ticks*, and shows it in pictures called *frames*. The two have nothing to do with each other.

A tick always stands for the same piece of time in the world: a 120th of a second in Demo, a 60th in Dotio and Evo. In i4sim speeds are given in millimeters per tick. Compute more ticks per second and the world runs faster; compute fewer and it runs slower. What happens in tick 5,000 is the same either way. That is why a run can be repeated, and why a slow computer sees the same world as a fast one, only later.

Frames are for your eyes. More of them make motion smoother and change nothing in the world.

## Pause, one step, slow motion

These work in debug mode only, in every lab, also in the browser:

| Key | What it does |
| --- | --- |
| Space | Pauses, and goes on |
| T | Computes one tick and stays paused |
| V | Goes from full speed to ½, ¼, ⅛ and back to full |

A pause stops the world, not the lab. You can still move the camera, zoom, open the inspector and, in Evo, use your hand on the world.

Slow motion shows the same ticks, spread over more frames. At ¼ you see each tick four times as long. Everything slows down with it, you too: in Dotio you walk at a quarter of your speed. The statistics of Demo and Dotio show it as `Speed 1/4x`.

RUNNING and SINGLE TICK in the debug menu do the same as Space and T, and are the way to do it by touch.

## Setting the rates

Both rates are in the debug menu, under SIMULATION; in Evo they stand at the top.

- **UPS** is the number of ticks per second, from 1 to 1,000,000. At 120 Demo runs in real time, and Dotio and Evo do at 60.
- **FPS** is the number of frames per second. VSYNC follows your screen, UNCAPPED goes as fast as it can, or you set a limit from 1 to 1000. Click the label to go to the next.

`[-]` and `[+]` halve and double a value. You can also type it: keep the pointer on the row, type the number and press Enter. Escape or moving away forgets what you typed. While you type, the lab does not see your keys, so typing 1 does not also pick a tool.

The FPS choice belongs to the window. Go to another lab and it stays as you set it. UPS belongs to the lab and starts fresh.

## When the computer cannot keep up

Ask for a million ticks per second and you will not get them. What then? If a frame had to compute every tick that is due, it would take longer, more ticks would be due in the next, and soon the window would no longer react at all.

So the ticks of a frame may use at most three quarters of its time. What does not fit is dropped: the world runs slower than you asked, and the window stays quick.

```mermaid
flowchart LR
    Due["Ticks that are due"] --> Fit{"Fit in three quarters<br/>of the frame?"}
    Fit -->|yes| Run["Compute them all"]
    Fit -->|no| Some["Compute what fits,<br/>drop the rest"]
    Run --> Draw["Draw"]
    Some --> Draw
```

*Takeaway:* too high a UPS slows the world down, never the window.

You can see it happen. In the statistics of Demo, Dotio and i4sim, and in Evo's in [debug mode](Evo-panels#what-debug-mode-adds), UPS shows two numbers, the rate reached and the rate set, such as `48 / 60`. The bar under them is filled to the share that was reached, so a full bar means your computer keeps up. Slow motion is no shortfall: at half speed Demo, Dotio and Evo lower the set rate with it, and 60 reads `30 / 30`. Only i4sim keeps comparing with the full rate, so its bar is not full in slow motion.

Screenshots and videos are different. They must show the same thing on every machine, however busy it is. So the [capture tool](Tools-capture) lifts the limit and lets every tick run that is due (`run_every_due_tick()`).

## For whoever writes a lab

Pause, step and speed are one small object without a window, `kinetra::TimeControl`. The keys, the rows of the debug menu and the settings panel all write to that one object, so they can never disagree about whether the lab is paused.

Each frame, give your clock `time.mode()` and `time.rate(base)`, where `base` is the lab's UPS. The slowdown is a factor on that rate; the length of a tick stays as it is.

One mistake is easy to make. A rule in seconds, such as "a shield lasts three seconds", must be turned into ticks with the *base* rate: `ticks_in(seconds, base)`. With the slowed rate, the shield would last fewer ticks in slow motion, and the run would no longer be the same.

Read the keys with `kinetra_lab::read_time_keys()`, from the input that is left for the lab. Behind an open settings panel, or while a number is being typed, they must do nothing.
