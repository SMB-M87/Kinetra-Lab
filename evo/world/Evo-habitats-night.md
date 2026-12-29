# Hunters, night and calls in Evo

Three things make life in Evo less peaceful, or could make it more social. Hunters eat grazers. At night a whole pack of them walks in. And every creature can call out, which others hear, though nobody has told them what a call means.

## Table of contents

- [Hunters](#hunters)
- [Night and day](#night-and-day)
- [Calls](#calls)
- [Deaf and mute lines](#deaf-and-mute-lines)

[Habitats](Evo-habitats) · [Evo](Evo) · [Documentation index](Home)

## Hunters

A hunter has the same body and the same kind of brain as a grazer. The difference is what it is drawn to: not the nearest food, but the nearest grazer it smells. A creature that once learned to walk to a point therefore walks to its prey without another lesson.

When a hunter touches a grazer, the grazer dies and the hunter gains 0.6 units of energy. A child costs it 2, so it takes four catches to pay for one, and living costs energy as well. A hunter eats no food from the ground. It breeds, ages and starves by the same rules as a grazer.

Every creature senses hunters separately from other bodies, in eight directions. But the labs' creatures that Evo's first brains learned from never met a hunter, so a new grazer does not know what to do about one. If fleeing comes, it comes from evolution.

You add hunters with `--hunters NAME`, where the name says which lab's pupil they are copies of; there are eight unless `--hunter-count` says otherwise. When fewer than two are left, a new one walks in.

## Night and day

The launcher's [four starts](Evo-habitats-regions#four-starts) in the large world, ONE LINE, MAZE, RIFT and RIVER, all have nights. OPEN WORLD has none. Four minutes of day are followed by one minute of night, over and over. At nightfall a pack of hunters walks in from the edge of the world, and at dawn whoever is left of the pack leaves.

The pack grows with the family it comes for. Each living grazer adds a hunter with a chance of one in six, with at least one and at most eight in all. A family of twelve can expect two. `--night-pack N` fixes the number instead, and in LAB a [slider](Evo-rules) does so while the world runs.

The hunters of the night are visitors: they pay no energy and have no children. What keeps them off is what keeps off every hunter, the light of a burning fire or the doorstep of a hut ([settling](Evo-settling#the-first-fire)). That gives a young tribe a deadline: find fire before the first night. The option `--night unsheltered` removes that protection, to measure what it is worth.

Every other night is moonlit. The moon only changes what you see, never a rule.

A few details for whoever builds on this:

- The clock counts whole ticks from the start of the world, so day and night fall at the same moment on every computer (`World::night_clock()`).
- The pack are mutated copies of the hunter stored with the release's open world. A hunter you release by hand does not belong to the pack and stays at dawn.
- A world with nights has no other hunters and no newcomers among them. Its food comes in pieces, not from [plants under a star](Evo-bodies-and-ecology-plants), because a hunter that leaves would carry energy out of the books.
- The chronicle notes at each nightfall whether a tribe has a fire burning, and when the night took a tribe's last grazer.

In the lab's own program a world of one founder (`--one-founder`) has nights by itself, unless you give it hunters or plants; `--night on` adds them to other worlds and `--night off` removes them.

## Calls

Besides steering, every brain has a third output: how loud to call. Above zero the creature calls. Everyone within 12 units hears the loudest call that reaches it, as a direction and a loudness that falls with distance. Hunters hear calls too. Calling at full loudness costs 0.03 units of energy per second, half of what being alive costs.

A call has no meaning. The teachers do not call, so school does not touch this part of a brain, and it starts out random. What a call comes to mean, if anything, is left to evolution. A creature hears at its next decision what was called at the last one, and it remembers who it heard, which is how the window can draw a line from a caller to its listeners.

In a world with bonds you can ask for one exception: creatures then [call to a friend that is away](Evo-family-and-bonds-acts#calling), and hear family and friends before strangers.

## Deaf and mute lines

Is calling worth anything? To find out, Evo can take a sense away from a whole line of creatures without touching a gene. `--handicap deaf` takes its hearing, `--handicap mute` its voice. A child inherits this like its tribe. In a [duel](Evo-schools-and-duels#codes-duels-and-tournaments) only the second creature's line is handicapped, so you can let a creature fight its own deaf twin. In any other run every creature is.

The outcome so far is sobering: calling does not die out, and brains come to lean on what they hear, but a line that never heard does as well. What could give a caller a reason is still open, for instance food that takes more than one creature to open. The [findings](Evo-findings) hold the measurements, and those of hunters and nights.
