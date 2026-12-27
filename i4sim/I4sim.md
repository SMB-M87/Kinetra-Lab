# i4sim: a factory full of moving vehicles

i4sim is a factory seen from above. Small vehicles carry products from one station to the next, and all of them want to go somewhere at the same time. Left alone they block each other sooner or later, and the question is which traffic rules prevent that without slowing everything down. You can watch it, break something and see what happens, or let the computer run hours of factory time and compare the numbers.

![i4sim: movers carry products between producers on a factory floor](https://github.com/SMB-M87/Kinetra-Lab/raw/main/docs/media/i4sim-clip.gif)

## Table of contents

- [What happens on the floor](#what-happens-on-the-floor)
- [Run](#run)
- [Controls](#controls)
- [On screen](#on-screen)
- [How a mover finds its way](#how-a-mover-finds-its-way)
- [Traffic policies](#traffic-policies)
- [A motion tick](#a-motion-tick)
- [Measuring and comparing](#measuring-and-comparing)
- [Structure](#structure)
- [Tests](#tests)
- [Where it comes from](#where-it-comes-from)

[Parent guide](Labs) · [Project overview](Project-overview) · [Documentation index](Home)

Subpages:

- Your own floor: [Drawing a floor](I4sim-editor) · [Pausing a run to change it](I4sim-editor-paused-run) · [Keeping your floors](I4sim-floors)
- The game: [Playing i4sim](I4sim-playing) · [Breaking things on purpose](I4sim-disruptions) · [Two runs side by side](I4sim-comparison) · [The run report](I4sim-run-report) · [Command line](I4sim-command-line) · [Blueprints](I4sim-blueprints)
- The factory: [From order to product](I4sim-production) · [How a mover moves](I4sim-motion) · [Keeping movers apart](I4sim-safety)
- Traffic: [Traffic policies](I4sim-traffic) · [Passing head-on](I4sim-passing) · [Parking and leaving](I4sim-parking) · [Sharing the parking places](I4sim-parking-demand) · [When a mover gets stuck](I4sim-stalls) · [Planning together](I4sim-planning) · [Driving by planned routes](I4sim-planning-routes)
- The code: [How i4sim is built](I4sim-architecture) · [Changing i4sim](I4sim-changing) · [Changing the floor of a run](I4sim-floor-change) · [Differences and open points](I4sim-differences) · [Tests](I4sim-tests) · [Cards](I4sim-docs-cards)

## What happens on the floor

A floor is described in a file, the *blueprint*: how large it is, where the stations are, where the vehicles park, and where nobody may drive. A vehicle is called a *mover*, a station a *producer*.

While the factory runs, products are ordered at random. Each has a recipe: four or six steps of five seconds, at stations that can do them. The factory looks for the cheapest station and the nearest mover that can leave. That mover fetches the product, takes it from station to station, and stays with it until it is done. Then it takes the next job or goes home to park. [From order to product](I4sim-production) follows one product through this.

The random part comes from a *seed*, a starting number. The same floor with the same seed and the same settings gives exactly the same day in the factory, down to the last position of the last mover. That is what makes comparing worthwhile: change one setting, and every difference you see comes from that setting.

## Run

Start i4sim from the [launcher](Launcher), or directly:

```sh
./build/kinetra_i4sim
./build/kinetra_i4sim --blueprint labs/i4sim/blueprints/3840x2400.json --run
./build/kinetra_i4sim --blueprint labs/i4sim/blueprints/3840x2400.json --ticks 1000000 --output /tmp/i4sim-results
```

The first shows cards to choose a floor from, or to [draw one yourself](I4sim-editor), the second starts one floor at once, and the third computes 5,000 simulated seconds without opening a window. The [quick start](Project-overview#quick-start) tells how to build; every build needs nlohmann JSON 3.11 or later. All options are on [the command line](I4sim-command-line).

## Controls

Drag to move the floor, click a mover or a station to look into it, and press RUN or `R` to start and restart. `B` breaks the selected mover, stops the selected station or closes the selected aisle. `P` opens the report, `C` compares two runs. `Q` and `E` make time go slower and faster. There is no player, so the arrow keys do nothing. [Playing i4sim](I4sim-playing#controls) has the whole list, and how it works on a phone.

## On screen

A strip at the bottom left shows the time, the pace and the contacts, and below them the settings. A selected mover has an inspector that says what it is doing and what it waits for. The toolbar at the top holds the settings, the report, the comparison and EDIT, which opens the floor in [the editor](I4sim-editor). For anything else there is the `?` button: while it is on, everything you point at explains itself.

[Playing i4sim](I4sim-playing#asking-why) shows how to find out why a mover stands still.

## How a mover finds its way

A mover plans a route around the walls, and prefers cells where it is not crowded. On the way it steers around whatever it meets. There are four *steering profiles* for that, from the simple one of the original simulation to one in which both movers do half of the avoiding.

On top of the steering lies the *safety stop*. It cuts off any step that would make two movers touch. So they never do, and what is left to measure is how much time they lose.

More on [how a mover moves](I4sim-motion) and on [keeping movers apart](I4sim-safety).

## Traffic policies

Steering cannot solve everything. Two movers that meet in a one-lane corridor have nowhere to go. For such situations there are seven policies, all of them off at the start, so that you can see what each one does:

- who may enter a [junction or a corridor](I4sim-traffic);
- how two movers [agree on a side](I4sim-passing) before they meet;
- how movers [park and leave](I4sim-parking) without locking each other in;
- how a mover [gets loose](I4sim-stalls) when it is stuck anyway.

The *showcase scenes* among the cards show six of these situations on a small floor, over and over again.

## A motion tick

The factory moves in steps, 200 per simulated second. In each step a picture is taken of the whole floor, the policies decide who has to wait, all movers steer by that one picture, and then all move together. So nobody has an advantage from being first in the list. The [order of the systems](I4sim-motion#a-motion-tick) inside such a step is fixed and is part of the result.

## Measuring and comparing

Watching shows *that* something changes. To know *how much*, there are three tools, from quick to thorough:

- [The run report](I4sim-run-report) sums up one run: products per hour, the share of time spent waiting, the busiest places, the longest standstills.
- [Side by side](I4sim-comparison) runs the same factory twice in one window, with one setting different.
- [Experiments](I4sim-tests-experiments) repeat that for many seeds and floors and tell whether the difference is more than luck.

You can also [break something](I4sim-disruptions) and measure how long the floor needs to recover: a mover that dies, a station that stops, an aisle that closes, or an order that has to go first.

## Structure

The part that decides is separate from the part that draws. The simulation, the loaders and even the handling of keys work without a window, so almost everything can be tested on a computer without a screen. The algorithms for routes, steering and traffic are Kinetra's; i4sim decides when to use them and with which values.

[How i4sim is built](I4sim-architecture) shows the parts and the order in which they work. If you want to change something, [changing i4sim](I4sim-changing) tells where, and which rules to keep.

## Tests

Every rule has a test that needs no window. Whole runs are pinned to one number each, so that a change in behavior cannot slip through unnoticed. Experiments check the policies over thousands of runs. [i4sim's tests](I4sim-tests) explains what is checked and how to run it.

## Where it comes from

i4sim was ported from an existing simulation in C#. [Differences and open points](I4sim-differences) tells what was kept, what was changed, and what does not work well yet.
