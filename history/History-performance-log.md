# Performance log of the labs

*Moved from [`docs/wiki/Performance-log.md`](https://github.com/SMB-M87/Kinetra-Lab/blob/053389ea082922c5bf76d7cd47861bcb477f57f9/docs/wiki/Performance-log.md) at commit 053389e.*

The finished optimizations of Lab's applications up to 2026-11-30: the hotspots that the [performance page](https://github.com/SMB-M87/Kinetra-Lab/blob/053389ea082922c5bf76d7cd47861bcb477f57f9/docs/performance.md) found and how each was done, and every optimization's own before and after. The page holds the baseline, the method and the current profiles; since 2026-12-01 each optimization records its before and after in its design document.

## Table of contents

- [Hotspots](#hotspots)
- [Measured changes](#measured-changes)

[Performance](https://github.com/SMB-M87/Kinetra-Lab/blob/053389ea082922c5bf76d7cd47861bcb477f57f9/docs/performance.md) · [Documentation index](https://github.com/SMB-M87/Kinetra-Lab/blob/053389ea082922c5bf76d7cd47861bcb477f57f9/docs/README.md)

## Hotspots

Ordered by what an optimization would save, as profiled before each one. The share is the hotspot's when it was found.

In short: 18 hotspots, 17 of them in i4sim's motion run and the first in Demo's `World::step` (64 % of a Demo tick at 48 agents). The first finds were the largest: bounds once per mover (−47 %, −35 % with passing), fixed bodies indexed once in `World::step` (−78 % to −79 % at 48 agents), a compact `SpatialGrid` area (−20 % to −45 %). From hotspot 7 on each change saved 2 % to 26 %, within a machine variation of up to 40 %, and hotspot 18 saved nothing.

*Table 1: [History-performance-log-1.csv](History-performance-log-1.csv), 18 rows. Columns: #; Hotspot; Repository; Share; Direction.*

## Measured changes

Each optimization measures its workload before and after on one machine, in one session, three runs each, and gives the median. Absolute times differ per machine, so compare a row's before and after, not a row with the baseline tables above.

In short: 18 rows, 2026-11-24 to 2026-11-30; every number of a row is in the data file.

*Table 2: [History-performance-log-2.csv](History-performance-log-2.csv), 18 rows. Columns: Date; Change; Workload; Before; After; Change in time.*
