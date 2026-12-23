# Look and sound of the skatepark

The park is concrete, asphalt, wood and metal in the light of a low sun, with paint on its ramps, trees and houses around it, and a sound for what you roll on. All of it is made by code: there are no picture files and no recordings. This page tells what you can choose, how the look and the sound are made, and which limits keep it running on a phone.

## Table of contents

- [What you can choose](#what-you-can-choose)
- [When the picture is slow](#when-the-picture-is-slow)
- [The camera](#the-camera)
- [Materials](#materials)
- [Murals and wear](#murals-and-wear)
- [Around the park](#around-the-park)
- [Light and shadow](#light-and-shadow)
- [Sound](#sound)
- [The budget](#the-budget)
- [Common changes](#common-changes)
- [Tests](#tests)

[Riding the skatepark](Skatepark-riding) · [Skatepark](Skatepark) · [Documentation index](Home)

## What you can choose

Four rows in the settings change the picture and never the ride:

- **HOUR** sets the sun: 08, 12, 17 or 20. The park opens at 17. A low sun shows the shape of the ramps, and at 20 the windows of the houses are lit.
- **DETAIL** says how many pixels the park is drawn with. FULL draws every pixel, MID three quarters of the width and of the height, and LOW half of each. The words and buttons stay sharp, and edges stay [calm](https://github.com/SMB-M87/Kinetra/wiki/Engine-ui-camera-views-lit-resolution#what-it-does-to-the-picture), because each pixel still looks for them four times.
- **SHADOWS** are FULL, HALF or OFF. HALF draws them coarser and takes less memory.
- **FINE GRAIN** draws the small grains of concrete, asphalt, wood and metal, which costs work for every pixel. On the ground it no longer shows at MID and LOW, because a grain is then smaller than a drawn pixel.

A phone should get the lighter version without anyone looking for it. So the first input decides: if it is a touch, SHADOWS goes to HALF and FINE GRAIN off. That happens once, and whatever you choose afterwards stays. The four rows start afresh each time you open the lab, and [WATCH](Skatepark-watch) shares them with the ride.

## When the picture is slow

The number of pixels costs the most, and the kind of device does not say how fast it is. So the lab measures how long frames take, and lowers DETAIL by itself when they stay slow. The strip then says "Slow picture: DETAIL is now LOW".

It looks at the median of a *window*, which lasts at least 2 seconds and 12 frames, so one hitch never counts. Two slow windows in a row lower the picture:

| Median of a frame | What happens |
| --- | --- |
| Over 30 ms | One step down |
| Over 45 ms | Straight to LOW |
| Over 47 ms while the [soft shade](#light-and-shadow) is still being worked out | Straight to LOW; anything faster waits until the shade is done |

It never goes up again to try, because the picture would flicker between two levels. There is one exception. If LOW is not at least 15% faster, fewer pixels do not help this device. The level from before then comes back, the strip says so, and the lab leaves DETAIL alone.

Choose a level yourself, and it stays for the session. Only frames that show the park in 3D count, so not the map, the settings or the list of parks. Replays, captures and tests always keep their picture. The rules are in [picture_detail.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/src/picture_detail.cpp), without a clock or a window.

Know its limits:

- **The numbers are a trial.** Only drawing in software in a browser was measured, where LOW is more than twice as fast as FULL. No phone or graphics card was.
- **Saving a GIF makes frames slow,** and those count too.
- **With keys or a controller you cannot fix the level that is already shown.** Choose another one first, and then go back.
- **On a screen narrower than 372 pixels** the buttons BUILD and WATCH lie over the graph of FRAME TIMES.

## The camera

It hangs 4.5 m behind the board and 2.4 m above it and looks a little ahead. That way you see the board and the next obstacle together. Above 1.7 m/s it turns to where the board goes; below that it holds its direction, so that rolling back down a ramp does not spin the picture. It never enters the concrete.

With speed the lens widens, up to 10 m/s, and that is how you feel fast without a shaking picture. [Calm mode](Shared-look#calm-mode) keeps the lens still. After a restart or a fall the camera cuts to its new place instead of flying there.

## Materials

Every part is drawn from the [solids](Skatepark#from-parts-to-solids) the wheels touch, in the [material](https://github.com/SMB-M87/Kinetra/wiki/Engine-ui-camera-views-lit-materials) of its surface. The grain of wood and metal runs along the part, so a rail shines along its length whichever way it is turned.

Flat ground is divided into slabs of at most 3 m; on asphalt they alternate between two shades. Without marks on the ground you could not see how fast you go.

## Murals and wear

A *mural* is a painting laid onto a surface. There are nine, painted by `murals.cpp` into one image of 1024 by 1024, because one image is one texture for the whole park. `paints.cpp` says which part carries which:

- wide slopes a ribbon, narrow quarters a sunburst, narrow banks and kickers chevrons;
- the floor of the bowl, the underside of the board and the middle of a large piece of asphalt one of their own;
- ledges, pads and the ledge and bench of a funbox blocks on their sides and wax on top;
- the coping of quarters and the straight sides of the bowl worn paint.

The last two show where riders grind.

## Around the park

`surroundings(park)` puts three rings of trees and one ring of houses around any park. The places come from a fixed seed, so the same park always has the same neighborhood. The map shows them too.

What you see is what you hit: trunks and walls are solid. The grass around the park goes on for 600 m. Only past its end do you fall, and get up in the park.

## Light and shadow

The sun [casts shadows](https://github.com/SMB-M87/Kinetra/wiki/Engine-ui-camera-views-lit-shadows) in two parts. That of the park is kept between frames, and that of the board and the rider is drawn anew each time. You read your height in the air from the shadow of the board. So where there is none, a soft spot under the board takes its place: with SHADOWS off, and on a device that refuses to make the shadow maps. Such a refusal shows only once a frame has been drawn, so there the spot appears from the next frame on.

Under an edge it is darker, because less of the sky reaches there. Working that out for the whole park takes seconds. It is spread over many frames, about 1.5 milliseconds in each, so this soft shade appears only after you have ridden for a while. After a change in [BUILD](Skatepark-build) only what stands within 6 m of it is worked out again.

## Sound

| You hear | When |
| --- | --- |
| Rolling | While wheels touch the ground; louder and brighter with speed, and different on each surface |
| A pop | At the moment you jump |
| A landing | After more than 0.08 seconds in the air; louder when it is harder |
| The start of a grind | When the board catches an edge |
| Grinding | While it slides: a bright hiss on metal, a low scrape on stone |
| A fall | At the moment you fall, in place of the landing |

Rolling and grinding are two [held tones](https://github.com/SMB-M87/Kinetra/wiki/Engine-runtime-sound#holding-a-sound) that `RideSound` keeps for the whole ride and changes in every frame. So one surface goes over into the next without a click. Rolling follows the speed along the ground: a standing rider who crouches makes no sound. Pause, the settings, explain mode and BUILD silence both tones. As in [every lab](Shared-look#sound), the ride never learns that there is sound.

## The budget

The park has to run on a phone, also with eight riders in it. A test counts one such frame and refuses more than 40 draw calls, 150,000 triangles or 16 MiB. The frame is nearly full: at the last count fewer than 1,000 triangles were left. So something new has to take the place of something else, or share a shape that is already drawn. A park you build yourself may hold [at most 124,000 of those triangles](Skatepark-build#how-full-a-park-can-be), and [WATCH](Skatepark-watch#how-many-riders) shows fewer riders in a large one.

One rule is easy to break. **Every mesh of the surroundings must be wider than the haze, 320 m.** The engine leaves such large meshes out of the park's shadow picture. A smaller one would be included, the picture would have to cover more ground, and all shadows in the park would become coarse. That is why all trunks together are one mesh, and all roofs another.

## Common changes

**Change a color, a material or an hour.** They are all in [look.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/include/skatepark/look.h), and so are the distances of the camera.

**Add a mural.** Add it to `Art`, give it a place in the image and paint it in [murals.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/src/presentation/murals.cpp), and say in [paints.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/src/presentation/paints.cpp) which part carries it.

**Change a sound.** The tone of each surface and every effect are at the top of [ride_sound.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/skatepark/src/presentation/ride_sound.cpp).

## Tests

`look_tests.cpp` checks murals, grain and surroundings without a window, `picture_detail_tests.cpp` when DETAIL goes down, `ride_sound_tests.cpp` the sounds, and `presentation_tests.cpp` the settings and the budget in a drawn picture.

```sh
ctest --preset dev -R '^kinetra_skatepark(_play)?:'
ctest --preset graphics -R 'kinetra_skatepark_graphics'
```
