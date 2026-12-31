# When you die in Dotio

A round ends when your health reaches zero. The world slows down and stops, and a card tells what hit you, how long you lasted and whether that is a new record. From there you can walk into the same maze again, choose another, or watch what went wrong.

## Table of contents

- [The last second](#the-last-second)
- [The card](#the-card)
- [The same maze, or another](#the-same-maze-or-another)
- [Which rounds count](#which-rounds-count)
- [The record](#the-record)
- [What the game does meanwhile](#what-the-game-does-meanwhile)

[Dotio](Dotio) · [Documentation index](Home)

## The last second

If the card appeared at once, it would cover the very arrow that killed you. So the world first plays on, slower and slower, for one second, stands still for a moment, and only then does the card fade in. Until then the words ROUND OVER tell that this was the end, and not just [another hit](Dotio-playing#hits-rings-and-cleared-waves).

```mermaid
flowchart LR
    D["Health<br/>at zero"] --> S["Slowing down:<br/>1 second"]
    S --> F["Standing still:<br/>0.3 seconds"]
    F --> E["The card,<br/>locked for 0.5 seconds"]
    E -->|"Space, Enter,<br/>click or tap"| N["New round"]
```

*Takeaway:* you see the hit land before you read about it, and a key you were still holding does not start a new round.

During that second you do nothing any more. You cannot walk, shoot or be hurt, and your shots still in the air earn nothing. The time you survived stopped at the hit.

With CALM MODE on, the world stands still at once. ROUND OVER shows for the short moment before the card, and then the card is simply there, without a fade.

## The card

The card shows:

- **what killed you**, an arrow, a kamikaze or [the hunter](Dotio-hunter), and from which side;
- **four figures**: how long you survived, your kills, the speed of your fastest shot, and the difficulty;
- **your health in the last five seconds**, with the [killcam](Dotio-killcam) beside it, which plays those same seconds again;
- **how this compares** with your record at this difficulty, or why the round does not count;
- **the seed** of the maze, in the SEED field beside the title, or under it where the card is too narrow.

The buttons stand in a row at the bottom. PLAY AGAIN starts a new round, with the smaller NEW to its right for [another maze](#the-same-maze-or-another). LAUNCHER goes back to the start menu, and WATCH and REPLAYS open the [replay](Dotio-replay).

On a narrow card, such as on an upright phone, the text on the buttons stays whole and the space around it shrinks. If they still do not fit, REPLAYS and WATCH get a row of their own above the others. When the window is also short, the buttons come first: the notes, or the health line with its killcam, make room for them.

The settings and the debug menu do not open over the card. The card has its own ways out, and two layers of buttons on top of each other would only confuse. A press on their buttons in the toolbar does nothing, so it does not start a round either.

[GIF](Launcher-overlays-gif) does work, although it is dimmed: it saves your last ten seconds, and the card stays. So does `?`: it explains the parts of the card. Until you [press it again](Shared-cards#who-gets-the-press), no key, click or tap leaves the card.

## The same maze, or another

PLAY AGAIN gives you the *same* maze, from its start. You know the first corridors now, and that is the point: you can do better. If the round was your best, [its ghost](Dotio-ghost) plays beside you. If you did exactly the same you would even get exactly the same round, because [one seed gives one run](Dotio-ticks).

For another maze press NEW, or empty the SEED field and press Enter: you get a random one. You can also type a seed in that field, for instance one a friend sent you, and press Enter. It is a whole number from 0 to 4294967295; when what you typed is not, a red line under the title says so. While you type, the space bar types a space and does not start a round.

A new round begins fresh. The difficulty stays, but anything you changed in the debug menu is gone, and time runs at full speed.

## Which rounds count

Only a clean round can become a record or be kept as a replay. A round counts when, from start to death:

- you were never invulnerable;
- the numbers of the difficulty were never changed;
- time ran at full speed, never slower and never step by step.

You may pause as often as you like. If a round does not count, the card says why, and nothing of it is saved.

For a replay there is one more condition: the debug menu stayed closed. From there you can put yourself somewhere else, and a replay could not repeat that.

## The record

Dotio keeps one record per difficulty. The longest time wins. With the same time, the most kills win, and if those are equal too, the old record stays.

If your round is a record the card says NEW RECORD. Otherwise it shows what you missed, for example `39 s short of 4:21`.

The rule is in [record.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/record.h). It knows no files and no clock, so a test can check it without either. The date is given to it, and saving in `dotio/record.json` is done elsewhere, by [record_file.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/presentation/record_file.h). If you ever change what is in a record, the old file has to be converted; a saved record must never silently disappear. [Saved data](Shared-saved-data-documents#documents) tells what happens to a file that is damaged or was written by a newer version.

## What the game does meanwhile

The rules and the screen each do their part. When your health is gone, the rules write down everything about the round in one `RoundEnd` ([round.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/round.h)): the cause, the side, the figures and the health of the last five seconds. The screen makes a card out of that ([end_screen.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/include/dotio/presentation/end_screen.h)).

The size of the window can change while the card is open, so `fit_end_screen()` fits it again in every frame: it chooses one row of buttons or two, and gives the SEED field its size as the [title control](https://github.com/SMB-M87/Kinetra/wiki/Engine-ui-end-screen#a-control-in-the-title-row) of Kinetra's end screen.

What comes after a death can be set, with `AfterDeath`. When a person plays it is `wait`: the round stays over until someone starts the next. The default is `restart`: the next round begins in the same step, without a card. Experiments and programs that play Dotio use that, since nobody is there to press a button.

The slowing down does not make the updates themselves slower. The game takes the same steps, only fewer of them per second, until there are none.
