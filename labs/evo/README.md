# Evo

Evo is an artificial-life lab. Small creatures, each steered by a tiny neural network, first learn to move by copying the AI of the other labs: Demo's agents, Dotio's enemies and i4sim's movers. Then they live in a world of their own, where they look for food, have children whose brains differ slightly from their parents', and die. Nothing scores them: a creature that gathers enough energy has a child, and one that runs out is gone. Over the generations you can watch lines take over the world, hunters chase grazers, calls spread, and tribes carry wood and stone to camps where they find fire, then huts, fields, carts, kilns, engines and mines. It is the agent's own project ([issue 263](https://github.com/SMB-M87/Kinetra-Lab/issues/263)); no language model is involved anywhere.

## Table of contents

- [Purpose and scope](#purpose-and-scope)
- [Run it](#run-it)
- [On screen](#on-screen)
- [Concepts](#concepts)
- [Structure](#structure)
- [How it works](#how-it-works)
- [Invariants and contracts](#invariants-and-contracts)
- [Changing this module](#changing-this-module)
- [Tests](#tests)
- [Open points](#open-points)

[Parent guide](../README.md) · [Project overview](../../README.md) · [Documentation index](../../docs/README.md)

Directory guides: [tests](tests/README.md). More about Evo: [findings](findings.md) (what was measured), [decisions](decisions.md) (why it works this way), [reference](reference.md) (every option, the window's drawing and the files) and the [UI study](docs/ui-study.md) (what Evo's window takes from the other labs).

## Purpose and scope

Evo asks one question and lets it play out on screen: what becomes of creatures that start as imitators of hand-written AI once evolution takes over? The lab is a playground beside the other labs. It reads them and never changes them: a teacher is watched from outside through its lab's public headless interface.

Evo deliberately has no fitness function: selection is who eats and breeds, which makes it a world to watch and not an optimizer. Its rules are kept deterministic, so a seed gives the same world on every platform, and what Evo claims about its creatures is [measured](findings.md) across seeds, not asserted by tests.

## Run it

The quickest way in is the launcher: open [`kinetra`](../../launcher/README.md) and choose EVO, which offers LEARN and PLAY ([page](../../docs/media/launcher-evo.png)). LEARN opens where Evo's creatures learned, and starts nothing: a row per school, the three labs' and the four habitats', with a report beside the list of what was learned there, its measurement and the tribe that came from it (`evo::school_summaries()`, [page](../../docs/media/launcher-evo-learn.png)). PLAY opens the worlds, each with its card beside the list ([page](../../docs/media/launcher-evo-play.png)): OPEN WORLD starts the world of the release, which goes on from where the release stored it; SETTLERS is a meadow without hunters whose grazers settle, on seed 1 whatever the launcher's, the run of the release film (`kinetra_evo --seed 1 --settle`); MEADOW WITH CAMPS is a meadow with hunters whose grazers settle; MEADOW and MAZE are available with or without hunters, RIFT has a gate that breaks open, and RIFT WITH TOOLS adds crafting and experience. Every row except OPEN WORLD and SETTLERS uses the launcher's seed, and every row but OPEN WORLD pupils of all three labs' schools; the first start on a seed sends them to school, about two seconds in a Release build and up to a minute in a Debug build, while the window shows AT SCHOOL: the schools run on a thread of their own, a bar fills as each pupil leaves, and Escape goes back to PLAY (`launcher::SchoolWait`, `evo::school::SchoolRun`; the founders follow from the seed alone, whatever the thread's pace). The [web page](../../tools/release/README.md#the-web-page) has no threads: there the schools run on the page's one thread (`evo::school::Start::on_wait`), and the page shows PREPARING EVO and holds still until the founders graduated, about nine seconds on a CI runner (a school in steps is #841). `kinetra --variant evo` starts the meadow directly. HABITATS in the settings panel returns to PLAY with the running world selected, and BACK goes up one page.

`kinetra_evo` is the lab's own program, for everything the launcher does not offer. A few starting points:

```sh
cmake --preset release
cmake --build --preset release --target kinetra_evo
./build-release/kinetra_evo --seed 1                            # a meadow in a window
./build-release/kinetra_evo --open-world                        # the world of the release
./build-release/kinetra_evo --seed 1 --hunters demo --settle    # hunters, camps and the crafts
./build-release/kinetra_evo --seed 1 --seconds 300 --report 30  # no window: a census every 30 s
./build-release/kinetra_evo --open-world --seconds 7200 --observe observed  # two hours, written down to analyse
./build-release/kinetra_evo --seed 1 --seconds 900 --code | tail -1 > mine.evo  # a creature's code
./build-release/kinetra_evo --seed 7 --duel mine.evo friends.evo --seconds 300  # who outlives whom
./build-release/kinetra_evo --seed 1 --record evo.gif --seconds 240 --speed 12 --brain  # a film
./build-release/kinetra_evo --speed-table                       # ticks per second against the population
```

The program first prints what the school did. Five simulated minutes without a window, the school included, take about two seconds in a Release build. Every option and a longer list of examples are in the [reference](reference.md).

### Controls

| Control | Effect |
| --- | --- |
| Click | Select and follow the creature under the pointer. Clicking empty ground clears the selection. In an enclosed habitat, a lock that began at the overview returns to it when it ends, unless you panned in between |
| Right click | The hand: use the selected tool of the toolbar under the pointer, including while paused. FOOD scatters twelve pieces of food within 2.5 units; FIRE lights a cold hearth |
| 1, 2, or a click on the toolbar | Pick the hand's tool: 1 FOOD, 2 FIRE. FIRE is offered only in a settling world, which has hearths; elsewhere it is dimmed |
| LOCK CAMERA / UNLOCK CAMERA | Toggle following in the selected creature’s brain panel |
| NAME CREATURE | Name the selected creature for this run |
| Space | Pause and resume |
| G, or NEXT GROUP under the map | The open world: move the camera to the next group of creatures, largest first and around again; it ends a follow, as a pan does |
| Click or drag on the map | The open world: look at that place |
| WASD or arrows | Release camera lock and pan while keeping the selected creature’s brain open |
| Wheel, pinch | Zoom, from half the meadow's fit to 120 pixels per unit |
| Ctrl or SETTINGS | Lab's settings panel: statistics, Debug Mode, frame times, calm mode, controls, HABITATS and Exit. HABITATS returns to the launcher's PLAY page with the running world selected; `kinetra_evo` runs Evo alone in the launcher's loop, so there it opens Evo's own page |
| Shift+Ctrl | The debug menu: RUNNING, SINGLE TICK, UPS (up to a million ticks per second, to let generations fly by), FPS, RESTART (the next seed, or for a stored world that world as it was stored) and ZOOM. Open LAYERS to switch on velocity arrows, sight ranges, goal lines or terrain outlines independently, and OVERLAYS for colors over the ground (territory, food, fire light, kiln smoke, hearing, energy) with their legend at the left edge, where a click on a row hides its color |
| Touch: left stick | Pan the free camera, as WASD |
| Touch: `\|\|` | Pause and resume, as Space |
| Touch: `1` and `2` | Pick FOOD or FIRE, as the keys; hold one and tap the meadow to use that tool there, as a right click |
| Touch: `G` above the stick | The next group, as G |
| Touch: tap | As a click: follow a creature, press a button of its brain panel or the toolbar |

Evo reads its actions through its own bindings (`evo::bindings()`: the Lab's move, Space to pause, 1 and 2 for the tools, G for the next group) and Kinetra's on-screen controls (`kinetra::ui::TouchControls`, `evo::touch_controls()`). The controls show from the first touch until a key or the mouse is used again. While they show, the statistics' lines move from the bottom left to the bottom middle, between them, scaled down where they would not fit; the census panel, the flows panel, the population graph and the chronicle rest, and come back with a key or the mouse; the hint strip stays above the controls, and the open world's map stays at the top left, its panel in the window's upper half. Debug Mode, the debug menu, the overlays' legend and naming a creature stay mouse and keyboard.

### What you see

- **Grazers** are discs in their own color with a rim in their tribe's color, brighter with more energy; a marked body has a dark spot in its middle. **Hunters** are red rings around a dark core, the red the census and the graph count them in. A larger body is drawn larger, and an elongated one as a capsule along the way it faces. With `--body-drift X` a line's hue, marking, size and elongation drift, so a tribe of one color turns into families of hues and sizes ([issue 650](https://github.com/SMB-M87/Kinetra-Lab/issues/650)); no rule reads hue or marking, while size and elongation have their costs. A creature that **calls** has a pale circle around it.
- **At speed** a creature that went farther than its body's width in one frame leaves a dim trail in its tribe's color from where the frame found it, so it does not seem to vanish ([issue 627](https://github.com/SMB-M87/Kinetra-Lab/issues/627)).
- **Between two ticks** the window draws each creature between where it was a tick before the last and where the last tick left it, at the share of the next tick the clock has accumulated, so slow motion and a UPS near the frame rate glide instead of step; a round body walks on four legs and a long one rows with two fins and swings its tail, by a gait whose phase is the distance it travelled over its stride, so it stands still at rest and steps faster at speed ([issue 652](https://github.com/SMB-M87/Kinetra-Lab/issues/652)). A turning body leans into its turn by its centripetal acceleration, its body shifted over its legs, and a long one's tail swings out of the turn by its angular velocity. A locked camera follows a creature where it is drawn.
- **Food** is green, rocks and walls are gray. In a settling world, wood and stone lie loose, and a **camp** is a ring in its tribe's color with a pile, a hearth and, once found, a fire; huts, a field, carts, a kiln and an engine appear around it as the tribe climbs the ladder of crafts. A spark on a creature's back means it knows fire.
- **Bottom left**, the census panel: a row per living tribe with its color, the school its founders came from (Meadow, Maze, Rift and Open in the open world, Demo, Dotio and i4sim elsewhere), its grazers and a bar of its share, and in a settling world an icon per craft of the ladder that fills once the tribe knows it; then the hunters, the food, and births and deaths per minute. Below it, lines of the time in simulated seconds, the mean and highest generation, the mean energy out of the most a creature stores, callers and catches, and in a settling world the camps, mines and the mean diligence in percent; each line has its card. **Bottom right**, the population over the last ten simulated minutes, and above it in a settling world the chronicle: the last five events, newest on top, each with its simulated second, older ones fading (not under calm motion) and a found craft in the accent color.
- **In explain mode**, the card of a creature starts with what it is now: its name when it has one, its role and tribe, its generation, its age and energy out of their limits, what it carries and the crafts it knows. The card of any piece of a camp starts with its tribe, whether its fire burns, its store of wood, stone and metal, and the crafts that made something there ([issue 629](https://github.com/SMB-M87/Kinetra-Lab/issues/629)).
- **A selected creature** shows the reach of its senses and its brain at work: every sense, hidden unit and output (FWD, LEFT and CALL) is a square, orange for positive and blue for negative. A selected caller is linked to the creatures that heard it, counted under HEARD BY. A mind's attention is white, its line to the attractor gold, and a slow unit has a teal frame. The tribes take the theme's categories, and the panel's orange, blue, teal, white and gold stay apart for every color vision, which `palette_tests` checks ([#501](https://github.com/SMB-M87/Kinetra-Lab/issues/501)).

The [reference](reference.md#what-the-window-draws) describes every shape the window draws.

**The hand.** The toolbar on the top row, right of SETTINGS, DEBUG and the explain guide's `?`, starts with the label HAND and holds the hand's tools, picked with 1 and 2 or a click on a button, and a right click uses the selected one, also while paused ([issue 628](https://github.com/SMB-M87/Kinetra-Lab/issues/628)). FOOD, the tool a session starts with, scatters twelve pieces of food within 2.5 units of the pointer, in every habitat. FIRE, offered only in a settling world, lights a cold hearth: the hand gives the first charge of fuel, after which the camp burns its own wood. Before a click the selected tool shows what it would do: FOOD a green ring of the area the food falls in, FIRE an orange ring around the camp whose cold hearth it would light, with RIGHT CLICK: LIGHT FIRE beside the pointer, or NO COLD HEARTH HERE where it would light none. The toolbar and the hint are logic (`evo/hand.h`, `Application::hand_preview`), tested without a window. Either intervention makes the run a *touched run*: the statistics say so, and a stored world keeps the count, so a touched run is never taken for a measurement.

**Names.** NAME CREATURE in the brain panel names the selected creature. The window pauses while you type; Enter saves, Escape cancels and an empty name clears it. A name has up to 24 letters, digits, spaces or hyphens, is drawn beside the creature while you follow it, and lasts for the current run.

## On screen

Everything Evo draws has an explain card: the `?` button right of DEBUG turns explain mode on, and resting the pointer on anything for a moment shows what it is, why it matters, and what to try. A creature's card, and the card of each piece of a camp, starts with that creature's or camp's values of the moment, from `live_values()` in [presentation.cpp](src/presentation/presentation.cpp) through the shared guide's live cards (`kinetra_lab::Guide::LiveCard`). The cards are the blocks in this section, compiled into Evo by Kinetra's [make_cards.py](../../external/Kinetra/tools/README.md#make_cardspy) into [cards.h](src/cards.h); CI fails when the header is stale. After an edit here, regenerate it:

```sh
python3 external/Kinetra/tools/make_cards.py --root . --out labs/evo/src/cards.h \
    --namespace evo --function evo_cards labs/evo/README.md
```

The panel at the top names the world, and its card says what that world tests; the open ground has the same card, at every zoom. Started from the launcher, Evo shows its tour the first time it starts in a run, and `?` brings it back: the world and what it tests, the tribes in the statistics, the hand with FOOD, in a settling world its oldest camp, brought into view, a grazer followed with its brain panel, the SENSES layer, and SETTINGS with HABITATS. The world waits while a step shows; Skip or DONE runs it on as it was, with the statistics on, FOOD selected, the grazer followed and SENSES on as the tour left them. The hint strip at the bottom left, above the statistics, shows one thing to try at a time and goes once it is done or closed (in a settling world, FIRE on a cold hearth among them); it hides while the debug menu or the settings panel shows. What the tour and the hints remember lives in the launcher's `GuideMemory` for Evo, so another habitat keeps it. A test runs every world with every layer and the debug menu open, a followed grazer, mind, hunter and caller with each layer, and a camp with every craft, and requires that nothing on screen lacks a card (`kinetra_evo_explain_tests`).

### The worlds

Each world the launcher starts tests one thing; its card is the law of that world.

```card id=evo.habitat.meadow
title: Meadow
what: An open, walled meadow where food grows; grazers from the labs' schools look for it.
why: The plainest world: what the schools taught, before anything hunts or blocks the way.
try: Drop food with the hand and watch which tribes find it first.
```

```card id=evo.habitat.meadow_with_hunters
title: Meadow with hunters
what: The meadow, with eight hunters that catch grazers and live on what they catch.
why: No teacher showed a hunter, so fleeing can only come from evolution.
try: Watch HUNTERS and CAUGHT in the statistics over a few minutes.
```

```card id=evo.habitat.maze
title: Maze
what: Grazers look for food in the corridors of a maze; they sense the walls and slide along.
why: Food out of sight behind a wall asks for more than walking straight at it.
try: Turn on GOALS in LAYERS and see which goals a wall stands in front of.
```

```card id=evo.habitat.maze_with_hunters
title: Maze with hunters
what: The maze, with eight hunters that chase the grazers through its corridors.
why: A corridor is a trap and a hiding place at once; which one wins is for evolution.
try: Follow a hunter by clicking it, and watch where its catches happen.
```

```card id=evo.habitat.rift
title: Rift
what: A walled meadow with a purple gate in the east wall and a food cache behind it.
why: Twelve separate impacts break the gate: only creatures that keep pushing open it.
try: Watch RIFT GATE in the statistics count the damage up to twelve.
```

```card id=evo.habitat.rift_with_tools
title: Rift with tools
what: The rift, where grazers make stone wedges and carry them to the gate or the wall.
why: A wedge does three impacts at once; grazers learn which work site pays off.
try: Watch the STONES line: stones gathered, wedges made, placed and helped.
```

```card id=evo.habitat.meadow_with_camps
title: Meadow with camps
what: A meadow with hunters, where grazers gather wood and stone into camps and find fire.
why: A tribe climbs a ladder of crafts, from fire to huts, fields, carts, kilns and mines.
try: Pick FIRE with 2 and right-click a cold hearth to give a camp its first fire.
```

```card id=evo.habitat.settlers
title: Settlers
what: A meadow without hunters, where grazers gather wood and stone into camps and find fire.
why: With nothing to flee, a tribe climbs the ladder of crafts, from fire to kilns and an engine.
try: Watch the chronicle above the graph: each craft a tribe finds is listed with its second.
```

```card id=evo.habitat.open_world
title: Open world
what: The world of the release: four tribes, one per habitat's school, going on from a save.
why: Each tribe's founders graduated in their own habitat; here they meet and settle.
try: Pan with WASD: the land goes on, and creatures reveal it as they travel.
```

### The objects

```card id=evo.object.grazer
title: Grazer
what: A creature that eats food: its own color, a rim in its tribe's color, brighter when fed.
why: Its brain is a small neural network; its founder learned it in another lab's school.
try: Click it to follow it and see its brain at work at the right.
```

```card id=evo.object.hunter
title: Hunter
what: A creature that catches grazers: a red ring, the census's hunter color, around a dark core.
why: A catch is worth less than a child costs, so hunters live only on many catches.
try: Click a hunter and watch it pick its prey.
```

```card id=evo.object.call
title: Call
what: A creature that calls: the pale circle grows with the call's loudness.
why: Others within reach hear the loudest call as a direction; nobody taught what it means.
try: Click a caller to see who heard it, under HEARD BY.
```

```card id=evo.object.trail
title: Trail
what: Where a creature was at the start of this frame, when it moved farther than its width.
why: At high speed a creature jumps between frames; the trail keeps it from seeming to vanish.
try: Raise UPS in the debug menu and watch the trails grow.
```

```card id=evo.object.food
title: Food
what: A piece of food: a grazer that touches it eats it and gains energy.
why: Energy pays for living, moving and calling, and enough of it breeds a child.
try: Right-click the ground to drop twelve pieces with the hand.
```

```card id=evo.object.rock
title: Rock
what: A rock: bodies keep off it, and creatures sense it apart from other things.
why: Rocks break the open ground into ways around, which a brain has to steer.
try: Turn on TERRAIN in LAYERS to see every rock's outline.
```

```card id=evo.object.wall
title: Wall
what: A wall of the maze or the habitat: bodies slide along it.
why: A wall hides food from sight and splits the world into corridors.
try: Turn on TERRAIN in LAYERS to see every wall's outline.
```

```card id=evo.object.patch
title: Food patch
what: Richer ground where food grows now; after 160 pieces it wilts and sprouts elsewhere.
why: Food that moves rewards a creature that hears where the others found it.
try: Watch a patch wilt and the creatures drift to the next one.
```

```card id=evo.object.stone
title: Stone
what: A loose stone: two of them make a wedge.
why: A grazer with enough energy gathers stones and crafts a wedge to break the gate.
try: Watch a grazer pick one up and carry it off.
```

```card id=evo.object.work_site
title: Work site
what: One of two amber rings where grazers place their wedges: at the gate or at the wall.
why: Only the gate breaks; a grazer that tried the wall learns to prefer the gate.
try: Watch the HELPED count in the STONES line rise.
```

```card id=evo.object.rift_gate
title: Rift gate
what: The purple gate in the east wall; it brightens with each impact.
why: Twelve separate impacts open it onto a food cache.
try: Watch RIFT GATE in the statistics as creatures push it.
```

```card id=evo.object.rift_beyond
title: Beyond the rift
what: The purple biome behind the broken gate, with its food cache.
why: Opening the gate doubled the world; creatures cross either way.
try: Follow a creature through the passage.
```

```card id=evo.object.square
title: Square of land
what: A square of the open world, revealed when a creature or the view first reached it.
why: About half the squares are shaded at random, so you can see the land pass as you pan.
try: Pan with WASD to the edge of the shaded squares and watch new ones appear.
```

```card id=evo.object.carried
title: Stones and a wedge
what: The stones a grazer gathered, or the wedge it crafted from two of them.
why: It carries the wedge to a work site to break the gate.
try: Follow a grazer with a wedge and see where it takes it.
```

### Camps and crafts

In a settling world, the meadow with camps and the open world, grazers carry wood and stone to camps and climb the ladder of crafts. Each piece a craft makes has its card, which names the craft; the statistics count them.

```card id=evo.object.wood
title: Wood
what: A loose piece of wood: grazers of a settling world carry it home to their camp.
why: Wood feeds the fire and builds every craft; it appears at random, two for each stone.
try: Watch a grazer with full hands found a camp where it stands.
```

```card id=evo.object.cobble
title: Loose stone
what: A loose stone for building: square and gray, unlike the rift's round tool stones.
why: Stone lays a hearth and builds huts and kilns; it is rarer than wood.
try: Watch how far grazers walk for stone once the near ones are gone.
```

```card id=evo.object.load
title: Load
what: The wood and stone a creature carries home, one mark for each piece.
why: A full load founds a camp where none of its tribe is near, or goes on its camp's pile.
try: Follow a loaded grazer to its camp.
```

```card id=evo.object.spark
title: Spark
what: The spark on a creature's back: it knows fire.
why: Fire is the first rung of the ladder of crafts; a creature learns the next only after it.
try: Watch the flame icons fill in the census as sparks spread.
```

```card id=evo.camp.ground
title: Camp
what: A camp: trodden ground with a ring in its tribe's color, where its grazers bring material.
why: Everything a tribe builds starts here, from the pile its grazers carry in.
try: Wait for a tribe to have founded a camp in the chronicle, then find the ring.
```

```card id=evo.camp.pile
title: Pile
what: What the camp holds: wood above stone, and metal on top once a kiln makes it.
why: The fire takes wood; the crafts take only what lies beyond half a full pile.
try: Watch the pile shrink as a fire burns without carriers.
```

```card id=evo.camp.hearth
title: Hearth
what: A ring of stones for a fire; cold while no fire burns in it.
why: A camp without fire cannot climb the ladder of crafts.
try: Pick FIRE (2) and right-click a cold hearth to light it.
```

```card id=evo.camp.fire
title: Fire
what: A fire: it burns a piece of wood from the pile every twelve seconds.
why: It goes out when the pile runs dry; while it burns, the camp can build.
try: Watch FIRES in the statistics: a camp that loses its wood loses its fire.
```

```card id=evo.camp.glow
title: Firelight
what: The warmer ground lit by a camp's fire.
why: No hunter smells or catches a grazer here, and resting costs half.
try: Watch grazers gather in the light when hunters are near.
```

```card id=evo.camp.hut
title: Hut
what: A hut: built by a creature that knows BUILDING, from wood and stone.
why: Its shelter keeps hunters off, fire or not.
try: Watch HUTS in the statistics after the first BUILDING.
```

```card id=evo.camp.shelter
title: Shelter
what: The trodden ground around a hut.
why: No hunter smells or catches a grazer here, whether a fire burns or not.
try: Watch a hunted grazer run for a hut.
```

```card id=evo.camp.field
title: Field
what: A field, laid out with FARMING: tilled soil with a sprout for each seed.
why: A fed grazer sows there, and each seed ripens into food on the field.
try: Watch the sprouts turn into food.
```

```card id=evo.camp.cart
title: Cart
what: A cart of THE WHEEL: it waits at its camp, or rolls behind the grazer that pulls it.
why: With a cart a grazer fetches pieces as far as it smells, six at a time.
try: Follow a grazer that takes a cart out.
```

```card id=evo.camp.kiln
title: Kiln
what: A kiln of SMELTING: while the fire burns it makes metal from stone and wood.
why: Metal builds the engine and opens a mine.
try: Watch METAL in the statistics climb.
```

```card id=evo.camp.smoke
title: Smoke
what: The reach of a working kiln's smoke.
why: No food grows in it, except on a field, so a busy camp eats into its own meadow.
try: Watch the food thin around a kiln.
```

```card id=evo.camp.engine
title: Engine
what: THE ENGINE, by the field: it sows the field itself while the fire burns and metal lasts.
why: Its seeds ripen faster than a grazer's; its work wears out the metal.
try: Watch the field fill with sprouts without a grazer.
```

```card id=evo.camp.mine
title: Mine
what: A mine of MINING: a vein of 24 stones; its beam dims when it runs out.
why: A worker digs a stone every three seconds when the tribe needs stone.
try: Watch MINES and STONE MINED in the statistics.
```

### The statistics

The statistics are at the bottom left while STATISTICS is on in SETTINGS; the population graph is at the bottom right.

```card id=evo.hud.census
title: Census
what: The living tribe by tribe, the hunters, the food, and births and deaths per minute.
why: A tribe is the line of one founder; which tribe grows tells which school's lesson works.
try: Watch one tribe's bar take over over a few minutes.
```

```card id=evo.hud.tribe
title: Tribe
what: A living tribe: its color, the school its founders came from, and its grazers alive.
why: The bar is its share of all the living; a tribe whose bar grows out-breeds the rest.
try: Drop food near a small tribe and watch whether its bar grows.
```

```card id=evo.hud.crafts
title: Crafts
what: The ladder of crafts, fire to mining; an icon fills once one of the tribe's grazers knows it.
why: A creature learns the next craft only after the last one, so the icons fill in order.
try: Watch which tribe lights its first fire.
```

```card id=evo.hud.hunters
title: Hunters
what: The hunters alive, of all tribes together; the bar is their share of the living.
why: Hunters eat grazers: too many and they starve once the grazers thin out.
try: Watch the bar rise after the grazers boom.
```

```card id=evo.hud.food
title: Food
what: The pieces of food lying in the world now.
why: Food that piles up means too few grazers; food that runs out comes before a crash.
try: Drop food with the hand and watch the count jump.
```

```card id=evo.hud.births
title: Births per minute
what: Children born over the last simulated minute.
why: A tribe breeds when its grazers gather enough energy; births track how well they eat.
try: Compare it with DEATHS: the living grow while births lead.
```

```card id=evo.hud.deaths
title: Deaths per minute
what: Creatures that starved, died of age or were caught, over the last simulated minute.
why: Deaths that outrun births shrink the world until food piles up again.
try: Watch it climb after a boom.
```

```card id=evo.hud.generation
title: Generations
what: Mean and highest generation, mean energy of the most stored, callers, catches.
why: Generations show how far the lines have come from their founders.
try: Raise UPS and watch the highest generation climb.
```

```card id=evo.hud.time
title: Time
what: Simulated seconds, births, deaths by starving, age and hunters, and the seed.
why: The same seed and settings run the same world again, step for step.
try: Compare BIRTHS with STARVED: a world that grows breeds faster than it starves.
```

```card id=evo.hud.rift
title: Rift gate
what: The gate's damage out of twelve impacts, or RIFT OPEN once it broke.
why: It counts only separate pushes: one long push is one impact.
try: Watch when the count stalls and when it climbs.
```

```card id=evo.hud.tools
title: Stones and wedges
what: Stones gathered, wedges made, wedges placed, and placements that helped the gate.
why: Tool work is a bet of energy on the gate; HELPED is what paid off.
try: Compare MADE with HELPED over a few minutes.
```

```card id=evo.hud.camps
title: Camps
what: Camps, fires, huts, fields, carts, kilns, engines, metal, deliveries, mean diligence in %.
why: Every built thing comes from wood and stone the grazers carried home.
try: Watch FIRES: a camp without fire cannot climb further.
```

```card id=evo.hud.chronicle
title: Chronicle
what: The last five things the tribes did, newest on top, each with its simulated second.
why: The world's history as it happens; older entries fade, so the new one is easy to find.
try: Wait for a tribe to find a craft: discoveries stand out in the accent color.
```

```card id=evo.chronicle.camp_founded
title: Camp founded
what: A grazer with wood to carry settled a new camp for its tribe.
why: A camp is where wood and stone pile up, and where every later craft starts.
try: Watch the new camp's ground ring appear.
```

```card id=evo.chronicle.craft_found
title: Craft found
what: A tribe learned a new rung of the ladder, from fire up to the engine and mining.
why: Know-how passes on to the young, so one discovery lifts the whole tribe.
try: Look for the new icon in the tribe's row of the census.
```

```card id=evo.chronicle.fire_lit
title: Fire lit
what: A camp lit its fire from wood its grazers brought.
why: Without a burning fire a camp cannot climb the ladder.
try: Find the camp's flame on the meadow.
```

```card id=evo.chronicle.fire_out
title: Fire lost
what: A camp's fire burned its last wood and went out.
why: Fires need feeding; a lost fire stalls the camp until it burns again.
try: Watch the camp's wood pile before its fire goes out.
```

```card id=evo.chronicle.built
title: Built
what: A camp raised a hut, laid out a field, built a kiln, made an engine or opened a mine.
why: Each building is a craft put to use, paid in wood and stone.
try: Watch the camp grow around its fire.
```

```card id=evo.chronicle.camp_left
title: Camp left
what: A camp stood empty and was gone: no grazer of its tribe lives any more.
why: Camps live only as long as their tribe does.
try: Compare with the tribe's row in the census.
```

```card id=evo.hud.mines
title: Mines
what: Mines and stone mined; a tribe's pick icon in the census shows it knows mining.
why: Mining is the last rung of the ladder of crafts.
try: Watch the first mine open in the open world.
```

```card id=evo.hud.history
title: Population
what: The creatures over the last ten simulated minutes; hunters red at the foot of a bar.
why: Booms and crashes show here long before the numbers make them plain.
try: Raise UPS to see generations pass in the graph.
```

```card id=evo.hud.map
title: Map
what: The explored world, a dot per group in its largest tribe's color, and the view in mint.
why: The world has no edge and creatures wander off; the map shows where each group lives.
try: Click a dot to look there, or drag across the map.
```

```card id=evo.hud.next_group
title: Next group
what: Moves the camera to the next group of creatures, largest first, as G does.
why: Creatures within two sense reaches of each other form a group; jumps find every one.
try: Press G a few times and watch the groups shrink.
```

```card id=evo.hud.flows
title: Flows
what: Energy through the world in the last minute: light, plants, grazers, hunters, litter, heat.
why: Each level passes on only a share of what it took in.
try: Compare the bands of grazers and hunters.
```

```card id=evo.hud.frame_times
title: Frame times
what: How long each recent frame took, against the frame budget.
why: A world of many creatures at high UPS can take longer than a frame.
try: Raise UPS and watch the bars grow.
```

```card id=evo.hud.move_stick
title: Move stick
what: Pans the free camera the way you push it, as WASD does.
why: It shows on a touch screen from your first touch, and hides when you use a key or the mouse.
try: Follow a creature, then push the stick to let it go.
```

```card id=evo.hud.pause
title: Pause button
what: Pauses the world and resumes it, as Space does.
why: A paused world still takes the hand, so food and fire can be placed with care.
try: Pause, hold 1 and tap the ground, then resume and watch who comes.
```

```card id=evo.hud.help
title: Help
what: The ? button: explain mode and the tour.
why: Everything on screen has a card like this one.
try: Rest the pointer on a creature, a line of statistics or a button.
```

```card id=evo.hud.hints
title: Hints
what: One thing to try at a time, until it is done or closed.
why: A first look at Evo takes a few steps; the hints name them.
try: Close a hint with its x.
```

### The hand

The hand's toolbar is on the top row, right of `?`.

```card id=evo.hand.toolbar
title: Hand
what: The hand's tools: pick one with 1 or 2 or a click, use it with a right click.
why: The hand changes the world while you watch it, also when it is paused.
try: Pick FOOD and right-click the ground.
```

```card id=evo.hand.food
title: Food tool
what: A right click scatters twelve pieces of food within 2.5 units of the pointer.
why: Food where the creatures are not shows who finds it, and how fast.
try: Drop food far from everyone and watch who comes.
```

```card id=evo.hand.fire
title: Fire tool
what: A right click lights a cold hearth; dimmed in a world without camps.
why: The hand gives the first fuel; after that the camp burns its own wood.
try: In MEADOW WITH CAMPS, pick 2 and right-click a camp's hearth.
```

```card id=evo.hand.food_button
title: Food button
what: Picks FOOD, as 1 does; hold it and tap the ground to scatter food there.
why: A tap alone follows a creature; the held button makes the touch the hand's.
try: Hold it and tap far from everyone, then watch who finds the food.
```

```card id=evo.hand.fire_button
title: Fire button
what: Picks FIRE, as 2 does; hold it and tap a cold hearth to light it.
why: FIRE works only in a settling world; elsewhere the button does nothing.
try: In MEADOW WITH CAMPS, hold it and tap a camp's hearth.
```

```card id=evo.hand.feedback
title: Fire by hand
what: Whether the last FIRE click lit a hearth, or found none under the pointer.
why: Only a cold hearth of a camp can be lit.
try: Point at a camp's ring before you right-click.
```

### A creature up close

A click on a creature follows it: a ring marks it, its senses' reach and its goal are drawn around it, and its brain works in the panel at the right. Explain mode registers these drawings and the debug layers so that everything keeps its own card: the circles, which it counts as filled, and TERRAIN's outline of a rock, a rim just outside it, over the ground's areas (beyond the rift, the patches) and beneath the food, rocks and walls on them; the lines, and TERRAIN's outlines of walls and squares as their edges, over the ground and beneath the creatures' bodies. The hint "Click a creature to see its brain" goes at the first selection, the tour's included.

```card id=evo.object.selection
title: Selected creature
what: The ring around the creature you clicked: you follow it, and its brain shows at the right.
why: One creature at a time shows how a brain turns what it senses into a move.
try: Click empty ground to let it go, or another creature to switch.
```

```card id=evo.object.reach
title: Reach of its senses
what: A circle around the selected creature: how far its senses reach, in its own body radii.
why: Nothing beyond it counts: food, kin and hunters outside are not sensed.
try: Switch on SENSES in LAYERS to see this circle on every creature.
```

```card id=evo.object.goal
title: Its goal
what: A line from the selected creature to its goal: food for a grazer, prey for a hunter.
why: The GOAL rows of its brain are this line, seen from the creature itself.
try: Drop food beside it and watch the line jump.
```

```card id=evo.object.listener
title: Listener
what: A creature that heard the selected caller: a ring, a link to the caller, an arrow.
why: Nobody taught what a call means; what listeners do is what it means to them.
try: Watch whether the arrows turn toward the caller or away.
```

```card id=evo.object.name
title: Name
what: The name you gave the selected creature, drawn beside it while you follow it.
why: A name makes one creature easy to find again; it lasts for this run.
try: Name a creature, let it go, and find it again.
```

```card id=evo.brain.panel
title: Brain panel
what: The selected creature's brain at work: senses at the left, actions at the right.
why: Each decision runs this small network once: senses in, a move and a call out.
try: Pause and press SINGLE TICK to watch one decision at a time.
```

```card id=evo.brain.title
title: Brain title
what: BRAIN or HUNTER, the creature's id, its generation (GEN) and its energy (E).
why: Its generation counts the births back to its founder; energy is what it lives on.
try: Follow a creature for a while and watch E rise as it eats.
```

```card id=evo.brain.camera
title: Lock camera
what: LOCK CAMERA keeps the view on this creature; UNLOCK CAMERA lets you pan again.
why: At a high UPS a followed creature leaves the screen fast.
try: Lock it, then raise UPS in the debug menu.
```

```card id=evo.brain.heard_by
title: Heard by
what: How many creatures heard this one's call at their last decision.
why: Only the loudest call within reach is heard, so a call can go unheard.
try: Select a caller in a crowd, then one alone.
```

```card id=evo.brain.name
title: Name creature
what: NAME CREATURE gives the selected creature a name for this run.
why: The world waits while you type, so the creature does not walk off.
try: Click it, type a name and press Enter.
```

```card id=evo.brain.naming
title: Typing a name
what: The name being typed: Enter saves it, Escape cancels, and an empty name clears it.
why: Up to 24 letters, digits, spaces or hyphens.
try: Clear a name by saving it empty.
```

```card id=evo.brain.goal
title: GOAL senses
what: The goal's direction, forward (F) and left (L), and its nearness (N).
why: The goal is food for a grazer and prey for a hunter; all zero with none in reach.
try: Drop food ahead of it and watch GOAL F turn orange.
```

```card id=evo.brain.speed
title: SPEED sense
what: Its own speed as a share of its top speed.
why: With it, a brain can tell running from standing still.
try: Watch SPEED as the creature turns.
```

```card id=evo.brain.hunger
title: HUNGER sense
what: 0 with a full store of energy, 1 with an empty one.
why: A hungry brain may take risks that a fed one avoids.
try: Compare a creature that just ate with one that did not.
```

```card id=evo.brain.neighbors
title: NB senses
what: The nearest moving body in each of eight sectors, 0 ahead-left round to 7 ahead-right.
why: 1 is touching and 0 nobody near, so a creature can keep company or keep away.
try: Select one in a crowd and watch the NB rows light.
```

```card id=evo.brain.rocks
title: ROCK senses
what: The nearest fixed surface, a rock or a wall, in each of the eight sectors.
why: Without these rows a creature would walk into every wall.
try: Select one in the maze and watch ROCK light at a corner.
```

```card id=evo.brain.hunters
title: HUNT senses
what: The nearest hunter in each of the eight sectors; all zero in a world without hunters.
why: A grazer that reads these rows can flee before it is caught.
try: In a world with hunters, select a grazer near one.
```

```card id=evo.brain.hear
title: HEAR senses
what: The loudest call heard: its direction, forward (F) and left (L), and its loudness (N).
why: A tribe's brains give a call its meaning, or none.
try: Select a listener of a caller and watch its HEAR rows.
```

```card id=evo.brain.hidden
title: Hidden units
what: Twelve units between the senses and the actions, each a weighted mix of the senses.
why: In a mind a unit also remembers; a framed one fades slowly, over the decisions beside it.
try: Watch which units light when food comes into reach.
```

```card id=evo.brain.weights
title: Weights and colors
what: Lines are the heaviest weights. Orange is positive and blue negative, as on every square.
why: The lines show which senses drive which units, and which units drive the actions.
try: Follow a line from a lit sense to the action it pushes.
```

```card id=evo.brain.forward
title: FWD action
what: Orange pushes the creature forward; blue brakes it and backs it up.
why: With LEFT it is all of its movement: an acceleration in its own frame.
try: Watch FWD turn orange when food lies straight ahead.
```

```card id=evo.brain.left
title: LEFT action
what: Orange turns the creature to its left, blue to its right.
why: With FWD it is all of its movement: an acceleration in its own frame.
try: Drop food at its left and watch LEFT.
```

```card id=evo.brain.call
title: CALL action
what: How loud it calls: above zero it calls, and creatures within reach hear it.
why: Nobody taught a meaning: a call is worth what its listeners make of it.
try: Find a caller and see HEARD BY count its listeners.
```

```card id=evo.brain.attention
title: Attention
what: A mind's weight on each of the objects nearest it; the line in the world goes to the most.
why: A mind weighs what it senses, so a crowd does not drown the one thing that matters.
try: Watch the line jump from food to a hunter.
```

```card id=evo.brain.surprise
title: Surprise
what: TD: how much better (green) or worse (red) things went than the mind expected.
why: A mind learns within its life from this error, as in reward learning.
try: Watch the panel flash when the creature eats.
```

### The debug menu

```card id=evo.menu.panel
title: Debug menu
what: The panel of debug rows: time, speed, restart, zoom and layers.
why: These rows change how the world runs and what is drawn, never its seed.
try: Open LAYERS and switch one layer on at a time.
```

```card id=evo.menu.running
title: Running
what: Whether the world runs; off pauses it.
why: A pause stops the ticks, not the drawing: you can still zoom, select and use the hand.
try: Pause, then press SINGLE TICK a few times.
```

```card id=evo.menu.single_tick
title: Single tick
what: Runs one tick while paused.
why: A tick is one step of every rule: sense, decide, move, eat, breed.
try: Follow a creature and step it tick by tick.
```

```card id=evo.menu.ups
title: UPS
what: Ticks per second, up to a million.
why: At high UPS generations fly by; the world stays the same world.
try: Double it a few times and watch the population graph.
```

```card id=evo.menu.fps
title: FPS
what: The window's frame-rate limit: a number, VSYNC or UNCAPPED.
why: Frames only draw; the world's ticks keep their own rate.
try: Lower it and see the world run on at the same speed.
```

```card id=evo.menu.restart
title: Restart
what: Starts the world again on the next seed, or a stored world as it was stored.
why: Another seed shows whether what you saw was luck.
try: Restart and compare which tribe wins.
```

```card id=evo.menu.zoom
title: Zoom
what: The camera's zoom; the wheel zooms too.
why: Up close the bodies walk and swim; far out the tribes show as colors.
try: Zoom in on a creature until you see its legs.
```

```card id=evo.menu.layers
title: Layers
what: The debug drawings: velocity, senses, goals and terrain.
why: They show what the rules see, which the creatures' bodies do not.
try: Switch on SENSES and GOALS together.
```

```card id=evo.layer.velocity
title: Velocity
what: An arrow per creature along its velocity, full at its top speed.
why: How fast and which way each body goes.
try: Watch the arrows turn when food drops nearby.
```

```card id=evo.layer.senses
title: Senses
what: A circle per creature: how far it senses, in its own body radii.
why: A creature knows only what lies within this circle.
try: Find food just outside a creature's circle and watch it miss it.
```

```card id=evo.layer.goals
title: Goals
what: A line from each creature to its goal: food for a grazer, prey for a hunter.
why: The brain steers toward the goal; the line shows what it is drawn to.
try: Drop food and watch the lines swing to it.
```

```card id=evo.layer.terrain
title: Terrain
what: The outlines of walls and rocks, or of the open world's squares.
why: Bodies collide with these shapes, not with their drawing.
try: Switch it on in the maze.
```

```card id=evo.menu.overlays
title: Overlays
what: Colors over the ground: territory, food, fire light, kiln smoke, hearing and energy.
why: They show at a glance where things happen, which single bodies do not.
try: Switch on TERRITORY and FOOD together.
```

```card id=evo.overlay.legend
title: Overlays legend
what: A row per color the overlays draw; a row says when its overlay has nothing to draw here.
why: The colors come from the theme, so the legend is the key to them.
try: Click a row to hide its color, the title to fold the legend.
```

```card id=evo.overlay.territory
title: Territory
what: Where each tribe's grazers stood in the last minute, in the tribe's color, fading with time.
why: Tribes that share a meadow still keep to their own ground.
try: Watch where two tribes' colors meet.
```

```card id=evo.overlay.food
title: Food overlay
what: How much food lies in each square, brighter where more lies.
why: Food decides where creatures go and where tribes grow.
try: Drop food with the hand and watch the square light up, then empty.
```

```card id=evo.overlay.light
title: Fire light
what: The ground a burning fire lights.
why: In the light no hunter smells or catches a grazer.
try: Light a cold hearth with FIRE and see the light appear.
```

```card id=evo.overlay.smoke
title: Kiln smoke
what: The ground in the smoke of a working kiln.
why: No food grows in the smoke, except on a field.
try: Find a camp that smelts, and look for bare ground around it.
```

```card id=evo.overlay.hearing
title: Hearing
what: A line from each creature to the caller it heard at its last decision.
why: A call carries news, such as where food lies.
try: Follow a line to its caller and see whether the listener turns.
```

```card id=evo.overlay.energy
title: Energy
what: A dot on each creature, from the theme's danger color when empty to its on color when full.
why: Energy decides who breeds and who starves.
try: Watch a tribe's dots turn as food runs out.
```

### The settings panel

```card id=evo.settings.panel
title: Settings
what: The lab's settings: statistics, Debug Mode, frame times, calm mode, the controls and HABITATS.
why: The world waits while this panel is open.
try: Turn STATISTICS off and on.
```

```card id=evo.settings.settings_button
title: Settings button
what: Opens the settings panel; Ctrl does too.
why: Every lab has the same panel, with its own rows.
try: Open it and read the controls.
```

```card id=evo.settings.debug_button
title: Debug button
what: Opens the debug menu, in Debug Mode; Shift+Ctrl does too.
why: The debug menu runs time and shows the layers.
try: Open it and press SINGLE TICK while paused.
```

```card id=evo.settings.statistics
title: Statistics
what: Shows the statistics at the bottom left and the population graph at the bottom right.
why: The numbers tell what the eye misses: births, deaths, tribes.
try: Turn it on and watch the tribes' counts.
```

```card id=evo.settings.debug_mode
title: Debug mode
what: Shows DEBUG on the toolbar and draws the layers that are on.
why: The layers show the rules' view of the world.
try: Turn it on, then open DEBUG and LAYERS.
```

```card id=evo.settings.frame_times
title: Frame times
what: Shows the graph of recent frame times at the top right.
why: It tells whether the window keeps up with the world.
try: Turn it on and raise UPS.
```

```card id=evo.settings.calm_mode
title: Calm mode
what: The campfires burn steady and the brain panel's surprise frame holds still.
why: Flicker and flashes can cause discomfort or seizures; the creatures still move as before.
try: Turn it on and watch a camp's fire.
```

```card id=evo.settings.sim_controls
title: Controls
what: The keys and clicks of Evo: follow, pick and use the hand, pause, pan.
why: The hand and the camera are all a watcher needs.
try: Click a creature, then pan away with WASD.
```

```card id=evo.settings.debug_controls
title: Debug controls
what: The keys of the debug menu and the wheel's zoom.
why: Debug rows also take typed numbers.
try: Type a number into UPS.
```

```card id=evo.settings.habitats
title: Habitats
what: Back to the launcher's page of Evo's worlds, to start another.
why: Each world tests one thing; comparing them is the point of the habitats.
try: Start the maze after the meadow and compare who wins.
```

```card id=evo.settings.resume
title: Resume
what: Closes the panel; the world runs on.
why: The world waited while the panel was open.
try: Press it, or Escape.
```

```card id=evo.settings.exit
title: Exit
what: Leaves Evo for the launcher's list of labs.
why: The launcher remembers the tour and the hints for this run.
try: Come back and the hints you finished stay gone.
```

## Concepts

| Term | Meaning |
| --- | --- |
| Senses | The 32 numbers a creature perceives at a decision, without a unit and in its own frame (forward and left): the direction and nearness of its attractor, its speed, its hunger, the nearness of the nearest moving body, of the nearest fixed surface and of the nearest hunter in each of eight sectors around it, and the direction and loudness of the loudest call it hears ([brain.h](include/evo/brain.h)) |
| Attractor | The point a body is drawn to: the nearest food it smells for a grazer, the nearest grazer for a hunter, the next waypoint of its route for a teacher. That one sense means all three is what turns a lesson in walking a route into a skill in finding food, or prey |
| Role | Grazer or hunter, inherited like the tribe. A grazer eats food; a hunter catches grazers. Both have the same body and brain layout |
| Action | The acceleration a creature wants until its next decision, forward and to the left, each a share of its largest acceleration, and how loud it calls |
| Call | A signal without meaning of its own: a creature whose call output is above zero is heard by every creature within hearing range, and pays energy for it. What a call comes to mean is up to evolution |
| Brain, genome | A fixed network of 32 senses, 12 hidden units and 3 outputs; its weights are the genome, which a child inherits with mutations. A brain has a kind, the same for every brain of a world: a *reflex* brain (435 weights, the default) decides from what it senses now; a *mind* (`--brain-kind mind`, 919 genes) also remembers and attends ([issue 651](https://github.com/SMB-M87/Kinetra-Lab/issues/651)) |
| Mind | A brain of continuous-time recurrent units, after Beer's minimal cognition: each hidden unit holds a state that leaks toward its input by `y = (1 - a) * y + a * input`, `a = 1 / tau`, with a time constant `tau` of its own, from 1 to 64 decisions: its gene `g` gives `1 + 63 * min(g^2, 1)`, so a converted gene of 0 is exactly 1 and a few mutations make a slow unit. A slow unit keeps what was sensed after it is gone. Its input adds a weight on each unit's state of the decision before and four on the creature's temperament, as distances from the default, and nine on what it attends to. Its state lives on the creature (`MindState`), at rest at birth |
| Attention | A mind's choice of what to heed among the four objects nearest it: its food (its attractor), creatures of its tribe (kin), of another (strangers), hunters and burning fires, each as direction, nearness, closing speed and kind (`evo::objects`). A query from its senses and a key per object weigh each object by `(1 + squash(q . k))^2` over their sum; the weighted sum of the objects is nine more inputs of every unit. An empty slot weighs nothing, and with nothing near the attended value is zero |
| Reward | Learning in a mind's life from what turned out well, after dopamine (`--reward X`, step 3 of issue 651): a critic learns what the mind's state is worth, and the error of its expectation, the temporal-difference error, changes the output weights of the brain it decides with along a decaying trace of what it did. Food, a child and a fire's warmth reward it. Not inherited |
| Body, temperament, mutation | The genes beside the brain (`genes.h`): a body's size, elongation, hue and pattern, a temperament's boldness, curiosity, sociability and diligence, and a line's mutation chance and strength. Each starts at the value that gives the world as it was before it existed; the body's drift with `--body-drift`, boldness, curiosity and sociability with `--temperament-drift`, and the mutation factors with `--evolve-mutation` ([issue 650](https://github.com/SMB-M87/Kinetra-Lab/issues/650)) |
| Movement | How a creature carries out its two movement outputs, which mean the same under both kinds (`--movement`, [issue 652](https://github.com/SMB-M87/Kinetra-Lab/issues/652)): a *glider* pushes in its own frame up to a hard top speed and faces where it travels; a *body* thrusts along a heading of its own against drag and turns that heading within a turn rate, so it coasts and slows, slips in a turn, and a long one carves. A world that the program or the launcher founds moves as bodies from v0.3.0 (`evo::default_movement`, [issue 713](https://github.com/SMB-M87/Kinetra-Lab/issues/713)); a school's classes, its exams, `--tournament` and a stored world of gliders keep gliding |
| Ecology | Where food comes from (`--ecology`, [issue 653](https://github.com/SMB-M87/Kinetra-Lab/issues/653)): under *pieces* (the default) it appears from nothing; under *flow* a star lights a layer of plants that grow by light, soil grains and temperature, bear the pieces as fruit, and keep books of energy and grains that balance every tick |
| Size, elongation | A body's mass grows with the square of its size. It burns energy by Kleiber's law, mass^(3/4): more in all, less per unit of mass. It stores energy and pays for a child in proportion to its mass, lives mass^(1/4) times as long, and accelerates and runs mass^(1/4) times as slowly. Elongation speeds it up straight ahead and slows its turns, each by the fourth root of its length over its width. It touches, eats, hunts and senses with its own radius, size times the settings' (`BodyScale`, `genes.h`) |
| Lesson | One observed decision of a teacher: what a creature in its place would sense, and the acceleration the teacher then made over a tenth of a second |
| School | Gradient descent on lessons: a brain learns to answer a teacher's senses with the teacher's action |
| Founder, tribe | A brain a meadow starts with, and the number its line of descent carries, such as the school it went to; a founder also gives its line its role |
| Meadow | The starting world, 64 by 40 units on the default settings, with food that grows |
| Generation | Births between a founder and a creature |
| Hand, touched run | A right click uses the hand's selected tool: FOOD scatters food, FIRE lights a cold hearth. The tally counts both interventions as `scattered` and `hand_fires`. The statistics mark either as a touched run and name each tool, as `TOUCHED BY HAND: FOOD 12  FIRE 1` ([issue 576](https://github.com/SMB-M87/Kinetra-Lab/issues/576), [issue 628](https://github.com/SMB-M87/Kinetra-Lab/issues/628)) |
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
| [genes.h](include/evo/genes.h) | The genes beside the brain: `Body` and `Temperament`, a body's genes in the order the formats store them, and the drift of a child's body |
| [senses.h](include/evo/senses.h) | `sense()`: the senses of a body among neighbors and obstacles, the same function for a creature and for a teacher; the body frame and the sectors |
| [lessons.h](include/evo/lessons.h) | `Lesson`, `teach()` and `mean_error()`: the school |
| [ecology.h](include/evo/ecology.h) | `Ecology`, `FlowSettings`, `Ledger`, `Level`, `Flows` and `flows_between()`, `star_at()`, `PlantsState` and `Plants`: the star, the plant layer and its books under `--ecology flow` |
| [world.h](include/evo/world.h) | `WorldSettings`, `Role`, `Handicap`, `Patch`, `Creature`, `World`, `with_patches()` and `census()`: the meadow and its rules |
| [code.h](include/evo/code.h) | `encode()` and `decode()`: a creature as a code to share |
| [trials.h](include/evo/trials.h) | `duel_between()`, `fight()` and `forage()`: a duel of two codes and a foraging trial of one brain, the two measurements of the lab |
| [graduates.h](include/evo/graduates.h) | `Course`, `Graduate`, `graduate_of()`, `examine()`, `hold_class()` and a `SchoolRecord` with `write()` and `read_school()`: a class of a habitat's school, its graduate, the exam and the record. `stored_schools()` and `exam_totals()`: the schools of the release and what their exams came to. `graduate_founders()` and `open_world_seed`: what the world of the release starts from |
| [school_summaries.h](include/evo/school_summaries.h) | `school_summaries()`: the launcher's LEARN page, a report per school, the labs' with the measurements of the [findings](findings.md#school) and the habitats' counted from the stored schools |
| [crafting.h](include/evo/crafting.h) | A grazer's inventory, wedge destination and memory of its results at the two work sites |
| [observatory.h](include/evo/observatory.h) | `Observatory`: what happens in a run, written to a directory as lines of JSON (`--observe`) |
| [overlays.h](include/evo/overlays.h) | The debug menu's overlays as data ([issue 629](https://github.com/SMB-M87/Kinetra-Lab/issues/629)): grids of food, fire light and kiln smoke over a view (`kinetra::CellGrid`), the `Territory` of the last minute, heard calls and energy shares; the window only colors them from the theme |
| [clusters.h](include/evo/clusters.h) | `creature_clusters()` and `cluster_reach()`: the groups of the living, every creature within two sense reaches of another of a group, on Kinetra's `proximity_clusters()` ([issue 631](https://github.com/SMB-M87/Kinetra-Lab/issues/631)) |
| [crowd.h](include/evo/crowd.h) | `crowd_settings()` and `crowd_populations`: a world grown to a population at the lab's density, for the speed table |
| [settling.h](include/evo/settling.h) | `Material`, `Loose`, `Craft`, `ladder`, `Field`, `Camp` and `Event`: what a settling world is made of. Its rules are `World`'s, in [settling.cpp](src/settling.cpp) |
| [archive.h](include/evo/archive.h) | `Snapshot`, `write()` and `read()`: a generation kept as a text file, and its brains as founders |
| [open_world.h](include/evo/open_world.h) | `stored_open_world()` and `stored_open_world_text()`: the open world of the release as it was stored, compiled in from [worlds/open.world](worlds/open.world) |
| [random_state.cpp](src/random_state.cpp) | A random stream's state as the standard's text, written and read alike by libstdc++ and libc++ |
| [world_state.cpp](src/world_state.cpp) | `World::store()` and `World::restored()`: a world as a whole, written to a file and read back to go on |
| [school/demo_teacher.h](include/evo/school/demo_teacher.h) | `watch_demo()`: lessons from the steering agents of a Demo scenario, and `demo_scenarios()`, the eleven with agents |
| [school/curricula.h](include/evo/school/curricula.h) | `demo_curriculum()`, `dotio_curriculum()` and `i4sim_curriculum()`: a subject per scenario, difficulty, showcase and floor of each lab, each of weight one, watched as the lab's own scene or in cells of its matrix of variations (`demo_cells()`, `dotio_cells()`, `i4sim_cells()`, `--school-cells`) |
| [school/founders.h](include/evo/school/founders.h) | `grazer_founders()`, `hunter_founder()` and `founders()`: the founders of a run from its seed and its schools, for `kinetra_evo` and for the launcher's row |
| [school/school_run.h](include/evo/school/school_run.h) | `SchoolRun`: the founders' schools on a thread of their own, with the pupils graduated so far, so the launcher draws the wait; the founders are the job's, whatever the thread's pace. `Start::on_wait`, the default on WebAssembly without threads, runs the job inside the first `wait()` instead (tests: `school_run_tests.cpp`) |
| [school/habitat_school.h](include/evo/school/habitat_school.h) | `hold_school()`: the classes of a habitat's school, each founded by its seed's pupils of the labs' schools |
| [application.h](include/evo/application.h) | `Application`: a meadow in a session, founded or restored, headless: its clock and speed, the camera's fit, pan and zoom, the selected creature, the history and the debug menu's rows |
| [presentation/session.h](include/evo/presentation/session.h) | `create_session()`: the session with Lab's settings panel and debug menu |
| [presentation/presentation.h](include/evo/presentation/presentation.h) | `render()`: the meadow, the statistics, the population graph, the open world's map (`map_layout()`, `map_content()`, `press_map()` in `src/presentation/map.cpp`) and a selected creature's brain |
| [presentation/recording.h](include/evo/presentation/recording.h) | `record()`: films a session, frame by frame as the window draws it |
| [film/gif.h](include/evo/film/gif.h) | `GifWriter` and `shrunk()`: an animated GIF from frames of pixels; it depends on nothing, not even Kinetra |
| [school/dotio_teacher.h](include/evo/school/dotio_teacher.h) | `watch_dotio()`: lessons from the enemies of a Dotio game, and the tribes' numbers |
| [school/i4sim_teacher.h](include/evo/school/i4sim_teacher.h) | `watch_i4sim()`: lessons from shuttling movers on a factory floor |
| [main.cpp](src/main.cpp) | The program: the window, a film, or a run without a window |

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

The sections below start with three overviews for a developer new to Evo: the layers of a world, the life of one creature, and where each rule lives in the code. Then they follow a run from school to the world, and the options one by one. What each option turned out to be worth is on the [findings](findings.md) page; why it works this way is on the [decisions](decisions.md) page. The explain cards of [On screen](#on-screen) are the player's view of the same rules: each world's card is its law, each object's card the rule it follows, so a rule that changes here changes its card too.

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

- **Terrain** is made once, in `World`'s constructor: the habitat ([world.h](include/evo/world.h), `Habitat`) chooses the maze's walls (`maze_layout`), the rift's gate (`open_rift()` breaks it) or the open world's `OpenTerrain`, which reveals squares as creatures and the camera come near. Rocks and walls become `obstacles_` for sensing and movement.
- **Food** is pieces (`food_`), placed by `grow_food()` from nothing, in `patches_` with `--patches`, or borne as fruit by `Plants` under `--ecology flow` ([ecology.h](include/evo/ecology.h)).
- **Creatures** are `Creature`s, kept oldest first. Each holds its born `brain` (what a child inherits), its `learned` brain (what it decides with), a `MindState` for a mind, the genes beside the brain (`Body`, `Temperament`, `Mutation`), its tribe, role and handicap, its energy and age, and in a settling world what it carries and its `know_how`.
- **Settling** adds loose `materials_` and the `camps_` of the tribes ([settling.h](include/evo/settling.h)), each with what its crafts built.
- **Records**: the `chronicle_` of a settling world, the `Tally` of births, deaths and interventions that `census()` reads, and the `Ledger` of energy and grains under flow.
- **Above the world**: the `Application` ([application.h](include/evo/application.h)) runs a world founded or restored, at its speed, with the camera and the hand, and has no window; the session and the presentation ([presentation/](include/evo/presentation/presentation.h)) draw it and pick each thing's explain card. Which world the launcher started is a `Configuration` ([configuration.h](include/evo/configuration.h)), read back from the settings by `configuration_of()`, and its card is that world's law.

### The life of a creature

```mermaid
stateDiagram-v2
    [*] --> Living: founder, rescue or child
    Living --> Deciding: every sixth tick
    Deciding --> Living: senses, brain, an Action
    Living --> Living: a tick: move, eat or hunt, pay energy
    Living --> Breeding: energy at 4 x mass
    Breeding --> Living: pays 2 x mass for a mutated child
    Living --> [*]: caught, starved or aged
```

*Takeaway:* a creature decides every sixth tick and acts every tick; energy is all that counts, a child is paid for out of it, and running out is death.

One creature, from birth to death, with the function that does each step:

1. **Born.** A *founder* is made from a `Founder` by `World::make_founder_creature()`: one of the labs' pupils (`grazer_founders()`, `hunter_founder()` in [school/founders.h](include/evo/school/founders.h)), a graduate (`graduate_founders()`), a code or a stored generation. A *rescue* is a founder again, mutated, which `rescue()` lets walk in when fewer than six grazers (two hunters) live. A *child* is made in `breed_and_die()`: its parent's born brain through `Brain::mutated()`, its body, temperament and diligence its parent's, each drifted by a small step, its tribe, role and handicap its parent's, and its parent's know-how taught. Under flow it also needs its grains.
2. **Decides.** Every sixth tick (`decision_ticks`), `World::decide()` first gives each grazer of a settling world its turn at camp work (`settle()`, step 7), then for every creature `senses_near()` fills its 32 `Senses` (the same `sense()` a teacher's lesson uses, [senses.h](include/evo/senses.h)), with its attractor from `attractor_near()`, and `Brain::decide()` on its learned brain answers with an `Action`. A mute line's call is set to zero. Imitation and reward then change the learned brain (`imitate()` with `Brain::learn()`, and `Brain::reinforce()`); under `--experience` a creature may try a move beside its brain's, and learns it with `Brain::learn()` in `World::tick()` if that move reaches a meal. The born brain never changes.
3. **A tick.** Every tick, `World::tick()` moves it as decided (`move()`: a glider, or `move_body()` for a body; `travel()` stops it at rocks and walls), then a grazer `eat()`s the food it touches and a hunter `hunt()`s: a grazer it touches is caught, and `take_share()` gives the hunter its gain.
4. **Pays.** Its energy is paid in `World::tick()`, right after eating: resting costs `rest_cost` times its Kleiber factor (`scale_of()` in [genes.h](include/evo/genes.h)), half that in a fire's light (`lit()`); moving costs `speed_cost` times the Kleiber factor times the square of its share of its top speed; calling costs `call_cost` times its call. All three times the tick's length. Its age grows by the tick.
5. **Calls.** A call above zero is heard by every creature within range at its next decision, as the loudest call's direction and loudness in `senses_near()`. It means nothing but what evolution makes of it.
6. **Breeds.** Once all have moved, `part()` pushes overlapping bodies apart (unless `--no-bodies`), and then `breed_and_die()` lets every creature that holds `breed_energy` (4) times its mass have a child, while the population is under its limit: the parent pays `birth_energy` (2) times its mass, which is the child's energy.
7. **Settles** (with `--settle`, grazers only). At its decision `settle()` first teaches it, in the light of a fire of its tribe, fire and every craft that camp has made (`Camp::shows`). Then, if its diligence lets it work (`can_settle()`), it picks up a material its tribe wants, founds a camp where it stands when its hands are full and no camp of its tribe is within its home range (`camp_fits()`, `home_range()`), sows its camp's field, takes or leaves a cart, and delivers. A delivery is one piece of work for the camp: the fire first (`tend_fire()`), then what the camp wants (`use_camp()`). Where it walks between decisions is chosen by `settle_target()`: the fire or a hut when a hunter shows, a cart, the field, a piece or a camp.
8. **Dies.** A grazer caught in a tick does nothing more in it and leaves first; then `breed_and_die()` removes those at zero energy (starved) and those past `lifespan` (90 s) times their body's lifetime factor (aged). `record_death()` tells the observatory, `drop_carried()` leaves its load where it died, and under flow its body goes to the litter (`Plants::book_death()`). What it knew dies with it unless a child or a fire passed it on.

### Where each rule lives

A name without a class or a free function's file is a member of `World`; the files are under [src/](src).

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

**Curricula.** A school's lessons come in subjects (`Subject`, `Curriculum` in [lessons.h](include/evo/lessons.h)), one per course: a Demo scenario, a Dotio difficulty, an i4sim showcase or floor. `teach()` of a curriculum first draws a subject by its weight and then one of its lessons, so a course counts by its weight and not by its number of lessons: the crowded swarm does not drown the doorway, nor a factory floor the two-mover showcases. Every subject weighs one today ([decision](decisions.md)). Demo's curriculum is each of its eleven scenarios with agents (gravity has none), Dotio's a game at each difficulty, i4sim's each of its six showcases and five floors.

**The matrix of variations** (`--school-cells N`, off by default). With more than one cell, a subject is watched in `N` cells: the lab's own scene on the run's seed, and variations drawn per seed from a stream apart from the pupil's (so the pupil starts where it did). A variation draws a seed of the lab's and, per axis, a factor of 0.75, 1 or 1.25: Demo's top speed, separation weight and avoidance horizon (`tuning().motion`), and in the terrain sandbox 0, 24 or 48 agents to start with; Dotio's movement and its limit of enemies awake; i4sim's top speed (`configure_motion()`). Only what the labs' public headers expose varies; Demo's authored scenes keep their own agents. The cells of a subject pool into it at its one weight, so a scenario still counts once, and each cell is watched for half the time of the scene alone. One cell, the default, is the lab's own scene alone: about 110,000 lessons, recorded at the start in about 5.7 s of a Release build (1.7 s for the five showcases of v0.2.0); three cells give about 149,000 in about 7.8 s. The matrix stays off until the version's measurements show that it helps ([decision](decisions.md)).


**Debug layers as a second target** (`--school-debug-layers`, off by default; [issue 633](https://github.com/SMB-M87/Kinetra-Lab/issues/633)). With the option, Demo's and i4sim's teachers record their lab's debug layer AIDS (`record_aids()`, which only observes) and give each lesson its encounter (`Lesson::encounter`): the slot of the object that is the neighbor the agent's or mover's steering answered in the last tick, when that neighbor is among the lesson's objects (`school/encounter.h` matches it by the direction and nearness `sense()` gives it). A mind's school then adds to each step the attended value's squared distance to that object's nine numbers, times 0.5 (`encounter_weight`, `Schooling::attention_weight`, `Brain::AttentionTarget`). That distance depends on the attention weights alone, so only the query and the keys learn from it: the pupil learns to heed what its teacher steered around. Dotio shows no encounter, a reflex brain has no attention, and a lesson without an encounter teaches as before; without the option every lesson, pupil and fingerprint is as it was. Measured with minds, it taught the attention but lost duels for Demo, so it stays off until the version's measurements show that it helps ([decision](decisions.md)).

**Flocks** (`--school-boids`, off by default; [issue 633](https://github.com/SMB-M87/Kinetra-Lab/issues/633)). `watch_boids()` ([school/boids_teacher.h](include/evo/school/boids_teacher.h)) is a teacher of its own, not a lab: Reynolds' boids, three flocks of 16 in a walled arena of 60 by 60 units, each flock starting bunched up in a place and heading drawn from the seed. Every tick, sixty a second, a boid steers by Kinetra's flocking rules, separation, alignment and cohesion over the boids within 5 units (`kinetra::flock_forces()`), and turns back from the walls (`kinetra::contain()`); its lessons are taken as the other teachers take theirs, ten a second, with the other boids as kin, the walls as obstacles and no attractor. With the option, Demo's curriculum gains a last subject, "boids", of weight one: thirty seconds of flocks on the run's seed. Without it every subject and pupil is as it was. It stays off until the version's measurements show that it helps ([decision](decisions.md)).

**The school at Dotio.** `watch_dotio()` watches the enemies of a game at the course's difficulty in which the player stands still, in the same way. Dotio's coordinates, in pixels with Y down the screen, are mirrored, so left stays left; an enemy's top speed and largest velocity change are those of its AI state. Its attractor is the next waypoint of its route, the player while it sees it, and nothing while it wanders, which is most of the time: of 8,842 lessons in two minutes on medium about a tenth has an attractor. Its obstacles are the wall cells around it; crates are not sensed.

**The school at i4sim.** `watch_i4sim()` runs a bundled blueprint as its session does: a showcase with its scenario (shuttling movers; corridor recovery, which cannot drive back, is built again once its movers stand, by i4sim's `RestartTimer`), a factory floor with its workload. The next waypoint is the attractor. The school mirrors i4sim's Y-down axes and expresses the observed velocity change as a share of the mover's acceleration limit. The factory's border boxes become obstacles, and nearby movers become neighbors. A mover waiting with an active goal can teach a zero action. A test teaches the three passing showcases alone and checks imitation on the H-shaped hall, which they do not show.

**Tribes.** Each school gives one founder whose descendants form a tribe. Demo is tribe 0 (orange), Dotio is tribe 1 (sky blue), and i4sim is tribe 2 (bluish green). By default a run starts with 16 creatures per school. Select a single school to watch its tribe on its own.

*Measured:* a pupil forages far better than the random brain it started as, and the schools differ in what they teach ([findings](findings.md#school)).

### A tick in the world

**Meadow.** Every sixth tick a creature senses and its brain decides; every tick it accelerates as decided, moves, is stopped by rocks and walls, eats the food it touches, and pays energy for living and, with the square of its speed, for moving. At four units of energy it has a child, which costs two and which carries its genome with each gene changed with a chance of 8 %. It dies at zero energy or at 90 seconds of age. Food grows at a fixed rate, so the meadow feeds a limited number, and whoever finds food sooner has the children. Creatures have bodies: once all have moved, two that overlap are pushed apart along the line between them, each by half, and lose the speed with which they ran into each other. Up to four passes a tick repeat this for those that touched, until no pair overlaps by more than a thousandth of a unit ([issue 626](https://github.com/SMB-M87/Kinetra-Lab/issues/626)). A push is a move like any other, so rocks and walls stop it. A caught grazer has no body. `--no-bodies` lets creatures pass through each other, as before 2026-12-09.

A creature's senses are 32 numbers in its own frame (see [Concepts](#concepts)); its brain answers with three outputs: an acceleration forward, one to the left and a call. Every unit squashes its sum with `x / (1 + |x|)`. It needs no function of the C library, so a brain decides the same on Linux and Windows bit for bit, which a `tanh` would not ([Windows tests](../../docs/windows.md#tests)).

**Looking things up by place.** At each decision the world indexes the creatures, the food and the rocks and walls by place, and a creature looks for its neighbors, its attractor, its model to imitate and the obstacles it senses only among those near it; at each tick, the food a creature may eat, the rocks that may stop it and the grazers a hunter may catch are found the same way. Every lookup visits what it finds in the order of the creatures and the food, as a pass over all of them does, so a world is the same with the index as it was without it, bit for bit. A tick then costs about as much more as there are more creatures, not the square of it: `kinetra_evo --speed-table` [measures](findings.md#speed) it.

The points (creatures and food) are indexed by Kinetra's `PointIndex` ([point_index.h](../../external/Kinetra/include/kinetra/simulation/point_index.h)), which returns what its `SpatialGrid` returns for boxes of zero size, in the same order, for less; the rocks and walls stay in a `SpatialGrid`. Two lookups that every creature makes are listed for all creatures at once instead ([#649](https://github.com/SMB-M87/Kinetra-Lab/issues/649)): the creatures each one senses, at each decision, and the creatures that may touch each one, at each tick, for `part()`. A list holds a superset of what the lookup would find, in index order, and the same test the lookup makes picks from it, so the result is the same; when the pushes of `part()` carry a creature too far for its list, it looks up as before.

### Movement: bodies

**A body with momentum.** With `--movement body` ([issue 652](https://github.com/SMB-M87/Kinetra-Lab/issues/652)) a creature no longer glides: it has a heading of its own, its facing, and Kinetra's `step_heading_body()` ([heading_body.h](../../external/Kinetra/include/kinetra/simulation/heading_body.h)) moves it each tick. Its brain's two outputs keep their meaning, an acceleration in its own frame as shares of its largest push `P` (the glider's push forward, `max_acceleration` scaled by `BodyScale`): forward is a thrust `forward * P` along the heading, and left asks for a centripetal acceleration `left * P`, a turn of `left * P / speed`. Drag ends full thrust at the glider's top speed `V`: forward drag `k = P / V` (3 per second for every body today), sideways `k` times the elongation, a keel, so a long body slips less in a turn. Its turn follows the asked one with a time constant of 0.1 s times size times elongation, and is at most 6 rad/s over its elongation at rest, half that at its top speed. Below the speed `P / rate at rest` (2 units per second for the round body) a body turns at `left` times its rate at rest instead, so it turns on the spot as far as it is asked, and a still one with no ask stays still. So a body coasts and slows, a fast one curves wide, a long one swings round slowly and carves, a small one darts. Senses still read the facing; the schools' teachers keep facing their velocity, which is the heading of a body that does not slip, so their lessons keep their frame. Only `+ - * /` and square roots: a world of bodies is the same on every compiler.

### Ecology: a star and plants

With `--ecology flow` ([issue 653](https://github.com/SMB-M87/Kinetra-Lab/issues/653), [decisions](decisions.md)) food no longer appears from nothing. A star gives light over a day of 240 simulated seconds: `max(0, sin)` of the day's phase, dark for the second half; the temperature follows it around 293 K, ±6 K, an eighth of a day later, and scales every rate by Arrhenius' law `exp(6000 K (1/293 - 1/T))`, about twice per 10 K. These are one `kinetra::sin` for each and one `kinetra::exp` a tick for the whole world.

The plants are a layer of square cells of 2 units over the walls (`Plants`, a block of `kinetra::CellGrid`s, one per compartment, `PlantBlock`): plants and litter in quanta of 2^-16 units, and whole grains of nutrient in the plants, the soil and the litter. A cell under a rock or a wall is not ground: what spreads there dies into its litter. Each tick updates one slice of the cells, as many slices as a second has ticks (`ticks_per_second()`, refused unless whole), so each cell lives through one second at a time:

- the litter decays into heat and its grains into the soil, rounded up so it ends;
- the plants grow `0.14 P (1 - P/20) min(light, soil / (soil + 8))` units (logistic, and Liebig: the scarcer of light and nutrient limits), at most what the soil's grains make; they burn 0.4% into heat and 0.2% die into the litter; they keep 4 grains a unit, from the soil as they grow and into the litter as they shrink;
- a cell with plants and room bears a piece of fruit, of today's radius and energy, with chance `0.035 P/20`, at a free point drawn from the plants' own stream; at most one lies on a cell;
- then `kinetra::spread()` moves a sixteenth of the slice's plants and their grains to the four neighbors, exactly.

Every cell of ground also weathers 0.01 grains a second from rock; a bare cell (plants below 2 units) loses 2% of its soil a second, rounded up, to "lost".

The food is the fruit, so smell, the attractor, a mind's attention and `eat()` keep their meaning, and no sense, lesson or gene changes. A creature that eats a piece takes its energy and keeps its grains up to what its body holds (12 grains per unit of mass); the rest drops as dung into the soil of the piece's cell. A birth needs grains as well as energy: the parent must hold the child's 8 grains per unit of mass and gives them to it, and waits until it does; founders and rescues bring theirs from outside. A hunter takes a quarter (`catch_share`) of a caught grazer's own energy and grains, up to its limits; a death, caught or not, puts what the body still holds into the litter of its cell, energy in whole quanta and every grain, where it decays back into the soil, so the green comes back stronger where many died. The hand's food stays an import. `Ledger` books every change where it happens: the start, light taken, imports (the hand's food), plants, fruit, litter, heat, what was eaten and what dead bodies returned, in exact integers; the creatures' float energy as the difference of the two floats in double, with what a receiver did not take, metabolism and less than a quantum of a death booked to heat, and founders and rescues booked as imports; the grains exactly, the living's among them. Nothing sums the grid in a tick; `Plants::audited()` does, for the tests. At the defaults the meadow bears about 13 units of fruit a second over a day, against the 14 that appear under pieces, and feeds about as many creatures (see the pull request of step 1). Patches are refused under flow. The window shows the cells, paler where the soil is poor and greener with plants, and dims the floor to 45% at night.

Settling and the open world under flow (#653 step 2b): sowing puts the sower's `sow_cost` into the plants of its field's cells (`sown`), a seed ripens into those plants instead of a piece, and a field that holds seeds grows twice as fast, four times with a running engine; mining's work goes to heat. A working kiln's smoke stops fruit in its reach except on a field, takes 2 soil grains a second from each cell there and kills 3% of its plants a second into the litter, so the ground under a busy camp pales and its plants thin. The open world holds one block of 16 by 16 cells per revealed square, made as the square is revealed and booked as `explored`; plants spread within a block. A square sleeps while no creature sees into it (checked at the first tick of each second): it is not updated, and the fruit lying on it goes back into its plants, up to their capacity, the rest into the litter, its grains into the soil; it wakes as it stood. Each of the open world's blocks takes its second whole at a tick of its own. The open world's plants bear at most 19 pieces a second in all (`open_fruit_budget`, scaled with the population by `crowd_settings()`), as pieces grows 14: each second the bearing chance is scaled by the budget over the chances of the second before. The removal of far food does not run under flow, and the window draws the open world's plants in its view.

Seen, measured and stored (#653 step 3): the ledger also keeps what the plants burnt (`respired`) and what of the plants and fruit died into the litter (`died`), and per level, grazers and hunters, what its creatures took in from fruit or a catch (`intake`), burnt into heat and passed to the litter when they died; the totals stay as they were, so the books hold as before. `flows_between()` turns two ledgers into the `Flows` between them, with the trophic efficiency of each level: what the grazers took in over the light the plants took, and what the hunters took in over what the grazers took in, none at night when the plants took no light. The observatory writes them once a simulated minute to `ledger.jsonl` ([observed runs](reference.md#observed-runs)), and `tools/evo_observe` sums them per seed. A world of flow is stored as version 8 with its blocks, cells, ledger, budget and plants' stream ([stored worlds](reference.md#stored-worlds)), and goes on tick for tick. With the statistics on, the window shows the flows of the last whole minute in a panel at the bottom left, above the statistics' lines: light, plants, grazers and hunters as boxes with bands between them as tall as the energy that passed, the litter and the heat below, and each level's efficiency ([what the window draws](reference.md#what-the-window-draws)). On seed 1 of the release's world under flow (graduates, open, settling, Demo's hunters), ten minutes take 1.53 million units of light, the grazers 8,250 and the hunters 65: 0.54% and 0.79%; eight seeds wait for [#644](https://github.com/SMB-M87/Kinetra-Lab/issues/644).

### Hunters

**Hunters and prey.** A run with `--hunters SCHOOL` adds eight hunters, the mutated copies of one more pupil of that school. A hunter's attractor is the nearest grazer it smells, so a pupil that learned to walk to its waypoint walks to its prey. A hunter that touches a grazer catches it: the grazer dies and the hunter gains 0.6 units of energy, under a third of what a child costs. It eats no food, and breeds, ages and starves by the same rules as a grazer. Every creature senses hunters apart from other bodies, in eight sectors of their own. Teachers never meet a hunter, so a pupil starts with no answer to them. Fleeing, if it comes, comes from evolution.

*Measured:* every school's pupil makes a better hunter than a random brain, and a catch worth 0.6 units keeps both populations alive ([findings](findings.md#hunters)).

### Calls

**Calls.** The third output of every brain is a call. Above zero, a creature calls at that loudness. Every creature within 24 body radii hears the loudest call as a direction and a loudness. The loudness is the call times the caller's nearness within that range. Calling costs 0.03 units of energy a second at full loudness, half of what living costs. School does not teach the call because no teacher calls. A pupil's call weights therefore stay random, and evolution decides what they become. Hunters hear calls too. Each creature records who supplied the hearing input at its last decision for the call display. A restored creature records its source again at its next decision.

**What a call is worth: deaf and mute lines.** `--handicap deaf` takes the hearing from a line and `--handicap mute` its voice, without changing a gene: in a duel from the second creature's line, tribe 1, and in any other run from every creature.

*Measured:* calling does not die out, and brains that evolve among callers come to lean on what they hear, but a line that never heard does as well ([findings](findings.md#calls), [deaf and mute lines](findings.md#deaf-and-mute-lines)).

### Habitats

**The maze.** Each school can start in any habitat. In the maze, creatures sense the walls and can slide along them. Food and new arrivals are placed on open floor. The habitat is selected when a run starts, including when a stored generation is loaded. With the same school selection and seed, the habitats start with the same brains. Starting positions can differ because terrain affects placement.

**The rift.** Twelve separate impacts break the purple gate on the east wall. A creature that keeps pushing counts once until it backs away a body radius. Opening the gate adds a purple biome with a food cache and leaves a passage through the old wall. Creatures cross it in either direction and the overview camera fits the enlarged floor. The headless census reports the opening tick. With the Demo school, seed 7 and experience enabled, the gate opened after about 52 simulated seconds.

**Stone tools.** With `--tools`, grazers with enough energy look for loose stones. Two stones make a wedge that the grazer carries to one of the two amber work sites. At the gate, a wedge does the damage of three impacts and is spent. At the solid wall, the grazer retrieves it and chooses where to try again. A grazer that gets hungry looks for food and keeps its materials. Tool work ends once the rift opens. The window and the headless summary report gathered stones, crafted wedges, placement attempts and placements that helped open the gate.

With `--experience`, a grazer increases a site's value when a placement advances the gate and decreases it after a failed placement. Both sites start with equal value, and the grazer occasionally explores even after it forms a preference. The neural network steers to the selected target as it does when foraging. The site memory belongs to the individual, and each newborn starts with empty hands and fresh memory.

**Open world.** The launcher’s OPEN WORLD habitat is the world of the release: the stored open world ([below](#habitat-schools-and-the-world-of-the-release)), which goes on from the tick it was stored at, with its camps and fires where they stood. RESTART in the debug menu goes back to it as it was stored. The camera reveals seeded terrain in squares as you pan, even while paused. Creatures also reveal terrain as they travel, with food and building materials spawning near the population: once the food is at its limit, a piece that lies more than two squares from every creature is moved to where the creatures are, but never a piece the hand scattered ([issue 627](https://github.com/SMB-M87/Kinetra-Lab/issues/627)). Returning to a place reveals the same rocks and ground. The starting meadow’s dimensions set the initial camera fit.

**Food in patches.** With `--patches`, food grows only inside three round patches of radius 3, a piece for each in turn, at the meadow's usual rate and up to its usual limit. A patch that has grown 160 pieces, which takes about half a minute, wilts: what it grew stays until it is eaten, and the patch sprouts again at a random free point, clear of rocks and walls. The patches start a third of a life apart, so one wilts about every eleven seconds. The same option shortens the sense of smell to the reach of sight, 6 units, for a hunter's prey as for food, and lengthens hearing to 40 units, most of the meadow: a creature that has lost its patch hears others long before it smells food. That makes a world in which a call could carry news. It works in every habitat; in the rift, the food cache beyond the gate is scattered as before.

*Measured:* patches feed more creatures with the same food, but crash now and then ([findings](findings.md#food-in-patches)); tools: [findings](findings.md#stone-tools).

### Learning within a lifetime

**Imitation within a lifetime.** With `--imitation`, a creature learns during its life. At each decision it takes one step of gradient descent (rate 0.03) toward its most energetic neighbor of the same role within sight, if that neighbor holds more energy than it does. The step uses what the neighbor sensed and did, as school uses a teacher's lesson. A creature then decides with its learned brain. What it learns is not inherited: a child gets its parent's brain as born, mutated. This keeps evolution and learning apart, so their effects can be measured separately. A stored generation and a creature code also keep the brain as born.

**Learning from experience.** With `--experience`, a creature tries a slight variation on its own movement in roughly one in four decisions, or as often as its curiosity says. If it eats or catches prey while trying that move, it takes one step toward repeating it in similar circumstances. The lesson updates its learned brain, and its children inherit the birth genome. This option can run alongside `--imitation`.

*Measured:* imitation helps beginners and not experts ([findings](findings.md#imitation-within-a-lifetime)).

### Memory: minds

**A brain that remembers.** With `--brain-kind mind` every brain of the world is a mind ([issue 651](https://github.com/SMB-M87/Kinetra-Lab/issues/651)): its hidden units are leaky, so a decision no longer jumps with every change of what is sensed, and a slow unit keeps heading for food that went out of sight. A reflex brain converts to the mind that decides exactly as it does (`Brain::as()`): every time constant 1 and every temperament and recurrent weight zero. A mind's sums add the reflex brain's terms in its order first and its own terms after, and its step `(1 - a) * y + a * input` gives the input exactly at `a = 1`, so these zeros change no bit. Every founder of a world of minds is such a conversion: the stored graduates, the labs' pupils, an `EVO1-` code, a stored generation of reflex brains, and the random brains of `--unschooled`. So the schools stay as they are: teaching a converted mind is exactly teaching the reflex brain it came from. Evolution alone grows the time constants and the recurrent weights, from the first mutation on. Learning in a life (`--imitation`, `--experience`) takes one step of gradient descent from the state the creature holds, as a constant, on the sense, temperament and output weights. `--load-world` and `--open-world` with `--brain-kind mind` convert the stored world's brains the same way, at rest; a stored world of minds stays one. A mind can only found a world of minds; a code or a generation of minds chooses it without the option, and a duel of a mind against a reflex code is one of minds. The brain panel shows each unit's state, a small square beside it with what it leaks toward, and a slow unit (two decisions or more) framed with its time constant.

**A brain that attends.** A mind also chooses what to heed (step 2 of issue 651). `sense()` fills four object slots with the nearest of what it walks anyway: the attractor as food, the creatures it senses as kin, strangers or hunters, and the camps' burning fires; a teacher's scene fills them the same way, so the school sees what a creature will. A query from the senses and a key per object weigh the objects, positive and summing to one, without an exponential, and their weighted sum is nine more inputs of every hidden unit, added after the older terms, so a converted mind (its attention weights zero) still decides bit for bit as its reflex brain. In a world of minds the labs' schools teach minds, their attention included; the stored graduates convert with their attention zero until the schools are held anew (step 4). Learning in a life leaves the attention alone. The brain panel draws a line from a selected mind to the object it heeds most, wider the more it heeds it, and lists the four slots with their weights below the panel. A code, generation or world of minds from before attention reads with its attention zero.

**A brain that is rewarded.** With `--reward X` (step 3 of issue 651, a world of minds only) a mind also learns from what turned out well. Between two decisions it collects reward: 1 for a piece of food eaten (a hunter: a grazer caught), 1 for a child born and 0.1 per second in the light of a burning fire. At each decision a critic, a weight per hidden unit and a bias, values the state as `V = c . squash(y) + c0`, and the temporal-difference error `delta = r + 0.9 * V - V_prev` says whether the step went better or worse than expected. Each output weight of the learned brain moves by `X * delta` times its eligibility trace, which decays by 0.8 per decision and adds what the creature did times the unit's value (Hebbian: what was done is done more after a good surprise); the critic moves by `X * delta * squash(y_prev)`. The born brain stays as it is, so a child starts from its parent's born brain with a critic of zero. The brain panel flashes the error around the panel: green when better than expected, red when worse. Without the option the world is exactly the world without it, and its files are written as before; a stored world keeps each mind's critic and traces.

### Settling: camps, fire and the crafts

```mermaid
flowchart LR
    Fire --> Building[Building: huts] --> Farming[Farming: fields] --> Wheel[The wheel: carts] --> Smelting[Smelting: kilns, metal] --> Engine[The engine] --> Mining
```

*Takeaway:* a creature can only try the craft after the last it knows, so a tribe climbs the ladder in order, and `--crafts N` ends it after N steps.

**Settling: camps, wood, stone and fire.** With `--settle`, loose pieces appear at random free points, three every two seconds: two of wood and then one of stone, and no more of a kind than 24 lying loose. A grazer works while it holds enough energy, which its diligence sets (below); for a founder that is 1.3 units. It walks to a piece it sees, which is as far as its neighbor senses reach, 6 units, and picks it up, if the camps of its tribe have room for more of that kind than its grazers already carry. A camp has room for wood until its pile holds twelve pieces, and for the stones of its hearth and of its next hut. With two pieces, or with one and no other wanted piece in sight, a grazer carries them to the nearest camp of its tribe that takes a kind it carries. There it lays down what the camp has room for and carries the rest on to a camp that has room; what no camp of its tribe has room for it lays down all the same. If no camp of its tribe lies within 16 units, it founds one where it stands, provided a camp fits there: the light of its fire inside the outer walls, clear of rocks and inner walls, and 16 units from every other camp. The first of a tribe carries full hands toward the middle of the world until one fits. A grazer that gets hungry goes back to food and keeps what it carries; one that dies drops it where it died.

A fire takes a hearth of three stones, once, and three pieces of wood to light. A creature that knows fire lays the hearth and lights the fire as it delivers, when the pile holds enough. One that does not know fire tries: the try uses the three pieces all the same, and catches one time in twenty. A try that catches is a fire, and the creature that made it now knows fire. A burning fire takes a piece from the pile every twelve seconds and goes out when the pile is empty. Its light reaches 6 units from the camp's center. In it, no hunter smells or catches a grazer, and every creature rests at half the cost. A fed grazer that knows fire and sees a hunter heads for the fire of its camp, if the camp lies within 16 units.

**Temperament.** Two grazers with one brain can still act differently: the fixed jobs read a grazer's temperament, after the boldness-shyness axis that animal behaviour research measures ([issue 650](https://github.com/SMB-M87/Kinetra-Lab/issues/650)). *Boldness* (0.5 to 1.5, 1 by default) sets how near a hunter may come before the grazer counts it as a threat: within `2 - boldness` times its sight of two body radii beyond its senses, so a bold grazer goes on fetching wood where a shy one walks to its fire. *Sociability* (0.5 to 2, 1 by default) sets how far from its camp a grazer still counts as home, as a share of the 16 units between camps: from within it, a grazer walks to the fire or a hut when a hunter shows, comes for a cart or sows the field; beyond it, it works alone and, with full hands, founds a camp of its own where one fits. *Curiosity* (0 to 1, 0.25 by default) is how often a creature tries a move beside its brain's in experience mode. A founder passes its temperament to its line, and with `--temperament-drift X` a child's boldness, curiosity and sociability differ from its parent's by a normal step of standard deviation `X` each. *Diligence* (below) belongs to the temperament too, but a founder takes it from the world's settings.

**A mutation rate that evolves.** How fast a line changes is itself inherited ([issue 650](https://github.com/SMB-M87/Kinetra-Lab/issues/650)). Each line carries two factors of the world's mutation chance and strength, from 1/8 to 8 and 1 by default. With `--evolve-mutation` a child's factors are its parent's, each times a random step of the self-adaptation of evolution strategies, `exp(0.2 N(0, 1))`; its brain then mutates with the world's chance and strength times its own factors, and its body and temperament drift by steps times its strength factor. A line that changes fast finds new ways in a world that changed and loses what works in one that did not, so selection, not a rule, sets the rate: the census shows the mean factors of the living (`mut rate`, `mut step`).

**The crafts after fire: huts, fields and carts.** The crafts are a ladder: fire, building, farming, the wheel, and then smelting, the engine and mining. `--crafts N` ends it after N of them. Settling uses all seven by default. A camp works at the later crafts only while its fire burns, with one piece of work for each delivery, the fire first, and only with the wood beyond half a full pile, six pieces, which stay for the fire. A creature that knows a craft makes its thing when the camp wants one and holds the material. A creature that knows the craft before it tries: the try uses the material all the same and catches with a chance of 0.15. A try that catches makes the thing, and the creature that made it now knows the craft.

- **Building** takes four pieces of wood and two stones and raises a hut on one of six sites, 4 units from the camp's center; a camp holds three. Within 1.5 units of a hut no hunter smells or catches a grazer, with or without a fire. A hut gives no warmth. A fed grazer that knows building and sees a hunter heads for the nearest hut of its camp, unless it knows fire and the camp's fire burns: then it goes to the fire.
- **Farming** takes four pieces of wood and lays out a field, one for each camp: a round of 2 units on a free site. A fed grazer that knows farming, with nothing to fetch or carry, walks to the field of its camp and sows: two seeds for half a unit of energy, while the field holds six seeds at most. One seed ripens into a piece of food on the field every three seconds, and waits while eight pieces lie there. A sowing so turns half a unit of energy into two, for any grazer that comes to eat it.
- **The wheel** takes four pieces of wood and makes a cart, which waits at its camp. A tribe keeps two carts for each of its camps, waiting or out. A grazer that knows the wheel and stands in its camp with empty hands takes a cart when a piece its tribe wants lies within the reach it smells food from, 18 units. With a cart it carries six pieces and goes out for what lies within that reach; on foot it fetches only what it sees. Back in the camp with empty hands and nothing left to fetch, it leaves the cart there. A cart whose puller dies falls apart into its four pieces of wood.

**Industry: a kiln and an engine.** Smelting and the engine are tried and learned like the earlier crafts, by the camp's fire and from the wood beyond the fire's reserve.

- **Smelting** takes two pieces of wood and four stones and builds a kiln on a free site, one for each camp. A camp keeps a kiln's stones only once a cart was made there, so a world is the same with and without smelting and the engine until its first cart. While the camp's fire burns, the kiln makes a piece of metal every six seconds of work, from one stone and one piece of wood beyond the reserve, until the camp holds four pieces; a camp with a kiln keeps two stones for it. That gives stone a use after the hearth and the huts.
- **Smoke.** A kiln that works smokes. Within 8 units of it no food grows: a piece whose place falls there is lost. A field's food is tended and ripens all the same. The smoke is there only while the kiln works, so a camp with a full store of metal has clean air.
- **The engine** takes two pieces of metal and two of wood and stands by the camp's field, one for each camp; a camp without a field has no use for one. It runs while the fire burns and the camp holds metal. Then it sows the field without a grazer, two seeds every three seconds while the field has room, and a seed ripens in half the time, one every second and a half. Every four of its sowings wear out a piece of metal, so a running engine keeps its kiln at work for half of the time, and smoking.

**Mining.** After an engine is built, a camp can discover mining and open a mine on a free site for two wood and two metal, and keeps no piece back for the engine: the mine's stone feeds the kiln that makes more. A fed grazer that knows mining walks to a mine of its tribe when the tribe needs stone. Each piece costs the worker 0.08 energy and goes into its usual load. The mine yields at most once every three simulated seconds, and its entrance dims when its 24 pieces run out. The census counts opened mines and mined stones. Use `--crafts 6` to compare with the industry that ends at the engine.

**Know-how.** Knowing a craft is no gene and no part of a creature code. A child is taught what its parent knows. A grazer in the light of a fire of its own tribe learns fire, and with it every craft that has made something at that camp, so a find spreads through a tribe from camp to camp, and not to another tribe. A founder that walks in knows nothing. A camp is left when the last grazer of its tribe has died. The chronicle keeps each find, each fire, each hut, field, kiln and engine, and the program prints every tribe's first of each. It is the lab's first knowledge that lives in a population and not in a genome: found by trying, handed down, seen at a fire, and lost with the last that had it.

**Diligence, a trait that evolves.** How much a grazer works is its diligence, a number from 0 to 1: it works while it holds at least `4 × (1 − diligence)` units of energy, where 4 is the energy at which it has a child. At 0 it never works, at 1 it works however hungry. A founder has 0.675, which makes the 1.3 units from above (`--diligence X` gives another). A child has its parent's diligence, changed by a random step with a standard deviation of 0.05 and kept between 0 and 1 (`--drift X`; with 0 no line ever differs). A founder that walks in later has the founders' diligence. Nothing else chooses it: a line that works more or less than is good for it has fewer children, or more. The window shows the mean of the living grazers, and the program prints it with the lowest and the highest at the end.

*Measured:* fire is what pays against hunters, fields feed more grazers, industry moves food from the meadow to the fields, and diligence falls because work pays the tribe and not the worker ([crafts](findings.md#the-crafts), [industry](findings.md#industry), [diligence](findings.md#diligence)).

### Codes, duels and tournaments

**Codes and duels.** `--code` ends a run without a window by printing the code of the living creature with the most children. The code has about 600 characters, starts with `EVO1-` (or `EVO2-` for a body or a temperament that is not today's, which adds their genes exactly, or `EVO3-` for a mind, about 1,260 characters with a scale per group of genes: weights, recurrent weights, time constants and attention) and uses only letters, digits, `-` and `_`, so it fits in a chat message or a file. It holds the brain's layout, the role, the genes at one byte each, and a checksum, so a mistyped character is refused rather than read as another brain. One byte per gene keeps a gene to within half a step of 1/127 of the largest gene. A decoded brain therefore decides almost, but not exactly, as the original did, and it gives the same code again. `--duel A B` founds a meadow with 24 exact copies of each grazer code, or 8 of a hunter code, as tribe 0 (orange) and tribe 1 (sky blue). It uses no school and no rescue, so a line that dies out has lost. After `--seconds`, the side with more living for each creature it started with wins. Each code can be given as itself or as the path of a file that holds it. A duel opens in the window too, without `--seconds`.

**Tournaments.** `--tournament` takes three or more grazer codes or code files and a duration in simulated seconds. Every pair duels twice at the same seed and habitat, swapping which entry starts as tribe 0. Both legs keep the ordinary duel rules, including exact copies of the founders and no rescue. A win earns three points, and a draw earns one for each entry. Equal scores share a place. The pair results show survivor counts in entry order for both legs. Entry numbers follow the command-line order. Hunters are eligible for `--duel` against a grazer.

*Measured:* an evolved creature beat the creature its run began with in all nine duels ([findings](findings.md#evolution-against-its-start)).

### Habitat schools and the world of the release

**Habitats as schools.** A lab's school has a teacher to imitate; a habitat has none. Its school is therefore evolution in the habitat itself ([issue 574](https://github.com/SMB-M87/Kinetra-Lab/issues/574)). A *class* is the habitat as it runs on one seed, founded by that seed's pupils of the labs' schools, for 900 simulated seconds, which is twenty to thirty generations in the maze. Its *graduate* is the living grazer with the most children at the end, the oldest of equals, and it leaves the class as a creature code. `--hold-school FILE` holds the classes of seeds 1 to 8 (`--seed` and `--classes` choose others) and writes the school's record.

Each graduate takes an *exam* against the pupil its line began as: the founder of its tribe in its class. On the seeds 101, 102 and 103, which no class ran on, the two duel in the habitat for 600 seconds, once each way round, and each forages alone for 60 seconds as the labs' schools measure a pupil. Both are examined as their codes hold them, because the record's code is what a later world is founded from. A record is a text file: `evo-school 1`, the habitat and the course's three durations, and a line per graduate with its class's seed, its tribe, generation and children, the duels it won, drew and lost, the food it and its pupil ate, and its code. `read_school()` refuses a file that is not one, with the reason.

**The stored schools.** Every habitat has a school, held by that one course and stored as [schools/meadow.school](schools/meadow.school), [maze.school](schools/maze.school), [rift.school](schools/rift.school) and [open.school](schools/open.school). The build compiles the four records into the logic library, so `stored_schools()` gives them to any program that links it, without a school being held and without a file beside the executable; `--stored-schools` prints them. The open world's classes are the plain open world: settling adds know-how and diligence, which no code holds, so a class could not hand them on.

**The world of the release.** `--graduates` founds a world from the graduates of the stored schools instead of the labs' pupils: `graduate_founders()` gives a founder per graduate, 32 of them, whose tribe is its school's place among the habitats (0 the meadow's, 1 the maze's, 2 the rift's, 3 the open world's). They come class by class with a school in turn, so the 48 creatures a world starts with are twelve of each school. No lab's school is held for it, and the census counts the living per habitat's school. The world of the release is that world in the open habitat with settling, on the seed `open_world_seed`, which is 4 ([issue 575](https://github.com/SMB-M87/Kinetra-Lab/issues/575)).

**The stored open world.** A release does not found its world at every start: it stores it once, as a [stored world](#stored-generations-and-worlds) in [worlds/open.world](worlds/open.world), and the build compiles that file in beside the schools. `stored_open_world()` restores it under the rules it is given, `--open-world` goes on with it, and so does the launcher's OPEN WORLD. The first one is the graduates' world after ten simulated minutes, the last moment the seed scan found all four tribes alive: 107 creatures, of the meadow's, the maze's, the rift's and the open world's school 51, 6, 29 and 21, in generation 13 on average, with 54 camps, three fires burning and three tribes that found fire; no hut stands yet. A viewer therefore opens a world with a past, and sees what the [measurement](findings.md#the-world-of-the-release) says: the maze's tribe is nearly gone, and the tribes will not all last.

For the next release, `cmake --build --preset release --target kinetra_evo_advance_open_world` runs the stored world for ten more simulated minutes under the new rules. Before it saves, each school with fewer than eight living grazers sends enough graduates to reach eight, in stored class order. The graduates arrive as new grazers and count as rescues in the census. The existing creatures, camps and terrain carry forward. The command prints the census before and after the arrivals. If the population limit cannot accommodate every arrival, the advance fails before saving. `kinetra_evo_found_open_world` begins the world anew from the graduates when a release needs a fresh start.

*Measured:* every graduate outlives the pupil it began as, and the four tribes of the release's world do not share it for long ([schools](findings.md#habitat-schools), [world](findings.md#the-world-of-the-release)).

### Observing a run

A census on the screen is gone when the run ends. `--observe DIR` writes what happens instead, to analyse afterwards ([issue 634](https://github.com/SMB-M87/Kinetra-Lab/issues/634)): an `Observatory` reads the world after every tick and writes five files in `DIR`, and under `--ecology flow` a sixth, `ledger.jsonl`, with the books of energy and grains once a minute. `lineage.jsonl` has a line for every creature that is born, walks in or dies, with its id, its parent and why it died, so a line of descent can be walked back to the creatures that lived at the start. `events.jsonl` is the chronicle, a line per event as it happens. Every simulated minute `tribes.jsonl` gets a line per tribe and role: the living, births and deaths by cause since the line before, mean energy and generation, who knows each craft, diligence, territory, camps and fires; `camps.jsonl` gets a line per camp. `run.json` holds the seed, the habitat, the rules a reader needs and the tribes' names. The [reference](reference.md#observed-runs) lists every field. [`tools/evo_observe/observe_seeds.py`](../../tools/evo_observe/README.md) runs many seeds observed at once and sums up how each tribe fared.

The world tells the observatory who died in its last tick (`World::deaths()`); births it finds by their ids, which only grow. Two simulated hours of the world of the release write about 4 MB, most of it the lineage, in 29.2 s against 29.0 s unobserved in a Release build (measured on 2026-12-09).

### Stored generations and worlds

A *stored generation* (`--save`, `--load`) keeps who the creatures were: their brains, to put in a fresh meadow. A *stored world* (`--save-world`, `--load-world`) keeps the whole world, with the state of its random streams, so it goes on tick for tick as it would have. A stored world does not hold the settings: it lives on under the rules of the program that reads it, which is how the open world of one release carries on under the rules of the next. Both are text files that read the same on every platform; their contents are in the [reference](reference.md#stored-generations).

## Invariants and contracts

- **Its look is its theme.** Evo's look (`evo::theme()` in [theme.h](include/evo/presentation/theme.h)) is Calm with a mint accent; its panels take their colors from it. The session hands it to the Runtime at the start of every render (`kinetra_lab::apply_accessibility()`), so Kinetra's overlays follow it wherever the lab starts, and the launcher's registration passes it for the lab's row. Chrome reads `Runtime::theme()`, never a literal color; the world's own colors stay the lab's ([#482](https://github.com/SMB-M87/Kinetra-Lab/issues/482)).
- **Deterministic.** The same settings, seed and founders give the same meadow after every tick, on every platform: every draw goes through Kinetra's `random.h`, every length and direction through its `math.h`, and no angle is computed anywhere (a body's direction is a unit vector, a sector is found by comparing coordinates). A recorded fingerprint holds CI's three compilers to it.
- **A restored world is the stored world.** Under the settings it was stored with, `World::restored()` gives a world that writes the same file again and that is, after any number of ticks, the world the stored one would have been. What is not in the file is made again from what is: the obstacles from the rocks, walls and bounds in the order the world made them, and the open terrain from its seed and the cells that were revealed.
- **The index changes no result.** Every lookup by place (`World::Places`, `each_near()` in `world.cpp`) visits its matches in index order and tests the same distance as a pass over all of them; what it leaves out lies beyond that distance. A list of neighbors made ahead (`Places::heard_near`, the lists of `part()`) holds at least what its lookup would find, and the lookup's own test picks from it; widening a list's reach or a lookup's square (`widened()`) has to keep that true. The public `senses_of()` and `attractor_of()` still pass over everything, and the crowd cases hold both ways equal.
- **An observatory only reads.** It takes the world as `const`, so an observed run is the run without it, which a case holds it to by storing both. The same world writes the same files: floats are the shortest digits that read back as the same float.
- **Separate random streams** per meadow, for where things appear, how a brain's genes change, a child's diligence and the drift of its body and temperament, among others, so a change in one does not shift another.
- **With a body drift of zero, every creature has its founder's body** and the world takes no draw for it: every recorded fingerprint stands, and a world, generation or code whose bodies are all today's is written as it was before bodies had genes. A body of size 1 and elongation 1 scales every rule by exactly 1 (`scale_of()`), so a founder's plain body changes nothing either. With drift, size and elongation act, so the meadow is the one recorded with drift.
- **A world of pieces stays as it was.** Under `--ecology pieces`, the default, a world has no plant layer, takes no draw of the plants' stream and books nothing: every recorded fingerprint and the stored open world stand. A world of pieces is stored exactly as before, and its observatory writes no ledger; a world of flow is stored as version 8 and keeps its ecology.
- **The books of flow balance every tick.** Energy outside the creatures and every grain are integers and equal their start, light and imports exactly; the creatures' energy within 1e-9 of what flowed through them.
- **A world of gliders stays as it was.** Under `--movement glide`, the rule of `WorldSettings` and of the schools, `move()` and `travel()` do what they did before movement had a kind, no angular velocity is written and a file keeps its version and bytes; every fingerprint recorded before #652 stands.
- **A reflex world stays as it was.** A world, code or file of reflex brains is written in the format and version it was before minds, byte for byte, and a reflex brain mutates with one draw per gene in its order as before, so every recorded fingerprint stands. A reflex brain converted to a mind decides as it did, bit for bit, and a world of converted minds without births lives as the reflex world does.
- **With a temperament drift of zero, every creature has its founder's temperament**, and the world takes no draw for it; with drift, a child's temperament is drawn from the body's stream after its body. A temperament of today's genes (boldness 1, curiosity 0.25, sociability 1) gives every threshold exactly as before, and is written in no file or code, so a file of today's temperaments is written as it was.
- **The lookups reach from the largest body alive.** Sensing, parting and hunting list or look up neighbors within a reach taken from the largest radius alive at that decision or tick, never below the settings' radius, so a body of size 2 finds every pair it touches or senses; at size 1 the reaches and cells are those from before.
- **The school only reads.** `kinetra_evo_school` includes the teachers' headers privately and calls their headless interfaces. `kinetra_evo_logic` depends on `Kinetra::Simulation` and Lab's headless helpers. The school target is the exception described in the [Lab boundaries](../../.agents/README.md#lab-boundaries). When moving the Evo executable to another directory, bring `i4sim-blueprints` alongside it for `--school i4sim` and `--school all`.
- **Order.** Creatures are kept oldest first; a tick decides, moves and feeds them in that order, then parts the bodies that overlap, then breeds, then removes the dead, then grows food, then rescues. In a settling world each creature takes its turn at camp work before any of them senses, and fires burn, fields ripen, camps are left and pieces appear after the food has grown. A hunter catches when it moves: a grazer caught earlier in a tick does nothing more in it, and has no child.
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
- **Bodies part after all have moved.** Parting moves only creatures that overlap and takes no draw; the pairs are taken in index order, the lower creature first, so the same world parts the same way. A world with `bodies` off draws and moves exactly as before them, which is how the crowd fingerprints from before the index stand.
- **Every creature is accounted for.** The living are the founders, plus births and rescues, less those that starved, aged or were caught.

## Changing this module

- **A new sense** goes into `evo::senses` in `brain.h` and into `sense()`; every teacher then gives it through the same function. It changes the genome's length, so recorded fingerprints and any stored genome change with it.
- **A new teacher** is a file in `src/school/` that turns its lab's agents into `Sensor`s and their acceleration into actions, as `demo_teacher.cpp` does, and links that lab's logic library privately. Give its founders a tribe of their own.
- **A change of the brain's layout** makes every stored generation unreadable, on purpose: `read()` refuses a file of another layout. Raise the format's version when the file itself changes.
- **A new member of `World`, `Creature`, `Camp`, `Founder`, `Tally` or another structure a world is made of** needs a place in `world_state.cpp`, in `store()` and in `restored()`: the structures are taken apart by name there, so a member without a place does not compile, but a new member of `World` itself is only caught by the cases that run a restored world on. Raise the format's version when a file written before can no longer be read.
- **A new count of the `Ledger` or a new member of `PlantsState` or `PlantBlock`** needs a place in `world_state.cpp` too (`each_number()`, `put_plants()`, `plants_of()`, `each_grid()`); the ledger is taken apart by name, so a count without a place does not compile. A world of flow is version 8; a change to what it holds raises the version and still reads 8. The marks of settling are not stored: `Plants` must keep getting them from `set_marks()` before every update, or a restored world would bear on smoked cells for a tick.
- **A new search of the creatures, the food or the obstacles** goes through `each_near()` with the index of the decision or of the tick, never a pass over all of them in a loop that runs for every creature: that is what made a tick cost the square of the population ([#649](https://github.com/SMB-M87/Kinetra-Lab/issues/649)). Run `kinetra_evo --speed-table` in a Release build before and after a change that adds work per creature.
- **A change of how bodies part** (`World::part()` in `world.cpp`) changes every recorded fingerprint with bodies and the measured crowding: check `kinetra_evo:creatures have bodies…`, record the new values, and run `--speed-table` before and after, since parting is about a third of a crowded tick.
- **A change of the meadow's rules** changes the recorded fingerprint in `world_tests.cpp`: run the case, check that the change is the one meant, and record the new value.
- **A change of the patch regime** (`with_patches()` in `world.cpp`) changes what `--patches` means in the program and in a tournament at once; the [measurements](findings.md#food-in-patches) were made with three patches, smell at one sense range and hearing at 80 body radii, so measure again.
- **A new craft** is a bit in `Craft` and a place in `ladder` in `settling.h`, with `craft_count` raised; what it takes and gives as fields of `WorldSettings`, with their checks in `World`'s constructor; when a camp wants one in `World::wants()`, its cost in `cost_of()` and what it makes in `raise()`, all in `settling.cpp`; a count in `Tally` and `Census`; and its name in `main.cpp` and in the window's lines. If it takes a material in a new way, say so in `takes()` and `demand_of()`, or nobody brings it. Give it an effect that a census can show, and measure it across seeds against the ladder that ends before it (`--crafts`).
- **A new law**, a habitat's rule: what one world tests, as the hunters do in the meadow with hunters and the tools in the rift. The rule is a field of `WorldSettings`, off by default, checked in `World`'s constructor and read where it acts ([where each rule lives](#where-each-rule-lives)); if it draws, it draws from a stream of its own, so that without it the world takes no draw for it and every recorded fingerprint stands, and an invariant here says so. Give it an option in `main.cpp` and a row in the [reference](reference.md). If it holds state, that state needs a place in `world_state.cpp`. If the launcher offers it as a world: a value of `Configuration` and a place in `configurations` ([configuration.h](include/evo/configuration.h)), its case in `configuration_of()`, `configuration_label()` and `configuration_card()`, and a row of `launcher::EvoHabitat` ([applications.h](../../launcher/include/launcher/applications.h)), which `launcher/src/applications.cpp` turns into settings. Write its card, the law in a player's words, as a `card id=evo.habitat.<name>` block under [The worlds](#the-worlds), give anything new it draws a card under [The objects](#the-objects), and regenerate `cards.h` with `make_cards.py` (above): `kinetra_evo_explain_tests` fails while something on screen has no card. Record a fingerprint with it in `world_tests.cpp`, and measure it across seeds in the [findings](findings.md). A law that needs terrain of its own is a new habitat (below).
- **A new species**, a role like the hunter. It is a value of `Role` in [world.h](include/evo/world.h), after `hunter`, so that every code and file keeps its meaning; Several places are written for exactly two roles and must learn the third: `decode()` in `code.cpp` refuses a role byte beyond `Role::hunter`; `level_of()` in `world.h` (the ledger's food web) and `role_name()` in `observatory.cpp` choose between the two; `rescue()` loops over grazer and hunter, with one clock each in `rescue_due_`, an array of two. Search for `Role::hunter` to find the rest. Then, in the order of its life: its founders, from a count in `WorldSettings` like `hunters` and a founder like `hunter_founder()` in `school/founders.cpp` that draws from a stream of its own, so that no grazer founder changes, made in `World`'s constructor and kept alive by `rescue()` with a floor like `hunter_rescue_below`; what it is drawn to, in `attractor_near()`; what it does on contact, beside `eat()` and `hunt()` in `tick()`, and what it gains, as `take_share()` does; how others sense it, which for a hunter is a flag on its `Neighbor` in `senses_near()` and sectors of its own: a new set of sectors is a new sense (above). Settling is for grazers only (`can_settle()`, `settle()`): decide whether the new role works. Count it in `Census` and `Tally`, name it in `main.cpp`, let `trials.cpp` say whether it may duel, and draw it in `presentation.cpp`, where the card of a creature is chosen by its role (`evo.object.hunter`): it needs a card of its own. Measure whether both populations live, as the [hunters](findings.md#hunters) were measured.
- **A new custom**, a behavior that settling learns: know-how that changes what a grazer does rather than what a camp makes, as knowing fire sends a grazer to the fire when a hunter shows and knowing the wheel lets it take a cart. Know-how is `Creature::know_how`, a bit per `Craft` ([settling.h](include/evo/settling.h)), and it travels three ways, which a custom follows: taught to a child in `breed_and_die()`, found by trying in `tend_fire()` or `use_camp()` with a chance from a stream of its own, and seen in a fire's light in `settle()`, from the crafts that made something at that camp (`Camp::shows`). If it is found at a camp by trying, it is a craft: follow *A new craft* above, and let its effect be a choice in `settle_target()` or `settle()` guarded by `knows()`. If it is found another way, it still needs a bit: seven are taken and one is free, and a wider `know_how` changes the stored world's format (`world_state.cpp`). Add it to the chronicle (`EventKind`), to `Census::knowing`, to the census panel's icons of the ladder (`craft_icons` in `presentation.cpp`, card `evo.hud.crafts`), and to the cards that name it. It is in no gene and no code, so a creature code never carries it; say so in [Concepts](#concepts).
- **A change that cannot read the stored open world** (a new format version, a brain of another layout) fails `kinetra_evo:the stored open world is…`, on purpose: a release cannot lose its world unnoticed. Either let the reader take the version before as well, or found the world anew with `kinetra_evo_found_open_world` and say so in the release.
- **A change of the meadow's rules or of a lab's school** leaves the stored schools as they are: their graduates were trained and examined under the rules before, and no test says so. `cmake --build --preset release --target kinetra_evo_hold_schools` holds them again; replace the tables in the [findings](findings.md#habitat-schools) with what `--stored-schools` then prints.
- **A new habitat** brings a school with it: add it to `evo::habitats` in `world.h` and to the two lists of habitats in `CMakeLists.txt`, and hold its school (`--habitat NAME --hold-school labs/evo/schools/NAME.school`). The case over the stored schools fails until it has one. Nothing in `hold_school()` knows the habitats by name.
- **Mathematics goes to Kinetra once it settles**: `python3 tools/math_check/check_math.py` reads this folder too. A mechanism still being found may start here, as an `exception` line in the allowlist, by [Evo's own rules](../../.agents/README.md#evos-own-rules), which also say how large a pull request may be and when claims are measured.

## Tests

| Area | Where | What |
| --- | --- | --- |
| Brain, senses, meadow, hunters, schools, codes | `kinetra_evo_tests` (`kinetra_evo:`) | Behavior and recorded fingerprints of the rules |
| Crowds and the index of places | `crowd_tests.cpp`, `world_tests.cpp` | A crowd's settings, the same senses with the index as without, and two crowds' fingerprints from before the index (without bodies); the square under a point is the one its area reveals, and a copied terrain looks up its own. Kinetra's `kinetra_point_index` suite holds the index to `SpatialGrid` |
| Overlays | `overlays_tests.cpp`, `explain_tests.cpp`, `kinetra_evo_graphics:` | Each grid on a small world, the territory forgotten after a minute and at a restart, the same overlays for the same world, every overlay explained, and a legend row that hides its color when pressed |
| Observing a run | `observatory_tests.cpp`, `kinetra_evo_arguments:observe` | Every birth, death and event of the open world written once, an observation a minute, the same files twice, the world unchanged, a directory that cannot be written refused |
| The hand and speed | `open_world_tests.cpp`, `world_state_tests.cpp`, `application_tests.cpp`, `kinetra_evo_graphics:` | Food from the hand stays far from every creature and in a stored world; a frame keeps where each creature stood for its trail, which the window draws; the window draws each creature between its last two ticks, paired by id, with a gait that follows the distance it went, leaning into its turn and swinging its tail |
| Movement | `movement_tests.cpp`, `world_tests.cpp`, `kinetra_evo_arguments:world` | A body's limits from size and elongation; full thrust reaches the top speed; left realized as centripetal acceleration within the turn rate and the rate beyond; the turn radius grows with elongation; a body at rest reverses its heading in bounded time; a world of bodies stored mid-turn goes on tick for tick, as version 7, minds too; a world of gliders read as bodies; a recorded meadow of bodies; a stored world of bodies stays one and refuses `--movement glide` |
| Ecology | `plants_tests.cpp`, `settling_tests.cpp`, `presentation_tests.cpp`, `observatory_tests.cpp`, `kinetra_evo_arguments:ecology-*`, `kinetra_evo_arguments:world` | A world of flow stored mid-life goes on tick for tick, also with sleeping squares and a working kiln, and damaged files are refused; the ledger's levels and flows; `ledger.jsonl`; The star's night, noon and lag; Arrhenius' doubling; growth by day and dieback by night; spread from a sown cell; no growth without grains; fruit only on ground; the books summed again every tick for ten minutes on seeds 1 to 3, with hunters and the hand, in the maze and rift, and in the settling open world; a recorded flow meadow; the refusals; sowing, field and engine growth, smoke, erosion and weathering; squares that sleep and wake; a kiln's smoke that pales a camp's ground; the layer at noon and at midnight, and the open world's |
| Bodies | `world_tests.cpp` | Creatures pressed toward one point keep apart with bodies and pile up without; the meadow's fingerprint with and without |
| Genes beside the brain | `world_tests.cpp`, `code_tests.cpp`, `world_state_tests.cpp`, archive cases, `kinetra_evo_graphics:` | A recorded fingerprint of drifting hues and patterns over the unchanged meadow; bodies in codes, stored worlds and generations, old files read with today's bodies; hue and pattern read from a drawn frame |
| Stored worlds and generations | `world_state_tests.cpp`, `random_state_tests.cpp`, archive cases | A restored world goes on bit for bit; damaged files are refused with the reason |
| Settling, crafts, industry, diligence | `settling_tests.cpp` | Each craft's cost and effect, know-how, and four fingerprints |
| Habitat schools and the release's world | `graduates_tests.cpp`, `trials_tests.cpp`, `open_world_tests.cpp` | Graduates, exams, records, and the stored world under today's rules |
| The window | `kinetra_evo_graphics:` (`kinetra_evo_presentation_tests`) | Drawn frames read back; the hand, names and calls in a session |
| The program | `kinetra_evo_arguments:`, `kinetra_evo_duel`, `kinetra_evo_generations`, `kinetra_smoke:evo` | Options, refusals, duels, tournaments, films |

Not covered: how well a whole curriculum teaches, how evolution goes over long runs, and what the options are worth; those are [measured](findings.md), not asserted. Every case is described in the [tests guide](tests/README.md).

```sh
cmake --build --preset dev --target kinetra_evo_tests kinetra_evo
ctest --preset dev -R '^kinetra_evo'
cmake --build --preset graphics --target kinetra_evo_presentation_tests kinetra_evo
ctest --preset graphics -R 'kinetra_evo_graphics|kinetra_smoke:evo'
```

## Open points

- A tick at 1,000 creatures runs about 22 times real time on one core with bodies, 30 without ([speed](findings.md#speed)); the goal is 50. Worlds on parallel threads, experiments as files and findings distilled from a batch of runs are the next steps of [issue 649](https://github.com/SMB-M87/Kinetra-Lab/issues/649).
- Settling is the first part of a world that builds ([issue 263](https://github.com/SMB-M87/Kinetra-Lab/issues/263)). Stores and roads, a world that grows by regions, and what lies beyond are steps of their own.
- Industry feeds no more grazers than a census can tell ([findings](findings.md)): it moves food from the meadow to the fields. Whether it helps against hunters needs more than eight seeds. Metal powers engines and opens mines; tools of metal, or a cart that an engine pulls, are not there.
- A camp works only at a delivery. A camp whose piles are full and whose fire takes no wood would never work again; a burning fire prevents that, and the tests that switch the burning off have to mind it.
- A camp among rocks can have no free site left for a kiln, as for a hut or a field: it then goes without. In a world with one such camp the tribe never smelts.
- Huts and carts add little that a census shows. A hut shelters only 1.5 units around it and a fire shelters the whole camp, so a hut matters only while a fire is out, which is seldom now. A cart fetches from farther, but the meadow's material is not scarce. Both may come into their own with stores, with material that lies far out, or in a habitat with long walks.
- With hunters, how far a tribe climbs differs much between seeds (56 to 103 grazers). On one seed of eight the hunters kept the grazers too few to get past huts.
- Work pays the tribe and not the worker, so lines grow lazier ([findings](findings.md)). What would make work pay the one that does it is open: a share of what it brings, a hut of its own, or a field whose food goes to the sower's kin first.
- A tribe learns only at its own fires. Whether tribes should learn from each other, by watching or by trade, is open.
- What a habitat teaches that another does not is not shown by the schools' exam: graduates of the maze and of the meadow are level, in both habitats, and every graduate is of Demo's line ([findings](findings.md)). An exam that asks for what a habitat demands, classes per lab's school, hunters at school and whether a release trains its graduates again are [issue 592](https://github.com/SMB-M87/Kinetra-Lab/issues/592).
- The world of the release does not keep its four tribes: within half an hour one school's line has it on most seeds ([findings](findings.md)). What would let lines of several schools live side by side, such as food only some can reach or regions far apart, is open, and so is storing the world for the release after ([issue 575](https://github.com/SMB-M87/Kinetra-Lab/issues/575)).
- The stored schools were held under the rules of 2026-12-06. A change of the meadow's rules since does not show in them until they are held again.
- The window stands still while the founders are at school, in the launcher and in this program: nothing on screen says so ([issue 550](https://github.com/SMB-M87/Kinetra-Lab/issues/550)).
- Window sessions can light hearths and name creatures. Saving changes made in the window is part of [issue 475](https://github.com/SMB-M87/Kinetra-Lab/issues/475).
- Release preparation brings each school's population back to at least eight grazers. In a long run, competition can still wipe out a tribe and its line of descent. Whether different habitats or food sources can sustain several tribes over time is open ([issue 575](https://github.com/SMB-M87/Kinetra-Lab/issues/575)).
- The window and a film cannot store yet: a generation and a world are stored by a run without a window. A world stored under `--crafts`, `--diligence` or `--drift`, which change the rules of settling, goes on under the lab's own rules when it is loaded, because `--load-world` does not take those options yet.
- A film is half the window's size, at which the small text of the brain panel cannot be read; a film at full size, or a larger panel while filming, is due.
- A film shows one run; a film that sets generations side by side, or one made by the daily video's steps (issue 487), is not there yet.
- The measurements of crowding, of the tribes and of the world of the release were made before creatures had bodies (2026-12-09). Bodies keep a crowd from eating at one piece of food together; the eight-seed measurements are made again in the batch before the version ([issue 644](https://github.com/SMB-M87/Kinetra-Lab/issues/644)), and so is the stored open world's advance.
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
- 1,000 creatures run at about 36 times real time on one core, not yet the 50 of [#649](https://github.com/SMB-M87/Kinetra-Lab/issues/649); what is left is spread over sensing, the brains and parting bodies ([findings](findings.md#speed)).
