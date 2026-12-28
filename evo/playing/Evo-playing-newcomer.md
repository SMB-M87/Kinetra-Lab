# Sending a creature into Evo's open world

Your family laid out its first field, or died trying. Could it also hold out in a world that was never made for it, among families that were there first? This page tells how to send a creature into the open world, how to follow its line there and when it has lasted, and how to pass a creature on to someone else.

## Table of contents

- [From the end of a run](#from-the-end-of-a-run)
- [Following the line](#following-the-line)
- [Lasted or died out](#lasted-or-died-out)
- [A creature as a file](#a-creature-as-a-file)
- [What is not kept](#what-is-not-kept)
- [In the code](#in-the-code)

[Playing Evo](Evo-playing) · [Evo](Evo) · [Documentation index](Home)

## From the end of a run

```mermaid
flowchart LR
    Run["A run of one line ends"] -->|SEND YARA| World["The open world:<br/>eight walk in"]
    Lab["A grazer in LAB"] -->|KEEP| File["A small text file"]
    File -->|"LET ONE IN,<br/>or dropped on the window"| World
    World --> End["A card: it lasted,<br/>or it died out"]
    End -->|KEEP WATCHING| World
```

*Takeaway:* a creature gets in straight from its own run or as a file, and either way the world goes on after its line has been judged.

[The card at the end of a run](Evo-playing-end#what-next) has a button with your line's name, such as SEND YARA. It takes the living grazer with the most children. If the family died out, it takes the one that had the most children of all, so a lost run can send someone too.

You go straight to the open world: [the world of the release](Evo-schools-and-duels-world), in which four tribes already live. If you stored an open world of your own with `--save-world`, the newest one that the program can read is used instead. Eight exact copies walk in as a new tribe, because a single one nearly always dies at once.

If that world cannot take the line, for example because four have come before, the card gives the reason and your run stays as it was. [Who may come in](Evo-schools-and-duels-world#send-a-creature-of-your-own) lists the conditions.

## Following the line

The camera follows the first of the eight, and the line has a color of its own. **The name** stands over one creature: the one of the line that has been there longest. A creature lives for minutes and a line for perhaps half an hour, so when the bearer dies, the name passes to the next. Press the name to follow its bearer, also when you are zoomed out so far that the creature itself is a few dots.

**The panel** YARA'S LINE counts how many are alive and for how long the line has been here. With more than one line it is called LINES FROM ELSEWHERE and has a row for each. Press a row to go to that line's bearer from anywhere. The panel takes the first free spot around the map and the other panels. On a phone it stays away while a sheet or LAB's panel needs the room.

## Lasted or died out

A line has *lasted* when some of it still live after thirty simulated minutes. Nobody helps it: when it dies out, nobody of it walks in again. Expect to lose. Of twenty lines from untouched runs, none lasted in the release's world, and the longest held out for twenty minutes.

A card tells the outcome, YARA'S LINE LASTED or YARA'S LINE DIED OUT, with its time, its generations and the most alive at once. It comes once for each line, at whichever happens first, and only if you were there to see it. The world stands still under it. KEEP WATCHING, Space, Enter or a press beside the buttons goes on; LAUNCHER leaves.

In [LAB](Evo-playing#two-views-play-and-lab) the world does not stop, so the card waits until you return to PLAY. It then shows the line as it is at that moment. If a line that lasted has died out in the meantime, the card says so.

## A creature as a file

**KEEP** stands in the panel of a grazer in LAB. It saves that creature as a line of text, its name and its [code](Evo-schools-and-duels#codes-duels-and-tournaments), in a file such as `evo-yara.txt`. In the browser it is a download. You can give the file to anyone. A hunter has no KEEP, because the open world would refuse it.

**LET ONE IN** is in the settings of an open world. It asks for such a file; dropping one on the window does the same. The creature walks into the world as it is at that moment, beside the lines already there. A short note says so when a file is refused, and why. A run of one line takes no files.

You can start with a file and no run of your own: OPEN WORLD, the launcher's fifth card for Evo, always opens the release's world.

Nothing goes over a network. The program only reads and writes files that you handle yourself.

## What is not kept

The window reads the open world and never saves it, so your line lives as long as the window is open. To keep a world with your line in it, use `--send` with `--save-world` [on the command line](Evo-schools-and-duels-world#send-a-creature-of-your-own).

RESTART goes back to the moment the open world was opened. A line that came with SEND is in it again; one that came later as a file is not.

## In the code

The three parts know little of each other, so each can be replaced:

| Part | Where |
| --- | --- |
| Who leaves, which world it goes to, and the way in | [destination.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/destination.h) |
| The name, the panel and the line's card | [newcomer_view.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/presentation/newcomer_view.h) |
| KEEP, LET ONE IN and dropped files | [creature_files.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/presentation/creature_files.h) |

- **Every way in takes the same text.** `leaving_text()` and `kept_creature()` make it. `walk_in()` replaces the running world by the open one with the line in it; `let_in()` adds the line to the world that is running. A new button only needs to call one of them.
- **A refusal changes nothing.** Both return the reason as text, which is empty when the line is in.
- **A store never stops SEND.** A stored world that cannot be read is passed over and left alone, and without a usable one the release's world opens.
- **The world alone decides who carries the name:** the living member with the lowest number. So a stored world needs no extra data for it.
