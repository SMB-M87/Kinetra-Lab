# Explain cards: how a lab explains itself

Every lab can explain itself. You press the question mark beside the settings button, rest the pointer on something, and a card says what it is, why it does what it does and what you could try. This page tells how that feels to a player, how to write a card, and which rules the code behind it keeps.

## Table of contents

- [What a player sees](#what-a-player-sees)
- [Writing a card](#writing-a-card)
- [Naming rows and settings](#naming-rows-and-settings)
- [Cards that show live values](#cards-that-show-live-values)
- [Who gets the press](#who-gets-the-press)
- [What a session has to do](#what-a-session-has-to-do)

[Labs](Labs) · [Documentation index](Home)

## What a player sees

Pressing `?` turns explain mode on. The screen says so without words: a thin border in the lab's accent color around the window, and a small `?` beside the pointer. Rest the pointer on a wall, an enemy, a button or a number in the statistics for a moment and its card appears. Press `?` again and all of it is gone.

One rule stands above the rest: **the lab shows nothing the player did not ask for**. No dialog at the start, no tour, no strip of tips. A new idea for helping the player becomes a card behind `?`, never something that pops up.

Two situations need care:

- **The settings panel.** While it is open, `?` hides with the rest of the toolbar. Explain mode that was already on stays on, so you can still have the panel's own rows explained.
- **A phone.** The card takes the nearest free spot beside the stick or button it explains, not on top of it. With a keyboard and mouse there are no such controls, and the card stands where it always does.

## Writing a card

The text of a card lives in the lab's Markdown, so documentation and program cannot drift apart. This is one of Dotio's:

````text
```card id=dotio.settings.settings_button
title: Settings
what: Opens the settings panel; Ctrl does the same.
why: The panel takes the whole screen, so the game pauses behind it.
try: Open it, turn STATISTICS on and close it again.
```
````

The id is always the lab, a kind and a name. Kinetra's [make_cards.py](https://github.com/SMB-M87/Kinetra/wiki/Tools) turns all blocks of a lab into its `src/cards.h`, which is compiled in. After you change a card, make that file again from the root of the repository:

```sh
python3 external/Kinetra/tools/make_cards.py --root . --out labs/<lab>/src/cards.h \
    --namespace <lab> --function <lab>_cards <page with the card blocks>
```

Forget it and CI's step "Explain cards are current" fails.

Write about what stays true. A card cannot say "this enemy is afraid because its fear is 7", since the text is fixed. It names the row of the inspector where the deciding value stands. The inspector shows what the simulation really used in the last tick, so the explanation is still right when the numbers change.

## Naming rows and settings

Rows of the debug menu and of the settings panel find their card by their own label, the same way in every lab, so nobody has to link them by hand. A setting called CALM MODE gets the card `<lab>.settings.calm_mode` (`with_cards`). In the debug menu a lab gives a group of rows a prefix, and `name_cards` puts the label behind it: with `demo.menu`, the row MAX SPEED gets the card `demo.menu.max_speed`. The label is written in small letters, and whatever stands between its letters and digits becomes one underscore.

Sometimes the label and the card have different names. Evo's row FIRE LIGHT is explained by `evo.overlay.light`. Such a row names its card itself (`card`), before `name_cards` runs, and keeps it. So does a heading whose card has another prefix than the rows below it.

A lab therefore cannot quietly gain a row without an explanation: one test asks the session for everything it explains (`Session::explained()`) and for all its cards (`cards()`), and fails when something lacks one.

## Cards that show live values

Some things deserve more than a fixed text. Point at a creature or a camp in Evo and the card tells how *that one* is doing. For this the session gives the guide a *live card* each frame: the card of whatever lies under the pointer in the world, with its values of the moment (`Guide::LiveCard`).

## Who gets the press

A press on `?` must not also shoot an arrow or select a mover behind it. The guide therefore decides first which input is left for the world (`Guide::world_input`).

With a mouse that is easy: a press on the button belongs to the guide. A finger is harder. On a phone the button is 18 by 18 and a fingertip covers far more, so it answers within 44 by 44 around it and gives way to SETTINGS and DEBUG beside it. The button does not look larger; only its target is.

The guide judges a finger where a tap would count: at the finger while it has hardly moved, otherwise where it went down. A drag that merely crosses the top bar stays the world's. Both the target and the distance that still counts as a tap grow with the density of the screen, so toolbar and guide agree about the same tap.

The card at the end of a round or run is a special case, because a press anywhere beside its buttons counts as its main button. A player who presses `?` there wants to read, not to start the next round. So a press on one of the toolbar's buttons never counts for that card, and while explain mode is on no key or press takes any of its buttons. Press `?` again first.

## What a session has to do

The guide is one object per session (`Guide` in [guide.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/guide.h)). The order in which you call it matters:

1. **Tell it what to stay clear of.** Call `guide_.keep_clear(controls_.areas(guide_.theme()))` right before `Guide::frame`. The areas are empty while no touch controls show.
2. **Call `Guide::frame` when time advances.** Presses act here.
3. **Call it again when drawing, with `shown_input()`.** That is the same input with every press taken out: the mouse's presses cleared, lifted fingers dropped and the rest no longer new. Without this the finger that switches explain mode on would tap the button a second time in the same frame and switch it straight off.
4. **Name the toolbar to an end screen.** Pass `SettingsOverlay::toolbar_targets` as the last argument of [`ui::end_screen`](https://github.com/SMB-M87/Kinetra/wiki/Engine-ui-end-screen#who-gets-the-click), with only the buttons you draw: the place of a hidden DEBUG belongs to the end screen. Take none of its actions while `Guide::explaining()` is true.

Beside the cards, the guide holds what a lab should remember for the length of a run: calm mode, sound, the place where data is saved and the [view](Shared-views) (`GuideMemory`). The launcher hands every lab a memory that shares the first three, which is why a switch you set in one lab holds in the next. The view is each lab's own. It also writes the changed settings to disk ([saved settings](Shared-saved-data-settings)).

`Session::explaining()` tells a test whether explain mode is on, and `Guide::shown()` which card was shown last.
