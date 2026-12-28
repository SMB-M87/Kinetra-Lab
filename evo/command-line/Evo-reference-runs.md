# Evo's options for a run

These options decide what the program does with a world: show it, run it without a window, film it, store it, observe it, or set creatures against each other. The last section lists which of them exclude each other, because most jobs accept only a few of the rest.

## Table of contents

- [Window, time and film](#window-time-and-film)
- [Steering and replaying](#steering-and-replaying)
- [Storing and going on](#storing-and-going-on)
- [Codes and competitions](#codes-and-competitions)
- [Schools](#schools)
- [Measuring speed](#measuring-speed)
- [What goes together](#what-goes-together)

[The command line](Evo-reference) · [Evo](Evo) · [Documentation index](Home)

## Window, time and film

| Option | Meaning | Default |
| --- | --- | --- |
| `--seconds N` | No window: run N simulated seconds, 1 to 10,000,000, and print a census | a window |
| `--report N` | Simulated seconds between two lines of the census | 30 |
| `--frames N` | Close the window after N frames | no limit |
| `--record FILE.gif` | [Film](Evo-reference#films) the run and exit; `--seconds` is then the time filmed. With `--control-port` or `--replay` it writes a run record instead | 120 seconds |
| `--scenes` | No window: [list the scenes](Evo-reference#a-film-of-one-event) CINEMA would show in the first `--seconds N`, which it needs | off |
| `--scene K` | With `--record`: film only number K of that list, from four seconds before its event. `--seconds` is then how far to look for it | the whole run; looks 600 seconds |
| `--speed N` | Simulated seconds per second of film, 1 to 1,000 | 4 |
| `--brain` | Show a brain at work in the film | off |

## Steering and replaying

A program can drive a run without a window, and a run can be played again. [Steering Evo from a program](Evo-reference-control) has the commands.

| Option | Meaning |
| --- | --- |
| `--control-port N` | No window: stand still and wait for commands on this port; 0 picks a free one |
| `--replay FILE` | Play a run record again and check every frame |
| `--to TICK` | With `--replay`: stop at the first frame at or past this tick |

## Storing and going on

A *generation* is a list of creatures; a *world* is everything. [Stored generations and worlds](Evo-reference-files) explains the difference.

| Option | Meaning | Default |
| --- | --- | --- |
| `--save [DIR]` | Store the generation at every interval and at the end. Without `DIR` it goes into the shared store | off |
| `--save-every N` | Simulated seconds between two of them | 60 |
| `--load FILE` | Found a fresh meadow from a stored generation | |
| `--save-world [FILE]` | Store the whole world at the end | off |
| `--load-world FILE` | Go on with a stored world | |
| `--open-world` | Go on with the [world of the release](Evo-schools-and-duels-world) | |
| `--send FILE` | With `--open-world` or `--load-world`: let a [creature of your own](Evo-schools-and-duels-world#send-a-creature-of-your-own) walk in as a new line | |
| `--admit-graduates` | With `--open-world` and `--save-world`: top up small tribes before storing, for a new release | off |
| `--observe DIR` | Write what happens to files, for [analysis](Evo-reference-observed) | off |
| `--data DIR` | Where the shared store is; `memory` keeps nothing | the data folder |

In the shared store Evo's files have a budget of 200 MB together. When it is full, the oldest go first.

## Codes and competitions

[Schools and duels](Evo-schools-and-duels#codes-duels-and-tournaments) explains the rules.

`--code` prints, after a run without a window, the living creature with the most children as a code.

`--duel A B` founds a meadow with two creatures. Each is a code, or a file that holds one.

`--tournament A B C …` lets three or more grazers all meet, twice per pair. It needs `--seconds`.

A duel gives its creatures bodies with momentum, unless you ask for `--movement glide`. A tournament always glides. The same two creatures can therefore do differently in each.

## Schools

[Learning from the labs](Evo-schools-and-duels-teachers) explains the lessons, [Schools and duels](Evo-schools-and-duels#habitat-schools) the classes and exams.

| Option | Meaning | Default |
| --- | --- | --- |
| `--school-cells N` | Watch each subject in N variations, 1 to 8 | 1, the scene as it is |
| `--school-boids` | Add a flock of birds as a subject to Demo's school | off |
| `--school-debug-layers` | Teach a mind which neighbor its teacher avoided | off |
| `--school-exam N` | Print how well the pupils of a seed imitate, on N unseen seeds from 101 on | |
| `--hold-school FILE` | Hold the school of `--habitat` and write its record | |
| `--classes N` | Classes of that school, 1 to 1,000 | 8 |
| `--exam-seconds N` | Length of each duel in its exam | 600 |
| `--hold-hunter FILE` | Send a hunter to Demo's school and write its code | |
| `--stored-schools` | Print the schools of this release | |

For `--hold-school`, `--seed` is the seed of the first class and `--seconds` the length of each, 900 unless given.

## Measuring speed

`--speed-table` prints how many ticks per second one processor thread reaches with 100, 300, 1,000 and 3,000 creatures, in a meadow and in a settling open world. Both worlds are grown to that size at the lab's usual density and founded by the stored graduates. Each row runs two simulated seconds to warm up and is then timed over `--seconds`, 20 unless given. Use a Release build, and compare only numbers from the same machine. The [findings](Evo-findings) hold the last table.

## What goes together

The program refuses a combination that has no meaning. A stored world, a tournament, the school commands, `--speed-table`, `--control-port` and `--replay` each have a list of the options they take. They refuse every other one, and the message names that list. The combinations people run into:

**A stored world brings its own seed, habitat, founders and rules of shape.** So `--load-world` and `--open-world` refuse the options that set those, among them `--settle`, `--crafts`, `--hunters`, `--patches`, `--start` and `--night`, and the school options, because nobody goes to school in a stored world. They do take learning, drift, `--brain-kind`, `--reward` and `--movement`. `--ecology` may only repeat what the world already has. `--ground`, `--seasons`, `--carcasses`, `--growth`, `--roads` and `--stores` can give it a [layer](Evo-ground) or [rule](Evo-carcasses-and-growth) it lacks, but not change or drop one it has. `--bonds` can give it [bonds](Evo-family-and-bonds) and [two parents](Evo-family-and-bonds-parents), or with `--asexual` bonds alone; a world that has two parents refuses `--asexual`. A world stored under `--crafts`, `--diligence` or `--drift` goes on under the lab's own values.

**`--send` needs a stored world,** and goes with a window, a film or a run without either. It does not go with `--control-port`, where the [command `send`](Evo-reference-control#the-commands) does the same: a record keeps the options as you typed them, but not the file they name.

**A duel has no school.** It refuses `--school`, `--hunters` and `--load`.

**A tournament** takes `--seed`, `--seconds`, `--habitat`, `--imitation`, `--experience`, `--tools` and `--patches`. Like `--hold-school` it refuses the [large world](Evo-habitats-regions).

**`--hold-school`** takes, besides its own options, the seed, the habitat, the time, `--school` or `--unschooled`, `--school-cells` and `--school-boids`. `--school-exam` takes `--seed`, `--school`, `--school-cells`, `--school-boids`, `--school-debug-layers` and `--brain-kind`; `--hold-hunter` takes only `--seed`.

**A tournament and the school commands keep no store and write no log**, so they refuse `--data`, `--log` and `--log-level`.

**`--speed-table`** takes `--seed`, `--seconds`, `--brain-kind`, `--reward`, `--movement` and `--ecology`. Under `flow` it times the meadow alone.

**Storing needs a run without a window:** `--save`, `--save-world` and `--code` all ask for `--seconds`, and the first two do not go with a film. `--observe` does not go with a film either, but works in a window.

**`--scenes` and `--scene`** go with any world, founded or stored, but not with `--control-port` or `--replay`. The list takes nothing that stores, reports or films. The film of a scene refuses `--speed` and `--brain`, which would change what it shows.

**`--control-port`** takes the options that found a world, and `--record`, `--observe`, `--log` and `--log-level`. **`--replay`** takes its world from the record, so only `--to` and those last four.

**`--save-world` stores only a world that lives by the lab's own rules**, so not a duel, a loaded generation or a world of one founder.

**`--handicap` is not stored** in a code or a generation. Give it again when you load one.

`--school-debug-layers` works on minds only and is refused by `--hold-school`, whose pupils have reflex brains.
