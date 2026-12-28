# The skater's body: poses and drawing

To the physics a skater is a weight above a board. You see a person who bends their knees, puts a foot down to push, grabs the board and tumbles. This page explains how a body is made from a ride that has none, why that body cannot change the ride, and how it is drawn cheaply enough for eight riders at once.

## Table of contents

- [From a ride to a body](#from-a-ride-to-a-body)
- [What the body shows](#what-the-body-shows)
- [Falling and getting up](#falling-and-getting-up)
- [Drawing it](#drawing-it)
- [Invariants and contracts](#invariants-and-contracts)
- [Common changes](#common-changes)
- [Known limits](#known-limits)
- [Tests](#tests)

[Riding the skatepark](Skatepark-riding) · [Skatepark](Skatepark) · [Documentation index](Home)

## From a ride to a body

```mermaid
flowchart LR
    Ride["RiderState:<br/>board, weight, stance"] --> Moves["moves_of:<br/>a hand on the board?<br/>feet free?"]
    Ride --> Figure["RiderFigure:<br/>where each joint is"]
    Moves --> Figure
    Figure --> Pose["RiderPose:<br/>18 joints"]
    Pose --> Motion["RiderMotion:<br/>between two steps"]
    Motion --> Model["RiderModel:<br/>eight shapes"]
```

*Takeaway:* everything flows away from the ride. Nothing the body does comes back to it.

`RiderFigure` is stepped once after each step of the ride. From the board, the weight and the stance it works out where hips, trunk, head, hands and feet should be. Knees and elbows follow from that: Kinetra's [two-bone reach](https://github.com/SMB-M87/Kinetra/wiki/Engine-math-physics-turning#reaching-with-two-bones) places them, so bones keep their length and joints bend to the right side.

What the body wants is approached a little at a time. When you let go of the stick the rider straightens up instead of jumping upright.

## What the body shows

- **Crouching and popping** follow the height of the weight.
- **Leaning** brings the hips over the toes or the heels.
- **Pushing** takes the foot at the back to the ground, once for every push, and only while a wheel carries the board. In the air, or with the board lying on an edge, a stroke under way stops within 0.05 seconds and the foot comes back: there is nothing to push on. Both feet also stay on the board while it [slides](Skatepark-riding-falling#landing-crosswise).
- **A grab** brings one hand to the edge of the board by the toes.
- **A flip or a shove-it** frees both feet until the board is round.
- **A grind** spreads the arms.

The rider stands sideways and looks where the board goes. `Footing` says which foot is in front; a *goofy* rider is the mirror image of a *regular* one. Your rider is regular.

## Falling and getting up

In a fall the body comes loose from the board and ends on its back. Head, hands and feet are tested against the park, so they lie *on* the ground. The rider also turns until there is room for every joint, or takes the best direction there is.

A fall can start with the head already inside a wall or through a thin ledge. The rider then turns the upper body about the hips, a few centimetres a step, until the way from hips to head is free. So the head comes out on the side of the hips. Where something stays in the way of its resting place, the head keeps its direction, and a lying rider lies still. This holds in a fall only, not while riding or getting up.

The ride puts a fallen board back at a safe place in one step. The body appears lying beside it at the same moment, and takes 0.6 seconds to get up. After a restart while riding, the rider stands on the board at once.

## Drawing it

The rider is eight rigid shapes: hips, chest, head, helmet, sleeve, forearm, trouser leg and shoe. Both arms use the same two, and the shin is the thigh turned around. Equal shapes are drawn together, so eight riders take as many draw calls as one. That is what the [budget](Skatepark-look-speed#the-budget) asks for.

A step is 1/120 second, and a frame falls between two of them. `RiderMotion` therefore blends the last two poses. It does not blend over a restart or getting up, because the rider would be smeared across the park.

Close to a wall the camera can end up inside the rider. While it is within 25 cm of the body, the rider is left out of the picture.

## Invariants and contracts

- **The body never changes the ride.** `RiderFigure` reads a `const RiderState &`. It is not stored either: one that is made for a ride under way starts in the pose that fits.
- **Step it once after every step of the ride,** with `moves_of(state)`. After a restart, make a new one, unless the rider was lying down: then keep stepping it, and it gets up.
- **Call `put` instead of `ticked` on `RiderMotion`** whenever the rider is somewhere else at once.
- **A foot tells whether it is on the board** (`left_foot_on_board`). During a push the foot at the back is not.
- **One model serves all riders.** `RiderModel::show` takes the pose and adds to the list it is given.

## Common changes

**Change a pose.** The values stand at the top of [rider_pose.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/src/rider_pose.cpp), such as how low the hips are in a crouch. The sizes of the body are in `namespace body` in [rider_pose.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/rider_pose.h).

**Another grab.** `Grab` also knows the nose, the tail and the heels, and the body can reach all four. Only `moves_of` has to ask for them.

**Change how a fall ends.** That is `RiderFigure::kept_out`. It is not enough to count how often the head is inside something, because a head that is pushed out in every step shakes. Check also that a lying rider lies still and is not wrung at the waist.

**Change a shape.** Do that in [rider_model.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/src/presentation/rider_model.cpp). Colors are in `look.h`.

## Known limits

- Hands and knees pass through a wall when you ride close along it.
- In a few falls the head or the hips pass through an obstacle for a moment, or the trunk or a limb ends some centimeters inside one. With the board tilted steeply over a bank, the head can stay in the slope a little longer.
- Beside a low step, a fallen rider's head sometimes rests in the air, or the body ends clearly twisted at the waist.
- A toe can flicker when the board stopped against a wall.

## Tests

`rider_pose_tests.cpp` needs no window. It holds that planted feet stay on the board, that knees bend the right way, that a fall ends lying still on a surface, that a head inside a wall, ledge or slope comes out, and that no joint jumps in long random rides. `rider_model_tests.cpp` compares what is drawn with the joints and counts the cost of eight riders. Explain mode has a card for the rider, and `play_tests.cpp` checks that it covers every piece of the body.

```sh
ctest --preset dev -R '^kinetra_skatepark(_play)?:'
```
