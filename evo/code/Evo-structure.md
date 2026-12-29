# How Evo's code is laid out

Evo's code has one rule at its center: the world does not know whether anyone is watching. Everything the creatures do can run without a window, hundreds of times faster than on a screen. This page shows the parts around that center, what a world is made of, and where to find each rule.

## Table of contents

- [The parts](#the-parts)
- [The layers of a world](#the-layers-of-a-world)
- [Between two ticks](#between-two-ticks)
- [Where each rule lives](#where-each-rule-lives)
- [The index of places](#the-index-of-places)
- [What belongs to Kinetra](#what-belongs-to-kinetra)

[Evo](Evo) · [Documentation index](Home)

Subpages: [What must stay true](Evo-contracts) · [Changing Evo](Evo-changing) · [Finding the moments worth showing](Evo-structure-stories)

## The parts

```mermaid
flowchart TD
    Program["kinetra_evo: the program"] --> School
    Program --> Presentation
    Program --> Saves["Saves: the shared store"]
    Launcher["The launcher"] --> Presentation
    Presentation["Presentation: session and drawing"] --> Logic
    Saves --> Logic
    School["School: the teachers"] --> Logic["Logic: the world and its rules"]
    School -->|reads| Labs["Demo, Dotio and i4sim"]
    Logic --> Simulation["Kinetra::Simulation"]
```

*Takeaway:* everything rests on the logic, which needs only the half of Kinetra that computes; the school is the only part that sees other labs.

- **Logic** (`kinetra_evo_logic`) holds creatures, brains, the world, camps, plants, duels, and the text formats. It also holds the stored schools and the stored open world, which is why the launcher can start a world without holding school.
- **School** (`kinetra_evo_school`) runs the other labs and turns what it sees into [lessons](Evo-schools-and-duels-teachers).
- **Presentation** (`kinetra_evo_presentation`) opens a session in the window, draws it with its panels and [the card at the end](Evo-playing-end#in-the-code), and records films through the engine's GIF writer, [`Kinetra::Film`](https://github.com/SMB-M87/Kinetra/wiki/Engine-architecture-libraries#writing-a-gif). It never sees the school.
- **Saves** (`kinetra_evo_saves`) writes to the store the labs share. The logic can turn a world into text but never opens a file.

The headers are in [include/evo](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo), one per subject, with the school and the presentation in folders of their own.

## The layers of a world

```mermaid
flowchart TD
    Session["Session: window, panels, input"] --> App["Application: clock, camera, selection, the hand"]
    App --> World["World: the rules and one tick"]
    World --> Terrain["Terrain: rocks, walls, open squares"]
    World --> Food["Food, patches or plants"]
    World --> Creatures["Creatures: brain, body, temperament, know-how"]
    World --> Camps["Camps and loose material"]
    World --> Records["Records: chronicle and counts"]
```

*Takeaway:* the `World` holds every rule and every thing; what is above it only runs, shows and touches it.

The `World` ([world.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/world.h)) is made from three things: its settings, a seed and a list of founders. Every number of the rules is a field of `WorldSettings`. Terrain is laid out once at the start, except on endless land, where it appears as someone comes near.

The `Application` ([application.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/application.h)) is a world in use: how fast it runs, where the camera is, who is selected, how many charges your hand has left, whether you look at PLAY or LAB. It too has no window, so tests can click and drag without one, and [a program can steer it](Evo-reference-control). It also tells a `WorldWatcher` when a world begins, ticks, restarts and ends, which is how a run is [observed](Evo-reference-observed).

For a world of one line the `Application` keeps three records beside the world, all read from it after each tick: the `Ladder` with the steps reached, the `Lineage` with every member of the family, and the `RunEnd` once the run is won or lost. The world knows none of them, so they change no fingerprint.

A `Configuration` ([configuration.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/configuration.h)) is one of eleven named combinations of settings, such as MAZE WITH HUNTERS. The names give each world its title and its explain card. The large world has no name of its own: `regions_settings()` makes it for a start, and it goes by the name of that place.

## Between two ticks

The window usually draws more often than the world moves, or less. So it does not draw a creature where the last tick left it, but somewhere between its last two positions, at the share of the next tick that has already passed (`drawn()`). What you see is therefore never ahead of the world, and slow motion glides. Leaning, swinging tails and walking legs are worked out while drawing. No rule reads them.

The [three views](Shared-views) work the same way. The world stays flat; only drawing and pointing know a height. All heights and sizes stand once, in [picking.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/picking.h). It needs no window and makes the lists of shapes that drawing, clicking and explain cards share.

A tilted view shows more endless land than 2D. The world must not lay out that extra land, or the run would depend on the view. It lays out at most what the 2D window would show, and [nothing when you look from afar](Evo-window-zoom#looking-from-afar-explores-nothing); `TerrainLook` ([open_terrain.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/open_terrain.h)) works out the squares beyond it in a store of its own. So does [a film of one event](Evo-playing-cinema#a-film-that-starts-before-the-event), in 2D too.

## Where each rule lives

Names without a class are members of `World`. The files are in [src/](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src).

| Rule | Function | File |
| --- | --- | --- |
| The order of a tick | `World::TickPipeline`; names in `tick_systems` | `world.h`, `tick_systems.h` |
| One creature's turn, and what living costs | `live()` | `world.cpp` |
| The [rules that change while it runs](Evo-rules) | `rules()`, `set_rules()` | `rules.cpp`, `world.cpp` |
| What a creature senses and is drawn to | `senses_near()`, `attractor_near()` | `world.cpp`, `senses.cpp` |
| A decision, learning, mutation | `Brain::decide()`, `learn()`, `reinforce()`, `mutated()` | `brain.cpp` |
| Moving, and being stopped | `move()`, `move_body()`, `travel()` | `world.cpp` |
| Eating and hunting | `eat()`, `hunt()`, `take_share()` | `world.cpp` |
| Pushing bodies apart | `part()` | `world.cpp` |
| Birth, death, newcomers | `breed_and_die()`, `rescue()` | `world.cpp` |
| A [line sent in](Evo-schools-and-duels-world#send-a-creature-of-your-own), its file and its report | `admit_line()`; `read_newcomer()`, `NewcomerWatch`, `line_report()` | `newcomer.cpp` |
| Where a line goes from the window, and [its way in](Evo-playing-newcomer#in-the-code) | `open_world_destination()`, `walk_in()`, `let_in()` | `destination.cpp` |
| Food | `grow_food()`; `grow_plants()` and `Plants` | `world.cpp`, `ecology.cpp` |
| The [ground that wears, and the seasons](Evo-ground) | `Ground`, `Climate`; `wear_ground()`, `food_season()` | `ground.cpp`, `climate.cpp`; `settling.cpp`, `world.cpp` |
| [Carcasses, and children that grow](Evo-carcasses-and-growth) | `Carcasses`; `lay_carcass()`, `feed_on_carcasses()`, `decay_carcasses()`; `young()`, `grow_out_of_walls()` | `carcass.cpp`, `genes.cpp`, `world.cpp` |
| [Family and bonds](Evo-family-and-bonds#in-the-code) | `meet()`, `remember()`; `relations_of()`, `links_shown()`; `relation_rows()` | `bonds.cpp`; `presentation/lab_view.cpp` |
| [Two parents](Evo-family-and-bonds-parents#in-the-code) | `mate_of()`, `attraction()`; `split_energy()`; `crossed()` | `bonds.cpp`; `world.cpp`; `genes.cpp`, `brain.cpp` |
| [What creatures do for each other](Evo-family-and-bonds-acts#in-the-code) | `partner_of()`, `way_to_partner()`, `share()`, `call_of()`; `blocked()` | `bonds.cpp`; `settling.cpp` |
| [Births, deaths and soil in the window](Evo-window-traces#in-the-code) | `BirthsDeaths`; `fallen_bodies()`, `young_children()`, `grass_blades()`; `richness_grid()` | `births_deaths.cpp`, `presentation/births_deaths.cpp`, `overlays.cpp` |
| [The levels of the zoom](Evo-window-zoom#in-the-code) in the window | `zoom_shares()`, `sense_rays()`; `Application::glide_to()` | `zoom_levels.cpp`; `application.cpp` |
| [The tribes' land, and families that move](Evo-window-zoom-land#in-the-code) in the window | `territories()`; `Migrations`, `migration_arrows()` | `territories.cpp`; `migrations.cpp`, `presentation/world_drawing.cpp` |
| [A creature's brain on its body](Evo-window-zoom-brain#in-the-code) in the window | `brain_place()`; `brain_now()`; `draw_brain_in_place()` | `picking.cpp`; `inspection.cpp`; `presentation/brain_in_place.cpp` |
| Camp work, and where to walk for it | `settle()`, `settle_target()` | `settling.cpp` |
| Fire, light and shelter | `tend_fire()`, `lit()`, `sheltered()` | `settling.cpp` |
| What a camp wants, costs and builds | `wants()`, `cost_of()`, `raise()` | `settling.cpp` |
| What a tribe fetches | `demand_of()`, `takes()` | `settling.cpp` |
| [Roads, and who follows them](Evo-roads-and-stores) | `Roads`; `goal_of()`, `attractor_of()` | `roads.cpp`; `world.cpp` |
| [Stores, and carts that haul](Evo-roads-and-stores#a-store) | `raise_store()`, `load_to_haul()`, `haul_end()`; `camp_for()` | `stores.cpp`; `settling.cpp` |
| [The lines of the roads](Evo-roads-and-stores#from-wear-to-a-picture) in the window | `RoadLines`; `draw_roads()` | `overlays.cpp`; `presentation/world_drawing.cpp` |
| [A flood](Evo-hand-flood#in-the-code) | `start_flood()`; `WayOut` | `flood.cpp` |
| [Moving a creature by hand](Evo-hand-move#in-the-code), and where one can stand | `move_creature()`; `standing_for()`, `can_stand()` | `hand_move.cpp` |
| Gate and stone tools | `open_rift()`, `work()` | `world.cpp`, `crafting.cpp` |
| Trips and fords | `River`, `Wayfare` | `river.cpp`, `wayfaring.cpp` |
| The [large world's](Evo-habitats-regions) places, walls and water | `region_places()`, `region_walls()` | `regions.cpp` |
| What grows near home there, and reaching a place | `region_resource_box()`, `see_regions()` | `world.cpp` |
| Which moments are [worth showing](Evo-structure-stories) | `Stories` | `stories.cpp` |
| Which of them the camera [films](Evo-playing-cinema#in-the-code), and its caption | `Director`; `caption_lines()`, `DocumentaryView` | `director.cpp`; `captions.cpp`, `presentation/documentary_view.cpp` |
| Listing and filming those scenes | `list_scenes()`, `SceneFilm`; `record_scene()` | `scene_run.cpp`; `presentation/scene_recording.cpp` |
| How a run ends | `run_end()`, `has_ending()`, `goal_of()` | `run_end.cpp` |
| Storing and restoring | `store()`, `restored()` | `world_state.cpp` |

## The index of places

Each creature has to know what is near it. Comparing every creature with every other would make a world of a thousand cost a hundred times as much as a world of a hundred. Instead, the world sorts everything by place and looks only nearby. The cost of a tick then grows about as fast as the population.

Points, which are creatures and food, go into Kinetra's `PointIndex`; rocks and walls go into a `SpatialGrid`. Two questions that every creature asks are answered for all of them at once: whom each one senses, at each decision, and whom each one may touch, at each tick.

The rule that keeps this safe: a lookup may find too many, never too few, and it visits what it finds in the same order as a plain pass over everything would. The exact test is then the same as before. That is why a world with the index is the same as one without it, bit for bit, and a test compares the two.

A thousand creatures run at about 36 times real time on one processor thread ([findings](Evo-findings)).

## What belongs to Kinetra

Evo owns what is about creatures: their senses, energy, camps, schools. What would hold in any simulation is Kinetra's, such as random numbers, lengths and directions, collisions, lookups by place, grids that spread, groups, snapshots and the clock. The settings panel, the explain cards and the shared store come from the [labs' shared code](Labs).

Evo has one liberty the other labs do not have. A mechanism whose shape is still being found may start here and move to Kinetra once it has settled ([Evo's own rules](Work-agent-guide#evos-own-rules)).
