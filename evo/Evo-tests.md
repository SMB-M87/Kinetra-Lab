# Evo: tests

What the tests of the Evo lab cover, case by case, and what they leave to measurement. The [Evo guide](Evo#tests) has the commands to start with.

## Table of contents

- [Commands](#commands)
- [Areas](#areas)
- [The meadow, the brain and the window](#the-meadow-the-brain-and-the-window)
- [Habitat schools](#habitat-schools)
- [Experience, the rift and tools](#experience-the-rift-and-tools)
- [Patches, handicaps and calls](#patches-handicaps-and-calls)
- [Settling](#settling)
- [One line](#one-line)
- [Explain cards](#explain-cards)

[Evo](Evo) · [Project overview](Project-overview) · [Documentation index](Home)

## Commands

```sh
cmake --build --preset dev --target kinetra_evo_tests kinetra_evo kinetra_evo_explain_tests
ctest --preset dev -R '^kinetra_evo'
cmake --build --preset graphics --target kinetra_evo_presentation_tests kinetra_evo
ctest --preset graphics -R 'kinetra_evo_graphics|kinetra_smoke:evo'
```

## Areas

Where each area is tested, before the cases one by one.

| Area | Where | What |
| --- | --- | --- |
| Brain, senses, meadow, hunters, schools, codes | `kinetra_evo_tests` (`kinetra_evo:`) | Behavior and recorded fingerprints of the rules |
| Crowds and the index of places | `crowd_tests.cpp`, `world_tests.cpp` | A crowd's settings, the same senses with the index as without, and two crowds' fingerprints from before the index (without bodies); the square under a point is the one its area reveals, and a copied terrain looks up its own. Kinetra's `kinetra_point_index` suite holds the index to `SpatialGrid` |
| Overlays | `overlays_tests.cpp`, `explain_tests.cpp`, `kinetra_evo_graphics:` | Each grid on a small world, the territory forgotten after a minute and at a restart, the same overlays for the same world, every overlay explained, and a legend row that hides its color when pressed |
| Observing a run | `observatory_tests.cpp`, `kinetra_evo_arguments:observe` | Every birth, death and event of the open world written once, an observation a minute, the same files twice, the world unchanged, a directory that cannot be written refused |
| The hand and speed | `open_world_tests.cpp`, `world_state_tests.cpp`, `application_tests.cpp`, `plants_tests.cpp`, `kinetra_evo_graphics:` | Food from the hand stays far from every creature and in a stored world; wood from the hand reaches a camp and a stored world (#1201); each play tool's three charges spend and refill by the world's time; stone from the hand reaches a camp and a stored world, of pieces and of flow, as version 9; a drought halves the growth of food and of the wild plants for its minute and is stored with the ticks it has left; the hand's hunters are stored with their count; a frame keeps where each creature stood for its trail, which the window draws; the window draws each creature between its last two ticks, paired by id, with a gait that follows the distance it went, leaning into its turn and swinging its tail |
| Movement | `movement_tests.cpp`, `world_tests.cpp`, `kinetra_evo_arguments:world` | A body's limits from size and elongation; full thrust reaches the top speed; left realized as centripetal acceleration within the turn rate and the rate beyond; the turn radius grows with elongation; a body at rest reverses its heading in bounded time; a world of bodies stored mid-turn goes on tick for tick, as version 7, minds too; a world of gliders read as bodies; a recorded meadow of bodies; a stored world of bodies stays one and refuses `--movement glide` |
| Ecology | `plants_tests.cpp`, `settling_tests.cpp`, `presentation_tests.cpp`, `observatory_tests.cpp`, `kinetra_evo_arguments:ecology-*`, `kinetra_evo_arguments:world` | A world of flow stored mid-life goes on tick for tick, also with sleeping squares and a working kiln, and damaged files are refused; the ledger's levels and flows; `ledger.jsonl`; The star's night, noon and lag; Arrhenius' doubling; growth by day and dieback by night; spread from a sown cell; no growth without grains; fruit only on ground; the books summed again every tick for ten minutes on seeds 1 to 3, with hunters and the hand, in the maze and rift, and in the settling open world; a recorded flow meadow; the refusals; sowing, field and engine growth, smoke, erosion and weathering; squares that sleep and wake; a kiln's smoke that pales a camp's ground; the layer at noon and at midnight, and the open world's |
| Bodies | `world_tests.cpp`, `body_tests.cpp` | Creatures pressed toward one point keep apart with bodies and pile up without; the meadow's fingerprint with and without |
| Genes beside the brain | `world_tests.cpp`, `code_tests.cpp`, `world_state_tests.cpp`, archive cases, `kinetra_evo_graphics:` | A recorded fingerprint of drifting hues and patterns over the unchanged meadow; bodies in codes, stored worlds and generations, old files read with today's bodies; hue and pattern read from a drawn frame |
| Stored worlds and generations | `world_state_tests.cpp`, `random_state_tests.cpp`, archive cases, `saves_tests.cpp` | A restored world goes on bit for bit; damaged files are refused with the reason; the run's store names entries by age and removes the oldest first |
| Settling, crafts, industry, diligence | `settling_tests.cpp` | Each craft's cost and effect, know-how, and four fingerprints |
| Habitat schools and the release's world | `graduates_tests.cpp`, `trials_tests.cpp`, `open_world_tests.cpp` | Graduates, exams, records, and the stored world under today's rules |
| The window | `kinetra_evo_graphics:` (`kinetra_evo_presentation_tests`) | Drawn frames read back; the hand, names and calls in a session |
| The program | `kinetra_evo_arguments:`, `kinetra_evo_duel`, `kinetra_evo_generations`, `kinetra_smoke:evo` | Options, refusals, duels, tournaments, films |
| Night and day | `night_tests.cpp` | The clock, the pack and its shelter, the moon, the chronicle and a world stored by night |
| One line | `ladder_tests.cpp`, `presentation_tests.cpp`, `explain_tests.cpp`, `kinetra_evo_arguments:one-line-ladder` | The ladder by pace.py's rule and at the measured times, the camera that follows the line and hands it over, the window's ladder, ring, names and first child, and the founder's name drawn from the seed |
| The river | `river_tests.cpp`, `ladder_tests.cpp`, `explain_tests.cpp`, menu cases, `test_ford.py` | The river's geometry and shortest walks, walls only the fords pass, stone only across, ACROSS learned and its control, the sixth rung, stored river worlds tick for tick, trips and `trips.jsonl`, camps on the near bank, the RIVER card |

## The meadow, the brain and the window

`kinetra_evo_tests` (cases `kinetra_evo:`) holds the cases below file by file, `kinetra_evo_graphics:` (suite `kinetra_evo_presentation_tests`) the window's, and the program's cases close the section. The tests of the world and of settling share `test_worlds.h`: a brain that steers to its attractor, one that acts exactly as asked, a small meadow without rocks, food or rescue, a cheap hash of what a tick changes, and a check that a restored world stays alike with the one it came from, every tick and every second.

### Brain and senses (`brain_tests.cpp`)

- **Bounds**: a brain's action stays within its bounds.
- **Learning**: learning lowers the error and leaves the call alone.
- **Mutation and seeds**: mutation, and a random brain that follows its seed.
- **Sectors**: the senses count by sectors.
- **Body frame**: the senses lie in the body frame.
- **Neighbors and obstacles**: they count by their gap.
- **Hearing**: the loudest call is heard beyond sight.
- **A turned scene**: the senses are the same in a turned and moved scene.

### Creature codes (`code_tests.cpp`)

- **Brain and role**: a code keeps the brain within half a step and the role exactly.
- **Again**: a code gives the same code again.
- **Decisions**: a decoded brain makes nearly the same decisions.
- **Wrapped code**: a wrapped code still reads.
- **Refusals**: a code that is not one is refused with the reason.
- **Another body** ([issue 650](https://github.com/SMB-M87/Kinetra-Lab/issues/650)): a code of another body is `EVO2-` and keeps it exactly, and today's body keeps its `EVO1-` code.
- **Damaged `EVO2-` codes**: they are refused.
- **Mutation factors**: a code of other factors keeps them exactly, and a code of the steps before reads with factors of 1.

### The meadow (`world_tests.cpp`)

- **Seeds**: the same seed gives the same meadow twice.
- **Fingerprint**: a seeded meadow keeps a recorded fingerprint.
- **Walls and rocks**: creatures stay between the walls and out of the rocks.
- **Account**: the account of births and deaths.
- **Starving**: a creature that does nothing starves.
- **Rescue**: an emptied meadow is rescued.
- **Refused settings**: invalid settings are refused.
- **Cost of calling**: a creature that calls pays for it.
- **Imitation**: it spreads foraging among random brains and leaves the brain as born alone.
- **Hunters**: a hunter smells, chases and catches a grazer, which feels it coming.
- **Roles**: lines keep their role, and the account counts the caught.
- **Hunters' rescue**: hunters have a rescue of their own.
- **The hand**: it scatters food on free ground around a point, above the food limit, off a maze's walls and on open land not yet revealed, and none outside a walled meadow.
- **Touches**: the same touches give the same world, and a touched world goes on another way.
- **Bodies**: the bodies case presses 2 and 100 creatures toward one point; with bodies no pair overlaps by more than a tenth of a body's width and they spread out, and without bodies they pile up.
- **Bodies' fingerprints**: the seeded meadow keeps a fingerprint with bodies and one without.
- **Drifting bodies** ([issue 650](https://github.com/SMB-M87/Kinetra-Lab/issues/650)): a seeded meadow whose bodies drift is still the recorded meadow, and its hues and patterns keep a fingerprint of their own.
- **Without drift**: every creature has its founder's body.
- **Mutation factors**: a line's mutation factors follow its temperament in the one list, read back exactly and are refused out of 1/8 to 8.
- **Adaptation**: they adapt by log-normal steps that walk a long line of descent to both bounds and never past them, and draw nothing without adaptation.
- **Own rates**: two lines of one brain whose factors differ 32 times have children whose brains and hues differ from their founder's by their own rates.
- **Without adaptation**: every creature keeps its founder's factors.
- **`--evolve-mutation`**: a seeded meadow with it keeps a fingerprint of the meadow and one of the factors.
- **Meadow of bodies**: a meadow of bodies is recorded on every platform.

### Schools (`school_tests.cpp`)

- **Lessons**: lessons lie within range, and the same lessons come twice.
- **Every teacher**: lessons come from every Demo scenario, every i4sim showcase and floor and every Dotio difficulty.
- **Restarting scene**: a restarting i4sim scene is built again.
- **A subject's cells**: the lab's own scene first, the same cells for the same seed, other cells for another, and a count of cells out of range refused.
- **First cells**: one cell is the lab's own scene, and a first cell of three teaches its start, lesson for lesson.
- **Founder of one cell**: it is the default to the byte of its code.
- **Variations**: they teach otherwise within range, and factors out of range are refused.
- **Curriculum**: it draws its subjects by weight and not by their lessons.
- **Pupil of Demo**: it imitates and then forages better.
- **Pupil of Dotio**: it imitates and ends below predicting zero.
- **Pupil of i4sim**: it beats zero on its own floors.
- **Census**: the census per tribe.
- **A run's founders**: one random brain without school, a hunters' founder that changes no grazer founder, and a schooled founder that is the pupil of its school's recipe and is reported once.
- **Debug layers** ([issue 633](https://github.com/SMB-M87/Kinetra-Lab/issues/633)): a Demo crossing and an i4sim junction watched with their debug layers give the same lessons with encounters added, each the slot of a moving object.
- **An encounter's slot**: it is the one `sense()` filled for that neighbor, none beyond the range, where nothing stands or at the attractor.
- **Reflex founder**: a reflex founder with the debug layers is the default to the byte.
- **Flocks** ([issue 633](https://github.com/SMB-M87/Kinetra-Lab/issues/633)): a scene of three flocks gives lessons within range, of boids without an attractor that sense only kin and the walls and turn.
- **Flocks again**: the same course gives the same lessons, held to a fingerprint recorded on every platform, and another seed others.
- **Flocks refused**: a course without time or with a count of flocks or boids out of range is refused.

### Schools on a thread (`school_run_tests.cpp`)

- **The seed's founders**: two runs of one seed at once, their threads interleaving as the machine pleases, give the founders of the seed.
- **Errors and leaving**: a run gives what its job threw, and its founders once; a run that is left stops at its next graduation.
- **Without a thread**: as on the web page, nothing runs before `wait()`, which then does the job with the same founders.

### Minds (`mind_tests.cpp`)

- **Converted reflex brain** ([issue 651](https://github.com/SMB-M87/Kinetra-Lab/issues/651)): it decides as before over 500 random senses, bit for bit.
- **Teaching**: teaching a converted mind is teaching its reflex brain.
- **Time constant**: a unit leaks toward its input by its time constant, `1 + 63 * min(g^2, 1)` (1 at 0, 64 from 1 and -1 on, even, about 1.9 a mutation step from 0).
- **Feeling**: a mind feels its temperament and the state of its units.
- **Learning in its life**: it learns on all but its time constants and recurrent weights.
- **Mutation**: it mutates with one draw per gene.
- **Food out of sight**: a slow unit keeps it turning for more than ten decisions where the reflex brain stops at once.
- **Converted world**: a world of converted minds without births, with imitation and experience, lives exactly as the reflex world.
- **Fingerprint**: a seeded world of minds with births keeps a recorded fingerprint.
- **Refusal**: a mind is refused in a reflex world.
- **Stored world**: a world of minds stored mid-life is version 6 and goes on tick for tick.
- **Mind state**: a short mind state reads at rest and a long one is refused.
- **Reflex world as minds**: a stored reflex world lives on as minds under `--brain-kind mind`.
- **Generation**: a generation of minds is version 5 and reads back exactly.
- **Code**: a mind's code is `EVO3-`, keeps each group within half a step of its own scale and encodes again to itself.
- **Attention (step 2), slots**: `sense()` fills the nearest objects in the sensor's frame, nearest first, the rest empty.
- **Attention, the same slots**: a creature and a teacher in the same scene get the same slots, and a decision through the index of places the same as `senses_of()`.
- **Attention, weights**: the weights are positive and sum to one, an empty slot weighs zero and nothing near gives a zero, finite value.
- **Attention, converted mind**: a converted mind with objects near still decides bit for bit.
- **Attention, school and life**: a school moves the attention genes along the gradient that differences of the error measure, and a life leaves them.
- **Attention, a hunter behind**: a mind whose query favours hunters turns its attention from its food to a hunter coming up behind it.
- **Attention, stored before**: a mind stored before attention (code, generation, world) reads with its attention zero.
- **Attention, fingerprint**: the recorded mind fingerprint is recorded again for the larger layout.
- **Debug layers, second target** ([issue 633](https://github.com/SMB-M87/Kinetra-Lab/issues/633)): a school's second target moves only a mind's query and keys, along the gradient that differences of the action's error plus the weighted distance of the attended value to the target object measure.
- **Debug layers, none**: a weight of zero, a life, a reflex brain and an empty slot take none, bit for bit.
- **Debug layers, the hunter**: a pupil taught toward the hunter heeds it more, and without a weight lessons with targets teach as lessons without.
- **Reward (step 3), one step**: one step of `reinforce()` moves the critic and every output weight by the temporal-difference error times its trace, the traces decay and add what was done, and a reflex brain is left alone.
- **Reward, turning left**: a mind rewarded at each meal for turning left at a patch turns left more after every meal, and without reward not at all.
- **Reward, refused**: reward is refused in a world of reflex brains.
- **Reward, born brain**: with reward a founder's learned brain differs from its born one only in its output weights, and a child starts at rest from its parent's born brain, not from what the parent learned.
- **Reward, stored**: a world with reward stored mid-life goes on tick for tick with its critics and traces.
- **Reward, no critic**: a world of minds without reward stores no critic and reads a step-2 state with a zero one.
- **Reward, fingerprint**: a seeded world with reward keeps a recorded fingerprint.

### Movement (`movement_tests.cpp`)

- **Scale** ([issue 652](https://github.com/SMB-M87/Kinetra-Lab/issues/652)): `BodyScale`'s drag and turn factors are 1 for the round body and grow with size and elongation.
- **Gliders**: `glide` is the default, and a glider never turns by an angular velocity.
- **Top speed**: a body under full thrust reaches its own top speed straight ahead, and a still one stays still.
- **Turning**: at speed half a left turn gives half the largest push as centripetal acceleration, measured on the velocity, and a full one the turn rate.
- **Turn radius**: the turn radius at full thrust and turn grows with elongation.
- **Reversing**: a body at rest reverses its heading on the spot within pi over its rate plus two turn times, for four bodies.
- **Stored mid-turn**: a world of bodies, of reflex brains or minds, stored mid-turn is version 7 and goes on tick for tick, and stays bodies under the rules of gliders.
- **Gliders read as bodies**: a world of gliders read as bodies starts with angular velocities zero.
- **Facing**: a stored creature with a facing of zero is refused.

### Bodies of other sizes (`body_tests.cpp`)

A scenario per claim of `BodyScale` ([bodies and ecology](Evo-bodies-and-ecology#concepts)), on a wide meadow with one creature that neither eats nor breeds:

- **The plain body**: size 1 and elongation 1 scale every rule by exactly 1, so every recorded fingerprint holds.
- **Kleiber**: mass 4 burns about 2.83 times as much at rest, mass 1/4 about 0.35 times; energy at birth and in store grows with mass.
- **Speed**: each body reaches its own top speed; a small one gets there sooner, and an elongated one gains less sideways and more straight ahead.
- **Lifetime**: of age alone a body lives its lifespan times mass^(1/4); of hunger alone it stores mass times as much and burns mass^(3/4) as fast.
- **Parting**: chasers of three sizes pressed toward one point keep apart by their own radii, to within a tenth of a plain body's width.

### Ecology (`plants_tests.cpp`)

- **The star** ([issue 653](https://github.com/SMB-M87/Kinetra-Lab/issues/653)): it is dark at night exactly, brightest at noon, warmest an eighth of a day later, and its rate about doubles for 10 K.
- **Plants**: plants grow by day and shrink by night, a sown cell spreads to its neighbors in a second and two rows up in three, plants without soil grains take no light, and fruit lies only on ground, at most one a cell, counted per cell as the world holds it.
- **A flow meadow's books**: they are summed again from the cells, the food and the bodies after every tick for ten simulated minutes on seeds 1 to 3, with hunters and the hand's food after, and in a maze and a rift with hunters, and equal what the world kept (energy outside bodies and grains exactly, the living's grains among them, bodies within 1e-9 of what flowed).
- **Death**: a death puts a body's energy and grains into the litter of its cell, and a starved one its grains only.
- **Dung**: a meal's grains beyond what the body holds drop as dung.
- **Litter**: a cell with a death's litter grows more plants within a minute than its twin without.
- **Food at the start**: it passes over cells where no point fits.
- **Founders' grains**: founders bring grains, and a creature with the energy to breed waits while it lacks the grains of a child.
- **A caught grazer**: it passes a quarter of its grains and energy to its hunter and the rest to the litter.
- **Pieces**: a world of pieces holds no grains in its bodies.
- **Fingerprint**: a flow meadow keeps a recorded fingerprint.
- **Refusals**: a world of flow refuses patches, a tick that is no whole share of a second, food of no whole quanta, and an open world whose cells do not divide a square.
- **A settling open world's books**: with hunters they balance every tick for ten simulated minutes on seeds 1 to 3, through squares that fall asleep and wake.
- **Sleeping squares**: an open world's squares with no creature near sleep, return their fruit and hold still, and a sleeping block wakes to grow on from its state.
- **Returned fruit**: it fills the plants up to capacity and the rest goes to the litter.
- **Sowing**: it puts its quanta into the field's cells of ground.
- **Fields and engines**: a sown field's cells grow twice as fast and an engine's four times.
- **Smoke**: it stops fruit except on a field and takes soil grains to the lost.
- **Erosion and weathering**: bare soil erodes, covered soil does not, and rock weathers at its exact rate.
- **Stored mid-life**: a flow meadow with hunters and a settling open world with sleeping squares, stored mid-life past the first weathered grain, go on tick for tick as the worlds that were never stored (the creatures, food and every count of the ledger each tick, the whole stored text each second) and store the same bytes again.
- **Damaged files**: a damaged version 8 (a version, kinds, a ledger that does not balance, cells that do not hold what it says, too few or too many cells, a negative amount, a cell neither ground nor rock, a missing stream, a block on a square not revealed) is refused with its reason.
- **Pieces under flow**: a world of pieces stores no kinds, grains or plants and stays one under flow's rules.
- **Flows**: the flows between two ledgers and each level's efficiency, none when the level below took in nothing.
- **Ledger**: the ledger's levels add up to its totals in a meadow with hunters.

### Ecology in a settlement (`settling_tests.cpp`)

- **A working kiln stored**: a settling world of flow stored with a working kiln has no marks until its first tick, then the original's, and goes on tick for tick.
- **Smoke**: a working kiln's smoke pales the soil around a camp and thins its plants under flow.

### Crowds (`crowd_tests.cpp`)

- **Density**: the crowd cases grow a world to a population at the lab's density.
- **The index of places**: at twelve decisions of a mute crowd of 400 with hunters and rocks, what every creature sensed through the index of places is what `senses_of()` finds among all creatures, bit for bit.
- **Fingerprints**: a hunted crowd with imitation and a settling open crowd, 300 creatures each, hold to fingerprints recorded with the passes over everything that the index replaced, without bodies.

### Groups (`clusters_tests.cpp`)

- **Groups** ([issue 631](https://github.com/SMB-M87/Kinetra-Lab/issues/631)): on the release's open world they are the creatures a flood over every pair within two sense reaches joins, counted by tribe and hunters, largest first, and more than one.
- **In the application**: the application finds them on its first frame, keeps them through half a second and finds them again past the second, and forgets them at a restart.
- **Jumps**: a jump ends a follow and centers on each group in turn, largest first and around again.
- **The map's point**: it wins over a jump in the same frame without moving the walk on.

### Overlays (`overlays_tests.cpp`)

- **Grid** ([issue 629](https://github.com/SMB-M87/Kinetra-Lab/issues/629)): a grid lies on whole cells of the area within the bounds and grows its cells until it stays within its limit.
- **Food grid**: it counts every piece once.
- **Light grid**: it marks exactly the cells a burning fire lights.
- **Calls**: a heard call links its listener to its living caller.
- **Energy share**: it lies within 0 and 1.
- **Territory**: it marks each tribe's grazers and forgets them after a minute.
- **Two runs**: two runs of a world give the same overlays.
- **In the application**: the application observes the territory every tick, forgets it at a restart and lists a row with a card per overlay.

### Observatory (`observatory_tests.cpp`)

- **The tally**: the open world of the release, observed for 70 simulated seconds, holds every birth, rescue and death by cause to the tally, every living creature to one line that brought it in, the events to the chronicle and the living of the last observation to the world's.
- **Twice**: the same world observed twice gives the same files byte for byte, and the world is the one that ran unobserved.
- **Refusal**: a directory that cannot be made is refused.
- **Sink**: one world observed for 130 s into an `ObservationFolder` and its copy into a sink in memory: every file's bytes equal the memory's text, the six files open in their order, and `close` comes once ([#1226](https://github.com/SMB-M87/Kinetra-Lab/pull/1226)).
- **Ledger**: a flow meadow observed for 130 seconds writes a ledger line a minute and at the close, whose flows add up to what the books took in and whose efficiency is null at night.
- **Pieces**: a world of pieces writes no ledger and names no ecology.

### Stored worlds (`world_state_tests.cpp`)

- **Bit for bit**: a world is run, stored and restored, both run on and are compared whole, bit for bit: a meadow with hunters, a maze with imitation and experience, a meadow of patches with a deaf line, a settling world with camps, know-how and a chronicle, a rift before and after its gate opens, with tools, and a settling open world with terrain a camera revealed.
- **Other rules**: a world restored under other rules keeps its own shape and takes the rules.
- **Snapshots** (SMB-M87/Kinetra#426): a world's [snapshot](Shared-diagnostics#snapshots) restores and goes on with the same fingerprints; one of another kind, or whose world is not the one stored, is refused; a new world's restores before its first tick and goes on alike.
- **Damaged files**: fourteen kinds of damaged file are refused with what is wrong.
- **The hand's food**: a stored world marks it as version 4 and goes on.
- **STONE's rule** (`open_world_tests.cpp`): the hand gives a camp under the point four pieces, again above what it asks for, nothing away from every camp or at a point that is not finite; the same touches give the same world.
- **DROUGHT's rule** (`world_tests.cpp`, `plants_tests.cpp`): a drought halves the pieces that grow in its minute and then ends; one runs at a time; one of no time or with a factor outside [0, 1] is refused, and one far too long for a run never ends. The plants' wild growth is halved and a sown field's is not; in a flow meadow the first second grows half, the minute less than nine tenths, and the minute after it nearly all, while the books balance every tick.
- **The hand's drought**: a world in a drought is stored with `hand droughts 1 drought_ticks n`, restores whole and goes on as the stored one does through the drought's end; a running drought without a count is refused.
- **HUNTERS' rule** (`world_tests.cpp`, `settling_tests.cpp`, `plants_tests.cpp`): a pack of three lands within 2.5 units, of hunters with a newborn's energy, counted in `hand_hunters` and not as rescued; outside a walled world, at a point that is no point or at the population limit fewer or none land; only a hunter founder makes one; the same releases give the same world. Its founder is not the world's, so once the pack died of age no hunter rescue brings more. A grazer resting in its lit camp is not caught by a pack beside it, which catches the same grazer without fire. Under `flow` the pack's bodies and grains are booked as imports and the books balance.
- **The hand's hunters**: a world the hand released hunters into is stored with `hand hunters 3`, restores whole with the hand's founder not among its own, and goes on as the stored one does.
- **The hand's stone**: a world it touched is stored as version 9 with `hand stones n`, restores whole and goes on as the stored one does; a line `hand` without a key reads zero, an unknown or repeated key is refused, and an untouched world is stored in its old version.
- **Drifting bodies**: a world whose bodies drift is version 5, keeps every body and goes on bit for bit, refuses a gene out of range and reads a body of fewer genes.
- **Version 4**: a world of version 4 reads with today's bodies, is written as it was and may drift from then on.
- **Mutation factors**: a stored world of other factors keeps them exactly, and files of the steps before read with factors of 1.

### A recorded run (`record_tests.cpp`)

`kinetra_evo_record` (SMB-M87/Kinetra#427), its own suite `kinetra_evo_record_tests`, without flags until #993 names them ([run records](Shared-diagnostics#run-records)):

- **Replay to a tick**: a world with hunters, recorded from its seed one tick a frame, replays to tick 240 with the recorded fingerprints through Kinetra's `replay()`, without an interpreter.
- **A divergence**: a replay that runs one tick too many at tick 50 names frame 49 and the reason `tick`, and does not pass.

### The run's store (`saves_tests.cpp`)

- **Names**: generations and worlds are entries under `evo/` whose names sort by a run's age, past a day of seconds and up to the largest padded tick.
- **Read back**: a world and a generation saved in a memory store read back as the same world and the same creatures.
- **Budget**: Evo's budget removes the oldest entry first, a generation or a world alike; a save into a store with no room says so with an empty name.

### Random streams (`random_state_tests.cpp`)

- **Text**: a stream turns into the standard's text and back at every place in its batch that matters, and draws the same 2,000 numbers after.

### Generations (`archive_tests.cpp`)

- **Bit for bit**: a grown meadow is stored and read back bit for bit.
- **Founding**: a generation founds a meadow of exactly its brains.
- **Damaged files**: twelve kinds of damaged file are refused with what is wrong.
- **Another body**: a generation of another body is version 4 and founds it again.
- **Mutation factors**: a generation of other factors keeps them exactly, and files of the steps before read with factors of 1.

### The release's world (`open_world_tests.cpp`)

- **Today's rules**: the release's stored world, read under today's rules, is the open, settling world of the graduates on the world's seed, a tribe of every school lives in it, and the file is byte for byte what the restored world writes.
- **Other rules**: it lives on under rules it is given.
- **Admission**: release admission cases check depleted and extinct tribes, a full population, deterministic arrivals and a round trip through the saved world.
- **A cold hearth**: the release world tests light a cold hearth, restore the saved intervention and confirm the world can run on.
- **The world's hunter**: the hunter stored with the release's world is a hunter whose file is byte for byte its code, and a pack of it lands beside a grazer without becoming a founder of the world (#910).
- **The hand's food**: it stays where no creature comes in the open world, even when the food is at its limit.
- **The hand's wood** (#1201): the hand gives the camp under the pointer the five pieces its rules name, a miss changes nothing, and a stored world keeps it.
- **Today's bodies**: the stored open world and the stored schools (`graduates_tests.cpp`) read with today's bodies and are written byte for byte as stored.

### Films (`film_tests.cpp`)

- **A decoder**: the GIF writer is tested against a decoder written for the test.
- **Frames**: frames read back exactly.
- **A still picture**: it costs little.
- **Many colors**: a frame with more colors than a table holds stays close.
- **A long frame**: it fills the dictionary and starts it again.

### The session (`application_tests.cpp`)

- **Without a window**: the session's `Application`: the camera's fit, ticks by UPS, pause and single tick, slow motion that runs at 1/4 in four times the frames exactly the ticks of a run at 1, selection, the history, restart and the debug rows.
- **A restored world**: an application and a session of a restored world go on from its tick, and a restart is that world again.
- **The hand**: the application scatters while paused and its status names the count.
- **Toolbar** ([issue 628](https://github.com/SMB-M87/Kinetra-Lab/issues/628)): the HAND label comes first and the tools' cells side by side after it, on the settings row from where the STATS cell after DEBUG ends, right of the explain guide's `?` ([issue 643](https://github.com/SMB-M87/Kinetra-Lab/issues/643), [issue 939](https://github.com/SMB-M87/Kinetra-Lab/issues/939)), clear of the brain panel.
- **The label and `?`**: a click on the label picks nothing and reaches no creature, and one on `?` is not the toolbar's.
- **Picking**: a tool's digit and a left click in its cell, its inset edge included, pick it, WOOD and STONE only where offered, while a right click on a button and a click beside the toolbar pick none.
- **Outside a settling world**: FOOD scatters, and FIRE, in debug mode, and STONE are refused.
- **The play hand** (#1201): FOOD, WOOD and STONE are offered in play, FIRE, DROUGHT and HUNTERS only in debug mode, and leaving debug mode puts FOOD back in the hand; WOOD and STONE leave the hand for FOOD once no camp is left, as after a restart.
- **WOOD** (#1201): the preview is ready on a camp, where a click gives it five pieces of wood, and WOOD and STONE wait for a settling world's first camp; WOOD spends its own charges and not FOOD's or STONE's, and an empty WOOD gives no wood and says so.
- **Charges** (#1201): each use of a play tool spends one of three; an empty tool does nothing and says so; one charge comes back per ten seconds of the world's time, each tool apart, the rest kept for the next and nothing banked while full, whatever the speed, and a step while paused refills by one tick; a restart starts with a full hand and forgets the charge being filled.
- **DROUGHT**: offered in every world; its preview has no ring and is ready anywhere; a click starts one drought, counted, with the countdown DROUGHT 60 S, after which the preview says A DROUGHT RUNS and a click changes nothing; the countdown rounds up and goes when the drought ends.
- **HUNTERS**: offered only once the hand was given a hunter founder, which must be a hunter; its preview is the ring the pack lands in with its size, or NO ROOM HERE outside the meadow; a click releases three, counted as HUNTERS 3, with no hunter founder added to the world; a restart keeps the hand's founder. Where it is dimmed, in a stored world without a hunter founder (`--load-world`), its button has the card that says why (`evo.hand.hunters_absent`), and where it is offered, as in the release's world with the hunter stored beside it (#910), the tool's own card. The drought's countdown has its card at the top right, below the frame-time graph while that shows (`explain_tests.cpp`).
- **STONE**: the preview names the camp a click would give to, and NO CAMP HERE elsewhere, where a click changes nothing; a click gives the camp four pieces, and the touched counter and the status name them.
- **FIRE's preview**: in the release's world FIRE's preview names the camp a click would light without changing the stored world, the click lights it, the preview then finds none, and FOOD scatters again.
- **Counter**: the touched counter names each tool.
- **Touch**: a tool button's start or a tap on the toolbar picks as a digit key or a click does.
- **Naming** (with `presentation_tests.cpp`): the naming tests cover reselection, restart, loading a world, submitting and canceling text, and the name drawn beside the creature.
- **Trail**: a frame at sixty times real time keeps where each creature stood when its ticks began.
- **Smooth drawing** ([issue 652](https://github.com/SMB-M87/Kinetra-Lab/issues/652)): at a fraction of a tick every creature is drawn on the segment between its last two ticks, at the clock's share, checked against a copy of the world that runs the same ticks.
- **A newborn**: one born in the last tick is drawn where it is.
- **Pairing**: the pairing holds when a death shifts the indices.
- **No tick**: a frame that runs no tick moves on along the same segment.
- **Paused and resumed**: a paused frame draws each exactly where it is, and a resumed one and a restart start from where they stand.
- **Id order**: a world keeps its living in strictly increasing id order through births and deaths, which the pairing relies on.
- **Gait**: a gait's phase stands still at rest, turns twice as far for twice the distance, grows with size, and follows the distance drawn from frame to frame for every creature, which loses it when it dies.
- **Lean**: a lean is zero going straight, grows with the turn and keeps its sign.
- **Swing**: a swing follows the angular velocity.
- **Bodies and gliders**: a body leans by its speed times its angular velocity, and a glider by its change of velocity over a tick.
- **Turning both ways**: the window draws two bodies turning opposite ways leaning and swinging each its own way, with one tick a frame and two, and one going straight with neither.
- **Flows**: the application keeps the flows of each whole minute of a world of flow, from a whole minute on, also for a world restored mid-minute, and none for pieces.

### The window (`presentation_tests.cpp`)

- **A drawn frame**: `kinetra_evo_graphics:` (with an OpenGL context) reads a drawn frame back: a creature in its tribe's color, a hunter's ring and dark core, nothing outside the walls, and a click that opens a brain.
- **Film**: a graphics case films a session and checks the file and what the film did to the session.
- **The hand**: a right click in the window scatters under the pointer.
- **Touch controls**: a graphics case draws them only while touch is the device, and the open statistics sheet across the bottom over them.
- **The sheet's own** (#1200): on the desktop the hand's ring and the drought's frame stay off the open statistics sheet; the case moves the system's cursor (`warp_on_desktop`), since `render` reads the real mouse.
- **A session**: a session test presses 2 and right-clicks a cold hearth, then clicks FOOD's button, which selects no creature under it, and scatters, all while paused.
- **DEBUG shown**: a graphics case reads a drawn frame with Kinetra's SETTINGS and DEBUG in their button color, the selected FIRE in orange, and the insets between the HAND label and FOOD dark, so no cell covers another; in debug mode an unselected FIRE, a narrow cell, shows its orange swatch, a selected STONE is filled grey, and the row is dark after its last cell.
- **A drought drawn**: a graphics case starts one with 5, in debug mode, and a right click, picks FOOD again and reads the countdown at the top right and the bar along the foot of button 5, in the drought's color, and with the picked look its band at the window's left and right edges; before it none of them shows.
- **Hunters drawn**: a graphics case picks HUNTERS with 6 in debug mode and reads its button filled in the hunters' red, which it was not before; a right click releases the pack. The preview's ring follows the window's own pointer, which a test does not move, so `application_tests.cpp` holds it.
- **Trail**: the window draws the trail in the tribe's color.
- **Gait**: the legs swing in a trot and a long body's tail bends, and a frame shows the legs where the gait swung them.
- **Lean and swing**: a lean shifts the body over limbs that stay, a swing bends a long tail out of the turn on top of the gait's sway, and a frame shows a turning body shifted into its turn and a long one's tail where its swing bent it.
- **Hue and pattern**: the window draws a creature in its hue with its tribe as a rim and its pattern as a dark mark, read from a frame, and turns a hue around the color wheel.
- **Slow unit**: the window frames a slow unit.
- **Attention**: the window draws the attention line and lists the slots.
- **Reward**: the window flashes the brain panel green after a meal.
- **Overlays**: FOOD is drawn over the ground and hidden and shown with a press on its legend row, and the legend folds with a press on its title.
- **Flows panel**: it keeps above the statistics' highest line in every kind of world and hides in a low window, shows nothing before the first whole minute, bands as tall as `flows_band()` says with the light's the tallest, the litter's and the heat's bars, nothing under pieces, and starts again at a restart.
- **Kiln smoke**: a working kiln's smoke is drawn in the open world.
- **The layer**: the layer is drawn at noon and at midnight.
- **The hand's ring and the OS cursor**: two cases warp the real cursor, which on Windows every process on the desktop shares. So every `kinetra_evo_graphics:` case holds ctest's `RESOURCE_LOCK os_cursor` and they run one after another, and `warp_on_desktop` requires each warp target on the window's display, a 1024×768 desktop as on a GitHub Windows runner; the corner case's window is 960×600 for that ([#1208](https://github.com/SMB-M87/Kinetra-Lab/pull/1208)). To reproduce such a race on Linux, run with `SDL_VIDEODRIVER=x11` on one shared `Xvfb :N -screen 0 1024x768x24`; the presets' `offscreen` driver hides it.

### The program (`../CMakeLists.txt`, `*.cmake`)

- **`kinetra_evo_arguments:`**: it checks the program's refusals and a census with hunters, `kinetra_evo_arguments:speed-table` among them.
- **`kinetra_evo_graphics_cursor_lock`** (`cursor_lock.cmake`): fails when an Evo graphics case lacks `RESOURCE_LOCK os_cursor`.
- **`kinetra_evo_arguments:school-cells`**: the option and its refusal.
- **`kinetra_evo_arguments:world`** (`world.cmake`): it stores a world with the program, goes on from the file and compares the result, byte for byte, with one run of the whole time.
- **`kinetra_evo_arguments:world`, bodies**: it stores a meadow of bodies, loads it on as bodies and refuses `--movement glide` for it.
- **`kinetra_evo_arguments:world`, flow**: it stores a world of flow with the program, goes on from the file byte for byte as one run of the whole time and refuses `--ecology pieces` for it.
- **`kinetra_evo_arguments:one-founder-regrowth`, `one-founder-food-limit`**: the sparse meadow of one line grows 2 pieces a second and holds at most 160.
- **`kinetra_evo_arguments:one-founder-flow`**: under `--ecology flow` the food line of one line names only the 60 pieces at the start, since the plants bear the rest.
- **`kinetra_evo_arguments:save-world-of-one-founder`**: `--save-world` refuses a world of one line, which a stored world would not keep.
- **`kinetra_evo_arguments:one-founder-pace`** (`one_founder_pace.cmake`, `slow`): on seeds 1 to 10, a family of 8 to 20 at minute four on 6 or more, FIRE within 240 s and a HUT within 600 s on 9 or more, and no line lost before the first night.
- **`kinetra_evo_arguments:open-world`**: it runs the release's world through the program.
- **`kinetra_evo_arguments:observe`**: it observes a settling meadow through the program.
- **`kinetra_evo_arguments:no-bodies`**: it runs the program without bodies.
- **`kinetra_evo_arguments:evolve-mutation`**: it runs the program with the option and checks the census's columns.
- **`kinetra_evo_arguments:school-debug-layers`**: it runs the option, which `--hold-school` refuses.
- **`kinetra_evo_arguments:school-boids`**: it runs Demo's school with its subject of flocks and counts its lessons.
- **`kinetra_evo_arguments:reward`**: it and its refusals run the option.
- **`kinetra_evo_arguments:ecology-load-world`**: it refuses `--ecology flow` for the release's world of pieces.
- **`kinetra_evo_arguments:ecology-*`**: they run the option and its refusals.
- **`kinetra_evo_arguments:tournament`** (`tournament.cmake`): it compares both legs of each pairing to separate duels and checks scoring, ties and input validation.
- **`kinetra_evo_generations`** (`generations.cmake`): it runs the program twice, storing and then loading.
- **`kinetra_evo_duel`** (`duel.cmake`): it prints a creature's code and duels it, once as text and once from a file, against itself.
- **`kinetra_smoke:evo`**: it runs the window for 120 frames.
- **`kinetra_smoke:evo-record`**: it films six simulated seconds into the build directory.
- **`kinetra_smoke:evo-open-world-hunter`** and **`kinetra_smoke:evo-load-world-no-hunter`**: the release's world in a window gives the hand the hunter stored with it, and the same file loaded as any stored world gives none (#910).
- **The launcher's row**: it is tested with the launcher ([its tests](Launcher#tests)): all ten configurations, HABITATS, the same meadow as this program's recipe gives, and the settlers as `--seed 1 --settle`.

Not covered: how well a whole curriculum teaches, and how evolution goes over long runs; both are watched, not asserted.

## Habitat schools

### Graduates (`graduates_tests.cpp`)

These are the school cases of a habitat, with one in `school_tests.cpp`.

- **The graduate of a class**: the living grazer with the most children, the oldest of equals, as its code holds it, and none where only hunters live.
- **An exam**: six duels and three trials each, which a walker wins from a sitter and a sitter loses, with the food of the trials' own sum.
- **A class**: it pairs its graduate with the founder of its own line and is the same class every time.
- **A school** (the case in `school_tests.cpp`): it holds a class per seed from that seed's founders and reports each.
- **A record**: it reads back as written, also with Windows line ends, and thirteen kinds of damaged record are refused with what is wrong.
- **Totals**: the totals of a school's exams.
- **The stored schools**: one for every habitat, each of eight examined graduates of the classes 1 to 8 that outlive their pupils.
- **A world of graduates**: its founders are one per graduate, a tribe per school and a school in turn, which give the release's world twelve creatures of each school.

### Trials (`trials_tests.cpp`)

- **The exam's parts**: the duel and the foraging trial the exam is made of.

### The program (`hold_school.cmake`, `../CMakeLists.txt`)

- **`kinetra_evo_arguments:hold-school`**: it runs the program: two short classes, the record it writes, a graduate from it in a duel, and a record that cannot be written.
- **`kinetra_evo_arguments:stored-schools`**: it checks the row of each of the four schools.
- **`kinetra_evo_arguments:graduates`**: a world of graduates: no school held, and a census column per habitat's school with twelve in each.

What a school is worth is measured, not asserted: [the findings](Evo-findings#habitat-schools).

## Experience, the rift and tools

### Experience, the rift and crafting (`world_tests.cpp`)

- **Experience**: reward after a meal, and the birth genome.
- **The rift**: sustained contact, expansion, the food cache, and crossing the gap.
- **Crafting**: preference after feedback across four seeds, material conservation, and gate opening through tool use.

### The window (`presentation_tests.cpp`)

- **The second biome**: the camera and rendering of the rift's second biome.
- **Work sites**: the visible work sites of crafting.

## Patches, handicaps and calls

### Patches, handicaps and calls (`world_tests.cpp`)

- **Patches**: food grows only inside its patches, a piece for each in turn.
- **Sprouting**: a patch sprouts elsewhere, clear of rocks and walls, exactly when it has grown its pieces, and leaves them behind.
- **A maze**: patches in a maze.
- **The regime**: the regime of `--patches` in every habitat.
- **Refusals**: refused patch settings.
- **Deaf**: a deaf creature's hearing senses stay zero beside a listener that hears the same caller.
- **Mute**: a mute creature makes no call and pays for none.
- **Lines**: lines keep their handicap through births and rescues.
- **Calls**: the call cases check the source of the loudest heard call and the absence of a source for silence and deafness.

### The window (`presentation_tests.cpp`)

- **A patch's ground**: a graphics case reads a patch's ground back from a drawn frame.
- **A caller**: a graphics case reads the selected caller’s link and the listener’s movement arrow from the frame, including a deaf creature within range.

### The program (`../CMakeLists.txt`, `*.cmake`)

- **`kinetra_evo_arguments:patches` and `kinetra_evo_arguments:handicap`**: they run the program with each option.
- **`kinetra_evo_duel`**: it also duels a code against its deaf twin among patches.
- **Tournament**: the tournament case plays its legs among patches.

The value of calls is [measured](Evo-findings#calls).

## Settling

### Settling (`settling_tests.cpp`)

- **Pieces**: pieces appear in turn up to their limit and only in a settling world.
- **A camp**: a fed grazer gathers two pieces, founds a camp where one fits, delivers, and stops when the camp wants no more.
- **A try**: a try uses the wood of a lighting and catches with its chance, and a find enters the chronicle.
- **A fire**: it burns its pile down at its rate and goes out, and a camp is left with its tribe.
- **In the light**: a grazer in the light that a hunter neither smells nor catches and that rests at half the cost, beside the same grazer caught without fire.
- **The walk to the fire**: with a hunter in sight.
- **Learning fire**: fire is learned in the light of the tribe's own fire and by no other tribe.
- **A child**: a child is taught by its parent.
- **Death**: pieces are dropped at death.
- **Refusals**: refused settings.
- **Huts**: for the later crafts, huts are raised while the fire burns, on sites of their own and from the wood beyond half a pile.
- **The next craft**: a try at it uses its material and catches with its chance.
- **The walk to a hut**: with a hunter in sight and no fire, and the hunter that does not smell the grazer there.
- **Sowing**: a sowing costs its energy, and seeds ripen into food on the field.
- **A cart**: taken out at the camp, the larger load it carries, and the cart left there when nothing is to fetch.
- **Fetching**: a piece is fetched with a cart from as far as food is smelled, and on foot only from sight.
- **A camp's crafts**: they are learned in its light.
- **A kiln**: for industry, a kiln is built on a site of its own, a piece of metal for every six seconds of its work until the store is full, and one stone and one piece of wood for each, so that nothing delivered is unaccounted for.
- **Smoke**: food does not grow in the smoke of a kiln that works, except on a field, and grows there again when the kiln stands still.
- **An engine**: made of metal, it sows with no grazer on the field, ripens the field faster than a field without one can, wears out a piece of metal for every four sowings, and is not made where a kiln makes no metal.
- **Diligence**: the energy a grazer works from, a child's step from its parent's value within the bounds, lines that all keep the founders' value without drift, and the census of it.
- **Fingerprints**: four are recorded: of a world with fire alone, of one with the ladder up to the wheel and of one with the whole ladder, all without drift, and of one where diligence evolves.
- **Fire's scenarios**: they hold on four seeds each.

### The window (`presentation_tests.cpp`)

- **Drawn frames**: three graphics cases read a camp's ground, hearth, flame and light, a village's huts, shelter, field and waiting carts, and a kiln, its glowing mouth, its smoke on the ground and an engine, back from drawn frames.

### The program (`../CMakeLists.txt`)

- **`kinetra_evo_arguments:settle`**: it runs the program with the option.
- **`kinetra_evo_arguments:crafts`**: with a ladder of one.
- **`kinetra_evo_arguments:diligence`**: with a fixed diligence.
- **Refusals**: `crafts-alone`, `crafts-none`, `drift-alone`, `diligence-high` and `drift-negative` check the refusals, and `kinetra_evo_arguments:settle-tools` the refusal with `--tools`.

Not covered: what the crafts, industry and diligence are worth, which is [measured](Evo-findings) and not asserted, a cart drawn behind its puller, and the puffs above a kiln.

## One line

### The ladder and the line (`ladder_tests.cpp`)

- **Rungs**: each rung has its name and its event (a camp founded, a fire lit, a hut raised, a field laid out), and no other craft is a rung; each built craft is told in its own words, a cart as a cart (#1007).
- **The ladder**: on seed 1 it marks each rung in the tick of its first sign, as `tools/evo_observe/pace.py` reads the chronicle; it keeps a rung once reached, and starts over with a world that starts over.
- **The world**: a settling meadow of one founder without rescue or hunters is ONE LINE (`configuration_of`), and only such a world follows itself or keeps a ladder.
- **The name** (#1050): the seed names the founder, the same name for a seed on every platform (seed 1 YARA, 2 DARA, 3 LENA, 7 VERA, 20 ADA), seeds 1 to 20 give at least 15 names, the list holds short capitals apart from BO and the hand-over names, and drawing the name leaves the world's run as it was.
- **Following**: the founder is followed by its seed's name from the first frame, zoomed in, without its brain panel; its first child is BO in the tick of CHILD; when the followed creature dies, the camera follows the oldest living grazer, named from the list, TOLA then KAI; a restart takes the line up again from its founder, named by the next seed.
- **The user's camera**: a click, the lock button or a pan hands the camera to the user, and no hand-over follows, also when the creature the user clicked dies.
- **The measured times**: the window's line on seed 1 reaches CHILD, CAMP, FIRE, HUT and FIELD at the times and generations of [findings](Evo-findings#a-sparse-meadow-for-one-line).

### Night and day (`night_tests.cpp`)

On one line, and on a short day of 4 s and night of 2 s so a case sees several ([night and day](Evo-habitats#night-and-day)):

- **The clock**: night falls after the day's seconds and lasts the night's, again each day; the seconds left round up, and the days and nights count from 1.
- **Nothing before it falls**: a world without nights has no night and no pack, and one line is the world it was before nights until the first nightfall.
- **The pack**: it walks in at the edge at nightfall and leaves at dawn; it is the set number, or one draw per grazer, at least one and at most the limit, the same for a seed; a full world gets an empty pack.
- **Its hunters**: they pay no energy and have no children; a hunter the hand releases pays and stays, also after a restore.
- **Shelter**: a fire's light keeps the pack off, unless the night is unsheltered, when seed 5's family of three is taken before dawn.
- **The moon** alternates by seed and changes no rule; **the chronicle** tells each nightfall whether a fire burned, and a line the night took.
- **Refusals**: a night with hunters of the world's own or under flow.
- **Stored by night**: the world keeps its pack and its clock and goes on through dawn and the next nightfall tick for tick.

### The window (`presentation_tests.cpp`)

- **The hidden brain panel**: while the line is followed, a click where the panel would sit reaches the world: it opens no name draft and toggles no lock; once a click chose the founder, its panel takes the pointer again.
- **Whose line it is** (#1050): a chronicle line is told of "Yara's line" on seed 1; other worlds keep their tribes' names.

### Explain cards (`explain_tests.cpp`)

- **The seed's name on screen** (#1050): in the first frame seed 1's founder is drawn as YARA with its name and ring, and the chronicle is drawn in this world.
- **The pieces**: the ladder's chips, the ring and the names have cards, the first child's mark has its own, and a click on the creature it shows opens that brain.
- **The top row**: the chips follow the hand's toolbar, stay inside the launcher's smallest window and a large one, narrowing there and leaving out their times, and keep clear of the drought's countdown, which goes under the top row.

### The program (`../CMakeLists.txt`)

- **`kinetra_evo_arguments:one-line-ladder`**: `--seed 1 --graduates --settle --one-founder --seconds 30` prints the ladder of the measurement.

### The river (`river_tests.cpp`)

On the river map ([habitats](Evo-habitats#habitats), [#1121](https://github.com/SMB-M87/Kinetra-Lab/pull/1121)):

- **The geometry**: three walls with a narrow ford above and a wide one below, the stone field in line with the narrow ford; the shortest walk on one side is the straight line, across it goes through a ford and never beats the straight line, a straight line through the wide ford is the shortest walk, and a walk is as long both ways; a meadow too small for two fords and a far bank refuses the river.
- **The world**: it names its habitat, has the river as its one obstacle and the ACROSS rung; it starts with the hearth's stones near the founder and grows stone only across; no creature stands in the river outside its fords over 120 s (seed 3); every camp lies on the near bank.
- **ACROSS**: on seed 1 a line brings stone across by 300 s, its camp keeps a ford and its grazers learn ACROSS at the fire, and each trip ends across with directness at most 1; under `--no-across` a line still crosses but no grazer learns the ford; the ladder's ACROSS is the tick of the `crossed` event.
- **Stored**: a stored river world keeps its river and its camps' fords and fingerprint, and goes on tick for tick, also when stored while a grazer brings stone back across.
- **Trips**: the same seed walks the same trips; a trip that keeps its path walks from the near bank to the stone it picked up across, in at most `trip_path_limit` points; an observatory writes one line per trip with what `ford.py` reads. No case reaches the eighth trip of a generation, the bound on kept paths: a run makes at most 5 per generation.

Elsewhere: `ladder_tests.cpp` counts the rungs per habitat, six on the river and five on the others; `explain_tests.cpp` holds that every world has its cards and ACROSS only on the river; the launcher's `menu_tests.cpp` holds the RIVER card at the start of Evo's second page; the recorded fingerprints of meadow, maze, rift and open and the stored schools hold every other world unchanged.

## Explain cards

### Explain cards (`explain_tests.cpp`)

`kinetra_evo_explain_tests` (cases `kinetra_evo_explain:`, [explain_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/explain_tests.cpp)) runs a session of every world the launcher starts, from random founders or the stored open world, without a window, and requires that nothing on screen lacks a card of the [cards page](Evo-docs-cards).

- **When**: nothing lacks a card at the start, with the statistics, every layer, the frame times and the debug menu's LAYERS open, and with the settings panel open.
- **The configuration**: its name and card for the launcher's settings and a mix of options.
- **The top row**: the `?` button, the hand's toolbar and the habitat's title apart on the top row in the launcher's smallest window and a large one; the toolbar holds SETTINGS, `?` and STATS, DEBUG between `?` and STATS in debug mode only, and the hand's row starts right of them, in play and in debug mode, where the row holds six cells ([issue 939](https://github.com/SMB-M87/Kinetra-Lab/issues/939), #1200, #1201).
- **Cards that send to a tool** (#1201): a card that sends the player to a hand tool names its digit, and says debug mode for a tool play does not offer.
- **The statistics sheet** (#1200): every world shows no sheet, census, generation, graph or chronicle until STATS, then all of them with their cards; STATS, the sheet's `×` and STATISTICS open and close it on a phone (390x844, 844x390) and on the desktop (1280x800, 640x480), and the sheet never reaches STATS; on eleven phone sizes it lies at the bottom across the width, clear of the map in portrait, and drops whole lines on a short screen, never the time and the generations; on a phone it covers the touch controls, and a tap or hold on it, also over a tool button, places, picks and chooses nothing; on the desktop a right click or a drag that starts on it uses no tool and moves no camera, and the open world keeps its map and its presses above it.
- **A first start**: with the launcher's memory or without, no tour and no hint strip; `?` leaves the world running and follows no creature (#938).
- **Followed creatures**: a followed grazer and hunter with their brain panel, ring, reach and goal.
- **Debug layers**: each on its own and all together, under which a creature keeps its own card.
- **Inside outlines**: food inside a followed creature's SENSES circle and reach, and a rock inside TERRAIN's outline, keeping theirs.
- **The reach**: keeping its card over a patch of food.
- **A caller**: with its listeners and HEARD BY.
- **A name**: and the line while one is typed.
- **A mind**: its attention, and its surprise while rewarded.
- **A camp with every craft**: made by editing a camp and a grazer of the stored open world rather than by a long run, where each ground (smoke, firelight, the camp's ring, a hut's shelter, a field) keeps its card over the ground beneath it and each piece (pile, hearth, fire, huts, kiln, mine, engine, carts) its own over its ground.
- **A grazer's spark, cart and load**: keeping their cards over and beside its body.
- **A shaded square**: of the open world, keeping its card over the open ground, and a rock on one its own.
- **A rift grazer**: its stones and wedge keeping their card above its body, given by editing its line of the stored world.
- **The debug menu**: a card for every row.
- **Overlays**: with OVERLAYS open and every overlay on, their cells, lines and legend.
- **Play by touch, cards**: in three windows and two worlds the touch controls and the tools' names beside them have cards and go at a key, and the open statistics' lines lie on the sheet over them; the sheet's lines keep their start when a statistic changes width (#1156).
- **Play by touch, controls** (#1075): a drag pans by mouse and by touch, a still click follows, no arrow key, WASD or gamepad button pans, a tap drops food only while a finger holds the FOOD button, and a tap on `?` is the guide's and leaves the followed creature.
- **Pointer only** (#1075): no arrow key or gamepad button walks the settings to a row, a click does; no card and no settings row names WASD, the arrow keys, a gamepad or a stick; a mouse drag from the meadow keeps the grabbed point under the pointer while it crosses the debug menu; a click held a moment picks a hand tool at its release, and a drag from the toolbar picks and pans nothing.
- **One finger, three things** (#1053): on a phone a still hold of 0.4 s on the meadow gives the camp there wood, once; a hold over a creature places there, and its lift selects nothing and clicks nothing; a quick tap selects; a drag moves the camera by its travel past the slop and places nothing; a finger that held, then moves, pans nothing; a hold on a tool button, its name or the top bar places nothing; a right mouse drag pans nothing and the right click places.
- **Taps on the overlays** (#1053): the map's `-` folds it to its title and `+` opens it again, the legend's title, SETTINGS, DEBUG MODE, DEBUG, RUNNING and SINGLE TICK each take a tap.
- **A drag from a control** (#1053): one that starts on the map's title, NEXT GROUP, the HAND toolbar or the brain panel moves no camera.
- **One placement per finger** (#1053): a finger that lands beside a held tool button places once, also when it then rests; two fingers that place in turn each place once, and the first, still down, places and pans nothing more.
- **No hold where none counts** (#1053): after a pinch, after a focus loss (the 0.4 s start again) and in explain mode a hold places nothing.
- **Time keys**: Space pauses and RUNNING goes off, T runs exactly one tick and stays paused, V halves the speed, and Space runs the meadow again.
- **The open world's map, cards**: in a large and a phone-landscape window, its panel and NEXT GROUP have cards.
- **The map's place**: it sits under the top bar, clear of the brain panel and of every touch control, the `G` button among them, and stays put when touch shows.
- **The map's clicks**: a click on it centers the camera there, NEXT GROUP on the largest group and G on the next.
- **A walled world**: it has no map, and its left column starts where it did.
