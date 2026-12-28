# Staying on the skateboard, falling and getting up

Someone who rides for the first time bumps into everything. If each kerb threw them off, they would lie on the ground more than they ride. This page tells when the rider stays on the board, when it is a fall after all and where the rider gets up again. Where a ride can begin is on [its own page](Skatepark-riding-starts).

## Table of contents

- [Rolling into an edge](#rolling-into-an-edge)
- [Landing crosswise](#landing-crosswise)
- [When it is a fall](#when-it-is-a-fall)
- [Getting up](#getting-up)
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
    Slant -->|no| Low{"At most 0.15 m high,<br/>and not crouching?"}
    Low -->|yes| Climb["Roll onto it"]
    Low -->|no| Fast{"Faster than 5.5 m/s?"}
    Fast -->|no| Back["Roll back,<br/>still on the board"]
    Fast -->|yes| Fall["Fall"]
```

*Takeaway:* at pushing speed a high edge turns you back, and only more speed makes it a fall.

Pushing alone reaches about 5 m/s, 18 km/h, so it stays below that limit. The board rolls back at a quarter of the speed it came with. While you hold up that is at least 1 m/s, enough to get clear. Without a key it comes to rest between two edges, because a touch never adds speed.

An edge of up to 0.15 m, such as the rim of a low pad, is one to roll onto, whether you push or coast. A rider who holds POP rolls back from it, because bent legs have no room left to take the bump. Let go in time, and the rider pops onto it.

A rider who comes down just in front of an edge is turned back too, before the wheels are on the ground. One who is still rising is not, because that rider may yet get on top.

When only one axle hits, the nose is thrown down. The rider then quickly pulls in the legs, so that the body does not go over the board. This also saves a landing with the rear wheels on the back edge of a deck, and most slow rolls off a deck.

## Landing crosswise

Turn the board in the air and you may come down with it across the way you fly. Wheels do not roll sideways, so full grip would throw the rider over the board. Instead the board slides until most of the sideways speed is gone, and then the wheels grip again.

A slide needs more than 0.08 seconds in the air and more than 2 m/s across the board at touchdown. It ends below 1.25 m/s across, usually well within a second, and also in the air, in a grind, with a fall or a restart. A slower or nearly straight landing grips at once. Steering on the ground never starts a slide.

The leg does not push during a slide or just after it, so holding up does not keep it going.

## When it is a fall

The rider falls when the body hits something hard, or touches it while the board is tilted far over. So does [landing halfway through a flip](Skatepark-tricks#landing-it). Two states count as a fall as well, so that you never have to solve them:

- **Hanging almost still for a second.** No wheel carries you: you hang in the air, the board rests on an edge with its underside, or you lie on your weight. Holding a thin wall between the wheels counts too. It happens on the lip of a steep bank, where one axle comes down behind the edge while the other stays in front.
- **Being in the air for more than two seconds,** as happens past the end of the land, 600 m outside the park.

**A board that lies on an edge is not in the air.** The underside of the board is solid: the engine's [board](https://github.com/SMB-M87/Kinetra/wiki/Engine-math-physics-rolling-body-board) rests on what it touches and reports the contact. So a rider who comes down on the thin lip of a quarter without a deck lies on it with the board, and nothing sinks into the concrete. No time in the air is counted there, and TRICK starts no flip. With up held the rider usually rolls off the lip again. Without a key most riders still fall there, at once and not after a second of hanging.

Only the board with no wheel down hangs by this rule. A board on an edge with one axle still on the ground is [left alone](#known-limits), because counting it would turn the slow roll off a low ledge into a fall. Hold up to get off such an edge. The engine normally helps the hanging wheels down, and takes that work from the rider's speed. For a slow rider who holds up that help is off (`Rider::board_under`), so the push wins and the rider rides on or tips off.

## Getting up

A fallen rider lies for 1.2 seconds and then gets up by itself at a safe place passed shortly before: flat ground, with all four wheels on it. If there was none yet, that is the start. After a fall in a park you then change in [BUILD](Skatepark-build#riding-on), it is the start as well.

## How the rule sees an edge

A wheel reports one contact. A wheel on the floor that also touches a wall reports the floor, so the wheels cannot tell that there is an edge. `Rider::roll_back_from_an_edge` in [rider.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/src/rider.cpp) therefore looks just ahead of the two leading wheels, and once more 0.15 m higher. Only a face that is there both times turns the rider back. For a rider who crouches the first look is enough.

- **A steep face** is one of more than 60°, both to the world and to the board. So a bank is ridden up, and rolling off a lip with the nose down does not count.
- **It works for a rider on four wheels,** forwards and backwards, for one whose front wheels have just come from a bank onto level ground, for one who crouches, also in the first 0.15 seconds in which the wheels lift, and for one who comes down through the air.
- **It leaves the rest alone:** rising in the air, in a grind, while popping, and while rolling back with down held.

In the air no wheels keep the board in line, so only the speed into the edge turns around and the speed along it stays. The fall goes on beside a face that stands 0.6 m or more above the wheels, and for a rider who falls faster than 3.4 m/s. At a lower edge it stops for an instant.

A rider in the air quickly pulls in the legs. At the foot of a bank the wheels also carry nothing for an instant, and pulling in the legs there would make the rider hop into a ledge behind it. So on level ground the legs wait 0.03 seconds, unless the rider is really jumping (`only_lightly_off_the_ground`).

The values of the edge rule begin with `edge_`, and those of a slide with `slip_`, in [feel.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/feel.h).

## Known limits

- **An edge right after a bank.** Off a gentle bank a rider stays on at a ledge behind it, and with up held often hops onto it; of 560 such starts with up held, 4 ended in a fall. Off a bank of 27° or more some still fall.
- **Rolling back off a deck.** With down held the rider often falls off the edge of a deck, even a low one. Rolling slowly forwards off a deck of about 0.35 m can go wrong too. Pop off it.
- **Braking after a crooked landing.** At about 5 m/s, braking after a slightly turned landing can throw the rider, and so, rarely, can braking just after a slide. A crosswise landing at 6 m/s does not always hold either.
- **Two low steps close together** can still throw a rider.
- **A frozen rider.** Very rarely a rider who hangs over a narrow ledge is held there. Press R.
- **Resting on an edge.** Without a key, a rider can lie still on an edge with one axle down. Hold up to get off.

## Tests

`first_minute_tests.cpp` rides into edges of many heights, speeds and slants, also crouching, off a bank and coming down through the air. It also lets a beginner with random keys ride eight first minutes for each of four habits, and sets a limit to the falls. `rider_tests.cpp` holds the falls, the getting up, the starts on slopes, the crosswise landings, the landings on a deck's back edge, and riders who hold up on the edge of a block. It rides onto three lips, forwards and backwards: on a quarter's the board has to touch and nobody may hang, on a steep bank's riders hang, fall after a second and get up. A suite of its own holds the rider who rests on the board: not in the air, no trick, the same ride after storing, and both feet on the board.

```sh
ctest --preset dev -R '^kinetra_skatepark:'
```
