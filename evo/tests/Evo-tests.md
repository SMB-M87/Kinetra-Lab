# How Evo is tested

How do you test a world that evolves, when nobody can say beforehand what should happen? Evo's tests do not ask whether creatures turn out clever. They ask whether the rules hold: whether the same start gives the same world, whether energy adds up, and whether a stored world goes on as if it had never stopped. What a school or a craft is *worth* is measured instead.

## Table of contents

- [Commands](#commands)
- [Six ways to test a living world](#six-ways-to-test-a-living-world)
- [Areas](#areas)
- [What is not tested](#what-is-not-tested)

[Evo](Evo) · [Project overview](Project-overview) · [Documentation index](Home)

Subpages: [Testing brains and schools](Evo-tests-minds) · [Testing the world, bodies and ecology](Evo-tests-world) · [Testing camps, one line, night and river](Evo-tests-settling) · [Testing files, replays and the program](Evo-tests-storage) · [Testing the window and the hand](Evo-tests-window) · [Testing the hand and what a finger does](Evo-tests-window-hand) · [Evo's experiments](Evo-tests-experiments)

## Commands

```sh
cmake --build --preset dev --target kinetra_evo_tests kinetra_evo kinetra_evo_explain_tests kinetra_evo_record_tests \
    kinetra_evo_control_tests kinetra_evo_bench_adapter_tests kinetra_bench
ctest --preset dev -R '^kinetra_evo|^kinetra_bench_standard:evo'
cmake --build --preset graphics --target kinetra_evo_presentation_tests kinetra_evo
ctest --preset graphics -R 'kinetra_evo_graphics|kinetra_smoke:evo'
```

The first pair needs no window. It includes `kinetra_evo_bench_standard`, which takes about a minute and which a pull request's CI [leaves out](Evo-tests-experiments#checking-that-nothing-changed). The second draws, and needs OpenGL.

## Six ways to test a living world

**1. A small scene with one question.** Put one grazer next to a fire and one without, let a hunter come, and see who is caught. Most tests look like this. They use a meadow without rocks, food or rescue, and a brain that does exactly as told, so that only the rule in question can decide the outcome.

**2. A fingerprint.** A seeded world runs for a while, and everything that happened becomes one number. That number is recorded, and must come out the same on every platform. A fingerprint does not say what is *right*, only that something changed. That makes it a strong guard when you add an option or make something faster: if you meant to change nothing, it may not move. If you did mean to change the rules, record it again and say so.

**3. Stop and go on.** A world is stored, restored and run next to the original, and the two are compared every tick. Anything forgotten in the file shows up as a difference.

**4. Books that must balance.** In the closed ecology every unit of energy is booked. The test adds everything up again after each tick. There is no expected world here, only a sum that has to be right.

**5. The old way next to the new.** The fast search for neighbors is compared with a plain one, and a converted brain with the one it came from, to the last bit.

**6. Reading the picture.** The window draws a frame, and the test looks up the color where a creature, a fire or a button should be.

Whichever you use, make sure the test can fail. The crowd test for example runs with bodies, where creatures must stay apart, and without, where they must pile up.

## Areas

| Area | Files in `labs/evo/tests` | Page |
| --- | --- | --- |
| Senses, brains, minds | `brain_tests`, `mind_tests` | [Brains and schools](Evo-tests-minds) |
| Schools and exams | `school_tests`, `graduates_tests`, `trials_tests` | [Brains and schools](Evo-tests-minds) |
| The meadow, hunters, patches, the rift, tools | `world_tests`, `crowd_tests` | [The world](Evo-tests-world) |
| Bodies, movement, ecology | `body_tests`, `movement_tests`, `plants_tests` | [The world](Evo-tests-world) |
| [Family and bonds](Evo-family-and-bonds) | `bonds_tests`, `two_parents_tests`, `acts_tests` | [Bonds](Evo-family-and-bonds#in-the-code), [two parents](Evo-family-and-bonds-parents#in-the-code), [acts](Evo-family-and-bonds-acts#in-the-code) |
| Camps and crafts | `settling_tests` | [Camps, night and river](Evo-tests-settling) |
| One line and its end, night, river, the large world | `ladder_tests`, `run_end_tests`, `night_tests`, `river_tests`, `regions_tests` | [Camps, night and river](Evo-tests-settling) |
| The live rules, the systems of the tick | `rules_tests`, `systems_tests` | [The world](Evo-tests-world) |
| Commands, records of a steered run | `control_tests` | [Files and the program](Evo-tests-storage) |
| Experiments | `bench_adapter_tests` | [Experiments](Evo-tests-experiments) |
| Stored worlds, codes, generations | `world_state_tests`, `random_state_tests`, `code_tests`, `archive_tests`, `saves_tests` | [Files and the program](Evo-tests-storage) |
| The release's world, a creature sent in, replays, observing | `open_world_tests`, `newcomer_tests`, `record_tests`, `observatory_tests` | [Files and the program](Evo-tests-storage) |
| Options of the program | `CMakeLists.txt`, `*.cmake` | [Files and the program](Evo-tests-storage) |
| Session, groups, overlays | `application_tests`, `clusters_tests`, `overlays_tests` | [The window](Evo-tests-window) |
| The hand, its menu, and fingers | `application_tests`, `hand_menu_tests`, `explain_tests`, `flood_tests`, `hand_move_tests`, `hand_move_view_tests` | [The hand](Evo-tests-window-hand) |
| The three views, and pointing in them | `picking_tests`, `pointing_tests`, `scene_view_tests`, `open_terrain_tests` | [The window](Evo-tests-window#the-three-views) |
| The [levels of the zoom](Evo-window-zoom), the tribes' land, families that move and the bar | `zoom_levels_tests`, `migrations_tests`, `zoom_bar_tests` | [The window](Evo-tests-window#the-levels-of-the-zoom) |
| The [moments worth showing](Evo-structure-stories) | `stories_tests` | [How they are found](Evo-structure-stories) |
| [CINEMA](Evo-playing-cinema): the choice of scenes, the captions, the list and the film of one | `director_tests`, `documentary_view_tests`, `scene_run_tests`, `film_file_tests` | [How it films](Evo-playing-cinema#in-the-code) |
| Drawing, films, explain cards, the map's places, the card at the end | `presentation_tests`, `explain_tests`, `places_tests`, `end_screen_tests` | [The window](Evo-tests-window) |

The names of the cases say what each one holds; `ctest --preset dev -N -R '^kinetra_evo'` lists them. Two cases run for a real program's time and are worth knowing: `kinetra_evo_arguments:one-founder-pace`, which guards the balance of the opening world, and `kinetra_evo_arguments:world`, which stores and continues an ordinary world, one of bodies and one of the closed ecology.

## What is not tested

- How well a whole curriculum teaches, and where evolution goes over long runs. Both are watched and [measured](Evo-findings).
- What schools, calls, crafts, industry and diligence are worth. A test may keep a clear relation, such as "a pupil eats more than a random brain", but never an exact number.
- The drawing of a cart behind its puller, and the puffs above a kiln.
- The limit of eight kept paths per generation on the river, because no run makes that many trips.
