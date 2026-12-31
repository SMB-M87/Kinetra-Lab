# How Evo films its own story: CINEMA

Hundreds of small lives go on at once, and the best moment is nearly always somewhere else. CINEMA gives the camera to Evo itself: it goes to a birth, a catch or a first fire, stays a while, and says in a line or two what happened. This page tells how to use it, how it chooses, why a caption says what it says, and what to keep to when you change it.

## Table of contents

- [Sit back, and take over](#sit-back-and-take-over)
- [Which moment, and how long](#which-moment-and-how-long)
- [How the camera moves](#how-the-camera-moves)
- [What a caption says](#what-a-caption-says)
- [When nothing happens](#when-nothing-happens)
- [Does filming change the world?](#does-filming-change-the-world)
- [A film that starts before the event](#a-film-that-starts-before-the-event)
- [In the code](#in-the-code)

[Playing Evo](Evo-playing) · [Evo](Evo) · [Documentation index](Home)

## Sit back, and take over

Press **C**, or **CINEMA** beside STATS. The button is lit while Evo films, in PLAY as well as in LAB. C or CINEMA stops it again.

You rarely need to stop it, because whatever you do in the world takes the camera back. Drag, zoom, tap a creature, use the hand, open STATS, press the map or change a rule: filming ends, and your press does what it always does. The camera stays where it is. Only a press on the caption does nothing more than that, so no menu opens for ground you could not see.

What is about the program and not about the world keeps CINEMA on: pause, speed, sound, SETTINGS and the debug menu, except its ZOOM row. A [card that stops the world](Evo-playing-end) appears as usual, and the scene waits with it.

The camera lets go of the creature or family you followed, and does not take it up again afterwards. It is off each time you start the program. On a very narrow window the button is left out when the top row has no room for it; C still works.

## Which moment, and how long

Every event in the world [gets a score](Evo-structure-stories#which-moment-matters-most): its drama, divided by how often the same thing has just happened. The *director* picks the best one and makes it a *scene*. A few rules keep that pleasant to watch:

- **A scene lasts at least 6 seconds and, if there is something else to show, at most 20.** These are your seconds, not the world's, so a faster run does not cut faster. They stand still in a pause.
- **Only something clearly better cuts a scene short.** It must score one and a half times what the current scene scored when it began. Measured against the faded score, nearly every scene would end after 6 seconds.
- **It varies.** A scene is not cut short for the same creature or the same kind of event. After 20 seconds the director still prefers another kind and another creature, but takes a repeat over nothing. The rule about the kind gives way first.

## How the camera moves

To a moment near the current view the camera glides in one and a half seconds; to one far away it cuts. In [calm mode](Shared-look#calm-mode) it always cuts. Then it follows the creature the story is about. When that one dies, or when the story is about a place, it stays at the spot.

The camera arrives just after the event, never before. A live window cannot know that a hunter will catch its prey, and showing a chase would mean guessing how it ends. [A film can](#a-film-that-starts-before-the-event), because it looks first.

## What a caption says

The caption stands beside its subject if it can, with a thin line to it: "Dara has a child." or "The first fire here is lit." It appears once the camera has arrived, and goes after 20 seconds if no new scene has come by then.

Every word must be true of this run, also while the world goes on. That explains some careful wording:

- **It tells the moment, not the present.** "A fire is lit" stays true when the fire is out again.
- **"First" means first in the whole world**, also if that world began long before you pressed C. It does not mean the first of a family.
- **"Bo is caught by one of the hunters"** appears when several hunters ate at the same moment. The world [does not record which one](Evo-structure-stories#what-it-cannot-know) it was.
- **A name is the one the creature had at that moment.** Who has none is "a grazer", "a hunter" or "a child".

A caption keeps its place for the whole scene, since jumping text is hard to read. It moves only when something else needs that place. When every spot beside the subject would cover a panel, such as the map on a phone, it goes to free room elsewhere in the window, and would sooner cover a name than a panel. Only when no such room is left does it lie beneath the panels, where it hides least.

## When nothing happens

A new scene needs a new event. The [open world](Evo-schools-and-duels-world) always had one in time: in 40 minutes no scene lasted longer than 20 seconds. In the [large world](Evo-habitats-regions) with one founder there were gaps of up to 30 seconds, most of all while a single creature was alive.

The camera then stays where it is and the caption disappears. Filling the gap would take a caption about something that did not happen.

## Does filming change the world?

The director only reads. It draws no random number and nothing of it is stored, so a run with CINEMA ends like the same run without it.

There is one exception, and it is the camera's, not the director's. In the open world, land is uncovered wherever a camera looks. With [`--ecology flow`](Evo-bodies-and-ecology-plants) plants grow on that land, which can change later births and deaths. Your own camera at the same places would change them in the same way.

## A film that starts before the event

The command line can [list the scenes of a run and film one of them](Evo-reference#a-film-of-one-event), from four seconds before the event. It knows what is coming because the world runs twice: once unseen, to find the scene, and once more to film it. The same start gives the same run, so the event happens again at the same tick. If it does not, the film stops with an error.

That holds only if filming changes nothing, and a camera uncovers land. So the second run has two cameras. One moves exactly as in the first run and uncovers the same land. The other only draws. Where it sees land that nobody uncovered, the film draws that land anyway, or ground would appear in the middle of a shot. With `--ecology flow` such a strip has no plants, because they grow only on uncovered land.

The window shows the same scenes as the list when CINEMA is on from the first tick and every frame takes 1/60 second. With `--ecology flow` it must also be 1280 by 800, the size the list counts with.

Before a birth the camera waits at the birthplace. If the creature of another story is born in those four seconds, the picture can jump a little.

## In the code

The parts know little of each other, so each can be changed alone:

| Part | Decides | Where |
| --- | --- | --- |
| `Director` | Which story, how long, glide or cut | [director.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/director.h) |
| `Application` | Where the camera is, and when you get it back | [application.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/application.h) |
| `caption_lines()` | The words, without a window | [captions.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/captions.h) |
| `list_scenes()`, `SceneFilm` | The list, and the second run with its own camera | [scene_run.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/scene_run.h) |
| `DocumentaryView` | The caption's place, the button | [documentary_view.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/presentation/documentary_view.h) |

What to keep to:

- **Call `Director::observe()` after every tick and `advance()` once per frame**, with the viewer's seconds, and not while the world stands still. Call `clear()` when another world begins.
- **`scene()` is null until the first story.** Its creature may be dead: `Application::scene_subject()` is then null, and `scene_place()` still tells where to look.
- **A new control that touches the world or a panel calls `give_camera_back()`.** What goes through `Commands` does so by itself. A panel's own press does not, so the session calls it.
- **A new kind of story needs its sentence** in `caption_lines()`, which the list, the film and the window share.
- **A run that lists or films scenes never stops at its end** (`stop_at_end` is off), or a line that dies out would leave its last scene unfinished.
- **The mode is a command**, [`documentary on` or `off`](Evo-reference-control#the-commands), so a recorded session replays it.

`director_tests` holds the choice and the timing, `application_tests` the camera and what gives it back, `documentary_view_tests` the words, the caption's place and the presses, and `scene_run_tests` that list, film and window agree.
