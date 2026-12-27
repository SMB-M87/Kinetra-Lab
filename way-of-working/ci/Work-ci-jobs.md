# How CI builds and tests Kinetra-Lab

If a change can break something, CI builds and tests the project on Linux, on Windows and for the browser. After the merge, slower checks follow on the main branch. This page tells what each job proves and which traps it avoids. Read it before you change one: many of its odd lines are there because of a fault that somebody ran into.

## Table of contents

- [Which job runs when](#which-job-runs-when)
- [linux](#linux)
- [Installing Ubuntu's packages](#installing-ubuntus-packages)
- [windows](#windows)
- [web](#web)
- [bench](#bench)
- [When a test fails](#when-a-test-fails)
- [Small traps](#small-traps)

[Continuous integration](Work-ci) · [Documentation index](Home)

## Which job runs when

| Job | Pull request | `main`, or started by hand |
| --- | --- | --- |
| `linux`: build, headless, clang-tidy | Yes | Yes |
| `linux`: sanitizers, fuzz, coverage | No | Yes |
| `windows`: two compilers | Yes | Yes |
| `web` | Yes | Yes |
| `bench` | No | Yes |
| The soak and slow tests | No | Yes, in `linux` and `windows` |

The shared branch of a [merge train](Work-ci-gate#a-step-of-a-merge-train) gets the left column after every step. That column keeps the wait short. What only `main` runs can still fail after a merge; the [watch](Tools-ci) then opens an issue.

All parts of a job run side by side, and one that fails does not stop the others. The second may show another fault, and then you repair both at once.

## linux

Six parts, on Ubuntu 24.04 with the compiler that comes with it. Each has its own machine; the build has two, and the sanitizers have four:

- **build** builds everything and runs the tests. The entries `build-1` and `build-2` each build all of it and run half of the tests. The labs draw with software, so no graphics card is needed. The first also checks the formatting, and that tests get their keys and clicks from a [made-up input](https://github.com/SMB-M87/Kinetra/wiki/Tools-testing#rules-for-tests) and never from the real machine. At the end each checks for its own half that [no quick test has become slow](Work-agent-guide-verification-quick#the-check-in-ci).
- **headless** builds the logic without a window and runs its tests.
- **clang-tidy** looks for likely mistakes in the C++ files that changed ([clang-tidy](Tools-tidy)).
- **sanitizers** runs the tests in a build that watches every access to memory and every index into a standard container. The second check is needed because a write past the end of an array can land in the next member of the same object, which is valid memory. Both find faults that otherwise may do no visible harm for a long time. The entries `sanitizers-1` to `sanitizers-4` each build everything and run a quarter of the tests. The fourth is not on `main` yet but on the branch [`integration/262-skatepark-riders`](https://github.com/SMB-M87/Kinetra-Lab/tree/integration/262-skatepark-riders), a [merge train](Work-ci-gate#a-step-of-a-merge-train); until that merges, `main` divides these tests over three.
- **fuzz** feeds i4sim's readers of factory floors with damaged files for 20 seconds. They may refuse such a file, but not crash.
- **coverage** measures which lines the tests run ([coverage report](Tools-coverage)).

The tests already keep all four cores of a machine busy, so only more machines make them finish sooner. That is why the build, the sanitizers and [Windows](#windows) divide them. They go by their place in CTest's list: with four entries each takes every fourth test, and each starts one place later (`ctest -I 1,,4`, `-I 2,,4` and so on). A division by label would leave one part nearly as long as the whole, because the few labels for long tests hold most of the time. By place, a new test falls into a part by itself. A test that prepares files for another may run in more than one.

More entries help less each time: every one builds everything again, and one long test is never divided. To add an entry, change the matrix, the step's condition and the stride together, and keep the new entry from storing the [shared cache](Work-ci-gate#caches-and-pinned-versions); `tools/ci/tests` fails when a test would be lost or run twice.

The *soak* tests play very long. They are left out under the sanitizers, where they would take most of an hour and reach no code that shorter tests miss. The soak and slow tests have test presets of their own, `ci-slow` here and `windows-native-slow` on Windows. These print everything a test writes, also when it passes, because some of these tests measure something, and a figure from a good run is what you compare a bad one with. The other presets show only the output of a test that fails. Tests with the label `release-shot` never run in CI at all: they check the [choice of a film scene](Tools-capture-releases-v0_3_0#why-a-shot-can-go-stale) and not the code.

## Installing Ubuntu's packages

A run starts on an empty machine and first installs its tools. That takes half a minute, unless the server is slow. Ubuntu's own server once was so slow that a step was still busy after an hour.

So the job uses the copy of that archive inside Azure, where GitHub's machines stand, and gives it 90 seconds. If that fails, it goes back to Ubuntu's own server. The step as a whole may take 15 minutes.

Three details matter here:

- **Only the downloading has a time limit.** An installation that is killed halfway can leave the machine half-configured.
- **A half-downloaded list of packages counts as a failure** (`Error-Mode=any`). By default the tool reports success, and the job would go on with an incomplete list.
- **The job checks that it really switched servers.** If a future image writes its addresses differently, the replacement would find nothing and quietly change nothing.

## windows

Two builds on Windows, and both are required. One uses GCC (`UCRT64`), the other Clang (`CLANG64`), each with its own standard library. Each finds faults that the other lets pass. Both run on three machines, and each of those builds everything and runs [a third of the tests](#linux). [Windows](Shared-windows#continuous-integration) tells more about the choice.

They run in MSYS2, which gives Windows the tools of Linux. MSYS2 always installs the newest compiler. A new one may therefore break a build that nobody touched, and that is meant to show in a pull request and not later. It also makes the [compiler cache](Work-ci-gate#caches-and-pinned-versions) useless until a run has stored a new one, so on such a day the Windows jobs take much longer.

Its servers stall now and then, so the installation is tried twice. The second try installs in *another folder*, because the first leaves a half-finished one behind and the setup refuses to install over it. Keep both steps the same apart from that folder.

Windows itself has no OpenGL 3.3 on these machines. The job therefore puts Mesa's software version beside the programs, where Windows looks first.

## web

Two jobs build the page with Emscripten. `web (site)` packs it as it will be published, and opens it in a real browser ([web page tests](Tools-web)). It also plays the stored weights of [Dotio's agent](Dotio-agent) and compares the outcome with a recorded table, because a browser must compute the same as a desktop. For the same reason it checks under node that a [stored Evo world](Evo-tests-storage#stop-store-go-on) goes on as in the native build.

`web (frame-time)` measures how long Evo takes per picture on a slowed processor. The figure is only recorded and cannot turn the job red. It has a job of its own because measuring is slow.

The same steps for the Emscripten compiler are in the release workflow. Keep the two alike.

## bench

Plays the standard experiment of each lab and hands one small file to the [experiment history](Tools-bench-history). It measures and does not judge: it is no part of `checks`, and `main` stays green when it fails (`continue-on-error`). A merge that only changes documentation skips it.

It reads the list of experiments from `charts.json`, the same file the page uses. So nothing can be measured without being drawn, or the other way around.

## When a test fails

A test that fails leaves its log, its random start and its last events in a folder. The `build` and `headless` parts and the Windows jobs keep that folder with the run, each under its own name `failure-evidence-…`. With the random start you can play the same thing on your own machine. [Troubleshooting](https://github.com/SMB-M87/Kinetra/wiki/Work-workbench) tells how to read such a log.

The folder has to be set before CMake runs for the first time, because the tests that start a whole program get it at that moment.

## Small traps

- **CMake reads the compiler only once per build folder.** The compiler and ccache are therefore set for the whole job, before the first configure.
- **ccache recognizes a compiler by its content.** A fresh installation can give the same compiler another date, and by date every file would be compiled again.
- **`sed -n 1p`, not `head -1`,** to show the first line of a version. `head` stops reading early, the program before it can then fail, and with it the step.
- **`fetch-depth: '0'` is a text, not a number.** GitHub takes the number 0 for "false" and falls back to 1, and clang-tidy then has no history to compare with.
- **Python for the checks comes from a separate environment that can also see Ubuntu's own packages.** Without the second half the checks do not find PyYAML.
- **Paths on Windows are written with forward slashes,** since ccache and the tests are ordinary Windows programs there.
