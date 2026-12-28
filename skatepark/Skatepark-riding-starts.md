# Starting a skatepark ride on a slope

A ride can start anywhere in a park, also on a slope. This page tells how the board is placed there, and what to know when you choose a start.

[Riding the skatepark](Skatepark-riding) · [Staying on and falling](Skatepark-riding-falling) · [Documentation index](Home)

## How the board is placed

A start may lie on a slope. Where all four wheels rest on one plane of at most about 20°, the board starts along the slope with every wheel down. Hold up from the first moment, and the rider climbs it, also after a restart.

Elsewhere, such as on a narrow strip, at the foot of a bank or on a steeper slope, the board is placed level, with its middle above the ground. It settles within about a second.

## Choosing a start

Three things to know when you choose a start in a [park file](Skatepark-park-file) or in a program:

- **Take a slope wider than the board.** On a narrow, steep strip the rider can hop in place for some seconds, or fall there again and again, because getting up leads back to the same start.
- **A push needs ground that is fairly flat.** On a slope steeper than about 20° it gives no force (`push_flatness`). A rider placed straight across such a slope can stand still until something turns the board.
- **Stay off the foot of a bank.** With the wheels partly on the flat and partly on the bank, a rider who holds up first rolls back a few metres.

BUILD avoids all three: it only picks level places.
