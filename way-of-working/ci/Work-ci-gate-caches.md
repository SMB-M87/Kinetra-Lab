# CI's compiler caches and pinned versions

Each of [CI's jobs](Work-ci-jobs) starts on an empty machine. This page tells how a run reuses what an earlier one compiled, how large such a cache must be and when it is stored, and which tools have a fixed version.

[CI's jobs](Work-ci-jobs) · [What a pull request in Lab must pass](Work-ci-gate) · [Documentation index](Home)

## Caches

Compiling everything takes long, so a program called ccache keeps what was compiled before. Every run may use the cache of `main`, and each run on `main` stores a new one. A pull request stores one only when it had to compile at least a tenth of the files anew, for instance after a change to a header that many files use. Its next push then finds that work done. In other cases a copy would gain little, and GitHub has only 10 GB: too many copies push out the cache of `main` that everybody uses.

Jobs that build the same thing share one cache, and only the first of them stores it: the parts of the [Linux build and of the sanitizers](Work-ci-jobs#linux), and those of each [Windows compiler](Work-ci-jobs#windows).

A job that reaches its time limit is cancelled, and a cancelled job skips the steps that are left. The sanitizers come closest to their limit, so they store their cache between the build and the tests: when the tests run out of time, a second try still finds everything compiled. The other Linux jobs and Windows store theirs at the end, and lose it when they are cancelled.

`CCACHE_MAXSIZE` limits each cache. One that is smaller than the build throws files away before the next run can use them, and much of the project is then compiled again every time. A run also stores its new files beside the old ones, so the limit needs room above one full build. A full build of the sanitizers is about 525 MB and may hold 950 MB; one of coverage is about 330 MB and may hold 600 MB. Both leave room for the new files of several merges. Together the limits must let the caches of three runs of `main` fit in GitHub's 10 GB, which `tools/ci/tests` checks. The full builds on Linux and Windows may hold 250 MB, the others 100 MB.

## Pinned versions

Tools that judge the code have a fixed version, so that a run today and one tomorrow say the same:

| Setting in `ci.yml` | Fixes | Change it together with |
| --- | --- | --- |
| `CLANG_FORMAT_VERSION` | The formatter | Kinetra's `ci.yml`, and `clang_format_version` in Kinetra's `tools/cloud_setup.sh` |
| `GCOVR_VERSION` | The [coverage report](Tools-coverage) | |
| `EMSDK_VERSION` | The compiler for the [web page](Tools-release-web) | `release.yml`, and Kinetra's `ci.yml` |

Lab's own `tools/cloud_setup.sh` reads the formatter's version from the line in `ci.yml`. Leave that line's form as it is, with its two spaces in front.
