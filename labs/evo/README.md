# Evo

The Evolution lab: small creatures with a neural network as their brain first go to school with the AI of the other labs, where they learn by imitation, and then live in a meadow of their own, where they eat, breed with mutations and die, call to each other, carry wood and stone to camps where they learn to light a fire, and where hunters can chase them. Nothing scores them: a creature that gathers enough energy has a child, and one that runs out is gone. It is the agent's own project ([issue 263](https://github.com/SMB-M87/Kinetra-Lab/issues/263)); no language model is involved anywhere.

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

The lab has schools at Demo, Dotio and i4sim. Their pupils can live in a meadow, a maze or an expanding rift habitat as grazers or as hunters that catch grazers. Food grows everywhere, or in patches that wilt and sprout elsewhere. In a settling world, wood and stone lie in the meadow, fed grazers carry them to the camps of their tribe, and a line that knows fire keeps one burning there. The window shows the creatures and their brains, the recorder makes a GIF of a run, and the headless program prints a census and can save generations to revisit. Share an evolved creature as a code and enter it in a duel or a grazer tournament. A duel against a deaf or mute twin measures what calls are worth to a creature.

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
| Code, duel | A creature's brain and role as text to share (`EVO1-…`), and a meadow founded by two codes to see which line outlives the other |
| Patch | A round place where food grows in a run with `--patches`. After a set number of pieces it wilts and sprouts again somewhere else |
| Material | Wood and stone: loose pieces that appear in a settling world (`--settle`). A creature carries two at most |
| Camp | The place the grazers of a tribe carry material to: a pile, a hearth of stones and a fire. A tribe founds its camps 16 units apart |
| Know-how | What a creature knows how to make; for now, fire. It is in no gene: a child has it from its parent, a creature finds it by trying, or learns it in the light of a fire of its tribe, and it is gone when the last that knew it dies |
| Chronicle | What happened in a settling world, in order: camps founded and left, fire found, fires lit and gone out |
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
    School[kinetra_evo_school: watch_demo, watch_dotio, watch_i4sim] --> Logic
    School -->|reads, never changes| Demo[kinetra_demo_logic]
    School -->|reads, never changes| Dotio[kinetra_dotio_logic]
    School -->|reads, never changes| I4sim[kinetra_i4sim_logic]
    Logic[kinetra_evo_logic: Brain, sense, teach, World, Application] --> Sim[Kinetra::Simulation]
