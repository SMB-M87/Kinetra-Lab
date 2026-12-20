# Web page tests

The checks of Kinetra-Lab's [web page](Tools-release#the-web-page): the launcher built with Emscripten (the `web` CMake preset) and packaged as the site GitHub Pages serves (`tools/release/package_web.sh`). CI's `web` job and the Release workflow's `web` job run `web_smoke.mjs` and `download_size.sh` on the packaged site; CI's `web` job also runs `web_store.mjs` on the build.

## Table of contents

- [web_smoke.mjs](#web_smokemjs)
- [web_store.mjs](#web_storemjs)
- [download_size.sh](#download_sizesh)

[Release tool](Tools-release) · [Project overview](Project-overview) · [Documentation index](Home)

## web_smoke.mjs

Serves a folder and opens the launcher's page in headless Chromium, with WebGL 2 on SwiftShader, so no GPU is needed: once for the launcher's menu and once for each lab (Demo, Dotio, i4sim and Evo), each with the seeds of the native smoke tests and `--frames 120`; Evo twice, as `--variant evo` opens it on ONE LINE, which needs no school, and as `--habitat meadow`, which shows PREPARING EVO while its schools run on the page's one thread. A run passes when the page drew its 120 frames and its loop ended, without a console error.

On the web the launcher's loop never returns to `main()` (Kinetra's `detail::run_frames`), so `kinetra` prints no frames line there. The script counts the frames itself: before the page's scripts run, it wraps `requestAnimationFrame`, which the loop asks for once per frame, and a loop that asked for none in 1.5 s after its 120th frame has ended. The same wrapper times each frame; the longest is reported, which for Evo is its school on the page's one thread.

Then a key check (SMB-M87/Kinetra-Lab#728): Demo's Crossing runs on, the script presses Space, T, V and Space again, and passes when the middle of the view changes between frames before the first Space, stays the same after it, changes again after the second, the page has not scrolled and no error was logged. So the shared time keys reach the application in the browser, and Space does not scroll the page.

Then a card check (#937), in a 1920 x 1080 page whose menu has the layout of [launcher.png](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/launcher.png): each of the four cards of the application list shows its still (a rectangle of its picture has at least eight colors, where a card without its still has its flat fill), and on Demo's page, opened by a click on DEMO, the overlay of the card under the pointer plays its scene (the overlay's picture changes between frames). The rectangles are measured on that screenshot, so a change of `kinetra::MenuLayout` moves them.

Then an exit check (#1158, #1159): on the web the program cannot end itself, so the script opens Demo's settings, clicks EXIT and passes when the title is *Launcher* again and the menu shows no EXIT of its own. The settings panel is drawn at 96 % opacity, so the paused scene shows through it: the script finds the panel's rows by its colour within ±16 per channel, clicks only after two equal readings of the panel's bottom and after a button lit under the pointer, and counts "no EXIT" only once the menu is drawn, with its left top-bar button at the mirrored spot. A pixel check over that panel must tolerate the scene behind it (SMB-M87/Kinetra-Lab#1161).

Then a compare check (#495): i4sim opens in a touch context at 390 x 844 and at 844 x 390, and the script taps COMPARE, a row and START, then END. It passes when the START row and the END cell lie inside the visible window (`visualViewport` and the canvas), the chooser appears and stays, the split replaces it, the cell reads END and END closes the split. The script repeats the toolbar cell's x and the chooser's offsets from the C++ layout, so a layout change fails its START or END row, with a message that names the rectangle it tried.

With `--site` the folder is a packaged site, served from `index.html`, and three more checks follow: the manifest the page links loads with a name and icons, a service worker becomes active, and a reload with the network off draws its frames from the worker's cache.

```sh
node tools/web/web_smoke.mjs build-web            # the build: kinetra.html
node tools/web/web_smoke.mjs dist/web --site      # the packaged site
```

It imports `playwright`, which CI installs at a pinned version next to a copy of the script; locally, run a copy from a folder where `playwright` resolves. With `GITHUB_STEP_SUMMARY` set it adds a table of the runs to the job summary.

## web_store.mjs

Checks that the web build keeps what a program saves (SMB-M87/Kinetra-Lab#475): serves the build folder and opens the page of the storage check, `kinetra_lab_web_store_check.html` (`labs/shared/tests/web_store_check.cpp`, which the `web` preset builds and the site does not hold), twice in one browser profile. The first load writes a document into the run's store, a `WebStore` over `localStorage`; the second, a new load of the page, reads it back, fills the storage until a write is refused (which must not throw nor change the entry), reports the room it measured and removes what it wrote. A third load writes both entries again, exports them as one bundle, which the browser downloads as `kinetra-lab-data.json`, and removes them; a fourth, after a click on the page, takes the downloaded file back through the page's file picker (`kinetra_lab::PageFiles`, MY DATA's IMPORT of #475 step 5) and must find both entries. Then the scenes check (#919) opens its own page in the same profile, `kinetra_lab_web_scenes_check.html` (`launcher/tests/web_scenes_check.cpp`, also built by the `web` preset only): one load presses MY DATA's IMPORT (`launcher::MyData`) and takes Demo's example scene, [two-groups.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/demo/tests/data/two-groups.json) renamed `Web Import`, through the picker into the browser's storage; a new load builds the launcher's registrations with a person's scenes (`Options::scene_files`) over that storage, must find the scene under MY SCENES and no SAVE AS FILE, starts it and advances it, and removes what it wrote. A run passes when every load prints `store check: ok` or `scenes check: ok`, a key another script set on the page is unchanged and no `kinetra-lab/` key is left. It reads the example scene from the working folder, so run it from the repository's root.

```sh
node tools/web/web_store.mjs build-web
```

It imports `playwright` as `web_smoke.mjs` does. Headless Chromium had room for 4864 KiB beside the document (2026-12): `localStorage` holds about 5 MB per origin, and on GitHub Pages every project page of the account shares that origin.

## download_size.sh

Prints a Markdown table of the site's files, each as stored and gzipped (as Pages serves them), with the totals: `tools/web/download_size.sh dist/web`. No limit fails the build; the size is reported (the user's decision of 2026-12-11).
