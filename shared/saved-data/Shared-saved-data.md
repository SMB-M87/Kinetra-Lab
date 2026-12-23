# What the labs save, and where

Turn the sound off, close the program, and it is still off tomorrow. Your best round in Dotio is kept, and so is a scene you wrote yourself. This page tells what a lab keeps between two runs, where it is on your computer, and why a test or a screenshot never touches it.

## Table of contents

- [Where it is](#where-it-is)
- [Does your browser keep it?](#does-your-browser-keep-it)
- [What is kept](#what-is-kept)
- [The run's store](#the-runs-store)
- [Stores](#stores)
- [Tests](#tests)

[Labs](Labs) · [System architecture](Shared-architecture) · [Documentation index](Home)

Subpages: [Moving your data](Shared-saved-data-moving) · [Saved settings](Shared-saved-data-settings) · [Scene files](Shared-saved-data-scenes) · [Documents and large files](Shared-saved-data-documents)

## Where it is

- **Windows:** `%APPDATA%\Kinetra-Lab`.
- **Linux and others:** `$XDG_DATA_HOME/kinetra-lab`, or `~/.local/share/kinetra-lab` when that variable is not set to an absolute path.
- **The web page:** in the browser's own storage, for that page and that browser only.

In the launcher, the DATA FOLDER row of a lab's settings tells you the folder. It is made at the first write, so a fresh installation has none yet.

Every program takes `--data` to choose something else. `--data DIR` keeps everything in that folder; `--data memory` keeps nothing at all and forgets it at the end. An empty value, which is what a script gives when a variable is not set, is refused, so a script cannot write into your own data by mistake.

You may copy the folder, look into it and delete files from it. A deleted file is simply forgotten. [Moving your data](Shared-saved-data-moving) tells how to take it to another computer, also from the web page.

## Does your browser keep it?

A folder stays until you delete it. A browser may throw a page's data away to make room, or because you stayed away for a while, and a phone's browser does so soonest. Unless the browser promises otherwise, your records can be gone one day without a word.

So the page asks for that promise once each time it is loaded. The browser decides, and some browsers may put the question to you. The launcher shows the answer in a lab's settings, in the row THIS BROWSER, with the size of your data:

- **KEEPS IT:** the browser promised. The data goes only when you clear it yourself.
- **MAY CLEAR WHAT IT KEEPS:** it refused, cannot promise, or has not answered yet. Visiting often or adding the page to your home screen can change its mind.
- **KEEPS NOTHING:** it blocks storage for this page, so everything is gone when the page closes.

Only a clear yes counts as a promise, and whatever the answer, saving works the same. In the last two cases an [export](Shared-saved-data-moving#from-or-to-the-web-page) is your safe copy.

## What is kept

- a few [settings](Shared-saved-data-settings): calm mode, sound, Dotio's last difficulty and where you put its displays, and your last color in Reversi;
- Dotio's records and [replays](Dotio-replay);
- your [results in Reversi](Reversi-ladder) against each opponent, and [the games](Reversi-games) you finished;
- Evo's saved generations and worlds;
- the [parks](Skatepark-parks) you built in Skatepark, with a copy of [the one you did not save](Skatepark-parks#after-closing-without-saving), and the [floors](I4sim-floors) you drew in i4sim;
- on a desktop, the [GIFs](Launcher-overlays-gif) you saved;
- [scene files](Shared-saved-data-scenes) that you wrote or imported.

Debug settings are left out on purpose. Every start is a clean start, so an odd value from yesterday cannot spoil today's test.

## The run's store

In the code the place where data goes is called a *store*. There is one for the whole run. The program makes it at the start and hands it on, and each lab finds it in the memory the launcher gives it (`kinetra_lab::store_of()`).

```mermaid
flowchart LR
    Person["A person starts<br/>a program"] --> RunStore["The store of the<br/>data folder"]
    Data["--data DIR or memory"] --> RunStore
    RunStore --> Labs["Every lab of the run"]
    Tools["Captures, bench,<br/>smoke runs, tests"] --> Mem["A store in memory"]
    Preview["A preview on<br/>the launcher's card"] --> Mem
```

*Takeaway:* only a run that a person started keeps anything. Everything else gets a store that forgets.

That second half matters more than it looks. If a screenshot read your settings, it would look different on your machine than on mine. If a test wrote a record, it would overwrite yours. So the store in memory is the *default* everywhere, and only the programs a person starts, the launcher and the labs' own, ask for the real one (`kinetra_lab::run_store()`). Evo in the mode that records a film keeps nothing either, so that a film never depends on whose computer made it.

When there is no data folder, or a browser refuses its storage, the run gets a store in memory too. The lab works; it just does not remember.

## Stores

A store holds named entries, most of them text. There are three kinds, behind one interface (`Store` in [storage.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/storage.h)):

- **In memory** (`MemoryStore`), for tools and tests.
- **In a folder** (`FolderStore`). The entry `dotio/record.json` is that file in the folder.
- **In the browser** (`WebStore`), in its `localStorage`, under the key `kinetra-lab/dotio/record.json`. It never reads or changes the keys of other pages.

A `WebStore` reaches the browser through a `PageStorage`, so a test can put one in memory in its place. It asks for the promise when it is made (`ask_to_keep()`), and a second store on the same page does not ask again. `keeping()` gives the answer so far: `unknown`, `may_clear` or `kept`. The answer can arrive later, so ask when you need it and do not remember it.

The size is the sum of the store's own entries (`kept_bytes()`). The browser has an estimate of its own, `navigator.storage.estimate()`, but Chromium leaves `localStorage` out of it, and that is where all of this lives.

**Names are strict.** Only `a-z`, `0-9`, `.`, `_` and `-`, with `/` between the parts. No part may be empty, `.` or `..`, and no name may end in `.tmp`. A wrong name is an error before anything is touched. So no name can point outside the folder, and a file that somebody else put there with another kind of name is never listed or changed.

**A write replaces the whole entry or nothing.** In a folder the new text first goes to a `.tmp` file, which then takes the place of the old one. A crash halfway leaves the old file whole. A power cut may still cost you the very last write, because the program does not wait for the disk.

**In a browser a write can be refused, and that is not an error.** The write returns false and the old entry stays. It happens for two reasons:

- **The store is full.** A browser gives about 5 MB per site, and on GitHub Pages every project of the same account counts as one site.
- **The bytes are not valid UTF-8 text,** such as those of a picture. They do not survive the trip through JavaScript. In memory and in a folder any bytes come back as they were.

So look at what `write()` returns, and tell the person when something was not kept. A folder that cannot be written, also because the disk is full, throws with the reason. To give someone a file that is not text from the web page, [hand it out](Shared-saved-data-moving#handing-out-a-file) as a download instead of storing it.

What goes into an entry is up to who writes it. Most use a [document](Shared-saved-data-documents): JSON with a version number, so that a newer program can still read an older file.

A lab's rules never see any of this. The library is `kinetra_lab_storage`, and only the code that draws and the programs link it ([lab boundaries](Work-agent-guide#lab-boundaries)).

## Tests

`kinetra_lab_storage_tests` runs the same cases over all three kinds of store: names, cut-off writes, a full store, bytes that are not text, documents of older and newer versions, budgets, files handed out and the export. `kinetra_lab_saved_settings_tests` and `kinetra_lab_scene_file_tests` hold their own pages' rules.

Whether something survives a reload of a real page only a real browser can tell, so `tools/web/web_store.mjs` does that ([web checks](Tools-web)).
