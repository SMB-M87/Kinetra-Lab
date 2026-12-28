# Evo's options for a world

These options decide what kind of world you get: where it lies, who lives in it, how they are built and what they can learn. Each has a short line here and a link to the page that explains the idea. Leaving an option out gives the default.

## Table of contents

- [The place and its food](#the-place-and-its-food)
- [Who founds it](#who-founds-it)
- [One founder](#one-founder)
- [Hunters and nights](#hunters-and-nights)
- [Settling](#settling)
- [Bodies and genes](#bodies-and-genes)
- [Brains and learning](#brains-and-learning)

[The command line](Evo-reference) · [Evo](Evo) · [Documentation index](Home)

## The place and its food

[Habitats](Evo-habitats) explains the places and patches, [A star and plants](Evo-bodies-and-ecology-plants) the ecology, [Ground and seasons](Evo-ground) those two, and [Carcasses and growth](Evo-carcasses-and-growth) those two.

| Option | Meaning | Default |
| --- | --- | --- |
| `--seed N` | The seed of everything random: teachers, pupils and the world | 1 |
| `--habitat NAME` | `meadow`, `maze`, `rift`, `open`, `river` or `regions`, the [large world](Evo-habitats-regions) | `meadow` |
| `--start NAME` | With `--habitat regions`, where the founders begin: `meadow`, `maze`, `rift` or `river` | `meadow` |
| `--tools` | Loose stones and wedges; needs `--habitat rift` | off |
| `--patches` | Food grows in three patches that wilt and move; shorter smell, farther hearing | off |
| `--ecology pieces` or `flow` | Food appears from nothing, or grows on plants under a star. Flow refuses `--patches`, `--ground`, `--seasons`, `--carcasses`, `--growth`, `--roads`, `--stores` and the large world | `pieces` |
| `--ground on`, `watch` or `off` | Use wears the ground and food follows it; `watch` wears it without effect, for comparison | `off` |
| `--seasons on` or `off` | A year in which wild food rises and falls, with north and south in turn | `off` |
| `--carcasses on` or `off` | The dead lie for a minute, are eaten from and feed the ground | on with `--one-founder --habitat regions`, else `off` |
| `--growth on` or `off` | A child starts at half its size and grows; best used only [with carcasses and the ground on](Evo-carcasses-and-growth#asking-for-them) | `off` |
| `--bonds` | Grazers get to know each other and [form bonds](Evo-family-and-bonds), and two with a bond can [have a child together](Evo-family-and-bonds-parents) | off |
| `--asexual` | With `--bonds`: every child still has one parent, for comparison. Without it, no effect | off |
| `--acts LIST` | With `--bonds`, which it needs: what grazers [do for each other](Evo-family-and-bonds-acts). `near`, `share` and `call` with commas between them, or `all` | none |
| `--no-across` | Where a river lies: nobody learns the ford, for comparison | it is learned |

## Who founds it

A new world starts with 48 grazers. When fewer than six are left, a slightly changed copy of a founder walks in each second, so a run never ends empty. The census counts these newcomers as rescues.

| Option | Meaning | Default |
| --- | --- | --- |
| `--school NAME` | Founders are pupils of `demo`, `dotio`, `i4sim` or `all`, a tribe for each | `all` |
| `--unschooled` | One founder with a random brain | off |
| `--graduates` | Founders are the 32 graduates of the stored [habitat schools](Evo-schools-and-duels#the-stored-schools), a tribe for each school | off |
| `--one-founder` | A single founder, and no newcomers | off |

You can also start from a stored generation, a stored world or two creature codes: see [Options for a run](Evo-reference-runs).

## One founder

`--one-founder` gives one grazer and one family, which can die out because nobody walks in to save it. With `--graduates --settle --habitat regions` it is the world of the launcher's cards, [carcasses](Evo-carcasses-and-growth) included. To keep the family small enough to follow, food is sparse: 60 pieces at the start, 2 more per second, and at most 160. An ordinary meadow has 160 at the start, 14 per second and at most 260.

Such a world also has nights, unless you add hunters or plants. A run without a window ends with the family's ladder:

```text
Ladder: CHILD 5 s (gen 1), CAMP 28 s (gen 2), FIRE 87 s (gen 5), HUT 167 s (gen 7)
```

At a river ACROSS follows. In a window such a world [ends with a card](Evo-playing-end); a run without a window goes on to its last second.

It cannot be stored with `--save-world`, because the file would not keep the sparse food and the missing newcomers. It also does not go with `--load`, `--duel`, `--load-world`, `--open-world`, `--tournament` or the school options.

## Hunters and nights

[Hunters, night and calls](Evo-habitats-night) explains what they do.

| Option | Meaning | Default |
| --- | --- | --- |
| `--hunters NAME` | Add hunters, copies of a pupil of `demo`, `dotio` or `i4sim`, or of a `random` brain | none |
| `--hunter-count N` | How many at the start, 1 to 1,000 | 8 |
| `--night on`, `unsheltered` or `off` | Nights with a pack of hunters; `unsheltered` lets them catch a grazer anywhere, even by a fire | on with `--one-founder`, else off |
| `--night-pack N` | A fixed pack, 1 to 64 | one in six per grazer, 1 to 8 |
| `--handicap deaf` or `mute` | Take away hearing or voice: from the second creature's line in a duel, from everyone otherwise | none |

Nights need a world of food in pieces and without `--hunters`.

## Settling

[Settling](Evo-settling) explains camps and diligence, [The crafts](Evo-settling-crafts) the ladder.

The last three options only work together with the first.

| Option | Meaning | Default |
| --- | --- | --- |
| `--settle` | Wood and stone appear, and tribes build camps. In any habitat, not with `--tools` | off |
| `--crafts N` | End the ladder after N crafts: 1 is fire alone, 4 ends at the wheel, 6 at the engine, 7 at mining | 7 |
| `--diligence X` | How hard the founders work, 0 to 1 | 0.675 |
| `--drift X` | How much a child's diligence may differ from its parent's; 0 is not at all | 0.05 |

Two more options build on this, and both are off by default. [Roads and stores](Evo-roads-and-stores) explains them.

- **`--roads on`, `watch` or `off`:** loads on their way home wear roads, on which everyone is faster. `watch` counts the wear without effect, for comparison. Without `--settle` nobody carries a load, so no road appears.
- **`--stores on` or `off`:** a camp with two huts raises a store that holds more than a pile, and carts haul from it. It needs `--settle`, or a stored world.

## Bodies and genes

[Bodies and genes](Evo-bodies-and-ecology) explains movement, size and temperament.

| Option | Meaning | Default |
| --- | --- | --- |
| `--movement body` or `glide` | Bodies with momentum, or movement in any direction at once | `body` for a new world |
| `--no-bodies` | Creatures pass through each other | they push apart |
| `--body-drift X` | A child's size, length, hue and pattern differ from its parent's | 0 |
| `--temperament-drift X` | The same for boldness, curiosity and sociability | 0 |
| `--evolve-mutation` | How fast a line mutates is inherited too | off |

`X` is the standard deviation of the random step, from 0 to 1. Beware of two names that look alike: `--no-bodies` is about bumping into each other, `--movement` about momentum.

## Brains and learning

[Minds and learning](Evo-minds) explains these. All are off by default.

`--brain-kind mind` gives every creature a brain that remembers and pays attention; the default is `reflex`, a brain that acts on the moment. When one of the founders you load is a mind, the world becomes one of minds without the option.

`--reward X` lets a mind learn during its life from food, children and warmth, at a rate X from 0 to 1. It needs minds.

`--imitation` lets creatures copy their best-fed neighbor during their life. `--experience` lets them repeat a varied move that brought them food. The two go together.

Tournaments and schools leave out most of this page on purpose, so that their results stay comparable: they always glide, use reflex brains, and take no drift. [Options for a run](Evo-reference-runs) lists what each accepts.
