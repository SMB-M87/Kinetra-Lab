# How a run of Evo ends

Your family has laid out its first field, or its last grazer has died. The world stops, its last picture stays for a second, and then a card tells how it went: what was won or lost, how far the family climbed, and who descended from whom. This page explains when a run ends, what is on the card and what you can do from there.

## Table of contents

- [Won or lost](#won-or-lost)
- [The card](#the-card)
- [The family tree](#the-family-tree)
- [What next?](#what-next)
- [Which worlds end](#which-worlds-end)
- [In the code](#in-the-code)

[Playing Evo](Evo-playing) · [Evo](Evo) · [Documentation index](Home)

## Won or lost

| You start from | You win when |
| --- | --- |
| ONE LINE or RIVER | The family lays out its first field |
| MAZE or RIFT | The family reaches the river: a grazer has it in sight |

You lose when no grazer is alive. Hunters may still walk around; they are not family. If the first field and the last death fall in the same moment, you have won.

The goals differ because stone lies only across the river. From the maze and the rift that is so far that a family left alone hardly ever builds there ([findings](Evo-findings-line#one-line-in-the-large-world)).

## The card

At the top stands what happened, such as THE FIELD STANDS, THE RIVER IS REACHED or YARA'S LINE ENDED, with a sentence about it. Below are the time, the number of generations, the most grazers alive at once, and the seed.

Then comes the ladder, each step with its time and the generation that reached it. It has two steps more than the row at the top of the screen, which has no room for them on a phone: CART and MINE. A step that was not reached is gray.

A step may say EARLIER, or miss its generation. That happens when the run began from a world with a past, as with the launcher's option [`--after`](Launcher-options#which-lab-and-which-world). The world remembers when most steps were taken, but not by which generation, and of a first child or a cart not even the time.

## The family tree

The founder stands at the top, and each child one row below its parent. A child of [two parents](Evo-family-and-bonds-parents) stands below the one that carried it, with a second line from the other. A gold line leads to everyone who is still alive, so you see at a glance which of the founder's children have a family today. Most branches end in gray. After a loss a red cross marks the last of the creatures in the picture to die.

The picture has room for 12 rows of 9 creatures. In a larger family the living branches go first, then the ones with the most descendants, and rows between the first and the latest are left out.

## What next?

| Button | What it does |
| --- | --- |
| AGAIN, after a win | A new run on the next seed: another founder, and food in other spots |
| TRY AGAIN, after a loss | The same seed and founder once more. Left alone it would end the same way, so what you do differently decides |
| LOOK IN LAB | Opens this run in [LAB](Evo-playing#two-views-play-and-lab), where the world goes on. PLAY brings the card back, with the ending it had |
| SEND and your line's name | Takes a creature of this run [into the open world](Evo-playing-newcomer), where its line has to last by its own strength |
| LAUNCHER | Back to the start menu |

Space, Enter, the A button of a gamepad, or a press anywhere beside the buttons does the same as the first button. For half a second after the card appears nothing reacts, so a click meant for the world does not start a new run. SETTINGS, [GIF](Launcher-overlays-gif) and `?` keep working, and `?` explains every part of the card.

The rules you changed in LAB stay, as they do with RESTART. TRY AGAIN with other [rules](Evo-rules) is therefore a fair way to find out what a rule does.

## Which worlds end

Only a world with one founder and without newcomers has an ending: the launcher's four places to start, and in the lab's own program `--one-founder` with `--settle`, in the meadow, on the river map and in the large world. A world of many families is no single story. In the open world only [a line that was sent in](Evo-playing-newcomer#lasted-or-died-out) gets a card, and the world goes on after it.

- **A world loaded with `--load-world`** has no ending, because it goes on under the lab's ordinary rules, in which newcomers walk in.
- **A world that was already past its first field when it began** is not won by that field, since you did not play it. It can still be lost.
- **A world that begins without a living grazer** gets no card.

Only a run you play stops. A film, a capture, a replay and a run without a window go on past the ending.

## In the code

The ending is found in the `Application`, in the very tick in which it happens, so a run ends in the same tick at every speed. `Lineage` ([lineage.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/lineage.h)) keeps the family from the births and deaths of each tick, and `run_end()` ([run_end.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/run_end.h)) decides. Neither changes the world, so its fingerprint is that of the same world without an ending.

Three members of `Application` matter to whoever builds on this. `run_end()` is the ending, if there is one. `stop_at_end` says whether the world should stop there; it is off unless a session sets it. `ended()` is true only while the world stands still for the card, thus not in LAB.

The card is Kinetra's [end screen](https://github.com/SMB-M87/Kinetra/wiki/Engine-ui-end-screen), filled in [end_screen.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/src/presentation/end_screen.cpp), and the tree's places come from [`tree_rows()`](https://github.com/SMB-M87/Kinetra/wiki/Engine-ui-sizing#a-tree-in-rows).
