# Reversi cards

The explain cards of everything Reversi draws, as `card` blocks: Kinetra's [make_cards.py](https://github.com/SMB-M87/Kinetra/wiki/Tools#make_cardspy) compiles them into [cards.h](../src/cards.h) ([how](https://github.com/SMB-M87/Kinetra-Lab/wiki/Labs#explain-cards)).

## Table of contents

- [The board](#the-board)
- [The panel](#the-panel)
- [Inside the opponent](#inside-the-opponent)
- [Your games](#your-games)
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

```card id=reversi.board.corner
title: Why a corner matters
what: A disc in a corner can never turn over: no line runs past it to enclose it.
why: It also makes the discs beside it safe, so a corner is worth more than many discs.
try: Do not play next to an empty corner: that often gives it to the other side.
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

```card id=reversi.hud.take_back
title: Take back
what: Takes your last move back, with everything played after it; U does the same.
why: You learn by trying another move; the same move gets the same answer. The count is kept.
try: Lose a corner, take the move back and find one that keeps it.
```

```card id=reversi.hud.hint
title: Hint
what: Asks SOLVER, the strongest opponent, for your best move and marks that square; H does the same.
why: It searches your moves the way it searches its own, so late in the game it may need a while.
try: Choose your own move first, then ask; the panel shows what the hint is based on.
```

```card id=reversi.hud.look_inside
title: Look inside
what: Goes from the opponent's last move to your moves, and then closes the view; V does the same.
why: Looking changes no move; on a small phone the other buttons return when you close the view.
try: Open it after each move of the opponent, and see which move it nearly played.
```

## Inside the opponent

```card id=reversi.insight.choice
title: What it chose
what: The move the opponent chose, or would choose for you, and the value it found for it.
why: Plus is good for you and minus for the opponent, in every number of this view.
try: Compare the value with those on the other squares: was it a close call?
```

```card id=reversi.insight.value
title: Minimax: the value of a move
what: How good the game is for you after this move, if both sides then play their best.
why: You pick the highest value and the opponent the lowest: that is the minimax search.
try: Look for a square that turns many discs over and still has a low value.
```

```card id=reversi.insight.line
title: The expected line
what: The moves it expects, numbered in turn: its best move, your best answer, and so on.
why: The value of the move is the value of the board at the end of this line.
try: Play another move than the line expects and see how the value changes.
```

```card id=reversi.insight.depth
title: Depth
what: How many moves ahead it looked, its own and yours counted together.
why: One move deeper takes several times as many positions, but shows traps one move earlier.
try: Compare MINIMAX 2 with STRATEGIST, which looks six moves ahead.
```

```card id=reversi.insight.endgame
title: Depth, and the endgame solver
what: How many moves ahead it looked: SOLVER looks deeper as long as its positions last.
why: From twelve empty squares on it goes straight to the end instead, and nearly always gets there.
try: Ask for a hint with ten empty squares left: the value is then the exact result.
```

```card id=reversi.insight.positions
title: Positions, and move ordering
what: How many boards it looked at before it chose.
why: It tries the moves that look best first: a good first move lets it skip more of the others.
try: Compare the count with CUT OFF: those are the branches that the order saved.
```

```card id=reversi.insight.cut_off
title: Alpha-beta pruning
what: How many branches it skipped, because they could not change its choice.
why: If one answer already makes a move worse than another, its other answers no longer matter.
try: Look at MINIMAX 2: it skips nothing, and finds the same values as it would with pruning.
```

```card id=reversi.insight.seen_before
title: The transposition table
what: How often it met a board it had already searched, and took the value from memory.
why: The same moves in another order lead to the same board, so one search is enough.
try: Watch it grow with the depth: GREEDY and MINIMAX 2 have no such memory.
```

```card id=reversi.insight.evaluation
title: Evaluation
what: The parts add up to the value: a judgement of the board where the search stops.
why: A search seldom reaches the end of the game, so it must guess who stands better.
try: Early in the game, see that STRATEGIST gives the number of discs no weight.
```

```card id=reversi.insight.mobility
title: Mobility
what: How many moves you have, compared with your opponent.
why: Whoever runs out of good moves must play a bad one, such as next to an empty corner.
try: Choose a move that leaves your opponent few rings to choose from.
```

```card id=reversi.insight.stability
title: Stability
what: Discs that can never turn over again, yours compared with the opponent's.
why: They count at the end whatever happens; most grow from a corner along the edge.
try: Take a corner, then fill the edge beside it, and watch this bar.
```

```card id=reversi.insight.parity
title: Parity
what: Who is expected to place the last disc.
why: Nobody can turn the last disc back, so to move last is a small lead; it counts late only.
try: Look at it with fewer than sixteen squares left.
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
why: The line under the list then counts your games against that opponent.
try: Compare your games against the lowest and the highest one you have played.
```

```card id=reversi.games.list
title: Your games
what: Each game with its result, your discs first, the opponent, your color and the final board.
why: The newest 200 games are kept; "undone" counts the moves you took back in one.
try: Press a game, or walk the list with the up and down keys.
```

```card id=reversi.games.board
title: The board of this move
what: The game you picked, after the move with the dot; a frame marks a better square.
why: A saved game is its moves, so every board is played again from the start.
try: Go back to the last corner that was taken.
```

```card id=reversi.games.about
title: The move, and what SOLVER thinks of it
what: Which move you see, who made it, and how many discs a better move would have been worth.
why: The last twelve squares are searched to the end; before that, "about" marks an estimate.
try: Wait until SOLVER has looked at every move: then your costliest one is marked.
```

```card id=reversi.games.judgement
title: Your costliest move
what: The move of yours that gave away the most discs; press here, or M, to go to it.
why: In a lost game this is where it slipped away; "about" marks an estimate, not a proof.
try: Look at the better square SOLVER names, and find what your move gave away.
```

```card id=reversi.games.chart
title: Discs after each move
what: Both sides' discs after each move; a bar is what a move cost, yours down, the other's up.
why: The lead jumps until the end, the bars say more; the marked line is your costliest move.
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

```card id=reversi.settings.gif_button
title: GIF
what: Saves the last ten seconds on screen as a GIF; F9 does the same.
why: The lab keeps those frames while you play, so you press after a good move.
try: Press it and read in the note where the file is.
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
