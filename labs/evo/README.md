# Evo

The Evolution lab: small creatures with a neural network as their brain first go to school with the AI of the other labs, where they learn by imitation, and then live in a meadow of their own, where they eat, breed with mutations and die, call to each other, carry wood and stone to camps where they learn to light a fire and then to build huts, sow fields and make carts, and where hunters can chase them. Nothing scores them: a creature that gathers enough energy has a child, and one that runs out is gone. It is the agent's own project ([issue 263](https://github.com/SMB-M87/Kinetra-Lab/issues/263)); no language model is involved anywhere.

## Table of contents

- [Purpose and scope](#purpose-and-scope)
- [Concepts](#concepts)
- [Structure](#structure)
- [How it works](#how-it-works)
- [Run it](#run-it)
- [Invariants and contracts](#invariants-and-contracts)
- [Changing this module](#changing-this-module)
- [Tests](#tests)
- [Open points](#open-points)

[Parent guide](../README.md) · [Project overview](../../README.md) · [Documentation index](../../docs/README.md)

## Purpose and scope

Evo asks one question and lets it play out on screen: what becomes of creatures that start as imitators of hand-written AI once evolution takes over? The lab is a playground beside the other labs. It reads them and never changes them: a teacher is watched from outside through its lab's public headless interface.

The lab has schools at Demo, Dotio and i4sim. Their pupils can live in a meadow, a maze, a rift or an open world as grazers or as hunters that catch grazers. Food grows everywhere, or in patches that wilt and sprout elsewhere. In a settling world, wood and stone lie in the meadow, fed grazers carry them to the camps of their tribe, and a line that knows fire keeps one burning there. By that fire a camp finds the next crafts in turn: huts, fields and carts. How much a line works is a trait that evolves. The window shows the creatures and their brains, the recorder makes a GIF of a run, and the headless program prints a census and can save generations to revisit. Share an evolved creature as a code and enter it in a duel or a grazer tournament. A duel against a deaf or mute twin measures what calls are worth to a creature.

## Concepts

| Term | Meaning |
| --- | --- |
| Senses | The 32 numbers a creature perceives at a decision, without a unit and in its own frame (forward and left): the direction and nearness of its attractor, its speed, its hunger, the nearness of the nearest moving body, of the nearest fixed surface and of the nearest hunter in each of eight sectors around it, and the direction and loudness of the loudest call it hears ([brain.h](include/evo/brain.h)) |
| Attractor | The point a body is drawn to: the nearest food it smells for a grazer, the nearest grazer for a hunter, the next waypoint of its route for a teacher. That one sense means all three is what turns a lesson in walking a route into a skill in finding food, or prey |
| Role | Grazer or hunter, inherited like the tribe. A grazer eats food; a hunter catches grazers. Both have the same body and brain layout |
| Action | The acceleration a creature wants until its next decision, forward and to the left, each a share of its largest acceleration, and how loud it calls |
| Call | A signal without meaning of its own: a creature whose call output is above zero is heard by every creature within hearing range, and pays energy for it. What a call comes to mean is up to evolution |
| Brain, genome | A fixed network of 32 senses, 12 hidden units and 3 outputs; its 435 weights are the genome, which a child inherits with mutations |
| Lesson | One observed decision of a teacher: what a creature in its place would sense, and the acceleration the teacher then made over a tenth of a second |
| School | Gradient descent on lessons: a brain learns to answer a teacher's senses with the teacher's action |
| Founder, tribe | A brain a meadow starts with, and the number its line of descent carries, such as the school it went to; a founder also gives its line its role |
| Meadow | The starting world, 64 by 40 units on the default settings, with food that grows |
| Generation | Births between a founder and a creature |
| Hand, touched run | A right click scatters food or lights a cold hearth in fire mode. The tally counts both interventions as `scattered` and `hand_fires`. The statistics mark either as a touched run ([issue 576](https://github.com/SMB-M87/Kinetra-Lab/issues/576)) |
| Stored world | A world written whole to a text file (`--save-world`): every creature with its brain, place and traits, the food and material, the camps and what stands there, the chronicle, the terrain and the state of the random streams. Read back (`--load-world`), it goes on tick for tick as the world would have |
| Code, duel | A creature's brain and role as text to share (`EVO1-…`), and a meadow founded by two codes to see which line outlives the other |
| Habitat's school, class | A habitat has no teacher, so its school is evolution in it: a class is one run of the habitat on one seed for a fixed time, founded by that seed's pupils of the labs' schools. A habitat's school is its classes of seeds 1 to 8 |
| Graduate, exam | The living grazer of a class with the most children at its end, as a creature code. Its exam sets it against the pupil its line began as: duels both ways round and foraging trials, on seeds no class ran on |
| School's record, stored school | A habitat's school as a text file: its course and a line per graduate with its exam and its code. Every habitat has one in [schools/](schools), the stored schools of the release, which are compiled into the program |
| World of the release | The open, settling world founded by the graduates of the stored schools, a tribe per habitat's school, on a seed of its own, as it stood when the release stored it ([worlds/open.world](worlds/open.world), compiled in): the launcher's OPEN WORLD goes on from there |
| Patch | A round place where food grows in a run with `--patches`. After a set number of pieces it wilts and sprouts again somewhere else |
| Material | Wood and stone: loose pieces that appear in a settling world (`--settle`). A creature carries two at most, and six with a cart |
| Camp | The place the grazers of a tribe carry material to: a pile, a hearth of stones and a fire, and around it up to three huts, a field and its carts. A tribe founds its camps 16 units apart |
| Craft, ladder | Something a creature can know how to make. The crafts are a ladder of seven: fire, building, farming, the wheel, smelting, the engine and mining. A creature can try the craft after the last it knows, and `--crafts N` ends the ladder after N of them |
| Know-how | The crafts a creature knows. It is in no gene: a child has it from its parent, a creature finds a craft by trying, or learns in the light of a fire of its tribe what that camp has made, and it is gone when the last that knew it dies |
| Hut, field, cart | What the crafts after fire make at a camp. A hut is shelter from hunters without a fire. A field turns the energy of a sower into food beside the camp. With a cart a grazer carries six pieces and fetches from as far as it smells food |
| Kiln, metal, smoke, engine | What smelting and the engine make. A kiln makes metal from stone and wood while its camp's fire burns, and while it works it smokes: within 8 units of it no food grows, except on a field. An engine is made of metal, sows its camp's field without a grazer and brings its seeds on twice as fast, and wears metal out |
| Diligence | How much a grazer of a settling world works, from 0 (never) to 1 (however hungry). It is a trait of a line beside its brain: a child has its parent's, changed by a small random step, so it evolves. It is no part of a creature code |
| Chronicle | What happened in a settling world, in order: camps founded and left, crafts found, fires lit and gone out, huts raised, fields laid out, kilns built and engines made |
| Handicap | What a whole line lacks in an experiment: a deaf line hears no call, a mute line never calls. It is inherited like the tribe, and is no gene and no part of a code |

Lengths are world units, times seconds, energy in pieces of food (one piece is one unit).

## Structure

```mermaid
flowchart TD
    Exe[kinetra_evo: schools founders, then a window or a census] --> School
    Exe --> Presentation[kinetra_evo_presentation: session and drawing]
    Launcher[kinetra: the launcher's EVO row] --> School
    Launcher --> Presentation
    Presentation --> Logic
    Presentation --> Runtime[Kinetra::Runtime]
    Presentation --> Film[kinetra_evo_film: GIF writer]
    School[kinetra_evo_school: watch_demo, watch_dotio, watch_i4sim, hold_school] --> Logic
    School -->|reads, never changes| Demo[kinetra_demo_logic]
    School -->|reads, never changes| Dotio[kinetra_dotio_logic]
    School -->|reads, never changes| I4sim[kinetra_i4sim_logic]
    Logic[kinetra_evo_logic: Brain, sense, teach, World, trials, graduates, Application] --> Sim[Kinetra::Simulation]
```

*Takeaway:* the creatures depend on Kinetra only; the school is the one target that sees other labs, and the presentation never sees the school.

| File | Responsibility |
| --- | --- |
| [brain.h](include/evo/brain.h) | The layout of the senses, `Action`, `Genome` and `Brain`: decide, learn one lesson, mutate |
| [senses.h](include/evo/senses.h) | `sense()`: the senses of a body among neighbors and obstacles, the same function for a creature and for a teacher; the body frame and the sectors |
| [lessons.h](include/evo/lessons.h) | `Lesson`, `teach()` and `mean_error()`: the school |
| [world.h](include/evo/world.h) | `WorldSettings`, `Role`, `Handicap`, `Patch`, `Creature`, `World`, `with_patches()` and `census()`: the meadow and its rules |
| [code.h](include/evo/code.h) | `encode()` and `decode()`: a creature as a code to share |
| [trials.h](include/evo/trials.h) | `duel_between()`, `fight()` and `forage()`: a duel of two codes and a foraging trial of one brain, the two measurements of the lab |
| [graduates.h](include/evo/graduates.h) | `Course`, `Graduate`, `graduate_of()`, `examine()`, `hold_class()` and a `SchoolRecord` with `write()` and `read_school()`: a class of a habitat's school, its graduate, the exam and the record. `stored_schools()` and `exam_totals()`: the schools of the release and what their exams came to. `graduate_founders()` and `open_world_seed`: what the world of the release starts from |
| [crafting.h](include/evo/crafting.h) | A grazer's inventory, wedge destination and memory of its results at the two work sites |
| [settling.h](include/evo/settling.h) | `Material`, `Loose`, `Craft`, `ladder`, `Field`, `Camp` and `Event`: what a settling world is made of. Its rules are `World`'s, in [settling.cpp](src/settling.cpp) |
| [archive.h](include/evo/archive.h) | `Snapshot`, `write()` and `read()`: a generation kept as a text file, and its brains as founders |
| [open_world.h](include/evo/open_world.h) | `stored_open_world()` and `stored_open_world_text()`: the open world of the release as it was stored, compiled in from [worlds/open.world](worlds/open.world) |
| [random_state.cpp](src/random_state.cpp) | A random stream's state as the standard's text, written and read alike by libstdc++ and libc++ |
| [world_state.cpp](src/world_state.cpp) | `World::store()` and `World::restored()`: a world as a whole, written to a file and read back to go on |
| [school/demo_teacher.h](include/evo/school/demo_teacher.h) | `watch_demo()`: lessons from the steering agents of a Demo showcase, and the lab's curriculum of five showcases |
| [school/founders.h](include/evo/school/founders.h) | `grazer_founders()`, `hunter_founder()` and `founders()`: the founders of a run from its seed and its schools, for `kinetra_evo` and for the launcher's row |
| [school/habitat_school.h](include/evo/school/habitat_school.h) | `hold_school()`: the classes of a habitat's school, each founded by its seed's pupils of the labs' schools |
| [application.h](include/evo/application.h) | `Application`: a meadow in a session, founded or restored, headless: its clock and speed, the camera's fit, pan and zoom, the selected creature, the history and the debug menu's rows |
| [presentation/session.h](include/evo/presentation/session.h) | `create_session()`: the session with Lab's settings panel and debug menu |
| [presentation/presentation.h](include/evo/presentation/presentation.h) | `render()`: the meadow, the statistics, the population graph and a selected creature's brain |
| [presentation/recording.h](include/evo/presentation/recording.h) | `record()`: films a session, frame by frame as the window draws it |
| [film/gif.h](include/evo/film/gif.h) | `GifWriter` and `shrunk()`: an animated GIF from frames of pixels; it depends on nothing, not even Kinetra |
| [school/dotio_teacher.h](include/evo/school/dotio_teacher.h) | `watch_dotio()`: lessons from the enemies of a Dotio game, and the tribes' numbers |
| [school/i4sim_teacher.h](include/evo/school/i4sim_teacher.h) | `watch_i4sim()`: lessons from shuttling movers on a factory floor |
| [main.cpp](src/main.cpp) | The program: the window, a film, or a run without a window |

## How it works

```mermaid
flowchart LR
    Showcase[Demo, Dotio or i4sim, run headless] -->|every tenth of a second, per agent| Lesson[Lesson: senses and the acceleration made]
    Lesson --> Teach[teach: gradient descent]
    Random[Random brain] --> Teach
    Teach --> Founder[Founder]
    Founder -->|mutated copies| Meadow[Meadow]
    Meadow -->|enough energy: a mutated child| Meadow
    Meadow -->|no energy, or old: dies| Gone[Gone]
```

*Takeaway:* school gives the first generation its skill. Birth and death then shape the inherited brains, and optional learning lets each creature adapt during its life.

**School.** `watch_demo()` runs a Demo showcase as a session without input does and, ten times per simulated second, describes every awake agent as a `Sensor`: its body, the way it travels, the other moving bodies as neighbors, the fixed bodies as obstacles (their distance by Kinetra's GJK), and as its attractor the next waypoint of its route. A tenth of a second later the change of the agent's velocity, in its own frame and as a share of Demo's largest acceleration, is the lesson's action. `teach()` then shows a brain 60,000 lessons drawn at random and takes one step of gradient descent on each.

**What a pupil is worth.** A pupil of Demo's Crossing showcase, put in a meadow without birth and death, eats about 390 of the 420 pieces of food that a minute offers thirty creatures; the same three random brains before school eat between 10 and 240 (measured on 2026-12-05; `kinetra_evo:a pupil of Demo's agents imitates them, and forages better than before school` keeps the relation). The agents never saw food: they learned to head for their waypoint past each other, and food takes the waypoint's place. The curriculum is Crossing, Doorway, Bottleneck, Swarm and Chaos; Circle and Corridor teach worse foragers (about 100 and 50 pieces) and are left out.

**The school at Dotio.** `watch_dotio()` watches the enemies of a game on medium difficulty in which the player stands still, in the same way. Dotio's coordinates, in pixels with Y down the screen, are mirrored, so left stays left; an enemy's top speed and largest velocity change are those of its AI state. Its attractor is the next waypoint of its route, the player while it sees it, and nothing while it wanders, which is most of the time: of 8,842 lessons in two minutes about a tenth has an attractor. Its obstacles are the wall cells around it; crates are not sensed.

**The school at i4sim.** The curriculum watches shuttling movers in the bundled Junction crossing, Single-lane corridor and Predictive passing showcases. The next waypoint is the attractor. The school mirrors i4sim's Y-down axes and expresses the observed velocity change as a share of the mover's acceleration limit. The factory's border boxes become obstacles, and nearby movers become neighbors. A mover waiting with an active goal can teach a zero action. The H-shaped hall stays out of the curriculum so it can check imitation on an unseen floor.

**What imitation is worth.** On Dotio's lessons, every pupil of seeds 1 to 8 ended between 0.0290 and 0.0307, just below the 0.0310 of always predicting zero: an enemy that wanders gives its senses little to go by (measured on 2026-12-05 with 32 senses).

**Comparing the schools.** In one controlled run with seed 1, each school started with the same random brain. Thirty exact copies of each pupil then had 60 seconds to forage on each terrain, with up to 420 pieces available and with births, deaths and mutation disabled. The table counts pieces eaten.

| Pupil | Meadow | Maze |
| --- | ---: | ---: |
| Before school | 209 | 116 |
| Demo, full curriculum | 72 | 18 |
| Dotio | 218 | 185 |
| i4sim | 71 | 112 |

The table was measured with the 21 senses of the time, before the hunter senses changed every random brain. On the unseen H-shaped hall, the i4sim pupil's error over both action outputs is about that of always predicting zero acceleration (0.00927): with seeds 1 to 8, four pupils came out below it and four above, between 0.0085 and 0.0134. On the floors it was taught, every one of them beat zero by 10 to 20 % (measured on 2026-12-05 with 29 senses). In a separate three-school maze with normal evolution and seed 1, Demo, Dotio and i4sim had 90, 41 and 45 creatures alive at 60 seconds. The controlled trial isolates foraging. The mixed run includes mutation and competition.

**Tribes.** Each school gives one founder whose descendants form a tribe. Demo is tribe 0 (red), Dotio is tribe 1 (blue), and i4sim is tribe 2 (gold). By default a run starts with 16 creatures per school. Select a single school to watch its tribe on its own. In earlier two-school meadow runs with seeds 1, 2 and 3, Demo's tribe took the whole meadow within 200 simulated seconds. Dotio's enemies spend much of their time wandering between walls, while Demo's agents spend more time moving toward an attractor.

**Meadow.** Every sixth tick a creature senses and its brain decides; every tick it accelerates as decided, moves, is stopped by rocks and walls, eats the food it touches, and pays energy for living and, with the square of its speed, for moving. At four units of energy it has a child, which costs two and which carries its genome with each gene changed with a chance of 8 %. It dies at zero energy or at 90 seconds of age. Food grows at a fixed rate, so the meadow feeds a limited number, and whoever finds food sooner has the children. Creatures pass through each other.

**Hunters and prey.** A run with `--hunters SCHOOL` adds eight hunters, the mutated copies of one more pupil of that school. A hunter's attractor is the nearest grazer it smells, so a pupil that learned to walk to its waypoint walks to its prey. A hunter that touches a grazer catches it: the grazer dies and the hunter gains 0.6 units of energy, under a third of what a child costs. It eats no food, and breeds, ages and starves by the same rules as a grazer. Every creature senses hunters apart from other bodies, in eight sectors of their own. Teachers never meet a hunter, so a pupil starts with no answer to them. Fleeing, if it comes, comes from evolution.

At 2 units per catch, hunters outnumbered grazers within a minute and then ate the meadow empty. At 0.6, hunters and grazers lived side by side for 20 minutes on seeds 1 to 3 without a rescue. At each 200-second count, the hunters numbered between 5 and 21 and the grazers between 11 and 115. Which school makes the best hunter? Each cell sums seeds 1 to 3 over 600 seconds with all three grazer schools. It counts the grazers caught, with the mean number of living hunters in brackets:

| Hunters' school | Meadow | Maze |
| --- | ---: | ---: |
| Demo | 5,441 (15.0) | 4,486 (13.4) |
| Dotio | 4,241 (13.5) | 3,260 (10.3) |
| i4sim | 4,555 (14.0) | 3,408 (11.8) |
| None (random brain) | 2,856 (10.5) | 1,515 (6.4) |

Every school catches more than a random hunter: 1.5 to 1.9 times as many in the meadow, and 2.2 to 3 times in the maze. Demo's agents, which head straight for their waypoint, make the best hunters. Dotio's enemies, which chase a player, rank only third: as with food, they spend most of their lessons wandering.

**Calls.** The third output of every brain is a call. Above zero, a creature calls at that loudness. Every creature within 24 body radii hears the loudest call as a direction and a loudness. The loudness is the call times the caller's nearness within that range. Calling costs 0.03 units of energy a second at full loudness, half of what living costs. School does not teach the call because no teacher calls. A pupil's call weights therefore stay random, and evolution decides what they become. Hunters hear calls too. Each creature records who supplied the hearing input at its last decision for the call display. A restored creature records its source again at its next decision.

What came of it in 30 simulated minutes with seeds 1 to 4 (measured on 2026-12-05): calling did not die out. At each five-minute count after the tenth minute, 31 to 100 % of the creatures called without hunters, and 15 to 91 % with Demo's hunters. No benefit showed. From minute 10 to 30, a meadow whose creatures could hear held as many grazers as one that was deaf to every call (114, 117, 125 and 105 against 114, 121, 123 and 101 on average). With hunters, it held 48 to 59 grazers against 51 to 57. A range of 60 body radii, farther than a creature smells food, changed neither. A count of the living cannot show more than that, because food limits the meadow whatever its creatures do; the deaf and mute lines below measure it creature against creature.

**Food in patches.** With `--patches`, food grows only inside three round patches of radius 3, a piece for each in turn, at the meadow's usual rate and up to its usual limit. A patch that has grown 160 pieces, which takes about half a minute, wilts: what it grew stays until it is eaten, and the patch sprouts again at a random free point, clear of rocks and walls. The patches start a third of a life apart, so one wilts about every eleven seconds. The same option shortens the sense of smell to the reach of sight, 6 units, for a hunter's prey as for food, and lengthens hearing to 40 units, most of the meadow: a creature that has lost its patch hears others long before it smells food. That makes a world in which a call could carry news. It works in every habitat; in the rift, the food cache beyond the gate is scattered as before.

What patches do to a meadow (measured on 2026-12-05, seeds 1 to 8 with all three schools, 30 simulated minutes, counted every minute from the tenth): the same food feeds more creatures, 149 to 179 grazers against 104 to 125 in the open meadow, and nearly all of it is still eaten, 13.8 of the 14 pieces that grow each second. A creature at a patch has food within reach and moves less: on seeds 1 to 4, between the fifth and the fifteenth minute, it travelled at 0.37 of its top speed on average and used 0.083 units of energy a second, against 0.62 and 0.110 in the open meadow. A patch world is also less steady. In two of the eight runs the grazers once fell below six, and 12 and 15 founders walked in; the open meadow needed none.

**What a call is worth: deaf and mute lines.** `--handicap deaf` takes the hearing from a line and `--handicap mute` its voice, without changing a gene: in a duel from the second creature's line, tribe 1, and in any other run from every creature. Three measurements used them, each on 2026-12-05, in the open meadow and among patches.

A whole world without hearing, over seeds 1 to 8 and 30 simulated minutes, counted every minute from the tenth:

| Grazers, lowest to highest seed (mean) | Hearing | Deaf |
| --- | ---: | ---: |
| Meadow | 104 to 125 (116) | 96 to 130 (109) |
| Patches | 149 to 179 (163) | 138 to 179 (164) |

Calling died out in neither: over those twenty minutes, 6 to 96 % of a run's creatures called, and a deaf world's creatures called less in only 10 of the 16 pairs of runs.

A champion against its twin. The living creature with the most children after 15 minutes (`--code`, seeds 1 to 6) duelled an exact copy of itself that was left as it is, deaf or mute, for ten minutes at duel seeds 101 to 106:

| Duels won of 36 | Champion | Twin | Level |
| --- | ---: | ---: | ---: |
| Meadow, twin as it is | 17 | 19 | 0 |
| Meadow, deaf twin | 27 | 9 | 0 |
| Meadow, mute twin | 27 | 9 | 0 |
| Patches, twin as it is | 20 | 15 | 1 |
| Patches, deaf twin | 22 | 14 | 0 |
| Patches, mute twin | 19 | 15 | 2 |

In the meadow the handicap decides the duel for some brains and not for others: three of the six champions beat their deaf twin six times out of six, in most of those duels to its last creature, and the other three won three of six each; four beat their mute twin six times out of six, and two lost to it, 2 to 4 and 1 to 5. The three level duels among patches ended with no creature alive: a duel has no rescue, and a patch world can crash.

Lines that evolved apart. For seeds 1 to 24, the champion of a run with hearing duelled the champion of the same run without it (`--handicap deaf` from the start), which stayed deaf in the duel, at duel seeds 700 and 701:

| Pairs of 24 | Hearing line won both duels | Deaf line won both | Neither |
| --- | ---: | ---: | ---: |
| Meadow | 9 | 11 | 4 |
| Patches | 8 | 7 | 9 |

Read together: a brain that evolves among callers comes to lean on what it hears, so that taking its ears, or the voices of its kin, often makes it lose to itself. That is a habit and not a profit: a line that never heard does as well as one that did, in the meadow and among patches. Among patches the habit is weaker too. Food in patches alone does not make a call pay. The likely reason is the caller: a patch grows no faster for company, so a creature that has found one gains nothing by being heard, and whatever its call tells others is by accident.

```sh
./build-release/kinetra_evo --seed 1 --patches --seconds 900 --code | tail -1 > hearing.evo
./build-release/kinetra_evo --seed 1 --patches --handicap deaf --seconds 900 --code | tail -1 > deaf.evo
./build-release/kinetra_evo --patches --duel hearing.evo hearing.evo --handicap mute --seed 101 --seconds 600  # its mute twin
./build-release/kinetra_evo --patches --duel hearing.evo deaf.evo --handicap deaf --seed 700 --seconds 600     # evolved apart
```

**Imitation within a lifetime.** With `--imitation`, a creature learns during its life. At each decision it takes one step of gradient descent (rate 0.03) toward its most energetic neighbor of the same role within sight, if that neighbor holds more energy than it does. The step uses what the neighbor sensed and did, as school uses a teacher's lesson. A creature then decides with its learned brain. What it learns is not inherited: a child gets its parent's brain as born, mutated. This keeps evolution and learning apart, so their effects can be measured separately. A stored generation and a creature code also keep the brain as born.

Measured on 2026-12-05: 30 random brains that neither breed, die nor pay to live ate 443 to 729 pieces in two minutes without imitation (seeds 1 to 6). With imitation at rates from 0.01 to 0.3, they ate 687 to 874, more on every seed. A rate of 0.03 ate the most, and the test keeps the relation. In an ordinary run where evolution has already shaped the lines, imitation brought no gain on seeds 1 to 3 over 600 seconds. The grazers' numbers stayed the same, and slightly more food was left standing: 43, 37 and 44 pieces against 33, 27 and 31. The most energetic neighbor is often just the luckiest, so copying it helps a beginner but not an expert.

**Learning from experience.** With `--experience`, a creature tries a slight variation on its own movement in roughly one in four decisions. If it eats or catches prey while trying that move, it takes one step toward repeating it in similar circumstances. The lesson updates its learned brain, and its children inherit the birth genome. This option can run alongside `--imitation`.

**Codes and duels.** `--code` ends a run without a window by printing the code of the living creature with the most children. The code has about 600 characters, starts with `EVO1-` and uses only letters, digits, `-` and `_`, so it fits in a chat message or a file. It holds the brain's layout, the role, the genes at one byte each, and a checksum, so a mistyped character is refused rather than read as another brain. One byte per gene keeps a gene to within half a step of 1/127 of the largest gene. A decoded brain therefore decides almost, but not exactly, as the original did, and it gives the same code again. `--duel A B` founds a meadow with 24 exact copies of each grazer code, or 8 of a hunter code, as tribe 0 (red) and tribe 1 (blue). It uses no school and no rescue, so a line that dies out has lost. After `--seconds`, the side with more living for each creature it started with wins. Each code can be given as itself or as the path of a file that holds it. A duel opens in the window too, without `--seconds`.

What evolution is worth, measured with duels on 2026-12-05: with seeds 1 to 3, the most fertile creature after 15 simulated minutes duelled the creature with which the same run began. With duel seeds 11 to 13, the evolved creature won all nine duels in 300 seconds, and the starting line died out every time. A creature against a copy of itself won two of three, so a duel's seed matters when two lines are close.

**Habitats as schools.** A lab's school has a teacher to imitate; a habitat has none. Its school is therefore evolution in the habitat itself ([issue 574](https://github.com/SMB-M87/Kinetra-Lab/issues/574)). A *class* is the habitat as it runs on one seed, founded by that seed's pupils of the labs' schools, for 900 simulated seconds, which is twenty to thirty generations in the maze. Its *graduate* is the living grazer with the most children at the end, the oldest of equals, and it leaves the class as a creature code. `--hold-school FILE` holds the classes of seeds 1 to 8 (`--seed` and `--classes` choose others) and writes the school's record.

Each graduate takes an *exam* against the pupil its line began as: the founder of its tribe in its class. On the seeds 101, 102 and 103, which no class ran on, the two duel in the habitat for 600 seconds, once each way round, and each forages alone for 60 seconds as the labs' schools measure a pupil. Both are examined as their codes hold them, because the record's code is what a later world is founded from. A record is a text file: `evo-school 1`, the habitat and the course's three durations, and a line per graduate with its class's seed, its tribe, generation and children, the duels it won, drew and lost, the food it and its pupil ate, and its code. `read_school()` refuses a file that is not one, with the reason.

**The stored schools.** Every habitat has a school, held by that one course and stored as [schools/meadow.school](schools/meadow.school), [maze.school](schools/maze.school), [rift.school](schools/rift.school) and [open.school](schools/open.school). The build compiles the four records into the logic library, so `stored_schools()` gives them to any program that links it, without a school being held and without a file beside the executable; `--stored-schools` prints them. The open world's classes are the plain open world: settling adds know-how and diligence, which no code holds, so a class could not hand them on. Measured on 2026-12-06, pupils of all three labs' schools, about two minutes a school in a Release build:

| School | Graduates | Duels won against their pupils | Food eaten in the trials | Their pupils ate | Generation of the graduates |
| --- | --- | --- | --- | --- | --- |
| Meadow | 8 | 48 of 48 | 9,494 | 3,979 | 23 to 28 |
| Maze | 8 | 48 of 48 | 8,613 | 3,338 | 18 to 28 |
| Rift | 8 | 48 of 48 | 9,068 | 3,979 | 18 to 30 |
| Open world | 8 | 48 of 48 | 8,426 | 3,655 | 17 to 27 |

The pupils of the meadow and of the rift ate the same: a rift is a meadow until its gate breaks, and no pupil breaks it in a minute. `cmake --build --preset release --target kinetra_evo_hold_schools` holds the four schools again and replaces the records, in about eight minutes.

The maze's school, class by class:

| Class | Line | Generation | Children | Duels won of 6 | Food eaten in the trials | Its pupil ate |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Demo | 22 | 5 | 6 | 1,155 | 222 |
| 2 | Demo | 18 | 6 | 6 | 1,166 | 216 |
| 3 | Demo | 22 | 4 | 6 | 1,184 | 261 |
| 4 | Demo | 28 | 4 | 6 | 1,176 | 1,043 |
| 5 | Demo | 28 | 4 | 6 | 1,060 | 319 |
| 6 | Demo | 25 | 4 | 6 | 1,067 | 54 |
| 7 | Demo | 22 | 5 | 6 | 1,107 | 1,144 |
| 8 | Demo | 19 | 3 | 6 | 698 | 79 |

The graduates won all 48 duels against the pupils they began as, and ate 8,613 pieces of food where those pupils ate 3,338; the three trials of one creature offer 1,260 pieces. In every class the line of Demo's pupil took the maze, so the eight graduates are eight lines of one school. The two pupils that already foraged well, of the seeds 4 and 7, ate as much as their graduates and still lost every duel: what a class adds for them does not show in a minute alone.

Whether a graduate of the maze is better *in the maze* than a graduate of the meadow was measured too, with the graduates of the same seed duelling in both habitats on the exam's seeds: the maze's graduates won 23 duels and the meadow's 25, in the maze and in the meadow alike, and the same graduate of a pair won in both habitats (six duels to none in seven pairs, five to one in the eighth). So a class makes a line that outlives its pupil anywhere, and this measurement shows nothing that the maze teaches and the meadow does not. An exam that does is [issue 592](https://github.com/SMB-M87/Kinetra-Lab/issues/592).

**The world of the release.** `--graduates` founds a world from the graduates of the stored schools instead of the labs' pupils: `graduate_founders()` gives a founder per graduate, 32 of them, whose tribe is its school's place among the habitats (0 the meadow's, 1 the maze's, 2 the rift's, 3 the open world's). They come class by class with a school in turn, so the 48 creatures a world starts with are twelve of each school. No lab's school is held for it, and the census counts the living per habitat's school. The world of the release is that world in the open habitat with settling, on the seed `open_world_seed`, which is 4 ([issue 575](https://github.com/SMB-M87/Kinetra-Lab/issues/575)).

What becomes of the four tribes, measured on 2026-12-06 with `--graduates --habitat open --settle --seconds 1800` on the seeds 1 to 12: the schools do not share a world for long. After ten minutes two or three tribes are left on eleven of the seeds, and after thirty one tribe has the world on eight seeds of twelve and two tribes share it on four. Which school's tribe is the largest differs with the seed: the meadow's on six, the maze's on four and the open world's on two, and on seed 4 the open world's and the rift's still live side by side, 70 and 48 grazers. That is the measurement of the schools once more: their graduates are level, so the seed decides. Seed 4 is the world's seed because on it the four tribes live together longest: all four at ten minutes, three at fifteen.

**The stored open world.** A release does not found its world at every start: it stores it once, as a [stored world](#how-it-works) in [worlds/open.world](worlds/open.world), and the build compiles that file in beside the schools. `stored_open_world()` restores it under the rules it is given, `--open-world` goes on with it, and so does the launcher's OPEN WORLD. The first one is the graduates' world after ten simulated minutes, the last moment the seed scan found all four tribes alive: 107 creatures, of the meadow's, the maze's, the rift's and the open world's school 51, 6, 29 and 21, in generation 13 on average, with 54 camps, three fires burning and three tribes that found fire; no hut stands yet. A viewer therefore opens a world with a past, and sees what the measurement above says: the maze's tribe is nearly gone, and the tribes will not all last.

For the next release, `cmake --build --preset release --target kinetra_evo_advance_open_world` runs the stored world for ten more simulated minutes under the new rules. Before it saves, each school with fewer than eight living grazers sends enough graduates to reach eight, in stored class order. The graduates arrive as new grazers and count as rescues in the census. The existing creatures, camps and terrain carry forward. The command prints the census before and after the arrivals. If the population limit cannot accommodate every arrival, the advance fails before saving. `kinetra_evo_found_open_world` begins the world anew from the graduates when a release needs a fresh start.

**Settling: camps, wood, stone and fire.** With `--settle`, loose pieces appear at random free points, three every two seconds: two of wood and then one of stone, and no more of a kind than 24 lying loose. A grazer works while it holds enough energy, which its diligence sets (below); for a founder that is 1.3 units. It walks to a piece it sees, which is as far as its neighbor senses reach, 6 units, and picks it up, if the camps of its tribe have room for more of that kind than its grazers already carry. A camp has room for wood until its pile holds twelve pieces, and for the stones of its hearth and of its next hut. With two pieces, or with one and no other wanted piece in sight, a grazer carries them to the nearest camp of its tribe that takes a kind it carries. There it lays down what the camp has room for and carries the rest on to a camp that has room; what no camp of its tribe has room for it lays down all the same. If no camp of its tribe lies within 16 units, it founds one where it stands, provided a camp fits there: the light of its fire inside the outer walls, clear of rocks and inner walls, and 16 units from every other camp. The first of a tribe carries full hands toward the middle of the world until one fits. A grazer that gets hungry goes back to food and keeps what it carries; one that dies drops it where it died.

A fire takes a hearth of three stones, once, and three pieces of wood to light. A creature that knows fire lays the hearth and lights the fire as it delivers, when the pile holds enough. One that does not know fire tries: the try uses the three pieces all the same, and catches one time in twenty. A try that catches is a fire, and the creature that made it now knows fire. A burning fire takes a piece from the pile every twelve seconds and goes out when the pile is empty. Its light reaches 6 units from the camp's center. In it, no hunter smells or catches a grazer, and every creature rests at half the cost. A fed grazer that knows fire and sees a hunter heads for the fire of its camp, if the camp lies within 16 units.

**The crafts after fire: huts, fields and carts.** The crafts are a ladder: fire, building, farming, the wheel, and then smelting, the engine and mining. `--crafts N` ends it after N of them. Settling uses all seven by default. A camp works at the later crafts only while its fire burns, with one piece of work for each delivery, the fire first, and only with the wood beyond half a full pile, six pieces, which stay for the fire. A creature that knows a craft makes its thing when the camp wants one and holds the material. A creature that knows the craft before it tries: the try uses the material all the same and catches with a chance of 0.15. A try that catches makes the thing, and the creature that made it now knows the craft.

- **Building** takes four pieces of wood and two stones and raises a hut on one of six sites, 4 units from the camp's center; a camp holds three. Within 1.5 units of a hut no hunter smells or catches a grazer, with or without a fire. A hut gives no warmth. A fed grazer that knows building and sees a hunter heads for the nearest hut of its camp, unless it knows fire and the camp's fire burns: then it goes to the fire.
- **Farming** takes four pieces of wood and lays out a field, one for each camp: a round of 2 units on a free site. A fed grazer that knows farming, with nothing to fetch or carry, walks to the field of its camp and sows: two seeds for half a unit of energy, while the field holds six seeds at most. One seed ripens into a piece of food on the field every three seconds, and waits while eight pieces lie there. A sowing so turns half a unit of energy into two, for any grazer that comes to eat it.
- **The wheel** takes four pieces of wood and makes a cart, which waits at its camp. A tribe keeps two carts for each of its camps, waiting or out. A grazer that knows the wheel and stands in its camp with empty hands takes a cart when a piece its tribe wants lies within the reach it smells food from, 18 units. With a cart it carries six pieces and goes out for what lies within that reach; on foot it fetches only what it sees. Back in the camp with empty hands and nothing left to fetch, it leaves the cart there. A cart whose puller dies falls apart into its four pieces of wood.

**Industry: a kiln and an engine.** Smelting and the engine are tried and learned like the earlier crafts, by the camp's fire and from the wood beyond the fire's reserve.

- **Smelting** takes two pieces of wood and four stones and builds a kiln on a free site, one for each camp. A camp keeps a kiln's stones only once a cart was made there, so a world is the same with and without smelting and the engine until its first cart. While the camp's fire burns, the kiln makes a piece of metal every six seconds of work, from one stone and one piece of wood beyond the reserve, until the camp holds four pieces; a camp with a kiln keeps two stones for it. That gives stone a use after the hearth and the huts.
- **Smoke.** A kiln that works smokes. Within 8 units of it no food grows: a piece whose place falls there is lost. A field's food is tended and ripens all the same. The smoke is there only while the kiln works, so a camp with a full store of metal has clean air.
- **The engine** takes two pieces of metal and two of wood and stands by the camp's field, one for each camp; a camp without a field has no use for one. It runs while the fire burns and the camp holds metal. Then it sows the field without a grazer, two seeds every three seconds while the field has room, and a seed ripens in half the time, one every second and a half. Every four of its sowings wear out a piece of metal, so a running engine keeps its kiln at work for half of the time, and smoking.

**Mining.** After an engine is built, a camp can discover mining and open a mine on a free site for two wood and two metal. It keeps at least one piece of metal for the engine. A fed grazer that knows mining walks to a mine of its tribe when the tribe needs stone. Each piece costs the worker 0.08 energy and goes into its usual load. The mine yields at most once every three simulated seconds, and its entrance dims when its 24 pieces run out. The census counts opened mines and mined stones. Use `--crafts 6` to compare with the industry that ends at the engine.

**What industry is worth.** Measured on 2026-12-05 on seeds 1 to 8 with a scratch program that links the lab's libraries, counted every second. First with lines that know every craft of their world from the start and are all as diligent as their founders, fifteen minutes, counted from the fifth; then with lines that find the crafts themselves and whose diligence evolves, as the program's default is, thirty minutes, counted from the tenth. Grazers are the mean of the eight seeds, with the lowest and the highest:

| World | Knowing from the start: without hunters | With `--hunters demo` | Finding it themselves: without hunters | With `--hunters demo` |
| --- | --- | --- | --- | --- |
| `--crafts 4`: up to the wheel | 125 (114 to 135) | 101 (79 to 119) | 133 (114 to 153) | 85 (74 to 113) |
| `--crafts 5`: and a kiln, which has no use yet | 122 (108 to 134) | 102 (79 to 118) | not measured | not measured |
| `--crafts 6`: and an engine | 127 (108 to 141) | 107 (90 to 122) | 133 (118 to 150) | 93 (77 to 120) |

- **Industry moves food from the meadow to the fields.** With lines that knew it from the start, the fields ripened 1,901 pieces in a run without hunters where they ripened 1,133 without engines, and smoke cost the meadow 1,266 pieces, of some 13,000 eaten in a run. With hunters the fields ripened 1,713 against 1,175, and 863 pieces were lost.
- **It does not feed more grazers than a census can tell.** The means rise by two grazers without hunters and by five with them, inside the spread between seeds: more grazers on four of the eight seeds without hunters and on five with them.
- **With hunters it may help, and the count is too small to say.** Lines that found the crafts themselves numbered 93 with the whole ladder against 85 up to the wheel, more on six of the eight seeds, with 3,468 caught against 3,889. A field's food lies in the light of the fire, where no hunter catches the grazer that eats it. Eight seeds do not settle it.
- **The engine is reached in every run**, with and without hunters: smelting after 259 to 616 seconds without hunters and 366 to 1,247 with them, the engine after 373 to 791 and 380 to 1,600.
- **A kiln alone costs a little**: it smokes while it fills its store and then stands still, and the means do not move.
- **Diligence fell further.** Without hunters and with the whole ladder, every one of the eight runs ended with a mean diligence of 0.06 to 0.14; up to the wheel, two of the eight stayed at 0.8 or higher. With hunters there was no such difference (0.10 to 0.73 against 0.04 to 0.55).

```sh
kinetra_evo --seed 1 --seconds 1800 --hunters demo --settle             # the whole ladder
kinetra_evo --seed 1 --seconds 1800 --hunters demo --settle --crafts 4  # the same seed without a kiln or an engine
```

**Know-how.** Knowing a craft is no gene and no part of a creature code. A child is taught what its parent knows. A grazer in the light of a fire of its own tribe learns fire, and with it every craft that has made something at that camp, so a find spreads through a tribe from camp to camp, and not to another tribe. A founder that walks in knows nothing. A camp is left when the last grazer of its tribe has died. The chronicle keeps each find, each fire, each hut, field, kiln and engine, and the program prints every tribe's first of each. It is the lab's first knowledge that lives in a population and not in a genome: found by trying, handed down, seen at a fire, and lost with the last that had it.

**What the crafts are worth.** Measured on 2026-12-05 with the program on seeds 1 to 8, fifteen minutes each, counted every half minute from the fifth, with every line as diligent as the founders (`--drift 0`) and the ladder up to the wheel, which was all of it then. Grazers are given from the lowest seed to the highest, with the mean of the eight:

| Run | Grazers without hunters | Grazers with `--hunters demo` | Caught in a run with hunters |
| --- | --- | --- | --- |
| No `--settle` | 103 to 119 (112) | 48 to 63 (56) | 2,164 to 2,695 (2,434) |
| `--settle --crafts 1`: fire | 101 to 124 (112) | 65 to 99 (82) | 1,291 to 2,440 (1,818) |
| `--settle --crafts 2`: and huts | 110 to 119 (115) | 68 to 103 (86) | 1,254 to 2,431 (1,728) |
| `--settle --crafts 3`: and fields | 116 to 138 (126) | 56 to 98 (87) | 1,125 to 2,242 (1,761) |
| `--settle --crafts 4`: and carts | 118 to 137 (127) | 56 to 103 (89) | 1,076 to 2,272 (1,726) |

- **Fire is found in every run**, after 36 to 113 seconds without hunters and 38 to 254 with them, and at the end every living grazer knew it. A run ended with two to eight camps. In 63 of the 64 settling runs every camp's fire burned at the end.
- **Fire is what pays against hunters.** With fire alone a meadow with hunters held more grazers on every one of the eight seeds, almost half more on average, and fewer were caught on every seed, a quarter fewer on average.
- **Fields feed more grazers.** Without hunters a world with fields held a tenth more grazers than one with fire and huts, and more on every one of the eight seeds. With hunters the mean barely moves over the whole count; from the tenth minute, when most runs had their fields, it is 94 against 89.
- **Huts and carts add little that a census shows.** The means rise by a few grazers, inside the spread between seeds. With hunters a world with huts held more grazers than one with fire alone on six of the eight seeds, and fewer were caught on five.
- **The ladder is climbed in every run without hunters**: building after 87 to 199 seconds, farming after 102 to 434 and the wheel after 121 to 594, from 4 to 8 finds in 17 to 88 tries. At the end every grazer knew all four crafts, and every camp had its three huts and its field. With hunters building was found in all eight runs, and farming and the wheel in seven. On seed 2 the hunters kept the grazers near fifty, twenty founders had to walk in, and the run ended with fire and huts only.
- Controls from a scratch program that links the lab's libraries, on the same seeds and counted every second: grazers that carry but never find fire (a chance of zero) numbered 106 without hunters and 61 with them, so the gain is the fire's and not the carrying's. Lines that knew fire from the start numbered 82 with hunters, as many as lines that had to find it. Lines that knew all four crafts from the start numbered 125 without hunters and 101 with them, against 89 for lines that had to find them: with hunters about, what the later crafts are worth depends on how early they are found.

```sh
kinetra_evo --seed 1 --seconds 900 --hunters demo                      # a census without camps
kinetra_evo --seed 1 --seconds 900 --hunters demo --settle --drift 0 --crafts 1  # the same seed with camps and fire
kinetra_evo --seed 1 --seconds 900 --hunters demo --settle --drift 0 --crafts 4  # and with huts, fields and carts
```

**Diligence, a trait that evolves.** How much a grazer works is its diligence, a number from 0 to 1: it works while it holds at least `4 × (1 − diligence)` units of energy, where 4 is the energy at which it has a child. At 0 it never works, at 1 it works however hungry. A founder has 0.675, which makes the 1.3 units from above (`--diligence X` gives another). A child has its parent's diligence, changed by a random step with a standard deviation of 0.05 and kept between 0 and 1 (`--drift X`; with 0 no line ever differs). A founder that walks in later has the founders' diligence. Nothing else chooses it: a line that works more or less than is good for it has fewer children, or more. The window shows the mean of the living grazers, and the program prints it with the lowest and the highest at the end.

**Whether work pays.** Measured on 2026-12-05 with the program on seeds 1 to 8, thirty minutes each with the ladder up to the wheel (`--crafts 4`, all of it then), counted every half minute from the fifth. Grazers are the mean of the eight seeds, without hunters and with `--hunters demo`; diligence is the mean of the living at the end, from the lowest seed to the highest:

| Founders' diligence | Grazers when it is fixed (`--drift 0`) | Grazers when it evolves | Diligence after thirty minutes, without hunters | With hunters |
| --- | --- | --- | --- | --- |
| 0.3 | 130 and 78 | 122 and 71 | 0.05 to 0.10 (0.08) | 0.06 to 0.38 (0.18) |
| 0.675 | 135 and 101 | 131 and 84 | 0.07 to 0.85 (0.34) | 0.04 to 0.55 (0.23) |
| 0.95 | 131 and 110 | 131 and 98 | 0.09 to 0.80 (0.44) | 0.26 to 0.80 (0.50) |

- **Work pays the tribe.** With hunters and a fixed diligence, a meadow of diligent grazers held 110 of them and a meadow of lazy ones 78, more on seven of the eight seeds, with half as many caught (2,343 against 4,350). Without hunters it makes no difference that a census shows.
- **Work does not pay the worker.** When diligence evolves it falls, from every start: 45 of the 48 runs ended below the diligence of their founders. A fire keeps hunters off every grazer in its light and a field feeds whoever comes to eat, so a grazer that leaves the carrying to others has the same shelter and food and more time to eat.
- **And the meadow pays for it.** With hunters, lines that started at 0.675 and grew lazier numbered 84 where the same lines held to 0.675 numbered 101, fewer on seven of the eight seeds, and at the end 35 of their 48 camps had a fire burning, against 53 of 53.
- This is what evolution shows here: a tribe is better off when all work, and inside a tribe the one that works less has more children. Nothing in the rules says so.

```sh
kinetra_evo --seed 1 --seconds 1800 --hunters demo --settle --crafts 4                   # diligence evolves from 0.675
kinetra_evo --seed 1 --seconds 1800 --hunters demo --settle --crafts 4 --drift 0         # the same lines, all as diligent as their founders
kinetra_evo --seed 1 --seconds 1800 --hunters demo --settle --crafts 4 --diligence 0.95  # from diligent founders
```

**The network.** Every unit squashes its sum with `x / (1 + |x|)`. It needs no function of the C library, so a brain decides the same on Linux and Windows bit for bit, which a `tanh` would not ([Windows tests](../../docs/windows.md#tests)).

### Decisions

Made by the agent, as the issue leaves them to it:

| Decision | Why |
| --- | --- |
| One description of a sensing body, `Sensor`, for creatures and teachers | Whatever a teacher does can be learned by a creature only if both perceive in the same terms; one function for both rules out a difference between school and meadow |
| Senses without units, in the body's own frame | Demo, Dotio and i4sim use different lengths and speeds; shares of a radius, a top speed and a largest acceleration make their lessons comparable |
| Teachers are watched from outside, live, in `kinetra_evo_school` | Recording changes no lab, and the lessons need no file that can go stale. The price: lessons follow the other labs' behavior, so no test pins them to exact values |
| A fixed network, not one that grows (NEAT) | A fixed layout can be taught by gradient descent and compared gene by gene; growing networks stay an open point |
| No fitness function | The issue's proposal, kept: selection is who eats and breeds, which is what makes it a world to watch and not an optimizer |
| The brain and the genome stay in Lab for now | They hold no game rule, so they may move to Kinetra once a second user appears; until then they change too often |
| The folder and targets are `evo` | Short, and free in both repositories |
| Hunters are a role inherited by a line, not a gene that drifts | A role that mutates would need a rule for a child that switches halfway, and a census per tribe would mix grazers and hunters. A fixed role keeps both populations readable, and their brains can still evolve |
| A hunter's attractor is its nearest prey, and every creature senses hunters in sectors of their own | The attractor reuses all that school taught. Separate hunter senses let a grazer tell a hunter from a neighbor, which is the least it needs to learn to flee |
| Imitation changes the brain a creature decides with, not the brain it passes on | Learning and evolution stay apart, so each can be measured. A line that learns well and passes on what it learned would be a different experiment, worth one of its own |
| Imitation is a choice of the run, not a gene, at a fixed rate | A gene for the rate would change the brain's layout and break every code shared so far. The measurement above chose the rate |
| A creature code keeps one byte per gene and a checksum, in URL-safe Base64 | Four bytes per gene would make a code about 2,300 characters long. One byte is about 600 and still decides nearly as the original. The checksum turns a typo into a refusal instead of a different creature |
| A duel uses exact copies without rescue, and is judged by living per founder | Copies make both sides start equal. Without rescue, extinction is a loss. Comparing per founder makes a hunter code with 8 founders comparable to a grazer code with 24 |
| A call is a third output with no meaning given, heard as the loudest call's direction and loudness | The issue's alarm and food calls are what evolution might make of it; giving the call a meaning would be designing the answer. Three senses for the loudest call keep the brain small |
| The call is not taught at school, and costs energy | No teacher calls, so there is nothing to imitate; a cost keeps calling from being free noise that evolution never has to weigh |
| A catch gives 0.6 units of energy, and hunters have a rescue of their own | Measured above: at 2, the meadow emptied. A separate rescue keeps a hunter line alive without filling the meadow with grazers |
| Rocks keep a creature's width from each other and from the walls | A creature pushed out of one rock could land inside another one that overlapped it. New random brains exposed this |
| A patch wilts after a number of pieces and sprouts elsewhere | A patch that stayed would be camped on for good. One that moves keeps asking where the food is, which is the news a call could carry |
| `--patches` also shortens smell to sight and lengthens hearing across most of the meadow | With the meadow's own reach a creature smells food from farther than it hears a call, so a call could tell it nothing its nose does not |
| A handicap belongs to a line, not to a brain | The twin has the same genome and the same code, so a duel differs in hearing or voice alone. A gene for deafness would change the brain's layout and every code shared so far |
| Building is a set of fixed jobs for a fed grazer, and the brain only walks | The attractor is the one sense a pupil learned to follow at school. A piece or a camp as its attractor needs no new sense, output or lesson, so every brain and every code shared so far settles as it is. What a creature learns here is know-how, not a movement |
| Know-how is taught and seen, and is not in the genome | The user asked for creatures that learn more and for evolution that shows. Knowledge that is found by trying, handed to children and seen at a fire can be watched as it spreads, and it can be lost. A gene for fire would spread no faster than births and would change the brain's layout |
| A try uses the wood of a lighting | When a failed try cost one piece, a pile filled up, nobody delivered to a full pile, and without a delivery nobody tried: fire could stay unfound for good. A try that takes what a fire takes keeps a camp asking for wood until fire is found |
| The crafts are a ladder, and a creature tries only the craft after the last it knows | A run then tells a story in order, fire, huts, fields, carts, and a census can say how far a tribe has come. `--crafts N` ends the ladder early, so each craft can be measured against the world without it |
| A later craft catches three times as often as fire, 0.15 against 0.05 | A try at a hut or a field costs four pieces of wood, and a camp has few to spare beside its fire. At fire's chance the wheel was found within fifteen minutes on six of eight seeds without hunters and on four with them; at 0.15 on eight and seven |
| A kiln smokes only while it works, and its smoke stops food from growing instead of harming creatures | The issue asks for industry that costs the meadow. Lost food is a cost a census shows, it needs no new sense or brain, and a camp can end it: a full store of metal clears the air |
| An engine sows the field and also ripens it twice as fast | A first engine only sowed. It took the sowing over from the grazers and the fields grew no more food, because a field was already near what it can ripen, while the smoke cost food: fewer grazers in the mean (120 against 125, and 96 against 101 with hunters). A machine that only saves work where work is not scarce shows nothing |
| A camp wants a kiln's stones only once a cart was made there | Wanted from the start, the four stones changed every world from its first hearth, and with it the measurements up to the wheel |
| A camp makes huts, fields and carts only by its fire, and only from the wood beyond half a pile | Without the reserve, tries at the later crafts emptied the piles and the fires went out, and with the fires the knowledge was lost |
| A grazer carries to the nearest camp of its tribe that takes what it carries, and fetches a kind only while its tribe has room for more than is already under way | With delivery to the nearest camp alone, the loose pieces, 24 of a kind at most, all came to lie near camps with full piles. Nobody fetched them, no new piece appeared, camps farther off went without wood, and their fires went out. It also changed a world with fire alone: fires now burn at the end of nearly every run |
| A cart belongs to a camp, and a tribe keeps two for each camp | A cart every knower kept for life took all the wood a camp could spare. A cart that is taken out when there is something to fetch and left at the camp afterward serves many grazers, and the bound keeps wood for the fire |
| A field pays the sower's tribe only by where it lies | Food on a field is food like any other, and any grazer may eat it. The field lies in the camp, so the tribe that sowed is the nearest |
| Diligence is a trait of the line beside its brain, and is the energy a grazer works from | The issue asks that evolution show whether work pays. A number beside the brain leaves the brain's layout, every stored generation and every shared code as they are. An energy to work from is the one thing a fixed job needs decided, and it was a constant before, so a drift of zero is exactly the world of before |
| Diligence evolves unless `--drift 0` says otherwise | The user asked for evolution that shows, and this trait moves within minutes. The price is in the measurement above: lines grow lazier and a meadow with hunters holds fewer grazers. A fixed diligence stays one option away, as the control |
| A child's step comes from a stream of its own | The brains of a run mutate the same with and without drift, so two runs differ by the trait alone until it changes what a creature does |
| A creature sees material within its neighbor senses' reach, not at the three sense ranges it smells food from | At smell's reach every fed grazer within 18 units walked to the same piece, and a settling meadow held a tenth fewer grazers than a plain one. At sight it holds as many (measured above) |
| A fire keeps hunters off in its light and halves the cost of rest there; a hut keeps them off without a fire, and does not warm | Each craft has an effect of its own that a census can show. A hut is what is left of a camp's safety when its fire is out |
| Camps belong to a tribe, lie 16 units apart, and are left with their tribe | Several camps keep a walk short and show where a tribe lives. A tribe with nobody left should hold no ground |
| `--settle` and `--tools` do not go together yet | Tools give a grazer stones of their own to carry. One pair of hands for both is a step of its own |
| `--handicap` is the second creature's in a duel and every creature's in any other run | The twin duel shows what a brain makes of calls as it is. A whole run without hearing gives lines that never leaned on it, to set against lines that did |
| A habitat's school is evolution in it, with one graduate per class: the living grazer with the most children | A habitat has no teacher to imitate. A class's population is close kin, so a sample of it would say one thing several times, and eight classes give eight lines of their own. Children are what the habitat itself rewards; the best fed or the oldest is a moment's luck |
| A graduate is examined against the founder of its tribe in its class, in duels both ways round and in foraging trials, as their codes hold them | The duel asks who takes the habitat when both live in it, the trial who finds more food alone. A census of each alone mostly shows how many the food can feed. The code is what a later world is founded from, so the exam measures that and not the brain that lived |
| The exam's seeds are 101 to 103, and classes are seeds 1 to 8 | A graduate is not examined in the world it grew up in |
| A school's record holds the exam beside the codes | The launcher's report and the open world read what a school was worth without holding it again |
| Every habitat's school is held by the same course, and the open world's without settling | One course makes the schools comparable. Know-how and diligence are in no code, so a settling class could not pass them on |
| The stored schools are compiled into the logic library from the text files in `schools/` | A program, the launcher and the tour have them wherever they start from, and a moved executable loses nothing; the files stay the source, so a change of a school reads as a diff |
| No test holds a stored school against today's rules | Whether a release trains its graduates again is open ([issue 592](https://github.com/SMB-M87/Kinetra-Lab/issues/592)), and the open world is to carry on from brains of the release before |
| The world of the release has a tribe per habitat's school, with as many creatures of each | A viewer tells by color where a line was trained, and no school starts ahead |
| The open world has one seed, 4, whatever the launcher's | The world of a release is one world: the same for everyone who opens it, and the same place in the release after. Of the seeds 1 to 12 it is the one on which the four tribes live together longest |
| A stored world holds the whole state, the random streams included | Only then does it go on as the world would have, which a test can hold it to, tick for tick; a world made again from its creatures alone would be another world from the first tick |
| The release's world is compiled in from `worlds/open.world`, like the schools, in pieces of 60,000 characters | A string literal longer than 65,536 characters is more than C++ compilers must take, and Clang's `-Wpedantic` refuses it |
| The release's world is compiled in from `worlds/open.world`, like the schools | The launcher and a moved executable have it without a file beside them, and the world's change from release to release reads as the diff of one file. It is 587 kB, a third of that compressed, and most of it is its creatures' brains, whose number the population's limit bounds |
| A release stores its world after ten simulated minutes, the first and every next time | Long enough for a change to show (about thirteen generations), and for the first world the last moment at which all four tribes live. One fixed step keeps the releases comparable |
| The hand exists only in the window, and the tally keeps what it did | A run without a window is a measurement; a touched window run says so in its statistics and in a stored world's tally, so the two are never confused |
| The hand's food goes above the food limit and comes from the world's own random stream | It is the user's, not the meadow's growth, so the limit does not take it away; the stream keeps a touched world deterministic: the same touches give the same world |
| The hand works in every habitat | It costs nothing to allow, and the maze and rift show best that food a creature cannot reach is not eaten |
| A session of a stored world restarts as that world stood | The world of a release is one world; a restart that founded another from its founders would leave it |
| The settings are the reader's, except the world's shape | The open world of a release is to live on under the rules of the next one. The habitat, the extents, settling, tools and the patches are what the stored state was made in, so those come from the file |
| A random stream is stored as the standard's words, not as the library writes it | Windows' Clang build uses libc++, which cannot read the 625 numbers libstdc++ writes; the release's world must open on every platform |
| Text, with a float as the digits of its bits | The stored schools and generations are text too, a file reads the same on every platform, and a version line refuses what another layout wrote |
| Read by taking every structure apart by name | A member added to a creature, a camp or the tally without a place in the file fails to compile, instead of being lost in silence at the first restore |

**Tournaments.** `--tournament` takes three or more grazer codes or code files and a duration in simulated seconds. Every pair duels twice at the same seed and habitat, swapping which entry starts as tribe 0. Both legs keep the ordinary duel rules, including exact copies of the founders and no rescue. A win earns three points, and a draw earns one for each entry. Equal scores share a place. The pair results show survivor counts in entry order for both legs. Entry numbers follow the command-line order. Hunters are eligible for `--duel` against a grazer.

## Run it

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
./build-release/kinetra_evo --open-world                                    # the world of the release, as the launcher's OPEN WORLD
./build-release/kinetra_evo --graduates --habitat open --settle --seed 4    # that world from its beginning, founded by the graduates
./build-release/kinetra_evo --seed 1 --patches                              # food in three patches that move
./build-release/kinetra_evo --seed 7 --duel mine.evo mine.evo --handicap deaf --seconds 600  # against its deaf twin
./build-release/kinetra_evo --seed 1 --hunters demo --settle                # camps and fire, then huts, fields, carts, kilns and engines
./build-release/kinetra_evo --seed 1 --hunters demo --settle --crafts 1     # camps and fire alone
```

The program first prints what the school did. Five simulated minutes without a window, the school included, take about two seconds in a Release build.

**From the launcher.** Open [`kinetra`](../../launcher/README.md) and choose EVO. MEADOW and MAZE are available with or without hunters. RIFT has the breakable gate. RIFT WITH TOOLS adds crafting and experience. MEADOW WITH CAMPS is a meadow with hunters that settles, as `--hunters demo --settle` does. Every row uses the launcher’s seed and pupils from all three schools. `kinetra --variant evo` starts the meadow directly. HABITATS in the settings panel returns to the choices. In a Release build, the first start takes about two seconds while the founders go to school.

| Option | Meaning | Default |
| --- | --- | --- |
| `--seed N` | Seed of the teacher runs, the pupils and the meadow | 1 |
| `--school NAME` | Choose `demo`, `dotio`, `i4sim` or `all`. Each school contributes one founder and one tribe | all |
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
| `--hold-school FILE` | Hold the school of `--habitat`: a class per seed from `--seed` on, each `--seconds` long (900 unless given), examine each graduate and write the school's record to `FILE`. Takes `--school` or `--unschooled` for the founders and nothing else | off |
| `--classes N` | With `--hold-school`: the number of classes, 1 to 1,000 | 8 |
| `--exam-seconds N` | With `--hold-school`: the length of each of the exam's duels in simulated seconds | 600 |
| `--graduates` | Found the world from the graduates of the stored schools, a tribe per habitat's school, instead of the labs' pupils. No school is held, and the census counts the living per habitat's school. Not with `--school`, `--unschooled`, `--load` or `--duel` | the labs' pupils |
| `--stored-schools` | Print the schools of this release, a row per habitat: its graduates and what their exams came to. Takes no other option | off |

**The maze.** Each school can start in any habitat. In the maze, creatures sense the walls and can slide along them. Food and new arrivals are placed on open floor. The habitat is selected when a run starts, including when a stored generation is loaded. With the same school selection and seed, the habitats start with the same brains. Starting positions can differ because terrain affects placement.

**The rift.** Twelve separate impacts break the purple gate on the east wall. A creature that keeps pushing counts once until it backs away a body radius. Opening the gate adds a purple biome with a food cache and leaves a passage through the old wall. Creatures cross it in either direction and the overview camera fits the enlarged floor. The headless census reports the opening tick. With the Demo school, seed 7 and experience enabled, the gate opened after about 52 simulated seconds.

**Stone tools.** With `--tools`, grazers with enough energy look for loose stones. Two stones make a wedge that the grazer carries to one of the two amber work sites. At the gate, a wedge does the damage of three impacts and is spent. At the solid wall, the grazer retrieves it and chooses where to try again. A grazer that gets hungry looks for food and keeps its materials. Tool work ends once the rift opens. The window and the headless summary report gathered stones, crafted wedges, placement attempts and placements that helped open the gate.

With `--experience`, a grazer increases a site's value when a placement advances the gate and decreases it after a failed placement. Both sites start with equal value, and the grazer occasionally explores even after it forms a preference. The neural network steers to the selected target as it does when foraging. The site memory belongs to the individual, and each newborn starts with empty hands and fresh memory.

In the controlled site-choice test, feedback increased useful choices on all four seeds. In three pairs of 75-second Demo runs (seeds 1, 2 and 7), useful placements were 6 of 11 with experience enabled and 8 of 16 with it off. Opening was faster on seed 1 and slower on seeds 2 and 7. These runs include movement exploration as well as site learning.

**The window.** Grazers are discs in their tribe's color, brighter with more energy, with a light dot where they face. Hunters are rings in their tribe's color around a dark core. A creature that calls has a pale circle around it, wider and brighter the louder it calls. Food is green, a patch is richer ground under it, and rocks and maze walls are gray. The two lines at the bottom left show the living grazers per tribe as `T0`, `T1` and `T2` when present, then the hunters, the grazers caught and the creatures calling. The graph at the bottom right shows the number of creatures over the last ten simulated minutes, with the hunters among them in red at the foot of each bar. In a settling world, wood lies as brown sticks and stone as pale squares, and a creature shows what it carries above its body. A camp is a round of trodden ground inside a ring in its tribe's color, with its pile as a row of wood above a row of stone, its hearth as a ring of stones and its fire as a flame that flickers; the ground in a fire's light is warmer. A hut is a brown house on a round of trodden ground, which is its shelter. A field is a round of dark soil inside a fence, with a sprout for each seed in it. A cart is a small bed between two wheels: at the edge of the camp's ground while it waits, and behind the grazer that pulls it. A kiln is a brick stack whose mouth glows while it works, under puffs of smoke; the ground its smoke lies on is gray inside a gray ring. Metal is a row of pale bars above the pile, and an engine is a pale body on a dark flywheel at the upper edge of its field. A creature that knows fire carries a spark on its back, so a find can be seen spreading. Three more lines count the camps, fires, huts, fields, carts out, kilns, engines, pieces of metal and pieces delivered, then the grazers that know each craft and their mean diligence, and name the latest event of the chronicle. A click on a creature makes the camera follow it and shows the reach of its senses, a line to the food it smells and its brain at work. Every sense, hidden unit and output (FWD, LEFT and CALL) is a square (orange positive, blue negative), and lines show the heavier weights. A build without the runtime needs `--seconds`.

**Reading a call.** Select a caller to see lines to the living creatures that heard it at their last decision. A pale ring marks each listener and an arrow shows where it is moving. The brain panel counts the listeners under HEARD BY. Each listener uses the loudest call it received. You can pause to inspect the links.

| Control | Effect |
| --- | --- |
| Click | Select and follow the creature under the pointer. Clicking empty ground clears the selection |
| Right click | The hand: scatter twelve pieces of food within 2.5 units of the pointer, including while paused. In a settling world, enable LIGHT FIRE WITH HAND in Settings to use right-click on cold hearths instead |
| LOCK CAMERA / UNLOCK CAMERA | Toggle following in the selected creature’s brain panel |
| NAME CREATURE | Name the selected creature for this run |
| Space | Pause and resume |
| WASD or arrows | Release camera lock and pan while keeping the selected creature’s brain open |
| Wheel | Zoom, from half the meadow's fit to 120 pixels per unit |
| Ctrl or SETTINGS | Lab's settings panel: statistics, Debug Mode, frame times, controls, HABITATS and Exit. HABITATS returns to the launcher's page of habitats; in `kinetra_evo`, which has no such page, it closes the window |
| Shift+Ctrl | The debug menu: RUNNING, SINGLE TICK, UPS (up to a million ticks per second, to let generations fly by), FPS, RESTART (the next seed, or for a stored world that world as it was stored) and ZOOM. Open LAYERS to switch on velocity arrows, sight ranges, goal lines or terrain outlines independently |

**Open world.** The launcher’s OPEN WORLD habitat is the world of the release: the stored open world (above), which goes on from the tick it was stored at, with its camps and fires where they stood. RESTART in the debug menu goes back to it as it was stored. The camera reveals seeded terrain in squares as you pan, even while paused. Creatures also reveal terrain as they travel, with food and building materials spawning near the population. Returning to a place reveals the same rocks and ground. The starting meadow’s dimensions set the initial camera fit.

**The film.** `--record` draws the run as the window shows it, twenty frames per second of film at half the window's size, and writes each frame into a GIF with the lab's own writer: a color table per frame, and only the pixels that changed. Four simulated minutes at speed 12 are 401 frames of 640 by 400 pixels in about 6 MB and take some eight seconds to film (measured on 2026-12-05 with software rendering). The window is on screen while it films; where there is no display, SDL's offscreen driver films just the same (`SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1`), which is how the tests run it.

**Naming a creature.** Select a creature and click NAME CREATURE in its brain panel. The window pauses while you type. Enter saves the name, Escape cancels, and Enter on a blank field clears the name. Names can use up to 24 basic Latin letters, digits, spaces or hyphens. The selected creature shows its name over the world while you follow it. Names last for the current run.

**Lighting a hearth.** In a settling world, enable LIGHT FIRE WITH HAND in Settings and right-click an existing cold hearth. The hand supplies the first charge of fuel. Once it burns through, the camp uses its own wood as usual. The camp's knowledge and stock are kept on lighting. The HUD shows the result and counts the fires in the touched run. Turn the setting off to scatter food again.

**Stored generations.** Storage is off unless `--save` asks for it. A stored generation is a text file with a line per creature: its number, parent, generation, tribe, role, food (or prey), children, energy, age and its genome, every float as the eight hexadecimal digits of its bits, so a file reads back bit for bit on every platform. A hundred creatures are about 310 kB. `--load` puts exactly those brains, one creature each and unmutated, in a fresh meadow, grazers first and hunters after: new places, new food and the energy of a newborn, because what is kept is who the creatures were, not where they stood. A file with brains of another layout is refused with the reason, so generations stored before the hunter senses and the call (format versions 1 and 2) no longer load. The layout line names the senses, hidden units and outputs. A handicap is not stored: pass `--handicap` again to a run that loads the file. Know-how is not stored either: a loaded generation knows nothing, as founders do, and has to find fire again. The lab keeps this storage itself until Lab has saved user data (issue 475).

**Stored worlds.** A stored generation holds brains for a fresh meadow; a stored world holds the world. `--save-world FILE` ends a run without a window by writing all of it as text: the creatures with their brains, places, senses, traits and what they carry, the founders a rescue draws from, the food, the patches, the loose material, the camps with their piles, fires, huts, fields, carts, kilns, metal, engines and mines, the chronicle, the tally, the rocks, the walls, the rift's state, the squares of open terrain that were revealed, and the state of the six random streams. Floats are the hexadecimal digits of their bits and a random stream as the C++ standard prescribes for its engine: its last 624 words, oldest first. libstdc++ writes an engine otherwise, as the 624 words of its batch and its place in it, which libc++ cannot read, so `random_state.cpp` turns that into the standard's words, by undoing the twist that made the batch, and reads either form. A file is therefore the same, and goes on the same way, whichever standard library wrote or reads it. `--load-world FILE` goes on with it, in the window, in a film or without a window, and `World::restored()` is tested to go on tick for tick as the world that was never stored, in every habitat. A world of 107 creatures is about 590 kB. A world with a hand-lit fire is saved as version 3 with the extra count. Worlds without one use version 2. Evo reads both versions.

A stored world does not hold the settings. They are the rules of the program that reads it, which is what lets the open world of a release live on under the rules of the release after ([issue 575](https://github.com/SMB-M87/Kinetra-Lab/issues/575)). Only what is the world's own shape is in the file and replaces the reader's: its habitat, the half extents it started with, whether it settles and has tools, and its patches. `--load-world` therefore takes the lab's own rules, those of `--patches` for a world with patches, and `--imitation` and `--experience` on top; a duel and a run from `--load`, which live by rules of their own, cannot be stored as a world.

The census of a run without a window lists the creatures and the grazers by school, the food, the mean and largest generation, and the mean energy. It also shows births, deaths by starvation and age, pieces eaten and rescues since the start, and last the living hunters, the grazers they caught and the creatures calling.

## Invariants and contracts

- **Deterministic.** The same settings, seed and founders give the same meadow after every tick, on every platform: every draw goes through Kinetra's `random.h`, every length and direction through its `math.h`, and no angle is computed anywhere (a body's direction is a unit vector, a sector is found by comparing coordinates). A recorded fingerprint holds CI's three compilers to it.
- **A restored world is the stored world.** Under the settings it was stored with, `World::restored()` gives a world that writes the same file again and that is, after any number of ticks, the world the stored one would have been. What is not in the file is made again from what is: the obstacles from the rocks, walls and bounds in the order the world made them, and the open terrain from its seed and the cells that were revealed.
- **Two random streams** per meadow, one for where things appear and one for how genes change, so a change in one does not shift the other.
- **The school only reads.** `kinetra_evo_school` includes the teachers' headers privately and calls their headless interfaces. `kinetra_evo_logic` depends on `Kinetra::Simulation` and Lab's headless helpers. The school target is the exception described in the [Lab boundaries](../../.agents/README.md#lab-boundaries). When moving the Evo executable to another directory, bring `i4sim-blueprints` alongside it for `--school i4sim` and `--school all`.
- **Order.** Creatures are kept oldest first; a tick decides, moves and feeds them in that order, then breeds, then removes the dead, then grows food, then rescues. In a settling world each creature takes its turn at camp work before any of them senses, and fires burn, fields ripen, camps are left and pieces appear after the food has grown. A hunter catches when it moves: a grazer caught earlier in a tick does nothing more in it, and has no child.
- **Patches change nothing without them.** A run without `--patches` draws exactly as before: the food at the start and every later piece take the same draws, so the recorded fingerprint stands. With patches, each piece and each new patch takes its draws from the placement stream.
- **Settling changes nothing without it.** A run without `--settle` takes no draw for it and decides nothing by it, so the recorded fingerprints stand. With it, loose pieces and the food of a field take their places from the placement stream, and whether a try catches is drawn from a stream of its own, so a change of a chance moves no piece. A child's step in diligence has a stream of its own too.
- **A camp's light stays inside the outer walls**, and camps keep their spacing; rocks and inner walls may stand in a light, and it shines past them. Huts and fields stand on sites inside the light, clear of rocks and walls, and a camp with no free site builds no more.
- **A camp spends on huts, fields, carts, kilns, metal and engines only what its fire can miss**: it makes them while its fire burns, and its pile keeps half its limit through every such piece of work. The settings are refused when the dearest of them would not fit above that half.
- **A world is the same with and without smelting and the engine until its first cart is made**: until then no camp keeps a stone for a kiln. The ladder up to the wheel (`--crafts 4`) is the world recorded before industry, with its fingerprints.
- **Smoke takes no draw from a stream.** A piece of food whose place lies in smoke is lost after its place was drawn, so the food that does grow lies where it would have without the kiln.
- **Metal is only made, held and used**: what the kilns smelted is what the camps hold, what the engines took to be made, and one piece for every four sowings of an engine.
- **Know-how only grows in a life.** A creature never forgets; knowledge ends with the last that had it. A hunter knows nothing and carries nothing.
- **With a drift of zero, every grazer has the founders' diligence** and the world takes no step for it: the worlds recorded before lines differed stand, with their fingerprints. With drift, a diligence stays within 0 and 1, and a creature keeps the one it was born with.
- **Rescue.** Below six grazers a mutated grazer founder walks in every second, so a run never ends empty. It carries its founder's handicap, as a child carries its parent's. Below two hunters, a hunter founder does the same, when the run has one. The tally counts both, and a run that needed none shows zero.
- **Every creature is accounted for.** The living are the founders, plus births and rescues, less those that starved, aged or were caught.

## Changing this module

- **A new sense** goes into `evo::senses` in `brain.h` and into `sense()`; every teacher then gives it through the same function. It changes the genome's length, so recorded fingerprints and any stored genome change with it.
- **A new teacher** is a file in `src/school/` that turns its lab's agents into `Sensor`s and their acceleration into actions, as `demo_teacher.cpp` does, and links that lab's logic library privately. Give its founders a tribe of their own.
- **A change of the brain's layout** makes every stored generation unreadable, on purpose: `read()` refuses a file of another layout. Raise the format's version when the file itself changes.
- **A new member of `World`, `Creature`, `Camp`, `Founder`, `Tally` or another structure a world is made of** needs a place in `world_state.cpp`, in `store()` and in `restored()`: the structures are taken apart by name there, so a member without a place does not compile, but a new member of `World` itself is only caught by the cases that run a restored world on. Raise the format's version when a file written before can no longer be read.
- **A change of the meadow's rules** changes the recorded fingerprint in `world_tests.cpp`: run the case, check that the change is the one meant, and record the new value.
- **A change of the patch regime** (`with_patches()` in `world.cpp`) changes what `--patches` means in the program and in a tournament at once; the measurements above were made with three patches, smell at one sense range and hearing at 80 body radii, so measure again.
- **A new craft** is a bit in `Craft` and a place in `ladder` in `settling.h`, with `craft_count` raised; what it takes and gives as fields of `WorldSettings`, with their checks in `World`'s constructor; when a camp wants one in `World::wants()`, its cost in `cost_of()` and what it makes in `raise()`, all in `settling.cpp`; a count in `Tally` and `Census`; and its name in `main.cpp` and in the window's lines. If it takes a material in a new way, say so in `takes()` and `demand_of()`, or nobody brings it. Give it an effect that a census can show, and measure it across seeds against the ladder that ends before it (`--crafts`).
- **A change that cannot read the stored open world** (a new format version, a brain of another layout) fails `kinetra_evo:the stored open world is…`, on purpose: a release cannot lose its world unnoticed. Either let the reader take the version before as well, or found the world anew with `kinetra_evo_found_open_world` and say so in the release.
- **A change of the meadow's rules or of a lab's school** leaves the stored schools as they are: their graduates were trained and examined under the rules before, and no test says so. `cmake --build --preset release --target kinetra_evo_hold_schools` holds them again; replace the tables above with what `--stored-schools` then prints.
- **A new habitat** brings a school with it: add it to `evo::habitats` in `world.h` and to the two lists of habitats in `CMakeLists.txt`, and hold its school (`--habitat NAME --hold-school labs/evo/schools/NAME.school`). The case over the stored schools fails until it has one. Nothing in `hold_school()` knows the habitats by name.
- **Mathematics stays in Kinetra**: `python3 tools/math_check/check_math.py` reads this folder too.

## Tests

`kinetra_evo_tests` (cases `kinetra_evo:`) covers the brain (bounds, learning lowers the error and leaves the call alone, mutation, seeds), the senses (sectors, the body frame, neighbors and obstacles by their gap, the loudest call heard beyond sight, the same senses in a turned and moved scene), the cost of calling, the creature codes (the brain within half a step, the role exactly, the same code again, nearly the same decisions, a wrapped code, refusals with the reason), the meadow (the same seed twice, a recorded fingerprint, walls and rocks, the account of births and deaths, starving, rescue, refused settings) imitation (it spreads foraging among random brains and leaves the brain as born alone), the hunters (a hunter that smells, chases and catches a grazer, which feels it coming; lines that keep their role; the account with the caught; a rescue of their own), and the schools (lessons within range, the same lessons twice, a pupil of Demo that imitates and then forages better, a pupil of Dotio that imitates and ends below predicting zero, a pupil of i4sim that beats zero on its own floors, the census per tribe, a run's founders: one random brain without school, a hunters' founder that changes no grazer founder, and a schooled founder that is the pupil of its school's recipe and is reported once). The same suite covers the session's `Application` without a window: the camera's fit, ticks by UPS, pause and single tick, selection, the history, restart and the debug rows. `kinetra_evo_graphics:` (suite `kinetra_evo_presentation_tests`, with an OpenGL context) reads a drawn frame back: a creature in its tribe's color, a hunter's ring and dark core, nothing outside the walls, and a click that opens a brain. The GIF writer is tested against a decoder written for the test (`film_tests.cpp`): frames read back exactly, a still picture costs little, a frame with more colors than a table holds stays close, a long frame fills the dictionary and starts it again. A graphics case films a session and checks the file and what the film did to the session. The stored-world cases (`world_state_tests.cpp`) run a world, store and restore it, run both on and compare them whole, bit for bit: a meadow with hunters, a maze with imitation and experience, a meadow of patches with a deaf line, a settling world with camps, know-how and a chronicle, a rift before and after its gate opens, with tools, and a settling open world with terrain a camera revealed; a world restored under other rules keeps its own shape and takes the rules; and fourteen kinds of damaged file are refused with what is wrong. The random-stream cases (`random_state_tests.cpp`) turn a stream into the standard's text and back at every place in its batch that matters, and hold that the stream draws the same 2,000 numbers after. `kinetra_evo_arguments:world` stores a world with the program, goes on from the file and compares the result, byte for byte, with one run of the whole time. An application and a session of a restored world go on from its tick, and a restart is that world again. The open-world cases (`open_world_tests.cpp`) read the release's stored world under today's rules: it is the open, settling world of the graduates on the world's seed, a tribe of every school lives in it, the file is byte for byte what the restored world writes, and it lives on under rules it is given; `kinetra_evo_arguments:open-world` runs it through the program. Release admission cases check depleted and extinct tribes, a full population, deterministic arrivals and a round trip through the saved world. The hand's cases (in `world_tests.cpp`, `application_tests.cpp` and the window's) scatter food on free ground around a point, above the food limit, off a maze's walls and on open land not yet revealed, none outside a walled meadow; the same touches give the same world and a touched world goes on another way; the application scatters while paused and its status names the count, and a right click in the window scatters under the pointer. The release world tests light a cold hearth, restore the saved intervention and confirm the world can run on. A session test switches the hand tool in Settings and uses both actions while paused. The naming tests cover reselection, restart, loading a world, submitting and canceling text, and the name drawn beside the creature. The archive cases store a grown meadow and read it back bit for bit, found a meadow of exactly its brains, and refuse twelve kinds of damaged file with what is wrong; `kinetra_evo_generations` runs the program twice, storing and then loading. `kinetra_evo_duel` prints a creature's code and duels it, once as text and once from a file, against itself. `kinetra_evo_arguments:tournament` compares both legs of each pairing to separate duels and checks scoring, ties and input validation. The launcher's row is tested with the launcher ([its tests](../../launcher/README.md#tests)): all eight configurations, HABITATS, and the same meadow as this program's recipe gives. `kinetra_smoke:evo` runs the window for 120 frames, `kinetra_smoke:evo-record` films six simulated seconds into the build directory, and `kinetra_evo_arguments:` checks the program's refusals and a census with hunters. Not covered: how well a whole curriculum teaches, and how evolution goes over long runs; both are watched, not asserted.

```sh
cmake --build --preset dev --target kinetra_evo_tests kinetra_evo
ctest --preset dev -R '^kinetra_evo'
cmake --build --preset graphics --target kinetra_evo_presentation_tests kinetra_evo
ctest --preset graphics -R 'kinetra_evo_graphics|kinetra_smoke:evo'
```

The school cases of a habitat (`graduates_tests.cpp`, and one in `school_tests.cpp`) cover the graduate of a class: the living grazer with the most children, the oldest of equals, as its code holds it, and none where only hunters live; an exam of six duels and three trials each, which a walker wins from a sitter and a sitter loses, with the food of the trials' own sum; a class that pairs its graduate with the founder of its own line and is the same class every time; a school that holds a class per seed from that seed's founders and reports each; a record that reads back as written, also with Windows line ends, and thirteen kinds of damaged record refused with what is wrong; the totals of a school's exams; the stored schools, one for every habitat, each of eight examined graduates of the classes 1 to 8 that outlive their pupils; and the founders of a world of graduates: one per graduate, a tribe per school and a school in turn, which give the release's world twelve creatures of each school. The trial cases (`trials_tests.cpp`) cover the duel and the foraging trial the exam is made of. `kinetra_evo_arguments:hold-school` runs the program: two short classes, the record it writes, a graduate from it in a duel, and a record that cannot be written; `kinetra_evo_arguments:stored-schools` checks the row of each of the four schools, and `kinetra_evo_arguments:graduates` a world of graduates: no school held, and a census column per habitat's school with twelve in each. What a school is worth is measured, not asserted: the table above.

The experience test covers reward after a meal and the birth genome. The rift tests cover sustained contact, expansion, the food cache, crossing the gap, and the camera and rendering of the second biome.

The crafting tests cover preference after feedback across four seeds, material conservation, gate opening through tool use and the visible work sites.

The patch tests cover food that grows only inside its patches, a piece for each in turn; a patch that sprouts elsewhere, clear of rocks and walls, exactly when it has grown its pieces, and leaves them behind; patches in a maze; the regime of `--patches` in every habitat; and refused patch settings. The handicap tests cover a deaf creature whose hearing senses stay zero beside a listener that hears the same caller, a mute creature that makes no call and pays for none, and lines that keep their handicap through births and rescues. `kinetra_evo_arguments:patches` and `kinetra_evo_arguments:handicap` run the program with each option, `kinetra_evo_duel` also duels a code against its deaf twin among patches, the tournament case plays its legs among patches, and a graphics case reads a patch's ground back from a drawn frame. The call cases check the source of the loudest heard call and the absence of a source for silence and deafness. A graphics case reads the selected caller’s link and the listener’s movement arrow from the frame, including a deaf creature within range. The value of calls is measured above.

The settling tests (`settling_tests.cpp`) cover pieces that appear in turn up to their limit and only in a settling world; a fed grazer that gathers two pieces, founds a camp where one fits, delivers, and stops when the camp wants no more; a try that uses the wood of a lighting and catches with its chance, and the chronicle of a find; a fire that burns its pile down at its rate and goes out, and a camp left with its tribe; a grazer in the light that a hunter neither smells nor catches and that rests at half the cost, beside the same grazer caught without fire; the walk to the fire with a hunter in sight; fire learned in the light of the tribe's own fire and by no other tribe; a child taught by its parent; pieces dropped at death; and refused settings. For the later crafts they cover huts raised while the fire burns, on sites of their own and from the wood beyond half a pile; a try at the next craft that uses its material and catches with its chance; the walk to a hut with a hunter in sight and no fire, and the hunter that does not smell the grazer there; a sowing that costs its energy and seeds that ripen into food on the field; a cart taken out at the camp, the larger load it carries and the cart left there when nothing is to fetch; a piece fetched with a cart from as far as food is smelled, and on foot only from sight; and the crafts of a camp learned in its light. For industry they cover a kiln built on a site of its own, a piece of metal for every six seconds of its work until the store is full, and one stone and one piece of wood for each, so that nothing delivered is unaccounted for; food that does not grow in the smoke of a kiln that works, except on a field, and grows there again when the kiln stands still; and an engine made of metal that sows with no grazer on the field, ripens the field faster than a field without one can, wears out a piece of metal for every four sowings, and is not made where a kiln makes no metal. For diligence they cover the energy a grazer works from, a child's step from its parent's value within the bounds, lines that all keep the founders' value without drift, and the census of it. Four fingerprints are recorded: of a world with fire alone, of one with the ladder up to the wheel and of one with the whole ladder, all without drift, and of one where diligence evolves. The scenarios of fire hold on four seeds each. `kinetra_evo_arguments:settle` runs the program with the option, `kinetra_evo_arguments:crafts` with a ladder of one, and `kinetra_evo_arguments:diligence` with a fixed diligence; `crafts-alone`, `crafts-none`, `drift-alone`, `diligence-high` and `drift-negative` check the refusals, and `kinetra_evo_arguments:settle-tools` the refusal with `--tools`. Three graphics cases read a camp's ground, hearth, flame and light, a village's huts, shelter, field and waiting carts, and a kiln, its glowing mouth, its smoke on the ground and an engine, back from drawn frames. Not covered: what the crafts, industry and diligence are worth, which is measured above and not asserted, a cart drawn behind its puller, and the puffs above a kiln.

## Open points

- Settling is the first part of a world that builds ([issue 263](https://github.com/SMB-M87/Kinetra-Lab/issues/263)). Stores and roads, a world that grows by regions, and what lies beyond are steps of their own.
- Industry feeds no more grazers than a census can tell (measured above): it moves food from the meadow to the fields. Whether it helps against hunters needs more than eight seeds. Metal powers engines and opens mines; tools of metal, or a cart that an engine pulls, are not there.
- A camp works only at a delivery. A camp whose piles are full and whose fire takes no wood would never work again; a burning fire prevents that, and the tests that switch the burning off have to mind it.
- A camp among rocks can have no free site left for a kiln, as for a hut or a field: it then goes without. In a world with one such camp the tribe never smelts.
- Huts and carts add little that a census shows. A hut shelters only 1.5 units around it and a fire shelters the whole camp, so a hut matters only while a fire is out, which is seldom now. A cart fetches from farther, but the meadow's material is not scarce. Both may come into their own with stores, with material that lies far out, or in a habitat with long walks.
- With hunters, how far a tribe climbs differs much between seeds (56 to 103 grazers). On one seed of eight the hunters kept the grazers too few to get past huts.
- Work pays the tribe and not the worker, so lines grow lazier (measured above). What would make work pay the one that does it is open: a share of what it brings, a hut of its own, or a field whose food goes to the sower's kin first.
- A tribe learns only at its own fires. Whether tribes should learn from each other, by watching or by trade, is open.

- What a habitat teaches that another does not is not shown by the schools' exam: graduates of the maze and of the meadow are level, in both habitats, and every graduate is of Demo's line (measured above). An exam that asks for what a habitat demands, classes per lab's school, hunters at school and whether a release trains its graduates again are [issue 592](https://github.com/SMB-M87/Kinetra-Lab/issues/592).
- The world of the release does not keep its four tribes: within half an hour one school's line has it on most seeds (measured above). What would let lines of several schools live side by side, such as food only some can reach or regions far apart, is open, and so is storing the world for the release after ([issue 575](https://github.com/SMB-M87/Kinetra-Lab/issues/575)).
- The stored schools were held under the rules of 2026-12-06. A change of the meadow's rules since does not show in them until they are held again.
- The window stands still while the founders are at school, in the launcher and in this program: nothing on screen says so ([issue 550](https://github.com/SMB-M87/Kinetra-Lab/issues/550)).
- Window sessions can light hearths and name creatures. Saving changes made in the window is part of [issue 475](https://github.com/SMB-M87/Kinetra-Lab/issues/475).
- Release preparation brings each school's population back to at least eight grazers. In a long run, competition can still wipe out a tribe and its line of descent. Whether different habitats or food sources can sustain several tribes over time is open ([issue 575](https://github.com/SMB-M87/Kinetra-Lab/issues/575)).
- The window and a film cannot store yet: a generation and a world are stored by a run without a window. A world stored under `--crafts`, `--diligence` or `--drift`, which change the rules of settling, goes on under the lab's own rules when it is loaded, because `--load-world` does not take those options yet.
- A film is half the window's size, at which the small text of the brain panel cannot be read; a film at full size, or a larger panel while filming, is due.
- A film shows one run; a film that sets generations side by side, or one made by the daily video's steps (issue 487), is not there yet.
- Whether grazers learn to flee from hunters, and hunters to cut them off, has not been measured. A census of catches per grazer and hunter over long runs would show it.
- Hunters have the same body as grazers. A hunter that is faster but pays more to live, or a grazer that hides in a herd, is not there yet.
- Calls do not pay yet, in the meadow or among patches: evolved brains lean on them without gaining by them. What may give a caller a reason: food that takes more than one creature to open, as the rift's gate does, a hunter that only some see, or a voice that tells kin from strangers. Each is a change of the meadow to measure on its own, with the deaf and mute lines as its control.
- Which of two copies of one brain wins a duel is a matter of its seed, and among patches such a duel usually ends with one line gone: an experiment needs several duel seeds and a twin left as it is beside it. A handicap is the second creature's only, so a duel cannot give it to tribe 0.
- A patch world crashes now and then. A run is rescued by its founders; a duel, which has no rescue, can end with nobody. Whether more or smaller patches steady it has not been measured.
- Why some evolved brains lose to a mute twin every time and others beat it has not been looked into; the brain panel of a creature in such a duel would show what its hearing senses drive.
- How much the new experience mode helps over multiple seeds is open, as is whether imitation strength could itself evolve.
- An evolved brain back in a lab, such as an ally in Dotio (issue 480).
- A tournament uses one seed for every leg. Repeat it with another seed to see how the standings change.
- Neighbors are sensed by their position only: a teacher that avoids by a neighbor's velocity is imitated roughly.
- Sensing compares every creature with every other; a spatial grid is due before meadows of thousands.
