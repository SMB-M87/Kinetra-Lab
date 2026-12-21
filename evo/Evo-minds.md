# Evo: minds

Brains that remember, attend and are rewarded, and creatures that learn within a lifetime, by imitation or from experience. It is a page of [Evo's guide](Evo#options-at-a-glance), which gives each option one line; the reflex brain and the core terms are there.

## Table of contents

- [Concepts](#concepts)
- [Learning within a lifetime](#learning-within-a-lifetime)
- [Memory: minds](#memory-minds)
- [Invariants](#invariants)

[Evo](Evo) · [Parent guide](Labs) · [Documentation index](Home)

## Concepts

| Term | Meaning |
| --- | --- |
| Mind | A brain of continuous-time recurrent units, after Beer's minimal cognition: each hidden unit holds a state that leaks toward its input by `y = (1 - a) * y + a * input`, `a = 1 / tau`, with a time constant `tau` of its own, from 1 to 64 decisions: its gene `g` gives `1 + 63 * min(g^2, 1)`, so a converted gene of 0 is exactly 1 and a few mutations make a slow unit. A slow unit keeps what was sensed after it is gone. Its input adds a weight on each unit's state of the decision before and four on the creature's temperament, as distances from the default, and nine on what it attends to. Its state lives on the creature (`MindState`), at rest at birth |
| Attention | A mind's choice of what to heed among the four objects nearest it: its food (its attractor), creatures of its tribe (kin), of another (strangers), hunters and burning fires, each as direction, nearness, closing speed and kind (`evo::objects`). A query from its senses and a key per object weigh each object by `(1 + squash(q . k))^2` over their sum; the weighted sum of the objects is nine more inputs of every unit. An empty slot weighs nothing, and with nothing near the attended value is zero |
| Reward | Learning in a mind's life from what turned out well, after dopamine (`--reward X`, step 3 of issue 651): a critic learns what the mind's state is worth, and the error of its expectation, the temporal-difference error, changes the output weights of the brain it decides with along a decaying trace of what it did. Food, a child and a fire's warmth reward it. Not inherited |

## Learning within a lifetime

**Imitation within a lifetime.** With `--imitation`, a creature learns during its life. At each decision it takes one step of gradient descent (rate 0.03) toward its most energetic neighbor of the same role within sight, if that neighbor holds more energy than it does. The step uses what the neighbor sensed and did, as school uses a teacher's lesson. A creature then decides with its learned brain. What it learns is not inherited: a child gets its parent's brain as born, mutated. This keeps evolution and learning apart, so their effects can be measured separately. A stored generation and a creature code also keep the brain as born.

**Learning from experience.** With `--experience`, a creature tries a slight variation on its own movement in roughly one in four decisions, or as often as its curiosity says. If it eats or catches prey while trying that move, it takes one step toward repeating it in similar circumstances. The lesson updates its learned brain, and its children inherit the birth genome. This option can run alongside `--imitation`.

*Measured:* imitation helps beginners and not experts ([findings](Evo-findings-schools#imitation-within-a-lifetime)).

## Memory: minds

```mermaid
flowchart LR
    Senses[32 senses] --> Units["12 hidden units: each leaks toward its input, tau 1 to 64 decisions"]
    Mood[temperament: 4 moods] --> Units
    Senses --> Attention["attention: a query from the senses, a key per object"]
    Objects[4 nearest objects] --> Attention
    Attention -->|9 attended values| Units
    Units -->|state of the decision before| Units
    Units --> Outputs[forward, left, call]
    Units --> Critic["critic: the state's value V"]
    Critic -->|"error of V moves the output weights"| Outputs
```

*Takeaway:* a mind is the reflex brain with three more inputs to each hidden unit (its mood, its own state and what it attends to) and a critic beside it; with those weights zero and every time constant 1 it is the reflex brain, bit for bit (`Brain::decide()` and `Brain::reinforce()` in [brain.h](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/include/evo/brain.h)).

**A brain that remembers.** With `--brain-kind mind` every brain of the world is a mind ([issue 651](https://github.com/SMB-M87/Kinetra-Lab/issues/651)): its hidden units are leaky, so a decision no longer jumps with every change of what is sensed, and a slow unit keeps heading for food that went out of sight. A reflex brain converts to the mind that decides exactly as it does (`Brain::as()`): every time constant 1 and every temperament and recurrent weight zero. A mind's sums add the reflex brain's terms in its order first and its own terms after, and its step `(1 - a) * y + a * input` gives the input exactly at `a = 1`, so these zeros change no bit. Every founder of a world of minds is such a conversion: the stored graduates, the labs' pupils, an `EVO1-` code, a stored generation of reflex brains, and the random brains of `--unschooled`. So the schools stay as they are: teaching a converted mind is exactly teaching the reflex brain it came from. Evolution alone grows the time constants and the recurrent weights, from the first mutation on. Learning in a life (`--imitation`, `--experience`) takes one step of gradient descent from the state the creature holds, as a constant, on the sense, temperament and output weights. `--load-world` and `--open-world` with `--brain-kind mind` convert the stored world's brains the same way, at rest; a stored world of minds stays one. A mind can only found a world of minds; a code or a generation of minds chooses it without the option, and a duel of a mind against a reflex code is one of minds. The brain panel shows each unit's state, a small square beside it with what it leaks toward, and a slow unit (two decisions or more) framed with its time constant.

**A brain that attends.** A mind also chooses what to heed (step 2 of issue 651). `sense()` fills four object slots with the nearest of what it walks anyway: the attractor as food, the creatures it senses as kin, strangers or hunters, and the camps' burning fires; a teacher's scene fills them the same way, so the school sees what a creature will. A query from the senses and a key per object weigh the objects, positive and summing to one, without an exponential, and their weighted sum is nine more inputs of every hidden unit, added after the older terms, so a converted mind (its attention weights zero) still decides bit for bit as its reflex brain. In a world of minds the labs' schools teach minds, their attention included; the stored graduates convert with their attention zero until the schools are held anew (step 4). Learning in a life leaves the attention alone. The brain panel draws a line from a selected mind to the object it heeds most, wider the more it heeds it, and lists the four slots with their weights below the panel. A code, generation or world of minds from before attention reads with its attention zero.

**A brain that is rewarded.** With `--reward X` (step 3 of issue 651, a world of minds only) a mind also learns from what turned out well. Between two decisions it collects reward: 1 for a piece of food eaten (a hunter: a grazer caught), 1 for a child born and 0.1 per second in the light of a burning fire. At each decision a critic, a weight per hidden unit and a bias, values the state as `V = c . squash(y) + c0`, and the temporal-difference error `delta = r + 0.9 * V - V_prev` says whether the step went better or worse than expected. Each output weight of the learned brain moves by `X * delta` times its eligibility trace, which decays by 0.8 per decision and adds what the creature did times the unit's value (Hebbian: what was done is done more after a good surprise); the critic moves by `X * delta * squash(y_prev)`. The born brain stays as it is, so a child starts from its parent's born brain with a critic of zero. The brain panel flashes the error around the panel: green when better than expected, red when worse. Without the option the world is exactly the world without it, and its files are written as before; a stored world keeps each mind's critic and traces.

## Invariants

- **A reflex world stays as it was.** A world, code or file of reflex brains is written in the format and version it was before minds, byte for byte, and a reflex brain mutates with one draw per gene in its order as before, so every recorded fingerprint stands. A reflex brain converted to a mind decides as it did, bit for bit, and a world of converted minds without births lives as the reflex world does.
