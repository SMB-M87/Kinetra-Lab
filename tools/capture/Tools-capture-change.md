# Changing a picture or clip in the documentation

A picture in the documentation should show how the program looks today. When it no longer does, you record it again, and sometimes the script has to change first. This page says what to change for what, and which rules keep the pictures repeatable.

## Table of contents

- [What to change](#what-to-change)
- [What must stay true](#what-must-stay-true)
- [How the parts fit](#how-the-parts-fit)
- [Tests](#tests)
- [Open points](#open-points)

[Media capture](Tools-capture) · [Documentation index](Home)

## What to change

| To | Change |
| --- | --- |
| Add a capture | A script and an entry in `scenes()`; then name it in the gallery's README and the media guide |
| Add a demonstration of i4sim | An entry that calls `i4sim_showcase` with the file's name |
| Change what a clip shows | Its script in `scenes.cpp` |
| Change how Dotio's player behaves | Dotio's [`scripted_player.cpp`](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/dotio/src/presentation/scripted_player.cpp); the launcher's scene of Dotio changes with it |
| Change how Reversi is filmed | Its scenes in [`reversi.cpp`](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/src/scenes/reversi.cpp): `earlier_games()` for the ladder and the list of games, the beats for a clip |
| Film another moment of Evo | A world and a test for the kind of scene, as `evo_catch()` in `scenes/style.cpp` does |
| Film another factory floor | `i4sim_capture_blueprint` and `i4sim_motion_clicks`; the busiest stretch is found again by itself |
| Follow a renamed menu row | Its name in the script or in `scenes.h` |
| Reframe a card in the launcher | `framing()` in `stills.cpp` |
| Change a video's thumbnail | The version's own script, such as `releases/v0_2_0/thumbnail.py` |
| Change how a name is pronounced | `PRONUNCIATIONS` in `speech.py` |
| Tune Kinetra's voice, or compare another | Its settings in `voices/candidates.json`; then [listen again](Tools-capture-video#the-voice) |

Then record what you changed and **look at it**. No test judges how a picture looks, so an ugly or unclear one passes every check. For a clip, look at the first and the last frame too, since it has to loop.

```sh
tools/capture/capture_media.sh build-graphics dotio-clip
```

A new card in the launcher needs a still, and `kinetra_menu_tests` fails until it has one. Make it, and then record the pictures of the launcher itself, which show the cards:

```sh
tools/capture/capture_stills.sh build-graphics demo-gravity
tools/capture/capture_media.sh build-graphics launcher ui-launcher
```

Another size for the stills means changing `stills.h` and the size that `kinetra_menu_tests` expects.

## What must stay true

**The same code gives the same pixels.** Always a fixed seed (42, unless a scene needs another), fixed steps, every step computed, drawing by software.

**A script only presses and points.** It changes a lab through `kinetra::Input` and nothing else. Dotio's player may look into the world, but not touch it. Reversi's scenes also start with [six games played before](Tools-capture-scenes#a-player-for-reversi), which its opponents played by the rules. So a capture never shows what a person could not do.

**The launcher moves as it does for a player.** The launcher fades a screen in when it switches between the menu and a lab, and a card's overlay grows in under the pointer. A clip that plays through the launcher shows both, except in calm mode, which has no fade. A still of the menu is taken after one second, when the overlay has settled. So a new script for a menu still also advances the menu on every frame before it writes the picture, as `write_settled_menu` in `scenes.cpp` does.

**One window at a time.** Each scene makes its own `Runtime` and closes it again before the next. Dotio's world exists only once per program, so two sessions cannot live side by side.

**A name is a file name.** A scene's name is its file in the gallery. Clips of Lab end in `-clip`, those of Kinetra start with `ui-`. READMEs refer to these names, and a test checks that they exist.

## How the parts fit

```mermaid
flowchart LR
    Main["command line"] --> Scenes["scenes: the scripts"]
    Scenes --> Stage["stage: runs one session"]
    Scenes --> Player["Dotio's player: where to aim"]
    Scenes --> Measure["i4sim: cycle and busiest stretch"]
    Player -->|reads| Stage
    Measure -->|says when to film| Stage
    Stage --> Labs["the labs, as the launcher starts them"]
    Stage --> Png["png: writes a picture"]
```

*Takeaway:* the scripts know the labs' buttons; everything below them only knows how to run a session and save a picture.

In the source, `scenes/` holds the scripts and the two measurements of i4sim. `walkthrough/` operates the launcher for its clips and draws the pointer and the pressed keys over them. `speech.py` is the plain voice of the videos, `kokoro_voice.py` the tuned one that a film can ask for, and `voices/` compares voices by ear. The shell scripts beside them call the tool and turn its pictures into GIFs and videos.

## Tests

| Test | Holds | Needs |
| --- | --- | --- |
| `kinetra_capture` | Pictures written and read back; the list of scenes against files and guides; the first catch of Evo's clip and its caption; clicks against the labs' real rows; Dotio's player; i4sim's measurements | Nothing |
| `kinetra_capture_video_tools` | Every version's folder can be filmed, and a film without a video is an error; the text of the draft; how names are pronounced; every version's list of shots; that the lines of the v0.3.0 video fit their pictures. It runs in every build, also `headless` | Python 3 |
| `kinetra_capture_arguments` | Wrong options end with a message before a window opens | Nothing |
| `kinetra_capture_smoke` | A few real captures, two of them twice with equal pictures | Graphics |
| `kinetra_capture_flash` | In calm mode no lab flashes more often than allowed, in its first three seconds | Graphics |
| `kinetra_capture_motion` | Launcher clips fade at each switch and show the card's overlay grow, calm mode has no fade, and the menu stills show the overlay at full strength | Graphics |
| `kinetra_capture_reversi` | Reversi's scenes stop where they should: the number of moves on the board, the ladder and the list they start with, the costliest move that the media guide names, and the end of each shot for the video | Graphics |
| `kinetra_capture_release_…`, one for each scene that can go stale | The scenes of the v0.3.0 video, and two loose shots, [still show what they should](Tools-capture-releases-v0_3_0-filming#why-a-shot-can-go-stale); not in CI | Evo |

```sh
cmake --build --preset dev --target kinetra_capture_tests && ctest --preset dev-fast -R '^kinetra_capture'
cmake --build --preset graphics --target kinetra_capture && ctest --preset graphics -R kinetra_capture_smoke
cmake --build --preset graphics --target kinetra_capture_reversi_tests && ctest --preset graphics -R '^kinetra_capture_reversi:'
```

A change in Reversi itself can break `kinetra_capture_reversi`. An opponent that chooses another move plays another game, so the pictures no longer show what the text beside them says. Record them again, look at them, and correct the numbers in the media guide and on [Reversi's pages](Reversi).

A *flash* in `kinetra_capture_flash` is a rise and a fall of the whole picture's brightness by more than a tenth. Fast flashing can be unpleasant or even dangerous for some people, and calm mode promises to avoid it.

## Open points

- A version's video is only checked by a person, when one is asked for. A few of its shots have a test; for the others, a change to a lab can break them without anyone noticing until then. A thumbnail is taken at a fixed moment, so it can drift onto another scene.
- Whether voice and picture belong together is judged by ear and eye. No tool proves that a line describes what you see.
