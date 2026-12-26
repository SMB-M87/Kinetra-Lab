# Look and sound of the labs

The labs look like family: the same calm panels and buttons, each with an accent color of its own. They sound alike too, and one switch silences them all. This page explains how a lab gets its look, how sound is kept out of the simulation, and which rules keep both the same everywhere.

## Table of contents

- [Its look is its theme](#its-look-is-its-theme)
- [Calm mode](#calm-mode)
- [Sound](#sound)
- [When something plays](#when-something-plays)

[Labs](Labs) · [Documentation index](Home)

## Its look is its theme

A *theme* is a small set of choices: colors, font, spacing, how fast things fade. Kinetra has one called Calm. Demo uses it as it is, being the neutral one. The others are Calm with an accent of their own; Dotio adds a pixel font and i4sim tighter spacing. Each lab describes its theme in one function, `<lab>::theme()`.

The theme is set at the start of every picture that is drawn, not once when the lab starts (`kinetra_lab::apply_accessibility`). That sounds wasteful, but it means there is no list of places to keep in step: a lab looks right whether the launcher, its own program or the screenshot tool started it, and a changed setting shows in the next frame.

Everything around the world follows from it. Kinetra's menus draw in the theme of the lab that is running, and the launcher draws each lab's row and preview in that lab's own theme.

For whoever draws something, the border runs between *chrome* and *world*. Panels, bars, buttons and their text are chrome: they read their colors from `Runtime::theme()`, never a color written down in the code. The world itself, its creatures, floors and debug layers, has colors of its own. A legend takes the theme's list of categories.

Every set of colors that carries a meaning has to pass a check for color vision (`palette_tests.cpp`), so that two states never look the same to someone who sees red and green alike.

## Calm mode

CALM MODE in the settings takes out flashes, shaking and quick transitions. It is one value for the whole run, so when you switch it on in one lab it holds in the next, and in the launcher too. A lab does not look at the switch itself; it reads the theme's motion, which is calm when the switch is on.

What changes, for example: Dotio's end card and i4sim's report appear at once instead of fading in, a hit in Dotio gives a red border instead of a shake and a flash, Demo's sparks and shaking stay away while its ring stands still, i4sim's rings around movers stand still too, Evo's campfires burn steadily and its [CINEMA](Evo-playing-cinema) cuts where it would glide, Reversi's discs change color at once with a ring around them, and Skatepark's lens no longer widens with speed and its drone no longer glides from one rider to the next. A test draws the first seconds of every lab in calm mode and fails on more than three flashes a second (`kinetra_capture_flash_tests`).

## Sound

A hit, a pickup, a click: the sounds are not recordings but small formulas in Kinetra that compute the wave. The important rule is where a lab may play them. **Only the code that draws plays sound.** It looks at what happened in the frame and picks an effect; the simulation never learns that sound exists. So a run with sound reaches exactly the same state as one without, and a recording made in silence replays with sound on.

There is one set of sound settings for the run, shared by the launcher and every lab:

- **SOUND** switches everything on or off; it is on by default.
- **VOLUME** goes from 0 to 1 in steps of 0.05 and starts at 0.3. At 0 it is silent, although SOUND is still on.
- **Sounds of the interface** have a third switch without a row in the settings (`SoundSettings::ui`), on by default. It affects clicks only, never the sounds of the game.

The first two are [saved](Shared-saved-data-settings) for the next run.

## When something plays

Every lab plays a click when its interface takes a click or a tap: on the settings button and panel, in the debug menu and on `?`. The launcher's menu clicks too. Two places are still silent: i4sim's screen for choosing a blueprint, and the inspectors.

Dotio has sounds of its own for a hit, a pickup, a death and a warning; [playing Dotio](Dotio-playing) tells when. Reversi lets you hear [each part of a turn](Reversi-turn#following-a-turn) and how the game ends, and Skatepark [what you roll and grind on](Skatepark-look#sound).

A session does not play an effect right away. It puts it in a short queue (`kinetra_lab::SoundCues` in [sound.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/shared/include/kinetra_lab/sound.h)) and hands the queue over when it draws. The preview that plays on a card in the launcher has a queue that is always silent, so it cannot disturb the menu.

Screenshots, videos and graphics tests run with an audio driver that does nothing. They make no noise on a machine with speakers, and the captured clips carry no sound.
