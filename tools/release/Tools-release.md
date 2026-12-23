# How the download and the web page are made

You can try the labs without building anything: download a zip for Windows, or open a page in your browser. Both are made automatically from the source code. This page tells how to get them and how to check that a download is genuine. Its subpages explain how they are made and published.

## Table of contents

- [Download](#download)
- [Check a download](#check-a-download)
- [What the zip contains](#what-the-zip-contains)
- [The web page](#the-web-page)
- [Versions](#versions)
- [Release notes](#release-notes)
- [Previews](#previews)
- [Build the zip locally](#build-the-zip-locally)
- [Build the web page locally](#build-the-web-page-locally)

[Windows](Shared-windows) · [Project overview](Project-overview) · [Tools](Tools) · [Documentation index](Home)

Subpages: [Building the zip](Tools-release-zip) · [The web page](Tools-release-web) · [What a version publishes](Tools-release-versions)

## Download

Take [Kinetra-Lab-windows-x64.zip](https://github.com/SMB-M87/Kinetra-Lab/releases/latest/download/Kinetra-Lab-windows-x64.zip) from the [newest version](https://github.com/SMB-M87/Kinetra-Lab/releases/latest), unzip it and start `kinetra.exe`. You need Windows 10 or later and a graphics driver with OpenGL 3.3.

Windows may warn you, because the program is not signed with a paid certificate. Choose *More info* and then *Run anyway*. The next section shows how to make sure that the file is ours.

Older versions are on the [releases page](https://github.com/SMB-M87/Kinetra-Lab/releases). Do you want what was merged today? Open the [web page](#the-web-page), or take the zip that was built at the newest merge. You find that one as an artifact of the newest [run on `main`](https://github.com/SMB-M87/Kinetra-Lab/actions/workflows/release.yml?query=branch%3Amain). That needs a GitHub account, and GitHub deletes such files after a while.

## Check a download

Every zip gets a signed statement when it is built. It says which commit the zip was made from and by which run, and it is kept in a public log that nobody can change afterwards. With the [GitHub CLI](https://cli.github.com/) you compare your file with it:

```sh
gh attestation verify Kinetra-Lab-windows-x64.zip --repo SMB-M87/Kinetra-Lab
```

If only one byte differs from what our workflow built, this fails. If it succeeds, you see the workflow and the commit. All statements are on the [attestations page](https://github.com/SMB-M87/Kinetra-Lab/attestations). The oldest zips have none, because they were built before this existed.

The check is for you. Windows does not know about it and still shows its warning.

## What the zip contains

```text
Kinetra-Lab-windows-x64/
├── kinetra.exe            # the launcher, which starts every lab
├── SDL2.dll               # window, keyboard and sound
├── i4sim-blueprints/      # the factory floors that i4sim and Evo read
├── licenses/              # Kinetra-Lab, Kinetra, SDL2, nlohmann_json
└── README.txt             # how to start, and the commit it was built from
```

[Building the zip](Tools-release-zip) explains how it is made, and how the project avoids building it for a change that cannot matter.

## The web page

[smb-m87.github.io/Kinetra-Lab](https://smb-m87.github.io/Kinetra-Lab/) is the same launcher in a browser tab, on a computer, a tablet or a phone. It shows the newest merge of `main`, not the newest version, and says so in a corner.

[The web page](Tools-release-web) tells what you can do there, how it works without a network, and how it is switched on.

## Versions

A version is a tag with a release: the zip, the web page, a text on what is new and a discussion. Its videos wait in a draft until the user posts them. [What a version publishes](Tools-release-versions) lists every part and how to repair one. When and how a version is made is on [the releases page](Releases#the-version-process).

## Release notes

Under the text of a version you find all pull requests since the last one, in groups such as *New in the labs* and *Fixes*. The groups come from labels that a workflow gives by itself. [How the list is made](Tools-release-versions#the-list-of-pull-requests).

## Previews

A version whose last number is not 0, such as `v0.2.1`, is a preview: the newest state for whoever is curious, without a video. It never becomes the *latest* version that the README links to. [What a preview gets](Tools-release-versions#what-a-preview-gets).

## Build the zip locally

You need the MinGW-w64 cross compiler ([how to install it](Shared-windows#quick-start-from-wsl)):

```sh
cmake --preset windows
cmake --build --preset windows --target kinetra kinetra_demo kinetra_dotio kinetra_i4sim kinetra_evo kinetra_reversi kinetra_skatepark
tools/release/package_windows.sh build-windows dist/Kinetra-Lab-windows-x64.zip
```

## Build the web page locally

You need Emscripten, in the version that CI uses (`EMSDK_VERSION` in [ci.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/ci.yml)):

```sh
source <emsdk>/emsdk_env.sh
cmake --preset web
cmake --build --preset web
tools/release/package_web.sh build-web dist/web
python3 -m http.server -d dist/web    # then open http://localhost:8000/
```

Opening the file directly does not work: a browser loads WebAssembly only from a server.
