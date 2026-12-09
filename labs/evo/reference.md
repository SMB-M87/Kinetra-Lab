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

```sh
cmake --preset release
cmake --build --preset release --target kinetra_evo
./build-release/kinetra_evo --seed 1                              # the window
./build-release/kinetra_evo --seed 1 --unschooled                 # the same meadow without school
./build-release/kinetra_evo --seed 1 --seconds 300 --report 30    # no window: a census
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
./build-release/kinetra_evo --stored-schools                                # the schools of this release, a row per habitat
./build-release/kinetra_evo --speed-table                                   # how fast a tick runs at 100 to 3,000 creatures
./build-release/kinetra_evo --open-world                                    # the world of the release, as the launcher's OPEN WORLD
./build-release/kinetra_evo --graduates --habitat open --settle --seed 4    # that world from its beginning, founded by the graduates
./build-release/kinetra_evo --seed 1 --patches                              # food in three patches that move
./build-release/kinetra_evo --seed 7 --duel mine.evo mine.evo --handicap deaf --seconds 600  # against its deaf twin
./build-release/kinetra_evo --seed 1 --hunters demo --settle                # camps and fire, then huts, fields, carts, kilns and engines
./build-release/kinetra_evo --seed 1 --hunters demo --settle --crafts 1     # camps and fire alone
```

## Options

