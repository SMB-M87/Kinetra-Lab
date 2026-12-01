# Lab design documents

One design document per Lab branch, written before the code, except for a docs-only change; while it is current, it is also published to Lab's wiki, and once implemented or abandoned, the `wiki-history` workflow moves it to the wiki's [Design documents](https://github.com/SMB-M87/Kinetra-Lab/wiki/Design-documents) after its merge ([mover](../../external/Kinetra/tools/README.md#wiki_historypy), [publisher](../../external/Kinetra/tools/README.md#wiki_publishpy)). Its screenshots go in [docs/media](../media/README.md#files). The format, lifecycle and template are shared with Kinetra; see [Kinetra design documents](../../external/Kinetra/docs/design/README.md#template). A change that touches both repositories has one document, in the repository with most of the change, which the other pull request links. The index below is for a search by topic: agents read an older design document only when something links it ([rule](../../external/Kinetra/.agents/README.md#development-cycle)).

## Table of contents

- [Index](#index)

[Parent guide](../README.md) · [Project overview](../../README.md) · [Documentation index](../README.md) · [Workflow](../../external/Kinetra/docs/workflow.md)

## Index

| Date | Document | Status |
| --- | --- | --- |
| 2026-11-30 | [Refactor program: shared engine mechanisms and class splits in every lab](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-refactor-program): the remaining splits run in parallel lanes after a base step (a math sweep, `kinetra::Pipeline` for every tick, `EventLog`, `ContactTracker`, `LayerSet` and a CI check against mathematics in Lab); every choice of Demo, the capture tool, i4sim and the engine settled with the user, and the other items of a lab frozen until its split | accepted |
| 2026-11-20 | [Frame pacing in WSLg](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-20-wslg-frame-pacing): why the Linux build stutters in WSLg and the Windows build does not; three options, decision open | draft |
