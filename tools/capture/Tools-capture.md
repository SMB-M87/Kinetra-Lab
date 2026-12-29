# How the pictures and clips of the labs are made

The documentation is full of pictures and clips of the labs. Made by hand, they would all differ: another window size, another random start, an old version. So a tool makes them. It starts a lab without showing it, plays a fixed script and saves what the lab draws. The same code gives the same pictures, down to the pixel, and refreshing them all is one command.

## Table of contents

- [Recording](#recording)
- [What it can make](#what-it-can-make)
- [How it works](#how-it-works)
- [Galleries](#galleries)
- [A version's video](#a-versions-video)
- [Changing this module](#changing-this-module)

[Media guide](Media) · [Kinetra's media guide](https://github.com/SMB-M87/Kinetra/wiki/Engine-media) · [Tools](Tools) · [Documentation index](Home)

Subpages: [How a scene is filmed](Tools-capture-scenes) · [A version's video](Tools-capture-video) · [Changing the captures](Tools-capture-change) · [The v0.2.0 video](Tools-capture-releases-v0_2_0) · [The v0.3.0 video](Tools-capture-releases-v0_3_0) · [Shorts](Tools-capture-shorts) · [Writing a script for the ear](Tools-capture-script)

## Recording

```sh
cmake --preset graphics
cmake --build --preset graphics --target kinetra_capture
tools/capture/capture_media.sh build-graphics dotio dotio-clip   # these two
tools/capture/capture_media.sh                                   # everything
```

You need Linux, bash, ffmpeg and zlib. No screen is needed: the window is never shown and the drawing is done by software.

The pictures land in `docs/media`, and those of the engine in `external/Kinetra/docs/media`. Look at each one before you commit it, because no test can tell whether a picture shows the right thing. Pictures are only refreshed when the user asks for it. The [media guide](Media) lists which ones a change makes out of date.

## What it can make

- **Screenshots**, 1920 by 1080, and smaller ones of Reversi.
- **Clips**, GIFs of 960 by 540 at 15 pictures per second.
- **The small pictures on the launcher's cards**, with `tools/capture/capture_stills.sh`.
- **Parts for videos**: a [version's video](Tools-capture-video) of a few minutes, and vertical [shorts](Tools-capture-shorts) of under a minute.

It films Demo, Dotio, i4sim, Reversi and the launcher. Of Evo it makes stills and [one clip](Tools-capture-scenes#a-moment-in-evo), whose moment Evo finds by itself; longer films [Evo makes alone](Evo-reference#films). Of Skatepark it makes only the picture on its card.

## How it works

```mermaid
flowchart LR
    Script["script: which lab,<br/>what to press, when to film"] --> Session["the lab, started as<br/>the launcher starts it"]
    Session --> Frame["the picture it drew"]
    Frame --> File["PNG, or a series<br/>that becomes a GIF"]
```

*Takeaway:* the tool chooses the input and the moment; every pixel is drawn by the lab itself.

A *scene* is one such script, and its name is also the name of its file. The tool runs a lab step by step instead of by the clock, so a slow machine takes longer but films the same. That is why captures of different days can be compared: if one looks different, the program changed.

Some scenes need more than pressing keys. In Dotio somebody has to aim and shoot, and on i4sim's factory floor the tool first has to find the busiest minute. [How a scene is filmed](Tools-capture-scenes) walks through one clip and explains these tricks.

To make one scene by name into a folder of your own, call the tool itself. A screenshot comes out as one PNG, a clip as numbered pictures that `capture_media.sh` would turn into a GIF:

```sh
build-graphics/kinetra_capture /tmp/pictures demo-doorway-clip
```

## Galleries

Scenes belong to a gallery, which says where their files go:

| Gallery | Files | Made by |
| --- | --- | --- |
| Lab | `docs/media` | `capture_media.sh` |
| Kinetra | `external/Kinetra/docs/media` | `capture_media.sh` |
| Study | `labs/evo/docs/ui-study/`, beside Evo's study of its panels | Name only |
| Shorts | None; parts of the [shorts](Tools-capture-shorts) | Name only |
| Style | None; pictures of one feature each: the explain layer, Dotio's end screen and movable HUD parts, the first catch in a world of Evo, and Reversi's shots for [the shorts of v0.3.0](Tools-capture-shorts-v0_3_0) | Name only |

"Name only" means that `capture_media.sh` skips them, and you ask the tool for them by name.

## A version's video

A version's video tells what is new since the one before. It is rendered from a script, with a computer voice, and waits in a draft release until the user has watched it. The user uploads it to YouTube by hand. [A version's video](Tools-capture-video) tells how to make one and what to look at before it goes online.

## Changing this module

Most changes are a few lines in a script, a new recording, and a good look at it. [Changing the captures](Tools-capture-change) has a table of what to change for what, the rules that keep the pictures repeatable, and the tests.
