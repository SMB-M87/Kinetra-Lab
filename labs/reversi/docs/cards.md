# Reversi cards

The explain cards of everything Reversi draws, as `card` blocks: Kinetra's [make_cards.py](https://github.com/SMB-M87/Kinetra/wiki/Tools#make_cardspy) compiles them into [cards.h](../src/cards.h) ([how](https://github.com/SMB-M87/Kinetra-Lab/wiki/Labs#explain-cards)).

## Table of contents

- [The board](#the-board)
- [The panel](#the-panel)
- [The settings panel](#the-settings-panel)

[Parent guide](https://github.com/SMB-M87/Kinetra-Lab/wiki/Labs) · [Documentation index](https://github.com/SMB-M87/Kinetra-Lab/wiki/Home)

## The board

```card id=reversi.board.squares
title: The board
what: Eight by eight squares; Black and White take turns to place one disc.
why: A disc must enclose a straight line of the other color, and turns that line over.
try: Count the discs you would turn over before you choose a square.
```

```card id=reversi.board.legal_move
title: A move you can make
what: A ring marks every square where your disc encloses at least one disc of the other color.
why: A move that turns nothing over is not allowed, so only these squares take your disc.
try: Click or tap a ring to place your disc there.
```

```card id=reversi.board.disc
title: Disc
what: A disc shows the color of the side that has it now.
why: It stays on its square for the whole game, but every line that encloses it turns it over.
try: Take a corner: no line can enclose a disc there, so it is yours for good.
```

```card id=reversi.board.newest_disc
title: The newest disc
what: The dot marks the disc that was placed last.
why: The discs it turned over changed color with it, so start here to see what a move did.
try: Look from the dot along each line to find the discs it turned over.
```

## The panel

```card id=reversi.hud.score
title: Score
what: The discs each side has now; the lit one is to move.
why: Whoever has the most discs when neither side can move wins; halfway the count says little.
try: Play a game with few discs for long, and see how many the last moves turn over.
```

```card id=reversi.hud.turn
title: Whose turn
what: Says who is to move, a pass, and the result at the end.
why: A side without a move passes by itself; when neither side has one, the game is over.
try: Leave your opponent without a move and you play twice in a row.
```

```card id=reversi.hud.new_game
title: New game
what: Clears the board and starts the next game; R does the same.
why: Only a finished or given-up game counts, so a game you leave this way is not on the ladder.
try: After the end the button says REMATCH: the same opponent and color again.
```

```card id=reversi.hud.swap_color
title: Play the other color
what: Starts a new game in the other color; the next games keep it.
why: Black places the first disc, so with White you answer from the start.
try: Beat an opponent with both colors.
```

```card id=reversi.hud.give_up
title: Give up
what: Ends the game you are in; it counts as lost.
why: You need not play a lost game to its end, but the ladder remembers it.
try: Look for a move that takes a corner before you do.
```

```card id=reversi.hud.ladder
title: The ladder
what: The six opponents, the strongest on top, with your games won, drawn and lost.
why: Each knows one idea more than the one below; a filled mark is one you have beaten.
try: Beat the lowest one without a mark, then climb: OPPONENTS is in the settings panel.
```

```card id=reversi.hud.help
title: Help
what: Turns explain mode on: point at anything and its card appears.
why: The game waits for you while you read: no disc is placed in explain mode.
try: Press ? again to play on.
```

## The settings panel

```card id=reversi.settings.panel
title: Settings panel
what: The panel of settings, help and the way out.
why: The game waits while it is open.
try: Open the help row to read the controls.
```

```card id=reversi.settings.settings_button
title: Settings
what: Opens the settings panel; Ctrl does the same.
why: Sound, calm mode and the way back to the launcher are in it.
try: Open it and turn the sound off.
```

```card id=reversi.settings.calm_mode
title: Calm mode
what: Shows every lab without flashes, screen shake or quick fades.
why: Flashes and fast motion can cause discomfort or seizures; the game plays the same either way.
try: Turn it on, then open another lab: it stays on for the run.
```

```card id=reversi.settings.sound
title: Sound
what: Plays short sound effects, at a low volume.
why: A click sounds when a button or a square takes your press; the game is the same either way.
try: Turn it off, then open another lab: it stays off for the run.
```

```card id=reversi.settings.volume
title: Volume
what: Sets how loud every sound plays, from 0 (silent) to 1; it starts at 0.3.
why: Softer clicks, the same game.
try: Drag it to 0: everything is silent while SOUND stays on.
```

```card id=reversi.settings.data_folder
title: Data folder
what: Names the folder where the launcher keeps your settings, records, Reversi's ladder and scene files.
why: They are plain files: copy the folder to the same place on another computer to take them along.
try: Press it to read how to move or forget them.
```

```card id=reversi.settings.export
title: Export
what: Downloads everything this browser keeps for Kinetra-Lab as one file.
why: A browser keeps its data for itself; a file carries it to another browser or computer.
try: Export, then choose IMPORT in another browser.
```

```card id=reversi.settings.import
title: Import
what: Takes a file of EXPORT, or a scene file of Demo, from your computer.
why: It replaces what this browser keeps under the same names, then the page starts again.
try: Import the file you exported elsewhere.
```

```card id=reversi.settings.this_browser
title: This browser
what: Says whether this browser keeps your data or may clear it, and how much there is.
why: A browser may clear a page's data to make room, a phone's soonest, unless it agreed to keep it.
try: Press it to read what this browser answered, then EXPORT a copy.
```

```card id=reversi.settings.controls
title: Controls
what: The clicks and keys of the game.
why: A tap does what a click does, so every control works on a phone.
try: Open it and read the lines.
```

```card id=reversi.settings.opponents
title: Opponents
what: Back to the launcher's page of opponents.
why: The opponent holds for a whole game, so you choose it before you start.
try: Read an opponent's card to see how it chooses its moves.
```

```card id=reversi.settings.resume
title: Resume
what: Closes the panel; the game goes on.
why: The board is as you left it.
try: Close the panel with Ctrl instead.
```

```card id=reversi.settings.exit
title: Exit
what: Closes the program.
why: The game you are in is not kept.
try: Finish your game first.
```
