# Changing Dotio

This page is for whoever opens the code: which parts there are, which part may know which, and where to begin for the changes people make most. How things work is on the pages of their subject; here you find the way.

## Table of contents

- [The parts](#the-parts)
- [The folders](#the-folders)
- [Common changes](#common-changes)
- [Agreements](#agreements)
- [Open points](#open-points)

[Dotio](Dotio) · [Documentation index](Home)

## The parts

Dotio is built as four libraries, and most of it needs no screen.

```mermaid
flowchart TD
    Presentation["Presentation:<br/>input, drawing, saved files"] --> Replay["Replay:<br/>record a round, play it again"]
    Presentation --> Logic["Logic:<br/>the whole game"]
    Replay --> Logic
    Agent["Agent player"] --> Replay
    Agent --> Logic
    Presentation --> Runtime["Kinetra Runtime:<br/>window and drawing"]
```

*Takeaway:* an arrow means "uses", and nothing points from the logic to the presentation, so the game does not know whether anyone is watching.

- **Logic** (`kinetra_dotio_logic`) holds all the rules: maze, enemies, combat, difficulty and what a record is. It opens no window and reads no files.
- **Replay** (`kinetra_dotio_replay`) records a round and plays it again. It does not know where replays are stored.
- **Agent player** (`kinetra_dotio_agent_logic`) plays the game as a program.
- **Presentation** (`kinetra_dotio_presentation`) turns keys into commands, draws, plays sound, and saves to files. It holds no rule of the game.

Inside the logic there are two classes to know. `Simulation` is the world: the maze, the enemies, the shots, the crates, the gifts and your ally. `Application` sits around it and keeps the clock: how many updates fit in this frame, and is the game paused? Enemies and the ally hold a pointer to their world, so a world is never simply copied or moved; `copy()` makes a new one and joins each of them to it. A new round replaces what is in it.

## The folders

All of this is in [labs/dotio](https://github.com/SMB-M87/Kinetra-Lab/tree/main/labs/dotio). `include/dotio/` and `src/` have the same folders:

- `ai/`: the states of the enemies and the ally, wandering, the kamikaze rule, stepping aside and the group hunt.
- `navigation/`: the maze, routes, hiding places and what you have seen.
- `entities/`: you, the enemies, your ally, shots, crates, gifts and cages, when a hunter comes, and how bodies bump.
- `frame/`: the order within an update, and which enemies have just appeared, so that the tilted views can let them grow in.
- `debug/`: the debug menu and its layers.
- `presentation/`: everything on the screen, and the saved files.
- The top level holds what does not belong to one of these, such as the difficulties, the killcam, the replay, the ghost, the record, and what the pointer [points at](Shared-views#what-a-click-means).

Beside them, `agent/` holds the agent's weights, `experiments/` the [experiments](Dotio-tests-experiments), `docs/` the texts of the help cards, and `tests/` the [tests](Dotio-tests).

## Common changes

**Make a difficulty harder or easier.** Change its row in [difficulty.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/difficulty.h). `validate` guards the limits. Some tests compare the difficulties with each other; adjust those as well.

**Change how enemies walk or plan.** Begin in [route.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/src/navigation/route.cpp) or at the top of [state.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/src/ai/state.cpp). The recorded fingerprints will no longer match. Record the new ones, say why, and compare before and after with the [standard experiment](Dotio-tests-experiments).

**Add a state for enemies.** Make a type with a name, a color and a sign, and the functions `decide` and `execute`, and add it to `EnemyStates`. Then add its name to the helpers of the tests, and a test for each way in and out.

**Change the maze.** The carving is in `Grid::terrain_cell`. One number drawn more or less changes the maze of *every* seed. The test `a seed carves its recorded terrain` shows that first. The pictures of Dotio then have to be made again too.

**Use chance for something new.** Give it a [row of random numbers of its own](Dotio-ticks#chance-that-repeats-itself).

**Let something new happen in a frame.** If it changes the world, it belongs in `Application::run_frame`; otherwise the killcam and the replays go wrong. If it needs a new kind of input, the replay needs a command for that as well, in `replay_commands()`.

**Show something at another moment.** The [rings, shakes and texts](Dotio-playing#hits-rings-and-cleared-waves) start in the logic, because only a tick knows which shot took down whom, and where. It adds a `Moment` to a list in the `Simulation`, and after the frame `Feedback` in the presentation turns that list into effects. So add a `MomentKind` in [moments.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/moments.h), add the moment where it happens, and give it its effect in `Feedback::advance`. A new ring color goes into `feedback_color::rings`, so that the [check for color vision](Shared-look) sees it. How strong everything is comes from `feedback_playful`, a preset in Kinetra; how many enemies make a wave is `wave_enemies` in [feedback.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/presentation/feedback.h).

**Change the agent.** A new weight is a member of `RuleWeights` and a line in `rule_weight_fields`, and it must be in all four weight files. If the player needs to see something new, add it to `observe` first. After every change to either, record the [check table](Dotio-agent-training#keeping-the-result) again.

One trap in C++ that has caught people here: if the parameter of a constructor has the same name as the member, then `velocity = velocity` assigns the parameter to itself and the member stays empty. Give it another name.

## Agreements

Most agreements are explained on the page of their subject: [one seed, one run](Dotio-ticks), [one owner of the walls](Dotio-maze#one-set-of-walls), [the version of a replay](Dotio-replay#when-the-game-has-changed). These have no page of their own:

- **Slots stay where they are.** Enemies and shots live in fixed slots, and other parts keep pointers to them. Never move one.
- **A body has one owner.** Every thing in the world holds its own `kinetra::Body`, and Kinetra changes it in place. Do not keep a copy of its place or speed.
- **A death ends a round once.** While a round is over, a second hit does nothing, and `end_round()` draws no random number, so that recorded rounds stay the same.
- **Moments are only for showing.** The list holds one frame: `Application::run_frame` empties it first, and past 32 the oldest goes. It is in no snapshot, fingerprint or replay, so no rule may read it. A place in it counts from the loaded part of the maze and shifts along with it; add `world_offset()` to keep it longer than a frame.
- **Settings are not checked when you write them.** The debug menu stays within the limits by itself; code that sets them has to do so too.
- **Dotio's look is one theme**, `dotio::theme()` in [theme.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/presentation/theme.h). Take colors and sizes from there, [as in every lab](Shared-look#its-look-is-its-theme).

## Open points

What does not work well yet, or has not been decided:

- Enemies that wander along routes sway further sideways than up and down, whichever way they walk. That is a rule of the original game; whether it stays is open. The [tests](Dotio-tests#metamorphic-relations) keep it as a known exception.
- An enemy looks one cell ahead on its route, also when it could see a later point and walk straight to it. Kinetra can do the latter (`route_target`).
- Enemies can still stand still for a few seconds: reloading ones that swing between two shelters or share one, and a jam with others in a corridor. Smoothed routes did not cause this and do not cure it.
- Two elites that meet head-on in a corridor of one cell can stand stuck. It is rare.
- A crate pushed over a shot of your ally in flight lets that shot through.
- A new shot takes the next slot, even if a shot is still in it (`Tracker::add_instance`). With 666 slots that is rarely noticed.
- No debug layer shows how enemies step aside for each other.
- With the layers FORCES, PATHS and AIDS all on, the debug menu is about thirty rows long and no longer fits in a window 720 pixels high. It also covers the bars.
- The AIDS layer draws no circle for how far an enemy senses others, because it only senses by touch. Its line for being pushed apart can run far past the enemy.
- `GridEntry`, one cell of the maze, goes by three more names in the code. And `Enemy` has three loose switches (`line_of_sight`, `debug` and `frozen`) that do not form one clear state.
