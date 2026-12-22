# How Dotio's killcam works

When you die, the last five seconds play again in a small window on the end screen, next to the line of your health in those same seconds. So you can see which arrow it was, and where it came from. It is not a film. The game goes back five seconds and simply plays them again.

## Table of contents

- [Why not a film](#why-not-a-film)
- [Going back in time](#going-back-in-time)
- [Proof before it shows](#proof-before-it-shows)
- [What you see](#what-you-see)

[Dotio](Dotio) · [Documentation index](Home)

## Why not a film

To film the last five seconds you would have to keep hundreds of pictures at every moment of the game, just in case. They would show only what your screen showed, from the same angle and at the same size.

Dotio can do something cheaper, because [the same start and the same input always give the same round](Dotio-ticks). It keeps only where the world stood a few seconds ago and which keys you have pressed since. With those two it can compute those seconds again, and draw them as it likes: here closer up, around you, and without the bars.

## Going back in time

While you play, the game stores the whole state of the world once per second, a *snapshot*. It also keeps the input of every frame. What is older than it needs is thrown away, so there are never more than seven snapshots, about 4 MB, however long your round lasts. Pausing for an hour adds nothing.

```mermaid
flowchart LR
    Play["While you play:<br/>a snapshot each second,<br/>the input of each frame"] -->|"you die"| Back["Go back 5 seconds,<br/>play to the death"]
    Back --> Same{"Exactly<br/>the same end?"}
    Same -->|yes| Show["Show it,<br/>again and again"]
    Same -->|no| None["No killcam"]
```

*Takeaway:* the killcam shows your own last seconds or nothing at all, never something that only looks like them.

## Proof before it shows

At your death the game first plays the five seconds once without showing them. Then it compares the result with the real round, by the [fingerprint](Dotio-ticks#a-fingerprint-and-a-snapshot) of the world. Only if the two are equal does the killcam appear.

They can differ. If you moved yourself with the debug menu, or changed a setting in those seconds, then that is not in the stored input, and the repeat ends up somewhere else. In that case the card simply has no killcam.

If you change the code of Dotio, remember this. Something that changes the world has to happen inside `Application::run_frame`, the one call that both playing and repeating go through. If you put it elsewhere, the first thing you notice is that the killcam has gone.

All this happens while the world is already slowing down, so you do not notice it. In a release build on a desktop a snapshot takes 1.8 milliseconds and the proof 25. In the browser it has not been measured.

## What you see

The repeat runs in the [view](Shared-views) you play in, and TAB changes it here too. It runs at normal speed, stands still for a moment at the hit, and starts again. A marker moves along the line of your health at the same time, so you can see which hit cost what. If you died within the first five seconds you see the whole round.

Nothing of it is saved. To keep a round, or to look further back than five seconds, there is the [replay](Dotio-replay).

The headless part is `Killcam` in [killcam.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/killcam.h). The end screen draws the repeated world with the same code that draws the real one.
