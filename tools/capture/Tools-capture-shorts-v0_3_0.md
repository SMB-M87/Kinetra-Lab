# Shorts of v0.3.0

What fits in half a minute, and would only slow down [the film of version 0.3.0](Tools-capture-releases-v0_3_0)? This page lists the ideas for its shorts: fifteen, each with one question and the shot that answers it. One has a script, [the making-of](Tools-capture-shorts-v0_3_0-making-of). None has been rendered.

## Table of contents

- [From the film's own world](#from-the-films-own-world)
- [From Evo](#from-evo)
- [From Reversi](#from-reversi)
- [From Dotio](#from-dotio)
- [How it was made](#how-it-was-made)
- [What is missing before they can be filmed](#what-is-missing-before-they-can-be-filmed)

[Shorts](Tools-capture-shorts) · [Writing a short](Tools-capture-shorts-script) · [Filming v0.3.0](Tools-capture-releases-v0_3_0-filming) · [Documentation index](Home)

## From the film's own world

These two use the world of [the first film](Tools-capture-releases-v0_3_0#the-first-film), ONE LINE on seed 50, filmed upright.

- **1, *Six seconds late*.** Question: what if you find fire six seconds after dark? Shot: `night`, from the last daylight to the sixth catch. The fire catches 6.3 seconds after nightfall, and six are caught that night, all of them after it.
- **2, *Born at the wrong moment*.** Question: what can one creature do with ninety seconds, if sixty of them are night? Shot: `sixth` and `after`, close to grazer 942 from its birth to its death. It ends on the number of its descendants at minute 39: everybody.

## From Evo

- **3, *Too far from the river*.** Question: does it matter where you are born? Shot: a drawing of fifty families in the meadow, near the river, and fifty at the rift in the west. All hundred find fire. 47 build a hut in the meadow, and 3 at the rift, because every stone for a hut lies across the river ([source](Evo-findings-line)).
- **4, *Nobody leads*.** Question: who decides which way around the rock? Shot: `stream`, which has a script. Twelve creatures on the move pass a rock on both sides, at a quarter of the speed. What the voice may say about how they decide has to come from [the page on creatures](Evo-creature).
- **5, *Eight of you*.** Question: how long would your family last among strangers? Shot: `send`, with the panel that counts them. Of twenty seeds, fifteen reached a field and sent a line. None of the fifteen lasted thirty minutes; the longest held out 22:07. The other five never sent one ([how it was counted](Tools-capture-releases-v0_3_0-filming-shots#count-it-yourself)). An older count is on [the page on sending](Evo-playing-newcomer).
- **15, *Two parents*.** Question: whose child is it, if there are two? Shot: `two`, once a scene of the film. Children of two parents are an option of `kinetra_evo`, `--bonds`, and the version you download has no switch for it. The short has to say so.

## From Reversi

All five have a script, `reversi.sh`, and [a description](Tools-capture-releases-v0_3_0-filming#the-loose-shots). They are filmed wide, so they need an upright crop or scene.

- **6, *One disc*** (`turn`). Question: how can one move turn a whole row over?
- **7, *The worst square on the board*** (`take-back`). Question: why is the square beside the corner a trap?
- **8, *Look inside*** (`inside`). Question: what does a computer see when it looks at your move?
- **9, *Climbing the ladder*** (`ladder`). Question: how much better is the next opponent? In the ladder's own test ALPHA-BETA wins 100% of 200 games against MINIMAX, by 42.6 discs on average ([source](Reversi-opponents)).
- **10, *Where you lost it*** (`look-back`). Question: which move cost you the game? SOLVER goes back through a lost game and points at it.

## From Dotio

- **11, *The map in your head*.** Question: what do you still know about a place you have left? Shot: press M in a round; [the map](Dotio-map) holds only what you have seen, and dying wipes it.
- **12, *The gold ring*.** Question: why does that one not fall over? Shot: [an elite](Dotio-hunter) with its gold ring and a dot for each hit left, beside an ordinary enemy, until the dots are gone.
- **13, *Racing yourself*.** Question: can you beat who you were yesterday? Shot: [the ghost](Dotio-ghost) of your best round runs beside the player.

## How it was made

- **14, *Who moved my legs?*** Question: what does it take to change how everybody walks? [Its script](Tools-capture-shorts-v0_3_0-making-of) is written and waits on the user.

## What is missing before they can be filmed

- **Dotio's three have no scene** in [the capture tool](Tools-capture-scenes). Each needs one, with a fixed seed and input that is played by a script.
- **An upright window for the film's world.** The camera of the shorts, `shorts.patch`, can film upright, but it needs [the extra keys](Tools-capture-releases-v0_3_0-filming-shots#the-cameras-own-keys) of the film.
- **A script for fourteen of them.** The titles here are working titles, and each claim still needs its `CLAIMS` line.
- **Demo has no short of its own scenes.** Its SAVE AS FILE and MY SCENES are switched off in this version, so nobody could repeat what such a short shows.
