# Kinetra-Lab on Windows

Kinetra-Lab runs as a normal Windows program. You can make it on a Linux system inside Windows (WSL) or on Windows itself. This page has both ways, and tells what to expect of the result. If you only want to play, download the ready-made zip from the [releases page](https://github.com/SMB-M87/Kinetra-Lab/releases) instead.

## Table of contents

- [Overview](#overview)
- [Quick start from WSL](#quick-start-from-wsl)
- [Building on Windows](#building-on-windows)
- [Tests](#tests)
- [Continuous integration](#continuous-integration)
- [Limits](#limits)

[Documentation index](Home) · [Project overview](Project-overview) · [System architecture](Shared-architecture)

Subpages: [Keeping the Windows build working](Shared-windows-maintaining)

## Overview

If you work in WSL, the Linux build already opens a window on your Windows desktop. So why a Windows build? Because the picture then takes a detour: it is drawn in Linux and sent to the desktop through a second display system and a remote-desktop connection. A Windows program skips all of that and talks to the graphics driver directly.

```mermaid
flowchart LR
    Src["The sources, in WSL"] -->|"cmake --preset windows"| Tool["A compiler that<br/>makes Windows programs"]
    Deps["SDL2 and a JSON library,<br/>downloaded once"] --> Tool
    Tool --> Out["build-windows/"]
    Out -->|started from WSL<br/>or Explorer| Win["A Windows program with<br/>the real graphics driver"]
```

*Takeaway:* source and build stay in WSL; only the result runs on Windows.

## Quick start from WSL

You need what the [quick start](Project-overview#quick-start) lists, and a compiler that produces Windows programs. On Ubuntu 24.04:

```sh
sudo apt install g++-mingw-w64-x86-64-posix
```

On Arch Linux the package is `mingw-w64-gcc`. Then build and test. The first time this downloads SDL2 and the JSON library:

```sh
cmake --workflow --preset windows
```

Start it from WSL as if it were a Linux program:

```sh
./build-windows/kinetra.exe
./build-windows/kinetra.exe --variant i4sim
```

Or open `\\wsl.localhost\<distribution>\<path to Kinetra-Lab>\build-windows\kinetra.exe` in Explorer. To take it to a computer without WSL, copy the program with `SDL2.dll` and the folder `i4sim-blueprints/`. Nothing else is needed, and the [release zip](Tools-release) holds exactly that.

`tools/build.sh` makes the Windows build along with the Linux ones when it finds the compiler `x86_64-w64-mingw32-g++`, Ninja and ccache. It does not test it; `ctest --preset windows` does.

## Building on Windows

**Through WSL, from PowerShell.** The same build as above, without opening a Linux shell:

```powershell
wsl --cd <path to Kinetra-Lab in WSL> cmake --workflow --preset windows
```

**Without WSL, in MSYS2.** MSYS2 is a set of Linux-like tools for Windows, and it is what CI uses. Install [MSYS2](https://www.msys2.org), open its **UCRT64** shell and install the packages:

```sh
pacman -S --needed git mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-nlohmann-json mingw-w64-ucrt-x86_64-zlib
```

Tell Git to leave line ends alone, which the tests depend on, and get the source with the engine in it:

```sh
git config --global core.autocrlf false
git clone --recurse-submodules https://github.com/SMB-M87/Kinetra-Lab.git
cd Kinetra-Lab
cmake --workflow --preset windows-native
./build-windows-native/kinetra.exe
```

This build uses the libraries of MSYS2, so outside its shell it needs `C:\msys64\ucrt64\bin` on `PATH`. For a program that runs anywhere, use the build from WSL.

To use Clang, as CI also does, open the **CLANG64** shell instead. Its packages begin with `mingw-w64-clang-x86_64-`, and you set `CC=clang CXX=clang++` before the first configure.

On a machine without OpenGL 3.3, install the shell's `mesa` package and copy its `opengl32.dll` into `build-windows-native/` before you build. The graphics tests then draw in software.

## Tests

All tests run on Windows, with the same recorded results as on Linux; none is left out. `cmake --workflow --preset windows` starts them from WSL, `windows-native` in MSYS2. The ones that draw open real windows on your desktop.

That the results are the same to the last bit does not come by itself. The mathematics of Windows rounds differently from that of Linux, so the labs use Kinetra's own ([determinism](Labs#determinism)). [Keeping the Windows build working](Shared-windows-maintaining#when-a-recorded-result-differs) tells what to do when one differs after all.

## Continuous integration

Every pull request that builds something is built and tested on Windows twice, with GCC and with Clang, and both must pass. Two tests run on Linux only: the one of the tool that picks checks, and one about log names with special letters. The build from WSL is not tested in CI; the release workflow makes it for the zip. Why there are two, and how the job is set up, is in [keeping the Windows build working](Shared-windows-maintaining#the-two-compilers-in-ci).

## Limits

- **Frames per second look lower than under WSL.** The Windows build waits for the screen, so it shows as many frames as your monitor does. Under WSL that waiting does not happen, and the counter shows more frames than ever reach your eyes. How fast the simulation runs depends on neither.
- **Under WSL motion can stutter** while the Windows build of the same source runs smoothly, because the frames pass several systems that each keep their own time. The [measurements and options](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-20-wslg-frame-pacing) are written down; which option to take is still open.
- **A black text window opens too** when you start a program from Explorer. It shows what the program prints, such as the seed.
- **Other compilers are not supported:** no MSVC and no clang-cl.
