# Changing Evo

Most changes to Evo add something: a craft, a sense, a rule for a world. Each touches a handful of places, and some of those are easy to forget. This page has a recipe for each kind. Read [what must stay true](Evo-contracts) first; most recipes exist to keep those promises.

## Table of contents

- [Any change of the rules](#any-change-of-the-rules)
- [A new rule for a world](#a-new-rule-for-a-world)
- [A rule you can change while it runs](#a-rule-you-can-change-while-it-runs)
- [A new step of the tick](#a-new-step-of-the-tick)
- [A new habitat](#a-new-habitat)
- [A new craft](#a-new-craft)
- [A new kind of creature](#a-new-kind-of-creature)
- [A new sense or teacher](#a-new-sense-or-teacher)
- [A new member of the world](#a-new-member-of-the-world)
- [Anything that searches](#anything-that-searches)

[How the code is laid out](Evo-structure) · [Evo](Evo) · [Documentation index](Home)

## Any change of the rules

A change of what a world does changes its recorded fingerprints. Run the tests, check that the ones that fail are the ones you meant to change, and record the new values. Two of them are the stored open world some ticks after loading, in [world_check.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/world_check.cpp); a new `open.world` changes those too. Take them from a native run and never from the web build, which is [what they check](Evo-tests-storage#stop-store-go-on). If a fingerprint fails that you did not expect, you changed more than you thought.

Three things do not warn you:

- **The stored schools** were trained and examined under the old rules. `cmake --build --preset release --target kinetra_evo_hold_schools` holds them again.
- **The measurements** in the [findings](Evo-findings) describe the world of their date.
- **The explain cards** describe the rules in a player's words. Change the [card](Evo-docs-cards) with the rule.

Two things do warn you. The recording of the standard experiment no longer matches until you [record it again](Evo-tests-experiments#checking-that-nothing-changed). A pull request's CI compares only its first seed, so run `kinetra_evo_bench_standard`, which plays them all, before you push. And a test fails when the stored open world can no longer be read. Either let the reader accept the old version too, or [found the world anew](Evo-schools-and-duels-world#on-to-the-next-release).

## A new rule for a world

Hunters, patches and the tools of the rift are all rules that one kind of world tests. To add one:

1. Make it a field of `WorldSettings`, off by default, and check its value where the constructor of `World` checks the others.
2. If it needs chance, give it a random stream of its own.
3. Give it an option in [main.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/main.cpp), and add it to `founding_options` there, or `--control-port` and `--replay` refuse it. If a stored world takes it too, it also goes into `stored_world_options` and that mode's message. `mode_options.cmake` fails until it knows the option.
4. Record a fingerprint with it switched on, and measure over several seeds what it does.
5. If it should have a name of its own, add it to `Configuration` with a label and an explain card, and to the launcher's cards if it belongs there.

`kinetra_evo_explain_tests` fails as long as anything on the screen has no card. Write cards in `docs/cards.md` and turn them into code with `make_cards.py` ([how](Labs#explain-cards)).

## A rule you can change while it runs

[Four rules](Evo-rules) can move in the middle of a run. A fifth needs more than a field of `WorldSettings`, because a stored world, a record and an observed run must all know it:

1. Add it to `LiveRule` and `WorldRules` in [rules.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/rules.h), with its range, steps and word. `own_rules()` says what a world begins with.
2. Read it from `rules_` where the world used the setting. Let it count from the next tick, or from a moment that harms nobody, as the hunters do at nightfall.
3. Store it in the `rules` line in `store()` and `restored()`, only when it differs.
4. Give it a slider and a card in `rule_panel.cpp`, and its label in `Application::rule_text()`.

The commands, the log and the line in `events.jsonl` then follow from its name.

## A new step of the tick

A tick is a list of systems, `World::TickPipeline`. Add a small struct with a `run(World &)`, put it at its place in the list, and give it a name in [tick_systems.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/tick_systems.h) at the same number. It gets a row and a card only if the world can do without it; a stored world that switches off a system without a row is refused. The place in the list is a rule of the world: move a system and the fingerprints change.

## A new habitat

A rule that needs its own terrain is a habitat. It is named in several lists: `habitats` or `all_habitats` in `world.h`, `habitat_name()` and `habitat_named()` in `world.cpp`, and the terrain that the constructor of `World` builds.

A habitat in `habitats` has a school. Then it also belongs in the two lists in [CMakeLists.txt](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/CMakeLists.txt) and in `tribe_origin()` in `presentation.cpp`, which names its tribe. Hold the school with `--habitat NAME --hold-school labs/evo/schools/NAME.school`; a test fails until its record exists. The river and the large world show the other way: they have no school and are only in `all_habitats`.

A new place in the [large world](Evo-habitats-regions) is a value of `Region` with its area and start in `regions.cpp`. Raise `region_layout` when you add or move one, or an old file would put creatures inside a wall. The map and the launcher's cards each have a list with a line per place.

## A new craft

A craft is one bit in `Craft` and one place in `ladder`, both in [settling.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/settling.h). Around that:

1. **Its costs** are fields of `WorldSettings`; `cost_of()` names them.
2. **When a camp wants it** is in `wants()`, what it makes in `raise()`.
3. **If it uses material in a new way**, say so in `takes()` and `demand_of()`. Otherwise nobody will bring it.
4. **Counting and telling:** a count in `Tally` and `Census`, an event for the chronicle ([a new kind also needs a story](Evo-structure-stories#adding-a-kind-of-story)), its name in `main.cpp` and `observatory.cpp`, an icon in the census (`craft_icons`), one on the statistics sheet for what the craft builds (`Built`), and a card.
5. **Measure it** against the ladder that ends just before it, with `--crafts`.

There is no free place left. Know-how is stored in 8 bits: seven crafts, and the [way across the river](Evo-habitats-river#learning-the-way-across) (`across_know_how`). One more needs a wider field, and that changes the format of stored worlds.

**A custom** is know-how that changes what a creature *does* rather than what a camp makes, as knowing fire sends it to the fire when a hunter comes. It takes a bit in the same way, and travels the same three ways: by birth in `breed_and_die()`, by trying, and at a fire in `settle()`. Its effect is a choice in `settle_target()` or `settle()`, guarded by `knows()`.

## A new kind of creature

A species is a value of `Role`, after `hunter`, so that old files keep their meaning. Many places are written for exactly two roles; search for `Role::hunter`. Among them are `decode()` in `code.cpp`, `level_of()` in `world.h`, `role_name()` in `observatory.cpp`, and `rescue()`, which has one clock for each.

Then follow its life: where its founders come from, what it is drawn to (`attractor_near()`), what it does on contact and gains by it (`live()`), and how others sense it. Hunters have eight sense directions of their own, so sensing a third kind separately means new senses. Decide whether it settles and whether it may duel. Draw it, give it a card, and measure whether both populations stay alive.

## A new sense or teacher

**A sense** goes into `evo::senses` in [brain.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/brain.h) and into `sense()`. Teachers then provide it by themselves. It makes the genome longer, and that has consequences: every stored generation, code, school and world holds brains of the old shape. The readers refuse them, on purpose. Plan to hold the schools and found the release's world again.

**A teacher** is a file in `src/school/` that turns another lab's characters into `Sensor`s and their acceleration into actions, as [demo_teacher.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/school/demo_teacher.cpp) does. Link that lab's logic library to the school only, and give its founders a tribe of their own.

## A new member of the world

Anything a world remembers from one tick to the next must be in its file, or a restored world goes its own way. Add it in both `store()` and `restored()` in [world_state.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/world_state.cpp).

For `Creature`, `Camp`, `Founder`, `Tally` and the other structures, the code takes them apart name by name. A member you forget then does not compile. The same holds for counts in the `Ledger`. A new member of `World` itself has no such guard: only the tests that run a restored world on will notice.

Raise the format's version when a file written before can no longer be read, and keep reading the old one where you can. A world under a star is version 8. What settling marks on its cells is deliberately not stored; it must be set again before each update of the plants.

## Anything that searches

Never loop over all creatures, food or walls inside something that runs for each creature. Use `each_near()` with the [index](Evo-structure#the-index-of-places) of this decision or tick. Run `kinetra_evo --speed-table` before and after, in a Release build.

The same goes for a change in how bodies part: it is about a third of the time of a crowded tick, and it changes every fingerprint of a world with bodies.

A mechanism that turns out to hold for any simulation moves to Kinetra. [Evo's own rules](Work-agent-guide#evos-own-rules) say when.
