# How CI divides its tests over machines

Some of [CI's jobs](Work-ci-jobs) have more tests than one machine finishes in good time. This page tells how they are divided, how to add a machine, and what to do with a very long test.

[CI's jobs](Work-ci-jobs) · [Documentation index](Home)

## Every machine takes its share

The tests already keep all four cores of a machine busy, so only more machines make them finish sooner. That is why the build, the sanitizers and [Windows](Work-ci-jobs#windows) divide them. They go by their place in CTest's list: with five entries each takes every fifth test, and each starts one place later (`ctest -I 1,,5`, `-I 2,,5` and so on). A division by label would leave one part nearly as long as the whole, because the few labels for long tests hold most of the time. By place, a new test falls into a part by itself. A test that prepares files for another may run in more than one.

## Adding an entry

More entries help less each time: every one builds everything again, and one long test is never divided. To add an entry, change the matrix, the step's condition and the stride together, and keep the new entry from storing the [shared cache](Work-ci-gate#caches-and-pinned-versions); `tools/ci/tests` fails when a test would be lost or run twice.

## A very long test starts first

A very long test should start first in its part, because one that starts last makes the part longer by its whole length. `kinetra_lab_start_first("<prefix>:<case>")` in the lab's `CMakeLists.txt`, below the suite, does that: it gives the test a CTest cost above every time limit. It works only for a case of a `kinetra_add_doctest` suite, and `tools/ci/tests` refuses any other name.
