# Evo speed history

*Moved from [`docs/wiki/Evo-speed-history.md`](https://github.com/SMB-M87/Kinetra-Lab/blob/47b1e433d6290b00a6c14fe0bda5774594ca3cf5/docs/wiki/Evo-speed-history.md) at commit 47b1e43.*

The older speed measurements of the Evo lab, each as measured then. The latest, with how to measure again, is in [Evo's findings](https://github.com/SMB-M87/Kinetra-Lab/blob/47b1e433d6290b00a6c14fe0bda5774594ca3cf5/labs/evo/findings.md#speed). Moved out of the findings by [#842](https://github.com/SMB-M87/Kinetra-Lab/issues/842).

## Before and after the index of places (2026-12-09)

How fast a tick runs against the population, measured on 2026-12-09 with `kinetra_evo --speed-table` (seed 1, 20 simulated seconds per row, one thread of a cloud machine, Release build), before and after the index of places ([#649](https://github.com/SMB-M87/Kinetra-Lab/issues/649)). *x real time* is simulated seconds per second of wall time; the before column ran 10 simulated seconds per row.

| World | Creatures | Before: x real time | After: ticks/s | After: ms/tick | After: x real time |
| --- | ---: | ---: | ---: | ---: | ---: |
| meadow | 100 | 534 | 31,079 | 0.032 | 518 |
| meadow | 300 | 105 | 7,726 | 0.129 | 129 |
| meadow | 1,000 | 12.0 | 1,933 | 0.517 | 32.2 |
| meadow | 3,000 | 1.3 | 571 | 1.751 | 9.5 |
| open, settling | 100 | 507 | 28,884 | 0.035 | 481 |
| open, settling | 300 | 97 | 7,033 | 0.142 | 117 |
| open, settling | 1,000 | 12.0 | 1,726 | 0.579 | 28.8 |
| open, settling | 3,000 | 0.8 | 466 | 2.145 | 7.8 |

From 1,000 to 3,000 creatures a tick now costs 3.4 to 3.7 times as much, where it cost 9 to 14 times as much: it grows with the population, no longer with its square. Below 300 creatures nothing changed, since a meadow of 100 creatures is small enough that every creature is near most others. Ten simulated minutes of the world of the release (107 to 117 creatures) took 2.8 s before and 2.6 s after. The goal of the issue, 50 times real time at 1,000 creatures on one core, is not reached yet: what is left is the lookups themselves, the senses and the brains, in about equal parts.

## With bodies (2026-12-09)

Since creatures have bodies ([#626](https://github.com/SMB-M87/Kinetra-Lab/issues/626)), a tick also parts the creatures that overlap. Measured on 2026-12-09 the same way, with bodies:

| World | Creatures | ticks/s | ms/tick | x real time |
| --- | ---: | ---: | ---: | ---: |
| meadow | 100 | 21,267 | 0.047 | 355 |
| meadow | 300 | 4,992 | 0.200 | 83 |
| meadow | 1,000 | 1,385 | 0.722 | 23.1 |
| meadow | 3,000 | 373 | 2.680 | 6.2 |
| open, settling | 100 | 21,286 | 0.047 | 355 |
| open, settling | 300 | 5,153 | 0.194 | 86 |
| open, settling | 1,000 | 1,272 | 0.786 | 21.2 |
| open, settling | 3,000 | 327 | 3.062 | 5.4 |

Parting is about a third of a crowded tick: a crowd stands closer than one that walks through itself, so each creature also senses more neighbors. Ten simulated minutes of the world of the release took 2.9 s, where they took 2.6 s without bodies. `--no-bodies` gives the table before.
