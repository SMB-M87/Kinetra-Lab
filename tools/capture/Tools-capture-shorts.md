# Shorts: upright videos of one idea

A short is an upright video of 20 to 60 seconds with one idea, made for a phone. It is meant for people who have never heard of the project: it shows one surprising thing and leads them to the repository. The program tells it itself, in the first person: [Kinetra is the narrator](Tools-capture-script-narrator). Like all pictures here, shorts are rendered from a script and not recorded by hand.

## Table of contents

- [What a short is](#what-a-short-is)
- [Make it](#make-it)
- [Publishing](#publishing)
- [What must stay true](#what-must-stay-true)
- [Change it](#change-it)

[Media capture](Tools-capture) · [Evo's findings](Evo-findings) · [Documentation index](Home)

Subpages: [Writing a short](Tools-capture-shorts-script) · [The shorts of v0.2.0](Tools-capture-shorts-v0_2_0) · [The shorts of v0.3.0](Tools-capture-shorts-v0_3_0)

## What a short is

Take the first one, *They learned to eat from a crowd simulation*. A creature in Evo starts with a random brain. It first goes to school in Demo, where it learns to walk to a goal in a crowd. Then the goal is replaced by food. The short shows the same brain on the same meadow twice, one above the other: before school and after. A counter shows how much each has eaten. It closes with the result of eight random starts, including the three on which school made things worse.

That is the pattern of all of them: one question, one picture that answers it, and an honest number.

A short fills the upright picture in one of three ways:

- **Native**: Evo films upright by itself.
- **Stacked**: two runs, one above the other, picture for picture at the same moment.
- **Panel**: a wide scene of another lab across the middle, on a blurred copy of itself.

People often watch without sound, so every spoken word is also drawn into the picture. One file then works on both X and YouTube, and no separate subtitles are needed. The file is 1080 by 1920, at 30 pictures per second.

Each version has its own shorts, ten or more when there is that much to show. They live in a folder per version, `tools/capture/shorts/v0_2_0/` for instance, and are written in the pull request that prepares the version.

## Make it

```sh
cmake --preset graphics
tools/capture/setup_voice.sh                                         # once: the voice
tools/capture/shorts/film.sh build-graphics .docs/shorts v0.2.0 01   # or several: 01 02 05, or all
```

You need ffmpeg, Python 3 and the fonts Inter and JetBrains Mono (the packages `fonts-inter` and `fonts-jetbrains-mono`). On four cores a short films for one to three minutes and is edited in a few more; the longest, short 10, takes about ten.

While you work on one, set `KINETRA_FILM_WORK` to a folder. The film and the voice are then kept, and only what you changed is made again.

## Publishing

Run the [*Shorts* workflow](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/shorts.yml) by hand and give it the version and the shorts you want. It renders each on a machine of its own and puts the files in the draft release *Video vX.Y.Z*, next to the version's video. Only people who may change the repository can see that draft. Its text has the posting schedule with every text to copy.

The user downloads the files on a phone and posts them by hand. When you run the workflow again, it replaces only the shorts it rendered. A version's tag runs it too, for all shorts of that version. [Release and video workflows](Work-ci-release) tells the rest.

## What must stay true

- **The film is what the program draws.** No stock footage and no generated pictures; the edit only adds labels, captions and title cards.
- **Every number the voice says is checked** against the findings, the code or a measurement of the run. A check that fails stops the render.
- **The same script gives the same film** on the same machine, because every random start is fixed.
- **No video, sound recording or font is kept in the repository.**

## Change it

Start with [writing a script for the ear](Tools-capture-script) and [the benchmark script](Tools-capture-script-benchmark): they tell what a good script sounds like. [Writing a short](Tools-capture-shorts-script) explains its parts: how lines and pictures are tied together, how a claim names its source, and how two runs are made comparable. It also has a table of what to change for what.
