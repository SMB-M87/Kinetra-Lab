# Writing a short

A short is one script: what to film, what the voice says over it, and where each claim can be checked. The film, the voice and the captions are made from that script, and nothing is rendered until every claim holds. This page explains the parts of such a script and how to add one. How the lines themselves should sound is in [writing a script for the ear](Tools-capture-script); read that first.

## Table of contents

- [From script to film](#from-script-to-film)
- [The parts of a script](#the-parts-of-a-script)
- [Keeping voice and picture together](#keeping-voice-and-picture-together)
- [Every claim is checked](#every-claim-is-checked)
- [Two runs side by side](#two-runs-side-by-side)
- [Filming Evo](#filming-evo)
- [Change it](#change-it)
- [Open points](#open-points)

[Shorts](Tools-capture-shorts) · [Documentation index](Home)

## From script to film

```mermaid
flowchart LR
    Script["the script: shots,<br/>lines, claims"] --> Shoot["film the shots"]
    Script --> Voice["speak the lines"]
    Shoot --> Cut["check, then edit"]
    Voice --> Cut
    Music["compose the music"] --> Cut
    Cut --> File["video and cover"]
```

*Takeaway:* you write one file; the rest follows from it.

Each short is `shortNN.py` in its version's folder, for instance `v0_2_0/short01.py`. Beside them lies `catalog.py`, with each short's title, the texts to post with it, and the posting schedule. [film.sh](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/shorts/film.sh) does the work: `shoot.py` films, `voice.py` speaks and `cut.py` edits. Much of it is shared with [the v0.2.0 video](Tools-capture-releases-v0_2_0).

## The parts of a script

- **`HOOK`** is the first sentence. It is said and shown over the most surprising picture, within the first two seconds, because that is when people swipe on.
- **`SHOTS`** are scenes filmed in Evo; **`CAPTURES`** are scenes of the other labs, made by the [capture tool](Tools-capture) and cropped.
- **`SCENES`** put lines of text over a shot. A number between two lines is a pause of that many seconds.
- **`CLAIMS`** name for every fact where it is written or measured.
- **`check`** is code of the short itself that looks whether the film shows what the voice says.
- **`OVERLAYS`** and **`CARDS`** are what only this short draws. What several shorts use is in `cut.py`.

## Keeping voice and picture together

A scene lasts as long as its lines. The spoken text sets the pace and the film follows, never the other way around.

Sometimes a moment in the film must meet a word. A `cue` holds back a scene's first line until a certain picture, so that "and there is the fire" comes when the fire is lit. `start` says where in the shot a scene begins: at a picture you name, where the scene before stopped (`"on"`), or so that the last scene ends on the picture just before the first (`"loop"`). Platforms play shorts in a loop, and then no jump shows.

Labels follow their subject by themselves. While filming, Evo writes down for every picture where the subject is and what it is doing. The edit reads that and puts the label there.

Text only appears in the *safe zone*, above the lowest fifth of the picture and clear of the right edge, because the apps draw their buttons there. A label that would stick out stops the render.

Captions are the spoken lines in pieces of a few words, drawn into the picture. The music is synthesized and gets quieter under the voice. The finished sound is brought to the loudness that both platforms use, −14 LUFS, and measured again. A result that is off by more than 0.5 LU, or that peaks above −1 dBTP, stops the render.

## Every claim is checked

A video cannot be corrected once people have shared it. So each sentence that states a fact names its source: a quote from the findings, from the README or from the code, or a measurement made during this very render. If the quote is no longer in that file, the render stops.

The short then checks its own film. If the voice says that the fire is lit at 1:41, the recording must show it at 1:41, and the picture must be on screen when it is said. A result that shows nothing may be told as well: "it made no difference" is also a finding.

The texts to post have rules too. `python3 tools/capture/shorts/v0_2_0/catalog.py` checks them: a title has at most 60 characters, a post on X at most 240, and such a post ends with a question and has one or two hashtags.

## Two runs side by side

Many shorts show the same scene twice, one above the other: once as it is, and once with a single rule switched off. That only convinces if nothing else differs. So both clips start the same session with the same seed, click *the same number* of menu rows and record as many pictures. Only the row that matters differs.

Such a pair is made in [shorts.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/src/scenes/shorts.cpp), as `short-<lab>-<scene>-on-clip` and `-off-clip`. In Demo the pair switches the way of avoiding, from today's to the older one. In i4sim it switches one traffic rule off. `showcases.py` has ready functions for both forms: `explainer` for one clip with a story, `comparison` for a pair.

## Filming Evo

Evo normally films in wide format and lets you steer the camera. For shorts it has to film upright and follow a creature by itself. That code is not part of Evo. It lives in two patches, `director.patch` of the v0.2.0 video and `shorts.patch`. `film.sh` applies them, builds Evo, films, and takes them off again, also when something fails.

`shorts.patch` adds three things: a window of any size, a camera that stays inside the world although the upright picture is taller than the meadow, and more data per picture, such as the food a creature is heading for. It is made on top of `director.patch`, so a change to that one can break it too. [Tests catch a patch that no longer fits](Tools-capture-releases-v0_2_0#change-it).

## Change it

| To | Change |
| --- | --- |
| Change what a short says or shows | Its `shortNN.py`; only changed lines are spoken again. Write the lines by [the script guide](Tools-capture-script). A new number needs a claim |
| Add a short | A `shortNN.py` and its row in `catalog.py` |
| Compare another scene | A pair of clips in `shorts.cpp`, and a look at both before you write a word |
| Film another lab | An entry in `CAPTURES`: the scene's name and which part of the picture to use |
| Change a post or the schedule | `catalog.py` |
| Start a new version | A folder such as `v0_3_0/` with its own `catalog.py` and scripts. A short of an earlier version may be copied if its claims still hold |
| Change the look | The drawing functions in `cut.py` |
| Update the patch | Apply both patches, change `labs/evo`, and write `shorts.patch` again as the difference after `director.patch` |

No test sees the picture. Look at a sheet with a still of every scene, and listen to the whole short, before it goes out.

## Open points

- Which picture opens a short that shows a lab's scene is chosen by eye. When that scene changes, the best moment moves.
- Only Evo has a camera that follows its subject and data to hang labels on. The other labs are filmed at 960 by 540, then cropped and enlarged.
- The data gives the time of the picture in which something is first seen. When a film is sped up a lot, that can be up to a second after it happened.
- Someone still has to choose what to film. A camera that finds its own scenes, an idea for later documentaries, could direct these shorts too.