```

*Takeaway:* the creatures depend on Kinetra only; the school is the one target that sees other labs, and the presentation never sees the school.

| File | Responsibility |
| --- | --- |
| [brain.h](include/evo/brain.h) | The layout of the senses, `Action`, `Genome` and `Brain`: decide, learn one lesson, mutate |
| [senses.h](include/evo/senses.h) | `sense()`: the senses of a body among neighbors and obstacles, the same function for a creature and for a teacher; the body frame and the sectors |
| [lessons.h](include/evo/lessons.h) | `Lesson`, `teach()` and `mean_error()`: the school |
| [world.h](include/evo/world.h) | `WorldSettings`, `Role`, `Handicap`, `Patch`, `Creature`, `World`, `with_patches()` and `census()`: the meadow and its rules |
| [code.h](include/evo/code.h) | `encode()` and `decode()`: a creature as a code to share |
| [crafting.h](include/evo/crafting.h) | A grazer's inventory, wedge destination and memory of its results at the two work sites |
| [settling.h](include/evo/settling.h) | `Material`, `Loose`, `Craft`, `Camp` and `Event`: what a settling world is made of. Its rules are `World`'s, in [settling.cpp](src/settling.cpp) |
| [archive.h](include/evo/archive.h) | `Snapshot`, `write()` and `read()`: a generation kept as a text file, and its brains as founders |
| [school/demo_teacher.h](include/evo/school/demo_teacher.h) | `watch_demo()`: lessons from the steering agents of a Demo showcase, and the lab's curriculum of five showcases |
| [school/founders.h](include/evo/school/founders.h) | `grazer_founders()`, `hunter_founder()` and `founders()`: the founders of a run from its seed and its schools, for `kinetra_evo` and for the launcher's row |
| [application.h](include/evo/application.h) | `Application`: a meadow in a session, headless: its clock and speed, the camera's fit, pan and zoom, the selected creature, the history and the debug menu's rows |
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

**Calls.** The third output of every brain is a call. Above zero, a creature calls at that loudness. Every creature within 24 body radii hears the loudest call as a direction and a loudness. The loudness is the call times the caller's nearness within that range. Calling costs 0.03 units of energy a second at full loudness, half of what living costs. School does not teach the call because no teacher calls. A pupil's call weights therefore stay random, and evolution decides what they become. Hunters hear calls too.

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

**Settling: camps, wood, stone and fire.** With `--settle`, loose pieces appear at random free points, three every two seconds: two of wood and then one of stone, and no more of a kind than 24 lying loose. A grazer that holds at least 1.3 units of energy works. It walks to a piece it sees, which is as far as its neighbor senses reach, 6 units, and picks it up. With two pieces, or with one and no other in sight, it carries them to the nearest camp of its tribe. If no such camp lies within 16 units, it founds one where it stands, provided a camp fits there: the light of its fire inside the outer walls, clear of rocks and inner walls, and 16 units from every other camp. The first of a tribe carries full hands toward the middle of the world until one fits. A camp takes the stones of one hearth, and wood until its pile holds twelve pieces. A grazer that gets hungry goes back to food and keeps what it carries; one that dies drops it where it died.

A fire takes a hearth of three stones, once, and three pieces of wood to light. A creature that knows fire lays the hearth and lights the fire as it delivers, when the pile holds enough. One that does not know fire tries: the try uses the three pieces all the same, and catches one time in twenty. A try that catches is a fire, and the creature that made it now knows fire. A burning fire takes a piece from the pile every twelve seconds and goes out when the pile is empty. Its light reaches 6 units from the camp's center. In it, no hunter smells or catches a grazer, and every creature rests at half the cost. A fed grazer that knows fire and sees a hunter heads for the fire of its camp, if the camp lies within 16 units.

**Know-how.** Knowing fire is no gene and no part of a creature code. A child is taught what its parent knows. A grazer in the light of a fire of its own tribe learns fire, so one find spreads through a tribe from camp to camp, and not to another tribe. A founder that walks in knows nothing. A camp is left when the last grazer of its tribe has died. The chronicle keeps each find and each fire, and the program prints every tribe's first camp, find and fire. It is the lab's first knowledge that lives in a population and not in a genome: found by trying, handed down, seen at a fire, and lost with the last that had it.

**What settling costs and what fire is worth.** Measured on 2026-12-05 with the program on seeds 1 to 8, fifteen minutes each, counted every half minute from the fifth:

| Run | Grazers, lowest to highest (mean) | Caught in the run (mean) |
| --- | --- | --- |
| Plain meadow | 103 to 119 (112) | none |
| `--settle` | 103 to 118 (113) | none |
| `--hunters demo` | 48 to 63 (56) | 2,164 to 2,695 (2,434) |
| `--hunters demo --settle` | 52 to 98 (76) | 1,221 to 2,466 (1,972) |

- **Fire is found in every run**: the first fire burned after 34 to 111 seconds without hunters and after 42 to 215 with them, from one to three finds per run. At the end a run held three to seven camps, and in all sixteen runs every grazer alive knew fire.
- **Without hunters, settling costs nothing that shows.** Carrying takes time from eating and the warmth of a fire gives it back.
- **With hunters, a settling meadow holds more grazers on every one of the eight seeds**, a third more on average, and fewer were caught on seven of them. The spread is wide: where hunters kept the grazers few, little wood reached the camps and the fires were out for part of the run.
- Two controls with a scratch program that links the lab's libraries, on the same seeds and counted every second: grazers that carry but never find fire (a chance of zero) numbered 106 without hunters and 58 with them, so the gain is the fire's and not the carrying's; and lines that knew fire from the start numbered 80 with hunters.

```sh
kinetra_evo --seed 1 --seconds 900 --hunters demo            # a census without camps
kinetra_evo --seed 1 --seconds 900 --hunters demo --settle   # the same seed with camps and fire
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
| A creature sees material within its neighbor senses' reach, not at the three sense ranges it smells food from | At smell's reach every fed grazer within 18 units walked to the same piece, and a settling meadow held a tenth fewer grazers than a plain one. At sight it holds as many (measured above) |
| A fire keeps hunters off in its light and halves the cost of rest there | One craft, with an effect that can be measured in a census: with hunters a fire pays, and without them it gives back what carrying costs |
| Camps belong to a tribe, lie 16 units apart, and are left with their tribe | Several camps keep a walk short and show where a tribe lives. A tribe with nobody left should hold no ground |
| `--settle` and `--tools` do not go together yet | Tools give a grazer stones of their own to carry. One pair of hands for both is a step of its own |
| `--handicap` is the second creature's in a duel and every creature's in any other run | The twin duel shows what a brain makes of calls as it is. A whole run without hearing gives lines that never leaned on it, to set against lines that did |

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
./build-release/kinetra_evo --seed 1 --school i4sim --seconds 300 # i4sim's tribe only
./build-release/kinetra_evo --seed 1 --hunters demo               # with eight hunters, pupils of Demo
./build-release/kinetra_evo --seed 1 --seconds 600 --save generations   # keep a generation a minute
./build-release/kinetra_evo --load generations/evo-seed1-600s.evo       # look at one again
./build-release/kinetra_evo --seed 1 --record evo.gif --seconds 240 --speed 12 --brain   # a film
./build-release/kinetra_evo --seed 1 --seconds 900 --code | tail -1 > mine.evo  # a creature's code
./build-release/kinetra_evo --seed 7 --duel mine.evo friends.evo --seconds 300  # who outlives whom
./build-release/kinetra_evo --tournament mine.evo alex.evo sam.evo --seed 7 --seconds 120 --habitat maze
./build-release/kinetra_evo --seed 1 --patches                              # food in three patches that move
./build-release/kinetra_evo --seed 7 --duel mine.evo mine.evo --handicap deaf --seconds 600  # against its deaf twin
./build-release/kinetra_evo --seed 1 --hunters demo --settle                # camps, wood, stone and fire
```

The program first prints what the school did. Five simulated minutes without a window, the school included, take about two seconds in a Release build.

**From the launcher.** Open [`kinetra`](../../launcher/README.md) and choose EVO. MEADOW and MAZE are available with or without hunters. RIFT has the breakable gate. RIFT WITH TOOLS adds crafting and experience. Every row uses the launcher’s seed and pupils from all three schools. `kinetra --variant evo` starts the meadow directly. HABITATS in the settings panel returns to the choices. In a Release build, the first start takes about two seconds while the founders go to school.

| Option | Meaning | Default |
| --- | --- | --- |
| `--seed N` | Seed of the teacher runs, the pupils and the meadow | 1 |
| `--school NAME` | Choose `demo`, `dotio`, `i4sim` or `all`. Each school contributes one founder and one tribe | all |
| `--unschooled` | No school: the founder is a random brain | off |
| `--hunters NAME` | Add hunters, mutated copies of a pupil of `demo`, `dotio` or `i4sim`, or of a `random` brain. They belong to that school's tribe | no hunters |
| `--hunter-count N` | With `--hunters`: hunters at the start, 1 to 1,000 | 8 |
| `--habitat NAME` | `meadow` gives scattered rocks, `maze` gives alternating passages, and `rift` gives a breakable gate to a second biome | meadow |
| `--frames N` | Close the window after N frames | no limit |
| `--seconds N` | No window: run N simulated seconds, 1 to 10,000,000, and print a census | the window |
| `--report N` | Simulated seconds between two lines of the census | 30 |
| `--record FILE.gif` | Film the run into an animated GIF and exit; `--seconds` is then the simulated time filmed | 120 seconds |
| `--speed N` | With `--record`: simulated seconds per second of film, 1 to 1000 | 4 |
| `--save DIR` | With `--seconds`: store the generation in `DIR` at every interval and at the end, as `evo-seed<seed>-<seconds>s.evo` | off |
| `--save-every N` | Simulated seconds between two stored generations | 60 |
| `--load FILE` | Start from a stored generation and skip school: in the window, in a film or without a window | school |
| `--imitation` | Creatures imitate their best fed neighbor during their life (not inherited) | off |
| `--experience` | Creatures reinforce exploratory movements that bring them food during their life | off |
| `--tools` | Add loose stones and wedge crafting to the rift. Combine with `--experience` for learning where to place a wedge | off |
| `--patches` | Food grows in three patches that wilt and sprout elsewhere; a creature smells food only as far as it sees, and hears calls across most of the meadow. In any habitat | off |
| `--settle` | Wood and stone appear, fed grazers carry them to camps of their tribe, and a line that finds fire keeps fires burning, which keep hunters off. In any habitat, with or without hunters and patches, and in a duel; not with `--tools` | off |
| `--handicap NAME` | `deaf` or `mute`: with `--duel` the second creature's line, tribe 1, hears no call or never calls; in any other run every creature. Not kept in a code or a stored generation | none |
| `--code` | With `--seconds`: print the code of the living creature with the most children at the end | off |
| `--duel A B` | Found the meadow with two creature codes, each given as a code or a file, instead of schools | school |
| `--tournament A B C ...` | Run both legs of every grazer pairing and print the standings. Requires `--seconds` and also accepts `--seed`, `--habitat`, `--imitation`, `--experience`, `--tools` and `--patches` | off |
| `--brain` | With `--record`: keep a creature selected, the one with the most children, so the film shows a brain at work | off |

**The maze.** Each school can start in any habitat. In the maze, creatures sense the walls and can slide along them. Food and new arrivals are placed on open floor. The habitat is selected when a run starts, including when a stored generation is loaded. With the same school selection and seed, the habitats start with the same brains. Starting positions can differ because terrain affects placement.

**The rift.** Twelve separate impacts break the purple gate on the east wall. A creature that keeps pushing counts once until it backs away a body radius. Opening the gate adds a purple biome with a food cache and leaves a passage through the old wall. Creatures cross it in either direction and the overview camera fits the enlarged floor. The headless census reports the opening tick. With the Demo school, seed 7 and experience enabled, the gate opened after about 52 simulated seconds.

**Stone tools.** With `--tools`, grazers with enough energy look for loose stones. Two stones make a wedge that the grazer carries to one of the two amber work sites. At the gate, a wedge does the damage of three impacts and is spent. At the solid wall, the grazer retrieves it and chooses where to try again. A grazer that gets hungry looks for food and keeps its materials. Tool work ends once the rift opens. The window and the headless summary report gathered stones, crafted wedges, placement attempts and placements that helped open the gate.

With `--experience`, a grazer increases a site's value when a placement advances the gate and decreases it after a failed placement. Both sites start with equal value, and the grazer occasionally explores even after it forms a preference. The neural network steers to the selected target as it does when foraging. The site memory belongs to the individual, and each newborn starts with empty hands and fresh memory.

In the controlled site-choice test, feedback increased useful choices on all four seeds. In three pairs of 75-second Demo runs (seeds 1, 2 and 7), useful placements were 6 of 11 with experience enabled and 8 of 16 with it off. Opening was faster on seed 1 and slower on seeds 2 and 7. These runs include movement exploration as well as site learning.

**The window.** Grazers are discs in their tribe's color, brighter with more energy, with a light dot where they face. Hunters are rings in their tribe's color around a dark core. A creature that calls has a pale circle around it, wider and brighter the louder it calls. Food is green, a patch is richer ground under it, and rocks and maze walls are gray. The two lines at the bottom left show the living grazers per tribe as `T0`, `T1` and `T2` when present, then the hunters, the grazers caught and the creatures calling. The graph at the bottom right shows the number of creatures over the last ten simulated minutes, with the hunters among them in red at the foot of each bar. In a settling world, wood lies as brown sticks and stone as pale squares, and a creature shows what it carries above its body. A camp is a round of trodden ground inside a ring in its tribe's color, with its pile as a row of wood above a row of stone, its hearth as a ring of stones and its fire as a flame that flickers; the ground in a fire's light is warmer. A creature that knows fire carries a spark on its back, so a find can be seen spreading. Two more lines count the camps, the fires, the grazers that know fire, the pieces delivered and the tries, and name the latest event of the chronicle. A click on a creature selects it and shows the reach of its senses, a line to the food it smells and its brain at work. Every sense, hidden unit and output (FWD, LEFT and CALL) is a square (orange positive, blue negative), and lines show the heavier weights. A build without the runtime needs `--seconds`.

| Control | Effect |
| --- | --- |
| Click | Select the creature under the pointer, or none |
| Space | Pause and resume |
| WASD or arrows | Pan the camera |
| Wheel | Zoom, from half the meadow's fit to 120 pixels per unit |
| Ctrl or SETTINGS | Lab's settings panel: statistics, Debug Mode, frame times, controls, HABITATS and Exit. HABITATS returns to the launcher's page of habitats; in `kinetra_evo`, which has no such page, it closes the window |
| Shift+Ctrl | The debug menu: RUNNING, SINGLE TICK, UPS (up to a million ticks per second, to let generations fly by), FPS, RESTART (the next seed) and ZOOM |

**The film.** `--record` draws the run as the window shows it, twenty frames per second of film at half the window's size, and writes each frame into a GIF with the lab's own writer: a color table per frame, and only the pixels that changed. Four simulated minutes at speed 12 are 401 frames of 640 by 400 pixels in about 6 MB and take some eight seconds to film (measured on 2026-12-05 with software rendering). The window is on screen while it films; where there is no display, SDL's offscreen driver films just the same (`SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1`), which is how the tests run it.

**Stored generations.** Storage is off unless `--save` asks for it. A stored generation is a text file with a line per creature: its number, parent, generation, tribe, role, food (or prey), children, energy, age and its genome, every float as the eight hexadecimal digits of its bits, so a file reads back bit for bit on every platform. A hundred creatures are about 310 kB. `--load` puts exactly those brains, one creature each and unmutated, in a fresh meadow, grazers first and hunters after: new places, new food and the energy of a newborn, because what is kept is who the creatures were, not where they stood. A file with brains of another layout is refused with the reason, so generations stored before the hunter senses and the call (format versions 1 and 2) no longer load. The layout line names the senses, hidden units and outputs. A handicap is not stored: pass `--handicap` again to a run that loads the file. Know-how is not stored either: a loaded generation knows nothing, as founders do, and has to find fire again. The lab keeps this storage itself until Lab has saved user data (issue 475).

The census of a run without a window lists the creatures and the grazers by school, the food, the mean and largest generation, and the mean energy. It also shows births, deaths by starvation and age, pieces eaten and rescues since the start, and last the living hunters, the grazers they caught and the creatures calling.

## Invariants and contracts

- **Deterministic.** The same settings, seed and founders give the same meadow after every tick, on every platform: every draw goes through Kinetra's `random.h`, every length and direction through its `math.h`, and no angle is computed anywhere (a body's direction is a unit vector, a sector is found by comparing coordinates). A recorded fingerprint holds CI's three compilers to it.
- **Two random streams** per meadow, one for where things appear and one for how genes change, so a change in one does not shift the other.
- **The school only reads.** `kinetra_evo_school` includes the teachers' headers privately and calls their headless interfaces. `kinetra_evo_logic` depends on `Kinetra::Simulation` and Lab's headless helpers. The school target is the exception described in the [Lab boundaries](../../.agents/README.md#lab-boundaries). When moving the Evo executable to another directory, bring `i4sim-blueprints` alongside it for `--school i4sim` and `--school all`.
- **Order.** Creatures are kept oldest first; a tick decides, moves and feeds them in that order, then breeds, then removes the dead, then grows food, then rescues. In a settling world each creature takes its turn at camp work before any of them senses, and fires burn, camps are left and pieces appear after the food has grown. A hunter catches when it moves: a grazer caught earlier in a tick does nothing more in it, and has no child.
- **Patches change nothing without them.** A run without `--patches` draws exactly as before: the food at the start and every later piece take the same draws, so the recorded fingerprint stands. With patches, each piece and each new patch takes its draws from the placement stream.
- **Settling changes nothing without it.** A run without `--settle` takes no draw for it and decides nothing by it, so the recorded fingerprints stand. With it, loose pieces take their places from the placement stream, and whether a try catches is drawn from a stream of its own, so a change of that chance moves no piece.
- **A camp's light stays inside the outer walls**, and camps keep their spacing; rocks and inner walls may stand in a light, and it shines past them.
- **Know-how only grows in a life.** A creature never forgets; knowledge ends with the last that had it. A hunter knows nothing and carries nothing.
- **Rescue.** Below six grazers a mutated grazer founder walks in every second, so a run never ends empty. It carries its founder's handicap, as a child carries its parent's. Below two hunters, a hunter founder does the same, when the run has one. The tally counts both, and a run that needed none shows zero.
- **Every creature is accounted for.** The living are the founders, plus births and rescues, less those that starved, aged or were caught.

## Changing this module

- **A new sense** goes into `evo::senses` in `brain.h` and into `sense()`; every teacher then gives it through the same function. It changes the genome's length, so recorded fingerprints and any stored genome change with it.
- **A new teacher** is a file in `src/school/` that turns its lab's agents into `Sensor`s and their acceleration into actions, as `demo_teacher.cpp` does, and links that lab's logic library privately. Give its founders a tribe of their own.
- **A change of the brain's layout** makes every stored generation unreadable, on purpose: `read()` refuses a file of another layout. Raise the format's version when the file itself changes.
- **A change of the meadow's rules** changes the recorded fingerprint in `world_tests.cpp`: run the case, check that the change is the one meant, and record the new value.
- **A change of the patch regime** (`with_patches()` in `world.cpp`) changes what `--patches` means in the program and in a tournament at once; the measurements above were made with three patches, smell at one sense range and hearing at 80 body radii, so measure again.
- **A new craft** is a bit in `Craft` in `settling.h`, what it takes and gives as fields of `WorldSettings`, and its use in `World::use_camp()` in `settling.cpp`, where a creature that knows it makes it and one that does not tries. Say what the camp then wants in `wanted_piece()`, or nobody brings it. Give it an effect that a census can show, and measure it across seeds against a run where it is never found (`discovery_chance` zero).
- **Mathematics stays in Kinetra**: `python3 tools/math_check/check_math.py` reads this folder too.

## Tests

`kinetra_evo_tests` (cases `kinetra_evo:`) covers the brain (bounds, learning lowers the error and leaves the call alone, mutation, seeds), the senses (sectors, the body frame, neighbors and obstacles by their gap, the loudest call heard beyond sight, the same senses in a turned and moved scene), the cost of calling, the creature codes (the brain within half a step, the role exactly, the same code again, nearly the same decisions, a wrapped code, refusals with the reason), the meadow (the same seed twice, a recorded fingerprint, walls and rocks, the account of births and deaths, starving, rescue, refused settings) imitation (it spreads foraging among random brains and leaves the brain as born alone), the hunters (a hunter that smells, chases and catches a grazer, which feels it coming; lines that keep their role; the account with the caught; a rescue of their own), and the schools (lessons within range, the same lessons twice, a pupil of Demo that imitates and then forages better, a pupil of Dotio that imitates and ends below predicting zero, a pupil of i4sim that beats zero on its own floors, the census per tribe, a run's founders: one random brain without school, a hunters' founder that changes no grazer founder, and a schooled founder that is the pupil of its school's recipe and is reported once). The same suite covers the session's `Application` without a window: the camera's fit, ticks by UPS, pause and single tick, selection, the history, restart and the debug rows. `kinetra_evo_graphics:` (suite `kinetra_evo_presentation_tests`, with an OpenGL context) reads a drawn frame back: a creature in its tribe's color, a hunter's ring and dark core, nothing outside the walls, and a click that opens a brain. The GIF writer is tested against a decoder written for the test (`film_tests.cpp`): frames read back exactly, a still picture costs little, a frame with more colors than a table holds stays close, a long frame fills the dictionary and starts it again. A graphics case films a session and checks the file and what the film did to the session. The archive cases store a grown meadow and read it back bit for bit, found a meadow of exactly its brains, and refuse twelve kinds of damaged file with what is wrong; `kinetra_evo_generations` runs the program twice, storing and then loading. `kinetra_evo_duel` prints a creature's code and duels it, once as text and once from a file, against itself. `kinetra_evo_arguments:tournament` compares both legs of each pairing to separate duels and checks scoring, ties and input validation. The launcher's row is tested with the launcher ([its tests](../../launcher/README.md#tests)): all six configurations, HABITATS, and the same meadow as this program's recipe gives. `kinetra_smoke:evo` runs the window for 120 frames, `kinetra_smoke:evo-record` films six simulated seconds into the build directory, and `kinetra_evo_arguments:` checks the program's refusals and a census with hunters. Not covered: how well a whole curriculum teaches, and how evolution goes over long runs; both are watched, not asserted.

```sh
cmake --build --preset dev --target kinetra_evo_tests kinetra_evo
ctest --preset dev -R '^kinetra_evo'
cmake --build --preset graphics --target kinetra_evo_presentation_tests kinetra_evo
ctest --preset graphics -R 'kinetra_evo_graphics|kinetra_smoke:evo'
```

The experience test covers reward after a meal and the birth genome. The rift tests cover sustained contact, expansion, the food cache, crossing the gap, and the camera and rendering of the second biome.

The crafting tests cover preference after feedback across four seeds, material conservation, gate opening through tool use and the visible work sites.

The patch tests cover food that grows only inside its patches, a piece for each in turn; a patch that sprouts elsewhere, clear of rocks and walls, exactly when it has grown its pieces, and leaves them behind; patches in a maze; the regime of `--patches` in every habitat; and refused patch settings. The handicap tests cover a deaf creature whose hearing senses stay zero beside a listener that hears the same caller, a mute creature that makes no call and pays for none, and lines that keep their handicap through births and rescues. `kinetra_evo_arguments:patches` and `kinetra_evo_arguments:handicap` run the program with each option, `kinetra_evo_duel` also duels a code against its deaf twin among patches, the tournament case plays its legs among patches, and a graphics case reads a patch's ground back from a drawn frame. Not covered: what calls are worth, which is measured above and not asserted.

The settling tests (`settling_tests.cpp`) cover pieces that appear in turn up to their limit and only in a settling world; a fed grazer that gathers two pieces, founds a camp where one fits, delivers, and stops when the camp wants no more; a try that uses the wood of a lighting and catches with its chance, and the chronicle of a find; a fire that burns its pile down at its rate and goes out, and a camp left with its tribe; a grazer in the light that a hunter neither smells nor catches and that rests at half the cost, beside the same grazer caught without fire; the walk to the fire with a hunter in sight; fire learned in the light of the tribe's own fire and by no other tribe; a child taught by its parent; pieces dropped at death; refused settings; and a recorded fingerprint of a settling world. The scenarios hold on four seeds each. `kinetra_evo_arguments:settle` runs the program with the option, `kinetra_evo_arguments:settle-tools` checks the refusal with `--tools`, and a graphics case reads a camp's ground, hearth, flame and light back from a drawn frame. Not covered: what fire is worth, which is measured above and not asserted.

## Open points

- Settling is the first step of a world that builds ([issue 263](https://github.com/SMB-M87/Kinetra-Lab/issues/263)). Fire is its only craft, and stone has no use beyond a hearth. Fields, stores and huts, a cart, a kiln and a workshop, a world that grows by regions, and what lies beyond are steps of their own.
- Every fed grazer works. How much a line works could be a trait it inherits, so that evolution shows whether work pays.
- The launcher has no row for a settling meadow yet, so it shows only from this program.
- With hunters, fires go out where few grazers are left to carry wood, and the gain differs much between seeds (52 to 98 grazers). Whether a larger pile or a slower fire steadies it has not been measured.
- A tribe learns fire only at its own fires. Whether tribes should learn from each other, by watching or by trade, is open.

- The window stands still while the founders are at school, in the launcher and in this program: nothing on screen says so ([issue 550](https://github.com/SMB-M87/Kinetra-Lab/issues/550)).
- A stored generation holds the creatures, not the meadow: a run cannot be continued from the tick it was stored at. The window and a film cannot store yet, only a run without a window.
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
