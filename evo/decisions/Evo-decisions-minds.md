# Why Evo's brains and schools work this way

A creature in Evo gets what it knows in two ways: from a school before the world starts, and from generations of selection inside it. Most choices on this page keep those two apart, so that each can be measured. The rest keep old brains usable when a new idea is added.

## Table of contents

- [Learning from the other labs](#learning-from-the-other-labs)
- [A habitat as a school](#a-habitat-as-a-school)
- [Extra lessons that stay off](#extra-lessons-that-stay-off)
- [A brain of a fixed shape](#a-brain-of-a-fixed-shape)
- [Genes beside the brain](#genes-beside-the-brain)
- [Minds, attention and reward](#minds-attention-and-reward)
- [Calls](#calls)

[Evo: decisions](Evo-decisions) · [Documentation index](Home)

The longer reasons, and choices that were later replaced, are in the [decision log](History-evo-decision-log). How it all works is in [schools and duels](Evo-schools-and-duels) and [minds](Evo-minds).

## Learning from the other labs

A creature that starts with a random brain finds little food. The agents of the other labs already know how to reach a goal without bumping into each other, so Evo lets its creatures copy them.

**Teacher and pupil see the world in the same terms.** One type, `Sensor`, describes a sensing body for both. If the school saw things a little differently from the meadow, a pupil would learn an answer to a question it never gets. The senses have no units: distances are shares of a sensing radius, speeds shares of a top speed, all seen from the body itself. The labs use different lengths and speeds, and this makes their lessons comparable.

**Teachers are watched live, from outside.** `kinetra_evo_school` runs the other labs and looks on. No lab needs a change for it, and no file with lessons can go stale. The price is that lessons change when a lab changes, so no test pins them to exact values. Watching every course of every lab takes about 5.7 seconds in a Release build, too little to be worth a build step.

**Every situation counts once.** A curriculum draws a subject first, such as one scenario or one difficulty, and then a lesson from it. If it drew from all lessons at once, a crowded scene with hundreds of agents would drown a scene with two.

## A habitat as a school

A maze has no teacher to imitate. What it rewards is having children, so its school is evolution itself: a class lives in the habitat for a while, and the living grazer with the most children graduates. The best fed or the oldest would only show a moment's luck. A class is close kin, so there is one graduate per class, and eight classes give eight lines.

**The exam asks two questions.** A duel asks who takes over the habitat, a foraging trial who finds more food alone. Both are held on seeds 101 to 103, which no class grew up on, and both read the graduate back from its creature code, because that code is what a later world starts from. The result is stored next to the codes. A graduate that [loses every duel](Evo-findings-schools#habitat-schools) stays: choosing by the exam would make every school look good.

**A duel has no rescue and starts from exact copies.** Copies start both sides equal, and without rescue, dying out means losing. The score is living creatures per founder, so that 8 hunters can be compared with 24 grazers.

**All four habitats use the same course, without settling.** One course makes them comparable. Know-how and diligence are not part of a creature code, so a class that learned to build could not pass it on.

**No test requires a stored school to be good under today's rules.** The open world carries on with the brains of the release before it, also when rules have changed. Hold the schools again only after everything has landed that changes a brain's inputs, its outputs or the school: it takes about eight minutes and changes every graduate, the stored open world and the fingerprints recorded from them.

## Extra lessons that stay off

Three ways to teach more were built, measured and left as options. A matrix of variations on each scene (`--school-cells`) and a teacher of flocking birds (`--school-boids`) both made pupils worse on the exam and lost duels. Teaching attention from a lab's debug view (`--school-debug-layers`) did teach attention, but Demo's pupils lost 16 of 18 duels with it. The [numbers](Evo-findings-options#school) are with the other options.

The flocking *rules* are Kinetra's. The scene and its lessons are Evo's, and belong to Demo's curriculum because Demo is the lab about steering.

## A brain of a fixed shape

**There is no fitness function.** Who eats and breeds, stays. That makes Evo a world to watch and not an optimizer.

**The network does not grow.** With a fixed layout, a school can teach it by gradient descent and two brains can be compared gene by gene. A network that grows, as in the NEAT method, would give each creature a layout of its own and change every file format.

**What a creature learns in its life is not inherited.** Learning changes the brain it decides with; its children get the brain it was born with. Learning by imitation (`--imitation`) and from reward are choices of a run and not genes, for the same reason: evolution and learning can then each be switched off to see what the other does.

Brain and genome live in Lab and not in Kinetra as long as Evo is their only user.

## Genes beside the brain

A body, a temperament and a mutation rate are numbers *beside* the brain. The brain keeps its layout, so every code, school and stored world still reads. Each new gene starts at the value that gives the world without it, draws from a random stream of its own, and does not drift unless an option turns it on. A recorded run therefore proves that a new gene changed nothing by itself.

- **Temperament** scales three thresholds: boldness the sight of a threat, curiosity the chance to explore, sociability the distance from home. A founder and a code carry it, because it belongs to a line.
- **Diligence** stays out of codes. The settling measurements rest on founders taking its default.
- **Mutation** has two factors, each a multiple of the world's own rate, so a world with mutation 0 stays without mutation. With `--evolve-mutation` a birth multiplies them by a random step in which halving and doubling are equally likely; without selection they go nowhere in particular. They change *before* the other genes do, so a line's rate is judged by the children it gives.
- **Preferences** say whom a grazer likes. They count only where [two parents](Evo-family-and-bonds-parents#a-taste-for-others) choose each other.

A creature holds one copy of each gene, also when it has two parents: the child takes each gene from one of them. So there is no dominance, in which one copy hides another.

## Minds, attention and reward

A *mind* is a brain with memory, attention and reward learning; a *reflex* brain only answers what it senses now. Reflex is the default, because minds [did not win](Evo-findings-options#minds).

**One world holds one kind.** A reflex brain converts to a mind that decides exactly as it did, to the last bit: new weights are zero and their terms are added last, since the order of additions changes the result in floating point. The other way round is impossible, so a duel between the two is one of minds.

**School teaches what a teacher can show.** The teachers remember nothing, so memory cannot be imitated: time constants and recurrent weights are left to evolution. Attention can be taught, because a lesson knows which objects the teacher saw. Temperament enters a mind as its distance from the default, which is zero at school.

**Attention avoids the exponential function.** It weighs objects by `(1 + squash(q . k))^2` instead of the usual softmax. The result is ordered the same way and identical on every compiler.

**Reward is a meal, a child or a warm fire.** A meal and a child count 1, a second of firelight 0.1, so a fire attracts without being worth more than food. Learning moves only the output weights and starts from nothing in each life. Both the error and the weights are bounded, because this kind of learning has no limit of its own and could run off to infinity. Reward needs a world of minds: a reflex world's file has no place for a creature's inner state.

## Calls

A call is an output of the brain *without a given meaning*. Naming it "alarm" or "food" would be designing the answer to the question. A creature hears only the direction and loudness of the loudest call, which keeps the brain small. School does not teach it, as no teacher calls. It costs energy, because evolution would never have to weigh free noise.

To test what calls are worth, a whole line can be made deaf or mute. That handicap belongs to the line and not to the brain, so a creature and its deaf twin have the same genes and differ in hearing alone. [What came of it](Evo-findings-calls).
