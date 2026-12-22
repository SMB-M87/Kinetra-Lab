# How the labs run in a browser

The labs also run in a browser, with nothing to install: [smb-m87.github.io/Kinetra-Lab](https://smb-m87.github.io/Kinetra-Lab/). It is the same launcher with the same four labs, translated for the browser. The page always shows the newest merged state, so new work can be tried on the day it is merged, on a phone too.

## Table of contents

- [What you can do there](#what-you-can-do-there)
- [Which version you see](#which-version-you-see)
- [What the page consists of](#what-the-page-consists-of)
- [Working offline](#working-offline)
- [Switching the site on](#switching-the-site-on)
- [Adding a page to an older version](#adding-a-page-to-an-older-version)
- [Changing it](#changing-it)

[Windows release and web page](Tools-release) · [Documentation index](Home)

## What you can do there

- **Play with keyboard and mouse, or by touch.** Touch the picture and sticks and buttons appear in the lower corners; press a key and they disappear.
- **Install it.** A phone or a browser can add the page to its home screen. It then opens full screen and also works without a network.
- **Link to one world.** Options in the address go to the launcher. For example [`?arg=--variant&arg=dotio&arg=--seed&arg=2026`](https://smb-m87.github.io/Kinetra-Lab/?arg=--variant&arg=dotio&arg=--seed&arg=2026) opens Dotio with seed 2026.

No automatic test uses a phone. The [checks](Tools-web) run in Chromium on a desktop computer, some of them at the size of a phone and with touch.

## Which version you see

A version can be weeks old. The page exists to judge new work, so it shows the build of `main`'s newest merge. A small line in the lower left names the commit and when it was built, and so does the title. If you report something odd, that line tells which state you saw. It disappears with your first key, click or touch.

The build is the one that CI made and tested for that merge. A merge that changed only documentation builds nothing, so then the page keeps the last one. CI keeps these builds for 14 days. If none is left, or none can be used, the page of the newest release takes its place, without the line in the corner. If even that is missing, nothing is published and the site stays as it is.

Each version keeps its own page as well: `Kinetra-Lab-web.zip` on its [release](https://github.com/SMB-M87/Kinetra-Lab/releases). You can download that and serve it yourself.

The same site also holds the [progress page](Tools-progress) at `/progress/`, the [coverage report](Tools-coverage) at `/coverage/` and the [experiment history](Tools-bench-history) at `/bench/`. How all four get online together is in [after a merge](Work-ci-site).

## What the page consists of

The launcher is compiled with Emscripten, which turns C++ into WebAssembly, a form that browsers can run. [package_web.sh](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/release/package_web.sh) then collects the site:

| File | What it is |
| --- | --- |
| `index.html` | The page, with the lines of `web/head.html` added to its head |
| `kinetra.js`, `kinetra.wasm` | The launcher with its four labs |
| `manifest.webmanifest` and two icons | What makes the page installable |
| `sw.js` | The part that keeps it working offline |
| `licenses/` | The licenses of what is inside |

i4sim's factory floors are packed inside the page, since a browser cannot read files that lie beside a program.

## Working offline

A *service worker* is a small script that stands between a page and the network. This one ([sw.js](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/release/web/sw.js)) keeps a copy of every file it passes on. It always asks the network first and uses its copy only when there is no answer. So a reload shows a new build at once, and without a network you get the last one you saw.

It only handles the page's own files. The progress page and the other parts of the site go straight to the network. Each build has a cache of its own, named after its commit, and the new worker throws the old one away.

One weak spot remains. On a bad connection you may get one file of the new build and one of the old, and the page does not start. Reload with a good connection and it does.

## Switching the site on

GitHub publishes nothing until the owner of the repository allows it once: *Settings*, *Pages*, *Build and deployment*, with *Source* set to **GitHub Actions**. Until then the workflow only leaves a notice.

If the environment `github-pages` accepts only certain branches, it also needs a rule for the tags `v*`. Without that a version cannot publish the site. The rule is made under *Settings*, *Environments*, `github-pages`, *Add deployment branch or tag rule*.

## Adding a page to an older version

A version made before its workflow could build a page can get one later. Go to *Actions*, *Release*, *Run workflow*, start it from `main`, and fill in the tag. The workflow builds and tests the page of that tag, attaches it to that release and publishes the site again. It stops with a clear message when the tag is too old to have a web build at all.

## Changing it

To build the page yourself, see [building it locally](Tools-release#build-the-web-page-locally).

- **A new file of the site** goes in three places: `package_web.sh`, the list of files in `web/sw.js`, and `download_size.sh`, which reports the sizes.
- **A new lab** comes along with the launcher. Add it to the runs in `web_smoke.mjs`, so that it is tested.
- **The version of Emscripten** is `EMSDK_VERSION` in `ci.yml` and `release.yml`, and follows Kinetra's. Another version changes the speed and the size of the page.
