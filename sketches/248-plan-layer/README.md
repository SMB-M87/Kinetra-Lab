# PLAN layer: three sketches

Sketches for SMB-M87/Kinetra-Lab#248: a debug layer in Dotio that shows which enemies hunt together, where each is going, and the line the search expects. Choose one before anything is built.

Every picture is the same moment of a real round, drawn by the engine: seed 85, MEDIUM, `STRENGTH` 3, frame 2798, paused. Three pursuers close both ends of the corridor; the search expects the player to leave through the opening at the top. The lines are the search's own principal variation (Monte Carlo, 3 rounds deep), not drawn by hand. Without the layer: [0-without.png](0-without.png).

Rose is the group, tan is the player's expected moves. The numbers are rounds: equal numbers happen at the same time. These enemies are slower than the player, so their first step lands in round 2.

| | Shows | Drawback |
| --- | --- | --- |
| **1. Lines** (recommended) | A ring around each hunter, its way as a thick line with round numbers, its goal as a filled disc; the player's expected way dashed. What the search expects after the goals is thin and dotted. | Two hunters on the same way draw their lines and goals close together. |
| **2. Cells** | The board the search sees: every cell it expects someone in, tinted and labeled `A2`, `B3`, `YOU1`; goals have a border. | The most text, and the direction must be read from the numbers. Zoomed out, the labels cover the cells. |
| **3. Net** | Only the outcome: each hunter and the player as a ghost at the goal round, and the goals joined into a net. | Skips the steps in between, so arrows cross walls; the net is flat when the goals lie in a row, and only a line with two hunters. |

## 1. Lines

![Lines](1-lines.png)

With VELOCITY and PATHS on: [1-lines-beside.png](1-lines-beside.png). As a viewer with deuteranopia sees it: [1-lines-deutan.png](1-lines-deutan.png).

## 2. Cells

![Cells](2-cells.png)

With VELOCITY and PATHS on: [2-cells-beside.png](2-cells-beside.png). Deuteranopia: [2-cells-deutan.png](2-cells-deutan.png).

## 3. Net

![Net](3-net.png)

With VELOCITY and PATHS on: [3-net-beside.png](3-net-beside.png). Deuteranopia: [3-net-deutan.png](3-net-deutan.png).

## Recommendation: 1

It is the only one that shows the whole answer (who, where, and in which order) without leaving the map, and it looks like PATHS, which readers of the debug menu already know. Under PATHS it stays readable: the yellow route runs inside the thick rose line, so the picture also shows where an enemy leaves the plan.

The row and its card, in [1-lines-menu-and-card.png](1-lines-menu-and-card.png): `PLAN`, a rose swatch, between PATHS and COLLISION SHAPES, off at the start.

> **Plan.** The pursuers that hunt together, ringed in rose, the way each takes to its goal, and your expected way out, dashed.
>
> From STRENGTH 2 up they search one small game together; equal numbers are the same round.
>
> Try: Set STRENGTH to 3, break sight with a few pursuers and see which corridors they close.

## What the real step must store

- The planner keeps the principal variation (`PursuitPlan::line`), but as bare vertices, private, and without who moves or in which round. `PursuitGroup`, the part others can read, has the members and goals only.
- Store per move of the line its mover and its round when the search runs (the game that knows them is gone afterwards), and give `PursuitGroup` one track per member and one for the player: positions with their round.
- The planner's plan is saved in a snapshot, so the added fields go into its store and restore too.
- A plan is reused while the player stays in its cell and the hunters stay on their paths. Draw each line from the hunter's present cell onward.

## Not shown

- Dotio plans one group at a time, the nearest pursuers, so there is no picture of two groups.
- Between two decisions a hunter can see the player and turn to ATTACK; it keeps its ring until the next decision.
- Rose and tan stay at least 0.07 (Kinetra's `distinct_distance`) from each other and from every state and layer color of Dotio, normal and with the three simulated color-vision types. Only deuteranopia is shown as a picture.

The drawing code is throwaway, in the commit marked so: `labs/dotio/sketch/`. `plan_sketch shoot 3 1 85 2798 <directory> 1` takes the pictures again.
