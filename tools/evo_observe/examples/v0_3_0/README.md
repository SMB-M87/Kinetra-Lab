# The v0.3.0 measurement batch

The experiment files of the v0.3.0 batch ([issue 644](https://github.com/SMB-M87/Kinetra-Lab/issues/644), plan and status in [pull request 693](https://github.com/SMB-M87/Kinetra-Lab/pull/693)). Each finding of the batch names the file that reproduces it. The results are in the comments on #644.

[Observing Evo on many seeds](../../README.md) · [Evo's decisions](../../../../labs/evo/decisions.md)

```sh
tools/evo_observe/experiments.py --program "$PWD/build-release/kinetra_evo" --jobs 4 --output /tmp/batch \
    tools/evo_observe/examples/v0_3_0/*.json
```

| File | Row of the plan | Against |
| --- | --- | --- |
| `control.json`, `control-h.json` | The release world, without and with `--hunters demo` | — |
| `b1-mind*.json` | B1: the stored graduates as minds | the controls |
| `b1s-*.json` | B1′: the labs' schools teach reflex brains or minds, with hunters, and minds with reward | `b1s-reflex.json` |
| `b2-reward.json` | B2: a sweep of `--reward` in a world of minds with hunters | its base, rate 0 |
| `b3-body.json` | B3: `--movement body` | `control.json` |
| `b4-flow*.json` | B4: `--ecology flow` | the controls |
| `b5-drift*.json` | B5: body and temperament drift with an evolving mutation rate | the controls |
| `w6-*.json` | W6: body with hunters, and body with flow, without and with hunters | the controls |

Shard A's holdings and duels are `kinetra_evo` commands, not experiment files: they are in the shard A comment on #644, and its exams use `kinetra_evo --school-exam 8 --seed N`.

The batch ran at `c0c4e76`, under the defaults before [issue 713](https://github.com/SMB-M87/Kinetra-Lab/issues/713): glide as the movement, and the schools as the v0.2.0 release held them. Issue 713 makes `body` the default and holds the schools again, so these files reproduce the batch's numbers only on a build of that commit.
