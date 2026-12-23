# Leaving a lab

You are in a lab and want to go somewhere else: another scene, another lab, or out. This page lists every button and key that leads out of a lab and where it brings you, and tells what a lab has to do for it. The short version is that the way out goes through the settings, and Escape does not close a window by surprise.

## Table of contents

- [Every way out](#every-way-out)
- [Why Escape does not leave](#why-escape-does-not-leave)
- [How a lab asks to leave](#how-a-lab-asks-to-leave)
- [Title and status](#title-and-status)

[Panels in every lab](Launcher-overlays) · [Bundled launcher](Launcher) · [Documentation index](Home)

## Every way out

| You press | In the launcher you come to |
| --- | --- |
| SCENARIOS in Demo's settings | Demo's page of scenes |
| DIFFICULTY in Dotio's settings | Dotio's four difficulties |
| BLUEPRINTS in i4sim's settings | i4sim's own screen of floors |
| EDITOR in the settings of a run you started from i4sim's editor | [The editor](I4sim-editor#run-look-change-again), with the same floor |
| HABITATS in Evo's settings | Evo's four places to start |
| LAUNCHER on [the card at the end](Evo-playing-end#what-next) of a run in Evo | The start menu |
| OPPONENTS in Reversi's settings | Reversi's opponents |
| LAUNCHER in Skatepark's settings | The labs' cards, after a question when [a park is not saved](Skatepark-parks#changes-you-did-not-save) |
| LAUNCHER on i4sim's screen, or Escape or M there | The labs' cards |
| LAUNCHER on the card at the end of a Dotio round, or Escape there | The labs' cards |
| LAUNCHER or M on a page of choices | The labs' cards |
| EXIT in any settings or on i4sim's screen, or Escape in Evo | Out of the program |
| The window's close button | Out of the program |

Back on a page of choices, the one you were playing is selected, so Enter starts it again.

A lab started by its own program behaves the same. The page with the labs' cards then has only that one.

In the browser nothing can end the program, so everything that says "out of the program" brings you to the labs' cards instead.

## Why Escape does not leave

In many programs Escape closes the window. Here it would cost you a run you may have watched for an hour, because a lab you leave is gone. So the launcher switches that off, and also the key that would bring you to its menu (`launcher::launcher_bindings()`). Each lab's session is asked whether Escape may close it, and the shared answer is no.

What Escape does is the lab's own business. i4sim uses it on its screen of floors and Dotio on the card at the end of a round. Evo is the one lab that answers yes, unless you are typing a creature's name: then the first Escape only cancels the name.

## How a lab asks to leave

A session cannot stop itself. After each frame the launcher asks it for a *request*, and it answers with one of four:

```mermaid
flowchart LR
    Ask["After each frame:<br/>do you want anything?"] -->|nothing| Go["Draw, go on"]
    Ask -->|configurations| Page["The lab's page of choices"]
    Ask -->|menu| Menu["The labs' cards"]
    Ask -->|exit| Out["End, or the menu<br/>in the browser"]
```

*Takeaway:* the lab says what it wants, the launcher decides how that is done.

Most labs simply pass on the answer of their settings panel. A lab with a screen of its own answers for that screen, as i4sim does. It handles its BLUEPRINTS button itself, since its page of floors is inside the lab.

Because the loop does the work, a lab never has to know whether it runs in the launcher, on its own or in a browser.

Calm mode follows you out as well. The launcher reads the same switch as the labs, so if you turned it on inside a lab, the menu and the fade towards it are calm from the next frame on.

## Title and status

The title of the window is the name of the lab, or "Launcher" in the menu. It says nothing about the run, such as whether it is paused: that is drawn in the window, where you are looking.

For tests and tools a session also describes itself in one line, `Session::status()`: paused or not, the counters, the loaded floor. A graphics test reads that line instead of guessing from pixels.
