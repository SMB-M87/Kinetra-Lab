# Optimization 6: game theory in Dotio and tuning by search

Status: proposed · Issue: [#248](https://github.com/SMB-M87/Kinetra-Lab/issues/248) · Related: [paths, path smoothing and fields](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-paths-smoothing) ([#247](https://github.com/SMB-M87/Kinetra-Lab/issues/247)), [planning and assignment in i4sim](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-04-optimization-planning-assignment) ([#246](https://github.com/SMB-M87/Kinetra-Lab/issues/246)), [test foundation](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation) ([#243](https://github.com/SMB-M87/Kinetra-Lab/issues/243))

Dotio's pursuers each plan the shortest route to the player and follow it alone: two pursuers queue on the same route, and a loop in the braided maze lets the player circle away from both. This document designs enemies that decide where to go by game search: the pursuers near the player form a group that searches one game against a player assumed to evade as well as it can, by minimax with alpha-beta and iterative deepening, or Monte Carlo tree search where the group's tree is too wide, so they cut the player off together. A strength setting (search budget, group size, noise, reaction time) has today's AI as its lowest level and a middle level as the default. Retrograde analysis gives the exact capture value of bounded mazes, which measures how far the enemies are from optimal. Separately, the tuning parameters of every lab are searched against the harness by CMA-ES, choosing the candidate with the best worst seed. It is the design step of #248 and changes no code. The load-bearing choices were settled with the user on 2026-12-04 in #248; the rest follows from them and is recorded under [Decisions](#decisions).

## Table of contents

- [What Dotio and the harness do now](#what-dotio-and-the-harness-do-now)
- [Goals and non-goals](#goals-and-non-goals)
- [Acceptance](#acceptance)
- [Design](#design)
  - [The game the pursuers search](#the-game-the-pursuers-search)
  - [The search](#the-search)
  - [Groups that cut off together](#groups-that-cut-off-together)
  - [Strength](#strength)
  - [The exact capture value](#the-exact-capture-value)
  - [The scripted player](#the-scripted-player)
  - [Tuning by search](#tuning-by-search)
- [Kinetra and Lab](#kinetra-and-lab)
- [Plan in pull requests](#plan-in-pull-requests)
- [Decisions](#decisions)
- [Test plan](#test-plan)
- [Review](#review)
- [Verification](#verification)
- [Open points](#open-points)

[Issues](https://github.com/SMB-M87/Kinetra-Lab/issues) · [Project overview](../../README.md) · [Documentation index](../README.md)

## What Dotio and the harness do now

| Where | What it does | Code |
| --- | --- | --- |
| Dotio's pursuit | `Pursue::decide` plans a route to the player (`follow_target`) when the enemy has none or the player left the route's last cell: eight-neighbor A* on the grid's `WeightedGrid` (`plan_route`). Each enemy plans alone and knows the player's position, also out of sight; no enemy knows what another does | [state.cpp](../../labs/dotio/src/ai/state.cpp), [route.cpp](../../labs/dotio/src/navigation/route.cpp) |
| Hidden kamikaze | The same route to the player | [state.cpp](../../labs/dotio/src/ai/state.cpp) |
| Sight | A line from the enemy to the player that crosses no wall cell, at any distance (`Enemy::is_in_line_of_sight`). Sight ends a pursuit: the enemy attacks | [enemy.cpp](../../labs/dotio/src/entities/enemy.cpp) |
| Decisions | `Every<3, Decide>`: every enemy decides at 20 Hz in pool order, on one thread | [tick.h](../../labs/dotio/include/dotio/frame/tick.h) |
| Randomness | One stream per purpose from the seed and a tag: population, wander, behavior, placement | [simulation.cpp](../../labs/dotio/src/simulation.cpp) |
| Strength | The difficulty presets vary speed, fire interval, lead, pursuit cycles and spawning (`DifficultySettings`), and `EnemyTuning` the forces; nothing sets how well an enemy thinks | [difficulty.h](../../labs/dotio/include/dotio/difficulty.h) |
| Dotio's objective | Validity, then pursuit success, then pursuit duration; maximized on Hard, held in a band on Easy and Medium ([D10 of #243](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#d10-dotios-objective)). Measured today: pursuit success 70.9 %, 91.5 % and 98.6 %, pursuits of 4.00, 2.96 and 2.06 s on Easy, Medium and Hard | [Dotio's paths](../../labs/dotio/README.md#paths) |
| The scripted player | Walks to random free cells and shoots at the nearest enemy in sight; one strategy for every seed, which never evades | [bench_adapter.cpp](../../labs/dotio/tests/bench_adapter.cpp) |
| The harness | `kinetra_bench` compares variants on paired seeds under gates and reports the candidate's worst seed per scenario with its replay command; `Kinetra::Experiment` holds the runner and the statistics. Nothing searches parameters | [harness](../../tools/bench/README.md), [runner.h](../../external/Kinetra/include/kinetra/experiment/runner.h), [statistics.h](../../external/Kinetra/include/kinetra/experiment/statistics.h) |
| Tuning parameters | Dotio's presets and forces; Demo's `MotionTuning` and `WanderTuning`; i4sim's `MotionSettings` (speed, acceleration, horizon) and the constants of its steering profiles, most of which no variant can set | [difficulty.h](../../labs/dotio/include/dotio/difficulty.h), [tuning.h](../../labs/demo/include/demo/world/tuning.h), [model.h](../../labs/i4sim/include/i4sim/simulation/model.h) |

On Hard the pursuers already find the scripted player in 98.6 % of their pursuits, since it does not evade: a stronger opponent shows there in the pursuit's duration, and against a player that runs ([the scripted player](#the-scripted-player)).

## Goals and non-goals

Goals:

- Dotio's pursuers decide where to go by game search: minimax with alpha-beta and iterative deepening, Monte Carlo tree search only where the tree is too wide; deterministic per seed.
- Enemies cut the player off together: one search per group of pursuers around the player.
- A strength setting whose lowest level is today's AI, bit for bit, and whose default is a middle level.
- The exact capture value of bounded mazes by retrograde analysis, and the enemies' distance from it as a measure.
- Tuning parameters of every lab searched by CMA-ES against the harness, choosing the best worst seed; tuned values become the default only through a pull request with the bench evidence and one re-recording.
- Generic parts in Kinetra; Lab's steps behind switches; one re-recording at the end.

Non-goals:

- Any code, test or recording change; this document is text only.
- Dotio's other decisions: Attack's distance and shooting, Recover's shelter search, Wander, the fuzzy kamikaze rule and spawning stay as they are. The search decides only where a pursuer goes while the player is out of its sight.
- What enemies know: they know the player's cell, as today; a search over a belief of where a hidden player is, is not in this track.
- Bayesian optimization (CMA-ES was chosen); a change of the harness's verdict rule; the engine's profile-driven speed-ups, which resume after this track.

## Acceptance

Measured with `kinetra_bench` in three new Dotio experiments ([D12](#d12-acceptance-gates)), each with today's AI (`{"strength": 0}`) as the baseline. Gates pool over an experiment's scenarios, so the difficulties held in a band have their own file.

| Experiment | Runs | Gates |
| --- | --- | --- |
| `game-hard.json` | Hard with today's walker (`hard`) and with the [mixed player](#the-scripted-player) (`hard:mixed`); 30 seeds of 180 s; candidate the default level 2, level 4 reported | Pursuit duration (`pursuit_s`) *better* beyond 10 %; pursuit success *not worse* within 1 %; wall overlaps *not worse* within one enemy-tick per run; stuck episodes *not worse* within 10 % |
| `game-band.json` | Easy and Medium, both players; 30 seeds of 180 s; candidate level 2 | Pursuit success and pursuit duration *equivalent* within 10 % of today's (the band); wall overlaps and stuck episodes as above |
| `capture.json` | Bounded arenas with one and with two pursuers (`capture-1`, `capture-2`), 200 seeds each, the abstract game alone ([capture value](#the-exact-capture-value)); candidate level 2, level 4 reported | Capture gap *better* beyond 25 %; uncaptured starts *not worse* |

Beside the gates:

| Check | Pass |
| --- | --- |
| Level 0 is today's AI | [standard.recording.csv](../../labs/dotio/experiments/standard.recording.csv) equal bit for bit with `{"strength": 0}`, which is the default until the last step |
| Determinism | Every level gives the same runs on one and four threads, and on Linux and Windows (the search counts in integers) |
| Speed | Ticks per second at level 2 at least 75 % of level 0's, at level 4 at least 50 %; the slowest decision at level 2 below 2 ms (Release), a new column `slowest_decision_ms` |
| Strength orders | Pursuit duration on `hard:mixed` and the capture gap not worse from each level to the next (reported) |
| Tuning, per lab | The tuned variant against the current default on held-out seeds 101–130: every gate of the lab's experiment passes, and the worst seed of the tuned metric is better in every scenario |
| #244's convergence and #247's paths gates | Still pass |

## Design

### The game the pursuers search

The search plays an abstract game on the grid's cells, not the simulation ([D3](#d3-the-abstract-game)):

- **Board.** The free cells of a window of 25×25 cells around the player's cell, linked as `plan_route` links them: eight neighbors without corner cutting. The window's border cells are its exits to the rest of the maze.
- **Pieces.** The player and the group's pursuers, one cell each.
- **Rounds.** In each round the player makes one move, then each pursuer in turn; a move goes to a linked cell or stays. A pursuer faster than the player gets an extra move in some rounds, by the ratio of their top speeds rounded to quarters and spread evenly over the rounds (Bresenham), so the round's phase is part of the state. Top speeds are those `PathMeasure` already uses: where a state's push settles under friction.
- **Capture.** The game ends when a pursuer's cell center sees the player's cell center by the grid's own sight test, the event that ends a pursuit in Dotio. Each cell's sight row over the window is a bitset computed the first time the search needs it and kept until the window moves or a wall changes (`Grid::revision()`).
- **Value.** The pursuers minimize, the player maximizes. A capture after *p* moves is worth −(*C* − *p*), so sooner is better. A position without capture is worth, in integers, w_t × the player's territory (the cells it reaches strictly before every pursuer, by breadth-first distance in rounds, each side at its speed) + w_e × the exits in that territory + w_d × the sum of the pursuers' distances to the player, within 8 cells of the player. The weights start at w_t = 4, w_e = 16 and w_d = 1, and [tuning](#tuning-by-search) searches them.

The territory carries what a short search cannot see: a pursuer lowers it by closing an exit or a loop, so a group that minimizes it spreads over the player's ways out instead of queueing behind each other. The player in the search is the best evader the game allows, not the scripted player.

### The search

Kinetra gets a generic game search over a game interface (state, moves in a fixed order, apply, terminal value, evaluation, hash) with two methods ([D1](#d1-search-method)):

- **Alpha-beta** with iterative deepening by whole rounds, a transposition table of 2^16 entries cleared per search, Zobrist keys from a fixed seed, and move ordering by the table's move, then distance to the player (nearest first for pursuers, farthest for the player), then the fixed direction order. Pursuers of the same speed are interchangeable, so the hash sorts their cells. It stops when a **node budget** is spent, never on a clock, and returns the last complete depth's principal variation ([D2](#d2-determinism)).
- **Monte Carlo tree search (UCT)** where the group's tree is too wide: each pursuer's move is its own tree level; a leaf is extended by a rollout of two rounds of greedy moves (each piece steps to the linked cell that best changes its distance, ties by order) and then evaluated, the value mapped to [0, 1] by its rank among the capture and territory bounds. It draws from a stream of its own, spends an iteration budget, and plays the most visited move, ties by order.

Alpha-beta at a well-ordered effective branching of about three reaches some nine plies within 2,000 to 20,000 nodes, three rounds or more for one or two pursuers, but under two rounds for three or four. So a group of at most two searches by alpha-beta, a group of three or four by MCTS; [step 9](#plan-in-pull-requests) measures the two at equal budgets for three pursuers and keeps the threshold only if MCTS wins.

### Groups that cut off together

Each decision tick, before the enemies decide, `Simulation` forms the group ([D4](#d4-groups)): the enemies in Pursue, and in Kamikaze without sight, inside the window, the nearest `group_size` by route distance to the player, ties by pool slot. A group searches only when one of its cells or the player's (as the search sees it, [reaction](#strength)) changed since its last search; otherwise it keeps its result. Each member gets a **pursuit goal**: its cell in the principal variation after `min(depth, 3)` rounds. `Pursue` and the hidden kamikaze then plan their route to that goal instead of to the player, through the same `plan_route` and `RouteFollower`, so #247's smoothing applies unchanged. Enemies outside the group pursue as today. A member that sees the player attacks as today and leaves the group at the next tick.

Nothing else in an enemy's state machine changes, and the group is computed in pool order from integer cells, so a run still depends only on its seed and commands.

### Strength

`EnemyTuning::strength`, a level from 0 to 4, is the switch and the setting ([D5](#d5-strength-levels)). It is the same on every difficulty, which vary the rest as today; a STRENGTH row in the debug menu's ENEMIES section changes it, and a bench variant sets it (`{"strength": 2}`).

| Level | Group | Method | Budget per search | Noise (evaluation units) | Reaction |
| --- | --- | --- | --- | --- | --- |
| 0 | — | Today's pursuit, bit for bit | — | — | — |
| 1 | 1 (each alone) | Alpha-beta | 500 nodes | ±8 | 0.40 s |
| **2 (default)** | 2 | Alpha-beta | 2,000 nodes | ±4 | 0.25 s |
| 3 | 3 | MCTS from three pursuers | 5,000 | ±2 | 0.15 s |
| 4 | 4 | MCTS from three pursuers | 20,000 | 0 | 0 |

- **Noise** is added to each root move's value before the group chooses: the sum of two uniform integers in ±half the level's amount (triangular, Kinetra's `uniform_index`), from a stream of its own, so a weaker group sometimes takes the second-best move without moving erratically ([D6](#d6-noise-and-reaction)).
- **Reaction** is how old the player's cell is that the search sees: the cell as it was that many seconds ago, from a ring of the player's cell per decision tick. Sight and Attack still see the player now.
- The budgets, amounts and times are starting values; step 8 and step 9 measure them, and a level keeps its role: 1 clearly weaker than 2, 4 the strongest the budget allows.

### The exact capture value

Kinetra gets a retrograde analysis of a finite two-player game whose states are numbered ([D7](#d7-retrograde-analysis)): from the terminal states it works backwards layer by layer, a pursuers' state won when one move reaches a won state, an evader's state won when every move does, counted down per state, and returns per state the number of moves to capture under best play by both, or *never*. The pursuit game above, on a bounded board, is such a game: its states are the player's cell, the pursuers' cells (sorted when interchangeable), the side to move and the round's phase.

Dotio's adapter runs it on arenas of 16×16 cells cut from generated districts, the seed choosing the district and the cut, at equal speeds: about 160 free cells give some 50,000 states for one pursuer and six million for two, by estimate solved in about a second and kept as two bytes per state. Three pursuers, some billion states, are out of reach. Each seed then plays a start drawn among the states capturable in at least four rounds: the evader plays the table's best move (ties by order), the pursuers the level's policy, level 0's being a step along the shortest route to the player as today. Three new columns:

- **`capture_gap`**: rounds to capture beyond the table's value, capped at four times that value plus 20.
- **`capture_optimal`**: the table's value of the start.
- **`uncaptured`**: starts the table captures that the policy did not within the cap.

The capture gap becomes the fourth tier of Dotio's objective, as #243's design foresaw, in `capture.json`; it judges the enemies against the best evader, whatever the scripted player does.

### The scripted player

A search tuned against today's walker learns its habits ([#243's review](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#review)). So the adapter gets a **mixed** player ([D8](#d8-the-scripted-player)): per seed it draws one of three strategies, today's walker, an evader that each decision moves to the linked cell that maximizes its territory against the enemies it has seen in the last two seconds (one round of the same game, no search), or a kiter that keeps an enemy in sight at the edge of its range and shoots. A scenario names its player: `hard` is today's walker, `hard:mixed` the mixed one, so baseline and candidate always play the same player, and `standard.json` stays as it is.

### Tuning by search

`Kinetra::Experiment` gets **CMA-ES** with an ask-and-tell interface ([D9](#d9-tuning-method)): (μ/μ_w, λ) with the default population 4 + ⌊3 ln n⌋, cumulative step-size adaptation, rank-one and rank-μ updates of the covariance, parameters in [0, 1]^n kept there by reflection, the covariance's eigenvectors by Jacobi rotations, and Gaussian draws from a new `standard_normal` in Kinetra's random.h. It is deterministic per seed and stops at a number of generations, a step size below a tolerance, or a budget of evaluations.

Lab's harness gets a command, `kinetra_bench tune FILE`. A tuning file names an experiment (lab, scenarios, seconds, the **training seeds**), the baseline variant, the parameters (a path in the variant object, a range, linear or logarithmic, integer or not), the tuned metric, constraints written as gates, a seed and a budget. Each generation, every candidate runs on every training seed, in the runner's threads; its **score** is the worst seed's value of the tuned metric in each scenario, as a share of the baseline's mean there, and the worst of those over the scenarios ([D10](#d10-best-worst-seed)). A candidate that fails a constraint ranks after every one that passes, by the number it fails. The best candidate is then run against the baseline on **held-out seeds** 101–130 with the experiment's gates. Output: `tuning.csv` (generation, candidate, parameters, score, worst seed, constraints), the best candidate as a variant object, and the validation's `report.md`.

| Lab | Parameters | Tuned metric (worst seed) | Constraints |
| --- | --- | --- | --- |
| Dotio | The evaluation weights w_t, w_e, w_d at level 2; then, at level 2, Easy's and Medium's speed, fire interval and pursuit cycles where level 2 moved them out of their band | Pursuit duration on `hard:mixed`; then the distance from today's pursuit success and duration | Validity not worse; the band of `game-band.json` |
| Demo | `MotionTuning`'s response time, look-ahead, clearance, separation radius and weight, horizon and passing bias | Contact time (tier 2 of [D11 of #243](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-12-03-optimization-test-foundation#d11-demos-objective)) | No deep overlap in any run; legs per minute not worse |
| i4sim | `MotionSettings`' horizon and the constants of Improved's steering that step 13 makes fields, with today's values as defaults | Products per hour | Tier 1 not worse; no invariant violation in any run |

Tuned values stay a variant (`tuned`) in each lab's experiments, with their evidence, until the last step makes them the default ([D11](#d11-adoption)).

## Kinetra and Lab

| Part | Where | Why |
| --- | --- | --- |
| Alpha-beta with iterative deepening, transposition table and node budget; MCTS (UCT) with an iteration budget, over a game interface | Kinetra (a new `game_search.h`) | Search without a game rule |
| The pursuit game on a graph: rounds by a speed ratio, capture by the caller's predicate, territory evaluation in integers | Kinetra (a new `pursuit_game.h`, beside `graph.h`) | Graph mathematics; no mathematics in Lab |
| Retrograde analysis of a numbered finite game | Kinetra (a new `retrograde.h`) | The same |
| CMA-ES, ask and tell; `standard_normal` | Kinetra (`Kinetra::Experiment`, a new `cma_es.h`; random.h) | Statistics and optimization live there since #243 |
| The window, the sight rows, who joins a group, goals into routes, the levels, the weights' values, STRENGTH, the arenas | Lab (Dotio's `ai/` and `navigation/`) | Dotio's rules |
| The mixed player, the capture scenarios and columns, the experiments and their gates | Lab (Dotio's adapter, `experiments/`) | Lab tooling |
| `kinetra_bench tune`, tuning files, the score, the held-out validation | Lab (`tools/bench`) | The harness's command line and files |

## Plan in pull requests

As in #244 to #247: the Kinetra steps add API that nothing uses yet; each Lab behavior change lands on `main` behind its switch, here `strength` at 0, so every recording stays valid; each step is judged against the previous one in one build; the last step sets the defaults and re-records once. Lab's Dotio steps follow #247's step 6 (smoothing in Dotio), the i4sim tuning follows #245's to #247's i4sim steps.

| Step | Pull request | Switch | Acceptance |
| --- | --- | --- | --- |
| 1 | This design (docs) | — | The decisions recorded |
| 2 | Kinetra: alpha-beta with iterative deepening, transposition table, node budget, principal variation | — | Equal to plain minimax on random trees; known values of small games; the same result twice; a budget stops at the last complete depth |
| 3 | Kinetra: the pursuit game on a graph and the retrograde analysis | — | Retrograde equal to exhaustive minimax on small graphs; alpha-beta at full depth equal to retrograde; with capture at distance zero, one pursuer catches on a tree and not on a cycle of four; the evaluation the same on an isomorphic graph |
| 4 | Kinetra: MCTS | — | Converges to the minimax move on small trees; the same per seed |
| 5 | Kinetra: CMA-ES and `standard_normal` | — | Sphere, ellipsoid and Rosenbrock in 2 to 10 dimensions to 10⁻⁶ within a stated budget; never outside the bounds; the same per seed |
| 6 | Lab Dotio: the baseline. The mixed player, the capture scenarios and columns, `slowest_decision_ms`, `game-hard.json`, `game-band.json` and `capture.json`; `strength` read, only 0 valid; the gates toward a gain fail on `main` | — | Today's figures; the standard recording unchanged |
| 7 | Lab: `kinetra_bench tune` and tuning files | — | A tuning of one Dotio force over two generations of the smoke experiment, twice equal; a constraint that fails ranks a candidate last; the validation's report |
| 8 | Lab Dotio: the pursuit search, groups, levels 1 and 2, the STRENGTH row, the group and goal in the inspector | `strength` | The [acceptance](#acceptance) at level 2; level 0 equal to the recording |
| 9 | Lab Dotio: levels 3 and 4 with MCTS; alpha-beta against MCTS for three pursuers at equal budgets | `strength` | Capture gap and pursuit duration not worse than level 2; the speed gates |
| 10 | Lab Dotio: a PLAN layer drawing each group, its goals and its principal variation | — | Presentation tests of the layer |
| 11 | Lab Dotio: tuning of the weights and of Easy's and Medium's presets at level 2; variant `tuned` | — | [Tuning acceptance](#acceptance) on seeds 101–130 |
| 12 | Lab Demo: tuning of `MotionTuning`; variant `tuned` | — | The same in Demo's experiments |
| 13 | Lab i4sim: Improved's steering constants as `MotionSettings` fields, today's values the default, and their tuning; variant `tuned` | — | The same in i4sim's experiments; the fields at their defaults equal to the recording |
| 14 | Lab: level 2 and the tuned values as the defaults, `game-*.json` and `capture.json` with the new default as candidate, one re-recording of the three standard recordings in a commit of its own | Defaults set | The variant and the new default equal bit for bit; every gate of the [acceptance](#acceptance) passes |

Steps 2 to 5 are independent; step 6 needs step 3, step 7 step 5, steps 8 and 9 steps 2 to 4 and 6; steps 11 to 13 need step 7, and step 11 also step 8.

## Decisions

The user settled D1's method, D2's determinism, D5's lowest and default level, D9, D10's best worst seed and D11 on 2026-12-04 in #248, together with the capture value by retrograde analysis (D7) and the enemies cutting off together (D4). The rest follows from them and is this design's. Per decision: the choice, why, and the options not chosen in one line.

### D1. Search method

- **Choice:** minimax with alpha-beta and iterative deepening; Monte Carlo tree search only where the tree is too wide, here a group of three or four pursuers. Settled with the user; the threshold is this design's, measured in step 9.
- **Why:** alpha-beta is exact to its depth and deterministic, and iterative deepening gives a result at any budget; a group's joint moves grow as nine to the power of its size, which a sampled tree handles better.
- **Not chosen:** MCTS for every group (no exact result where alpha-beta reaches deep enough); expectimax with a probabilistic player (the pursuers would plan against an average player, not the best one); joint moves as one ply (a branching of 81 to 6,561 per round).

### D2. Determinism

- **Choice:** budgets in nodes and iterations, never in time; moves in a fixed order with ties by it; Zobrist keys from a fixed seed; the evaluation in integers; MCTS and noise from streams of their own, seeded from the world's seed and a tag, as wander and behavior are. Deterministic per seed settled with the user; the means are this design's.
- **Why:** a run depends only on its seed and commands, also across Linux and Windows and across thread counts, and a stream of its own shifts no other feature's draws.
- **Not chosen:** a time budget per search (results depend on the machine); drawing from the behavior stream (every wanderer's sequence would shift).

### D3. The abstract game

- **Choice:** the pursuit as a game of moves on the grid's cells in a 25×25 window around the player, in rounds by the speed ratio, ended by sight, valued by capture, the player's territory, its exits and the distances.
- **Why:** the cells are what `plan_route` and sight already use, the game is small enough to search 20 times a second, and the territory brings the maze's structure beyond the search's depth.
- **Not chosen:** the simulation itself as the model (continuous, a thousand times more costly per node); a graph of corridors and junctions (rooms and braids do not contract into one); capture by touch (sight is what ends a pursuit in Dotio).

### D4. Groups

- **Choice:** one group per decision tick: the nearest `group_size` pursuers in the window by route distance, ties by slot; each member's goal is its cell after up to three rounds of the principal variation, reached through the usual route and follower. That enemies cut off together is settled with the user; the group's rule is this design's.
- **Why:** one search for the pursuers that can reach the player together; routes, smoothing and passing stay as they are; enemies beyond the group cost nothing.
- **Not chosen:** a search per enemy with the others' moves predicted (no cooperation); fixed roles such as one chaser and the rest to the exits (a rule per maze shape, beaten by braids).

### D5. Strength levels

- **Choice:** five levels in `EnemyTuning::strength`, the same on every difficulty: 0 today's AI bit for bit, 2 the default, budget, group size, noise and reaction rising together. The lowest level and the middle default settled with the user; the five levels and their values are this design's.
- **Why:** one axis for how well enemies think, beside the difficulty's speed and spawning; level 0 keeps every recording valid until the last step.
- **Not chosen:** a strength per difficulty (Easy low, Hard high; it ties two axes the debug menu keeps apart, and D10's bands are held by tuning Easy's and Medium's presets instead); three levels (no room between the default and the strongest).

### D6. Noise and reaction

- **Choice:** triangular integer noise on the root moves' values, and the player's cell as it was a level's reaction time ago.
- **Why:** a weaker group then sometimes takes the second-best way and reacts late, as a person would, and stays deterministic and integer.
- **Not chosen:** a random move with some probability (visibly erratic); skipping searches (the group then acts on stale goals all at once).

### D7. Retrograde analysis

- **Choice:** exact capture values of the pursuit game for one and two pursuers on 16×16-cell arenas cut from generated districts; the capture gap of a level's policy against the best evader as Dotio's fourth tier. Retrograde analysis settled with the user; the arenas and the measure are this design's.
- **Why:** an exact optimum to measure against, independent of the scripted player, at a size that solves in a second.
- **Not chosen:** the table inside the game (megabytes per window, and the window moves); three pursuers (a billion states); the capture value of the endless maze (no bounded game).

### D8. The scripted player

- **Choice:** a mixed player that draws per seed among today's walker, an evader by territory and a kiter, named by the scenario (`hard:mixed`); `standard.json` keeps today's walker.
- **Why:** #243's review asked for a player whose strategy varies by seed before a search is tuned against it; on Hard, today's walker is found in 98.6 % of pursuits, too close to the ceiling to show a gain.
- **Not chosen:** the evader alone (tunes against one habit again); the player as a variant property (baseline and candidate could then play different players).

### D9. Tuning method

- **Choice:** CMA-ES with ask and tell in `Kinetra::Experiment`, parameters scaled to [0, 1] and reflected at the bounds. Settled with the user.
- **Why:** no gradients, robust to the noise of a sample of seeds, few settings of its own, and fit for the 5 to 10 parameters per lab.
- **Not chosen:** Bayesian optimization (its surrogate needs more code and assumptions, and a Kinetra dependency or a second language); a grid search (exponential in the parameters).

### D10. Best worst seed

- **Choice:** a candidate's score is its worst training seed per scenario, as a share of the baseline's mean there, and the worst over the scenarios; constraints rank a failing candidate last; the best is validated on held-out seeds 101–130 with the lab's gates. The best worst seed settled with the user; the normalization, constraints and held-out seeds are this design's.
- **Why:** minimax robustness: no seed gets much worse for a gain elsewhere; dividing by the baseline's mean makes scenarios comparable; fresh seeds show what was not fitted to the training seeds.
- **Not chosen:** the best mean (a gain on average may hide a worse seed); the worst paired difference to the baseline (fits the seeds where the baseline happened to do well); validation on the training seeds (overfit).

### D11. Adoption

- **Choice:** tuned values and level 2 become the defaults only in the last step, a pull request with the bench evidence and one re-recording of the standard recordings. Settled with the user.
- **Why:** every recording stays valid until then, and the evidence is reviewed before any default moves.
- **Not chosen:** a re-recording per lab or per tuning (three or more re-recordings).

### D12. Acceptance gates

- **Choice:** on Hard, pursuit duration *better* beyond 10 % with pursuit success, wall overlaps and stuck episodes *not worse*; Easy and Medium *equivalent* within 10 % of today's; capture gap *better* beyond 25 %; speed at least 75 % at level 2 and 50 % at level 4.
- **Why:** #243 maximizes Hard and holds the others in a band, which needed a width; pursuit success on Hard is near its ceiling; the capture gap is what the search improves most directly; a search costs more than a route, within a budget the game can carry.
- **Not chosen:** pursuit success *better* on Hard (98.6 % leaves no room against today's walker); a band of 5 % (not shown to be resolvable by 30 seeds; step 6 reports the intervals, and a narrower band is a change of the file).

## Test plan

| Goal | Check |
| --- | --- |
| Alpha-beta is minimax | Kinetra: equal values and moves to plain minimax on random trees and small games; iterative deepening at budget gives the last complete depth |
| Retrograde is exact | Kinetra: equal to exhaustive minimax on small graphs; full-depth alpha-beta equals the table |
| Classical pursuit facts | Kinetra: with capture at distance zero, one pursuer catches on any tree and never on a cycle of four or more |
| MCTS | Kinetra: the minimax move on small trees with enough iterations; the same per seed |
| CMA-ES | Kinetra: sphere, ellipsoid and Rosenbrock reach 10⁻⁶; bounds hold; the same per seed |
| Level 0 is today | Lab: the standard recording bit for bit with `{"strength": 0}` |
| Determinism | Lab: every level equal on one and four threads; the fingerprint per level the same on Linux and Windows in CI |
| Cutting off | Lab: an authored arena of a loop with two exits, two pursuers at level 2 close both exits, where level 0 queues them on one route |
| The enemies gain | The [acceptance](#acceptance)'s experiments against level 0 |
| The gate catches a regression | A mutation that makes the group maximize the territory fails `capture.json` and `game-hard.json` |
| Tuning | Lab: `tune` twice with the same seed gives the same `tuning.csv`; a failing constraint ranks last |

Level of this pull request: Docs.

## Review

- **The search exploits the scripted player.** Hence the mixed player, and the capture gap against the best evader, which no script affects.
- **Cost per decision.** A territory evaluation is a breadth-first search over some 150 cells; a group searches only when a cell changed, and a budget, not a clock, bounds it. The speed gates catch a budget too large; the slowest decision is a column.
- **The pursuers move after the player in each round.** That favors them in the search; the reaction time evens it out, and the capture gap measures the policy, not the search's own value.
- **Short horizons.** Three rounds are three cells; the territory and exits carry the rest, as in other games searched shallowly with a territory evaluation. If the gap stays large, a corridor graph for the evaluation alone is the next candidate.
- **Tuning time.** About 400 evaluations of some 25 s each for Dotio, hours per file, run by hand on a workstation, never in CI; CI runs `tune`'s smoke only.
- **Overfitting.** The best worst seed fits the training seeds' hardest case; held-out seeds and the full gates decide adoption.
- **D10's bands.** Level 2 may move Easy and Medium out of their band; step 11 retunes their presets to bring them back, and step 14 adopts that only with the evidence.

## Verification

Docs level: `python3 external/Kinetra/tools/check_docs.py`. This design ran no measurement; step 6 makes the baseline.

## Open points

- Whether players choose the strength in the launcher's menu, beside the difficulty, is not decided; until then the debug menu and the bench set it.
- Search for Attack's positioning and Recover's shelter, and pursuit over a belief of where a hidden player is, are candidates after this track.
- If CMA-ES's budget is too large for i4sim's long runs, Bayesian optimization is the alternative to revisit.
