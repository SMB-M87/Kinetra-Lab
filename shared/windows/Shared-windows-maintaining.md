# Keeping the Windows build working

The Windows build breaks in its own ways: a library that cannot be found, a number that is rounded differently, a compiler that was updated overnight. This page is for whoever has to repair that. It explains how the build is put together and what to do when a result differs from the one on Linux.

## Table of contents

- [How it works](#how-it-works)
- [Two things that break easily](#two-things-that-break-easily)
- [When a recorded result differs](#when-a-recorded-result-differs)
- [The two compilers in CI](#the-two-compilers-in-ci)
- [How to change it](#how-to-change-it)

[Windows](Shared-windows) · [Documentation index](Home)

## How it works

Building on Linux for Windows is called *cross-compiling*. Three files arrange it:

- The [toolchain file](https://github.com/SMB-M87/Kinetra-Lab/blob/main/cmake/toolchains/x86_64-w64-mingw32.cmake) picks the compiler, makes it look for libraries only among those for Windows, and puts the compiler's own library inside each program, so that nobody has to install it.
- [WindowsDependencies.cmake](https://github.com/SMB-M87/Kinetra-Lab/blob/main/cmake/WindowsDependencies.cmake) downloads SDL2 2.32.10 and nlohmann_json 3.12.0. Each is checked against a fixed SHA-256 sum. It also puts `SDL2.dll` beside the programs. It is used only when cross-compiling.
- [CMakePresets.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/CMakePresets.json) holds `windows` for the cross build in `build-windows/`, and `windows-native` for MSYS2, with the strict settings of CI.

A program made this way needs only `SDL2.dll` and what Windows 10 and later have on board.

A few things are arranged for Windows in the code. The launcher and the labs' programs carry the Kinetra icon (`kinetra_executable_icon(<target>)`), so Explorer shows it. i4sim finds its blueprints in the folder beside the program, which each system asks for in another way (`default_blueprint_directory()`). And [paths in any alphabet](Shared-saved-data-moving#names-in-any-alphabet) work.

## Two things that break easily

- **SDL2's folder.** The package for MinGW offers only `include/SDL2`, while Kinetra includes `<SDL2/SDL.h>`. The module adds the folder above it, and must do so before Kinetra looks for SDL2 itself.
- **The JSON library of your Linux system.** It is tempting to use it, since it is only headers. But it brings `/usr/include` along, and the Linux headers there then hide those for Windows. So the module downloads the library and overrides `find_package(nlohmann_json)`.

## When a recorded result differs

The recorded tests compare one number that sums up exact paths of moving bodies. A difference in the last bit of a single sine is enough to change it. These functions round differently on Windows: `sinf`, `cosf`, `expf`, `powf`, `atan2f`, `asinf`, and `hypot` for doubles. Shuffling and random distributions of the standard library also differ between compilers.

That is why the labs take their mathematics and their chance from Kinetra. If a test fails on Windows only:

1. Look whether the change alters behavior on Linux too. Then it is no Windows problem.
2. Otherwise look for a function from the standard library in the code that computes: `std::sin`, `std::cos`, `std::exp`, `std::atan2` or `std::asin` on floats, a `std::hypot`, a `powf`, or a `std::shuffle`. The [measurement](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-golden-tests-on-windows#how-it-was-measured) shows how to find which one it is.
3. Replace it with one that rounds the same everywhere.
4. Only as a last resort, leave the case out in both Windows test presets, and list it on this page with its values. The list is empty now.

## The two compilers in CI

The `windows` job of [ci.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/ci.yml) builds in two environments of MSYS2: UCRT64, which is GCC with its library, and CLANG64, which is Clang with another. Each finds faults the other does not. Each runs as [three jobs with a third of the tests](Work-ci-jobs#windows).

Both run on every pull request, and that costs time on purpose. MSYS2 installs whatever compiler is newest that day. A new one can thus break the build although nobody changed anything. With both in the gate this shows in the next pull request, whatever that is about. When a pull request ran only one of them, `main` stayed broken for the other during 18 runs in a row while 17 pull requests were merged.

If `main` does break, an issue "CI red on main" opens by itself, and the next pull request repairs it ([the watch](Tools-ci)).

The job draws in software: Mesa's `opengl32.dll` is copied beside the programs, where Windows looks before it takes its own. A pull request leaves out the tests labelled `soak` and `slow`; a push to `main` adds them (`ctest --preset windows-native-slow`). The setup of MSYS2 is tried twice, since its servers stall now and then. More about this job, and all others, is in [continuous integration](Work-ci).

## How to change it

- **A newer SDL2 or JSON library.** Change version and sum in [WindowsDependencies.cmake](https://github.com/SMB-M87/Kinetra-Lab/blob/main/cmake/WindowsDependencies.cmake) for SDL2, or in [FetchJson.cmake](https://github.com/SMB-M87/Kinetra-Lab/blob/main/cmake/FetchJson.cmake) for JSON, which the web build uses too. GitHub shows the sum of SDL2 beside the download. For JSON you compute it with `sha256sum` from `json.tar.xz`. Then delete `build-windows/` and run the `windows` workflow.
- **Your own copy of SDL2.** Configure with `-DSDL2_DIR=<SDL2-devel-mingw>/cmake` and nothing is downloaded.
- **Code for one system only.** Keep it behind `#ifdef _WIN32` in a source file, never in a header or in a lab's rules.
- **Warnings about conversions.** On Windows a `long` is 32 bits, so `-Wconversion` can complain there about code that is fine on Linux. Both builds must stay free of warnings.
