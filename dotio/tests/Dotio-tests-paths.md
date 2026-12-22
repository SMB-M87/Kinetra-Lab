# Do smoothed routes look better in Dotio?

An enemy follows a route from cell to cell, so it moves in short straight lines with corners between them. Kinetra can round those corners. This experiment asked whether enemies then walk more smoothly, and whether they are still as good at finding you. The answer to both is yes, but smoothing is still switched off by default.

[Dotio tests](Dotio-tests) · [Dotio](Dotio) · [Documentation index](Home)

## How it was measured

"Smooth" has to become a number before you can compare it. Three were chosen, only for enemies that are following a route:

- **Turning:** how much an enemy changes direction for each cell it walks.
- **Sharpest bends:** how tight its curves are, leaving out the most extreme five percent.
- **Length:** how far it walked during a chase, compared with the straight line from beginning to end.

Turning had to go down by at least 5 percent and the sharpest bends by at least 10. In return nothing else was allowed to get worse: not the length (1 percent at most), not how many chases succeed or how long they take (5 percent at most), and enemies must not touch walls more often.

The experiment `paths.json` plays thirty mazes of three minutes on EASY, MEDIUM and HARD. `paths-methods.json` does the same for every method of smoothing that Kinetra has.

## The result

Enemies turned least with `fillet` and `pursuit` together. *Fillet* replaces every corner by an arc of a circle, as wide as the enemy can turn. *Pursuit* means that the enemy no longer walks from point to point, but always aims at a point one cell ahead on the route.

| Measure | Change | Range |
| --- | --- | --- |
| Turning | −31.4% | −33.6 to −28.9 |
| Sharpest bends | −45.8% | −47.3 to −44.1 |
| Length | −1.4% | −2.8 to 0.0 |

The range tells how sure the number is: it is where the real difference most likely lies. Chases succeeded as often and lasted as long as before, and no enemy ended up in a wall. About 23 times per round a rounded corner would have come too near a wall; there the enemy simply takes the original piece of route.

One outcome was unexpected. The methods that leave the corners of a route sharp do *worse* than no smoothing at all. The ordinary way already turns to the next point a little before it reaches a corner, and so cuts it slightly.

The [table with all methods](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-dotio-measurements#paths-every-method-2026-12-04) is in the measurement history.

## Trying it

By default the method is `none`, and the game plays exactly as before. In an experiment you switch smoothing on with a variant:

```json
{"paths": {"pathSmoothing": "fillet", "pathFollowing": "pursuit"}}
```

All routes are then smoothed: for chasing, hiding, wandering and stepping aside. The function is `smooth_route()` in [route.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/navigation/route.h). The [tests that turn the maze](Dotio-tests#metamorphic-relations) also run with smoothing on, and hold.

What no experiment can tell is how it feels to be chased by enemies that walk like this. For that somebody has to play it.
