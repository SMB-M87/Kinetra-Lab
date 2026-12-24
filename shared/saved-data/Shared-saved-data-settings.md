# Which settings a lab remembers

If you turned the sound off yesterday you do not want to do it again today. But a debug switch that is still on from last week is a nuisance. This page tells which settings survive a restart, when they are written, and what happens when two programs share one folder.

## Table of contents

- [What survives](#what-survives)
- [Where it is written](#where-it-is-written)
- [When it is written](#when-it-is-written)
- [Two programs, one folder](#two-programs-one-folder)
- [Adding a setting](#adding-a-setting)

[Saved data](Shared-saved-data) · [Documentation index](Home)

## What survives

| Setting | In which lab | File |
| --- | --- | --- |
| CALM MODE | All | `settings.json` |
| SOUND and VOLUME | All | `settings.json` |
| VIEW, for each lab apart | Demo, Dotio, i4sim, Evo | `settings.json` |
| The last difficulty, and BEST RUN GHOST | Dotio | `dotio/settings.json` |
| Where the displays stand | Dotio | `dotio/hud.json` |
| Your last color | Reversi | `reversi/settings.json` |

Everything else starts fresh: STATISTICS, DEBUG MODE, FRAME TIMES, the choice of frame rate, what you chose for [the picture of Skatepark](Skatepark-look#what-you-can-choose), and all rows and cheats of the debug menu. A run you want to investigate should not depend on what you switched on last week.

## Where it is written

The common file is a [document](Shared-saved-data-documents) with little in it:

```json
{
  "format": "kinetra-lab.settings",
  "version": 1,
  "data": {
    "calm_mode": false,
    "sound": { "on": true, "volume": 0.3 },
    "views": { "dotio": "3D" }
  }
}
```

The values of calm mode and sound are also the defaults. They stand in Kinetra, not here: whoever reads the file passes the engine's defaults for whatever is missing. A second copy of a default would one day differ from the first.

`views` names only the labs in which you chose another [view](Shared-views) than 2D at least once, by the word the row shows. A lab that is missing there, or has a word nobody knows, starts in 2D; the rest of the file still counts.

If the file cannot be read, or holds nonsense such as a volume of 3, it is set aside as `settings.json.unreadable` and the run starts from the defaults. A file from a newer version is left alone, and this run saves nothing in it.

Dotio keeps its two files itself, because no other lab has any use for them: one with [the last difficulty](Dotio-playing#saved-difficulty) and the switch of [the ghost](Dotio-ghost), one with [the displays](Dotio-hud). Reversi does the same with [your color](Reversi-ladder#choosing-your-color).

## When it is written

The file is read once, when the program starts. After that, one object holds the values for the whole run, and every lab you start shares it (`kinetra_lab::RunSettings` in [guide.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/guide.h)). That is why a switch in one lab also counts in the next. The view is the exception: the object holds one for each lab.

After every frame the object compares its values with what is on disk and writes only when one has changed. So it does not matter which row, key or button changed it, and nobody has to remember to save. A crash costs you nothing but the last frame.

The launcher and a lab started on its own do this in the same way. A session made by a test has no such object, and then nothing is written, not even Dotio's difficulty and displays.

## Two programs, one folder

You can run two programs over one data folder, or open the web page in two tabs. Each reads the file at its own start, and the last one to change a setting wins. They do not notice each other while running.

A store can also refuse a write, because a browser is full or the file is from a newer version. That counts as saved. Otherwise the program would try again sixty times a second.

## Adding a setting

What is saved stands in one list, `kinetra_lab::saved_settings` in [saved_settings.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/saved_settings.h). Every function that reads or writes a setting looks at it. A setting that is not on the list is neither read nor written, and a test leaves out each one in turn to prove that.

Before you add one, ask whether a person would be surprised to find it back tomorrow. For a preference the answer is no. For anything that changes what the simulation does, it is yes.