| Option | Meaning | Default |
| --- | --- | --- |
| `--seed N` | Seed of the teacher runs, the pupils and the meadow | 1 |
| `--school NAME` | Choose `demo`, `dotio`, `i4sim` or `all`. Each school contributes one founder and one tribe | all |
| `--school-cells N` | Watch each subject of a lab's school in `N` cells of its matrix of variations (1 to 8): the lab's own scene and `N - 1` variations, each for half the time. 1 is the lab's own scene alone, as without the option; the matrix stays off until the version's measurements show that it helps. Also for `--hold-school` and the hunters' school | 1 |
| `--school-debug-layers` | Give the lessons of Demo and i4sim the neighbor their teacher's steering answered, from the labs' debug layer AIDS, and teach a mind's attention to heed it beside the action (#633). Changes only minds' founders; a reflex founder and every lesson's action stay as without it. Off until the version's measurements show that it helps; not for `--hold-school`, whose pupils are reflex brains | off |
| `--school-boids` | Add a subject of Reynolds' flocks, "boids" (`watch_boids()`), of weight one to Demo's school, for the grazers' and the hunters' Demo pupils (#633). Also for `--hold-school`. Off until the version's measurements show that it helps | off |
| `--unschooled` | No school: the founder is a random brain | off |
| `--hunters NAME` | Add hunters, mutated copies of a pupil of `demo`, `dotio` or `i4sim`, or of a `random` brain. They belong to that school's tribe | no hunters |
| `--hunter-count N` | With `--hunters`: hunters at the start, 1 to 1,000 | 8 |
| `--habitat NAME` | `meadow` gives scattered rocks, `maze` gives alternating passages, `rift` gives a breakable gate to a second biome, and `open` reveals new terrain as the camera or creatures travel | meadow |
| `--frames N` | Close the window after N frames | no limit |
| `--seconds N` | No window: run N simulated seconds, 1 to 10,000,000, and print a census | the window |
| `--report N` | Simulated seconds between two lines of the census | 30 |
| `--record FILE.gif` | Film the run into an animated GIF and exit; `--seconds` is then the simulated time filmed | 120 seconds |
| `--speed N` | With `--record`: simulated seconds per second of film, 1 to 1000 | 4 |
| `--save DIR` | With `--seconds`: store the generation in `DIR` at every interval and at the end, as `evo-seed<seed>-<seconds>s.evo` | off |
| `--save-every N` | Simulated seconds between two stored generations | 60 |
| `--load FILE` | Start from a stored generation and skip school: in the window, in a film or without a window | school |
| `--observe DIR` | With `--seconds`: write what happens to `DIR`, made if missing, as lines of JSON ([observed runs](#observed-runs)). Not with `--tournament` or `--hold-school` | off |
| `--save-world FILE` | With `--seconds`: store the whole world at the end of the run. Not with `--duel` or `--load` | off |
| `--open-world` | Go on with the stored open world of this release, as `--load-world` does with a file | a new world |
| `--admit-graduates` | With `--open-world --seconds N --save-world FILE`, top up depleted schools after the run and before saving the next release world | ordinary play and saves follow the simulation |
| `--load-world FILE` | Go on with a stored world, in the window, in a film or with `--seconds N` for N more seconds without one. The seed, habitat, founders and shape are the stored world's, so it takes none of the options that set them; `--imitation` and `--experience` apply | a new world |
| `--imitation` | Creatures imitate their best fed neighbor during their life (not inherited) | off |
| `--experience` | Creatures reinforce exploratory movements that bring them food during their life | off |
| `--tools` | Add loose stones and wedge crafting to the rift. Combine with `--experience` for learning where to place a wedge | off |
| `--patches` | Food grows in three patches that wilt and sprout elsewhere; a creature smells food only as far as it sees, and hears calls across most of the meadow. In any habitat | off |
| `--settle` | Wood and stone appear, fed grazers carry them to camps of their tribe, and a line that finds fire keeps fires burning, which keep hunters off. By its fire a camp then finds building, farming, the wheel, smelting and the engine. In any habitat, with or without hunters and patches, and in a duel; not with `--tools` | off |
| `--crafts N` | With `--settle`: how many crafts of the ladder the world has, from 1 (fire alone) to 7. Use 4 for the wheel or 6 for the engine | 7 |
| `--diligence X` | With `--settle`: the founders' diligence, from 0 (never works) to 1 (works however hungry) | 0.675 |
| `--drift X` | With `--settle`: the standard deviation of the step a child's diligence takes from its parent's, from 0 (no line ever differs) to 1 | 0.05 |
| `--handicap NAME` | `deaf` or `mute`: with `--duel` the second creature's line, tribe 1, hears no call or never calls; in any other run every creature. Not kept in a code or a stored generation | none |
| `--code` | With `--seconds`: print the code of the living creature with the most children at the end | off |
| `--duel A B` | Found the meadow with two creature codes, each given as a code or a file, instead of schools | school |
| `--tournament A B C ...` | Run both legs of every grazer pairing and print the standings. Requires `--seconds` and also accepts `--seed`, `--habitat`, `--imitation`, `--experience`, `--tools` and `--patches` | off |
| `--brain` | With `--record`: keep a creature selected, the one with the most children, so the film shows a brain at work | off |
| `--hold-school FILE` | Hold the school of `--habitat`: a class per seed from `--seed` on, each `--seconds` long (900 unless given), examine each graduate and write the school's record to `FILE`. Takes `--school` or `--unschooled`, `--school-cells` and `--school-boids` for the founders and nothing else | off |
| `--classes N` | With `--hold-school`: the number of classes, 1 to 1,000 | 8 |
| `--exam-seconds N` | With `--hold-school`: the length of each of the exam's duels in simulated seconds | 600 |
| `--graduates` | Found the world from the graduates of the stored schools, a tribe per habitat's school, instead of the labs' pupils. No school is held, and the census counts the living per habitat's school. Not with `--school`, `--unschooled`, `--load` or `--duel` | the labs' pupils |
| `--stored-schools` | Print the schools of this release, a row per habitat: its graduates and what their exams came to. Takes no other option | off |
| `--no-bodies` | Creatures pass through each other, as before 2026-12-09: no parting after the moves. Not with `--tournament` or `--hold-school` | off |
| `--body-drift X` | A child's hue, pattern, size and elongation differ from its parent's by a random step of standard deviation `X` each, 0 to 1; size stays within 0.5 to 2 and elongation within 1 to 3. No rule reads hue or pattern, but size and elongation set a body's costs and speed (see the [README](README.md)), so the world differs with drift; a stored world takes it too. Not with `--tournament` or `--hold-school` ([issue 650](https://github.com/SMB-M87/Kinetra-Lab/issues/650)) | 0: every body is its founder's |
| `--temperament-drift X` | A child's boldness, curiosity and sociability differ from its parent's by a random step of standard deviation `X` each, 0 to 1, drawn after its body's genes; boldness stays within 0.5 to 1.5, curiosity within 0 to 1 and sociability within 0.5 to 2. They set the thresholds of the fixed jobs and the chance to explore in experience mode (see the [README](README.md)); a stored world takes it too. Not with `--tournament` or `--hold-school` ([issue 650](https://github.com/SMB-M87/Kinetra-Lab/issues/650)) | 0: every temperament is its founder's |
| `--evolve-mutation` | A line's mutation chance and strength evolve: at birth each of a child's two factors is its parent's times a random step `exp(0.2 N(0, 1))`, kept within 1/8 to 8, and its brain mutates with the world's chance and strength times them; its body and temperament drift by steps times its strength factor. A founder's factors are 1. The census shows the living's mean factors; a stored world takes it too. Not with `--tournament` or `--hold-school` ([issue 650](https://github.com/SMB-M87/Kinetra-Lab/issues/650)) | off: every line mutates at the world's rate |
| `--brain-kind reflex\|mind` | The kind of every brain of the world: `mind` gives each hidden unit a state that leaks toward its input with a time constant of its own, recurrent weights, its temperament and attention to the four objects nearest it as inputs, and the labs' schools teach minds; every founder of reflex brains becomes the mind that decides exactly as it does. With `--load-world` or `--open-world`, a stored world of reflex brains lives on as minds. A code or a generation of minds chooses `mind` without it. Not with `--tournament` or `--hold-school` ([issue 651](https://github.com/SMB-M87/Kinetra-Lab/issues/651)) | `reflex`, or `mind` for founders of minds |
| `--reward X` | Reward learning in a world of minds at rate X (0 to 1): food eaten, a child born and a fire's warmth reward a mind, whose critic and temporal-difference error change the output weights of the brain it decides with; not inherited. Needs `--brain-kind mind` (or founders of minds); also with `--load-world`, `--open-world` and `--speed-table`. Not with `--tournament` or `--hold-school` ([issue 651](https://github.com/SMB-M87/Kinetra-Lab/issues/651)) | off |
| `--movement glide\|body` | How every creature carries out its two movement outputs. `glide`, the rule of every world before: it pushes in its own frame up to a hard top speed and faces where it travels. `body`: it thrusts along a heading of its own against drag, stronger sideways by its elongation, and turns that heading within a turn rate, so it coasts, slips and carves (`kinetra::step_heading_body`, limits from `BodyScale`). With `--load-world` or `--open-world` a stored world of gliders lives on as bodies, and a stored world of bodies stays one without the option; `--movement glide` for it is refused. Also with `--speed-table`. Not with `--tournament` or `--hold-school` ([issue 652](https://github.com/SMB-M87/Kinetra-Lab/issues/652)) | `glide`, or `body` for a stored world of bodies |
| `--ecology pieces\|flow` | Where food comes from. `pieces`, the rule of every world before: food appears at free points. `flow`: a star lights a layer of plants that bear the food as fruit, under books of energy and grains ([ecology](README.md#ecology-a-star-and-plants)). Flow refuses `--patches`, `--settle`, `--habitat open` and `--save-world`, and is not taken with `--load-world`, `--open-world`, `--tournament` or `--hold-school`. Also with `--speed-table`, which then times the meadow alone ([issue 653](https://github.com/SMB-M87/Kinetra-Lab/issues/653)) | `pieces` |
| `--speed-table` | Print the ticks per second of wall time on one thread against the population: the meadow and a settling open world, each grown to 100, 300, 1,000 and 3,000 creatures at the lab's density (`evo::crowd_settings()`) and founded by the graduates of the stored schools. A row runs two simulated seconds, then is timed over `--seconds` (default 20). Takes only `--seed`, `--seconds`, `--brain-kind`, which times a world of minds, `--reward`, `--movement`, which times a world of bodies, and `--ecology`; run it in a Release build | off |

## What the window draws

Grazers are discs in their own color inside a rim of their tribe's color, brighter with more energy: their own color is the tribe's turned around the color wheel by their hue, the same at a hue of 0, and a marked body (its pattern) has a dark spot in its middle, wider the stronger the marking, with a light dot where they face. A round creature stands on four darker legs that swing as it walks, faster the faster it goes and still when it stops; a long one has two fins at its shoulders and swings its tail from side to side. Creatures are drawn between their last two ticks, so in slow motion they glide. A creature that went farther than its body's width in the last frame, as at a high UPS, has a dim line in its tribe's color from where the frame found it. Hunters are rings in their own color inside their tribe's around a dark core. A creature that calls has a pale circle around it, wider and brighter the louder it calls. Food is green, a patch is richer ground under it, and rocks and maze walls are gray. The two lines at the bottom left show the living grazers per tribe as `T0`, `T1` and `T2` when present, then the hunters, the grazers caught and the creatures calling. The graph at the bottom right shows the number of creatures over the last ten simulated minutes, with the hunters among them in red at the foot of each bar. In a settling world, wood lies as brown sticks and stone as pale squares, and a creature shows what it carries above its body. A camp is a round of trodden ground inside a ring in its tribe's color, with its pile as a row of wood above a row of stone, its hearth as a ring of stones and its fire as a flame that flickers; the ground in a fire's light is warmer. A hut is a brown house on a round of trodden ground, which is its shelter. A field is a round of dark soil inside a fence, with a sprout for each seed in it. A cart is a small bed between two wheels: at the edge of the camp's ground while it waits, and behind the grazer that pulls it. A kiln is a brick stack whose mouth glows while it works, under puffs of smoke; the ground its smoke lies on is gray inside a gray ring. Metal is a row of pale bars above the pile, and an engine is a pale body on a dark flywheel at the upper edge of its field. A creature that knows fire carries a spark on its back, so a find can be seen spreading. Three more lines count the camps, fires, huts, fields, carts out, kilns, engines, pieces of metal and pieces delivered, then the grazers that know each craft and their mean diligence, and name the latest event of the chronicle. A click on a creature makes the camera follow it and shows the reach of its senses, a line to the food it smells and its brain at work. Every sense, hidden unit and output (FWD, LEFT and CALL) is a square (orange positive, blue negative), and lines show the heavier weights. For a mind, a unit's square shows the state it holds and a small square to its right what it leaks toward now, so a slow unit visibly trails what is sensed; a slow unit, of a time constant of two decisions or more, is framed in green with its time constant to its left. A build without the runtime needs `--seconds`.

**The hand's toolbar.** On the top row of SETTINGS and DEBUG, right of where DEBUG ends whether or not it is shown, two buttons in cells of 64 by 24 pixels, `1 FOOD` and `2 FIRE`, in the style of those two: the selected one is filled in its tool's color, green or orange, and FIRE is dimmed where the world has no hearths. Under the pointer the selected tool shows what a right click would do: FOOD a green ring of the 2.5 units the food falls in; FIRE an orange ring of the camp radius around the camp whose cold hearth it would light, with RIGHT CLICK: LIGHT FIRE, or a dim small ring with NO COLD HEARTH HERE. After a fire attempt the top right says FIRE LIT or FIND A COLD HEARTH while FIRE stays selected. A touched run's lower statistics line ends with `TOUCHED BY HAND:` and the count of each tool used, such as `FOOD 12  FIRE 1`. Neither is drawn while the settings panel is open or a name is typed. The row's numbers mirror Kinetra's settings overlay, which keeps them private; a graphics test holds that the two do not overlap.

**Reading a call.** Select a caller to see lines to the living creatures that heard it at their last decision. A pale ring marks each listener and an arrow shows where it is moving. The brain panel counts the listeners under HEARD BY. Each listener uses the loudest call it received. You can pause to inspect the links.

## Films

`--record` draws the run as the window shows it, twenty frames per second of film at half the window's size, and writes each frame into a GIF with the lab's own writer: a color table per frame, and only the pixels that changed. Four simulated minutes at speed 12 are 401 frames of 640 by 400 pixels in about 6 MB and take some eight seconds to film (measured on 2026-12-05 with software rendering). The window is on screen while it films; where there is no display, SDL's offscreen driver films just the same (`SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1`), which is how the tests run it.

## Stored generations

Storage is off unless `--save` asks for it. A stored generation is a text file with a line per creature: its number, parent, generation, tribe, role, food (or prey), children, energy, age and its genome, every float as the eight hexadecimal digits of its bits, so a file reads back bit for bit on every platform. A generation with a body or a temperament that is not today's is version 4, whose lines end with the genes of each body (size, elongation, hue, pattern) and, for a temperament that is not today's, its boldness, curiosity and sociability; others are version 3, as before bodies had genes. A generation of minds is version 5: a line `brain mind 32 12 3 0` (kind, senses, hidden units, outputs and attention slots) takes the place of the layout line, and each genome holds a mind's 639 genes, followed by the genes beside the brain as in version 4; a mind's state is not kept, as a founder starts at rest. All three are read. A hundred creatures are about 310 kB. `--load` puts exactly those brains, one creature each and unmutated, in a fresh meadow, grazers first and hunters after: new places, new food and the energy of a newborn, because what is kept is who the creatures were, not where they stood. A file with brains of another layout is refused with the reason, so generations stored before the hunter senses and the call (format versions 1 and 2) no longer load. The layout line names the senses, hidden units and outputs. A handicap is not stored: pass `--handicap` again to a run that loads the file. Know-how is not stored either: a loaded generation knows nothing, as founders do, and has to find fire again. The lab keeps this storage itself until Lab has saved user data (issue 475).

## Stored worlds

A stored generation holds brains for a fresh meadow; a stored world holds the world. `--save-world FILE` ends a run without a window by writing all of it as text: the creatures with their brains, places, senses, traits and what they carry, the founders a rescue draws from, the food, the patches, the loose material, the camps with their piles, fires, huts, fields, carts, kilns, metal, engines and mines, the chronicle, the tally, the rocks, the walls, the rift's state, the squares of open terrain that were revealed, and the state of the six random streams. Floats are the hexadecimal digits of their bits and a random stream as the C++ standard prescribes for its engine: its last 624 words, oldest first. libstdc++ writes an engine otherwise, as the 624 words of its batch and its place in it, which libc++ cannot read, so `random_state.cpp` turns that into the standard's words, by undoing the twist that made the batch, and reads either form. A file is therefore the same, and goes on the same way, whichever standard library wrote or reads it. `--load-world FILE` goes on with it, in the window, in a film or without a window, and `World::restored()` is tested to go on tick for tick as the world that was never stored, in every habitat. A world of 107 creatures is about 590 kB. A world with a hand-lit fire is saved as version 3 with the extra count, and a world with food from the hand as version 4, whose food lines end with 1 for a piece of the hand and 0 for the others. A world with a body or a temperament that is not today's, or whose bodies or temperaments have drifted, is version 5: it holds what version 4 holds, the genes beside the brain of each founder and creature after its know-how and after its diligence, a word of eight digits per gene (size, elongation, hue, pattern, and boldness, curiosity and sociability for a temperament that is not today's; a word of fewer genes reads with the rest at their defaults), and a seventh random stream, from which bodies and temperaments drift. Other worlds use version 2. A world of minds is version 6: it holds what version 5 holds, with a line `brain mind 32 12 3 0` (kind, senses, hidden units, outputs and attention slots) in place of `senses 32 12 3`, a mind's 639 genes for each brain, and after each creature's learned brain the state of its mind, a word of eight digits per unit, a list that later parts of the mind append to: a word of fewer units reads with the rest at rest. A world of bodies (`--movement body`) is version 7: it holds what version 6 holds, with the line `brain reflex 32 12 3 0` for reflex brains, and each creature's angular velocity, in radians per second, after its facing, which is its heading. A world of gliders is written in the version it was written in before; a world read from a version before 7 under `--movement body` starts with every angular velocity zero. Evo reads all six versions, an older one with today's bodies.

A stored world does not hold the settings. They are the rules of the program that reads it, which is what lets the open world of a release live on under the rules of the release after ([issue 575](https://github.com/SMB-M87/Kinetra-Lab/issues/575)). Only what is the world's own shape is in the file and replaces the reader's: its habitat, the half extents it started with, whether it settles and has tools, and its patches. `--load-world` therefore takes the lab's own rules, those of `--patches` for a world with patches, and `--imitation` and `--experience` on top; a duel and a run from `--load`, which live by rules of their own, cannot be stored as a world.

## Observed runs

`--observe DIR` writes five files. Each `.jsonl` file holds one JSON object per line; a float is written as the shortest digits that read back as the same float, and `tick` counts from the world's beginning, so a stored world's lines go on from its own ticks. A field's meaning changes only with `format` in `run.json`.

| File | A line | Fields |
| --- | --- | --- |
| `run.json` | The run, once | `format`, `seed`, `habitat`, `settling`, `bodies`, `patches`, `hunters`, `crafts`, `diligence_drift`, `body_drift`, `temperament_drift`, `evolve_mutation`, `mutation_adaptation` (0.2 with `--evolve-mutation`, else 0), `imitation_rate`, `experience_rate`, `lifespan`, `tick_seconds`, `start_tick`, `start_seconds`, `observation_seconds` (60), `territory_cell` (8), and `tribes`: the names of the tribes by number |
| `lineage.jsonl` | A creature alive at the start (`present`), born (`born`), a founder that walked in as a rescue (`founded`), or one that died (`died`) | All: `tick`, `event`, `id`. Present, born and founded: `parent` (a founder is its own), `tribe`, `role`, `generation`, `know_how`, and for the present `age`. Died: `cause` (`starved`, `aged` or `caught`), `age`, `eaten`, `children`, `know_how` |
| `events.jsonl` | An event of the chronicle, as it happens | `tick`, `kind` (`camp_founded`, `craft_found`, `fire_lit`, `fire_out`, `built`, `camp_left`), `tribe`, `school`, and for `craft_found` and `built` the `craft` |
| `tribes.jsonl` | Every simulated minute and at the end, one per tribe and role that has lived | `tick`, `seconds`, `tribe`, `school`, `role`, `living`; since the line before `births`, `founded`, `starved`, `aged`, `caught`; the living's mean `energy` and `generation`, `max_generation`, and their mean mutation factors `mutation_chance` and `mutation_strength` (1 with nobody living). A grazer's line also has `knowing` (the grazers that know each craft), mean `diligence`, `territory` (the area of the 8 by 8 cells a grazer of the tribe stands in) and the tribe's `camps` and `fires` |
| `camps.jsonl` | At the same moments, one per camp | `tick`, `seconds`, `camp` (its place in the list, which changes when a camp is left), `tribe`, `school`, its center `x` and `y`, `hearth`, `fire`, `huts`, `field`, `carts`, `kiln`, `engine`, `mine`, `metal` and the `stock` of wood and stone |

Know-how is a list of craft names, in the ladder's order: `fire`, `building`, `farming`, `wheel`, `smelting`, `engine`, `mining`. A tribe keeps its lines once it is gone, with nobody living, so every tribe has a line in every observation.

## The census

The census of a run without a window lists the creatures and the grazers by school, the food, the mean and largest generation, and the mean energy. It also shows births, deaths by starvation and age, pieces eaten and rescues since the start, then the living hunters, the grazers they caught and the creatures calling, and last the living's mean mutation factors: `mut rate` for the chance and `mut step` for the strength, both 1 unless `--evolve-mutation` lets them change.
