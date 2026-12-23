# Why Evo's world and its bodies work this way

The world of Evo must be interesting to watch, give the same result on every computer, and stay comparable with last month's measurements. Those wishes pull in different directions. This page tells how the choices about places, bodies, hunters and energy settle it.

## Table of contents

- [The world of the release](#the-world-of-the-release)
- [Space, crowds and speed](#space-crowds-and-speed)
- [Bodies that weigh something](#bodies-that-weigh-something)
- [Hunters and patches](#hunters-and-patches)
- [One line's sparse meadow and its nights](#one-lines-sparse-meadow-and-its-nights)
- [An ecology with closed books](#an-ecology-with-closed-books)

[Evo: decisions](Evo-decisions) · [Documentation index](Home)

Subpages: [Ground and seasons](Evo-decisions-world-ground) · [Carcasses and growing children](Evo-decisions-world-carcasses)

The longer reasons are in the [decision log](History-evo-decision-log). How it works is in [habitats](Evo-habitats) and [bodies and ecology](Evo-bodies-and-ecology).

## The world of the release

Every release carries one open world that everybody sees the same way, and that goes on in the next release.

- **It has one seed, 4**, whatever seed the launcher uses. Of seeds 1 to 12 it was the one on which the four tribes lived together [longest](Evo-findings-schools#the-world-of-the-release).
- **Each habitat's school founds a tribe of the same size**, so the color of a creature tells where its line was trained and no school starts ahead.
- **It is stored after ten simulated minutes each time.** That is about thirteen generations, enough to see a change, and a fixed step keeps releases comparable.
- **A restart goes back to the stored moment.** Founding a new world would leave the one the release is about.
- **It lives under the reader's rules, except for its shape.** Habitat, size, settling, tools, patches and layers come from the file, because its contents were made in them. The rest is today's.

## Space, crowds and speed

**Rocks stay a creature's width apart**, from each other and from the walls. Otherwise a creature that is pushed out of one rock can land inside the next.

**Finding neighbors goes through an index that changes nothing.** Comparing every creature with every other made a tick cost the square of the population. The index (Kinetra's `PointIndex`) gives the same matches in the same order, so every result stays equal to the last bit, and old recordings prove it. What all creatures look up is gathered once for all of them, as a list that is a little too long and that the original test then filters.

**A thousand creatures run at 36 times real time, and it stops there.** The goal was 50. The savings that are left would change what a creature senses or how bodies part, and with it every stored world and measurement. That trade is the user's to make. The speed table lets a world grow with its population, so that a creature has as many neighbors as in the game itself.

## Bodies that weigh something

**Bodies part after everyone has moved.** Creatures that walk through each other show nothing of a crowd. Overlapping pairs are pushed apart by Kinetra's collision rules, without bounce and friction: a crowd presses together as people do. Doing it afterward keeps one creature's decision independent of the order. A tick makes at most four passes: one left a pressed crowd overlapping by 0.37 of a body's width, four by 0.058, and a fifth costs more than it gives. A push counts as a step, so rocks and walls stop it. `--no-bodies` switches all this off, to compare with recordings from before.

**Every cost follows from mass.** Mass grows with the square of size, and a body burns energy by Kleiber's law, mass to the power 3/4, as measured across real animals. At size 1 every factor is exactly 1, which is why the older measurements still hold. A long body is faster ahead and slower to turn, but touches, eats and senses as a round one; a contact in the shape of a capsule was more than this needed. Senses reach as many body radii as before, so a large body sees farther and pays for it by burning more. Sizes stay between 0.5 and 2, to fit the lanes of the maze.

**Movement has two kinds.** `glide` pushes a creature up to a hard top speed. `body` has drag, a heading and a limited turn rate, so it has momentum. Both read the same two outputs of the brain, "accelerate forward" and "to the left", and a body does what it can of that. So a school teaches both the same. A world that the program founds uses `body`. The settings type itself (`WorldSettings`) and the schools still say `glide`: only the world was measured with bodies, and changing the type would have altered every recorded run built from it.

**Look and rule stay apart.** Hue and pattern drift freely and no rule reads them. The window draws a creature in its own hue inside a rim of its tribe's color, so a tribe stays recognizable. The step of a turning body is a mechanism and lives in Kinetra; how genes set its limits (`BodyScale`) is Evo's rule.

## Hunters and patches

**Hunter is a role a line inherits, not a gene that drifts.** Otherwise a child could switch halfway and a tribe's count would mix both kinds. A hunter's goal is its nearest prey, so all it learned at school about reaching a goal still works. Creatures sense hunters in sectors of their own: that is the least a grazer needs to learn to flee.

**A catch gives 0.6 units of energy.** At 2 the hunters [emptied the meadow](Evo-findings-calls#hunters). Hunters have a rescue of their own, which keeps their line alive without filling the meadow with grazers.

**A patch of food wilts and sprouts elsewhere.** A patch that stayed would be camped on for good. One that moves keeps the question alive where the food is, which is the news a call could carry. For the same reason `--patches` shortens smell to sight and lets calls carry farther: normally a creature smells food from farther than it can hear.

## One line's sparse meadow and its nights

A world that starts from one creature needs a small family you can follow. With the ordinary food, one grazer became some 170 within four minutes. So ONE LINE starts with 60 pieces of food, grows 2 a second and holds at most 160 (`one_line_food_per_second` and its neighbors). The start must be rich and the regrowth slow: a meadow that was sparse from the first second [lost most lines](Evo-findings-line#a-sparse-meadow-for-one-line).

Its nights give fire a purpose. A day lasts 240 seconds and a night 60, and the hunters of the night leave at dawn. The size of the pack is drawn, one chance in six for each living grazer, with at least one and at most eight. A pack that grows with the family makes the first night gentle and the second a [real test](Evo-findings-night). Nights alternate between moonlit and dark; the moon changes no rule.

## An ecology with closed books

In the default ecology, `pieces`, food appears from nowhere. With `flow`, a star feeds plants, plants bear fruit, and everything that dies returns to the soil. It is an option because it [changes the story](Evo-findings-options#flow) the release tells.

**Nothing may appear or vanish.** Nutrients are counted in whole grains and energy outside the bodies in small whole units, so the books must balance *exactly* on every tick, on every compiler. A creature keeps its floating-point energy; what a transfer loses in rounding is booked as heat. A test then finds a transfer that nobody booked, and not rounding. Founders, rescued creatures and the hand's food are booked as imports.

**Fruit is a piece of food like any other.** Smell, attention and eating keep their meaning, and the schools' lessons still apply. The amounts are set so that a meadow bears about as much as `pieces` gives, within 20%. A comparison then shows what the *budget* changes and not what more food does. Plants store far more than a night's fruit: with a small store the population fell from 300 to 5 every night.

**The efficiency from level to level is measured, never set.** Real ecosystems pass on about a tenth. That says something about this world only if no rule aims for it.

**Cost follows the living.** Each cell of ground is updated once a second, spread over the ticks. In the open world a square without creatures nearby sleeps: it is not updated and does not catch up, and its fruit goes back into its plants and litter. A budget of 19 pieces a second caps the whole open world's fruit, because otherwise each wanderer would wake new land that feeds more wanderers. Plants do not spread across the seam between two squares.

**Settling keeps its meaning.** Sowing puts energy into the plants of a field, and smoke makes the ground around a kiln pale. A piece out of nothing would break the books, so `flow` refuses `--patches`, and the gate of the rift opens onto plants and not onto a cache.
