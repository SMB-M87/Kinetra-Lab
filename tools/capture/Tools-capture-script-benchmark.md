# The benchmark script: ninety seconds

This is the script that later ones are measured against. It retells short 10 of version 0.2.0, *The life of one creature*, by the [script guide](Tools-capture-script) and in the voice of [Kinetra](Tools-capture-script-narrator). No film has been made from it; two of its passages were spoken [to choose Kinetra's voice](#for-the-voice-test). **It serves as the benchmark as it stands.** That rests on [a reading of two answers](#what-to-judge) by the user, who has not approved the whole script in so many words and can still change it.

## Table of contents

- [The idea](#the-idea)
- [The script](#the-script)
- [What to judge](#what-to-judge)
- [Where the facts come from](#where-the-facts-come-from)
- [For the voice test](#for-the-voice-test)

[Writing a script for the ear](Tools-capture-script) · [Kinetra, the narrator](Tools-capture-script-narrator) · [Documentation index](Home)

## The idea

A creature in Evo lives for ninety seconds, and the film shows them all, at normal speed. So the viewer spends exactly its life with it.

- **Question:** what does it do with ninety seconds?
- **Tension:** it is spent on small things, and the clock runs.
- **Turn:** the wood it carried was for a fire it never saw.
- **Meaning:** what outlives you may be something you never get to see.

The one thing it teaches: a child is a copy with mistakes, and the mistakes matter.

## The script

The times are those of the film. The birth, the wood, the death and the fire are fixed. The voice moves around them.

**0:00. A meadow. One creature among many; the camera stays with it.**

> This creature has ninety seconds to live.
>
> *(1 s)*
>
> I know. I wrote the rule.
>
> *(1 s)*
>
> I could change it. I won't. Let's just stay with it.

**0:14. It walks. A small label: NUMBER 10. Its age counts along in a corner.**

> It has no name. It's number ten. It wasn't born, exactly. It was simply there, with forty-seven others.
>
> *(1 s)*
>
> Its brain is four hundred and thirty-five numbers. Yours is a little bigger.

**0:28. Silence until the child appears, at 0:33. One more second.**

> There. A child.
>
> *(2 s)*
>
> It cost about half of everything it had.
>
> *(0.5 s)*
>
> The child gets a copy of that brain. With mistakes. The mistakes are the whole idea.

**0:48. Twelve seconds without a word. It walks, and the clock runs. At 1:00 it picks up a piece of wood.**

> Look. Wood.
>
> *(1 s)*
>
> It can't eat wood. It carries it home anyway.

**1:08. It lays the wood down in its camp.**

> There's no fire here. Nobody knows how to make one. There's just some wood. And now there's one piece more.

**1:16. Silence. It walks on. At 1:22:**

> Nothing is wrong with it. It isn't starving. Nothing is hunting it.
>
> *(0.5 s)*
>
> It's just old.

**1:30. It is gone. The camera stays where it was. Three seconds of nothing.**

> One child. One piece of wood.
>
> *(2 s)*

**The camp, eleven seconds after its death. A fire catches. Two seconds.**

> Eleven seconds later: the first fire its tribe ever made.
>
> *(1 s)*
>
> Is number ten's wood in there? I don't know. I counted the wood. I never wrote down who brought it.
>
> *(1.5 s)*
>
> It carried wood for a fire it never saw.
>
> *(2 s)*
>
> What are you carrying?

**The fire burns for two more seconds. Black.**

At two and a half words per second, its 177 words fill 71 seconds of a film of about two minutes. The rest is silence.

## What to judge

Change anything, [in the text itself](https://github.com/SMB-M87/Kinetra-Lab/edit/wiki/tools/capture/Tools-capture-script-benchmark.md). These are the choices that matter most for later scripts. The user has answered two of them.

**Answered on 30 December 2026:**

- **"I could change it. I won't."** Here Kinetra shows that it has the power, and lets things be. This is the narrator the user wants: "perfect".
- **"Yours is a little bigger."** This is the only joke in the first half minute, and the user wants more like it. So a later script has more of them, by [the rules of Kinetra's humour](Tools-capture-script-narrator#its-humour).

**How the answers were read.** The orchestrator, the agent session that hands out the work, took them as approval of the script as it stands, with "more of these jokes" as the rule for later scripts. This is a reading, not the user's words. It was put to the user within the hour and was not turned back.

**No answer yet,** so these stay as they stand:

- **The last line.** It asks the viewer something personal. A lighter ending is the old one: "Ninety seconds. What would you have done with them?" The boldest is to stop after "a fire it never saw".
- **The twelve seconds of silence.** That is long for a short on a phone. It is also what makes the rest work.

## Where the facts come from

Most are facts of the old short, which its render checks against the film. The rest follow from Evo's rules in version 0.2.0. A new film with other rules needs them checked again.

| The voice says | Source |
| --- | --- |
| Ninety seconds; a child costs half; copied with mistakes | [Evo's rules](https://github.com/SMB-M87/Kinetra-Lab/blob/v0.2.0/labs/evo/README.md): it dies at 90 seconds, has a child at 4 units of energy for 2 of them, and each gene changes with a chance of 8 % |
| Number ten, forty-seven others, the child, the wood, the death, the fire, and that nobody knew fire | The check in [short10.py](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/capture/shorts/v0_2_0/short10.py) |
| Four hundred and thirty-five numbers | The weights of its brain, in Evo's rules |
| It isn't starving, and nothing hunts it | It dies with energy left, and this world has no hunters |
| Who brought the wood is not written down | A camp stores how many pieces it holds, and nothing else about them |

## For the voice test

Two passages, together under a minute, show whether a voice fits:

- **The opening,** up to "Let's just stay with it". Can it say "I know. I wrote the rule." as if that were ordinary?
- **The end,** from "One child" to the last line. Can it stop, and speak a plain sentence after a silence without making it heavy?

The candidates for Kinetra's voice read these two passages. [Making a version's video](Tools-capture-video#the-voice) names the one that was chosen, and tells how to hear them again after the script has changed.
