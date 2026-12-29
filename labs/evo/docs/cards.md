# Evo cards

The explain cards of everything Evo draws, as `card` blocks: Kinetra's [make_cards.py](https://github.com/SMB-M87/Kinetra/wiki/Tools#make_cardspy) compiles them into [cards.h](../src/cards.h) ([how](https://github.com/SMB-M87/Kinetra-Lab/wiki/Labs#explain-cards)). Each world's card is its law and each object's card the rule it follows, so a rule that changes in [how it works](https://github.com/SMB-M87/Kinetra-Lab/wiki/Evo#how-it-works) changes its card too. How the guide behaves on screen and the live values a card starts with is in [Evo's guide](https://github.com/SMB-M87/Kinetra-Lab/wiki/Evo#what-you-see).

## Table of contents

- [The worlds](#the-worlds)
- [One line](#one-line)
- [CINEMA](#cinema)
- [The end of a run](#the-end-of-a-run)
- [The objects](#the-objects)
- [Camps and crafts](#camps-and-crafts)
- [The statistics](#the-statistics)
- [The hand](#the-hand)
- [A creature up close](#a-creature-up-close)
- [The levels of the zoom](#the-levels-of-the-zoom)
- [The LAB view](#the-lab-view)
- [The debug menu](#the-debug-menu)
- [The settings panel](#the-settings-panel)

[Evo](https://github.com/SMB-M87/Kinetra-Lab/wiki/Evo) · [Parent guide](https://github.com/SMB-M87/Kinetra-Lab/wiki/Labs) · [Documentation index](https://github.com/SMB-M87/Kinetra-Lab/wiki/Home)

## The worlds

The launcher starts one large world at one of four places; each start's card says what that place asks of a line. Its fifth card goes on with the world of the release, where the four tribes live and lines from elsewhere walk in.

```card id=evo.start.meadow
title: One line
what: One grazer in a meadow; its family finds the maze, the rift and the river as it spreads.
why: Its line climbs the ladder at the top: a child, a camp, a fire, a hut, a field, then ACROSS.
try: Feed it with FOOD and watch its ring fill until it splits; when it dies, its eldest leads.
```

```card id=evo.start.maze
title: Maze
what: The same large world, begun in its maze; grazers sense a wall and slide along it.
why: Food out of sight behind a wall asks for more than walking straight at it.
try: In LAB, turn on GOALS and see which goals a wall stands in front of.
```

```card id=evo.start.rift
title: Rift
what: The same large world, begun before a closed gate; food appears behind it once it opens.
why: Twelve separate impacts break the gate: only creatures that keep pushing open it.
try: Open STATS and watch the rift's number climb to twelve.
```

```card id=evo.start.river
title: River
what: The same large world, begun on the near bank of its river, which has a narrow and a wide ford.
why: Huts need stone, and it grows only across the river; a later generation should know its ford.
try: Follow the stone: does the line take the narrow ford beside it, or the wide one far below?
```

`kinetra_evo` also starts smaller worlds, each of which tests one thing; its card is the law of that world.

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
try: Open STATS and watch the caught part of the bar over a few minutes.
```

```card id=evo.habitat.maze
title: Maze
what: Grazers look for food in the corridors of a maze; they sense the walls and slide along.
why: Food out of sight behind a wall asks for more than walking straight at it.
try: In LAB, turn on GOALS and see which goals a wall stands in front of.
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
try: Open STATS and watch the rift's number climb to twelve.
```

```card id=evo.habitat.rift_with_tools
title: Rift with tools
what: The rift, where grazers make stone wedges and carry them to the gate or the wall.
why: A wedge does three impacts at once; grazers learn which work site pays off.
try: Open STATS and watch the number under the wedge climb.
```

```card id=evo.habitat.meadow_with_camps
title: Meadow with camps
what: A meadow with hunters, where grazers gather wood and stone into camps and find fire.
why: A tribe climbs a ladder of crafts, from fire to huts, fields, carts, kilns and mines.
try: Click a camp and choose WOOD to give it wood for its fire.
```

```card id=evo.habitat.settlers
title: Settlers
what: A meadow without hunters, where grazers gather wood and stone into camps and find fire.
why: With nothing to flee, a tribe climbs the ladder of crafts, from fire to kilns and an engine.
try: Open STATS and watch the dim icons light up one by one.
```

```card id=evo.habitat.one_line
title: One line
what: One grazer, named by the seed, in a sparse meadow where its family settles; nobody walks in.
why: Its line climbs the ladder at the top: its first child, a camp, a fire, a hut and a field.
try: Feed it with FOOD and watch its ring fill until it splits; when it dies, its eldest leads.
```

```card id=evo.habitat.river
title: River
what: One line beside a river with a narrow and a wide ford; stone grows only on the far bank.
why: Huts need stone, so the line must cross; a later generation should walk straight to its ford.
try: Follow the stone: does the line take the narrow ford beside it, or the wide one far below?
```

```card id=evo.habitat.open_world
title: Open world
what: The world of the release: four tribes, one per habitat's school, going on from a save.
why: Each tribe's founders graduated in their own habitat; here they meet and settle.
try: Drag to pan: the land goes on, and creatures reveal it as they travel.
```

## One line

In ONE LINE the ladder takes the habitat's title at the top, the founder carries the name its seed drew (YARA on seed 1), and the creature the camera follows wears a ring ([redesign](https://github.com/SMB-M87/Kinetra-Lab/wiki/Evo-redesign#the-first-minute-on-screen)).

```card id=evo.line.child
title: CHILD
what: The first step of the ladder: the line's first child, with the second it was born once it is.
why: A line that never has a child dies with its founder; every other step needs a family.
try: Drop FOOD near the founder: a full ring splits it into two.
```

```card id=evo.line.camp
title: CAMP
what: The second step: the line's first camp, a ring where its grazers bring wood and stone.
why: A camp is where the crafts happen: a fire is lit there, and huts and a field stand there.
try: Watch where the family gathers loose wood; the camp is founded where it piles up.
```

```card id=evo.line.fire
title: FIRE
what: The third step: the line's first fire, lit at a camp's hearth once a grazer found fire.
why: The redesign asks for it before the first night, at minute four.
try: Click a camp and choose WOOD or STONE to help it toward its hearth and fire.
```

```card id=evo.line.hut
title: HUT
what: The fourth step: the line's first hut, raised from stone at a camp by a grazer who can build.
why: The redesign asks for it within ten minutes; it needs fire first.
try: Give a camp stone with the hand's STONE.
```

```card id=evo.line.field
title: FIELD
what: The fifth step: the line's first field, laid out beside a camp, where food is sown.
why: A field feeds the camp without walking far; it needs a hut first.
try: Raise UPS in the debug menu to see the line get there sooner.
```

```card id=evo.line.across
title: ACROSS
what: The sixth step, where a river lies: the first stone carried from the far bank to a camp.
why: Stone grows only across the river; a camp keeps its fastest ford, taught at the fire.
try: Watch the narrow ford: once a line knows it, its grazers walk straight there.
```

```card id=evo.line.cart
title: CART
what: A step told only when a run ends: the line's first cart, made by a grazer who knows the wheel.
why: A cart carries six pieces at once, so stone and wood reach the camp in fewer walks.
try: Press LOOK IN LAB and let the line go on: a cart needs wood and a field first.
```

```card id=evo.line.mine
title: MINE
what: The last step, told only when a run ends: the first mine, opened with wood and metal.
why: It is the top of the crafts, and needs a kiln and an engine first.
try: Press LOOK IN LAB and help the camp with WOOD and STONE toward a kiln.
```

```card id=evo.line.ring
title: Energy ring
what: The ring around the creature the camera follows fills with its energy, clockwise from the top.
why: At full it splits: a child beside it, the ring back to about half. Two parents need less each.
try: Drop FOOD in its way and watch the ring grow as it eats.
```

```card id=evo.line.first_child
title: First child
what: The founder's first child, just born where the ring widens, named BO.
why: The split is the line's first step; every creature of the line comes from it.
try: Click BO to follow it instead, then press LAB to see its brain at work.
```

## CINEMA

CINEMA gives the camera to the lab itself: it goes to the event that has most to tell, stays with it for six to twenty seconds and names it in a caption beside it. It films in PLAY and in LAB, and every press that asks for the camera, a creature or a panel gives it back.

```card id=evo.hud.cinema
title: CINEMA
what: Press C or this button: the window finds the story by itself and follows it.
why: Births, fires and catches happen far apart; it goes to the one with most to tell.
try: Drag, zoom or tap and the camera is yours; C or CINEMA stops it too.
```

```card id=evo.cinema.caption
title: The story here
what: Names the event the camera came for, with a line to where it was or who it is about.
why: It tells that moment while the world goes on: a fire that was lit may be out by now.
try: Press it to take the camera back and look around yourself.
```

## The end of a run

A world of one line ends in PLAY: its card names what was won, or that the line died out, over the world's last picture.

```card id=evo.end.field
title: The field stands
what: This run is won: the family laid out its first field, the goal from ONE LINE and RIVER.
why: A field feeds a camp where it stands, so the family no longer lives from what it finds.
try: Press AGAIN for the next seed, or LOOK IN LAB to let this family go on.
```

```card id=evo.end.river
title: The river is reached
what: This run is won: the family came within sight of the river, the goal from MAZE and RIFT.
why: Stone lies only across the river; a hut needs it, and a field comes after a hut.
try: Press AGAIN for the next seed, or LOOK IN LAB to let this family go on.
```

```card id=evo.end.died_out
title: The line ended
what: This run is lost: no grazer of the line lives. Hunters may, but they are no family.
why: Every creature of a line comes from its founder, and nothing brings a dead line back.
try: Press TRY AGAIN and use FOOD, WOOD and STONE sooner: the same seed starts the same world.
```

```card id=evo.end.figures
title: The run in numbers
what: How long the run took, its newest generation, the most grazers alive at once, and its seed.
why: The seed sets the founder and the food, so two runs of one seed can be compared.
try: After a loss, press TRY AGAIN and see what your hand changes in the same world.
```

```card id=evo.end.ladder
title: The ladder of this run
what: Every step with its time and generation, CART and MINE too; a dim step was not reached.
why: A world loaded halfway knows less of a step from before: no generation, or only EARLIER.
try: Point at a step to read what it asks.
```

```card id=evo.end.tree
title: Family tree
what: Founder on top, each child one row below the parent that carried it, with a line from each.
why: Most branches end. At most 12 rows of 9 are drawn, the living and the largest first.
try: Follow the gold down to the living: how many of the founder's children still have a family?
```

```card id=evo.end.again
title: AGAIN
what: Starts a new run with the next seed: another founder, and food and stones in other spots.
why: The places of the large world and the rules set in LAB stay; what grows there changes.
try: Press Space, Enter, or anywhere beside the buttons.
```

```card id=evo.end.try_again
title: TRY AGAIN
what: Starts the same seed once more, from the same founder, and keeps the rules set in LAB.
why: Under the same rules and left alone it ends the same way; your hand or a rule changes it.
try: Drop FOOD where the family was hungry last time.
```

```card id=evo.end.lab
title: LOOK IN LAB
what: Opens this run in LAB, where the world goes on and a tap shows a creature's brain.
why: The run is over, but its creatures still tell why it went as it did.
try: Press PLAY in the top row to return to this card.
```

```card id=evo.end.launcher
title: LAUNCHER
what: Leaves this run and returns to the launcher.
why: ONE LINE, MAZE, RIFT and RIVER each begin at another place, and two of them ask for the river.
try: Start from MAZE: there the family wins by reaching the river.
```

```card id=evo.end.send
title: SEND
what: The grazer that had the most children goes to the open world: eight of it walk in by this name.
why: That world has families of its own, and nobody brings yours back: it lasts by its own strength.
try: Send one of a long run and one of a short run: which still lives after five minutes?
```

```card id=evo.end.refused
title: Not let in
what: Why the open world did not let this line in. This run and that world are as they were.
why: The open world takes four lines from elsewhere, so many creatures, and one kind of brain.
try: Press AGAIN or LOOK IN LAB: every other button still works.
```

```card id=evo.end.line_lasted
title: The line lasted
what: A line sent into this world lived thirty minutes here. ALIVE NOW tells how much is left of it.
why: Most lines from elsewhere die out within minutes, and nobody brings one back here.
try: Press KEEP WATCHING: the world goes on, and the line's panel tells how it fares.
```

```card id=evo.end.line_died_out
title: The line died out
what: The last creature of a line that was sent into this world has died.
why: The families of this world know its food and its hunters, and nobody brings a line back.
try: Send one after a longer run: a family that had more children often lives longer here.
```

```card id=evo.end.line_figures
title: The line in numbers
what: Its time in this world, how many generations it has had here, and the most of it alive at once.
why: A line has lasted after thirty minutes: by then most lines from elsewhere are gone.
try: Send another line, and compare its time and its most alive with these.
```

```card id=evo.end.go_on
title: KEEP WATCHING
what: Closes this card, and the open world goes on from here. Each line tells its end once.
why: The end of a line is not the end of this world: its own families live on.
try: Press Space, Enter, or anywhere beside the buttons.
```

## The objects

```card id=evo.object.grazer
title: Grazer
what: A creature that eats food: its own color, a rim in its tribe's color, brighter when fed.
why: Its brain is a small neural network; its founder learned it in another lab's school.
try: Click it to follow it, then press LAB to see its brain at work.
```

```card id=evo.newcomer.name
title: Name of a line
what: The name of a line sent into this world, over the one of it that has been here longest.
why: When that one dies, the name goes to the next: while the line lives, you can find it.
try: Click it to follow it, or press the line's panel to go to it from anywhere.
```

```card id=evo.object.hunter
title: Hunter
what: A creature that catches grazers: a red ring around a dark core.
why: A catch is worth less than a child costs, so hunters live only on many catches.
try: Click a hunter and watch it pick its prey.
```

```card id=evo.object.call
title: Call
what: A creature that calls: the pale circle grows with the call's loudness.
why: Others hear the loudest as a direction; where friends call, first that of kin or a friend.
try: In debug mode, click a caller: HEARD BY counts who heard it.
```

```card id=evo.object.body_starved
title: Body: starved
what: A creature starved here: its energy ran out. An empty circle marks it. It fades in a minute.
why: A body holds flesh and what energy was left; in a world with carcasses the hungry eat from it.
try: Count the empty circles around a camp whose food has run out.
```

```card id=evo.object.body_aged
title: Body: died of old age
what: A creature reached the end of its life here. An hourglass marks it; the body fades in a minute.
why: It often dies with energy left: in a world with carcasses that feeds the hungry who touch it.
try: Look for hourglasses where food is plentiful: few creatures starve there.
```

```card id=evo.object.body_caught
title: Body: caught
what: A hunter caught a grazer here. Three scratches mark it; the body fades in a minute.
why: The hunter swallows what it has room for; in a world with carcasses the rest stays on the body.
try: Follow a hunter by the scratches it leaves behind.
```

```card id=evo.object.empty_body_starved
title: Body: starved, nothing left
what: A creature starved here, as the empty circle says. Its body lies here for a minute.
why: Others ate what was left of it, so nothing is left to eat or to feed the ground.
try: Look for those who ate here: they are often still close by.
```

```card id=evo.object.empty_body_aged
title: Body: died of old age, nothing left
what: A creature died of old age here, as the hourglass says. Its body lies here for a minute.
why: Others ate what was left of it, so nothing is left to eat or to feed the ground.
try: Compare it with a body that is brighter: that one still holds food.
```

```card id=evo.object.empty_body_caught
title: Body: caught, nothing left
what: A hunter caught a grazer here, as the scratches say. Its body lies here for a minute.
why: The hunter, or others after it, ate what was left, so nothing is left to eat here.
try: Follow a hunter: where it is not hungry, it leaves more on the body.
```

```card id=evo.object.birth_ring
title: Birth
what: A newborn child: the ring goes with it for three seconds. It is drawn small until it is grown.
why: It got energy and a changed copy of a brain; two parents each give half of both.
try: Watch a well-fed grazer: it splits once it holds enough energy; two parents need less each.
```

```card id=evo.object.parent_line
title: Child to parent
what: Joins a child to each living parent until the child is grown, a fifth of its life.
why: A child starts beside the parent that carried it, but its own brain leads it away.
try: See which families stay together and which scatter.
```

```card id=evo.object.grass
title: Grass
what: Soil richer than ordinary, and than this place is by nature: more blades, richer soil.
why: Bodies left lying and the ash of fires feed the soil, and more food grows where it is rich.
try: Come back to a place of many deaths and look for food.
```

```card id=evo.object.road
title: Road
what: A way worn by grazers that carry wood or stone home: wider and lighter with more use.
why: Everyone is half as fast again on worn ground; where all is worn, the busiest ways show.
try: Watch a road for a while: it fades when nobody carries a load over it.
```

```card id=evo.object.trace
title: Trace
what: A way that loads went over, too little worn to be a road.
why: Nobody is faster on it yet; one or two more loads make it a road, and rest wipes it out.
try: Watch whether the next loaded grazer takes this way too.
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
try: Click the ground and choose FOOD to drop twelve pieces with the hand.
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

```card id=evo.object.flood
title: Flood
what: Water the hand let in: creatures stay out and food under it is out of reach.
why: Whoever stood here was washed to the edge. A camp in it loses its fire but not its stock.
try: Follow a creature that wants to cross and see it go round.
```

```card id=evo.object.river
title: River
what: Water three bodies wide: no creature can cross it but at a ford.
why: Stone grows only on the far bank, so a line that wants huts has to find a ford.
try: Follow a grazer with empty hands from its camp and see which way it takes.
```

```card id=evo.object.narrow_ford
title: Narrow ford
what: Stepping stones two bodies wide, in line with the stone on the far bank.
why: The short way to the stone, but hard to stumble on.
try: Watch whether a later generation goes here straight from the camp.
```

```card id=evo.object.wide_ford
title: Wide ford
what: Shallows five bodies wide, far below the stone.
why: Easy to stumble on, but the walk to the stone is long.
try: Compare the first grazers that cross with those that knew the way.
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
try: In debug mode, watch Wedges helped in the statistics rise.
```

```card id=evo.object.rift_gate
title: Rift gate
what: The purple gate in the east wall; it brightens with each impact.
why: Twelve separate impacts open it onto a food cache.
try: Open STATS and watch the rift's number as creatures push it.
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
try: Drag to the edge of the shaded squares and watch new ones appear.
```

```card id=evo.object.carried
title: Stones and a wedge
what: The stones a grazer gathered, or the wedge it crafted from two of them.
why: It carries the wedge to a work site to break the gate.
try: Follow a grazer with a wedge and see where it takes it.
```

## Camps and crafts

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
try: Open STATS and watch the count under the flame.
```

```card id=evo.camp.ground
title: Camp
what: A camp: trodden ground with a ring in its tribe's color, where its grazers bring material.
why: Everything a tribe builds starts here, from the pile its grazers carry in.
try: Wait until STATS shows a camp, then find its ring.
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
try: In LAB, click a camp with a cold hearth and choose FIRE to light it.
```

```card id=evo.camp.fire
title: Fire
what: A fire: it burns a piece of wood from the pile every twelve seconds.
why: It goes out when the pile runs dry; while it burns, the camp can build.
try: Watch the flame's count in STATS: a camp that loses its wood loses its fire.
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
try: Watch the hut in STATS light up after the first BUILDING.
```

```card id=evo.camp.store
title: Store
what: A store of wood and stone; its bar tells how full it is.
why: It holds four times a camp's pile, and carts take loads from it to camps that have little.
try: Follow a cart that leaves a store and see which camp it feeds.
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
try: Watch the metal in STATS climb.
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
try: Open STATS and look for the pick.
```

## The statistics

The statistics stay off the play screen: STATS in the top row, or STATISTICS in SETTINGS, opens them as a sheet from the bottom. One bar holds every life so far by how it ended, with those alive in gold; under it stand the curve of the living, the rings, the generation and what the world has built. Debug mode adds the exact counts and, in a wide window with room above, the census, the chronicle and the flows.

```card id=evo.hud.census
title: Census
what: In debug mode: the living tribe by tribe, hunters, food, and births and deaths per minute.
why: A tribe is the line of one founder; which tribe grows tells which school's lesson works.
try: Watch one tribe's bar take over over a few minutes.
```

```card id=evo.hud.tribe
title: Tribe
what: A tribe, its grazers alive. OPEN WORLD: meadow orange, maze sky blue, rift green, open yellow.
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
what: Deaths in the last simulated minute; beside it starved, old age and caught, as on the bodies.
why: Deaths that outrun births shrink the world until food piles up again.
try: Watch it climb after a boom.
```

```card id=evo.hud.lives
title: Every life so far
what: All lives as one bar, cut by how each ended; the gold part still lives.
why: The widest part shows what this family dies of most.
try: Rest the pointer on a part, or hold a finger on it, to read what it counts.
```

```card id=evo.hud.starved
title: Starved
what: The lives that ended without energy.
why: Moving costs energy, and only food gives it back: its own, or where friends share, a gift.
try: Drop food where the hungry ones are.
```

```card id=evo.hud.aged
title: Old age
what: The lives that lasted as long as a body can.
why: Dying old means it found food and stayed out of reach all its life.
try: See whether this part grows once the camp has a fire.
```

```card id=evo.hud.caught
title: Caught
what: The lives a hunter ended.
why: Only the light of a fire or the roof of a hut keeps hunters off.
try: Drop wood at the camp before night falls.
```

```card id=evo.hud.alive
title: Alive
what: The ones that live now. The hunters that come by night are not counted.
why: As long as one lives, the family goes on.
try: Compare it with the peak of the curve below.
```

```card id=evo.hud.energy
title: Energy
what: The mean energy of the living, as a share of the most a body can hold.
why: At zero a creature starves; with enough of it, it has a child.
try: Drop food and watch the ring fill.
```

```card id=evo.hud.diligence
title: Diligence
what: How readily the living work, on average. A diligent one fetches wood on little energy.
why: Children inherit it with small changes, so it drifts to what keeps a family alive.
try: Look at it again after ten generations.
```

```card id=evo.hud.fires
title: Fires
what: The camps whose fire burns now; dim: none.
why: Hunters stay out of a fire's light, and later crafts need its heat.
try: Drop wood at a camp to keep its fire going.
```

```card id=evo.hud.huts
title: Huts
what: The huts that stand now; dim: none yet.
why: No hunter catches whoever sleeps in a hut.
try: Drop wood and stone near a camp that has a fire.
```

```card id=evo.hud.fields
title: Fields
what: The fields laid out now; dim: none yet.
why: A field grows food beside the camp, so fewer starve.
try: Keep a camp with a hut fed and wait.
```

```card id=evo.hud.carts
title: Carts
what: The grazers that pull a cart now; dim: none yet.
why: A cart carries more in one trip.
try: Look for a grazer with two wheels behind it.
```

```card id=evo.hud.kilns
title: Kilns
what: The kilns that stand now; dim: none yet.
why: A kiln turns stone and wood into metal, and its smoke slows the camp's food.
try: Count the metal once the first kiln stands.
```

```card id=evo.hud.metal
title: Metal
what: The pieces of metal the camps hold now; dim: none.
why: An engine is built from metal.
try: Watch it drop when a camp builds an engine.
```

```card id=evo.hud.engines
title: Engines
what: The engines that stand now; dim: none yet.
why: An engine sows the field by itself.
try: Watch the field of a camp with an engine.
```

```card id=evo.hud.seed
title: Seed
what: In debug mode: the number this world was made from.
why: The same seed and settings run the same world again, step for step.
try: Note it to see this world again; the end card shows it too.
```

```card id=evo.hud.counts
title: Exact counts
what: In debug mode: the counts the picture leaves out, as plain numbers.
why: They matter when you study a world, not when you play it.
try: Compare Wedges placed with Wedges helped in a world with tools.
```

```card id=evo.hud.generation
title: Generation
what: The highest generation alive: how many births lie between it and a founder, the longest way.
why: A child gets the brain of one parent or a mix of two, slightly changed, so skill builds up.
try: Raise SPEED in LAB's RULES and watch it climb.
```

```card id=evo.hud.stats
title: Statistics button
what: STATS opens the statistics as a sheet from the bottom and closes it again.
why: The play screen holds the ladder, the world and the hand; the counts come on request.
try: Press STATS, read the counts, and press it again to give the world back.
```

```card id=evo.hud.statistics
title: Statistics
what: The whole family at a glance, on a sheet from the bottom; the world stays in view above it.
why: Numbers beside the world draw the eye from it, so they wait on a sheet until you ask.
try: Open it after a night and see how many were caught.
```

```card id=evo.hud.statistics_close
title: Close the statistics
what: Closes the statistics sheet, as STATS does.
why: The sheet covers the bottom of the world and, on a phone, the touch controls.
try: Close the sheet and play on.
```

```card id=evo.hud.rate
title: Running and UPS
what: In debug mode: whether the world runs, and its updates a second beside the rate you set.
why: The bar under the numbers is full when your machine keeps up with the set rate.
try: Raise UPS in the debug menu until the bar no longer fills.
```

```card id=evo.hud.time
title: Births and time
what: The children born so far, and how long this world has run in its own time.
why: Every life but the first ones starts with a birth.
try: Look again a minute later: do births come faster?
```

```card id=evo.hud.rift
title: Rift gate
what: The hits the gate has taken of the twelve it needs, or Open once it broke; dim: no hit yet.
why: It counts only separate pushes: one long push is one hit.
try: Watch when the count stalls and when it climbs.
```

```card id=evo.hud.tools
title: Wedges
what: The wedges made from stone so far; dim: none yet.
why: A wedge under the gate helps the next push open the rift.
try: In debug mode, compare it with Wedges helped.
```

```card id=evo.hud.camps
title: Camps
what: The camps that stand now; dim: none yet.
why: Wood and stone pile up at a camp, and everything else is built there.
try: Drop wood near a grazer and wait for its first camp.
```

```card id=evo.hud.chronicle
title: Chronicle
what: The last five things that happened, newest on top, each with its simulated second.
why: The world's history as it happens; older entries fade, so the new one is easy to find.
try: In debug mode, open STATS and wait for a craft: discoveries stand out in the accent color.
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
try: Open STATS and look for a new icon that lights up.
```

```card id=evo.chronicle.fire_lit
title: Fire lit
what: A camp lit its fire from wood its grazers brought.
why: Without a burning fire a camp cannot climb the ladder.
try: Find the camp's flame on the meadow.
```

```card id=evo.chronicle.fire_out
title: Fire lost
what: A camp's fire went out: it burned its last wood, or a flood came over it.
why: Fires need feeding; a lost fire stalls the camp until it burns again.
try: Watch the camp's wood pile before its fire goes out, or flood a camp that burns.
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
try: Open STATS and see how the lives ended.
```

```card id=evo.hud.night_clock
title: Night and day
what: The clock of a line: four minutes of day, then one of night, moonlit or dark in turn.
why: By night hunters come from the edge, more for a big family; only firelight or a hut stops them.
try: Feed the fire before the clock says NIGHT.
```

```card id=evo.chronicle.night_lit
title: Night with a fire
what: Night fell while a fire of the tribe burned; hunters walk in from the edge until dawn.
why: In a fire's light no hunter smells or catches a grazer, so the family sleeps safe by it.
try: Watch the hunters stop at the edge of the light.
```

```card id=evo.chronicle.night_dark
title: Night without a fire
what: Night fell on a tribe with no fire burning; hunters walk in from the edge until dawn.
why: Only a fire's light or a hut keeps hunters off: in the dark they catch whom they reach.
try: Count the family at dawn against nightfall.
```

```card id=evo.chronicle.died_in_night
title: Died in the night
what: A hunter caught the last grazer of the tribe by night.
why: No fire's light or hut kept the hunters off where the last of the family stood.
try: Open STATS: is any fire left?
```

```card id=evo.chronicle.crossed
title: Brought stone across
what: A grazer of the tribe carried the first stone from the far bank of the river back to a camp.
why: Stone grows only across the river; from now on the camp keeps the ford of its fastest trip.
try: Watch which ford the next grazers take.
```

```card id=evo.chronicle.named_birth
title: A named creature had a child
what: A creature with a name had a child; its later children count up in the same line.
why: Only those with a name are told; a line sent from elsewhere is told by its own panel.
try: Name a creature and count its children here.
```

```card id=evo.chronicle.named_death
title: A named creature died
what: How a creature with a name died: it starved, died of old age or was caught by a hunter.
why: A name makes its end worth telling; a line sent from elsewhere is told by its own panel.
try: Look for its body: the mark on it says the same.
```

```card id=evo.chronicle.reached
title: Reached a place
what: A grazer of the tribe came within sight of the meadow, the maze, the rift or the river.
why: The places lie far apart, so a line only finds one as its camps spread towards it.
try: Watch how long the line takes to the next place.
```

```card id=evo.chronicle.store_built
title: Store raised
what: A camp with two huts and a burning fire raised a store in place of a third hut.
why: A store holds four times the wood, and carts take loads from it to camps that have little.
try: Watch a loaded cart leave the camp instead of coming home.
```

```card id=evo.hud.mines
title: Mines
what: The mines at work now; dim: none any more.
why: A mine digs stone at home, so nobody has to fetch it from afar.
try: Let a tribe build an engine, then watch its camp for the first mine.
```

```card id=evo.hud.history
title: How many lived
what: The living over time, the last ten minutes at most, with the peak; hunters are red at the foot.
why: Booms and crashes show here at a glance.
try: Drop food and watch the curve rise a minute later.
```

```card id=evo.newcomer.panel
title: Lines from elsewhere
what: Each line sent into this world, in its own color: how many of it live, and how long it is here.
why: It has lasted after thirty minutes. A line that died out keeps the time it lived.
try: Press a line to go to the one that carries its name and follow it.
```

```card id=evo.hud.map
title: Map
what: Explored ground, a dot per group, the view in mint. A place fills once your line reaches it.
why: The world has no edge and creatures wander off; the map shows where each group lives.
try: Click a dot or a place's name to look there, or drag across the map.
```

```card id=evo.hud.map_fold
title: Fold the map
what: Folds the map to its title row, and opens it again; - folds, + opens.
why: On a phone the map takes up to half the width; folded, the meadow is yours.
try: Fold the map, follow a group, then open it to see where you went.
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

```card id=evo.hud.help
title: Help
what: The ? button: explain mode.
why: Everything on screen has a card like this one.
try: Rest the pointer on a creature, a part of the statistics or a button.
```

## The hand

The hand works from a menu beside what was clicked: the ground, a camp or a creature. It lists the tools that work there: in PLAY FOOD anywhere, and WOOD and STONE at a camp; in LAB also FLOOD, DROUGHT and HUNTERS on the ground, FIRE at a camp and MOVE on a creature. FOOD, WOOD and STONE hold three charges each, which refill.

```card id=evo.hand.menu
title: The hand
what: What your hand can do at the place, camp or creature you clicked. Its last line says how.
why: The hand acts at any time, also paused; a charge refills in ten seconds of the world's time.
try: Point at a line and see its reach in the world. A click uses it; by touch, a second tap does.
```

```card id=evo.hand.food
title: Food
what: Spends a charge to scatter twelve pieces of food within 2.5 units of the place or creature.
why: Food where the creatures are not shows who finds it, and how fast.
try: Drop food far from everyone and watch who comes.
```

```card id=evo.hand.wood
title: Wood
what: Spends a charge to give this camp five pieces of wood.
why: A fire burns a piece of the camp's wood every twelve seconds: five last the whole night.
try: At night, click the camp whose fire burns low and choose WOOD.
```

```card id=evo.hand.stone
title: Stone
what: Spends a charge to give this camp four stones.
why: A hearth, a hut and a kiln wait for stone; the hand shows what a camp does with it.
try: Give a young camp stone and watch for its hearth.
```

```card id=evo.hand.fire
title: Fire
what: Lights the camp's cold hearth; dim while the fire burns or no hearth stands. LAB alone has it.
why: The hand gives the first fuel; after that the camp burns its own wood.
try: In ONE LINE's LAB, click a camp with a cold hearth and choose FIRE.
```

```card id=evo.hand.flood
title: Flood
what: Water closes a round of 6 units for a minute: nobody enters, nothing grows. LAB alone has it.
why: It acts like a rock that comes and goes, so you can cut a way off. Nobody drowns.
try: Flood the ground between two camps and watch the creatures go round.
```

```card id=evo.hand.drought
title: Drought
what: Halves the wild growth for a minute, everywhere. LAB alone has it.
why: Sown fields ripen as before: a drought shows what a camp's fields are worth.
try: Start one and watch the food thin out while the countdown runs.
```

```card id=evo.hand.hunters
title: Hunters
what: Releases a pack of three hunters within 2.5 units of the place. LAB alone has it.
why: No hunters walk in to refill this pack: it lives while it catches, then dies out.
try: In ONE LINE's LAB, release a pack and watch the grazers flee or fall.
```

```card id=evo.hand.hunters_absent
title: Hunters, dimmed
what: Dimmed here: this world has no hunter to release. It was stored without a hunter founder.
why: The hand releases copies of the world's hunter founder, or of one the program schooled.
try: Start ONE LINE from the launcher: there, in LAB, HUNTERS releases a pack of three.
```

```card id=evo.hand.move
title: Move
what: Puts this creature elsewhere: choose MOVE, then click where it goes. LAB alone has it.
why: It keeps its brain and its load; what it does in a new place shows what it learned.
try: Take a loaded grazer far from its camp and watch whether it finds its way back.
```

```card id=evo.hand.flood_countdown
title: Flood
what: The seconds left of the flood the hand started.
why: When it falls, the food under it lies there again and a camp in it can light its fire.
try: Watch who comes back first when it reaches zero.
```

```card id=evo.hand.drought_countdown
title: Drought
what: The seconds left of the drought the hand started.
why: Until it ends the wild food grows at half its rate; fields grow as before.
try: In debug mode, watch the census's food count while it runs.
```

## A creature up close

A click on a creature follows it and a ring marks it. In [LAB](#the-lab-view) and in debug mode its senses' reach and its goal are drawn around it too; LAB opens its panel, and debug mode shows its whole brain at the right. Explain mode registers these drawings and the debug layers so that everything keeps its own card: the circles, which it counts as filled, and TERRAIN's outline of a rock, a rim just outside it, over the ground's areas (beyond the rift, the patches) and beneath the food, rocks and walls on them; the lines, and TERRAIN's outlines of walls and squares as their edges, over the ground and beneath the creatures' bodies.

```card id=evo.object.selection
title: Selected creature
what: The ring around the creature you clicked: you follow it, and LAB opens its panel.
why: One creature at a time shows how a brain turns what it senses into a move.
try: Click empty ground to let it go, or another creature to switch.
```

```card id=evo.object.reach
title: Reach of its senses
what: A circle around the selected creature: how far it sees kin, rocks and hunters.
why: It smells food or prey from three times as far, so its goal can lie outside the circle.
try: In LAB, turn SENSES on and off: on, every creature shows its circle.
```

```card id=evo.object.goal
title: Its goal
what: A line from the selected creature to its goal: food, prey, its work or a partner it goes to.
why: The GOAL rows of its brain are this line as it sees it; near a road they point along the road.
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
what: In debug mode, the selected creature's whole brain: senses at the left, actions at the right.
why: Each decision runs this small network once: senses in, a move and a call out.
try: Pause and press SINGLE TICK to watch one decision at a time.
```

```card id=evo.brain.title
title: Brain title
what: BRAIN or HUNTER, the creature's id, its generation (GEN) and its energy (E).
why: Its generation counts the births back to a founder, the longest way; energy keeps it alive.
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
why: One hears a single call, the loudest; where friends call, that of kin or a friend comes first.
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
what: Enter saves the name, Escape or a press beside it cancels, and an empty one clears it.
why: Up to 24 letters, digits, spaces or hyphens.
try: Clear a name by saving it empty.
```

```card id=evo.brain.goal
title: GOAL senses
what: The goal's direction, forward (F) and left (L), and its nearness (N).
why: The goal is food, prey, its work or a partner it goes to; all zero with none in reach.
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
what: The one call it hears: its direction, forward (F) and left (L), and its loudness (N).
why: It is the loudest, or where friends call that of kin or a friend; the brain gives it a meaning.
try: Select a listener of a caller and watch its HEAR rows.
```

```card id=evo.brain.hidden
title: Hidden units
what: Twelve units between the senses and the actions, each a weighted mix of the senses.
why: In a mind a unit also remembers; debug mode frames those that fade slowly.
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
why: Nobody taught a meaning. Where friends call, it is full while one it has a bond with is away.
try: In debug mode, click a caller: HEARD BY counts its listeners.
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

## The levels of the zoom

One world, four distances: the whole open world with its tribes' land, a region with its camps and a dot for each creature, a camp, and one creature with its name, its energy, its age, what it senses and what it hears. The bar at the right names them.

```card id=evo.zoom.bar
title: Zoom levels
what: Four distances to one world; the lit one is where you are now.
why: A tribe, a camp and a creature each show at their own distance, never all in one look.
try: Tap WORLD, then each one below it, and watch one turn into the next.
```

```card id=evo.zoom.world
title: WORLD
what: A tap glides out until the whole explored land fits: each tribe's ground and the camp fires.
why: One creature is too small to see from here, but its tribe is not.
try: Tap it and look which tribe holds the most land.
```

```card id=evo.zoom.region
title: REGION
what: A tap glides to the camps around the nearest one, each creature a dot in its tribe's color.
why: From here you see who lives where, what they built and where they walk.
try: Tap it after WORLD and count how many tribes share this ground.
```

```card id=evo.zoom.camp
title: CAMP
what: A tap glides to the camp nearest to the middle, or without a camp to the nearest creature.
why: Around a camp you see who shares a fire, a store and a hut.
try: Tap it after WORLD to land at a tribe's fire.
```

```card id=evo.zoom.creature
title: CREATURE
what: A tap glides in to one creature and follows it: the one you chose, or the nearest.
why: Up close you see what it senses, where it wants to go and its brain as it decides.
try: Tap a creature first, then tap CREATURE.
```

```card id=evo.zoom.territory
title: Tribe's land
what: The ground where one tribe's camps and grazers count most, in its color, with its name.
why: Where two tribes meet, the border lies where both count as much.
try: Zoom in slowly and watch the land turn into its creatures.
```

```card id=evo.zoom.migration
title: Migration
what: A family that moved within two minutes, from where its ancestor stood to where it is now.
why: Hardly any grazer lives that long: parents set out, and their children arrive.
try: Keep WORLD open for two minutes and see which tribe spreads, and where to.
```

```card id=evo.zoom.camp_light
title: Camp from afar
what: One camp: a warm glow while its fire burns, a small dot while it does not.
why: A lit fire is the first sign from afar that a tribe lives there.
try: Glide to it with CAMP.
```

```card id=evo.zoom.rays
title: What it senses
what: A line to the nearest thing in each of eight directions, red for a hunter, and one to its goal.
why: Its brain gets no picture of the world: only short senses like these, and calls it hears.
try: Follow it past a rock and watch the line grow short.
```

```card id=evo.zoom.brain
title: Its brain
what: The network that decides for it, on its own body: senses left, twelve units, actions right.
why: What lights up is what it feels and does now: orange for more, blue for less.
try: Follow it to food and watch GOAL light up and FWD answer.
```

```card id=evo.zoom.plate
title: Who it is
what: Its name or number, its energy as a share of what its body holds, and its age in seconds.
why: Energy is food in store: at zero it starves. A full AGE bar is the end of its life.
try: Follow one while it eats and watch ENERGY fill; name it in LAB.
```

```card id=evo.zoom.hearing
title: What it hears
what: A dashed line to the one whose call it hears, brighter as the call comes in louder.
why: A call reaches farther than its other senses: it can answer one that you do not see yet.
try: Watch HEAR light up in its brain when the line appears.
```

## The LAB view

PLAY and LAB are two views of one world, switched in the top row: the switch moves neither the time, the world, the camera, the followed creature nor the hand's charges. LAB adds the SEE row, the panel of the followed creature, the world's four rules behind RULES and the tools FIRE, FLOOD, DROUGHT, HUNTERS and MOVE. On a phone the rules, the statistics and the creature's panel share one sheet at the bottom: opening one takes the place of another. On a desktop the rules stand at the top left from the start and step aside only where the window has no room for both. In a window too narrow for a readable ladder beside the switch, the ladder takes a second row, and SEE becomes a strip under it that scrolls sideways.

```card id=evo.lab.play
title: PLAY
what: The view to play in: the world, the ladder and the hand's FOOD, WOOD and STONE.
why: PLAY and LAB are two looks at one world; switching changes nothing in it.
try: Switch to LAB and back while the world runs: nobody notices.
```

```card id=evo.lab.lab
title: LAB
what: The view to look closer: what creatures sense and think, eight tools and the RULES.
why: The world is the same one, at the same moment; only what you see of it changes.
try: Switch to LAB and tap a creature.
```

```card id=evo.lab.see
title: SEE
what: What LAB draws over the world: each button switches one drawing on or off.
why: The drawings show what the rules see, which the creatures' bodies do not.
try: Turn all of them off, then on, one at a time. On a narrow screen, drag the row sideways.
```

```card id=evo.lab.see_senses
title: SENSES
what: A circle per creature: how far it sees kin, rocks and hunters.
why: It smells food or prey from three times as far, so its goal can lie outside the circle.
try: Drop food just outside a creature's circle and watch it turn to it all the same.
```

```card id=evo.lab.see_goals
title: GOALS
what: A line from each creature to its goal: food, prey, wood, stone, its camp or its partner.
why: The brain steers toward the goal; the line shows what it is drawn to.
try: Drop food and watch the lines swing to it.
```

```card id=evo.lab.see_trails
title: TRAILS
what: Where each creature on screen walked in the last six seconds, fading with age.
why: A path shows a habit that one moment hides: circling, following, fleeing.
try: Compare the trail of a hungry creature with that of a fed one.
```

```card id=evo.lab.see_family
title: FAMILY
what: Lines between all living parents and children; those of the followed creature in gold.
why: A line lives on through its children: this shows who is whose.
try: Follow a creature with many children and see how far they spread.
```

```card id=evo.lab.see_density
title: DENSITY
what: How many creatures stand in each square: the fuller, the brighter.
why: A crowd eats its ground bare, and hunters go where the crowd is.
try: Drop food in an empty corner and watch the squares light up.
```

```card id=evo.lab.see_bonds
title: BONDS
what: Everybody's lines: pink between creatures that know each other, gold from parent to child.
why: Living side by side, sharing a fire or eating together makes familiar; a thick line is a bond.
try: Turn it on in a crowd, then off, and follow one creature to see only its own lines.
```

```card id=evo.lab.see_ground
title: GROUND
what: How rich the soil is, a percentage per square: 100 is ordinary, 0 is worn out.
why: Eating, feet and smoke wear it; ash and bodies left lying feed it. Rich ground grows most food.
try: Compare the squares around a busy camp with those where nobody comes.
```

```card id=evo.lab.rules
title: RULES
what: Opens and closes the world's four rules: food, mutation, night hunters and speed.
why: A rule you change works at once, so you see what it does to this very world.
try: Press RULES, drag FOOD GROWS to the left and watch the hungry spread out.
```

```card id=evo.lab.rule_panel
title: WORLD RULES
what: Four rules of this world; the small mark on a track is the value the world began with.
why: The rules shape who lives and breeds; the creatures' brains stay their own.
try: Drag a knob, press its track or turn the wheel over it. R picks one, Q and E move it.
```

```card id=evo.lab.rule_food
title: FOOD GROWS
what: How fast food grows, from none to two and a half times what the world began with.
why: Food sets how many can live: more of it feeds a crowd, less of it sorts the finders out.
try: Halve it, wait a minute and compare the bar under STATS.
```

```card id=evo.lab.rule_mutation
title: MUTATION
what: The chance that a child changes one weight of the brain it is born with.
why: Without change nothing new is born; with too much, children forget what parents knew.
try: Set it to 0% for some generations, then to 25%, and see which line does better.
```

```card id=evo.lab.rule_hunters
title: HUNTERS AT NIGHT
what: How many hunters a night brings; AUTO lets the world choose by the size of the crowd.
why: Hunters make a fire worth its wood. A change counts from the next nightfall.
try: Set it to 8 by day and see who has a fire lit when night falls.
```

```card id=evo.lab.rule_hunters_none
title: HUNTERS AT NIGHT
what: Dimmed: this world has no nights, so no hunters come with them.
why: The rule sets what a nightfall brings, and here no night falls.
try: Start ONE LINE from the launcher: its nights bring hunters.
```

```card id=evo.lab.rule_speed
title: SPEED
what: How fast time runs, from an eighth of the usual speed to eight times it.
why: Speed changes when you see a moment, not what happens in it.
try: Run a night at x8, then a hunt at x1/8.
```

```card id=evo.lab.rule_reset
title: RESET
what: Puts all four rules back to what the world began with; dimmed while nothing is changed.
why: The marks on the tracks show where the knobs go back to.
try: Change two rules, watch what happens, then press RESET.
```

```card id=evo.lab.rule_close
title: Close the rules
what: Closes the rules, as RULES does; what you changed stays changed.
why: The world behind them is yours again.
try: Close it and see your rules at work.
```

```card id=evo.lab.hint
title: Tap a creature
what: In LAB a tap on a creature opens its panel: its senses, goal, family and brain.
why: One creature at a time shows how a brain turns what it senses into a move.
try: Tap the founder.
```

```card id=evo.object.walk
title: Trail
what: Where this creature walked in the last six seconds, fading with age.
why: A path shows a habit that one moment hides.
try: Watch the trail bend when food drops nearby.
```

```card id=evo.object.family
title: Family line
what: Joins a living parent and child: gold if you follow one, or with BONDS on and FAMILY off.
why: A child has a changed copy of its parent's brain, or of a mix of the brains of two.
try: Follow a creature and count its gold lines.
```

```card id=evo.object.acquaintance
title: Acquaintance
what: These two know each other a little; the line grows thicker as they grow familiar.
why: Being near adds to it, a shared fire or meal adds more, and apart it fades.
try: Follow one of them and watch the line swell while they stay together.
```

```card id=evo.object.bond
title: Bond
what: These two know each other well, and both ways: a bond. A child of two parents comes of one.
why: Side by side it takes 5 to 20 seconds, by how they like each other; less at one fire.
try: Follow one of them and see how long the bond outlasts a walk apart.
```

```card id=evo.overlay.ground
title: Ground
what: How rich this soil is in percent; the paler, the poorer. Zoomed out, a square is an average.
why: Less food grows on poor soil. Worn soil recovers to what its own place gives, less in some.
try: Come back to a square after a camp has left it.
```

```card id=evo.overlay.density
title: Density
what: The creatures in this square: the brighter, the more, against the fullest one on screen.
why: Crowds share food, warmth and danger.
try: Watch the brightest square move as the food runs out.
```

```card id=evo.lab.panel
title: Creature panel
what: The followed creature up close: its senses, its goal, its family and its brain at work.
why: Together they tell why it does what it does.
try: Pause, then read them from the top down: what it senses, wants and does.
```

```card id=evo.lab.title
title: Creature
what: Its name or its number, its generation (GEN) and its energy (E) of the most it can store.
why: Its generation counts the births back to a founder, the longest way; energy keeps it alive.
try: Follow it for a while and watch its energy rise as it eats.
```

```card id=evo.lab.close
title: Close the panel
what: Closes the panel; the creature stays followed, and the next tap opens the panel again.
why: The world behind it is yours again without losing the creature.
try: Close it, then tap another creature.
```

```card id=evo.lab.follow
title: FOLLOW
what: Lit while the camera stays on this creature; press it to let go or to follow again.
why: At a high speed a creature leaves the screen fast.
try: Press it, drag the ground, then press it again to go back.
```

```card id=evo.lab.rename
title: RENAME
what: Gives this creature a name for this run.
why: The world waits while you type, so the creature does not walk off.
try: Press it, type a name and press Enter.
```

```card id=evo.lab.keep
title: KEEP
what: Saves this creature as a small text file: its name and the code of its brain and body.
why: A file outlives the run: give it to someone, or let it into the open world later.
try: Keep one, then open OPEN WORLD and choose LET ONE IN in its settings.
```

```card id=evo.file.note
title: The creature's file
what: Where the file went, or why it could not be written or let in.
why: A creature that is not let in changes nothing: the world is as it was.
try: Press anywhere to put this note away.
```

```card id=evo.lab.goal
title: GOAL
what: In words, what the creature is after now and what it carries there.
why: The gold line in the world points at the same place; the brain steers toward it.
try: Drop food beside a wanderer and watch the words change.
```

```card id=evo.lab.partner
title: PARTNER
what: The one it has its strongest bond with, and its tribe if it fits. Tap the name to go there.
why: A bond counts both ways, never between kin; of two that are as strong it is the nearer one.
try: Go to the partner and see whether this creature is its partner too.
```

```card id=evo.lab.parents
title: PARENTS
what: Who it was born from. Tap the name to go there; GONE means that one died.
why: Of two parents, each gave about half of the brain. A founder has no parents here.
try: Go from parent to parent, back to the oldest still alive.
```

```card id=evo.lab.children
title: CHILDREN
what: Its living children; +2 means two more than fit. Tap a name to go there.
why: What a creature does well lives on in its children, with small changes.
try: Go to a child and compare its brain with its parent's.
```

```card id=evo.lab.knows
title: KNOWS
what: How many living creatures it knows, of six at most, its own family not counted.
why: When a seventh comes near, the faintest that is away and no bond makes room.
try: Watch the number rise as it walks through a crowd.
```

```card id=evo.lab.food
title: Food in sight
what: The food within its circle, for a hunter its prey; the bar fills as it is nearer.
why: It smells food from further away too, so with 0 SEEN it can still have a goal.
try: Drop food at the edge of its circle and watch the bar.
```

```card id=evo.lab.rocks
title: Rocks in sight
what: The rocks, walls and world's edge in its senses' reach; the bar fills as the nearest is nearer.
why: Without this sense a creature would walk into every wall.
try: Watch the bar as it walks along a rock.
```

```card id=evo.lab.hunters
title: Hunters in sight
what: The hunters within its senses' reach; the bar fills as the nearest is nearer.
why: A grazer that reads this can flee before it is caught.
try: In a world with hunters, watch the bar when the creature turns and runs.
```

```card id=evo.lab.heard
title: Heard
what: The call it hears now, the loudest or, where friends call, a friend's; the bar is how loud.
why: Nobody taught what a call means; what listeners do is what it means to them.
try: Watch what it does when the bar jumps.
```

```card id=evo.lab.brain
title: Brain at work
what: Its brain now: thick lines carry a strong signal, orange for more, blue for less.
why: Each decision runs this small network once: senses in, a move and a call out.
try: Follow a thick line from a sense to the action it pushes. Debug mode shows every input.
```

```card id=evo.lab.inputs
title: Senses, grouped
what: Seven rows for its 32 inputs, x8 for eight directions; a square shows the strongest.
why: In groups the network is small enough to read while the creature walks.
try: Watch GOAL and HUNGER while it walks to food.
```

```card id=evo.lab.tab_senses
title: SENSES tab
what: Shows its senses: food, rocks, hunters and calls within reach.
why: A small screen shows one part of the panel at a time.
try: Open it while the creature passes a rock.
```

```card id=evo.lab.tab_goal
title: GOAL tab
what: Shows its goal in words and who it belongs with, with FOLLOW and RENAME.
why: A small screen shows one part of the panel at a time.
try: Open it and give the creature a name.
```

```card id=evo.lab.tab_brain
title: BRAIN tab
what: Shows its brain at work, its inputs in seven rows.
why: A small screen shows one part of the panel at a time.
try: Open it and watch which lines grow thick when food is near.
```

## The debug menu

```card id=evo.menu.panel
title: Debug menu
what: The panel of debug rows: time, speed, restart, zoom, layers, overlays and systems.
why: These rows change how the world runs and what is drawn, never its seed.
try: Open LAYERS and switch one layer on at a time.
```

```card id=evo.menu.running
title: Running
what: Whether the world runs; off pauses it, as Space does in debug mode.
why: A pause stops the ticks, not the drawing: you can still zoom, select and use the hand.
try: Pause, then press SINGLE TICK a few times.
```

```card id=evo.menu.single_tick
title: Single tick
what: Runs exactly one tick and leaves the world paused, as T does.
why: A tick is one step of every rule: sense, decide, move, eat, breed.
try: Follow a creature and step it tick by tick.
```

```card id=evo.menu.ups
title: UPS
what: Ticks per second, up to a million; slow motion is a share of it.
why: At high UPS generations fly by; the world stays the same world.
try: Double it a few times and watch the curve on the STATS sheet.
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
what: A circle per creature: how far it sees kin, rocks and hunters.
why: It smells food or prey from three times as far, so its goal can lie outside the circle.
try: Drop food just outside a creature's circle and watch it turn to it all the same.
```

```card id=evo.layer.goals
title: Goals
what: A line from each creature to its goal: food, prey, its work or a partner it goes to.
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
try: In LAB, click a camp with a cold hearth, choose FIRE and see the light appear.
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

```card id=evo.menu.systems
title: Systems
what: The steps of each tick, in the order they run; each can be switched off.
why: Each step uses what the earlier ones made, so switching one off shows its part.
try: Switch off GROW FOOD and watch the numbers fall.
```

```card id=evo.system.decide
title: Decide
what: Every tenth of a second each creature senses and its brain picks an action.
why: Without it all creatures go on with their last choice.
try: Switch it off and watch them run on past the food.
```

```card id=evo.system.move_and_eat
title: Move and eat
what: Each creature in turn moves, eats or hunts, spends energy and grows older.
why: This is living itself: without it the world stands still and nobody ages.
try: Switch it off: the creatures freeze while the food grows on.
```

```card id=evo.system.part_bodies
title: Part bodies
what: Pushes bodies that overlap apart.
why: A body takes room, so a crowd at one piece of food has to queue.
try: Switch it off and see a crowd fold into one spot.
```

```card id=evo.system.open_rift
title: Open rift
what: Opens the rift's gate after twelve impacts: a creature's push is one, a wedge three.
why: Only a world with a rift has a gate; elsewhere this step does nothing.
try: In the rift, watch the hits count up to the opening.
```

```card id=evo.system.breed_and_die
title: Breed and die
what: Those with enough energy have a child; the caught, the starved and the old leave.
why: Selection is this step: who eats well breeds, and who does not is gone.
try: Switch it off: the hungry live on and no child is born.
```

```card id=evo.system.grow_food
title: Grow food
what: New food appears, by pieces or on the plants.
why: Food is where all energy in the world comes from.
try: Switch it off and count how long the world lives on what lies there.
```

```card id=evo.system.work_camps
title: Work camps
what: Fires burn wood, kilns smelt, engines work, fields ripen and empty camps fall apart.
why: Only a world that settles has camps; elsewhere this step does nothing.
try: Switch it off and see a fire burn without wood.
```

```card id=evo.system.grow_materials
title: Grow materials
what: Loose wood and stone appear for the camps.
why: Without them no fire, hut or kiln can be built.
try: Switch it off and watch the building stop.
```

```card id=evo.system.rescue
title: Rescue
what: Lets founders return when a kind has almost died out.
why: It keeps a young world going until its children feed themselves.
try: Switch it off to see whether a tribe survives on its own.
```

```card id=evo.system.count_flood
title: Count flood
what: Counts down the seconds of a flood.
why: A flood falls when its time is up; without this step it stays.
try: Start a FLOOD in LAB, then switch this off.
```

```card id=evo.system.count_drought
title: Count drought
what: Counts down the seconds of a drought.
why: A drought ends when its time is up; without this step it stays.
try: Start a DROUGHT in LAB, then switch this off.
```

```card id=evo.system.turn_night
title: Turn night
what: Lets the pack of hunters come at nightfall and leave at dawn.
why: Only a world with nights has a pack; elsewhere this step does nothing.
try: Switch it off before dusk for a quiet night.
```

## The settings panel

```card id=evo.settings.panel
title: Settings
what: The lab's settings: statistics, Debug Mode, frame times, calm mode, sound, controls, HABITATS.
why: The world waits while this panel is open.
try: Turn STATISTICS off and on.
```

```card id=evo.settings.settings_button
title: Settings button
what: Opens the settings panel; Ctrl does too.
why: Every lab has the same panel, with its own rows.
try: Open it and read the controls.
```

```card id=evo.settings.gif_button
title: GIF button
what: Saves the last ten seconds on screen as a GIF; F9 does the same.
why: The lab keeps those frames while you watch, so you press after something has happened.
try: Press it and read in the note where the file is.
```

```card id=evo.settings.debug_button
title: Debug button
what: Opens the debug menu, in Debug Mode; Shift+Ctrl does too.
why: The debug menu runs time and shows the layers.
try: Open it and press SINGLE TICK while paused.
```

```card id=evo.settings.view
title: View
what: Shows the world from straight above (2D), tilted (2.5D) or in perspective (3D); TAB switches.
why: Only the camera moves; the creatures live the same run whichever view you choose.
try: Follow a creature and press TAB; the third press brings you back.
```

```card id=evo.settings.statistics
title: Statistics
what: Shows the family's statistics on a sheet from the bottom, as STATS does.
why: The bar tells what the eye misses: how each life so far ended.
try: Turn it on and watch which part of the bar grows.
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
what: Campfires burn steady, the brain panel's surprise frame holds still, CINEMA cuts, not glides.
why: Flicker and flashes can cause discomfort or seizures; the creatures still move as before.
try: Turn it on and watch a camp's fire.
```

```card id=evo.settings.sound
title: Sound
what: Plays short sound effects, at a low volume.
why: Clicks sound when a button takes them; the creatures live the same either way.
try: Turn it off, then open another lab: it stays off for the run.
```

```card id=evo.settings.volume
title: Volume
what: Sets how loud every sound plays, from 0 (silent) to 1; it starts at 0.3.
why: Softer clicks, the same clicks; the creatures live the same at any volume.
try: Drag it to 0: everything is silent while SOUND stays on, and it holds for the run.
```

```card id=evo.settings.data_folder
title: Data folder
what: Names the folder where the launcher keeps your settings, Dotio's records and your scene files.
why: They are plain files: copy the folder to the same place on another computer to take them along.
try: Press it to read how to move or forget them.
```

```card id=evo.settings.export
title: Export
what: Downloads everything this browser keeps for Kinetra-Lab as one file.
why: A browser keeps its data for itself; a file carries it to another browser or computer.
try: Export, then choose IMPORT in another browser.
```

```card id=evo.settings.import
title: Import
what: Takes a file of EXPORT, or a scene file of Demo, from your computer.
why: It replaces what this browser keeps under the same names, then the page starts again.
try: Import the file you exported elsewhere.
```

```card id=evo.settings.this_browser
title: This browser
what: Says whether this browser keeps your data or may clear it, and how much there is.
why: A browser may clear a page's data to make room, a phone's soonest, unless it agreed to keep it.
try: Press it to read what this browser answered, then EXPORT a copy.
```

```card id=evo.settings.let_one_in
title: LET ONE IN
what: Takes a file that KEEP made, also someone else's: eight of it walk into this open world.
why: This world has families of its own, so the line must last by its own strength.
try: Choose a file here, or drop it on the window.
```

```card id=evo.settings.sim_controls
title: Controls
what: The keys and clicks of Evo: follow, use the hand, pan, and the time keys of every lab.
why: The hand and the camera are all a watcher needs.
try: Click a creature, then drag the land to pan away.
```

```card id=evo.settings.debug_controls
title: Debug controls
what: The keys of the debug menu and the wheel's zoom.
why: Debug rows also take typed numbers.
try: Type a number into UPS.
```

```card id=evo.settings.habitats
title: Habitats
what: Back to the launcher's page of Evo, to start at another place or in the open world.
why: Four cards start one world, each at another place; OPEN WORLD goes on with the release's.
try: Start RIVER after ONE LINE and compare where the line settles.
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
why: The launcher keeps CALM MODE and SOUND for this run, in every lab.
try: Turn CALM MODE on, leave, and start another lab.
```
