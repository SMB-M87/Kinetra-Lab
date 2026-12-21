# Evo

Evo is an artificial-life lab. Small creatures, each steered by a tiny neural network, first learn to move by copying the AI of the other labs: Demo's agents, Dotio's enemies and i4sim's movers.

![Grazers carry wood and stone to the camps of their tribes, where fires burn and huts and a field appear](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/evo-camps-clip.gif)

## Table of contents

- [Purpose and scope](#purpose-and-scope)
- [Run it](#run-it)
- [What you see](#what-you-see)
- [Concepts](#concepts)
- [Structure](#structure)
- [How it works](#how-it-works)
- [Invariants and contracts](#invariants-and-contracts)
- [Changing this module](#changing-this-module)
- [Tests](#tests)
- [Open points](#open-points)

[Parent guide](Labs) · [Project overview](Project-overview) · [Documentation index](Home)

## Purpose and scope

After school the creatures live in a world of their own, where they look for food, have children whose brains differ slightly from their parents', and die. Nothing scores them: a creature that gathers enough energy has a child, and one that runs out is gone. Over the generations you can watch lines take over the world, hunters chase grazers, calls spread, and tribes carry wood and stone to camps where they find fire, then huts, fields, carts, kilns, engines and mines. It is the agent's own project ([issue 263](https://github.com/SMB-M87/Kinetra-Lab/issues/263)); no language model is involved anywhere.

Evo asks one question and lets it play out on screen: what becomes of creatures that start as imitators of hand-written AI once evolution takes over? The lab is a playground beside the other labs. It reads them and never changes them: a teacher is watched from outside through its lab's public headless interface.

Evo deliberately has no fitness function: selection is who eats and breeds, which makes it a world to watch and not an optimizer. Its rules are kept deterministic, so a seed gives the same world on every platform, and what Evo claims about its creatures is [measured](Evo-findings) across seeds, not asserted by tests.

**Evo's rules and Kinetra's.** Evo owns what a creature is and what its world does: the brain and the senses, eating, energy, birth, mutation and death, hunters, calls, night and day, the habitats, settling and the crafts, the plants' books, the schools and their teachers, the stored formats and the window's drawing. It calls Kinetra for mechanisms that hold in any simulation ([architecture](https://github.com/SMB-M87/Kinetra/wiki/Engine-architecture)): every random draw (`random.h`) and every length and direction (`math.h`), a body's heading and drag (`step_heading_body()`), the contacts that part bodies (`collide()`, `resolve_contact()`), the lookups by place (`PointIndex`, `SpatialGrid`), groups (`proximity_clusters()`), flocks (`flock_forces()`), the plants' grids and their spread (`CellGrid`, `spread()`), the snapshot contract, the clock and time controls, and the runtime that draws. Lab's shared code adds the settings panel, explain cards, the run's store and the run log ([Labs](Labs)). A rule that only Evo needs stays in Evo until it settles ([Evo's own rules](Work-agent-guide#evos-own-rules)).

Directory guides: [tests](Evo-tests). Evo's own pages: the [redesign](Evo-redesign) the user chose in issue 945, what Evo becomes, widened on 2026-12-20 to [PLAY and LAB in one large world](Evo-redesign#play-and-lab-one-large-world); its [explain cards](Evo-docs-cards), [habitats](Evo-habitats) (hunters, calls, the habitats and patches), [minds](Evo-minds) (memory, attention and learning in a life), [bodies and ecology](Evo-bodies-and-ecology), [settling](Evo-settling) and [schools and duels](Evo-schools-and-duels). More about Evo: [findings](Evo-findings) (what was measured), [decisions](Evo-decisions) (why it works this way), [reference](Evo-reference) (every option, the window's drawing and the files) and the [UI study](Evo-docs-ui-study) (what Evo's window takes from the other labs).

## Run it

The quickest way in is the launcher: open [`kinetra`](Launcher) and choose EVO, whose page is a card per world, three since [#1212](https://github.com/SMB-M87/Kinetra-Lab/pull/1212): ONE LINE, OPEN WORLD and RIVER, each starting at once with no school to wait for; resting on a card shows its overlay with the world's explain card ([page](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/launcher-evo.png)). The card's index is `launcher::EvoHabitat`, and `evo_starts` in `launcher/src/applications.cpp` maps each to an `evo::Configuration`. ONE LINE, the first card and the one selected, is the first step of Evo's [redesign](Evo-redesign#the-first-minute-on-screen): one grazer, named by the seed (YARA on seed 1), in a sparse meadow where its family settles, with nobody walking in; the camera follows it, its ring fills toward its split, its first child is BO, and the ladder at the top marks CHILD, CAMP, FIRE, HUT and FIELD with the time each was reached; after four minutes night falls for one minute, moonlit or dark in turn: the meadow dims outside the warm light of the fire, a clock under the ladder counts to dawn, and hunters ringed in red walk in from the edge, more for a larger family, kept off only by a fire's light or a hut, again every five minutes ([night and day](Evo-habitats#night-and-day)) (`kinetra_evo --graduates --settle --one-founder` founds the same world). OPEN WORLD starts the world of the release, which goes on from where the release stored it, the only card with camps, a cold hearth and a hunter founder from the start; RIVER is ONE LINE's founder and food on a meadow divided by a river with two fords ([the river](Evo-habitats)). All three settle, so FIRE and STONE are offered in each.

**Founders.** ONE LINE and RIVER are founded by a compiled-in graduate on the launcher's seed, OPEN WORLD by the stored world, so no launcher card sends pupils to school. The school worlds (MEADOW, MAZE, RIFT, SETTLERS and the others) remain `kinetra_evo`'s (`--habitat`, [reference](Evo-reference)); the first start of such a world on a seed runs its schools before the window opens.

![Evo's page in the launcher: its three worlds as cards with their stills](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/launcher-evo.png)

`kinetra --variant evo` starts ONE LINE directly, and `kinetra --habitat NAME` any world by its name in lower case, `one-line`, `open-world` or `river`. HABITATS in the settings panel returns to Evo's page with the running world selected, and LAUNCHER on that page to the application list.

`kinetra_evo` is the lab's own program, for everything the launcher does not offer. A few starting points:

```sh
cmake --preset release
cmake --build --preset release --target kinetra_evo
./build-release/kinetra_evo --seed 1                            # a meadow in a window
./build-release/kinetra_evo --open-world                        # the world of the release
./build-release/kinetra_evo --seed 1 --hunters demo --settle    # hunters, camps and the crafts
./build-release/kinetra_evo --seed 1 --seconds 300 --report 30  # no window: a census every 30 s
```

The program first prints what the school did. Five simulated minutes without a window, the school included, take about two seconds in a Release build. Every option and a longer list of examples are in the [reference](Evo-reference).

### Controls

| Control | Effect |
| --- | --- |
| Click | Select and follow the creature under the pointer, at the release of a press that stayed still. Clicking empty ground clears the selection. In an enclosed habitat, a lock that began at the overview returns to it when it ends, unless you panned in between |
| Right click | The hand: use the selected tool of the toolbar under the pointer, including while paused. FOOD scatters twelve pieces of food within 2.5 units; WOOD gives the camp under the pointer five pieces of wood; STONE gives it four pieces of stone. Each of these three holds three charges: a use that acts spends one, an empty tool does nothing, and one charge comes back every 10 s of the world's time ([#1201](https://github.com/SMB-M87/Kinetra-Lab/issues/1201)). In debug mode, without charges: FIRE lights a cold hearth; DROUGHT halves the wild growth for a minute, wherever the click is; HUNTERS releases a pack of three hunters within 2.5 units |
| 1 to 3 (1 to 6 in debug mode), or a click on the toolbar | Pick the hand's tool: 1 FOOD, 2 WOOD, 3 STONE, and in debug mode 4 FIRE, 5 DROUGHT, 6 HUNTERS. WOOD and STONE are offered once a settling world has a camp, FIRE in any settling world, and HUNTERS where the program gave the hand a hunter founder (every habitat of the launcher, every world `kinetra_evo` founds, the release's stored open world with the hunter stored beside it, and another stored world that holds a hunter founder; not a stored world without one); elsewhere they are dimmed. When the selected tool is no longer offered, as on leaving debug mode, the hand holds FOOD again |
| LOCK CAMERA / UNLOCK CAMERA | Toggle following in the selected creature’s brain panel |
| NAME CREATURE | Name the selected creature for this run |
| Space, T, V, in debug mode | Pause and run, run one tick, and slow motion (1, 1/2, 1/4, 1/8 of the UPS): the [time controls](Launcher-overlays#time-controls) every lab shares, held in `Application::time()`. The hand still works while paused |
| G, or NEXT GROUP under the map | The open world: move the camera to the next group of creatures, largest first and around again; it ends a follow, as a pan does |
| Click or drag on the map | The open world: look at that place |
| Drag on the meadow, left button | Release camera lock and pan while keeping the selected creature’s brain open; the grabbed ground stays under the pointer, and a drag selects nothing ([#1075](https://github.com/SMB-M87/Kinetra-Lab/issues/1075)) |
| Wheel, pinch | Zoom, from half the meadow's fit to 120 pixels per unit |
| STATS, or the sheet's `×` | Open the statistics as a sheet from the bottom, across the window, and close it again ([#1200](https://github.com/SMB-M87/Kinetra-Lab/issues/1200)); Evo starts with it closed, so the play screen holds the ladder, the world, the hand and the open world's map. STATISTICS in SETTINGS opens and closes the same sheet. By mouse or touch |
| Ctrl or SETTINGS | Lab's settings panel: statistics, Debug Mode, frame times, calm mode, sound, controls, HABITATS and Exit. HABITATS returns to the launcher's Evo page with the running world selected; `kinetra_evo` runs Evo alone in the launcher's loop, so there it opens Evo's own page |
| Shift+Ctrl | The debug menu: RUNNING, SINGLE TICK, UPS (up to a million ticks per second, to let generations fly by), FPS, RESTART (the next seed, or for a stored world that world as it was stored) and ZOOM. Open LAYERS to switch on velocity arrows, sight ranges, goal lines or terrain outlines independently, and OVERLAYS for colors over the ground (territory, food, fire light, kiln smoke, hearing, energy) with their legend at the left edge, where a click on a row hides its color |
| Touch: `1` to `3` | Pick FOOD, WOOD or STONE, as the keys; each button has its tool's name beside it and its charges as three dots under the name, hollow when spent. FIRE, DROUGHT and HUNTERS have no button on a phone. Holding one and tapping the meadow with a second finger uses that tool there too |
| Touch: hold one finger still on the meadow | After 0.4 s, as a right click: the picked tool is used there, once. A ring fills under the finger meanwhile, and the lift selects nothing ([issue 1053](https://github.com/SMB-M87/Kinetra-Lab/issues/1053)) |
| Touch: drag one finger | Moves the camera with the finger, as a left-button drag |
| Touch: `G` at the bottom left | The next group, as G |
| Touch: tap | As a click: follow a creature, press a button of its brain panel, the toolbar, the map's `-` or `+`, a row of the overlays' legend, SETTINGS and, in debug mode, DEBUG and its menu's RUNNING and SINGLE TICK |
| Map's `-` / `+` | Fold the open world's map to its title row, and open it again; by mouse or touch |

Evo moves its camera by the pointer only: WASD, the arrows and a gamepad do nothing there, in its menus and panels too, and there is no move stick ([pointer-only labs](Labs#pointer-only-labs)). Evo's actions are its own bindings (`evo::bindings()`: the left button as Kinetra's drag button, which clicks when it stays still and pans past the tap slop, 1 to 6 for the tools, G for the next group; the session reads the Lab's time keys itself with `kinetra_lab::read_time_keys()`) and on-screen controls (`evo::touch_controls()`), which show and hide as in every lab ([touch controls](Labs#touch-controls)). While they show, the HAND row hides: the buttons 1 to 3 with their names and charges are the hand, the picked one ringed in its color and a tool the world does not offer with a dimmed name, and the title moves next to `?` ([issue 1057](https://github.com/SMB-M87/Kinetra-Lab/issues/1057)). The open world's map stays at the top left, at most half the window's width (`map_scale()`), and folds to its title row by its `-` button. The statistics wait behind STATS, as on the desktop ([#1200](https://github.com/SMB-M87/Kinetra-Lab/issues/1200)): on a phone its sheet holds the statistics' lines alone, without the census, the flows, the graph or the chronicle, and rises from the bottom across the width, a third of the window high or as high as its lines need, below the top row. It is drawn last, over the touch controls, and takes their touches until its `×`, STATS or STATISTICS closes it. Its lines shrink to fit the width, never below the HUD's smallest size (`statistics_smallest_scale`), wrap at their parts, or at their words where a part is wider than the sheet, and where the screen is short the sheet drops whole lines from the end, never time and generations (`statistics_sheet()`). One finger means three things that never mix (`kinetra::LongPress`, a timer over `Actions::press`): a quick tap selects, a drag past the tap slop pans, and a hold of 0.4 s places the hand's tool, also while a thumb holds a tool button. A hold places nothing on an on-screen control, the top bar, the map, the legend, the open statistics sheet or the brain panel. Pause and single tick are debug controls, as their keys are ([issue 939](https://github.com/SMB-M87/Kinetra-Lab/issues/939)): SETTINGS, DEBUG MODE, then DEBUG and its RUNNING and SINGLE TICK rows. Naming a creature stays keyboard.

## What you see

Grazers are discs in their own color with a rim in their tribe's color, and hunters red rings around a dark core; a pale circle marks a creature that calls. Food is green, rocks and walls are gray, and in a settling world a camp is a ring in its tribe's color with a pile, a hearth and, once found, a fire. The census panel at the bottom left has a row per living tribe in its color, the color of the school its founders came from (Demo orange, Dotio sky blue, i4sim green; in OPEN WORLD the tribes of the four habitat schools are the meadow's orange, the maze's sky blue, the rift's green and the open world's yellow), with lines below it that count the time, the generations, energy, callers and catches, and in a settling world camps, mines and diligence; the population graph is at the bottom right, and in a settling world the chronicle above it. A click on a creature follows it and opens its brain at work in the panel at the right: every sense, hidden unit and output (FWD, LEFT and CALL) is a square, orange for positive and blue for negative. The [reference](Evo-reference#what-the-window-draws) describes every shape the window draws, the hand and names included.

![A selected green creature with its sensing range on the left, its brain panel on the right with squares changing as it steers](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/evo-brain-clip.gif)

Everything Evo draws has an explain card, as in every lab ([explain cards](Labs#explain-cards)): the `?` button beside SETTINGS on the toolbar turns explain mode on, and resting the pointer on anything for a moment shows what it is, why it matters, and what to try. A creature's card, and the card of each piece of a camp, starts with that creature's or camp's values of the moment, from `live_values()` in [presentation.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/presentation/presentation.cpp) through the shared guide's live cards (`kinetra_lab::Guide::LiveCard`). Evo's card blocks are on its [cards page](Evo-docs-cards), compiled into [cards.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/cards.h).

The panel at the top names the world, and its card says what that world tests; the open ground has the same card, at every zoom. While `?` is lit, Kinetra's kit draws a thin border around the window and a small `?` beside the pointer, and the world keeps running. Nothing starts by itself at a first start, and no strip of hints shows (#938). The run's CALM MODE, SOUND and store live in its `GuideMemory` for Evo, so another habitat keeps them. `kinetra_evo --record` keeps no memory, so a recording never depends on it. A test runs every world with every layer and the debug menu open, a followed grazer, mind, hunter and caller with each layer, and a camp with every craft, and requires that nothing on screen lacks a card (`kinetra_evo_explain_tests`).

## Concepts

Follow one grazer of Demo's tribe: a founder that went to Demo's school, it senses 32 numbers, among them where the nearest food it smells lies (its attractor); its brain answers with an acceleration and a call; it eats the food it touches and pays energy for living and moving; with enough energy it has a child whose brain is its own, mutated, and it dies when its energy or its years run out. The terms of that life:

| Term | Meaning |
| --- | --- |
| Senses | The 32 numbers a creature perceives at a decision, without a unit and in its own frame (forward and left): the direction and nearness of its attractor, its speed, its hunger, the nearness of the nearest moving body, of the nearest fixed surface and of the nearest hunter in each of eight sectors around it, and the direction and loudness of the loudest call it hears ([brain.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/brain.h)) |
| Attractor | The point a body is drawn to: the nearest food it smells for a grazer, the nearest grazer for a hunter, the next waypoint of its route for a teacher. That one sense means all three is what turns a lesson in walking a route into a skill in finding food, or prey |
| Role | Grazer or hunter, inherited like the tribe. A grazer eats food; a hunter catches grazers. Both have the same body and brain layout |
| Action | The acceleration a creature wants until its next decision, forward and to the left, each a share of its largest acceleration, and how loud it calls |
| Call | A signal without meaning of its own: a creature whose call output is above zero is heard by every creature within hearing range, and pays energy for it. What a call comes to mean is up to evolution |
| Brain, genome | A fixed network of 32 senses, 12 hidden units and 3 outputs; its weights are the genome, which a child inherits with mutations. A brain has a kind, the same for every brain of a world: a *reflex* brain (435 weights, the default) decides from what it senses now; a *mind* (`--brain-kind mind`, 919 genes) also remembers and attends ([issue 651](https://github.com/SMB-M87/Kinetra-Lab/issues/651)) |
| Lesson | One observed decision of a teacher: what a creature in its place would sense, and the acceleration the teacher then made over a tenth of a second |
| School | Gradient descent on lessons: a brain learns to answer a teacher's senses with the teacher's action |
| Founder, tribe | A brain a meadow starts with, and the number its line of descent carries, such as the school it went to; a founder also gives its line its role |
| Meadow | The starting world, 64 by 40 units on the default settings, with food that grows |
| Generation | Births between a founder and a creature |
| Camp | The place the grazers of a tribe carry material to: a pile, a hearth of stones and a fire, and around it up to three huts, a field and its carts. A tribe founds its camps 16 units apart |
| Craft, ladder | Something a creature can know how to make. The crafts are a ladder of seven: fire, building, farming, the wheel, smelting, the engine and mining. A creature can try the craft after the last it knows, and `--crafts N` ends the ladder after N of them |
| Know-how | The crafts a creature knows. It is in no gene: a child has it from its parent, a creature finds a craft by trying, or learns in the light of a fire of its tribe what that camp has made, and it is gone when the last that knew it dies |
| Diligence | How much a grazer of a settling world works, from 0 (never) to 1 (however hungry). It is a trait of a line beside its brain: a child has its parent's, changed by a small random step, so it evolves. It is no part of a creature code |
| Hand, touched run | A right click uses the hand's selected tool: FOOD scatters food, WOOD gives a camp wood, STONE gives a camp stone, and in debug mode FIRE lights a cold hearth, DROUGHT halves the wild growth for a minute, HUNTERS releases a pack of hunters. The tally counts the interventions as `scattered`, `hand_wood`, `hand_stones`, `hand_fires`, `droughts` and `hand_hunters`, and `Tally::touched()` says whether any was made. The statistics mark any as a touched run and name each tool, as `TOUCHED BY HAND: FOOD 12  WOOD 5  STONE 4  FIRE 1  DROUGHT 1  HUNTERS 3` ([issue 576](https://github.com/SMB-M87/Kinetra-Lab/issues/576), [issue 628](https://github.com/SMB-M87/Kinetra-Lab/issues/628), [issue 694](https://github.com/SMB-M87/Kinetra-Lab/issues/694), [#1201](https://github.com/SMB-M87/Kinetra-Lab/issues/1201)) |

The options add their own terms on their pages: [minds](Evo-minds#concepts), [bodies and ecology](Evo-bodies-and-ecology#concepts), [habitats](Evo-habitats#concepts), [settling](Evo-settling#concepts) and [schools and duels](Evo-schools-and-duels#concepts).

Lengths are world units, times seconds, energy in pieces of food (one piece is one unit).

## Structure

```mermaid
flowchart TD
    Exe[kinetra_evo: schools founders, then a window or a census] --> School
    Exe --> Presentation[kinetra_evo_presentation: session and drawing]
    Exe --> Saves[kinetra_evo_saves: generations and worlds in the run's store]
    Saves --> Logic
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

*Takeaway:* the creatures depend on Kinetra only; the school is the one target that sees other labs, the presentation never sees the school, and only the program writes to the run's store.

**`kinetra_evo_logic`**, the rules, headless: the brain, the world and everything it holds, the trials and the stored formats.

| File | Responsibility |
| --- | --- |
| [brain.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/brain.h) | The layout of the senses, `Action`, `Genome` and `Brain`: decide, learn one lesson, mutate |
| [genes.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/genes.h) | The genes beside the brain: `Body` and `Temperament`, a body's genes in the order the formats store them, and the drift of a child's body |
| [senses.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/senses.h) | `sense()`: the senses of a body among neighbors and obstacles, the same function for a creature and for a teacher; the body frame and the sectors |
| [lessons.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/lessons.h) | `Lesson`, `teach()` and `mean_error()`: the school |
| [ecology.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/ecology.h) | `Ecology`, `FlowSettings`, `Ledger`, `Level`, `Flows` and `flows_between()`, `star_at()`, `PlantsState` and `Plants`: the star, the plant layer and its books under `--ecology flow` |
| [world.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/world.h) | `WorldSettings`, `Role`, `Handicap`, `Patch`, `Creature`, `World`, `with_patches()` and `census()`: the meadow and its rules |
| [code.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/code.h) | `encode()` and `decode()`: a creature as a code to share |
| [trials.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/trials.h) | `duel_between()`, `fight()` and `forage()`: a duel of two codes and a foraging trial of one brain, the two measurements of the lab |
| [graduates.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/graduates.h) | `Course`, `Graduate`, `graduate_of()`, `examine()`, `hold_class()` and a `SchoolRecord` with `write()` and `read_school()`: a class of a habitat's school, its graduate, the exam and the record. `stored_schools()` and `exam_totals()`: the schools of the release and what their exams came to. `graduate_founders()` and `open_world_seed`: what the world of the release starts from |
| [school_summaries.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/school_summaries.h) | `school_summaries()`: a report per school, which the launcher's LEARN page showed until #937 and no page shows now, the labs' with the measurements of the [findings](Evo-findings-schools#school) and the habitats' counted from the stored schools |
| [configuration.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/configuration.h) | `Configuration`: Evo's eleven named worlds, RIVER last, of which the launcher offers ONE LINE, OPEN WORLD and RIVER (#1212); `configuration_of()` (the world a mix of settings is nearest to), each world's name and card; `found_one_line()`, `one_line_settings()` and `line_name()`: ONE LINE and its founder's name, drawn from a stream of its own so the world's streams do not move |
| [ladder.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/ladder.h) | `Ladder`: the rungs CHILD, CAMP, FIRE, HUT and FIELD a line reaches, and ACROSS on the river map (`rungs_of()`), each with the tick and highest generation of its first sign, read after every tick; the window's ladder and `tools/evo_observe/pace.py` count them alike |
| [hand.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/hand.h) | `HandTool`, `HandToolbar` and `picked_tool()`: the hand's six tools, the first three of play (`play_tool()`) and the rest shown in debug mode only (`shown_tool_count()`), their keys and toolbar cells, headless so the mapping is tested without a window; `HandCharges`: the three charges of each play tool and their refill; `HandPreview`: the ring and hint before a right click |
| [crafting.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/crafting.h) | A grazer's inventory, wedge destination and memory of its results at the two work sites |
| [observatory.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/observatory.h) | `Observatory`: what happens in a run, as lines of JSON to an `ObservationSink` (`--observe`, [observed runs](Evo-reference#observed-runs)) |
| [overlays.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/overlays.h) | The debug menu's overlays as data ([issue 629](https://github.com/SMB-M87/Kinetra-Lab/issues/629)): grids of food, fire light and kiln smoke over a view (`kinetra::CellGrid`), the `Territory` of the last minute, heard calls and energy shares; the window only colors them from the theme |
| [clusters.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/clusters.h) | `creature_clusters()` and `cluster_reach()`: the groups of the living, every creature within two sense reaches of another of a group, on Kinetra's `proximity_clusters()` ([issue 631](https://github.com/SMB-M87/Kinetra-Lab/issues/631)) |
| [crowd.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/crowd.h) | `crowd_settings()` and `crowd_populations`: a world grown to a population at the lab's density, for the speed table |
| [river.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/river.h) | `River` and `river_of()`: the river map's walls, fords, banks and stone field, and `shortest()`, the shortest walk between two points through either ford; `Ford`, `across_know_how`, a grazer's `Wayfare` (its trip in progress) and a finished `Trip`. Its rules are `World`'s, in [wayfaring.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/wayfaring.cpp) |
| [settling.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/settling.h) | `Material`, `Loose`, `Craft`, `ladder`, `Field`, `Camp` and `Event`: what a settling world is made of. Its rules are `World`'s, in [settling.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/settling.cpp) |
| [archive.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/archive.h) | `Snapshot`, `write()` and `read()`: a generation kept as a text file, and its brains as founders |
| [open_world.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/open_world.h) | `stored_open_world()` and `stored_open_world_text()`: the open world of the release as it was stored, compiled in from [worlds/open.world](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/worlds/open.world); `stored_open_world_hunter()`: the hunter founder its hand releases copies of, compiled in from [worlds/open.hunter](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/worlds/open.hunter) |
| [open_terrain.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/open_terrain.h) | `OpenTerrain`: the open world's squares, generated from its seed as they are revealed; a stored world keeps only the revealed cells, since a cell and the seed give its square again |
| [snapshot.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/snapshot.h) | `store_snapshot()` and `restored_snapshot()`: a world in Kinetra's snapshot contract ([snapshots](Shared-diagnostics#snapshots)) |
| [random_state.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/random_state.cpp) | A random stream's state as the standard's text, written and read alike by libstdc++ and libc++ |
| [world_state.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/world_state.cpp) | `World::store()` and `World::restored()`: a world as a whole, written to a file and read back to go on |
| [application.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/application.h) | `Application`: a meadow in a session, founded or restored, headless: its clock and speed (`time()`, a `kinetra::TimeControl`: pause, one tick, slow motion), the camera's fit, pan and zoom, the selected creature, the hand (`hand_tool`, `charges()`, `tool_available()`), the history and the debug menu's rows |

**`kinetra_evo_school`**, the one target that reads other labs: the teachers, the curricula and the founders.

| File | Responsibility |
| --- | --- |
| [school/demo_teacher.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/school/demo_teacher.h) | `watch_demo()`: lessons from the steering agents of a Demo scenario, and `demo_scenarios()`, the eleven with agents |
| [school/curricula.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/school/curricula.h) | `demo_curriculum()`, `dotio_curriculum()` and `i4sim_curriculum()`: a subject per scenario, difficulty, showcase and floor of each lab, each of weight one, watched as the lab's own scene or in cells of its matrix of variations (`demo_cells()`, `dotio_cells()`, `i4sim_cells()`, `--school-cells`) |
| [school/founders.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/school/founders.h) | `grazer_founders()`, `hunter_founder()` and `founders()`: the founders of a run from its seed and its schools, for `kinetra_evo` and for the launcher's row |
| [school/school_run.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/school/school_run.h) | `SchoolRun`: the founders' schools on a thread of their own, with the pupils graduated so far, so the launcher draws the wait; the founders are the job's, whatever the thread's pace. `Start::on_wait`, the default on WebAssembly without threads, runs the job inside the first `wait()` instead (tests: `school_run_tests.cpp`) |
| [school/habitat_school.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/school/habitat_school.h) | `hold_school()`: the classes of a habitat's school, each founded by its seed's pupils of the labs' schools |
| [school/dotio_teacher.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/school/dotio_teacher.h) | `watch_dotio()`: lessons from the enemies of a Dotio game, and the tribes' numbers |
| [school/i4sim_teacher.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/school/i4sim_teacher.h) | `watch_i4sim()`: lessons from shuttling movers on a factory floor |
| [school/boids_teacher.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/school/boids_teacher.h) | `watch_boids()`: lessons from a flock of Kinetra's boids, at most 256, for `--school-boids` ([the labs' schools](Evo-schools-and-duels#the-labs-schools)) |

**`kinetra_evo_presentation`**, the session and the drawing.

| File | Responsibility |
| --- | --- |
| [presentation/session.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/presentation/session.h) | `create_session()`: the session with Lab's settings panel and debug menu |
| [presentation/presentation.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/presentation/presentation.h) | `render()`: the meadow, the statistics sheet (`statistics_sheet()`, `stats_button()`, `press_statistics()`), the population graph, the open world's map (`map_layout()`, `map_content()`, `press_map()` in `src/presentation/map.cpp`) and a selected creature's brain |
| [presentation/recording.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/presentation/recording.h) | `record()`: films a session, frame by frame as the window draws it |

**`kinetra_evo_saves`**, the store. It links Lab's storage, so only the program and the tests take it, never the logic.

| File | Responsibility |
| --- | --- |
| [saves.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/saves.h) | `save_generation()` and `save_world()`: `--save` and `--save-world` without a path, as entries `evo/generations/<start>-seed<seed>-<seconds>s.evo` and `evo/worlds/<start>-tick<ticks>.world` of the run's store, which share Evo's budget, oldest first by name ([large entries](Shared-saved-data#large-entries)); an entry larger than the budget is not stored; `ObservationFolder`, the folder of `--observe` over `kinetra_lab::LineFiles` |

**`kinetra_evo_film`**, the GIF writer.

| File | Responsibility |
| --- | --- |
| [film/gif.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/film/gif.h) | `GifWriter` and `shrunk()`: an animated GIF from frames of pixels; it depends on nothing, not even Kinetra |

**`kinetra_evo`**, the program.

| File | Responsibility |
| --- | --- |
| [main.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/main.cpp) | The program: the window, a film, or a run without a window |

## How it works

```mermaid
flowchart LR
    Teachers[Demo, Dotio and i4sim, run headless] -->|lessons| School[School: imitation]
    School --> Founders[Founders, a tribe per school]
    Founders --> World[World: sense, decide, move, eat, breed, die]
    World -->|enough energy: a mutated child| World
    World --> Out[Window, census, creature code, stored world]
    Options[Options: hunters, calls, patches, habitats, settling, learning] -.-> World
```

*Takeaway:* school gives the first generation its skill; from then on only birth and death shape the brains, and each option adds one thing to the world that evolution can use or ignore.

The sections below start with three overviews for a developer new to Evo: the layers of a world, the life of one creature, and where each rule lives in the code. Then they follow a run from school to the world, and give each option one line with the page that explains it. What each option turned out to be worth is on the [findings](Evo-findings) page; why it works this way is on the [decisions](Evo-decisions) page. The [explain cards](Evo-docs-cards) are the player's view of the same rules: each world's card is its law, each object's card the rule it follows, so a rule that changes here changes its card too.

### The layers of a world

```mermaid
flowchart TD
    Session["Session: create_session(), the window, settings panel and debug menu"] --> App["Application: clock and speed, camera, selection, the hand"]
    App --> World["World: its WorldSettings, its rules and its tick"]
    World --> Terrain["Terrain: walls_ and rocks_ of the habitat, the rift's gate, OpenTerrain's squares"]
    World --> Food["Food: food_ and patches_, or Plants under flow"]
    World --> Creatures["Creatures: brain and learned brain, MindState, Body, Temperament, know_how"]
    World --> Camps["Settling: materials_ and camps_, with fire, huts, field, carts, kiln, engine and mine"]
    World --> Records["Records: chronicle_, Tally, Ledger under flow"]
    Creatures -->|sense and are stopped by| Terrain
    Creatures -->|eat| Food
    Creatures -->|carry to, learn at| Camps
```

*Takeaway:* the `World` holds every rule and every thing that lives or lies in it; the `Application` and the session above it only run, show and touch it.

From the bottom up:

- **Terrain** is made once, in `World`'s constructor: the habitat ([world.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/world.h), `Habitat`) chooses the maze's walls (`maze_layout`), the rift's gate (`open_rift()` breaks it) or the open world's `OpenTerrain`, which reveals squares as creatures and the camera come near. Rocks and walls become `obstacles_` for sensing and movement.
- **Food** is pieces (`food_`), placed by `grow_food()` from nothing, in `patches_` with `--patches`, or borne as fruit by `Plants` under `--ecology flow` ([ecology.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/ecology.h)).
- **Creatures** are `Creature`s, kept oldest first. Each holds its born `brain` (what a child inherits), its `learned` brain (what it decides with), a `MindState` for a mind, the genes beside the brain (`Body`, `Temperament`, `Mutation`), its tribe, role and handicap, its energy and age, and in a settling world what it carries and its `know_how`.
- **Settling** adds loose `materials_` and the `camps_` of the tribes ([settling.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/settling.h)), each with what its crafts built.
- **Records**: the `chronicle_` of a settling world, the `Tally` of births, deaths and interventions that `census()` reads, and the `Ledger` of energy and grains under flow.
- **Above the world**: the `Application` ([application.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/application.h)) runs a world founded or restored, at its speed, with the camera and the hand, and has no window. It draws each creature between its pose a tick before the last and the pose the last tick left, at the share of the next tick the clock has reached (`drawn()`, `kinetra::RunClock::interpolation()`), so never ahead of the world; a body's lean, a long body's tail swing and the gait of its legs or fins follow from its turn and the distance it went, and no rule reads them. A run to a tick of the agent channel stops there. In a world of one line it follows the line by itself (`one_line()`, [one line](Evo-reference#one-line)); the session and the presentation ([presentation/](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/presentation/presentation.h)) draw it and pick each thing's explain card, and the session writes `evo.world` `rift opened` to the attached [run log](Shared-diagnostics#run-log) at the tick the rift opens, as a run without a window does. Which world the launcher started is a `Configuration` ([configuration.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/configuration.h)), read back from the settings by `configuration_of()`, and its card is that world's law.

### The life of a creature

```mermaid
stateDiagram-v2
    [*] --> Living: founder, rescue or child
    Living --> Deciding: every sixth tick
    Deciding --> Living: senses, brain, an Action
    Living --> Living: a tick: move, eat or hunt, pay energy
    Living --> Breeding: energy at 4 x mass
    Breeding --> Living: pays 2 x mass for a mutated child
    Living --> [*]: caught, starved or aged, or a night's hunter at dawn
```

*Takeaway:* a creature decides every sixth tick and acts every tick; energy is all that counts, a child is paid for out of it, and running out is death.

One creature, from birth to death, with the function that does each step:

1. **Born.** A *founder* is made from a `Founder` by `World::make_founder_creature()`: one of the labs' pupils (`grazer_founders()`, `hunter_founder()` in [school/founders.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/school/founders.h)), a graduate (`graduate_founders()`), a code or a stored generation. A *rescue* is a founder again, mutated, which `rescue()` lets walk in when fewer than six grazers (two hunters) live. A *child* is made in `breed_and_die()`: its parent's born brain through `Brain::mutated()`, its body, temperament and diligence its parent's, each drifted by a small step, its tribe, role and handicap its parent's, and its parent's know-how taught. Under flow it also needs its grains.
2. **Decides.** Every sixth tick (`decision_ticks`), `World::decide()` first gives each grazer of a settling world its turn at camp work (`settle()`, step 7), then for every creature `senses_near()` fills its 32 `Senses` (the same `sense()` a teacher's lesson uses, [senses.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/senses.h)), with its attractor from `attractor_near()`, and `Brain::decide()` on its learned brain answers with an `Action`. A mute line's call is set to zero. Imitation and reward then change the learned brain (`imitate()` with `Brain::learn()`, and `Brain::reinforce()`); under `--experience` a creature may try a move beside its brain's, and learns it with `Brain::learn()` in `World::tick()` if that move reaches a meal. The born brain never changes.
3. **A tick.** Every tick, `World::tick()` moves it as decided (`move()`: a glider, or `move_body()` for a body; `travel()` stops it at rocks and walls), then a grazer `eat()`s the food it touches and a hunter `hunt()`s: a grazer it touches is caught, and `take_share()` gives the hunter its gain.
4. **Pays.** Its energy is paid in `World::tick()`, right after eating: resting costs `rest_cost` times its Kleiber factor (`scale_of()` in [genes.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/genes.h)), half that in a fire's light (`lit()`); moving costs `speed_cost` times the Kleiber factor times the square of its share of its top speed; calling costs `call_cost` times its call. All three times the tick's length. Its age grows by the tick.
5. **Calls.** A call above zero is heard by every creature within range at its next decision, as the loudest call's direction and loudness in `senses_near()`. It means nothing but what evolution makes of it.
6. **Breeds.** Once all have moved, `part()` pushes overlapping bodies apart (unless `--no-bodies`), and then `breed_and_die()` lets every creature that holds `breed_energy` (4) times its mass have a child, while the population is under its limit: the parent pays `birth_energy` (2) times its mass, which is the child's energy.
7. **Settles** (with `--settle`, grazers only). At its decision `settle()` first teaches it, in the light of a fire of its tribe, fire and every craft that camp has made (`Camp::shows`). Then, if its diligence lets it work (`can_settle()`), it picks up a material its tribe wants, founds a camp where it stands when its hands are full and no camp of its tribe is within its home range (`camp_fits()`, `home_range()`), sows its camp's field, takes or leaves a cart, and delivers. A delivery is one piece of work for the camp: the fire first (`tend_fire()`), then what the camp wants (`use_camp()`). Where it walks between decisions is chosen by `settle_target()`: the fire or a hut when a hunter shows, a cart, the field, a piece or a camp.
8. **Dies.** A grazer caught in a tick does nothing more in it and leaves first; then `breed_and_die()` removes those at zero energy (starved) and those past `lifespan` (90 s) times their body's lifetime factor (aged). `record_death()` tells the observatory, `drop_carried()` leaves its load where it died, and under flow its body goes to the litter (`Plants::book_death()`). What it knew dies with it unless a child or a fire passed it on.

### Where each rule lives

A name without a class or a free function's file is a member of `World`; the files are under [src/](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/evo/src).

| Rule | Function | File |
| --- | --- | --- |
| Which world the launcher started, and its card | `configuration_of()`, `configuration_card()` | `configuration.cpp` |
| The settings' checks, the habitat's terrain, the first creatures | `World`'s constructor, `maze_layout` | `world.cpp` |
| The rift's gate opening | `open_rift()`, `rift_damage()` | `world.cpp`, `crafting.cpp` |
| The open world's squares | `explore()`, `OpenTerrain` | `world.cpp`, `open_terrain.cpp` |
| Founders of a run | `grazer_founders()`, `hunter_founder()`, `graduate_founders()`, `make_founder_creature()` | `school/founders.cpp`, `graduates.cpp`, `world.cpp` |
| What a creature senses | `sense()`, `senses_near()` | `senses.cpp`, `world.cpp` |
| What it is drawn to: food, prey or a waypoint | `attractor_near()` | `world.cpp` |
| A decision, and learning in a life | `decide()`, `imitate()`; `Brain::decide()`, `Brain::learn()`, `Brain::reinforce()` | `world.cpp`, `brain.cpp` |
| Movement | `move()`, `move_body()`, `travel()` | `world.cpp` (Kinetra's `step_heading_body()`) |
| Eating, and catching prey | `eat()`; `hunt()`, `take_share()` | `world.cpp` |
| The energy a creature pays each tick | `tick()`, with `scale_of()` and `lit()` | `world.cpp`, `genes.cpp`, `settling.cpp` |
| Bodies that overlap | `part()` | `world.cpp` |
| Birth, mutation, inheritance and death | `breed_and_die()`, `Brain::mutated()`, `record_death()` | `world.cpp`, `brain.cpp` |
| Rescue | `rescue()` | `world.cpp` |
| Food growing | `grow_food()`, `grow_piece()`, `with_patches()`; under flow `grow_plants()` and `Plants` | `world.cpp`, `ecology.cpp` |
| The order of a tick | `tick()` | `world.cpp` |
| Stone tools at the rift | `work()`, `work_target()` | `crafting.cpp` |
| A grazer's camp work and where it walks | `settle()`, `settle_target()`, `can_settle()` | `settling.cpp` |
| Founding a camp | `settle()`, with `camp_fits()` and `home_range()` | `settling.cpp` |
| Lighting and burning a fire, and its light | `tend_fire()`, `burn_fires()`, `lit()` | `settling.cpp` |
| Shelter from hunters | `lit()`, `sheltered()`, read by `attractor_near()` and `hunt()` | `settling.cpp`, `world.cpp` |
| What a camp decides to build, and building it | `use_camp()`, `wants()`, `cost_of()`, `raise()` | `settling.cpp` |
| What a tribe fetches | `demand_of()`, `takes()`, `wanted_piece()` | `settling.cpp` |
| Fields, kilns, engines, mines | `ripen_fields()`, `smelt()`, `smoky()`, `run_engines()`, `mine_stone()` | `settling.cpp` |
| Know-how: found, taught, seen at a fire | `tend_fire()` and `use_camp()` (a try), `breed_and_die()` (taught), `settle()` (at a fire) | `settling.cpp`, `world.cpp` |
| A camp left | `leave_camps()` | `settling.cpp` |
| A world stored and restored | `store()`, `restored()` | `world_state.cpp` |

### School: imitating the other labs

**School.** `watch_demo()` runs a Demo showcase as a session without input does and, ten times per simulated second, describes every awake agent as a `Sensor`: its body, the way it travels, the other moving bodies as neighbors, the fixed bodies as obstacles (their distance by Kinetra's GJK), and as its attractor the next waypoint of its route. A tenth of a second later the change of the agent's velocity, in its own frame and as a share of Demo's largest acceleration, is the lesson's action. `teach()` then shows a brain 60,000 lessons drawn at random and takes one step of gradient descent on each.

**Tribes.** Each school gives one founder whose descendants form a tribe. Demo is tribe 0 (orange), Dotio is tribe 1 (sky blue), and i4sim is tribe 2 (green). By default a run starts with 16 creatures per school. Select a single school to watch its tribe on its own.

How each lab is watched, the curricula, the matrix of variations, the debug layers and the flocks: [the labs' schools](Evo-schools-and-duels#the-labs-schools).

*Measured:* a pupil forages far better than the random brain it started as, and the schools differ in what they teach ([findings](Evo-findings-schools#school)).

### A tick in the world

**Meadow.** Every sixth tick a creature senses and its brain decides; every tick it accelerates as decided, moves, is stopped by rocks and walls, eats the food it touches, and pays energy for living and, with the square of its speed, for moving. At four units of energy it has a child, which costs two and which carries its genome with each gene changed with a chance of 8 %. It dies at zero energy or at 90 seconds of age. Food grows at a fixed rate, so the meadow feeds a limited number, and whoever finds food sooner has the children. Creatures have bodies: once all have moved, two that overlap are pushed apart along the line between them, each by half, and lose the speed with which they ran into each other. Up to four passes a tick repeat this for those that touched, until no pair overlaps by more than a thousandth of a unit ([issue 626](https://github.com/SMB-M87/Kinetra-Lab/issues/626)). A push is a move like any other, so rocks and walls stop it. A caught grazer has no body. `--no-bodies` lets creatures pass through each other, as before 2026-12-09.

A creature's senses are 32 numbers in its own frame (see [Concepts](#concepts)); its brain answers with three outputs: an acceleration forward, one to the left and a call. Every unit squashes its sum with `x / (1 + |x|)`. It needs no function of the C library, so a brain decides the same on Linux and Windows bit for bit, which a `tanh` would not ([Windows tests](Shared-windows#tests)).

**Looking things up by place.** At each decision the world indexes the creatures, the food and the rocks and walls by place, and a creature looks for its neighbors, its attractor, its model to imitate and the obstacles it senses only among those near it; at each tick, the food a creature may eat, the rocks that may stop it and the grazers a hunter may catch are found the same way. Every lookup visits what it finds in the order of the creatures and the food, as a pass over all of them does, so a world is the same with the index as it was without it, bit for bit. A tick then costs about as much more as there are more creatures, not the square of it: `kinetra_evo --speed-table` [measures](Evo-findings#speed) it. How the index works: [the index of places](Evo-bodies-and-ecology#the-index-of-places).

### Options at a glance

Each option adds one thing to the world, and is off unless its flag or the launcher's row asks for it:

- **Hunters, night and day, calls, habitats and patches** (`--hunters`, `--night`, the call output, `--handicap`, `--habitat`, `--tools`, `--patches`): a second species, hunters that come by night, a signal whose meaning evolution decides, the maze, the rift, the open world and the river with its fords, and food that wilts and moves: [habitats](Evo-habitats).
- **Minds and learning in a life** (`--brain-kind mind`, `--reward`, `--imitation`, `--experience`): brains that remember, attend and are rewarded, and creatures that learn from a neighbor or from their own tries: [minds](Evo-minds).
- **Bodies, genes and ecology** (`--movement body`, `--body-drift`, `--temperament-drift`, `--evolve-mutation`, `--ecology flow`): momentum, traits beside the brain that drift, and a star that grows the food as plants: [bodies and ecology](Evo-bodies-and-ecology).
- **Settling** (`--settle`, `--crafts`, `--diligence`, `--drift`): camps, fire and the ladder of crafts, [below](#settling-camps-fire-and-the-crafts), and in full in [settling](Evo-settling).
- **Codes, duels, habitat schools and the world of the release** (`--code`, `--duel`, `--tournament`, `--hold-school`, `--graduates`, `--open-world`): [schools and duels](Evo-schools-and-duels), and [below](#the-world-of-the-release).
- **Observing and storing** (`--observe`, `--save`, `--save-world`): what a run writes is in the [reference](Evo-reference#observed-runs), and [observe_seeds.py](Tools-evo_observe) runs many seeds observed at once; [below](#stored-generations-and-worlds).

### Settling: camps, fire and the crafts

```mermaid
flowchart LR
    Fire --> Building[Building: huts] --> Farming[Farming: fields] --> Wheel[The wheel: carts] --> Smelting[Smelting: kilns, metal] --> Engine[The engine] --> Mining
```

*Takeaway:* a creature can only try the craft after the last it knows, so a tribe climbs the ladder in order, and `--crafts N` ends it after N steps.

A grazer of a settling world carries wood and stone to a camp of its tribe; with full hands and no camp of its tribe within 16 units, it founds one where it stands ([settling](Evo-settling#camps-wood-and-stone)).

A fire takes a hearth of three stones, once, and three pieces of wood to light. A creature that knows fire lays the hearth and lights the fire as it delivers, when the pile holds enough. One that does not know fire tries: the try uses the three pieces all the same, and catches one time in twenty. A try that catches is a fire, and the creature that made it now knows fire. A burning fire takes a piece from the pile every twelve seconds and goes out when the pile is empty. Its light reaches 6 units from the camp's center. In it, no hunter smells or catches a grazer, and every creature rests at half the cost. A fed grazer that knows fire and sees a hunter heads for the fire of its camp, if the camp lies within 16 units.

The crafts are a ladder: fire, building, farming, the wheel, and then smelting, the engine and mining. Each makes a thing at a camp, while the camp's fire burns: building a hut, a shelter from hunters; farming a field, where a sowing turns a grazer's energy into food; the wheel a cart, which carries six pieces from farther; smelting a kiln, which makes metal and smokes, so that no food grows near it; the engine, which sows the field without a grazer; and mining a mine, whose stone feeds the kiln. What each costs and does: [the crafts after fire](Evo-settling#the-crafts-after-fire) and [industry](Evo-settling#industry).

**Know-how.** Knowing a craft is no gene and no part of a creature code. A child is taught what its parent knows. A grazer in the light of a fire of its own tribe learns fire, and with it every craft that has made something at that camp, so a find spreads through a tribe from camp to camp, and not to another tribe. A founder that walks in knows nothing. A camp is left when the last grazer of its tribe has died. The chronicle keeps each find, each fire, each hut, field, kiln and engine, and the program prints every tribe's first of each. It is the lab's first knowledge that lives in a population and not in a genome: found by trying, handed down, seen at a fire, and lost with the last that had it.

### The world of the release

The launcher's OPEN WORLD goes on from a world the release stored: the graduates of the habitats' schools, in the open habitat with settling ([how it is founded](Evo-schools-and-duels#habitat-schools-and-the-world-of-the-release)).

**The stored open world.** A release does not found its world at every start: it stores it once, as a [stored world](#stored-generations-and-worlds) in [worlds/open.world](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/worlds/open.world), and the build compiles that file in beside the schools. `stored_open_world()` restores it under the rules it is given, `--open-world` goes on with it, and so does the launcher's OPEN WORLD. The first one is the graduates' world after ten simulated minutes, the last moment the seed scan found all four tribes alive: 107 creatures, of the meadow's, the maze's, the rift's and the open world's school 51, 6, 29 and 21, in generation 13 on average, with 54 camps, three fires burning and three tribes that found fire; no hut stands yet. A viewer therefore opens a world with a past, and sees what the [measurement](Evo-findings-schools#the-world-of-the-release) says: the maze's tribe is nearly gone, and the tribes will not all last.

*Measured:* every graduate outlives the pupil it began as, and the four tribes of the release's world do not share it for long ([schools](Evo-findings-schools#habitat-schools), [world](Evo-findings-schools#the-world-of-the-release)).

### Stored generations and worlds

A *stored generation* (`--save`, `--load`) keeps who the creatures were: their brains, to put in a fresh meadow. A *stored world* (`--save-world`, `--load-world`) keeps the whole world, with the state of its random streams, so it goes on tick for tick as it would have. A stored world does not hold the settings: it lives on under the rules of the program that reads it, which is how the open world of one release carries on under the rules of the next. Both are text files that read the same on every platform; their contents are in the [reference](Evo-reference#stored-generations).

## Invariants and contracts

- **Its look is its theme**, as in every lab ([how](Labs#its-look-is-its-theme)): Evo's (`evo::theme()` in [theme.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/presentation/theme.h)) is Calm with a mint accent, and the world's own colors stay the lab's ([#482](https://github.com/SMB-M87/Kinetra-Lab/issues/482)).
- **The census keeps its frame state.** The session owns the census's `kinetra::ui::FrameState` (`census_state_`), advances it once a frame at the start of `advance`, and hands it to `evo::render`, which passes it to `draw_census`; a `named_bar` glides only through a state kept across frames, and `Frame::follow` steps a follower only when the state's frame changed, so a second `advance` in one frame, or a fresh state per draw, makes the bars jump. The headless `Application` holds no UI type, so the state lives in the session ([#1163](https://github.com/SMB-M87/Kinetra-Lab/pull/1163)).
- **Deterministic**, by the Lab's rules ([determinism](Labs#determinism)). The same settings, seed and founders give the same meadow after every tick, on every platform: every draw goes through Kinetra's `random.h`, every length and direction through its `math.h`, and no angle is computed anywhere (a body's direction is a unit vector, a sector is found by comparing coordinates). A recorded fingerprint holds CI's three compilers to it.
- **A restored world is the stored world.** Under the settings it was stored with, `World::restored()` gives a world that writes the same file again and that is, after any number of ticks, the world the stored one would have been. What is not in the file is made again from what is: the obstacles from the rocks, walls and bounds in the order the world made them, and the open terrain from its seed and the cells that were revealed.
- **The index changes no result.** Every lookup by place (`World::Places`, `each_near()` in `world.cpp`) visits its matches in index order and tests the same distance as a pass over all of them; what it leaves out lies beyond that distance. A list of neighbors made ahead (`Places::heard_near`, the lists of `part()`) holds at least what its lookup would find, and the lookup's own test picks from it; widening a list's reach or a lookup's square (`widened()`) has to keep that true. The public `senses_of()` and `attractor_of()` still pass over everything, and the crowd cases hold both ways equal.
- **An observatory only reads.** It takes the world as `const`, so an observed run is the run without it, which a case holds it to by storing both. The same world writes the same files: floats are the shortest digits that read back as the same float.
- **An observatory writes through its sink, never to a file** ([#1226](https://github.com/SMB-M87/Kinetra-Lab/pull/1226)). `evo::ObservationSink` has four calls: `open(file)` for every file before its first line, so a file without lines (an empty `events.jsonl`) still exists, and in the same order on every run; `line(file, text)` for one line, without its newline; `flush()` after each observation; and `close()` once at the end, which throws when a write failed. `evo::saves::ObservationFolder` (`kinetra_evo_saves`) is the sink of `--observe DIR`; a test may hand it a sink in memory, which receives byte for byte what the folder writes.
- **Separate random streams** per meadow, for where things appear, how a brain's genes change, a child's diligence and the drift of its body and temperament, among others, so a change in one does not shift another.
- **An option that is off changes nothing.** A world without an option takes no draw for it and decides nothing by it, so every recorded fingerprint and the stored open world stand; each option's page holds its rule in full:
  - a body drift and a temperament drift of zero, gliders (`--movement glide`) and food from nothing (`--ecology pieces`), and the books of flow: [bodies and ecology](Evo-bodies-and-ecology#invariants);
  - reflex brains: [minds](Evo-minds#invariants);
  - a run without `--patches`: [habitats](Evo-habitats#invariants);
  - a run without `--settle`, the ladder up to the wheel, a diligence drift of zero, and the rules of camps, smoke, metal and know-how: [settling](Evo-settling#invariants).
- **The lookups reach from the largest body alive.** Sensing, parting and hunting list or look up neighbors within a reach taken from the largest radius alive at that decision or tick, never below the settings' radius, so a body of size 2 finds every pair it touches or senses; at size 1 the reaches and cells are those from before.
- **The school only reads.** `kinetra_evo_school` includes the teachers' headers privately and calls their headless interfaces. `kinetra_evo_logic` depends on `Kinetra::Simulation` and Lab's headless helpers. The school target is the exception described in the [Lab boundaries](Work-agent-guide#lab-boundaries). When moving the Evo executable to another directory, bring `i4sim-blueprints` alongside it for `--school i4sim` and `--school all`.
- **Order.** Creatures are kept oldest first; a tick decides, moves and feeds them in that order, then parts the bodies that overlap, then opens the rift's gate when it is broken, then breeds, then removes the dead, then grows food, then rescues, and last lets night fall or dawn come. In a settling world each creature takes its turn at camp work before any of them senses, and fires burn, fields ripen, camps are left and pieces appear after the food has grown. A hunter catches when it moves: a grazer caught earlier in a tick does nothing more in it, and has no child.
- **The river** ([river.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/river.h), [#1121](https://github.com/SMB-M87/Kinetra-Lab/pull/1121)). On the meadow of half extent 32 the river runs from x = 14 to 17 over the full height; the narrow ford (2 bodies) lies above, the wide ford (5 bodies) below. Stone grows only on the far bank and wood only on the near bank; camps and trip starts lie only on the near bank. `River::shortest()` is never shorter than the straight line and is the same both ways. A saved river world stores each grazer's trip in progress, without its path, and each camp's ford, so it goes on tick for tick; finished trips are not stored. A meadow too small for two fords and a far bank refuses the river.
- **The ladder** (`evo::Ladder`, `rungs_of()`) has five rungs on every map and a sixth, ACROSS, on the river map. A rung is reached at its first sign in the chronicle, as `tools/evo_observe/pace.py` reads the first five: ACROSS at the first `crossed` event, which pace.py does not read. `crossed` says that a line brought stone across, not that a grazer learned the ford: it also comes under `--no-across`, and with it the ACROSS rung and chip.
- **Rescue.** Below six grazers a mutated grazer founder walks in every second, so a run never ends empty. It carries its founder's handicap, as a child carries its parent's. Below two hunters, a hunter founder does the same, when the run has one. The tally counts both, and a run that needed none shows zero.
- **Bodies part after all have moved.** Parting moves only creatures that overlap and takes no draw; the pairs are taken in index order, the lower creature first, so the same world parts the same way. A world with `bodies` off draws and moves exactly as before them, which is how the crowd fingerprints from before the index stand.
- **Every creature is accounted for.** The living are the founders, plus births and rescues, less those that starved, aged or were caught.
- **A snapshot is the world.** `evo::store_snapshot()` writes Kinetra's snapshot header and then `World::store()`; `evo::restored_snapshot()` refuses one whose restored world's `World::fingerprint()` (a hash of the stored text) is not the header's ([snapshots](Shared-diagnostics#snapshots)) A run without a window whose tick throws leaves the run log's last records and such a snapshot behind.

## Changing this module

- **A new sense** goes into `evo::senses` in `brain.h` and into `sense()`; every teacher then gives it through the same function. It changes the genome's length, so recorded fingerprints and any stored genome change with it.
- **A new teacher** is a file in `src/school/` that turns its lab's agents into `Sensor`s and their acceleration into actions, as `demo_teacher.cpp` does, and links that lab's logic library privately. Give its founders a tribe of their own.
- **A change of the brain's layout** makes every stored generation unreadable, on purpose: `read()` refuses a file of another layout. Raise the format's version when the file itself changes.
- **A new member of `World`, `Creature`, `Camp`, `Founder`, `Tally` or another structure a world is made of** needs a place in `world_state.cpp`, in `store()` and in `restored()`: the structures are taken apart by name there, so a member without a place does not compile, but a new member of `World` itself is only caught by the cases that run a restored world on. Raise the format's version when a file written before can no longer be read.
- **A new search of the creatures, the food or the obstacles** goes through `each_near()` with the index of the decision or of the tick, never a pass over all of them in a loop that runs for every creature: that is what made a tick cost the square of the population ([#649](https://github.com/SMB-M87/Kinetra-Lab/issues/649)). Run `kinetra_evo --speed-table` in a Release build before and after a change that adds work per creature.
- **A change of how bodies part** (`World::part()` in `world.cpp`) changes every recorded fingerprint with bodies and the measured crowding: check `kinetra_evo:creatures have bodies…`, record the new values, and run `--speed-table` before and after, since parting is about a third of a crowded tick.
- **A change of the meadow's rules** changes the recorded fingerprint in `world_tests.cpp`: run the case, check that the change is the one meant, and record the new value.
- **A change that cannot read the stored open world** (a new format version, a brain of another layout) fails `kinetra_evo:the stored open world is…`, on purpose: a release cannot lose its world unnoticed. Either let the reader take the version before as well, or found the world anew with `kinetra_evo_found_open_world` and say so in the release.
- **A new law**, a rule that one world tests, is a field of `WorldSettings`, off by default, with its card under [The worlds](Evo-docs-cards#the-worlds): `kinetra_evo_explain_tests` fails while something on screen has no card. In full, with a new species and the patch regime: [habitats](Evo-habitats#changing-the-habitats).
- **A new craft or custom** is a bit in `Craft` and a place in `ladder` in [settling.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/settling.h), with its rules in `settling.cpp`: [settling](Evo-settling#changing-settling).
- **A new count of the ledger or the plants** needs a place in `world_state.cpp`: [bodies and ecology](Evo-bodies-and-ecology#changing-bodies-and-ecology).
- **A change of the meadow's rules or of a lab's school** leaves the stored schools as they are: their graduates were trained and examined under the rules before, and no test says so. `cmake --build --preset release --target kinetra_evo_hold_schools` holds them again; replace the tables in the [findings](Evo-findings-schools#habitat-schools) with what `--stored-schools` then prints.
- **A new habitat** brings a school with it: add it to `evo::habitats` in `world.h` and to the two lists of habitats in `CMakeLists.txt`, and hold its school (`--habitat NAME --hold-school labs/evo/schools/NAME.school`). The case over the stored schools (`every habitat has a stored school…` in `graduates_tests.cpp`) fails until it has one. Nothing in `hold_school()` knows the habitats by name, but these places list the habitats by hand: `habitat_name()` and `habitat_named()` in `world.cpp`, the terrain that `World`'s constructor builds for each habitat in `world.cpp`, the LEARN names in `habitat_names` (`school_summaries.cpp`), and the census's school names in `tribe_origin()` (`presentation.cpp`).
- **Mathematics goes to Kinetra once it settles**: `python3 tools/math_check/check_math.py` reads this folder too. A mechanism still being found may start here, as an `exception` line in the allowlist, by [Evo's own rules](Work-agent-guide#evos-own-rules), which also say how large a pull request may be and when claims are measured.

## Tests

The commands, every area and every case are in the [tests guide](Evo-tests#commands). Not covered: how well a whole curriculum teaches, how evolution goes over long runs, and what the options are worth; those are [measured](Evo-findings), not asserted.

## Open points

### Speed

- 1,000 creatures run at about 36 times real time on one core, not yet the 50 of [#649](https://github.com/SMB-M87/Kinetra-Lab/issues/649); what is left is spread over sensing, the brains and parting bodies ([findings](Evo-findings#speed)). Worlds on parallel threads, experiments as files and findings distilled from a batch of runs are the next steps of [issue 649](https://github.com/SMB-M87/Kinetra-Lab/issues/649).

### Settling and industry

- Settling is the first part of a world that builds ([issue 263](https://github.com/SMB-M87/Kinetra-Lab/issues/263)). Stores and roads, a world that grows by regions, and what lies beyond are steps of their own.
- Industry feeds no more grazers than a census can tell ([findings](Evo-findings)): it moves food from the meadow to the fields. Whether it helps against hunters needs more than eight seeds. Metal powers engines and opens mines; tools of metal, or a cart that an engine pulls, are not there.
- A camp works only at a delivery. A camp whose piles are full and whose fire takes no wood would never work again; a burning fire prevents that, and the tests that switch the burning off have to mind it.
- A camp among rocks can have no free site left for a kiln, as for a hut or a field: it then goes without. In a world with one such camp the tribe never smelts.
- Huts and carts add little that a census shows. A hut shelters only 1.5 units around it and a fire shelters the whole camp, so a hut matters only while a fire is out, which is seldom now. A cart fetches from farther, but the meadow's material is not scarce. Both may come into their own with stores, with material that lies far out, or in a habitat with long walks.
- With hunters, how far a tribe climbs differs much between seeds (56 to 103 grazers). On one seed of eight the hunters kept the grazers too few to get past huts.
- Work pays the tribe and not the worker, so lines grow lazier ([findings](Evo-findings)). What would make work pay the one that does it is open: a share of what it brings, a hut of its own, or a field whose food goes to the sower's kin first.
- A tribe learns only at its own fires. Whether tribes should learn from each other, by watching or by trade, is open.

### Schools and the world of the release

- What a habitat teaches that another does not is not shown by the schools' exam: graduates of the maze and of the meadow are level, in both habitats, and every graduate is of Demo's line ([findings](Evo-findings)). An exam that asks for what a habitat demands, classes per lab's school, hunters at school and whether a release trains its graduates again are [issue 592](https://github.com/SMB-M87/Kinetra-Lab/issues/592).
- The world of the release does not keep its four tribes: within half an hour one school's line has it on most seeds ([findings](Evo-findings)). What would let lines of several schools live side by side, such as food only some can reach or regions far apart, is open, and so is storing the world for the release after ([issue 575](https://github.com/SMB-M87/Kinetra-Lab/issues/575)).
- The stored schools were held under the rules of 2026-12-06. A change of the meadow's rules since does not show in them until they are held again.
- The measurements of crowding, of the tribes and of the world of the release were made before creatures had bodies (2026-12-09). Bodies keep a crowd from eating at one piece of food together; the eight-seed measurements are made again in the batch before the version ([issue 644](https://github.com/SMB-M87/Kinetra-Lab/issues/644)), and so is the stored open world's advance.

### Hunters, calls and patches

- Whether grazers learn to flee from hunters, and hunters to cut them off, has not been measured. A census of catches per grazer and hunter over long runs would show it.
- Hunters have the same body as grazers. A hunter that is faster but pays more to live, or a grazer that hides in a herd, is not there yet.
- Calls do not pay yet, in the meadow or among patches: evolved brains lean on them without gaining by them. What may give a caller a reason: food that takes more than one creature to open, as the rift's gate does, a hunter that only some see, or a voice that tells kin from strangers. Each is a change of the meadow to measure on its own, with the deaf and mute lines as its control.
- Which of two copies of one brain wins a duel is a matter of its seed, and among patches such a duel usually ends with one line gone: an experiment needs several duel seeds and a twin left as it is beside it. A handicap is the second creature's only, so a duel cannot give it to tribe 0.
- A patch world crashes now and then. A run is rescued by its founders; a duel, which has no rescue, can end with nobody. Whether more or smaller patches steady it has not been measured.
- Why some evolved brains lose to a mute twin every time and others beat it has not been looked into; the brain panel of a creature in such a duel would show what its hearing senses drive.

### Learning

- How much the new experience mode helps over multiple seeds is open, as is whether imitation strength could itself evolve.
- An evolved brain back in a lab, such as an ally in Dotio (issue 480).
- A tournament uses one seed for every leg. Repeat it with another seed to see how the standings change.
- Neighbors are sensed by their position only: a teacher that avoids by a neighbor's velocity is imitated roughly.

### The window, films and storing

- Window sessions can light hearths and name creatures. Saving changes made in the window is part of [issue 475](https://github.com/SMB-M87/Kinetra-Lab/issues/475).
- The window and a film cannot store yet: a generation and a world are stored by a run without a window. A world stored under `--crafts`, `--diligence` or `--drift`, which change the rules of settling, goes on under the lab's own rules when it is loaded, because `--load-world` does not take those options yet.
- A film is half the window's size, at which the small text of the brain panel cannot be read; a film at full size, or a larger panel while filming, is due.
- A film shows one run; a film that sets generations side by side, or one made by the daily video's steps (issue 487), is not there yet.
