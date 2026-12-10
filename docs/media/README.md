# Screenshots, clips and demo video

The project's README shows real application captures. `kinetra_capture` renders the Demo, Dotio, i4sim, launcher and shared UI captures, plus the tour video, from offscreen sessions with a fixed seed and scripted input. Evo records its own clips. [Lab gallery](../../README.md#the-labs) · [Capture tool](../../tools/capture/README.md) · [Kinetra media guide](../../external/Kinetra/docs/media/README.md)

## Table of contents

- [Files](#files)
- [Capture details](#capture-details)
- [Which captures a change makes stale](#which-captures-a-change-makes-stale)
- [Refreshing the media](#refreshing-the-media)

[Parent guide / documentation index](../README.md) · [Project overview](../../README.md#the-labs)

## Files

| Files | Contents |
| --- | --- |
| [launcher.png](launcher.png), [launcher-difficulty.png](launcher-difficulty.png) | Application menu with DEMO highlighted and its preview visible ([launcher](../../launcher/README.md)), and the Dotio difficulty page with Medium ([Dotio](../../labs/dotio/README.md#launch-and-controls)) |
| [launcher-demo-scenarios.png](launcher-demo-scenarios.png) | Demo configuration page; from the next refresh, its LEARN and PLAY sections with PLAY highlighted ([Demo](../../labs/demo/README.md#scenarios)) |
| [launcher-demo-learn.png](launcher-demo-learn.png) | Demo's LEARN page, the first of its two pages with GRAVITY highlighted and its line beside the list: a paged list, with PAGE 1/2 under the heading and PREVIOUS and NEXT together at the right of the footer ([Demo](../../labs/demo/README.md#scenarios)) |
| [launcher-evo.png](launcher-evo.png) | Evo's configuration page: HABITATS, SCHOOLS and OPEN WORLD, HABITATS highlighted with the line that says where it leads ([Evo](../../labs/evo/README.md#run-it)) |
| [launcher-evo-habitats.png](launcher-evo-habitats.png) | The first page of Evo's seven habitats, MEADOW highlighted with its line beside the list; MEADOW WITH CAMPS is on the second ([Evo](../../labs/evo/README.md#run-it)) |
| [launcher-evo-schools.png](launcher-evo-schools.png) | Evo's SCHOOLS page with Demo's school highlighted and its report beside the list; the open world's school is on the second page ([Evo](../../labs/evo/README.md#run-it)) |
| [demo.png](demo.png), [demo-debug.png](demo-debug.png) | Demo with Debug Mode off, and on with its default layers and the debug menu open on the MOTION section: the steering values that can be tuned while the scene runs |
| [demo-aids.png](demo-aids.png) | Demo's AIDS for the agent nearest the middle of the view, six wheel notches closer than Demo starts (30 pixels per unit instead of 17), at the first moment after a whole trail that its avoidance answers a neighbor: the line to that neighbor, both outlined where they are predicted to touch and the seconds until then, the velocity it wants, its trail and the squares in which it takes neighbors and terrain with a ring on each one taken; the inspector shows LOCKED |
| [demo-preview.png](demo-preview.png) | The launcher's Demo still before it is scaled down: Doorway 2.3 s after its start, as its two groups squeeze past each other in the opening, seven wheel notches closer than Demo starts (33 pixels per unit instead of 17), in Debug Mode with its default layers, routes and velocity arrows, without the statistics line |
| [demo-clip.gif](demo-clip.gif), [demo-debug-clip.gif](demo-debug-clip.gif) | Demo: the player walks to two clicked points among the agents, which wander by steering around their homes, in both views; the debug clip has the menu closed |
| [demo-gravity-clip.gif](demo-gravity-clip.gif), [demo-maze-clip.gif](demo-maze-clip.gif), [demo-doorway-clip.gif](demo-doorway-clip.gif) | Demo's fixed layouts from their start, in Debug Mode with the menu closed: shapes falling onto the ramps until they rest (8 s), the player walking its planned route through the labyrinth after a click across it while six agents shuttle (32 s), and two groups crossing through one opening and pausing until they turn back (8 s) |
| [demo-corridor-clip.gif](demo-corridor-clip.gif), [demo-crossing-clip.gif](demo-crossing-clip.gif), [demo-circle-clip.gif](demo-circle-clip.gif), [demo-bottleneck-clip.gif](demo-bottleneck-clip.gif) | Demo's showcases whose groups turn together, from their start until they turn back, so each GIF loops as the scenario repeats: two groups through a corridor (13.6 s), two streams across an intersection (11 s), sixteen agents across a circle (9.6 s), and sixteen agents out of a room through one exit (13.6 s) |
| [demo-chaos-clip.gif](demo-chaos-clip.gif), [demo-fleet-clip.gif](demo-fleet-clip.gif), [demo-swarm-clip.gif](demo-swarm-clip.gif) | Demo's showcases without a shared turn, twelve seconds from their start: forty agents to random points, two formations meeting head-on, and a swarm flowing around a pillar |
| [dotio.png](dotio.png), [dotio-debug.png](dotio-debug.png) | Dotio gameplay, and Debug Mode with every layer on and the debug menu open on LAYERS: FORCES with its four parts, PATHS with its four in the colors of their AI states, zoomed out |
| [dotio-preview.png](dotio-preview.png) | The launcher's Dotio still before it is scaled down: Dotio's gameplay in Debug Mode, eight wheel notches closer than Dotio starts (50 pixels per unit instead of 25, its closest zoom), at the moment the player shoots at an enemy in sight. A full-size window, so the HUD stays small in the still |
| [dotio-settings.png](dotio-settings.png) | Dotio's settings panel (STATISTICS, DEBUG MODE, FRAME TIMES) with SIM CONTROLS expanded |
| [dotio-aids.png](dotio-aids.png) | Dotio's AIDS for the awake enemy nearest the player, three seconds after it was selected with LOCKED on, so the camera follows it: the velocity it wants, its trail and the neighbor cell it searched for enemies to push out of |
| [dotio-clip.gif](dotio-clip.gif) | Dotio: the player runs a square through the corridors and shoots in bursts at the nearest enemy in sight |
| [dotio-debug-clip.gif](dotio-debug-clip.gif) | Dotio's AI from a wide view, twelve seconds with every debug layer on and the menu closed. Every enemy shows what changes its velocity as arrows with a filled head, each as long as its share of the enemy's steering limit, inside the white arrow of their result. The player holds its ground and shoots back; the clip starts when an enemy has spent its ammunition and runs for shelter (RECOVER, green), and shows the reload out of sight and the return (PURSUE, then ATTACK) |
| [i4sim.png](i4sim.png), [i4sim-debug.png](i4sim-debug.png) | i4sim `4320x2400` (29 movers, 18 producers) running with the Reciprocal profile and plain A*, with Debug Mode off, and on with the LAYERS section, every part and its swatch |
| [i4sim-aids.png](i4sim-aids.png) | The same floor three seconds after the debug screenshot, with AIDS and ALL BODIES on and every other layer and SENSING off: each mover's trail and wanted velocity, and both movers of each encounter where they are predicted to touch, with the seconds until then |
| [i4sim-preview.png](i4sim-preview.png) | The launcher's i4sim still before it is scaled down: the small floor `1680x960+` (4 producers) whole, two wheel notches closer than the session frames it, with the same settings and Debug Mode off, at the first moment of its first minute in which most movers drive, without the statistics lines |
| [i4sim-clip.gif](i4sim-clip.gif), [i4sim-debug-clip.gif](i4sim-debug-clip.gif) | The same floor and settings for twelve seconds at the session's 200 ticks per second, in both views; the debug clip has the menu closed |
| [i4sim-showcase-junction-crossing-clip.gif](i4sim-showcase-junction-crossing-clip.gif), [i4sim-showcase-corridor-passing-clip.gif](i4sim-showcase-corridor-passing-clip.gif), [i4sim-showcase-corridor-recovery-clip.gif](i4sim-showcase-corridor-recovery-clip.gif), [i4sim-showcase-predictive-passing-clip.gif](i4sim-showcase-predictive-passing-clip.gif), [i4sim-showcase-h-crossing-clip.gif](i4sim-showcase-h-crossing-clip.gif), [i4sim-showcase-make-way-clip.gif](i4sim-showcase-make-way-clip.gif) | The six i4sim [showcase scenes](../../labs/i4sim/blueprints/README.md#showcase-scenes), each one full cycle in Debug Mode at 200 ticks per second, so each lasts as long as its scene's cycle |
| [evo-preview.png](evo-preview.png) | The launcher's Evo still before it is scaled down: the launcher's meadow (seed 42, a tribe per school) 20 seconds after its start, five wheel notches closer than the session frames it, so the red, blue and gold creatures, the green food and the rocks can be told apart in the still, without the statistics lines |
| [evo-meadow-clip.gif](evo-meadow-clip.gif), [evo-maze-clip.gif](evo-maze-clip.gif) | Red Demo, blue Dotio and gold i4sim descendants forage and reproduce in two habitats; a pale circle marks a creature that calls. Both runs use seed 1 and show 96 simulated seconds in about 12 seconds. |
| [evo-hunters-clip.gif](evo-hunters-clip.gif) | A meadow run with seed 1, all three schools and eight hunters schooled at Demo: hunters are rings around a dark core, and a pale circle marks a creature that calls. It shows 120 simulated seconds in about 12 seconds. |
| [evo-camps-clip.gif](evo-camps-clip.gif) | The launcher's meadow with camps: seed 42, all three schools, eight hunters schooled at Demo and `--settle`. Camps appear, fires are lit, and huts, fields and carts follow. It shows 480 simulated seconds in about 12 seconds. |
| [evo-brain-clip.gif](evo-brain-clip.gif) | A maze run with seed 1 and the i4sim school, with the senses and neural activations of the selected creature visible. It shows 40 simulated seconds in about 10 seconds. |
| [kinetra-lab-v0.2.0-thumbnail.png](kinetra-lab-v0.2.0-thumbnail.png) | The README's picture of the newest video, linked to [the video of `v0.2.0`](https://youtu.be/CdoDxhUaR70): its YouTube thumbnail (`tools/capture/releases/v0_2_0/thumbnail.py`) at 1280 × 720, with a play button and *Watch on YouTube* added |
| [kinetra-lab-tour-thumbnail.png](kinetra-lab-tour-thumbnail.png) | The picture of the full tour, the [YouTube video](https://youtu.be/ou5pp4i-V_s) of `v0.1.0`, which the README showed until `v0.2.0`: four moments of the video (Demo, Dotio, i4sim and Evo) in a 2 × 2 mosaic at 1280 × 720, with a play button. A picture and not the video, because GitHub plays a video in a README only as an uploaded attachment of at most 10 MB on a free plan |
| [2026-11-26-i4sim-stall-inspector.png](2026-11-26-i4sim-stall-inspector.png), [2026-11-27-hud-error-style-hud.png](2026-11-27-hud-error-style-hud.png), [2026-11-27-hud-error-style-menu.png](2026-11-27-hud-error-style-menu.png), [2026-11-27-hud-error-style-no-catalog.png](2026-11-27-hud-error-style-no-catalog.png), [2026-11-27-i4sim-make-way.png](2026-11-27-i4sim-make-way.png), [2026-12-02-dotio-maze-shuffle.png](2026-12-02-dotio-maze-shuffle.png), [demo-agent-inspector.png](demo-agent-inspector.png), [dotio-agent-inspector.png](dotio-agent-inspector.png), [i4sim-agent-inspector.png](i4sim-agent-inspector.png) | Screenshots that design documents in the [wiki](https://github.com/SMB-M87/Kinetra-Lab/wiki/Design-documents) show, taken by hand for their pull requests and named by date or by what they show. They record that moment and are never refreshed; a new one goes here too, not next to its design document |

## Capture details

- **Rendering.** SDL's offscreen driver with software Mesa, read back through the Runtime's frame read-back; no window decoration.
- **Sizes.** Screenshots 1920 × 1080, the launcher previews of Demo and i4sim 960 × 540: twice the 480 × 270 still the launcher embeds, and a smaller window, so the shapes are larger than in a full screenshot scaled down. Dotio's preview is 1920 × 1080 and zoomed in instead, because Dotio's HUD keeps its size in pixels and would cover much of a smaller window. Clips are rendered at 960 × 540, so small text stays legible, and play at 15 frames per second: four seconds for Demo's Terrain and the Dotio gameplay clip, eight for Gravity and Doorway, thirty-two for Maze, until the player has arrived, until the groups turn back for Demo's other shared-turn showcases, twelve for Chaos, Fleet and Swarm, twelve for the Dotio debug clip and the i4sim clips. An i4sim showcase clip lasts one cycle of its scene instead, which the tool measures before recording, so the GIF loops as the application repeats the scene. There is no size budget per GIF (the user's choice of 2026-11-24).
- **Sessions.** Created as the bundled launcher creates them, with seed 42, 48 Demo agents and Dotio on Medium. The debug scenes open the debug menu with Shift+Ctrl, which in Dotio also switches Debug Mode on. Every step advances 1/60 s, so the statistics show 60 frames per second. Demo's Terrain runs 2 s before a capture and Dotio 8 s, for its enemies to arrive. Demo's other scenarios and the showcase scenes start at once, as after a choice on Demo's LEARN page or i4sim's SHOWCASE page.
- **Dotio's player.** Scripted against the world of the running session, so it reacts to the enemies it meets: it aims at the nearest enemy on screen that a bolt can reach, with no wall or crate in between, ahead of one that moves, and holds fire without one. A screenshot is taken while it shoots at an enemy. The preview turns DEBUG MODE on in the settings panel, which lets the wheel zoom, and zooms in eight notches. The debug clip zooms out nine wheel notches and waits, without firing, until an enemy enters Recover (60 s at most).
- **i4sim's settings.** The scripts choose PROFILE RECIPROCAL and PLANNER A* in the debug menu's MOTION section before Space; the traffic policies stay off. The clips show the twelve seconds of the floor's first 150 s in which most movers drive, which the tool finds in a headless run before it records; the screenshots are taken halfway through them. Why this floor and these settings is in the [design document](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-19-credible-media-clips#decisions).
- **GIFs.** One palette per clip without dithering, and only the changed rectangle per frame; about 5.1 MB for the six clips of the normal and debug views, 6.6 MB for the ten Demo scenario clips (Chaos alone 1.7 MB), and 2.8 MB for the six showcase clips.
- **Evo's GIFs.** The recorder supplies the 640 × 400 frames. The gallery encodes them at 10 fps with a 64-color palette and no dithering. The four clips are about 7.9 MB together: a pale circle around every creature that calls changes much of each frame.
- **Reproducibility.** A refresh gives the same files, Dotio's included: its randomness comes from the seed since roadmap phase 6 ([Dotio restructuring](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-21-dotio-restructuring)) and it pushes an enemy out of its neighbors in pool order ([Dotio captures](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-reproducible-dotio-captures)), and every captured session runs each tick that falls due instead of what its wall-clock tick budget allows, so a busy machine changes nothing ([reproducible captures](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-reproducible-captures)).
- **What each script does** is in the [capture tool](../../tools/capture/README.md#how-it-works).

## Which captures a change makes stale

The capture script scales `demo-preview`, `dotio-preview`, `i4sim-preview` and `evo-preview` down to the launcher's stills. If the requested scenes include `launcher` or `ui-launcher`, it rebuilds the capture tool after updating the stills and records those scenes with the new images.

Captures are refreshed only when the user asks ([Lab's rule](../../.agents/README.md#documentation-in-lab)), not by every change that alters what they show. A [version](../../tools/release/README.md#making-a-version) is such a moment: its second step refreshes what the changes since the version before made stale. Then refresh the captures of every row the change touches and commit no other: a refresh on another machine can change a few pixels of a GIF without a reason, through another Mesa or ffmpeg. The shared-UI GIFs of Kinetra's README have their own [table](../../external/Kinetra/docs/media/README.md#which-gifs-a-change-makes-stale).

| A change to | Makes stale |
| --- | --- |
| Demo (`labs/demo/`): its scene, drawing, rows or tuning | `demo`, `demo-debug`, `demo-aids`, `demo-preview` with `launcher`, `demo-clip`, `demo-debug-clip`, and the `demo-<scenario>-clip` of each scenario it changes (Gravity to Swarm); its scenario list also `launcher-demo-scenarios` and `launcher-demo-learn` |
| Dotio (`labs/dotio/`) | `dotio`, `dotio-preview` with `launcher`, `dotio-debug`, `dotio-settings`, `dotio-aids`, `dotio-clip`, `dotio-debug-clip`; its difficulties also `launcher-difficulty` |
| i4sim (`labs/i4sim/`, its blueprints) | `i4sim`, `i4sim-debug`, `i4sim-aids`, `i4sim-preview` with `launcher`, `i4sim-clip`, `i4sim-debug-clip`; a showcase blueprint its `i4sim-showcase-*-clip`; a change to how every mover moves, such as steering or the motion step, all six showcase clips |
| Evo's maze | `evo-maze-clip`, `evo-brain-clip` |
| Evo's brain inspector | `evo-brain-clip` |
| Evo's schools, world or drawing | `evo-meadow-clip`, `evo-maze-clip`, `evo-brain-clip`, `evo-hunters-clip`, `evo-camps-clip` when they show the change; `evo-preview` with `launcher` |
| Evo's hunters or calls | `evo-hunters-clip`, `evo-camps-clip` |
| Evo's settling: material, camps, crafts, diligence | `evo-camps-clip` |
| The launcher's registrations (`launcher/`) | `launcher`, `launcher-demo-scenarios`, `launcher-demo-learn`, `launcher-difficulty`, `launcher-evo`, `launcher-evo-habitats`, `launcher-evo-schools` |
| Evo's school records or what its schools report (`evo::school_summaries()`) | `launcher-evo-schools` |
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

The tour video has its own script, because it renders for some forty minutes. A video for publishing comes from the [*Tour* workflow](../../.github/workflows/tour.yml), which runs the same script on a runner and attaches the result to a release, where a phone can download it ([versions](../../tools/release/README.md#versions)). A local render is for looking at the tour while changing it:

```sh
cmake --build --preset graphics --target kinetra_capture
tools/capture/setup_voice.sh     # once: the voice model and its package, into .docs/voice
tools/capture/capture_tour.sh    # --version v0.1.0 names the release in the title and description
```

It needs ffmpeg with libx264 and Python 3, and writes into `.docs/`, a folder Git ignores:

| File | What |
| --- | --- |
| `.docs/kinetra-lab-tour.mp4` | The video: H.264 with `yuv420p` and MP4 fast start, for broad playback support, with the generated voice as AAC |
| `.docs/kinetra-lab-tour-title.txt`, `.docs/kinetra-lab-tour-description.txt` | The texts for the upload; the description holds the chapter list with the times of this render |
| `.docs/kinetra-lab-tour-transcript.json` | The chapters and spoken lines the texts and the voice were made from |

The video goes to YouTube and not into the repository, where every render stayed in the history of each clone (the user's decision of 2026-11-23; `.gitignore` keeps `*.mp4` out). Then it runs `tools/capture/tour_thumbnail.sh`, which writes `kinetra-lab-tour-thumbnail.png` here from the new video; run that script alone to refresh only the thumbnail, from a video in `.docs/` that `capture_tour.sh` rendered or from a video passed as its first argument. Two renders give the same frames, Dotio's chapter included ([Dotio captures](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-reproducible-dotio-captures#verification)).

Before uploading it, look at frames from every chapter and listen to it: a click that went wrong shows as a scene that does not match its caption or its voice. Look at the thumbnail too: its four moments are fixed times in the tour, so a changed chapter can move another scene into a tile. The video is uploaded by hand when the user asks for a new one, from the workflow's release: the title and the description are pasted from its page or from the two text files, and YouTube makes its chapters from the list in the description. Then replace the YouTube link in the README and in the thumbnail's row above. `capture_tour.sh --silent` renders the picture alone, for a trial ([how the tour is made](../../tools/capture/README.md#the-tour-video)).
