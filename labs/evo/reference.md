# Evo: reference

Every option of `kinetra_evo`, what the window draws, and the files the lab writes. The [Evo guide](README.md) explains the rules and how to start.

## Table of contents

- [Examples](#examples)
- [Options](#options)
- [What the window draws](#what-the-window-draws)
- [Films](#films)
- [Stored generations](#stored-generations)
- [Stored worlds](#stored-worlds)
- [Observed runs](#observed-runs)
- [The census](#the-census)

[Evo](README.md) · [Project overview](../../README.md) · [Documentation index](../../docs/README.md)

## Examples

The [Evo guide's starting points](README.md#run-it) build `kinetra_evo` and open a meadow, the world of the release, hunters with camps and a census; these go further:

```sh
./build-release/kinetra_evo --open-world --seconds 7200 --observe observed  # two hours, written down to analyse
./build-release/kinetra_evo --seed 1 --unschooled                 # seed 1's meadow without school
./build-release/kinetra_evo --seed 1 --habitat maze --seconds 300 # census in a maze
./build-release/kinetra_evo --school demo --seed 7 --habitat rift --experience
./build-release/kinetra_evo --school demo --seed 7 --habitat rift --tools --experience
./build-release/kinetra_evo --school all --seed 7 --habitat open --settle
./build-release/kinetra_evo --seed 1 --school i4sim --seconds 300 # i4sim's tribe only
./build-release/kinetra_evo --seed 1 --hunters demo               # with eight hunters, pupils of Demo
./build-release/kinetra_evo --seed 1 --seconds 600 --save generations   # keep a generation a minute
./build-release/kinetra_evo --load generations/evo-seed1-600s.evo       # look at one again
./build-release/kinetra_evo --graduates --habitat open --settle --seed 4 --seconds 600 --save-world open.world  # store a world whole
./build-release/kinetra_evo --load-world open.world                           # and go on with it in the window
./build-release/kinetra_evo --seed 1 --record evo.gif --seconds 240 --speed 12 --brain   # a film
./build-release/kinetra_evo --seed 1 --seconds 900 --code | tail -1 > mine.evo  # a creature's code
./build-release/kinetra_evo --seed 7 --duel mine.evo friends.evo --seconds 300  # who outlives whom
./build-release/kinetra_evo --tournament mine.evo alex.evo sam.evo --seed 7 --seconds 120 --habitat maze
./build-release/kinetra_evo --habitat maze --hold-school maze.school        # the maze's school: eight classes, graduates and their exam
./build-release/kinetra_evo --school-exam 8 --seed 1 --school-cells 3     # the pupils of seed 1 with the matrix, examined on seeds 101 to 108
./build-release/kinetra_evo --stored-schools                                # the schools of this release, a row per habitat
./build-release/kinetra_evo --speed-table                                   # how fast a tick runs at 100 to 3,000 creatures
./build-release/kinetra_evo --graduates --habitat open --settle --seed 4    # that world from its beginning, founded by the graduates
./build-release/kinetra_evo --seed 1 --patches                              # food in three patches that move
./build-release/kinetra_evo --seed 7 --duel mine.evo mine.evo --handicap deaf --seconds 600  # against its deaf twin
./build-release/kinetra_evo --seed 1 --hunters demo --settle --crafts 1     # camps and fire alone
```

## Options

| Option | Meaning | Default |
| --- | --- | --- |
| `--seed N` | Seed of the teacher runs, the pupils and the meadow | 1 |
| `--school NAME` | Choose `demo`, `dotio`, `i4sim` or `all`. Each school contributes one founder and one tribe | all |
| `--school-cells N` | Watch each subject of a lab's school in `N` cells of its [matrix of variations](docs/schools-and-duels.md#the-labs-schools), 1 to 8: the lab's own scene and `N - 1` variations, each for half the time; 1 is the lab's own scene alone. Also for `--hold-school` and the hunters' school | 1 |
| `--school-debug-layers` | Teach a mind's attention to heed the neighbor that Demo's and i4sim's teachers steered around, from their labs' debug layer AIDS ([debug layers](docs/schools-and-duels.md#the-labs-schools)). Changes only minds' founders; not for `--hold-school`, whose pupils are reflex brains | off |
| `--school-boids` | Add Reynolds' flocks, "boids" (`watch_boids()`), to Demo's school as a subject of weight one, for the grazers' and the hunters' Demo pupils and for `--hold-school` ([flocks](docs/schools-and-duels.md#the-labs-schools)) | off |
| `--school-exam N` | Print the exam of each pupil of `--seed` and `--school` (all by default), taught as a run would teach it with `--school-cells`, `--school-boids`, `--school-debug-layers` and `--brain-kind`: its error over its lab's curriculum, each scene once as the lab's own, on the `N` unseen seeds 101, 102 and on, and their mean. The exam is the same whatever options taught the pupil, so pupils taught with and without an option compare ([#644](https://github.com/SMB-M87/Kinetra-Lab/issues/644)). Takes no other option | no exam |
| `--unschooled` | No school: the founder is a random brain | off |
| `--hunters NAME` | Add hunters, mutated copies of a pupil of `demo`, `dotio` or `i4sim`, or of a `random` brain. They belong to that school's tribe | no hunters |
| `--hunter-count N` | With `--hunters`: hunters at the start, 1 to 1,000 | 8 |
| `--habitat NAME` | `meadow` gives scattered rocks, `maze` gives alternating passages, `rift` gives a breakable gate to a second biome, and `open` reveals new terrain as the camera or creatures travel | meadow |
| `--frames N` | Close the window after N frames | no limit |
| `--data DIR` | Keep the run's saved data in `DIR`; `memory` keeps nothing ([saved data](../README.md#saved-data)) | the data folder |
| `--seconds N` | No window: run N simulated seconds, 1 to 10,000,000, and print a census | the window |
| `--report N` | Simulated seconds between two lines of the census | 30 |
| `--record FILE.gif` | Film the run into an animated GIF and exit; `--seconds` is then the simulated time filmed | 120 seconds |
| `--speed N` | With `--record`: simulated seconds per second of film, 1 to 1000 | 4 |
| `--save [DIR]` | With `--seconds`: store the generation in `DIR` at every interval and at the end, as `evo-seed<seed>-<seconds>s.evo`; without `DIR`, in the run's store (`--data`) as `evo/generations/<start>-seed<seed>-<seconds>s.evo`, within Evo's 200 MB, the oldest removed first ([saved data](../README.md#saved-data)) | off |
| `--save-every N` | Simulated seconds between two stored generations | 60 |
| `--load FILE` | Start from a stored generation and skip school: in the window, in a film or without a window | school |
| `--observe DIR` | With `--seconds`: write what happens to `DIR`, made if missing, as lines of JSON ([observed runs](#observed-runs)). Not with `--tournament` or `--hold-school` | off |
| `--save-world [FILE]` | With `--seconds`: store the whole world at the end of the run; without `FILE`, in the run's store as `evo/worlds/<start>-tick<ticks>.world` (ticks padded to 12 digits), within the same 200 MB. Not with `--duel`, `--load` or `--one-founder` | off |
| `--open-world` | Go on with the stored open world of this release, as `--load-world` does with a file | a new world |
| `--admit-graduates` | With `--open-world --seconds N --save-world [FILE]`, top up depleted schools after the run and before saving the next release world | ordinary play and saves follow the simulation |
| `--load-world FILE` | Go on with a stored world, in the window, in a film or with `--seconds N` for N more seconds without one. The seed, habitat, founders and shape are the stored world's, so it takes none of the options that set them; `--imitation` and `--experience` apply | a new world |
| `--imitation` | Creatures imitate their best fed neighbor during their life (not inherited) | off |
| `--experience` | Creatures reinforce exploratory movements that bring them food during their life | off |
| `--tools` | Add loose stones and wedge crafting to the rift. Combine with `--experience` for learning where to place a wedge | off |
| `--patches` | Food grows in three patches that wilt and sprout elsewhere; a creature smells food only as far as it sees, and hears calls across most of the meadow. In any habitat | off |
| `--settle` | Wood and stone appear, fed grazers carry them to their tribe's camps, and fires keep hunters off; by its fire a camp climbs the ladder of crafts up to the engine ([settling](docs/settling.md)). In any habitat, with or without hunters and patches, and in a duel; not with `--tools` | off |
| `--crafts N` | With `--settle`: how many crafts of the ladder the world has, from 1 (fire alone) to 7. Use 4 for the wheel or 6 for the engine | 7 |
| `--diligence X` | With `--settle`: the founders' diligence, from 0 (never works) to 1 (works however hungry) | 0.675 |
| `--drift X` | With `--settle`: the standard deviation of the step a child's diligence takes from its parent's, from 0 (no line ever differs) to 1 | 0.05 |
| `--one-founder` | Found the world from one grazer, the first founder of the run, and let no grazer walk in when the line thins: the world holds one line, which may die out ([the pace of one line](findings.md#the-pace-of-one-line), [issue 945](https://github.com/SMB-M87/Kinetra-Lab/issues/945)). Its meadow starts sparse, so the line stays a family through the first minutes: 60 pieces of food at the start, 2 more a second, at most 160 ([a sparse meadow](findings.md#a-sparse-meadow-for-one-line)); under `--ecology flow` only the 60 at the start, since the plants bear the rest. With `--settle` and no hunters it is ADA'S LINE, the launcher's world of one line, and a run without a window ends with its ladder, the second and the line's generation at which it reached each step, as the window's chips show it and `tools/evo_observe/pace.py` reads it: `Ladder: CHILD 5 s (gen 1), CAMP 28 s (gen 2), FIRE 87 s (gen 5), HUT 167 s (gen 7), FIELD 298 s (gen 13)` on seed 1 with `--graduates`. A stored world would not keep that food or the missing rescue, so not with `--save-world`. Hunters keep their own rescue. Not with `--load`, `--duel`, `--load-world`, `--open-world`, `--tournament`, `--hold-school`, `--hold-hunter` or `--school-exam` | every founder, 48 grazers, a rescue below 6, and 160 pieces of food, 14 a second, at most 260 |
| `--night on\|unsheltered\|off` | Night and day ([issue 1048](https://github.com/SMB-M87/Kinetra-Lab/issues/1048), [findings](findings.md#night-and-day-for-one-line)): 240 s of day, then 60 s of night, again and again. At each nightfall a pack of hunters, copies of the hunter stored with the release's open world, walks in at the world's edge; by night they pay no energy and have no children, and at dawn they leave. The light of a burning fire and a hut keep them off; `unsheltered` lets them catch anywhere, to measure a line without that shelter. For a founded world of food in pieces without `--hunters`: the world's own hunters and their rescue are off | off |
| `--night-pack N` | With `--night`: the hunters that walk in at each nightfall, 1 to 64 | 3 |
| `--handicap NAME` | `deaf` or `mute`: with `--duel` the second creature's line, tribe 1, hears no call or never calls; in any other run every creature. Not kept in a code or a stored generation | none |
| `--code` | With `--seconds`: print the code of the living creature with the most children at the end | off |
| `--duel A B` | Found the meadow with two creature codes, each given as a code or a file, instead of schools | school |
| `--tournament A B C ...` | Run both legs of every grazer pairing and print the standings ([tournaments](docs/schools-and-duels.md#codes-duels-and-tournaments)). Requires `--seconds` and also takes `--seed`, `--habitat`, `--imitation`, `--experience`, `--tools` and `--patches`; its legs glide, as the school does, where a `--duel` founds bodies unless `--movement glide` is given ([issue 713](https://github.com/SMB-M87/Kinetra-Lab/issues/713)) | off |
| `--brain` | With `--record`: keep a creature selected, the one with the most children, so the film shows a brain at work | off |
| `--hold-school FILE` | Hold the school of `--habitat`, a class per seed from `--seed` on, each `--seconds` long (900 unless given), and write its record to `FILE` ([habitat schools](docs/schools-and-duels.md#habitat-schools-and-the-world-of-the-release)). Takes `--school` or `--unschooled`, `--school-cells` and `--school-boids` for the founders and nothing else | off |
| `--hold-hunter FILE` | Send the hunters' pupil of Demo for `--seed` to school, of reflex brains, and write its creature code to `FILE`: the hunter stored with the release's open world ([worlds/open.hunter](worlds/open.hunter), [issue 910](https://github.com/SMB-M87/Kinetra-Lab/issues/910)). Takes `--seed` and nothing else | off |
| `--classes N` | With `--hold-school`: the number of classes, 1 to 1,000 | 8 |
| `--exam-seconds N` | With `--hold-school`: the length of each of the exam's duels in simulated seconds | 600 |
| `--graduates` | Found the world from the graduates of the stored schools, a tribe per habitat's school, instead of the labs' pupils ([the world of the release](docs/schools-and-duels.md#habitat-schools-and-the-world-of-the-release)). Not with `--school`, `--unschooled`, `--load` or `--duel` | the labs' pupils |
| `--stored-schools` | Print the schools of this release, a row per habitat: its graduates and what their exams came to. Takes no other option | off |
| `--no-bodies` | Creatures pass through each other, as before 2026-12-09: no parting after the moves. Not with `--tournament` or `--hold-school` | off |
| `--body-drift X` | A child's hue, pattern, size and elongation each differ from its parent's by a random step of standard deviation `X`, 0 to 1; size stays within 0.5 to 2 and elongation within 1 to 3. No rule reads hue or pattern, but size and elongation set a body's costs and speed ([bodies and ecology](docs/bodies-and-ecology.md#concepts)); a stored world takes it too. Not with `--tournament` or `--hold-school` | 0: every body is its founder's |
| `--temperament-drift X` | A child's boldness, curiosity and sociability each differ from its parent's by a random step of standard deviation `X`, 0 to 1, drawn after its body's genes ([temperament](docs/bodies-and-ecology.md#genes-beside-the-brain)); a stored world takes it too. Not with `--tournament` or `--hold-school` | 0: every temperament is its founder's |
| `--evolve-mutation` | A line's mutation chance and strength evolve: each of a child's two factors is its parent's times a random step, kept within 1/8 to 8, and scales how its brain mutates and its body and temperament drift ([mutation](docs/bodies-and-ecology.md#genes-beside-the-brain)). The census shows the living's mean factors; a stored world takes it too. Not with `--tournament` or `--hold-school` | off: every line mutates at the world's rate |
| `--brain-kind reflex\|mind` | The kind of every brain of the world: `mind` gives each hidden unit a leaky state with a time constant of its own, recurrent weights, and its temperament and attention to the four nearest objects as inputs, and the labs' schools teach minds ([minds](docs/minds.md#memory-minds)). Reflex founders and stored worlds become the minds that decide exactly as they do, and a code or a generation of minds chooses `mind` without the option. Not with `--tournament` or `--hold-school` | `reflex`, or `mind` for founders of minds |
| `--reward X` | Reward learning at rate X (0 to 1): food eaten, a child born and a fire's warmth change, through a critic, the output weights of the brain a mind decides with; not inherited ([minds](docs/minds.md#memory-minds)). Needs `--brain-kind mind` (or founders of minds); also with `--load-world`, `--open-world` and `--speed-table`, not with `--tournament` or `--hold-school` | off |
| `--movement glide\|body` | How every creature carries out its two movement outputs: `glide`, the rule of every world before v0.3.0 and of the schools, pushes in its own frame up to a hard top speed; `body` thrusts along a heading of its own against drag and turns it within a turn rate ([bodies](docs/bodies-and-ecology.md#movement-bodies)). With `--load-world` or `--open-world` a stored world of gliders lives on as bodies, a stored world of bodies stays one without the option, and `--movement glide` for it is refused. Also with `--speed-table`; not with `--tournament` or `--hold-school`, which glide ([issue 713](https://github.com/SMB-M87/Kinetra-Lab/issues/713)) | `body` for a founded world; a stored world keeps its own |
| `--ecology pieces\|flow` | Where food comes from: under `pieces`, the rule of every world before, it appears at free points; under `flow` a star lights a layer of plants that bear it as fruit ([ecology](docs/bodies-and-ecology.md#ecology-a-star-and-plants)). Flow refuses `--patches` and is not taken with `--tournament` or `--hold-school`; with `--load-world` or `--open-world` the option may only name the stored world's own ecology. Also with `--speed-table`, which then times the meadow alone | `pieces` |
| `--speed-table` | Print the ticks per second of wall time on one thread against the population: the meadow and a settling open world, each grown to 100, 300, 1,000 and 3,000 creatures at the lab's density (`evo::crowd_settings()`) and founded by the stored graduates ([measured](findings.md#speed)). A row runs two simulated seconds, then is timed over `--seconds` (default 20); takes only `--seed`, `--seconds`, `--brain-kind`, `--reward`, `--movement` and `--ecology`. Run it in a Release build | off |

## What the window draws

The window shows the world from above: the creatures, the ground and what lies on it, the tribes' camps, panels of statistics at its edges, the hand's toolbar on the top row and, on a click, a creature's brain. Everything it draws has an explain card ([cards](docs/cards.md)). A build without the runtime needs `--seconds`.

![Evo's meadow from above: grazers as discs in their tribes' orange, blue and green, some inside the pale circle of a call, among green food and gray rocks](../../launcher/previews/evo-meadow.png)

*The meadow as the launcher's still shows it, the middle of the window without its panels: a tribe is a color, food is green and rocks are gray.*

### Creatures

**Grazers** are discs in their own color inside a rim of their tribe's color, brighter with more energy. Their own color is the tribe's turned around the color wheel by their hue, the same at a hue of 0, and a light dot shows where they face. A marked body (its pattern) has a dark spot in its middle, wider the stronger the marking. A larger body is drawn larger, and an elongated one as a capsule along the way it faces. With `--body-drift X` a line's hue, marking, size and elongation drift, so a tribe of one color turns into families of hues and sizes ([issue 650](https://github.com/SMB-M87/Kinetra-Lab/issues/650)); no rule reads hue or marking, while size and elongation have their costs.

**Hunters** are rings in their own color inside the theme's danger red, around a dark core, whatever tribe schooled them: the red the census and the graph count them in. Their legs and lines take that red too ([#846](https://github.com/SMB-M87/Kinetra-Lab/issues/846)).

**Walking.** A round creature stands on four darker legs that swing as it walks, and a long one has two fins at its shoulders that it rows with and swings its tail from side to side. The gait's phase is the distance travelled over the stride, so a creature stands still at rest and steps faster the faster it goes ([issue 652](https://github.com/SMB-M87/Kinetra-Lab/issues/652)). A turning body leans into its turn by its centripetal acceleration, its body shifted over its legs, and a long one's tail swings out of the turn by its angular velocity.

**Between two ticks** the window draws each creature between where it was a tick before the last and where the last tick left it, at the share of the next tick the clock has accumulated, so slow motion and a UPS near the frame rate glide instead of step. A locked camera follows a creature where it is drawn. **At speed** a creature that went farther than its body's width in one frame, as at a high UPS, leaves a dim trail in its tribe's color from where the frame found it, so it does not seem to vanish ([issue 627](https://github.com/SMB-M87/Kinetra-Lab/issues/627)).

**Signs.** A creature that **calls** has a pale circle around it, wider and brighter the louder it calls. In a settling world a creature shows what it carries above its body, and one that knows fire carries a spark on its back, so a find can be seen spreading. **In explain mode** the card of a creature starts with what it is now: its name when it has one, its role and tribe, its generation, its age and energy out of their limits, what it carries and the crafts it knows ([issue 629](https://github.com/SMB-M87/Kinetra-Lab/issues/629)).

### Ada's line

In ADA'S LINE (#1032) the camera follows the line by itself: the founder as ADA from the first frame, at 44 pixels per unit, and, when the creature it follows dies, the oldest living grazer, which gets the next of TOLA, KAI, MIRA, ODE, SAGE, IVO, LUMA and REN if it has no name. The creature it follows wears a **ring** in the theme's accent that fills clockwise from the top with its energy and splits it at full; its brain panel and its senses stay closed until a click on a creature, which hands the camera to you. The line's **names** stand above their creatures, the followed one at twice the size. When ADA's first child is born it is named BO, a ring widens from where it appeared and **FIRST CHILD** rises above it for two and a half seconds. The **ladder** takes the habitat's title at the top: five chips, CHILD, CAMP, FIRE, HUT and FIELD, each filled in the accent with its time once the line reached it, the next one outlined in the accent and the rest dim.

![ADA'S LINE as the launcher's still shows it: ADA in the middle of the meadow, her ring half full](../../launcher/previews/evo-ada-s-line.png)

### Terrain

Food is green, a patch is richer ground under it, and rocks and maze walls are gray. In a settling world wood lies loose as brown sticks and stone as pale squares. Under `--ecology flow` the ground shows the plants' cells, paler where the soil is poor and greener with plants, and the floor dims to 45% at night ([ecology](docs/bodies-and-ecology.md#ecology-a-star-and-plants)).

### Camps

A camp is a round of trodden ground inside a ring in its tribe's color, with its pile as a row of wood above a row of stone, its hearth as a ring of stones and, once found, its fire as a flame that flickers; the ground in a fire's light is warmer. As the tribe climbs the ladder of crafts ([settling](docs/settling.md)), more appears around it:

- a **hut** is a brown house on a round of trodden ground, which is its shelter;
- a **field** is a round of dark soil inside a fence, with a sprout for each seed in it;
- a **cart** is a small bed between two wheels, at the edge of the camp's ground while it waits and behind the grazer that pulls it;
- a **kiln** is a brick stack whose mouth glows while it works, under puffs of smoke; the ground its smoke lies on is gray inside a gray ring;
- **metal** is a row of pale bars above the pile;
- an **engine** is a pale body on a dark flywheel at the upper edge of its field.

In explain mode the card of any piece of a camp starts with its tribe, whether its fire burns, its store of wood, stone and metal, and the crafts that made something there.

### Panels

**The census**, at the bottom left, has a row per living tribe: its color, the school its founders came from (Meadow, Maze, Rift and Open in the open world, Demo, Dotio and i4sim elsewhere), its grazers and a bar of their share of the living, and in a settling world an icon per craft of the ladder (a flame, a hut, a field, a wheel, a kiln, a gear and a pick), which fills in the tribe's color once one of its grazers knows it. Then come the hunters while any live, the food lying in the world, and the births and deaths of the last simulated minute.

**The statistics lines** below it, each with its card, show the time in simulated seconds and the tally, the mean and highest generation, the mean energy out of the most a creature stores, the creatures calling and the grazers caught. A settling world adds the camps, fires, huts, fields, carts out, kilns, engines, pieces of metal, pieces delivered and the grazers' mean diligence in percent, and the mines and the stone mined.

**The population graph**, at the bottom right, shows the number of creatures over the last ten simulated minutes, with the hunters among them in red at the foot of each bar. Above it, in a settling world, **the chronicle** lists the last five events, newest on top, each with its simulated second, older entries fading (not under calm motion) and a found craft in the accent color.

**The map.** In the open world, while the statistics show, a panel MAP at the left margin under the top row holds a map of 200 by 140 pixels (less high in a window too low for it, so the panel keeps to the upper half) and the button NEXT GROUP  G under it ([issue 631](https://github.com/SMB-M87/Kinetra-Lab/issues/631)). The map shows the explored squares, fitted with the view into it, a dot per group of creatures in its largest tribe's census color (red for hunters alone), from 2 pixels for one creature up to 7 for the largest group, and the view as a mint outline. A group is every creature within two sense reaches of another of it (`evo::creature_clusters`, on Kinetra's `proximity_clusters`), found again once a simulated second. A click or a drag on the map centers the camera there; NEXT GROUP, G or the touch button `G` centers it on the next group, largest first. The overlays' legend and the flows panel start below the map. Kinetra's UI kit draws the map (`kinetra::ui::minimap`), which Dotio's maze will share.

**The habitat's title.** At the top, centered, or right of the hand's toolbar in a window too narrow for that, a small panel names the world's configuration as the launcher's row does, such as `MAZE WITH HUNTERS` or `OPEN WORLD` (`evo::configuration_of`); a mix of options the launcher does not offer is named by the nearest. Its explain card, which the open ground shares, says what that world tests ([the worlds](docs/cards.md#the-worlds)).

**The flows panel.** Under `--ecology flow` the statistics add a panel at the bottom left, above the lines of the statistics, which it keeps clear of in every habitat (above line 7 in a settling world), and hides in a window too low for it ([issue 653](https://github.com/SMB-M87/Kinetra-Lab/issues/653)). It shows the last whole simulated minute and turns over at the end of each; until the first has run, a world founded or loaded on a whole minute shows its title only, and a world loaded mid-minute waits for the end of the next whole one. Its title names the minute, the day of the star and the temperature.

- **Boxes.** A row of four: LIGHT (the share of noon's light now), PLANTS (the energy in plants and fruit), GRAZERS and HUNTERS (the energy the living hold).
- **Bands across.** Between each two boxes a band as tall as the energy that passed in the minute, with its units written on it (below it where it is too thin): the light the plants took, what the grazers took in from fruit, and what the hunters took in from catches.
- **Bands down.** From the plants, the grazers and the hunters, bands run down on the left to the brown bar of the LITTER (what died) and on the right through it to the orange bar of the HEAT (what was burnt), and one runs from the litter to the heat (its decay); they carry their units beside them. The litter's bar says what it holds, the heat's what it took this minute.
- **Scale.** Bands share one scale, by the square root of a flow over the minute's largest, from 2 pixels up to 26, so the hunters' catches show beside the light.
- **Below.** The soil's grains with what weathered from rock and was lost to smoke and erosion, and the trophic efficiency of each level as one in so many: GRAZERS TOOK 1/185 OF THE LIGHT, HUNTERS 1/127 OF THAT (a dash at night, when the plants took no light).

### The hand

**The toolbar.** On the top row, right of SETTINGS, DEBUG, the time controls and the square cell after them that holds the explain guide's `?` button, whether or not DEBUG and the time controls are shown, the toolbar holds the hand's tools ([issue 628](https://github.com/SMB-M87/Kinetra-Lab/issues/628)): the dim label HAND in a cell of 44 by 24 pixels, then a button per tool in a cell of 32 by 24 pixels, its digit and a swatch of its tool's color, in the style of SETTINGS and DEBUG: `1` FOOD (green), `2` FIRE (orange), `3` STONE (grey), `4` DROUGHT (straw), `5` HUNTERS (the hunters' red). A tool is picked with its digit or a click on its button; the selected one is filled in its tool's color, FIRE and STONE are dimmed where the world has no camps, and HUNTERS where the hand has no hunter founder. A right click uses the selected tool, also while paused. Where the row grows as tools are added is one constant, `HandToolbar::named_cells` ([issue 694](https://github.com/SMB-M87/Kinetra-Lab/issues/694)): false draws these narrow cells, with each tool's name in the hint beside the pointer; true draws cells of 60 pixels with the digit and the name, `1 FOOD`, as before.

**The tools.** FOOD, the tool a session starts with, scatters twelve pieces of food within 2.5 units of the pointer, in every habitat. FIRE, offered only in a settling world, lights a cold hearth: the hand gives the first charge of fuel, after which the camp burns its own wood. STONE, offered only in a settling world, gives four pieces of stone (`hand_stones`, a kiln's need) to the stock of the camp under the pointer, the nearest within the camp radius, also above what the camp asks for; stone is no energy, so under `flow` the books do not change. DROUGHT, offered everywhere, starts a drought over the whole world wherever the click is ([issue 694](https://github.com/SMB-M87/Kinetra-Lab/issues/694)): for `drought_seconds` (60) the wild growth runs at `drought_factor` (0.5) of its rate, the pieces' `food_per_second` and under `flow` the plants' growth outside a sown field, while a field's seeds ripen as before. One drought runs at a time; a click while it runs does nothing. The world keeps the ticks it has left (`World::drought_ticks()`), a whole number from `kinetra::ticks_in`, so the countdown is the same on every platform. Under `flow` the meadow makes up part of the loss: the first second grows half, but thinner plants are less crowded, so over the minute they grow about four fifths. HUNTERS releases a pack of `hand_hunters` (3) hunters at free points within 2.5 units of the pointer, as FOOD places its pieces ([issue 694](https://github.com/SMB-M87/Kinetra-Lab/issues/694)): each a mutated copy of the hand's hunter founder, which the program that opens the window gives (`Application::give_hunter_founder`): the launcher's hunters' pupil of the seed in every habitat, `kinetra_evo`'s own hunter founder or else the hunters' pupil of Demo (a random hunter with `--unschooled`), in the release's stored open world, which goes to no school, the hunter stored beside it (`stored_open_world_hunter()`, [issue 910](https://github.com/SMB-M87/Kinetra-Lab/issues/910)), for another stored world its own hunter founder if it holds one, and none in a stored world without one, so HUNTERS is dimmed there, and its explain card, on the toolbar and on the touch button, says so (`evo.hand.hunters_absent`). `kinetra_evo` schools Demo's pupil before the window opens and prints its school, as long as one grazer pupil takes. That founder is the hand's, not one of the world's founders, so no hunter rescue starts from it: the pack lives while it catches grazers and dies out when it cannot. It arrives as a rescued founder does, with a newborn's energy, under `flow` booked as an import. The population limit leaves room for fewer.

**The hint.** Before a click the selected tool shows under the pointer what a right click would do: FOOD a green ring of the 2.5 units the food falls in; FIRE an orange ring of the camp radius around the camp whose cold hearth it would light, with RIGHT CLICK: LIGHT FIRE beside the pointer, or a dim small ring with NO COLD HEARTH HERE where it would light none; STONE a grey ring of the camp radius around the camp it would give to, with RIGHT CLICK: GIVE STONE, or a dim small ring with NO CAMP HERE; DROUGHT has no target, so no ring: RIGHT CLICK: DROUGHT beside the pointer, dimmed to A DROUGHT RUNS while one runs; HUNTERS a red ring of the 2.5 units the pack lands in, with RIGHT CLICK: HUNTERS, or a dim small ring with NO ROOM HERE where no hunter fits (outside a walled world, or at the population limit). How the ring shows the pack's size is one constant, `pack_look` ([issue 694](https://github.com/SMB-M87/Kinetra-Lab/issues/694), the user's pick of 2026-12-12): a hunter's ring and core per hunter in a row across the ring's upper half; the other choices write the size in the ring or in the hint. How the drought shows over the whole world is one constant, `drought_look` in `evo/presentation/presentation.h` ([issue 694](https://github.com/SMB-M87/Kinetra-Lab/issues/694), the user's pick of 2026-12-12): a band of the drought's color along the window's edges, thin as the preview and wider while it runs; the other choices tint the whole view or leave it unmarked. Whatever tool is selected, a running drought counts down at the top right, DROUGHT 42 S with the seconds rounded up, under FIRE's feedback when that shows, and its button drains along its bottom; while the frame-time graph takes the top right, both lines move below it. After a fire attempt the top right says FIRE LIT or FIND A COLD HEARTH while FIRE stays selected. The toolbar and the hint are logic (`evo/hand.h`, `Application::hand_preview`), tested without a window, and neither is drawn while the settings panel is open or a name is typed. The row's numbers mirror Kinetra's settings overlay, which keeps them private; a graphics test holds that the two do not overlap.

**A touched run.** Any tool makes the run a *touched run* (`Tally::touched()`): the lower statistics line ends with `TOUCHED BY HAND:` and the count of each tool used, such as `FOOD 12  FIRE 1  STONE 4  DROUGHT 1  HUNTERS 3`, and a stored world keeps the count, so a touched run is never taken for a measurement.

### Brain panel

A click on a creature makes the camera follow it and shows the reach of its senses, a line to the food it smells and its brain at work. Every sense, hidden unit and output (FWD, LEFT and CALL) is a square, orange for positive and blue for negative, and lines show the heavier weights.

**A mind.** A unit's square shows the state it holds and a small square to its right what it leaks toward now, so a slow unit visibly trails what is sensed. A slow unit, of a time constant of two decisions or more, has a teal frame with its time constant to its left. A mind's attention is white and its line to the attractor gold. The tribes take the theme's categories, and the panel's orange, blue, teal, white and gold stay apart for every color vision, which `palette_tests` checks ([#501](https://github.com/SMB-M87/Kinetra-Lab/issues/501)).

**Reading a call.** Select a caller to see lines to the living creatures that heard it at their last decision. A pale ring marks each listener and an arrow shows where it is moving. The brain panel counts the listeners under HEARD BY. Each listener uses the loudest call it received. You can pause to inspect the links.

**Names.** NAME CREATURE in the brain panel names the selected creature. The window pauses while you type; Enter saves, Escape cancels and an empty name clears it. A name has up to 24 letters, digits, spaces or hyphens, is drawn beside the creature while you follow it, and lasts for the current run.

## Films

`--record` draws the run as the window shows it, twenty frames per second of film at half the window's size, and writes each frame into a GIF with the lab's own writer: a color table per frame, and only the pixels that changed. Four simulated minutes at speed 12 are 401 frames of 640 by 400 pixels in about 6 MB and take some eight seconds to film (measured on 2026-12-05 with software rendering). The window is on screen while it films; where there is no display, SDL's offscreen driver films just the same (`SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1`), which is how the tests run it.

## Stored generations

Storage is off unless `--save` asks for it. A stored generation is a text file with a line per creature: its number, parent, generation, tribe, role, food (or prey), children, energy, age and its genome, every float as the eight hexadecimal digits of its bits, so a file reads back bit for bit on every platform. The layout line names the senses, hidden units and outputs. A hundred creatures are about 310 kB.

- **Version 3**, as before bodies had genes, holds a generation whose bodies and temperaments are today's.
- **Version 4** holds a generation with a body or a temperament that is not today's: its lines end with the genes of each body (size, elongation, hue, pattern) and, for a temperament that is not today's, its boldness, curiosity and sociability.
- **Version 5** holds a generation of minds: a line `brain mind 32 12 3 0` (kind, senses, hidden units, outputs and attention slots) takes the place of the layout line, and each genome holds a mind's 639 genes, followed by the genes beside the brain as in version 4. A mind's state is not kept, as a founder starts at rest.

All three are read. A file with brains of another layout is refused with the reason, so generations stored before the hunter senses and the call (format versions 1 and 2) no longer load.

`--load` puts exactly those brains, one creature each and unmutated, in a fresh meadow, grazers first and hunters after: new places, new food and the energy of a newborn, because what is kept is who the creatures were, not where they stood. A handicap is not stored: pass `--handicap` again to a run that loads the file. Know-how is not stored either: a loaded generation knows nothing, as founders do, and has to find fire again. The lab keeps this storage itself until Lab has saved user data (issue 475).

## Stored worlds

A stored generation holds brains for a fresh meadow; a stored world holds the world. `--save-world FILE` ends a run without a window by writing all of it as text: the creatures with their brains, places, senses, traits and what they carry, the founders a rescue draws from, the food, the patches, the loose material, the camps with their piles, fires, huts, fields, carts, kilns, metal, engines and mines, the chronicle, the tally, the rocks, the walls, the rift's state, the squares of open terrain that were revealed, and the state of the six random streams. A world of 107 creatures is about 590 kB. `--load-world FILE` goes on with it, in the window, in a film or without a window, and `World::restored()` is tested to go on tick for tick as the world that was never stored, in every habitat.

**The same on every standard library.** Floats are the hexadecimal digits of their bits and a random stream as the C++ standard prescribes for its engine: its last 624 words, oldest first. libstdc++ writes an engine otherwise, as the 624 words of its batch and its place in it, which libc++ cannot read, so `random_state.cpp` turns that into the standard's words, by undoing the twist that made the batch, and reads either form. A file is therefore the same, and goes on the same way, whichever standard library wrote or reads it.

**Versions.** What a world holds sets its version:

- **Version 2**: a world that has none of what the versions below add.
- **Version 3**: a world with a hand-lit fire, with the extra count.
- **Version 4**: a world with food from the hand, whose food lines end with 1 for a piece of the hand and 0 for the others.
- **Version 5**: a world with a body or a temperament that is not today's, or whose bodies or temperaments have drifted. It holds what version 4 holds, the genes beside the brain of each founder and creature after its know-how and after its diligence, a word of eight digits per gene (size, elongation, hue, pattern, and boldness, curiosity and sociability for a temperament that is not today's; a word of fewer genes reads with the rest at their defaults), and a seventh random stream, from which bodies and temperaments drift.
- **Version 6**: a world of minds. It holds what version 5 holds, with a line `brain mind 32 12 3 0` (kind, senses, hidden units, outputs and attention slots) in place of `senses 32 12 3`, a mind's 639 genes for each brain, and after each creature's learned brain the state of its mind, a word of eight digits per unit, a list that later parts of the mind append to: a word of fewer units reads with the rest at rest.
- **Version 7**: a world of bodies (`--movement body`). It holds what version 6 holds, with the line `brain reflex 32 12 3 0` for reflex brains, and each creature's angular velocity, in radians per second, after its facing, which is its heading. A world of gliders is written in the version it was written in before; a world read from a version before 7 under `--movement body` starts with every angular velocity zero.
- **Version 8**: a world of `--ecology flow` ([issue 653](https://github.com/SMB-M87/Kinetra-Lab/issues/653)). It holds what version 7 holds, with the `brain` line, the genes and the hand's flags always, a line `kinds glide flow` (or `body flow`) of its movement and ecology after `shape`, each creature's grains at the end of its line, then after the chronicle its plant layer, and the plants' random stream after the other streams. A world of pieces is written as before.
- **Version 9**: a world the hand touched with a tool beyond FOOD and FIRE ([issue 694](https://github.com/SMB-M87/Kinetra-Lab/issues/694)). It holds what version 8 holds, with the line `kinds` for either ecology (`kinds glide pieces` too), each creature's grains and the plant layer only under `flow`, and after the tally a keyed line `hand` of the hand's counts above zero, such as `hand stones 4 droughts 1 hunters 3`, and while a drought runs the ticks it has left, `drought_ticks 3000`, the one piece of the world's state a tool leaves; a drought on the line without a count of droughts is refused. A later tool adds a key, not a version; a key the line does not name reads as zero, and an unknown or repeated key is refused. A world without those counts is written as before.

Evo reads all eight versions, an older one with today's bodies.

**The plant layer** of version 8 is a line `plants` with its number of blocks, a line `ledger` with every count of the books (whole quanta and grains, and the bodies' doubles as the sixteen hexadecimal digits of their bits), `budget` (the share of the fruit rate and the chances of the second so far), `rests` (sleeps and wakes), and per block a line `b` (awake, then the open world's square as column and row, or the enclosed world's box) and seven lines of its cells in row-major order: `pl` plants and `li` litter in quanta, `pg` the plants' grains, `so` soil, `lg` the litter's grains, `fr` pieces of fruit and `gr` ground (1) or rock (0), a run of equal cells as `value*count`. The star and a second's weathering follow from the ticks, and the marks of settling are set again before the next update.

A world of flow keeps its ecology, and its `FlowSettings` are the rules of the program that reads it. It is refused unless its cells, food and bodies hold what its ledger says and the ledger balances, and an open world's blocks must be its revealed squares, one each. The release's open world under flow is about 1.6 MB after ten minutes, two thirds of it the 282 blocks.

A stored world does not hold the settings. They are the rules of the program that reads it, which is what lets the open world of a release live on under the rules of the release after ([issue 575](https://github.com/SMB-M87/Kinetra-Lab/issues/575)). Only what is the world's own shape is in the file and replaces the reader's: its habitat, the half extents it started with, whether it settles and has tools, and its patches. `--load-world` therefore takes the lab's own rules, those of `--patches` for a world with patches, and `--imitation` and `--experience` on top; a duel and a run from `--load`, which live by rules of their own, cannot be stored as a world.

## Observed runs

A census on the screen is gone when the run ends. `--observe DIR` writes what happens instead, to analyse afterwards ([issue 634](https://github.com/SMB-M87/Kinetra-Lab/issues/634)): an `Observatory` reads the world after every tick and writes five files in `DIR`, and under `--ecology flow` a sixth, `ledger.jsonl`, with the books of energy and grains once a minute. `lineage.jsonl` has a line for every creature that is born, walks in or dies, with its id, its parent and why it died, so a line of descent can be walked back to the creatures that lived at the start. `events.jsonl` is the chronicle, a line per event as it happens. Every simulated minute `tribes.jsonl` gets a line per tribe and role: the living, births and deaths by cause since the line before, mean energy and generation, who knows each craft, diligence, territory, camps and fires; `camps.jsonl` gets a line per camp. `run.json` holds the seed, the habitat, the rules a reader needs and the tribes' names. The table below lists every field. [`tools/evo_observe/observe_seeds.py`](../../tools/evo_observe/README.md) runs many seeds observed at once and sums up how each tribe fared.

The world tells the observatory who died in its last tick (`World::deaths()`); births it finds by their ids, which only grow. Two simulated hours of the world of the release write about 4 MB, most of it the lineage, in 29.2 s against 29.0 s unobserved in a Release build (measured on 2026-12-09).

Each `.jsonl` file holds one JSON object per line; a float is written as the shortest digits that read back as the same float, and `tick` counts from the world's beginning, so a stored world's lines go on from its own ticks. A field's meaning changes only with `format` in `run.json`.

| File | A line | Fields |
| --- | --- | --- |
| `run.json` | The run, once | `format`, `seed`, `habitat`, `settling`, `bodies`, `patches`, `hunters`, `crafts`, `diligence_drift`, `body_drift`, `temperament_drift`, `evolve_mutation`, `mutation_adaptation` (0.2 with `--evolve-mutation`, else 0), `imitation_rate`, `experience_rate`, `lifespan`, `tick_seconds`, `start_tick`, `start_seconds`, `observation_seconds` (60), `territory_cell` (8), and `tribes`: the names of the tribes by number |
| `lineage.jsonl` | A creature alive at the start (`present`), born (`born`), a founder that walked in as a rescue (`founded`), or one that died (`died`) | All: `tick`, `event`, `id`. Present, born and founded: `parent` (a founder is its own), `tribe`, `role`, `generation`, `know_how`, and for the present `age`. Died: `cause` (`starved`, `aged` or `caught`), `age`, `eaten`, `children`, `know_how` |
| `events.jsonl` | An event of the chronicle, as it happens | `tick`, `kind` (`camp_founded`, `craft_found`, `fire_lit`, `fire_out`, `built`, `camp_left`), `tribe`, `school`, and for `craft_found` and `built` the `craft` |
| `tribes.jsonl` | Every simulated minute and at the end, one per tribe and role that has lived | `tick`, `seconds`, `tribe`, `school`, `role`, `living`; since the line before `births`, `founded`, `starved`, `aged`, `caught`; the living's mean `energy` and `generation`, `max_generation`, and their mean mutation factors `mutation_chance` and `mutation_strength` (1 with nobody living). The living's mean genes beside the brain, `size` (with `size_spread`, the standard deviation of their sizes), `elongation`, `boldness`, `curiosity` and `sociability`, and `time_constant`, the mean time constant of their hidden units in decisions (1 for reflex brains); these are today's values with nobody living. `eaten`: the food eaten (a hunter: the grazers caught) by the living and by everyone of the tribe and role who died while the run was observed. A grazer's line also has `knowing` (the grazers that know each craft), mean `diligence`, `territory` (the area of the 8 by 8 cells a grazer of the tribe stands in) and the tribe's `camps` and `fires` |
| `ledger.jsonl` | Only under `--ecology flow` ([issue 653](https://github.com/SMB-M87/Kinetra-Lab/issues/653)): at the same moments, the books | `tick`, `seconds`, the star's `light` (0 to 1) and `temperature` (kelvin); `stocks` of energy in units: `plants`, `fruit`, `litter`, `grazers`, `hunters`; `grains`: `soil`, `plants`, `fruit`, `litter`, `bodies`, `lost`; `flows` since the line before, energy in units: `light` taken, `respired` by plants, `died` (plants and fruit into the litter), `eaten` (what grazers took in), `caught` (what hunters took in), `grazer_heat`, `hunter_heat`, `grazer_returned`, `hunter_returned` (the dead into the litter), `decayed` (litter into heat), `imported`, `explored`, `sown`, and grains `weathered` and `lost`; `efficiency`: `grazers` (eaten over light) and `hunters` (caught over eaten), null when the level below took in nothing, as at night. `run.json` then has `ecology`; a world of pieces writes neither |
| `camps.jsonl` | At the same moments, one per camp | `tick`, `seconds`, `camp` (its place in the list, which changes when a camp is left), `tribe`, `school`, its center `x` and `y`, `hearth`, `fire`, `huts`, `field`, `carts`, `kiln`, `engine`, `mine`, `metal` and the `stock` of wood and stone |

Know-how is a list of craft names, in the ladder's order: `fire`, `building`, `farming`, `wheel`, `smelting`, `engine`, `mining`. A tribe keeps its lines once it is gone, with nobody living, so every tribe has a line in every observation.

## The census

The census of a run without a window lists the creatures and the grazers by school, the food, the mean and largest generation, and the mean energy. It also shows births, deaths by starvation and age, pieces eaten and rescues since the start, then the living hunters, the grazers they caught and the creatures calling, and last the living's mean mutation factors: `mut rate` for the chance and `mut step` for the strength, both 1 unless `--evolve-mutation` lets them change.
