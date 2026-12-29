# Screenshots, clips and demo video

The project's README shows real application captures. `kinetra_capture` renders the Demo, Dotio, i4sim, Reversi, launcher and shared UI captures from offscreen sessions with a fixed seed and scripted input. Evo records its own clips. [Lab gallery](../../README.md#the-labs) · [Capture tool](https://github.com/SMB-M87/Kinetra-Lab/wiki/Tools-capture) · [Kinetra media guide](https://github.com/SMB-M87/Kinetra/wiki/Engine-media)

## Table of contents

- [Files](#files)
- [Capture details](#capture-details)
- [Which captures a change makes stale](#which-captures-a-change-makes-stale)
- [Refreshing the media](#refreshing-the-media)

[Parent guide / documentation index](https://github.com/SMB-M87/Kinetra-Lab/wiki/Home) · [Project overview](../../README.md#the-labs)

## Files

| Files | Contents |
| --- | --- |
| [launcher.png](launcher.png), [launcher-difficulty.png](launcher-difficulty.png) | The application list, the first of its two pages: a shelf of four cards with their stills, `>` at the right and two dots under it, the pointer resting on DEMO so its overlay grows over the card with START, and `<` over that overlay ([launcher](https://github.com/SMB-M87/Kinetra-Lab/wiki/Launcher)); Dotio's page, its four difficulties as cards with MEDIUM focused ([Dotio](https://github.com/SMB-M87/Kinetra-Lab/wiki/Dotio#start)) |
| [launcher-demo-scenarios.png](launcher-demo-scenarios.png) | Demo's page as it opens, on its last page with TERRAIN focused, the dots under the shelf and `<` to the earlier scenes ([Demo](https://github.com/SMB-M87/Kinetra-Lab/wiki/Demo#scenarios)) |
| [launcher-evo.png](launcher-evo.png) | Evo's page before #1199: its first four worlds as cards, OPEN WORLD, SETTLERS, MEADOW WITH CAMPS and MEADOW, MEADOW focused, of three pages; it now holds ONE LINE, MAZE, RIFT and RIVER, four places where one large world starts, and on its second page OPEN WORLD, the release's world that goes on ([Evo](https://github.com/SMB-M87/Kinetra-Lab/wiki/Evo#run-it)) |
| [demo.png](demo.png), [demo-debug.png](demo-debug.png) | Demo with Debug Mode off, and on with its default layers and the debug menu open on the MOTION section: the steering values that can be tuned while the scene runs |
| [demo-aids.png](demo-aids.png) | Demo's AIDS for the agent nearest the middle, at 30 pixels per unit (Demo starts at 17), the first moment after a whole trail that it answers a neighbor: encounter, wanted velocity, trail and sensing, with LOCKED in the inspector |
| [demo-clip.gif](demo-clip.gif), [demo-debug-clip.gif](demo-debug-clip.gif) | Demo: the player walks to two clicked points among the agents, which wander by steering around their homes, in both views; the debug clip has the menu closed |
| [demo-gravity-clip.gif](demo-gravity-clip.gif), [demo-maze-clip.gif](demo-maze-clip.gif), [demo-doorway-clip.gif](demo-doorway-clip.gif) | Demo's fixed layouts from their start, in Debug Mode with the menu closed: shapes coming to rest on the ramps (8 s), the player walking a planned route through the labyrinth (32 s), two groups crossing one opening (8 s) |
| [demo-corridor-clip.gif](demo-corridor-clip.gif), [demo-crossing-clip.gif](demo-crossing-clip.gif), [demo-circle-clip.gif](demo-circle-clip.gif), [demo-bottleneck-clip.gif](demo-bottleneck-clip.gif) | Demo's showcases, each from its start until its groups turn back, so the GIF loops: corridor (13.6 s), crossing (11 s), circle (9.6 s) and bottleneck (13.6 s) |
| [demo-chaos-clip.gif](demo-chaos-clip.gif), [demo-fleet-clip.gif](demo-fleet-clip.gif), [demo-swarm-clip.gif](demo-swarm-clip.gif) | Demo's showcases without a shared turn, twelve seconds from their start: forty agents to random points, two formations meeting head-on, and a swarm flowing around a pillar |
| [dotio.png](dotio.png), [dotio-debug.png](dotio-debug.png) | Dotio gameplay, and Debug Mode with every layer on and the debug menu open on LAYERS: FORCES with its four parts, PATHS with its four in the colors of their AI states, zoomed out |
| [dotio-settings.png](dotio-settings.png) | Dotio's settings panel (STATISTICS, DEBUG MODE, FRAME TIMES) with SIM CONTROLS expanded |
| [dotio-aids.png](dotio-aids.png) | Dotio's AIDS for the awake enemy nearest the player, three seconds after it was selected with LOCKED on, so the camera follows it: the velocity it wants, its trail and the neighbor cell it searched for enemies to push out of |
| [dotio-clip.gif](dotio-clip.gif) | Dotio: the player runs a square through the corridors and shoots in bursts at the nearest enemy in sight |
| [dotio-debug-clip.gif](dotio-debug-clip.gif) | Dotio's AI from a wide view, twelve seconds with every debug layer on: an enemy out of ammunition runs for shelter (RECOVER, green), reloads out of sight and returns (PURSUE, then ATTACK), its force arrows inside the white result |
| [i4sim.png](i4sim.png), [i4sim-debug.png](i4sim-debug.png) | i4sim `4320x2400` (29 movers, 18 producers) running with the Reciprocal profile and plain A*, with Debug Mode off, and on with the LAYERS section, every part and its swatch |
| [i4sim-aids.png](i4sim-aids.png) | The same floor three seconds after the debug screenshot, with AIDS and ALL BODIES on and every other layer and SENSING off: each mover's trail and wanted velocity, and both movers of each encounter where they are predicted to touch, with the seconds until then |
| [i4sim-clip.gif](i4sim-clip.gif), [i4sim-debug-clip.gif](i4sim-debug-clip.gif) | The same floor and settings for twelve seconds at the session's 200 ticks per second, in both views; the debug clip has the menu closed |
| [i4sim-showcase-junction-crossing-clip.gif](i4sim-showcase-junction-crossing-clip.gif), [i4sim-showcase-corridor-passing-clip.gif](i4sim-showcase-corridor-passing-clip.gif), [i4sim-showcase-corridor-recovery-clip.gif](i4sim-showcase-corridor-recovery-clip.gif), [i4sim-showcase-predictive-passing-clip.gif](i4sim-showcase-predictive-passing-clip.gif), [i4sim-showcase-h-crossing-clip.gif](i4sim-showcase-h-crossing-clip.gif), [i4sim-showcase-make-way-clip.gif](i4sim-showcase-make-way-clip.gif) | The six i4sim [showcase scenes](../../labs/i4sim/blueprints/README.md#showcase-scenes), each one full cycle in Debug Mode at 200 ticks per second, so each lasts as long as its scene's cycle |
| [evo-meadow-clip.gif](evo-meadow-clip.gif), [evo-maze-clip.gif](evo-maze-clip.gif) | Orange Demo, sky-blue Dotio and green i4sim descendants forage and reproduce in two habitats, counted in the census panel; a pale circle marks a creature that calls. Seed 1, 96 simulated seconds in about 12 seconds |
| [evo-hunters-clip.gif](evo-hunters-clip.gif) | A meadow run with seed 1, all three schools and eight hunters schooled at Demo: hunters are red rings around a dark core, the red of their row in the census, and a pale circle marks a creature that calls. 120 simulated seconds in about 12 seconds |
| [evo-camps-clip.gif](evo-camps-clip.gif) | The meadow with camps, a launcher card before #1199: seed 42, all three schools, eight hunters schooled at Demo and `--settle`. Camps appear and fires are lit; huts, a field and the wheel follow, each in the chronicle panel. 480 simulated seconds in about 12 seconds |
| [evo-brain-clip.gif](evo-brain-clip.gif) | A maze run with seed 1 and the i4sim school, with the senses and neural activations of the selected creature visible. 40 simulated seconds in about 10 seconds |
| [reversi.png](reversi.png), [reversi-phone.png](reversi-phone.png) | Reversi against STRATEGIST after sixteen moves, in a desktop's window and a phone's, with a ladder that holds six earlier games ([Reversi](https://github.com/SMB-M87/Kinetra-Lab/wiki/Reversi)) |
| [reversi-look-inside.png](reversi-look-inside.png) | The same position with YOUR MOVES and a hint of SOLVER: a value on each allowed square, the expected moves as numbered discs, and what the value is made of ([looking inside](https://github.com/SMB-M87/Kinetra-Lab/wiki/Reversi-look-inside)) |
| [reversi-games.png](reversi-games.png) | YOUR GAMES at the costliest move of a game lost 30 to 34: at move 50, a7 was better by 26 discs ([looking back](https://github.com/SMB-M87/Kinetra-Lab/wiki/Reversi-look-back)) |
| [reversi-clip.gif](reversi-clip.gif) | Four turns against STRATEGIST: the third gives a corner away, TAKE BACK undoes it, and the fourth is played instead (10 s) |
| [kinetra-lab-tour-2026-11-thumbnail.png](kinetra-lab-tour-2026-11-thumbnail.png), [kinetra-lab-v0.1.0-thumbnail.png](kinetra-lab-v0.1.0-thumbnail.png), [kinetra-lab-v0.2.0-thumbnail.png](kinetra-lab-v0.2.0-thumbnail.png) | The README's pictures of the [videos](https://github.com/SMB-M87/Kinetra-Lab/wiki/Releases#videos), oldest first, each linked to its YouTube copy, at 1280 × 720 with a play button. The two tours show four of their moments in a 2 × 2 mosaic (`tour_thumbnail.sh`); v0.2.0 shows its YouTube thumbnail (`tools/capture/releases/v0_2_0/thumbnail.py`) with *Watch on YouTube* added. A picture and not the video, because GitHub plays a video in a README only as an uploaded attachment of at most 10 MB on a free plan. A new video adds its picture as `kinetra-lab-<version>-thumbnail.png` and appends it to the README's row of videos ([step 7 of a version](https://github.com/SMB-M87/Kinetra-Lab/wiki/Releases#making-a-version)) |
| [2026-11-26-i4sim-stall-inspector.png](2026-11-26-i4sim-stall-inspector.png), [2026-11-27-hud-error-style-hud.png](2026-11-27-hud-error-style-hud.png), [2026-11-27-hud-error-style-menu.png](2026-11-27-hud-error-style-menu.png), [2026-11-27-hud-error-style-no-catalog.png](2026-11-27-hud-error-style-no-catalog.png), [2026-11-27-i4sim-make-way.png](2026-11-27-i4sim-make-way.png), [2026-12-02-dotio-maze-shuffle.png](2026-12-02-dotio-maze-shuffle.png), [2026-12-11-dotio-enemy-states.png](2026-12-11-dotio-enemy-states.png), [2026-12-11-dotio-enemy-states-deutan.png](2026-12-11-dotio-enemy-states-deutan.png), [2026-12-11-evo-tribes-deutan.png](2026-12-11-evo-tribes-deutan.png), [2026-12-11-i4sim-heatmap-deutan.png](2026-12-11-i4sim-heatmap-deutan.png), [2026-12-16-launcher-cards-a-labs.png](2026-12-16-launcher-cards-a-labs.png), [2026-12-16-launcher-cards-a-demo.png](2026-12-16-launcher-cards-a-demo.png), [2026-12-16-launcher-cards-b-labs.png](2026-12-16-launcher-cards-b-labs.png), [2026-12-16-launcher-cards-b-demo.png](2026-12-16-launcher-cards-b-demo.png), [2026-12-16-launcher-cards-c-labs.png](2026-12-16-launcher-cards-c-labs.png), [2026-12-16-launcher-cards-c-demo.png](2026-12-16-launcher-cards-c-demo.png), [2026-12-18-evo-d-first-minute.png](2026-12-18-evo-d-first-minute.png), [2026-12-18-evo-d-minute-four.png](2026-12-18-evo-d-minute-four.png), [2026-12-18-evo-d-ten-minutes.png](2026-12-18-evo-d-ten-minutes.png), [2026-12-19-evo-river-a.png](2026-12-19-evo-river-a.png), [2026-12-19-evo-river-b.png](2026-12-19-evo-river-b.png), [2026-12-19-evo-river-c.png](2026-12-19-evo-river-c.png), [2026-12-18-evo-d-step2-a-first-child.png](2026-12-18-evo-d-step2-a-first-child.png), [2026-12-18-evo-d-step2-a-first-fire.png](2026-12-18-evo-d-step2-a-first-fire.png), [2026-12-18-evo-d-step2-b-first-child.png](2026-12-18-evo-d-step2-b-first-child.png), [2026-12-18-evo-d-step2-b-first-fire.png](2026-12-18-evo-d-step2-b-first-fire.png), [2026-12-18-evo-d-step2-c-first-child.png](2026-12-18-evo-d-step2-c-first-child.png), [2026-12-18-evo-d-step2-c-first-fire.png](2026-12-18-evo-d-step2-c-first-fire.png), [2026-12-18-evo-night-a.png](2026-12-18-evo-night-a.png), [2026-12-18-evo-night-b.png](2026-12-18-evo-night-b.png), [2026-12-18-evo-night-c.png](2026-12-18-evo-night-c.png), [2026-12-18-evo-night-moonlit.png](2026-12-18-evo-night-moonlit.png), [2026-12-18-evo-night-dark.png](2026-12-18-evo-night-dark.png), [2026-12-20-dotio-end-row-before-360x640.png](2026-12-20-dotio-end-row-before-360x640.png), [2026-12-20-dotio-end-row-before-640x360.png](2026-12-20-dotio-end-row-before-640x360.png), [2026-12-20-dotio-end-row-before-412x915.png](2026-12-20-dotio-end-row-before-412x915.png), [2026-12-20-dotio-end-row-before-915x412.png](2026-12-20-dotio-end-row-before-915x412.png), [2026-12-20-dotio-end-row-after-360x640.png](2026-12-20-dotio-end-row-after-360x640.png), [2026-12-20-dotio-end-row-after-640x360.png](2026-12-20-dotio-end-row-after-640x360.png), [2026-12-20-dotio-end-row-after-412x915.png](2026-12-20-dotio-end-row-after-412x915.png), [2026-12-20-dotio-end-row-after-915x412.png](2026-12-20-dotio-end-row-after-915x412.png), [demo-agent-inspector.png](demo-agent-inspector.png), [dotio-agent-inspector.png](dotio-agent-inspector.png), [i4sim-agent-inspector.png](i4sim-agent-inspector.png) | Screenshots that design documents in the [wiki](https://github.com/SMB-M87/Kinetra-Lab/wiki/Design-documents) show, taken by hand for their pull requests and named by date or by what they show. They record that moment and are never refreshed; a new one goes here too, not next to its design document |

## Capture details

- **Rendering.** SDL's offscreen driver with software Mesa, read back through the Runtime's frame read-back; no window decoration.
- **Sizes.** Screenshots 1920 × 1080. Clips are rendered at 960 × 540, so small text stays legible, and play at 15 frames per second: four seconds for Demo's Terrain and the Dotio gameplay clip, eight for Gravity and Doorway, thirty-two for Maze, until the player has arrived, until the groups turn back for Demo's other shared-turn showcases, twelve for Chaos, Fleet and Swarm, twelve for the Dotio debug clip and the i4sim clips. An i4sim showcase clip lasts one cycle of its scene instead, which the tool measures before recording, so the GIF loops as the application repeats the scene. There is no size budget per GIF (the user's choice of 2026-11-24).
- **Sessions.** Created as the bundled launcher creates them, with seed 42, 48 Demo agents and Dotio on Medium. The debug scenes open the debug menu with Shift+Ctrl, which in Dotio also switches Debug Mode on. Every step advances 1/60 s, so the statistics show 60 frames per second. Demo's Terrain runs 2 s before a capture and Dotio 8 s, for its enemies to arrive. Demo's other scenarios and the showcase scenes start at once, as after a click on their card on Demo's page or on i4sim's blueprint screen.
- **Dotio's player.** Scripted against the world of the running session, so it reacts to the enemies it meets: it aims at the nearest enemy on screen that a bolt can reach, with no wall or crate in between, ahead of one that moves, and holds fire without one. A screenshot is taken while it shoots at an enemy. The debug clip zooms out nine wheel notches and waits, without firing, until an enemy enters Recover (60 s at most).
- **i4sim's settings.** The scripts choose PROFILE RECIPROCAL and PLANNER A* in the debug menu's MOTION section before Space; the traffic policies stay off. The clips show the twelve seconds of the floor's first 150 s in which most movers drive, which the tool finds in a headless run before it records; the screenshots are taken halfway through them. Why this floor and these settings is in the [design document](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-19-credible-media-clips#decisions).
- **Reversi's player.** Your side is played by the lab's own ALPHA-BETA 4, which clicks its moves on the board and waits for each turn. The ladder and YOUR GAMES hold six games played to the end just before, five by the same player and one by MINIMAX 2, with fixed dates, so a refresh shows the same list. The pictures are 1280 × 800 and, for the phone, 390 × 844; the clips for the release video are 1920 × 1080 at 30 frames per second.
- **GIFs.** One palette per clip without dithering, and only the changed rectangle per frame; about 5.1 MB for the six clips of the normal and debug views, 6.6 MB for the ten Demo scenario clips (Chaos alone 1.7 MB), and 2.8 MB for the six showcase clips.
- **Evo's GIFs.** The recorder supplies the 640 × 400 frames. The gallery encodes them at 10 fps with a 64-color palette and no dithering. The five clips are about 5.4 MB together, 3.1 MB of it the camps clip: a pale circle around every creature that calls, and a busy village, change much of each frame.
- **Reproducibility.** A refresh gives the same files, Dotio's included: its randomness comes from the seed since roadmap phase 6 ([Dotio restructuring](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-21-dotio-restructuring)) and it pushes an enemy out of its neighbors in pool order ([Dotio captures](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-reproducible-dotio-captures)), and every captured session runs each tick that falls due instead of what its wall-clock tick budget allows, so a busy machine changes nothing ([reproducible captures](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-reproducible-captures)).
- **What each script does** is in the [capture tool](https://github.com/SMB-M87/Kinetra-Lab/wiki/Tools-capture#how-it-works).

## Which captures a change makes stale

The launcher's card stills come only from `tools/capture/capture_stills.sh`, not from these scenes (the `*-preview` scenes that once fed the launcher are gone since #937); a change to a lab's look also makes them stale. The scene file of `--scene` is on no card and has no still. If the requested scenes include `launcher` or `ui-launcher`, the capture script rebuilds the capture tool first, so those scenes show the stills as they are now.

Captures are refreshed only when the user asks ([Lab's rule](https://github.com/SMB-M87/Kinetra-Lab/wiki/Work-agent-guide#documentation-in-lab)), not by every change that alters what they show. A [version](https://github.com/SMB-M87/Kinetra-Lab/wiki/Releases#making-a-version) is such a moment: its second step refreshes what the changes since the version before made stale. Then refresh the captures of every row the change touches and commit no other: a refresh on another machine can change a few pixels of a GIF without a reason, through another Mesa or ffmpeg. The shared-UI GIFs of Kinetra's README have their own [table](https://github.com/SMB-M87/Kinetra/wiki/Engine-media#which-gifs-a-change-makes-stale).

| A change to | Makes stale |
| --- | --- |
| Demo (`labs/demo/`): its scene, drawing, rows or tuning | `demo`, `demo-debug`, `demo-aids`, its card stills (`capture_stills.sh`) with `launcher`, `demo-clip`, `demo-debug-clip`, and the `demo-<scenario>-clip` of each scenario it changes (Gravity to Swarm); its scenario list also `launcher-demo-scenarios` |
| Dotio (`labs/dotio/`) | `dotio`, its card stills (`capture_stills.sh`) with `launcher`, `dotio-debug`, `dotio-settings`, `dotio-aids`, `dotio-clip`, `dotio-debug-clip`, and by name for the release video `dotio-hud-grips-clip` (the grips and buttons of the HUD in play, #943, not in a README); its difficulties also `launcher-difficulty` |
| i4sim (`labs/i4sim/`, its blueprints) | `i4sim`, `i4sim-debug`, `i4sim-aids`, its card stills (`capture_stills.sh`) with `launcher`, `i4sim-clip`, `i4sim-debug-clip`; a showcase blueprint its `i4sim-showcase-*-clip`; a change to how every mover moves, such as steering or the motion step, all six showcase clips |
| Evo's maze | `evo-maze-clip`, `evo-brain-clip` |
| Evo's brain inspector | `evo-brain-clip` |
| Evo's schools, world or drawing | `evo-meadow-clip`, `evo-maze-clip`, `evo-brain-clip`, `evo-hunters-clip`, `evo-camps-clip` when they show the change; its card stills (`capture_stills.sh`) with `launcher` |
| Evo's hunters or calls | `evo-hunters-clip`, `evo-camps-clip` |
| Evo's settling: material, camps, crafts, diligence | `evo-camps-clip` |
| Reversi (`labs/reversi/`): its screen, its rules or how an opponent chooses | `reversi`, `reversi-phone`, `reversi-look-inside`, `reversi-games`, `reversi-clip`, its card stills (`capture_stills.sh`), and by name for the release video the `reversi-*-clip` scenes of `tools/capture/releases/v0_3_0/reversi.sh` |
| The launcher's registrations (`launcher/`) | `launcher`, `launcher-demo-scenarios`, `launcher-difficulty`, `launcher-evo` |
| The shared Lab policy (`labs/shared/`): settings rows, debug rows, inspector layout | The captures that show the changed panel: `dotio-settings` for the settings rows, the `*-debug` screenshots for the debug menu |
| A capture script (`tools/capture/`) | The scenes whose script changed; a change to `Stage` or the GIF step all captures |
| Kinetra's overlays or drawing (`external/Kinetra`) | The captures that show the changed part, as in Kinetra's table, here and there |

## Refreshing the media

```sh
cmake --preset graphics
cmake --build --preset graphics --target kinetra_capture
tools/capture/capture_media.sh
```

The script needs ffmpeg for the GIFs. It writes its Lab captures into this directory and the shared UI GIFs into `external/Kinetra/docs/media`. To refresh specific scenes, run `tools/capture/capture_media.sh build-graphics <scene>...` with their names from the table. Look at every refreshed file before committing it: a script that clicks a menu row by number shows the wrong row when the menu changes. Keep the filenames synchronized with this guide and the [README's sections per lab](../../README.md#the-labs). `kinetra_capture_tests` checks the capture tool's scenes in both galleries.

Refresh Evo's clips alongside the other README clips when requested. Its recorder writes intermediate GIFs to a temporary directory, and ffmpeg encodes the gallery copies. Run only the `record_evo` lines for the clips being refreshed and compare their output sizes and frames before committing. The camps clip names seed 42 after the function's seed 1, and the later one counts: it is the launcher's meadow with camps, which climbs the whole ladder of crafts within eight minutes, where seed 1 stays at fire.

```sh
cmake --preset release
cmake --build --preset release --target kinetra_evo
(
  set -e
  work=$(mktemp -d)
  trap 'rm -rf -- "$work"' EXIT
  record_evo() {
    name=$1
    shift
    SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 ./build-release/kinetra_evo \
      --seed 1 --record "$work/$name.gif" "$@"
    ffmpeg -hide_banner -loglevel error -nostdin -y -i "$work/$name.gif" \
      -filter_complex_threads 1 \
      -filter_complex 'fps=10,split[frames][colors];[colors]palettegen=max_colors=64[palette];[frames][palette]paletteuse=dither=none:diff_mode=rectangle' \
      -loop 0 "docs/media/$name.gif"
  }
  record_evo evo-meadow-clip --school all --habitat meadow --seconds 96 --speed 8
  record_evo evo-maze-clip --school all --habitat maze --seconds 96 --speed 8
  record_evo evo-brain-clip --school i4sim --habitat maze --seconds 40 --speed 4 --brain
  record_evo evo-hunters-clip --school all --hunters demo --habitat meadow --seconds 120 --speed 10
  record_evo evo-camps-clip --school all --hunters demo --habitat meadow --settle --seed 42 --seconds 480 --speed 40
)
```

A version's video, the only video there is, has its own script and its own home: [Making a version's video](https://github.com/SMB-M87/Kinetra-Lab/wiki/Tools-capture-video) says how to render, check, publish and upload it.
