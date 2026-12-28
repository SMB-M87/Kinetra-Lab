# Keeping the skatepark fast enough for a phone

A park with shadows, trees and eight riders is a lot to draw, and a phone has to do it many times a second. This page tells what the lab does when your picture is slow, how much one frame may hold, and what to watch when you add something to the park or to the screen.

## Table of contents

- [When the picture is slow](#when-the-picture-is-slow)
- [The budget](#the-budget)
- [Words and panels](#words-and-panels)
- [Tests](#tests)

[Look and sound of the skatepark](Skatepark-look) · [Skatepark](Skatepark) · [Documentation index](Home)

## When the picture is slow

The number of pixels costs the most, and the kind of device does not say how fast it is. So the lab measures how long frames take, and lowers [DETAIL](Skatepark-look#what-you-can-choose) by itself when they stay slow. The strip then says "Slow picture: DETAIL is now LOW".

It looks at the median of a *window*, which lasts at least 2 seconds and 12 frames, so one hitch never counts. Two slow windows in a row lower the picture:

| Median of a frame | What happens |
| --- | --- |
| Over 30 ms | One step down |
| Over 45 ms | Straight to LOW |
| Over 47 ms while the [soft shade](Skatepark-look#light-and-shadow) is still being worked out | Straight to LOW; anything faster waits until the shade is done |

It never goes up again to try, because the picture would flicker between two levels. There is one exception. If LOW is not at least 15% faster, fewer pixels do not help this device. The level from before then comes back, the strip says so, and the lab leaves DETAIL alone.

Choose a level yourself, and it stays for the session. Only frames that show the park in 3D count, so not the map, the settings or the list of parks. When you let [the frame time choose the riders](Skatepark-watch-riders#together-with-detail) in WATCH, frames with extra riders do not count either. Replays, captures and tests always keep their picture. The rules are in [picture_detail.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/src/picture_detail.cpp), without a clock or a window.

Know its limits:

- **The numbers are a trial.** Only drawing in software in a browser was measured, where LOW is more than twice as fast as FULL. No phone or graphics card was.
- **Saving a GIF makes frames slow,** and those count too.
- **With keys or a controller you cannot fix the level that is already shown.** Choose another one first, and then go back.

## The budget

The park has to run on a phone, also with eight riders in it. A test counts one such frame and refuses more than 40 draw calls, 150,000 triangles or 16 MiB. The frame is nearly full: at the last count fewer than 1,000 triangles were left. So something new has to take the place of something else, or share a shape that is already drawn. A park you build yourself may hold [at most 124,000 of those triangles](Skatepark-build#how-full-a-park-can-be), and [WATCH](Skatepark-watch#how-many-riders) shows fewer riders in a large one.

One rule is easy to break. **Every mesh of the surroundings must be wider than the haze, 320 m.** The engine leaves such large meshes out of the park's shadow picture. A smaller one would be included, the picture would have to cover more ground, and all shadows in the park would become coarse. That is why all trunks together are one mesh, and all roofs another.

## Words and panels

Buttons, the strip and the touch controls are panels with words on them. The engine draws panels and words in two different ways, and each change between the two costs a draw call. Drawn one button after another, a screen takes dozens.

So Skatepark draws all panels first, and the words wait in `ScreenWords` ([screen_words.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/presentation/screen_words.h)) until the end of the frame. In RIDE, WATCH and BUILD that makes **two draw calls for the whole screen**, besides those of the park. The open settings, the list of parks and the graph of FRAME TIMES take more, because the engine draws those in functions of its own.

When you add a button or a strip:

- **Draw it with `draw_button` or `draw_strip` from that file,** and pass on the `ScreenWords` of the frame. The engine's own functions give the same picture, but bring the extra draw calls back.
- **Call `make_way` before you draw any other panel.** Words that wait would otherwise end up on top of a panel that covers them. It draws the covered words first, which costs two draw calls, and only while something overlaps.

What this saves on a real phone was not measured, only the number of draw calls.

## Tests

`picture_detail_tests.cpp` checks when DETAIL goes down, without a window. `presentation_tests.cpp` counts the budget in a drawn picture. `screen_draws_tests.cpp` counts the draw calls of the screen at four sizes, and compares its pixels with those of the engine's own drawing.

```sh
ctest --preset dev -R '^kinetra_skatepark:'
ctest --preset graphics -R 'kinetra_skatepark_graphics'
```
