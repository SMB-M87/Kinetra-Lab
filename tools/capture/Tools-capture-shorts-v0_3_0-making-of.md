# Who moved my legs? A making-of in one short

Kinetra-Lab is made by several copies of one narrator, and they check each other. This page is the script of a short that shows it on one small change: the evening on which the creatures of Evo stopped sliding and started to walk. **It is a draft that waits on the user's edit.** Nothing has been filmed or spoken.

## Table of contents

- [The idea](#the-idea)
- [The script](#the-script)
- [What is captured and what is drawn](#what-is-captured-and-what-is-drawn)
- [What may be shown](#what-may-be-shown)
- [Where the facts come from](#where-the-facts-come-from)
- [What to judge](#what-to-judge)

[Shorts of v0.3.0](Tools-capture-shorts-v0_3_0) · [Kinetra, the narrator](Tools-capture-script-narrator) · [The v0.3.0 video](Tools-capture-releases-v0_3_0) · [Documentation index](Home)

## The idea

- **Question:** what does it take to change how everybody walks?
- **Tension:** the plan covers the lab, its schools and its tests, and a player would never have seen the change.
- **Turn:** the one who wrote the plan missed the front door. Another one saw it.
- **Meaning:** nobody sees everything, so there is more than one of them.

It stays one short and not a series: this one evening has a question and a turn, and a second one has not been looked for.

## The script

**0:00. One creature slides over a meadow like a puck.**

> I used to slide.
>
> *(1 s)*

**0:03. The same creature, the same meadow, with legs. It leans into a turn.**

> Then the person I work with decided: from now on, everybody walks.

**0:09. Drawn: a plan, as a sheet with lines on it. Program, schools, tests. Each gets a check mark.**

> So one of me wrote a plan. Change it in the lab. Teach the schools again. Run the tests.
>
> *(0.5 s)*
>
> And another one of me read it.

**0:20. The real page on GitHub, cropped to one paragraph. One sentence lights up: *so a player would still have seen gliders*.**

> *(1.5 s)*
>
> We'd thought of the lab. We'd forgotten the front door.

**0:27. Drawn: the launcher as a door, and behind it creatures that still slide. The door gets a check mark too. They stand up and walk.**

> Everyone who came in to play would still have seen me slide.

**0:33. Drawn: a clock, and a receipt with one line on it.**

> It took seventy-one minutes. And five dollars and eighty cents, for the one of me who built it.
>
> *(0.5 s)*
>
> The one who read along sends a separate bill.

**0:43. The meadow. Several creatures walk past each other.**

> Nobody in here sees everything. That's why there's more than one of me.
>
> *(1.5 s)*

**0:50. One of them turns at full speed, in a wide bend.**

> Now I need room to turn.

**It walks out of the picture. The next one slides in, and the short begins again.**

At two and a half words per second, its 110 words fill 44 seconds of about 55.

## What is captured and what is drawn

**Captured, one page:** [the entry of 9 December, 23:05 UTC, in the sprint log](https://github.com/SMB-M87/Kinetra-Lab/issues/699#issuecomment-7568726902). Open it without being signed in, and crop to the paragraph that starts with *#713 (W37*. Its first line holds the id of a session: cover that, or crop below it. The picture shows no name, no avatar, no menu of an account, and none of the lines about cost under it.

**Filmed, twice the same founder:**

```sh
kinetra_evo --graduates --settle --one-founder --seed 1 --movement glide
kinetra_evo --graduates --settle --one-founder --seed 1 --movement body
```

Both commands start and run. `body` is the default today, and `glide` is how it was. The two live different lives after the first seconds, so cut on the start.

**Everything else is drawn,** in Kinetra's own colors: the plan, the door, the clock and the receipt.

## What may be shown

Only what anybody can read on GitHub: issues, pull requests, the sprint log, and the lines that tell what a piece of work cost. Nothing comes from the chat of a session. The person is "the person I work with", without a name, and without words that he or she typed. The sprint log also has entries about pauses and limits. They are public, but they are about somebody's day, so they stay out.

## Where the facts come from

| The voice says | Source |
| --- | --- |
| The person chose walking for everybody | [Pull request 693](https://github.com/SMB-M87/Kinetra-Lab/pull/693): body becomes the default, "decided with the user on 2026-12-09" |
| One wrote a plan, and it covered the program, the schools and the tests | [Pull request 718](https://github.com/SMB-M87/Kinetra-Lab/pull/718), for [issue 713](https://github.com/SMB-M87/Kinetra-Lab/issues/713) |
| Another read it and found that the launcher was missing | The captured entry: "The launcher builds its own `evo::WorldSettings` for every Evo start …, so a player would still have seen gliders" |
| Seventy-one minutes | The pull request was opened at 22:52:10 and merged at 00:03:33 UTC |
| Five dollars and eighty cents, for the builder only | The effort line under that pull request: $5.80, 41.8k tokens written, counted for the worker |
| It needs room to turn | [Bodies](Evo-bodies-and-ecology): "turning at speed takes room" |

The author of this page read each of these on GitHub on 29 December 2026.

## What to judge

- **The bill.** Is the price a good joke, or does it pull the attention away from the turn?
- **"One of me".** Does a listener who knows nothing understand that several copies of the narrator do the work? If not, one sentence has to come before it.
- **The captured page.** It is on the screen for seven seconds. That is enough for one sentence that lights up, not for the paragraph.
