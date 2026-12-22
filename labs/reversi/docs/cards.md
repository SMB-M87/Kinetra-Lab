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
what: A ring marks every square where your disc encloses a disc of the other color.
why: A move that turns nothing over is not allowed, so only these squares take your disc.
try: Point at a ring, which grows, then click or tap to place your disc there.
```

```card id=reversi.board.disc
title: Disc
what: A disc shows the color of the side that has it now.
why: Every line that encloses it turns it over; in a corner none can, so there it stays yours.
try: Watch a line turn over from the new disc outward; calm mode rings those discs instead.
```

```card id=reversi.board.newest_disc
title: The newest disc
what: The dot and the glow mark the disc that was placed last.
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
why: A game you leave this way does not count; a finished or given-up one does.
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
try: Beat the lowest one without a mark; OPPONENTS is in the settings panel.
```

```card id=reversi.hud.end_screen
title: End screen
what: Whether you won, lost or drew, the final count, and your games against this opponent.
why: A game ends when neither side can move, or when you give up.
try: Wait half a second, then press Space or Enter, click or tap for a rematch.
```

```card id=reversi.hud.end_chart
title: Discs after each move
what: Your discs and the opponent's after each move, from the first to the last.
why: The count jumps until the last moves: having few discs early on is often good.
try: Press YOUR GAMES and step to the move where the lines cross.
```

```card id=reversi.hud.games
title: Your games
what: Opens the games you finished, to look at and to replay; G does the same.
why: The game you are in waits and goes on when you come back.
try: Finish a game, then step through it from its last move back.
```

```card id=reversi.hud.help
title: Help
what: Turns explain mode on: point at anything and its card appears.
why: The game waits for you while you read: no disc is placed in explain mode.
try: Press ? again to play on.
```

## Your games

```card id=reversi.games.leave
title: To the game
what: Goes back to the board as you left it; G or Escape does the same.
why: The game stood still while you looked.
try: Come back before the opponent has moved.
```

```card id=reversi.games.filter
title: Which opponent
what: Shows the games against one opponent; each press goes to the next you have played.
why: The line under the board, or beside it, then counts your games against that opponent.
try: Compare your games against the lowest and the highest one you have played.
```

```card id=reversi.games.list
title: Your games
what: Each game with its result, your discs first, the opponent, your color and the final board.
why: The newest 200 games are kept, each as its list of moves; the ladder counts them all.
try: Press a game, or walk the list with the up and down keys.
```

```card id=reversi.games.board
title: The board of this move
what: The game you picked, after the move named beside it; the dot marks the newest disc.
why: A saved game is its moves, so every board is played again from the start.
try: Go back to the last corner that was taken.
```

```card id=reversi.games.about
title: Move and totals
what: Which move you see and who made it, and all your games won, drawn and lost.
why: The totals come from the ladder, so they also count games that are no longer kept.
try: Choose an opponent above the list to see the totals against it.
```

```card id=reversi.games.chart
title: Discs after each move
what: Your discs and the opponent's after each move; the upright line is the move on the board.
why: Both lines jump until the end, so the lead halfway says little about who wins.
try: Drag along the chart to run through the game.
```

```card id=reversi.games.steps
title: Step through the game
what: START and END jump; < and > go one move back or on, as the left and right keys do.
why: Move by move you see which discs each one turns.
try: Press END, then < until the result is no longer clear.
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
what: Shows every lab without flashes, screen shake or quick fades; discs change at once.
why: Flashes and fast motion can cause discomfort or seizures; the game plays the same either way.
try: Turn it on, then open another lab: it stays on for the run.
```

```card id=reversi.settings.sound
title: Sound
what: Plays short sound effects, at a low volume.
why: You hear a disc placed, each step of a line that turns, a pass and how the game ends.
try: Turn it off, then open another lab: it stays off for the run.
```

```card id=reversi.settings.volume
title: Volume
what: Sets how loud every sound plays, from 0 (silent) to 1; it starts at 0.3.
why: Softer sounds, the same game.
try: Drag it to 0: everything is silent while SOUND stays on.
```

```card id=reversi.settings.data_folder
title: Data folder
what: Names the folder where the launcher keeps your settings, results and scene files.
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
