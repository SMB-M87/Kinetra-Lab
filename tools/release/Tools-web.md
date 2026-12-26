# Testing the labs in a real browser

The labs also run [in a browser](Tools-release-web), and a browser is a different world. The program may not block, the space bar scrolls the page, saved games live in the browser's own storage. Tests of the desktop program see none of that. So after each build two scripts open the real page in a real browser, without a window, and use it. A third measures how long a picture takes.

## Table of contents

- [Does it run?](#does-it-run)
- [Does it respond?](#does-it-respond)
- [Does it work offline?](#does-it-work-offline)
- [Does it keep what you save?](#does-it-keep-what-you-save)
- [Is it fast enough for a phone?](#is-it-fast-enough-for-a-phone)
- [How large is it?](#how-large-is-it)
- [Running them](#running-them)

[The web page](Tools-release-web) · [Tools](Tools) · [Documentation index](Home)

## Does it run?

[web_smoke.mjs](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/web/web_smoke.mjs) opens the launcher and then each lab, with a fixed seed, and lets it draw 120 frames. Evo runs three times: from its first card, from RIVER, and through an old link that names a world without a card. A run passes when all frames were drawn and the browser reported no error. Drawing is done by software, so no graphics card is needed. That makes [Skatepark](Skatepark-look) slow, because it computes light for every pixel. It therefore draws only 30 frames, in a window of 640 by 360.

How does the script know that all frames were drawn? On the desktop the program reports it when it ends. In a browser it never ends, because the page calls it once per frame. So the script counts those calls itself, by wrapping `requestAnimationFrame` before the page starts. A loop that makes no call for one and a half seconds after its last frame has stopped. The script also reports the longest frame, which shows when a lab holds the page up.

## Does it respond?

The same script then uses the page as a person would. Each check guards something that can only go wrong in a browser:

- **Keys.** In Demo's Crossing it presses Space, T, V and Space. The picture must stand still after the first Space, move again after the second, and the page must not have scrolled.
- **Cards.** Every card in the start menu shows its picture, and the card under the pointer plays its scene.
- **Leaving a lab.** A page cannot close itself. EXIT must therefore lead back to the start menu, and the menu itself must not offer EXIT.
- **A phone.** i4sim opens at the size of a phone, upright and on its side, with touch. The script taps COMPARE, chooses, starts and ends the comparison. Every button must lie within the visible part of the screen.
- **Watching in Skatepark.** The script opens the ride and presses V. The page must become [WATCH](Skatepark-watch), draw the park and not an empty scene, and keep moving. It counts colors and compares pictures beside the strip, because the numbers there run on over a scene that stands still.
- **Saving a GIF.** In Demo, a tap on GIF and then F9 must each [download a whole GIF](Launcher-overlays-gif).

These checks look at fixed places in the picture, measured from the layout. If you move something in the menu or a toolbar, a check may fail although the page works. Its message names the place it tried. The settings panel lets a little of the scene shine through, so a check there has to accept small differences in color.

## Does it work offline?

With `--site` the script tests the packed site, as it will be published. It reads the file that makes the page installable, waits until the offline part is active, switches the network off and reloads. The page must still draw.

## Does it keep what you save?

[web_store.mjs](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/web/web_store.mjs) checks [saved data](Shared-saved-data). It uses two small pages of its own, which are built with the web version and are not published.

The first page goes through six steps in one browser, each with a fresh load:

1. it saves something;
2. it reads that back, fills the storage until nothing more fits, and must survive that without losing what was there;
3. it saves again and exports everything as one file, which the browser downloads;
4. it imports that file through the page's file button and must find everything again;
5. it [hands out](Shared-saved-data-moving#handing-out-a-file) a file with every possible byte, which must arrive unchanged and marked as a GIF;
6. it [takes in](Shared-saved-data-moving#taking-a-file-in) a file, in five loads: one with every possible byte, an empty one, one a single byte over the limit, one that cannot be read, and a cancel. Each must give its own answer, the browser must be asked for the right kind of file, and the one that is too large must never be read.

The second page is opened twelve times:

- **Twice for a scene** that a person made: import one of Demo's examples, load again, find it under MY SCENES, and play it.
- **Twice for a record** of Dotio: save it, load again and find it.
- **Eight times for the browser's promise** to [keep the data](Shared-saved-data#does-your-browser-keep-it), once for each way it can go: yes, a late yes, no, two kinds of error, silence, a browser that cannot be asked, and what this browser really answers. The page must ask exactly once, the row THIS BROWSER must tell the answer, and saving must still work.

The real answer of a browser without a window is only printed, since it says nothing about yours. Safari, Firefox and real phones are not tested here.

Afterwards nothing of ours may be left behind, and something that another page stored must still be there. That matters in real life: a browser gives about 5 MB to one address, and all project pages of one GitHub account share it.

## Is it fast enough for a phone?

[frame_time.mjs](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/web/frame_time.mjs) opens Evo at the size of a phone, 390 by 844, slows the processor down four times, and measures how long the page works on each picture. It does so for the four cards, and for families that have already lived 15 or 20 minutes, one of them zoomed out so that everything is in view.

For each it prints the median, the 95th percentile and the longest time, and a mark: *pass* when the median is at most 5 ms and the 95th percentile at most 8, *fail* above 8 and 12, else *between*. It is a measurement and no gate: CI shows the table in the summary of its web job and stays green whatever it says. A slowed processor is not a phone, and two machines cannot be compared, so compare builds on one machine and take turns.

`--only NAME` measures one world, `--seconds` and `--runs` set how long and how often, and `--slow` how much slower.

## How large is it?

[download_size.sh](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/web/download_size.sh) lists each file of the site, as stored and as it travels over the network. The table appears with every run of CI. There is no limit that fails; it is there so that you notice when something grows.

## Running them

```sh
node tools/web/web_smoke.mjs build-web            # the build
node tools/web/web_smoke.mjs dist/web --site      # the packed site
node tools/web/web_store.mjs build-web            # saved data, from the root of the repository
node tools/web/frame_time.mjs build-web           # the time of a picture
tools/web/download_size.sh dist/web
```

The scripts need `playwright`, which controls the browser. CI installs a fixed version beside a copy of the script. On your own machine, run a copy from a folder where `playwright` is installed.

CI runs all of them after building the page, and the release workflow runs `web_smoke.mjs` and `download_size.sh`. CI also plays the stored weights of [Dotio's agent](Dotio-agent) once in this environment, to make sure that a browser computes the same as a desktop.
