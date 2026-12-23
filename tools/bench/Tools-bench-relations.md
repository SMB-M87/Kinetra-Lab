# Metamorphic relations between two runs of a lab

How do you test a simulation when nobody knows the right answer? You cannot look up how many products a factory should make. But you do know that it should make as many when the whole floor is turned a quarter. Such a rule, about how two runs relate and not about one result, is a *metamorphic relation*. This page lists the ones the labs use.

## Table of contents

- [The relations](#the-relations)
- [When a relation fails](#when-a-relation-fails)
- [Long runs in the harness](#long-runs-in-the-harness)

[Experiment harness](Tools-bench) · [Documentation index](Home)

## The relations

| Relation | What is done to the world | The result must be |
| --- | --- | --- |
| Turn | A quarter, half or three-quarter turn | Nearly the same path, turned |
| Move | Shifted by whole cells or chunks, also very far | The same to the last bit |
| Reorder | The bodies listed in another order | Nearly the same |
| Scale | Every length and speed times a power of two | The same to the last bit |

Why "nearly" in two of them? Computer arithmetic rounds, and the order of adding numbers changes the rounding. Turning by quarters only swaps and negates coordinates, which is exact, but afterwards forces are added in another order. A power of two is special: it changes only a number's exponent and none of its digits, so nothing rounds differently.

Moving is exact because each lab computes relative to a local origin. Without that, a body a million units away would have fewer digits left for its small steps. It holds as long as the numbers can store the layout itself exactly.

A turn also keeps left and right as they are, which a mirror image would not. That matters, because the labs let bodies pass each other on a preferred side.

Each lab tests these relations in its own `metamorphic_tests.cpp`, in short runs. What holds, and how closely, is on the labs' pages: [i4sim](I4sim-tests-metamorphic), [Demo](Demo-tests-metamorphic) and [Dotio](Dotio-tests#metamorphic-relations).

## When a relation fails

Sometimes a scene really does depend on its orientation or on the order of its bodies. Demo's doorway does so with its older steering, for example. Such a case stays in the tests, with a name that starts with `finding:` and marked as expected to fail. So it stays visible, and the day it stops failing you hear about it.

## Long runs in the harness

Short tests show that single steps behave. Whether a turned factory is as productive after ten minutes takes many seeds, so i4sim also runs its relations in the harness. A variant then has a `transform` beside its settings:

| Field | Values |
| --- | --- |
| `rotate` | `0`, `90`, `180` or `270` |
| `translate` | `{"x": mm, "y": mm}` |
| `relabel` | `"reverse"`, or `"shuffle"` drawn from the run's seed |

[metamorphic.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/metamorphic.json) and [metamorphic-quarter.json](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/i4sim/experiments/metamorphic-quarter.json) compare the transformed floors with the floor itself. A third, `metamorphic-ties.json`, does so for the half turn with [ties by the direction of travel](I4sim-tests-metamorphic#ties-by-the-direction-of-travel). They pass when products per hour are the same within 1 %, a [gate](Tools-bench-gates) of the rule `equivalent`.

Braking and waiting are only reported there. A few bad seeds dominate those numbers, so that thirty seeds cannot settle them. A clear difference still shows as a finding with the command that repeats it.

Dotio and Demo keep to the short tests. Dotio's world is made up as you walk, from the absolute number of each cell, so a shifted world would be another world. Demo's harness would have to rebuild each scene's script from its stops.
