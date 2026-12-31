# The v0.3.0 video

The film of version 0.3.0 is called *What I hide from you* and lasts 1:11. Kinetra, the voice behind the labs, shows six worlds and then what it keeps out of sight in them: the falls before a clean jump, the move it expects of you, the place it aims at, the detour of a robot. At the end it lets the worlds run by themselves, and one last skater falls. This page holds the script; [filming the v0.3.0 video](Tools-capture-releases-v0_3_0-filming) tells how it is made.

**Nobody has listened to the sound yet, and the user has not judged this cut.** An earlier cut of 1:31 was better than the films before it, the user said, but it did not grab, did not show what Kinetra can do, and felt unsteady. This cut answers that. The scene in Evo is still being filmed again.

## Table of contents

- [The script](#the-script)
- [The rules of the film](#the-rules-of-the-film)
- [What was dropped](#what-was-dropped)
- [What is still open](#what-is-still-open)
- [The first film](#the-first-film)

[A version's video](Tools-capture-video) · [Filming it](Tools-capture-releases-v0_3_0-filming) · [Its shorts](Tools-capture-shorts-v0_3_0) · [Versions and their videos](Releases) · [Documentation index](Home)

## The script

Times are minutes and seconds in the film. The words come from `timeline.py` in the folder `hidden` of [the version's film folder](https://github.com/SMB-M87/Kinetra-Lab/tree/main/tools/capture/releases/v0_3_0). Change them there, and this table with them.

| Time | Scene | Kinetra says | You see | What makes it true |
| --- | --- | --- | --- | --- |
| 0:00.0 | Into a mind | "Watch this." | Evo's whole land at night, with its fires. One move of the camera goes down into the brain of one creature | A test finds the camps in view, at least five fires, a camera that only comes nearer, and a brain at work |
| 0:05.1 | A clean jump | "Effortless." Then: "That... was take five." | A skater jumps and lands. The picture freezes and turns grey: TAKE 5 | Try 21 of [the riders' practice](Skatepark-riders-planning), filmed as it was rehearsed |
| 0:09.2 | The take before | "Oh, I liked four." | TAKE 4, from the same side: FELL | Try 20 of the same minute |
| 0:11.4 | What they hide | "In one minute, these four riders fell thirty-three times. You were never supposed to see this." | A wall fills with all the falls, and a counter runs to 33 | 33 falls in 246 tries by four riders. Filming stops at any other count. The game shows only rides that went well |
| 0:16.5 | Six worlds, and the title | "I'm Kinetra. I run these worlds. And I hide things from you." | Demo, Dotio, i4sim, Reversi, Skatepark and Evo, 0.7 seconds each. Then the title | Each is filmed in its own lab |
| 0:23.8 | Reversi | "Your turn. I already picked your next move." | THE PLAN: a card says that your next move is E2 | A real game against STRATEGIST, which expects E2 next |
| 0:26.9 | Reversi | "That wasn't on my list. So I took yours." | You play F3, and white takes E2 | The test finds that F3 is not in the expected line, that it is better than E2, and that white then plays E2 |
| 0:30.8 | Dotio | "You think I'm shooting at you. I'm not." | A player runs through a maze under fire | On HARD, all 18 shots in this stretch are aimed ahead of the player |
| 0:34.6 | Dotio | "I'm shooting where you'll be." | THE AIM: time slows, and yellow lines end in rings ahead of the player | 15 of the 18 meet the player. The film draws the lines and rings; the game does not show them |
| 0:38.3 | i4sim | "Twenty-nine robots. No accidents." | A factory floor, with 29 ROBOTS and 0 ACCIDENTS | The test counts 29 robots and finds that none touch |
| 0:40.9 | i4sim | "So I closed a machine. Sorry. I wanted to see what they'd do." | CLOSED, and THE DETOUR: a robot turns away, and its old route stays in red | Both robots that were on their way get another machine at once |
| 0:46.7 | Evo, **being filmed again** | "Down here I could change anything. I won't." | A camp at night. The hand opens over a creature and withdraws | Filming stops if the hand changed the world |
| 0:51.5 | Another jump | "So when something looks effortless... ask me what I cut." | Another skater in another place, and a clean landing | Filming stops if the rider does not land |
| 0:55.5 | Left alone | "Go on. Leave. We'll be fine." | The launcher, then Demo, i4sim, Dotio and Evo, almost two seconds each | A test sees all four worlds move. In Dotio [the tool plays along](#what-is-still-open) |
| 1:05.1 | The end card | | The title, and small below it: *Made by Kinetra and a Karen* | |
| 1:08.0 | One last fall | "Take six." | TAKE 6, STILL FILMING: FELL. Then black, until 1:11.3 | Try 59, one of the 33 falls |

**The scene in Evo grows to 20 to 25 seconds.** There the hand is to act instead of holding back. Its row changes with that, and every time below it moves.

## The rules of the film

- **Kinetra is always "I",** also where a game has an opponent or enemies. It is never "it" or "they". "We" is Kinetra and its worlds together.
- **Every line that states something is true,** and a test or the filming itself checks it. When a line turns out false, the line changes and not the game. Two lines [do not meet this yet](#what-is-still-open).
- **The picture is steady.** The edit adds no shake, a camera moves one way within a shot, and the only flash is a soft one on the freeze.
- **One piece of music for each act.** There are four: the opening, the worlds, the hand and the end. Each has its own beat, the cuts fall on it, and the pulse stops at most once.
- **The voice is Kokoro's `af_heart` at speed 1,** without tuning. Every line lies at least 12 dB above the other sound. [The record of the decision](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/decisions.md) tells how it was chosen.
- **A joke gets its silence.** Seven punch lines wait at least 0.6 seconds. The voice never rests longer than six seconds.
- **The credit is small and unspoken:** *Made by Kinetra and a Karen*, on the end card, long enough to read.

## What was dropped

| Dropped | Why |
| --- | --- |
| The story of one family in Evo, with short looks at the other labs (3:44) | The user turned it down |
| "Version 1" and "version 2" of the film, and a wall of thrown-away pictures | They are about making the film, which a first-time viewer has no reason to care about |
| Takes one to three, the rewind and the heap of six skaters | The first 24 seconds were one joke about one skater |
| The added shake, and all flashes but one | They made the film feel unsteady |
| "Forty robots" and "They're going where you'll be" | Both were false in the game. The lines now say what was counted |

## What is still open

- **The sound.** Its loudness is measured, but nobody has judged the voice, the music, the effects or the pauses by ear.
- **The user's verdict** on this cut as a whole.
- **Evo's scene,** as said above.
- **"We'll be fine" is not quite true in Dotio.** Its player does not run by itself: the capture tool steers it and has switched off dying.
- **"Take five" is a name, not a count.** The takes four, five and six are tries 20, 21 and 59 of the practice minute. No test counts how often this rider fell at this jump before.

## The first film

Another film of this version still exists in the tools. It is called *Can one creature become a people?*, lasts 5:50, and follows one family in Evo until all fifty-seven living descend from one creature. `film.sh`, and with it [the *Video* workflow](Tools-capture-video#in-the-workflow), still makes that one. Whether it goes is not decided yet.

Its words are in `script.py`, in the same folder. [Its shots and its figures](Tools-capture-releases-v0_3_0-filming-shots) have a page of their own, because [the shorts](Tools-capture-shorts-v0_3_0) use both.
