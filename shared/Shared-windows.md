# Windows

How Kinetra-Lab builds and runs as native Windows executables: cross-compiled from Linux (WSL) with MinGW-w64, or built on Windows itself in an MSYS2 shell. Graphics in WSL pass through WSLg: Mesa's `d3d12` driver renders, and the frame then goes through the WSLg compositor (RDP) to the Windows desktop. A native executable skips both.

## Table of contents

- [Overview](#overview)
- [Quick start from WSL](#quick-start-from-wsl)
- [Building on Windows](#building-on-windows)
- [How it works](#how-it-works)
- [Tests](#tests)
- [Continuous integration](#continuous-integration)
- [Limits](#limits)
- [How to change it](#how-to-change-it)

[Documentation index](Home) · [Project overview](Project-overview) · [System architecture](Shared-architecture)

## Overview

```mermaid
flowchart LR
    Src["Lab and Kinetra sources (WSL)"] -->|"cmake --preset windows"| Tool["MinGW-w64 GCC, toolchain file"]
    Deps["Pinned SDL2 MinGW and nlohmann_json releases"] -->|FetchContent| Tool
    Tool --> Out["build-windows/: *.exe, SDL2.dll, i4sim-blueprints/"]
    Out -->|"WSL interop or Explorer"| Win["Windows process, native OpenGL driver"]
```

*Takeaway:* the source and the build stay in WSL; only the output runs on Windows.

## Quick start from WSL

Requires the Linux prerequisites from the [README](Project-overview#quick-start) plus the cross compiler. On Ubuntu 24.04, install the POSIX MinGW-w64 compiler used by the release workflow.

```sh
sudo apt install g++-mingw-w64-x86-64-posix
```

On Arch Linux, install `mingw-w64-gcc`.

Build and test (the first configure downloads SDL2 and nlohmann_json once per build directory):

```sh
cmake --workflow --preset windows
```

`tools/build.sh` also builds `build-windows/` whenever `x86_64-w64-mingw32-g++`, Ninja and ccache are on `PATH`, after the Linux builds. It only builds; run the Windows tests with `ctest --preset windows`.

Run from WSL; interop starts the `.exe` as a Windows process:

```sh
./build-windows/kinetra.exe
./build-windows/kinetra.exe --variant i4sim
```

From Windows, open `\\wsl.localhost\<distribution>\<path to Kinetra-Lab>\build-windows\kinetra.exe` in Explorer. To run without WSL, copy the executable together with `SDL2.dll` and `i4sim-blueprints/`; nothing else is needed. The [release workflow](Tools-release) publishes exactly that set as a ready-to-run zip.

## Building on Windows

There are two ways to build from a Windows desktop. Both produce the same kind of executables.

| Way | Needs | Output |
| --- | --- | --- |
| Start the WSL cross build from PowerShell | A WSL distribution set up as in [Quick start from WSL](#quick-start-from-wsl) | `build-windows/` inside WSL |
| Build natively in MSYS2 | MSYS2 only, no WSL | `build-windows-native/` in the Windows clone |

**From PowerShell through WSL.** Run the cross build without opening a WSL shell, then start the result through the `\\wsl.localhost` share:

```powershell
wsl --cd <path to Kinetra-Lab in WSL> cmake --workflow --preset windows
```

**Natively in MSYS2.** This is what the [Windows CI job](#continuous-integration) does. Install [MSYS2](https://www.msys2.org), open the **MSYS2 UCRT64** shell (GCC; CI also builds in **CLANG64**, with Clang, where every package's prefix is `mingw-w64-clang-x86_64-` and `CC=clang CXX=clang++` is set before the first configure), and install the same packages as CI:

```sh
pacman -S --needed git mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-nlohmann-json mingw-w64-ucrt-x86_64-zlib
```

Keep the committed line endings, then clone with the engine submodule (over HTTPS, no SSH key needed):

```sh
git config --global core.autocrlf false
git clone --recurse-submodules https://github.com/SMB-M87/Kinetra-Lab.git
cd Kinetra-Lab
```

Build and test with the `windows-native` workflow. It uses the `ci` settings: Release, engine and Lab warnings as errors.

```sh
cmake --workflow --preset windows-native
```

The `windows-native` test preset runs every test, the graphics tests and the smoke runs included (label `graphics`), in real windows against the desktop's OpenGL driver. On a machine without OpenGL 3.3, such as CI's runner, install the environment's `mesa` package and copy its `opengl32.dll` into `build-windows-native/` before the build, as CI does; the preset selects Mesa's software rasterizer (`GALLIUM_DRIVER=llvmpipe`).

Start the launcher with `./build-windows-native/kinetra.exe`. MSYS2's SDL2 is a shared library and the GCC runtime is not linked statically in this build, so an executable started outside the UCRT64 shell needs `C:\msys64\ucrt64\bin` on `PATH`. For an executable that runs anywhere with only `SDL2.dll` beside it, use the cross build.

## How it works

| Piece | Where | What it does |
| --- | --- | --- |
| Toolchain file | [cmake/toolchains/x86_64-w64-mingw32.cmake](https://github.com/SMB-M87/Kinetra-Lab/blob/main/cmake/toolchains/x86_64-w64-mingw32.cmake) | Selects `x86_64-w64-mingw32-gcc/g++`, searches libraries and packages only in the MinGW sysroot, and links the GCC runtime statically (`-static`) |
| Dependencies | [cmake/WindowsDependencies.cmake](https://github.com/SMB-M87/Kinetra-Lab/blob/main/cmake/WindowsDependencies.cmake), included from the root [CMakeLists.txt](https://github.com/SMB-M87/Kinetra-Lab/blob/main/CMakeLists.txt) only when cross-compiling for Windows | Downloads SDL2-devel 2.32.10 (MinGW) and nlohmann_json 3.12.0, each pinned by SHA-256; copies `SDL2.dll` next to the executables |
| Presets | [CMakePresets.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/CMakePresets.json) | `windows`: cross build in `build-windows/`. `windows-native`: the `ci` settings for a native MSYS2 shell |
| Executable path | `default_blueprint_directory()` in [blueprint.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/src/blueprint/blueprint.cpp) | Finds `i4sim-blueprints/` beside the executable through `/proc/self/exe` on Linux and `GetModuleFileNameW` on Windows |

Two details of the dependency module that are easy to break:

- The SDL2 MinGW archive exports only `include/SDL2`, while Kinetra includes `<SDL2/SDL.h>`. The module adds the parent include directory to `SDL2::SDL2` before Kinetra's own `find_package(SDL2)` reuses the target.
- The host's nlohmann_json package cannot be reused: its target adds `/usr/include`, and the Linux C headers there then shadow MinGW's. The module fetches the release instead and overrides `find_package(nlohmann_json)`.

Each executable imports only `SDL2.dll` and the Windows Universal C Runtime, which is part of Windows 10 and later.

The five application executables (`kinetra`, `kinetra_demo`, `kinetra_dotio`, `kinetra_i4sim`, `kinetra_evo`) embed the Kinetra icon through Kinetra's `kinetra_executable_icon(<target>)` ([runtime guide](https://github.com/SMB-M87/Kinetra/wiki/Engine-runtime-lifecycle)), so Explorer and shortcuts show it. Every window also sets it at run time.

## Tests

`cmake --workflow --preset windows` (or `ctest --preset windows` after a build) runs every test through WSL interop on Windows, the graphics tests included: they open their windows on the Windows desktop with the real GPU driver.

No case is excluded on Windows: every golden, characterization and pressure case, Demo's crowd lines, i4sim's RVO profile and Dotio's fingerprint included, runs with the value Linux records. CI's Windows job runs them in the native build, with GCC and libstdc++ and with Clang and libc++; the cross build's `windows` preset excludes none either, and CI does not run it.

Their recorded summaries hash exact floating-point trajectories, and the math functions of Windows' C runtime round differently in the last bit from glibc's: `sinf`, `cosf`, `expf`, `powf`, `atan2f` and `asinf`, and the double `hypot`. Lab's simulation logic therefore takes `sin`, `cos`, `exp`, `atan2` and `asin` from Kinetra's `math.h`, which round the same on every C library in practice, and no length from `hypot`. The C++ standard library differs too: `std::shuffle` and the standard distributions may use the generator as each library likes, and libc++ shuffled Dotio's maze otherwise than libstdc++ (CI's CLANG64 entry, 2026-11-30). Seeded code draws through Kinetra's [random.h](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/simulation/random.h), Dotio's maze too: `shuffle_four()` shuffles its directions with `kinetra::uniform_index` (until 2026-12-02 it wrote out libstdc++'s order). Which function moved which case was measured in CI's Windows job on 2026-11-30 ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-golden-tests-on-windows#problem)); `atan2` and `asin` came first, for Linux beyond Arch ([design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-22-linux-beyond-arch#problem)).

## Continuous integration

The `windows` job in [ci.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/ci.yml) runs on `windows-latest` with MSYS2, in two entries: UCRT64 (GCC, libstdc++) and CLANG64 (Clang, libc++). Every run that builds runs both, pull requests included (#1000); the required `checks` status needs both. Each installs its environment's compiler, CMake, Ninja, ccache, SDL2 (`sdl2-compat` over SDL3), nlohmann_json, zlib and Mesa, restores its compiler cache from the newest one of `main` ([how](https://github.com/SMB-M87/Kinetra/wiki/Tools-testing#continuous-integration)), copies Mesa's `opengl32.dll` beside the executables, where Windows loads it before its own, and runs `cmake --workflow --preset windows-native`. That builds everything with the `ci` settings (engine and Lab warnings as errors) and runs the tests, four at a time, the graphics tests and the smoke runs of every executable on Mesa's software OpenGL in real windows; a pull request leaves out the tests labelled `soak` or `slow`, which a push to `main` and a manual run add (`ctest --preset windows-native-slow`). Two tests are Linux-only by design: `kinetra_verify_impact` (the verification tool runs on Linux) and `kinetra_i4sim_benchmark_unicode_log_names` (UTF-8 arguments, `UNIX` only). The cross build itself is not run in CI; the release workflow builds it.

**Why both entries on every pull request.** UCRT64 is GCC with libstdc++ on Windows, CLANG64 Clang with libc++; each finds breaks the other does not. MSYS2 is a rolling distribution and the job installs with `update: true`, so a new compiler arrives on its own day: with both entries in the gate it shows in the next pull request, whatever that pull request changes (`cmake/toolchains/`, a source file or a recording), not as a break of `main` that nobody made. From 2026-12-12 to 2026-12-18 a pull request ran CLANG64 alone (#882), and `main` was red on UCRT64 for 18 runs in a row while 17 pull requests merged (#1000). A break of `main` that still happens opens the issue "CI red on main", which the next pull request repairs ([watch](Tools-ci)). The setup of MSYS2 is tried twice, because its mirrors stall now and then. The reasons behind the job's other settings, and those of every other workflow, are in [Continuous integration](Work-ci-jobs#windows).

## Limits

- **Frame rate.** The Windows build presents with VSync, so it runs at the monitor's refresh rate. WSLg does not apply VSync, which makes a frame count look higher there even though the compositor shows fewer frames. Simulation rates (i4sim UPS) do not depend on either.
- **Smooth motion.** In WSLg, motion can stutter on screen while the Windows build of the same commit runs smoothly: the frames pass XWayland, WSLg's compositor and RDP, each with its own clock. The measurements, the cause and the options are in [frame pacing in WSLg](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-20-wslg-frame-pacing); the choice is still open.
- **Console window.** The executables use the console subsystem, so starting one from Explorer also opens a console. It shows the messages the applications print (seed, errors).
- **Warnings.** Windows is LLP64 (`long` is 32-bit), so `-Wconversion` can report conversions there that Linux does not. Lab and the engine have none on either platform, and both CI entries treat them as errors, as on Linux.
- **Not covered.** MSVC and clang-cl builds are not supported: the warning flags are those of GCC and Clang, and the cross build's `-static` is GCC's.

## How to change it

- **Update SDL2 or nlohmann_json:** change the version and SHA-256 in [WindowsDependencies.cmake](https://github.com/SMB-M87/Kinetra-Lab/blob/main/cmake/WindowsDependencies.cmake) (SDL2) or [FetchJson.cmake](https://github.com/SMB-M87/Kinetra-Lab/blob/main/cmake/FetchJson.cmake) (nlohmann_json, shared with the web build). The SDL2 digest is shown with the release asset on GitHub; nlohmann_json publishes none, so compute it with `sha256sum` from the downloaded `json.tar.xz`. Delete `build-windows/` and run the `windows` workflow.
- **Use a local SDL2 copy:** configure with `-DSDL2_DIR=<SDL2-devel-mingw>/cmake`; the download is then skipped.
- **Add platform-specific code:** keep it behind `#ifdef _WIN32` in a source file, as in `blueprint.cpp`, so headers and logic stay platform-neutral.
- **A golden case starts to differ on Windows:** first check whether the change is a real behavior change on Linux too. If it is a last-bit floating-point difference, find the C-library function behind it: a `std::sin`, `std::cos`, `std::exp`, `std::atan2` or `std::asin` on floats that bypasses Kinetra's, a `std::hypot`, or another function such as `powf`. The [measurement of 2026-11-30](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-golden-tests-on-windows#how-it-was-measured) shows how to find which. Prefer a function that rounds the same everywhere; exclude the case in both Windows test presets only as a last resort, and list it here with its values.
