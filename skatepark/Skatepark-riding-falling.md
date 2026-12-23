# Staying on the skateboard, falling and getting up

Someone who rides for the first time bumps into everything. If each kerb threw them off, they would lie on the ground more than they ride. This page tells when the rider stays on the board, when it is a fall after all, where the rider gets up again, and where a ride can start.

## Table of contents

- [Rolling into an edge](#rolling-into-an-edge)
- [When it is a fall](#when-it-is-a-fall)
- [Getting up](#getting-up)
- [Starting on a slope](#starting-on-a-slope)
- [How the rule sees an edge](#how-the-rule-sees-an-edge)
- [Known limits](#known-limits)
- [Tests](#tests)

[Riding the skatepark](Skatepark-riding) · [Skatepark](Skatepark) · [Documentation index](Home)

## Rolling into an edge

Ride at pushing speed into a ledge. The wheels stop and the body wants to go on over them. A person would step back, and so does this rider: the board rolls back a little and the rider stays on. Hold up, and the rider pushes on, away from the edge.

```mermaid
flowchart TD
    Edge["The wheels come<br/>to a steep face"] --> Slant{"Nearly along it,<br/>under 30 degrees?"}
    Slant -->|yes| Along["Roll on along it"]
    Slant -->|no| Low{"At most 0.15 m high?"}
    Low -->|yes| Climb["Roll onto it:<br/>hold up"]
    Low -->|no| Fast{"Faster than 5.5 m/s?"}
    Fast -->|no| Back["Roll back,<br/>still on the board"]
    Fast -->|yes| Fall["Fall"]
```

*Takeaway:* at pushing speed a high edge turns you back, and only more speed makes it a fall.

Pushing alone reaches about 5 m/s, 18 km/h, so it stays below that limit. The board rolls back at a quarter of the speed it came with. While you hold up that is at least 1 m/s, enough to get clear. Without a key it comes to rest between two edges, because a touch never adds speed.

An edge of up to 0.15 m, such as the rim of a low pad, is one to roll onto. Hold up while you do; the rider then climbs it.

The rule makes a large difference. In 240 simulated first minutes in the standard park, with simple keys, the rider falls 1.2 times a minute. Without the rule it was 4.6 times.

## When it is a fall

The rider falls when the body hits something hard, or touches it while the board is tilted far over. So does [landing halfway through a flip](Skatepark-tricks#landing-it). Two states count as a fall as well, so that you never have to solve them:

- **Hanging almost still for a second.** No wheel carries you: you hang in the air, the board rests on an edge with its underside, or you lie on your weight. Holding a thin wall between the wheels counts too. It happens on the lip of a steep bank, where one axle comes down behind the edge while the other stays in front.
- **Being in the air for more than two seconds,** as happens past the end of the land, 600 m outside the park.

**A board that lies on an edge is not in the air.** The underside of the board is solid: the engine's [board](https://github.com/SMB-M87/Kinetra/wiki/Engine-math-physics-rolling-body-board) rests on what it touches and reports the contact. So a rider who comes down on the thin lip of a quarter without a deck lies on it with the board, and nothing sinks into the concrete. No time in the air is counted there, and TRICK starts no flip. With up held the rider usually rolls off the lip again. Without a key most riders still fall there, at once and not after a second of hanging.

Only the board with no wheel down hangs by this rule. A board on an edge with one axle still on the ground is [left alone](#known-limits), because counting it would turn the slow roll off a low ledge into a fall.

## Getting up

A fallen rider lies for 1.2 seconds and then gets up by itself at a safe place passed shortly before: flat ground, with all four wheels on it. If there was none yet, that is the start. After a fall in a park you then change in [BUILD](Skatepark-build#riding-on), it is the start as well.

## Starting on a slope

A start may lie on a slope. The board is placed level, with its middle above the ground, and settles onto the slope within about a second. From there a push moves it, as anywhere else.

Two things to know when you choose a start in a [park file](Skatepark-park-file) or in a program:

- **Take a slope wider than the board.** On a narrow, steep strip the rider can hop in place for some seconds, or fall there again and again, because getting up leads back to the same start.
- **A push needs ground that is fairly flat.** On a slope steeper than about 20° it gives no force (`push_flatness`). A rider placed straight across such a slope can stand still until something turns the board.

BUILD avoids both: it only picks level places.

## How the rule sees an edge

A wheel reports one contact. A wheel on the floor that also touches a wall reports the floor, so the wheels cannot tell that there is an edge. `Rider::roll_back_from_an_edge` in [rider.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/src/rider.cpp) therefore looks just ahead of the two leading wheels, and once more 0.15 m higher. Only a face that is there both times turns the rider back.

- **A steep face** is one of more than 60°, both to the world and to the board. So a bank is ridden up, and rolling off a lip with the nose down does not count.
- **It works for a rider on four wheels,** forwards and backwards, and for one who crouches, also in the first 0.15 seconds in which the wheels lift.
- **It leaves the rest alone:** in the air, in a grind, while popping, and while rolling back with down held.

The values begin with `edge_` in [feel.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/feel.h).

## Known limits

- **Coasting onto a low edge.** Without up held, a rider who rolls onto an edge of up to 0.15 m at 3 to 5 m/s often falls.
- **An edge right after a bank.** The rider is then still on two wheels, where the rule does not work, and can fall.
- **A slow roll off a high ledge.** The rider leans back when the nose drops steeply off an edge, on one axle or with the board already on that edge, which saves a low one. From about 0.45 m on it often ends in a fall. Pop off it.
- **A frozen rider.** Very rarely a rider who hangs over a narrow ledge is held there. Press R.
- **Creeping on an edge.** A rider whose board lies on an edge with one axle still down is not hung up. With up held against a block of 0.4 m, about one start in twelve stays nearly still there for more than two seconds, and a few for much longer. Let go of up, or press R.

## Tests

`first_minute_tests.cpp` rides into edges of many heights, speeds and slants. It also lets a beginner with random keys ride eight first minutes for each of four habits, and sets a limit to the falls. `rider_tests.cpp` holds the falls, the getting up and the starts on slopes. It rides onto three lips, forwards and backwards: on a quarter's the board has to touch and nobody may hang, on a steep bank's riders hang, fall after a second and get up. A suite of its own holds the rider who rests on the board: not in the air, no trick, the same ride after storing, and both feet on the board.

```sh
ctest --preset dev -R '^kinetra_skatepark:'
```
