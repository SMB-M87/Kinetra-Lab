# Do smoothed routes look better in Dotio?

An enemy follows a route from cell to cell, so it moves in short straight lines with corners between them. Kinetra can round those corners. These experiments asked whether enemies then walk more smoothly, and whether they are still as good at finding you. The answer to both is yes, so the game smooths every route.

[Dotio tests](Dotio-tests) · [Dotio](Dotio) · [Documentation index](Home)

## How it was measured

"Smooth" has to become a number before you can compare it. Three were chosen, only for enemies that are following a route:

- **Turning:** how much an enemy changes direction for each cell it walks.
- **Sharpest bends:** how tight its curves are, leaving out the most extreme five percent.
- **Length:** how far it walked during a chase, compared with the straight line from beginning to end.

Turning had to go down by at least 5 percent and the sharpest bends by at least 10. In return nothing else was allowed to get worse: not the length (1 percent at most), not how many chases succeed or how long they take (5 percent at most), and enemies must not touch walls more often.

It took two steps. First `paths-methods.json` tried every method of smoothing that Kinetra has, in thirty mazes of three minutes on EASY, MEDIUM and HARD, and `paths.json` measured the best one. Then came the decision to make it the default. For that, `verdict-routes.json` and `verdict-routes-band.json` play two hundred other mazes, with [the walker and the mixed player](Dotio-tests-experiments#who-plays), and their limits were fixed before the first run. A choice made on some mazes looks too good on those same mazes.

## The result

Enemies turned least with `fillet` and `pursuit` together. *Fillet* replaces every corner by an arc of a circle, as wide as the enemy can turn. *Pursuit* means that the enemy no longer walks from point to point, but always aims at a point one cell ahead on the route.

| Measure | Change on the first thirty mazes | Range |
| --- | --- | --- |
| Turning | −31.4% | −33.6 to −28.9 |
| Sharpest bends | −45.8% | −47.3 to −44.1 |
| Length | −1.4% | −2.8 to 0.0 |

The two hundred new mazes confirmed it, in the game with gifts, elites and an ally: 28.9 percent less turning, and sharpest bends 41.4 percent milder. Every limit held on every difficulty.

The range tells how sure the number is: it is where the real difference most likely lies. Chases succeeded as often and lasted about as long as before, and enemies did not touch walls more than was allowed. About 23 times per round a rounded corner would have come too near a wall; there the enemy simply takes the original piece of route.

One outcome was unexpected. The methods that leave the corners of a route sharp do *worse* than no smoothing at all. The ordinary way already turns to the next point a little before it reaches a corner, and so cuts it slightly.

The [table with all methods](https://github.com/SMB-M87/Kinetra-Lab/wiki/History-dotio-measurements#paths-every-method-2026-12-04) is in the measurement history.

[The hunter](Dotio-hunter) was not judged. It first comes after three minutes on HARD, and a round of these experiments ends there.

## Comparing with the old routes

The game uses `fillet` and `pursuit`. In an experiment this variant brings the old routes back, from cell to cell:

```json
{"paths": {"pathSmoothing": "none", "pathFollowing": "visible"}}
```

An experiment that compares with the old routes has to name them like this, because a variant without `paths` follows the game. To see the difference yourself, switch on PATHS in the debug menu.

All routes are smoothed: for chasing, hiding, wandering and stepping aside. The function is `smooth_route()` in [route.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/navigation/route.h). The [tests that turn the maze](Dotio-tests#metamorphic-relations) run with and without smoothing, and hold.

What no experiment can tell is how it feels to be chased by enemies that walk like this. For that somebody has to play it.
