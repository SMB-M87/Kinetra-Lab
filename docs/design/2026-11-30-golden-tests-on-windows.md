# Golden tests on Windows

Status: draft · Branch: `ccr-d79fb786-lok928` · Related: [roadmap item *Golden tests on Windows*](../roadmap.md#now), [Windows tests](../windows.md#tests), [Linux beyond Arch](2026-11-22-linux-beyond-arch.md#open-points), [`kinetra::atan2` and `kinetra::asin`](../../external/Kinetra/include/kinetra/simulation/math.h)

Five recorded cases, four of Demo's crowd and i4sim's RVO profile, are excluded on Windows because a float function of the C runtime rounds differently there than on glibc. This change finds the function by measurement, on Linux and in the Windows job of CI, and then makes the five cases run on Windows with the value Linux records.

## Table of contents

- [Problem](#problem)
- [Goals and non-goals](#goals-and-non-goals)
- [Decisions](#decisions)
- [Design](#design)
- [Affected areas](#affected-areas)
- [Test plan](#test-plan)
- [Review](#review)
- [Verification](#verification)
- [Pull request](#pull-request)
- [Open points](#open-points)

[Directory guide](README.md) · [Project overview](../../README.md) · [Documentation index](../README.md)

## Problem

The `windows` and `windows-native` test presets exclude the four cases of `kinetra_demo_crowd_characterization` and `kinetra_i4sim_golden:the experimental RVO profile reproduces its recorded summary` ([CMakePresets.json](../../CMakePresets.json)). Their summaries hash exact float trajectories, and since `kinetra::atan2` and `kinetra::asin` the five still differ on Windows while every other recorded case agrees ([Windows tests](../windows.md#tests)). The suspects were `sinf`, `cosf`, `expf`, `powf` and `hypot`, the float functions of the C library that the two suites still import; nobody had measured which.

**What the suites import.** `nm -D --undefined-only` on the Linux binaries: the Demo suite takes `sinf`, `cosf` (joined by GCC into glibc's `sincosf`), `powf`, `fmodf`, `remainderf`, `roundf`, `llround`, `sqrtf` and the doubles `atan2` and `hypot`; i4sim's golden suite the same without `powf` and `fmodf`, plus `expf` and `asin`. `hypot` is the one call in `avoid_collisions` (`external/Kinetra/src/simulation/avoidance.cpp`), which only the five cases reach.

**What each function changes on Linux.** A shim linked with `-Wl,--wrap` replaces one function at a time by a version that rounds the same everywhere: the float functions by the double function rounded once, `hypot` by glibc's own arithmetic written out. Run on Ubuntu 24.04 (glibc 2.39), over the five cases, i4sim's other golden and pressure cases and Dotio's fingerprint:

| Replaced | Cases that leave their recorded value |
| --- | --- |
| `sinf`, or `cosf`, or both | the four Demo cases and i4sim's RVO case (`sinf` alone: the streamed route case stays) |
| `expf` | i4sim's RVO case |
| `powf`, `hypot`, the double `atan2` or `asin` | none |

With `sinf` and `cosf` both replaced, the two Demo route cases give on Linux exactly the values the Windows job printed on 2026-11-22: `trajectory=0a7aac9c2cebb83a` and `avoidance_limited=2765 trajectory=2a8136005183850f`. So on those two cases Windows' `sinf` and `cosf` return the correctly rounded float where glibc's do not: glibc 2.39's `sinf` differs from the double `sin` rounded once on 0.88% of the floats between 2^-12 and 16, its `cosf` on 0.45%. The two steering cases and the RVO case give other values than Windows did, so something else differs too. The Windows measurement decides what.

## Goals and non-goals

- Know, by measurement in CI's Windows job, which C-library functions return other values there than on glibc for the inputs the simulation uses.
- The five cases run on Windows and on Linux with one recorded value each, and the Windows presets exclude no case.
- Not a goal: bitwise equality on other compilers or processors (MSVC, ARM), which nothing tests.

## Decisions

| Decision | Choice | Why |
| --- | --- | --- |
| Where the measurement runs | In the pull request's own Windows job, as a temporary step that a later commit removes | CI is the only Windows this work can reach, and it runs on pull requests only |

## Design

To follow from the measurement.

## Affected areas

To follow.

## Test plan

To follow.

## Review

## Verification

## Pull request

## Open points
