# Saving the last ten seconds of a lab as a GIF

A bullet just misses you in Dotio, and you would like to show it to someone. Starting a recording is too late by then. So a lab always remembers its last ten seconds, and one press turns them into a small film. This page tells how to save one, where it goes, and how the code does it without holding up the game.

## Table of contents

- [Saving one](#saving-one)
- [Where it goes](#where-it-goes)
- [When it is not saved](#when-it-is-not-saved)
- [How it works](#how-it-works)
- [Giving a lab the button](#giving-a-lab-the-button)
- [Invariants and contracts](#invariants-and-contracts)
- [Tests](#tests)

[Panels in every lab](Launcher-overlays) · [Documentation index](Home)

## Saving one

Press **GIF** in the toolbar, right of `?`, or **F9**. The game goes on, and the press itself does nothing in it: you do not shoot or select anything with it. A note under the toolbar first says that it is saving, and after about two seconds names the file. Five seconds later the note is gone.

The film shows the screen as it was, toolbar included, but never the note. If you started less than ten seconds ago, it is as long as what there is.

It works in every lab, from the launcher and when a lab is started alone. The button also works over the card at the end of a round or run, and the card stays: just after dying is when you want those ten seconds. F9 works too where the button is not on the screen, such as in the open settings panel or on i4sim's blueprint screen.

On a touch screen, lift your thumb from the stick first: a tap counts only when no other finger is down. In [Skatepark](Skatepark-riding) you can keep steering and tap GIF with another finger.

## Where it goes

- **On a desktop:** in the folder `gifs/` of your [data folder](Shared-saved-data#where-it-is). The last 50 stay, at most 200 MB together; [older ones are removed](Shared-saved-data-documents#large-entries).
- **In a browser:** in your downloads, like any other download. The page keeps no copy.

The name is the time in UTC and the lab, for example `20261222-201500-dotio.gif`. Ten seconds take roughly half a megabyte to one megabyte.

## When it is not saved

The note then says why, and no file is left behind:

- The run keeps nothing, because it was started with `--data memory` or has no data folder. On the web page this does not matter, since a download needs no storage.
- Nothing has been drawn yet that could be saved.
- The file cannot be written, the browser refuses it, or it grew past 200 MB.

If you press again while a GIF is still being written, the note says so and the first one is finished. The second press is not remembered.

## How it works

Keeping the pictures is the engine's work: [the last seconds of frames](https://github.com/SMB-M87/Kinetra/wiki/Engine-runtime-history) tells how, and how small they get. Lab adds the press, the file and the note. No lab does that itself. The launcher wraps each lab's session in another one, `WithGif` ([gif.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/include/launcher/gif.h)).

```mermaid
flowchart LR
    Button["The GIF button"] -->|"GifPress"| Wrapper["WithGif, around<br/>the lab"]
    Key["F9"] --> Wrapper
    History["The engine's<br/>last ten seconds"] --> Wrapper
    Wrapper -->|"one picture<br/>per frame"| Saver["GifSaver"]
    Saver --> File["A file or<br/>a download"]
```

*Takeaway:* the lab only passes on that its button was pressed; everything after that happens around it.

Writing a whole film at once would freeze the game for about half a second. So `GifSaver` writes one of its pictures in each frame on the screen. The finished bytes go out through [`hand_out()`](Shared-saved-data-moving#handing-out-a-file).

A browser tab has less memory to spare. There the history holds ten pictures a second instead of 12.5, in 80 MB instead of 100 (`gif_history()`). A window of 1280 by 800 still gives a film of 640 by 400; on a phone the film gets smaller.

## Giving a lab the button

A run has the button when its `GuideMemory` holds a `GifPress`. The programs that a person starts ask for one: the launcher in `Options::gif`, a lab's own program with `window_guide_memory()`. Previews, captures and tests do not, so they pay nothing and their pictures stay the same.

A session holds a `GifToolbar` ([gif_button.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/gif_button.h)), made from `gif_press_of(guide)`, and does four things:

1. **Pass every new settings panel through `on()`,** which shows the button if the run has one.
2. **Call `follow()` right after the panel's `update()`.** It passes the press on.
3. **Give the game what `left_for_game()` returns,** the input without that press.
4. **Place your own toolbar buttons by `button()`,** because GIF moves DEBUG and everything after it to the right. An [end screen](Shared-cards#what-a-session-has-to-do) must know the real button too, or a press on the toolbar starts a new round.

While its end card is open, Dotio gives the settings panel only the presses on this button (`only_on_button()`), so the others stay asleep. The button's explain card is `<lab>.settings.gif_button`.

## Invariants and contracts

- **One press gives at most one file.** `GifPress::take()` answers true once.
- **`WithGif` is the outermost wrapper,** around the one for [your data](Launcher-files). Code that wants the lab's own session looks inside with `WithGif::lab()`.
- **Leaving a lab finishes its GIF.** The rest is written at once, and the kept pictures are dropped, so the next lab's film never starts with this one.
- **A run that keeps nothing keeps no pictures either,** and so spends no memory on them.
- **Tidying up never removes the GIF just saved,** and a refused GIF removes no older one. If older ones cannot be cleared, the new one is still saved and the note says so.

## Tests

- `kinetra_gif`: the saver, the note and the wrapper without a window; whole files, a second press, refusals, the budget and downloads.
- `kinetra_graphics`: the button and F9 in every lab in a real window, and that a press changes neither the run nor the kept pictures.
- `kinetra_lab_guide`: which press belongs to GIF and which to `?`.
- `web_smoke.mjs`: a tap and F9 on the real page each [download a whole GIF](Tools-web#does-it-respond).
