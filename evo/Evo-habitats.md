# Evo: habitats

The options that change the world a creature lives in: hunters, calls with deaf and mute lines, the habitats (the maze, the rift with its stone tools, the open world) and food in patches. It is a page of [Evo's guide](Evo#options-at-a-glance), which gives each option one line; a creature's life and the core terms are there.

## Table of contents

- [Concepts](#concepts)
- [Hunters](#hunters)
- [Night and day](#night-and-day)
- [Calls](#calls)
- [Habitats](#habitats)
- [Invariants](#invariants)
- [Changing the habitats](#changing-the-habitats)

[Evo](Evo) · [Parent guide](Labs) · [Documentation index](Home)

## Concepts

| Term | Meaning |
| --- | --- |
| Patch | A round place where food grows in a run with `--patches`. After a set number of pieces it wilts and sprouts again somewhere else |
| Handicap | What a whole line lacks in an experiment: a deaf line hears no call, a mute line never calls. It is inherited like the tribe, and is no gene and no part of a code |

## Hunters

**Hunters and prey.** A run with `--hunters SCHOOL` adds eight hunters, the mutated copies of one more pupil of that school. A hunter's attractor is the nearest grazer it smells, so a pupil that learned to walk to its waypoint walks to its prey. A hunter that touches a grazer catches it: the grazer dies and the hunter gains 0.6 units of energy, under a third of what a child costs. It eats no food, and breeds, ages and starves by the same rules as a grazer. Every creature senses hunters apart from other bodies, in eight sectors of their own. Teachers never meet a hunter, so a pupil starts with no answer to them. Fleeing, if it comes, comes from evolution.

*Measured:* every school's pupil makes a better hunter than a random brain, and a catch worth 0.6 units keeps both populations alive ([findings](Evo-findings#hunters)).

## Night and day

**Night and day** (`NightSettings`, [issue 1048](https://github.com/SMB-M87/Kinetra-Lab/issues/1048)). A world with nights runs a clock of whole ticks from tick 0: 240 s of day, then 60 s of night, again and again; `World::night_clock()` gives whether it is night, which day or night it is, counted from 1, and the whole seconds to the next nightfall or dawn. At each nightfall a pack of hunters walks in, each a mutated copy of the hunter stored with the release's open world (`stored_open_world_hunter()`) at a free point within 6 units of the world's edge. The pack is `--night-pack N` when given, else one draw with a chance of one in six for each grazer then living, at least one and at most eight, so a larger family meets a larger pack. A hunter of the night pays no energy and has no children, and at dawn every hunter of the pack leaves the world (the death cause `left`); a hunter the hand releases is no part of the pack and stays. The light of a burning fire and a hut keep the night's hunters off, as they keep off every hunter (`World::sheltered()`); `--night unsheltered` lets them smell and catch a grazer anywhere, to measure a line without that shelter. Every other night is moonlit, the first of them set by the seed; the moon is for the eye and changes no rule. The tally counts the nights and the hunters that came, and the chronicle tells each living tribe at nightfall whether a fire of its own burns (`night_lit`, `night_dark`), and once a tribe whose last grazer a hunter caught in the night (`died_in_night`).

ONE LINE has nights (`found_one_line()` in [configuration.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/configuration.h)), and so does `kinetra_evo --one-founder` without `--hunters` or `--ecology flow`. A world with nights has no hunters of its own and no hunter rescue, and its food comes in pieces, since a hunter that leaves would take its energy out of the books of flow.

*Measured:* a family of about ten by the first night, with FIRE and HUT on time ([findings](Evo-findings#night-and-day-for-one-line)).

## Calls

**Calls.** The third output of every brain is a call. Above zero, a creature calls at that loudness. Every creature within 24 body radii hears the loudest call as a direction and a loudness. The loudness is the call times the caller's nearness within that range. Calling costs 0.03 units of energy a second at full loudness, half of what living costs. School does not teach the call because no teacher calls. A pupil's call weights therefore stay random, and evolution decides what they become. Hunters hear calls too. Each creature records who supplied the hearing input at its last decision for the call display. A restored creature records its source again at its next decision.

**What a call is worth: deaf and mute lines.** `--handicap deaf` takes the hearing from a line and `--handicap mute` its voice, without changing a gene: in a duel from the second creature's line, tribe 1, and in any other run from every creature.

*Measured:* calling does not die out, and brains that evolve among callers come to lean on what they hear, but a line that never heard does as well ([findings](Evo-findings#calls), [deaf and mute lines](Evo-findings#deaf-and-mute-lines)).

## Habitats

**The maze.** Each school can start in any habitat. In the maze, creatures sense the walls and can slide along them. Food and new arrivals are placed on open floor. The habitat is selected when a run starts, including when a stored generation is loaded. With the same school selection and seed, the habitats start with the same brains. Starting positions can differ because terrain affects placement.

**The rift.** Twelve separate impacts break the purple gate on the east wall. A creature that keeps pushing counts once until it backs away a body radius. Opening the gate adds a purple biome with a food cache and leaves a passage through the old wall. Creatures cross it in either direction and the overview camera fits the enlarged floor. The headless census reports the opening tick. With the Demo school, seed 7 and experience enabled, the gate opened after about 52 simulated seconds.

**Stone tools.** With `--tools`, grazers with enough energy look for loose stones. Two stones make a wedge that the grazer carries to one of the two amber work sites. At the gate, a wedge does the damage of three impacts and is spent. At the solid wall, the grazer retrieves it and chooses where to try again. A grazer that gets hungry looks for food and keeps its materials. Tool work ends once the rift opens. The window and the headless summary report gathered stones, crafted wedges, placement attempts and placements that helped open the gate.

With `--experience`, a grazer increases a site's value when a placement advances the gate and decreases it after a failed placement. Both sites start with equal value, and the grazer occasionally explores even after it forms a preference. The neural network steers to the selected target as it does when foraging. The site memory belongs to the individual, and each newborn starts with empty hands and fresh memory.

**Open world.** The launcher’s OPEN WORLD habitat is the world of the release: the stored open world ([below](Evo-schools-and-duels#habitat-schools-and-the-world-of-the-release)), which goes on from the tick it was stored at, with its camps and fires where they stood. RESTART in the debug menu goes back to it as it was stored. The camera reveals seeded terrain in squares as you pan, even while paused. Creatures also reveal terrain as they travel, with food and building materials spawning near the population: once the food is at its limit, a piece that lies more than two squares from every creature is moved to where the creatures are, but never a piece the hand scattered ([issue 627](https://github.com/SMB-M87/Kinetra-Lab/issues/627)). Returning to a place reveals the same rocks and ground. The starting meadow’s dimensions set the initial camera fit.

**Food in patches.** With `--patches`, food grows only inside three round patches of radius 3, a piece for each in turn, at the meadow's usual rate and up to its usual limit. A patch that has grown 160 pieces, which takes about half a minute, wilts: what it grew stays until it is eaten, and the patch sprouts again at a random free point, clear of rocks and walls. The patches start a third of a life apart, so one wilts about every eleven seconds. The same option shortens the sense of smell to the reach of sight, 6 units, for a hunter's prey as for food, and lengthens hearing to 40 units, most of the meadow: a creature that has lost its patch hears others long before it smells food. That makes a world in which a call could carry news. It works in every habitat; in the rift, the food cache beyond the gate is scattered as before.

*Measured:* patches feed more creatures with the same food, but crash now and then ([findings](Evo-findings#food-in-patches)); tools: [findings](Evo-findings#stone-tools).

## Invariants

- **Patches change nothing without them.** A run without `--patches` draws exactly as before: the food at the start and every later piece take the same draws, so the recorded fingerprint stands. With patches, each piece and each new patch takes its draws from the placement stream.

## Changing the habitats

- **A new law**, a habitat's rule: what one world tests, as the hunters do in the meadow with hunters and the tools in the rift. The rule is a field of `WorldSettings`, off by default, checked in `World`'s constructor and read where it acts ([where each rule lives](Evo#where-each-rule-lives)); if it draws, it draws from a stream of its own, so that without it the world takes no draw for it and every recorded fingerprint stands, and an invariant here says so. Give it an option in `main.cpp` and a row in the [reference](Evo-reference). If it holds state, that state needs a place in `world_state.cpp`. If the launcher offers it as a world: a value of `Configuration` and a place in `configurations` ([configuration.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/configuration.h)), its case in `configuration_of()`, `configuration_label()` and `configuration_card()`, and a row of `launcher::EvoHabitat` ([applications.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/launcher/include/launcher/applications.h)), which `launcher/src/applications.cpp` turns into settings. Write its card, the law in a player's words, as a `card id=evo.habitat.<name>` block under [The worlds](Evo-docs-cards#the-worlds), give anything new it draws a card under [The objects](Evo-docs-cards#the-objects), and regenerate `cards.h` with `make_cards.py` ([how](Labs#explain-cards)): `kinetra_evo_explain_tests` fails while something on screen has no card. Record a fingerprint with it in `world_tests.cpp`, and measure it across seeds in the [findings](Evo-findings). A law that needs terrain of its own is a new habitat ([Evo](Evo#changing-this-module)).
- **A new species**, a role like the hunter. It is a value of `Role` in [world.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/world.h), after `hunter`, so that every code and file keeps its meaning; Several places are written for exactly two roles and must learn the third: `decode()` in `code.cpp` refuses a role byte beyond `Role::hunter`; `level_of()` in `world.h` (the ledger's food web) and `role_name()` in `observatory.cpp` choose between the two; `rescue()` loops over grazer and hunter, with one clock each in `rescue_due_`, an array of two. Search for `Role::hunter` to find the rest. Then, in the order of its life: its founders, from a count in `WorldSettings` like `hunters` and a founder like `hunter_founder()` in `school/founders.cpp` that draws from a stream of its own, so that no grazer founder changes, made in `World`'s constructor and kept alive by `rescue()` with a floor like `hunter_rescue_below`; what it is drawn to, in `attractor_near()`; what it does on contact, beside `eat()` and `hunt()` in `tick()`, and what it gains, as `take_share()` does; how others sense it, which for a hunter is a flag on its `Neighbor` in `senses_near()` and sectors of its own: a new set of sectors is a new sense ([Evo](Evo#changing-this-module)). Settling is for grazers only (`can_settle()`, `settle()`): decide whether the new role works. Count it in `Census` and `Tally`, name it in `main.cpp`, let `trials.cpp` say whether it may duel, and draw it in `presentation.cpp`, where the card of a creature is chosen by its role (`evo.object.hunter`): it needs a card of its own. Measure whether both populations live, as the [hunters](Evo-findings#hunters) were measured.
- **A change of the patch regime** (`with_patches()` in `world.cpp`) changes what `--patches` means in the program and in a tournament at once; the [measurements](Evo-findings#food-in-patches) were made with three patches, smell at one sense range and hearing at 80 body radii, so measure again.
