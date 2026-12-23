# Changing Evo's rules while it runs

What happens to a family when food becomes scarce? You can wait for a drought, or you can make one that lasts. LAB has a panel with four rules of the world: how fast food grows, how much children differ from their parents, how many hunters a night brings, and how fast time runs. You change a rule and watch what it does to this very world. This page tells how, and what the program promises about it.

## Table of contents

- [An example](#an-example)
- [The four rules](#the-four-rules)
- [The panel](#the-panel)
- [What a change does](#what-a-change-does)
- [What is kept](#what-is-kept)
- [Why it works this way](#why-it-works-this-way)
- [In the code](#in-the-code)

[Playing Evo](Evo-playing) · [Evo](Evo) · [Documentation index](Home)

## An example

Start ONE LINE and press LAB. In the panel WORLD RULES, FOOD GROWS says `2 A SECOND`. Drag it to `5 A SECOND`. The meadow turns greener, more creatures find a second meal, and the family grows. Now drag it down to `0.4 A SECOND`. The meadow is soon empty, and only those who find the little that grows live on. Press RESET, and the rules are what they were when the world began.

## The four rules

| Rule | From | To | It counts |
| --- | --- | --- | --- |
| FOOD GROWS | nothing | 2.5 times the world's own growth | From the next tick |
| MUTATION | 0% | 25%, the chance that a child changes a weight of its brain | For the next child |
| HUNTERS AT NIGHT | 0, or AUTO | 8 | From the next nightfall |
| SPEED | x1/8 | x8 | At once |

- **Food** is a share of what the world has by itself. In a world with [plants under a star](Evo-bodies-and-ecology-plants) it scales how fast wild plants grow, and is shown as a percentage. A drought still takes its part of what is left.
- **Mutation** works together with the factor a line may [inherit](Evo-bodies-and-ecology#how-fast-a-line-changes), which multiplies it.
- **AUTO** lets the world draw the pack by the size of the crowd, [as it always did](Evo-habitats-night#night-and-day). A pack that is already there stays until dawn. In a world without nights this slider is dim.
- **Speed** changes when you see a moment, not what happens in it. The V key and the time controls take over from a speed above x1.

## The panel

The button RULES stands beside STATS in LAB; PLAY does not have it. On a computer the panel is open from the start, at the top left, and in the open world beside or under the map. On a phone it is a sheet from the bottom, and opening it is up to you.

The small mark on each track is the value the world began with. Drag a knob, press the track to jump there, or turn the wheel over a slider for one step at a time. With two fingers you can move two sliders. On a keyboard R picks the next slider and Q and E move it. RESET is dim while nothing has changed.

The rules, the statistics and the panel of a creature sometimes want the same place. Then the one you ask for last wins: RULES closes what is in its way, and opening the statistics or choosing a creature hides the rules.

A finger or mouse that holds a slider does nothing else. It cannot move the camera, choose a creature or use your hand by accident.

## What a change does

A change touches the rule and nothing else. No random number is drawn for it, so a rule that you move and put back before it counts leaves the run exactly as it was. The brains, the food on the ground and the creatures stay.

RESTART begins again *with* the rules you changed, so you can see the same rules on another family. RESET puts the world's own back.

## What is kept

A changed rule belongs to the state of the world. A [stored world](Evo-reference-files#versions) and a snapshot hold it, the fingerprint of the world depends on it, and an [observed run](Evo-reference-observed#one-line-per-camp-and-event) gets a line for each change. A world whose rules never changed is stored exactly as before.

The speed is not part of the world, so none of these know it. A [recorded run](Evo-reference-control) does keep it, because it decides how many ticks go into a frame.

In a window every change is written to the [run log](Shared-diagnostics-log) as `evo.command`, in the same words a program would use, such as `rule food 2.5`. So you can type what somebody did by hand into a [controlled run](Evo-reference-control).

## Why it works this way

- **The rule lives in the world, beside the settings it began with.** Otherwise a stored world would go on under other rules than it had, and a replay would go another way.
- **Hunters change at nightfall only.** No creature should vanish because someone moved a slider.
- **Food is a share and not an amount.** So one rule serves both the meadow, where pieces appear, and the closed ecology, where plants grow.
- **The panel is open at once on a computer, but not on a phone.** There a sheet would cover the world unasked.

Some choices still wait for people who have played with them ([what is still open](Evo-open#the-window-films-and-files)).

## In the code

[rules.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/rules.h) names the rules (`LiveRule`), their ranges, their steps and their words. `World::rules()` holds the three that shape the world and `World::set_rules()` changes them. A value outside its range is refused with a `std::invalid_argument` that says why, and the world keeps what it had. `own_rules()` gives what a world began with, which may be more than the slider offers: `--night-pack` goes up to 64.

A window or a command goes through `Application::change_rule()` and `reset_rules()` ([application.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/application.h)), which also keep the speed. After each change that took effect they call `executed` with the command. The panel is in [rule_panel.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/presentation/rule_panel.h). Its `RuleGrips` takes a held finger or mouse out of the input before anything else reads it, and that order must stay.

To add a rule of this kind, see [Changing Evo](Evo-changing#a-rule-you-can-change-while-it-runs).
