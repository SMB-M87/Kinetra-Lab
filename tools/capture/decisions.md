# Decisions of the capture tools

Choices about how the videos are made, with what they rest on. How the tools work is on the [wiki](https://github.com/SMB-M87/Kinetra-Lab/wiki/Tools-capture).

## Kinetra's voice

**The film of v0.3.0 speaks with letter B, Kokoro's `af_heart` untuned**, decided on 2026-12-30 ([#644](https://github.com/SMB-M87/Kinetra-Lab/issues/644)). Before that the user had chosen letter A, Kokoro tuned, the last row of the table below ([#721](https://github.com/SMB-M87/Kinetra-Lab/issues/721)). The steps, all in UTC:

- **15:54, by ear and blind:** letter B, which is Kokoro's `af_heart` at speed 1 with no tuning.
- **About 16:50, knowing which letter is which:** letter A instead. The user had then been told that B is the voice every video already had, also the rejected video of v0.3.0 whose voice was called monotone, and that A measured less flat.
- **About 22:15, after the film's proof in both voices, side by side:** the user found it hard to choose, thought B the better one and left the choice open. The orchestrator decided on B, at B's pace, for the whole film; the user can turn it back. Whether later videos and shorts speak with A or B was not asked again.

**The settings of the tuned voice** stand under `kokoro-tuned` in `tools/capture/voices/candidates.json`: `af_heart` at speed 0.9, each sentence spoken on its own with 0.5 s between them, the style of row 30, and the voice's own melody made 1.3 times stronger. The lines of the comparison also have a pause, a speed and sometimes a stress of their own, set by hand. A new script gets the settings for free and that shaping only when somebody writes it.

**A film chooses the tuned voice itself.** `speak.NARRATOR = kokoro_voice.kinetra()`, set where the film sets `speak.SCENES`, makes `tools/capture/releases/v0_2_0/speak.py` speak its lines with it; `kinetra(lines)` adds the film's own shaping. A film that sets nothing speaks as before, so the video and the shorts of v0.2.0 keep their voice and their kept recordings. On the comparison's lines the tuned voice takes about 30 % longer without shaping and 40 % with it, so a script is timed on the voice it is spoken with. Nobody has listened to it without the shaping yet; measured, its melody spreads almost as wide (4.51 against 4.72).

**No hosted voice.** On 2026-12-18 the direction was a voice designed with ElevenLabs or a service like it. The user turned that back on 2026-12-30: too much effort for too little, and no paid plan. No such voice was made or heard.

The voices read the voice test's two passages of the [benchmark script](https://github.com/SMB-M87/Kinetra-Lab/wiki/Tools-capture-script-benchmark), equally loud. `tools/capture/voices/compare.sh` makes every fragment and the page again from the script as it stands on the wiki; `tools/capture/voices/candidates.json` holds each voice's settings.

### What tuning does to Kokoro

Each row changes one thing about Kokoro as it speaks today; the last row is the tuned candidate. Eight lines, 73 words. Speed is counted without silences inside a line. The range is the distance between the low and the high tones of the melody (5th to 95th percentile), the spread its standard deviation, both in semitones: a flat reading has little of either.

| Change | Seconds of speech | Words per second | Silence inside lines | Range | Spread |
| --- | --- | --- | --- | --- | --- |
| Today | 20.7 | 3.83 | 1.7 s | 9.6 | 3.35 |
| Speed 0.9 | 22.2 | 3.63 | 2.1 s | 9.7 | 3.68 |
| Each sentence on its own, 0.5 s between them | 24.9 | 3.73 | 5.4 s | 9.7 | 3.58 |
| Stress added to two words ("who", "you") and taken off three, the eight lines in the tuned phrasing | 21.0 | 3.82 | 1.9 s | 9.9 | 3.81 |
| The style of a longer text (row 120 of the voice) | 24.3 | 3.44 | 3.1 s | 9.6 | 3.52 |
| The voice's own melody made 1.3 times stronger | 20.7 | 3.92 | 2.0 s | 9.8 | 3.92 |
| **All together, with a pause and a speed per sentence (row 30)** | **29.0** | **3.31** | **6.9 s** | **11.0** | **4.72** |

The tuned voice speaks 14 % slower and its melody spreads 41 % wider. The numbers show that the reading is less flat, not that it is better: that is for the ear.

### What a hosted voice would bring along

Kept for when the question comes back. Read on 2026-12-30 through web search, not on the pages themselves; look again before buying.

| Question | ElevenLabs, a voice designed from a description |
| --- | --- |
| Public and monetised videos | Not on the free plan: its audio is for non-commercial use, with `elevenlabs.io` in the title. Every paid plan has a commercial licence, except for what ElevenLabs calls a beta service ([help centre](https://elevenlabs.io/docs/help-center/legal/can-i-publish-the-content-i-generate-on-the-platform)). Audio made on the free plan stays non-commercial after an upgrade, by [third-party guides](https://voicepricer.com/elevenlabs-free-plan/), so a film is spoken again on the paid plan |
| Cost per minute | One credit per character, about 1,000 per minute of speech. Free: 10,000 credits a month. Starter: $6 a month for about 30,000, so some $0.20 per minute; by API without a plan $0.08 per 1,000 characters ([prices](https://elevenlabs.io/pricing), [API prices](https://elevenlabs.io/pricing/api)) |
| The same render again | Not promised: a seed makes a "best effort" ([API reference](https://elevenlabs.io/docs/api-reference/text-to-speech/convert)). So the audio itself is kept |
| What the key needs | An account and an API key that is sent as the header `xi-api-key`; a designed voice takes one of the plan's voice slots, three on the free plan by a [third-party guide](https://siftguide.com/elevenlabs-voice-design-pricing-credits-voice-slots-2026/) |

Every similar hosted service needs an account and a key of its own, so none is compared. Qwen3-TTS designs a voice from a description too, is open (Apache 2.0) and needs no key, but it is made for a graphics card and its files are on a host that this environment does not allow.

### The user's own voice

Not asked for; this is what it would take. For a quick clone, one to three minutes of clean speech are enough (Starter plan). For a faithful one, at least thirty minutes and at best three hours (Creator plan, $22 a month), with a spoken check that the voice is one's own ([ElevenLabs](https://elevenlabs.io/voice-cloning)). Either way: one quiet room without echo, one microphone at a hand's width, WAV at 44.1 or 48 kHz, and English read in the tone the narrator should have, because a clone copies the delivery as well as the sound. A clone speaks as that person, so it also decides that Kinetra sounds like its maker.

## The film of v0.3.0, "What I hide from you"

`tools/capture/releases/v0_3_0/hidden/make.sh WORK_FOLDER VOICE_FOLDER` makes the whole film; it films only the takes the work folder lacks. `timeline.py` holds the shots, the lines and the moments; picture, voice, music and captions all read it ([#644](https://github.com/SMB-M87/Kinetra-Lab/issues/644)).

- **The skater is filmed with a patch, `skater.patch`, in a worktree of its own.** The film shows tries the riders only rehearse and never ride, from a camera the game does not have. Neither belongs in Skatepark, so both stay outside it. Filming stops when the riders no longer make 33 falls in 246 tries, because the film says so.
- **Dotio is one view of one stretch of the run, slowed instead of cut.** Of the first 400 s of seed 36, the 5 s from 203 s were chosen: the player runs only to the right while the film looks, and the shot fired as the time slows is aimed seven of the player's radii ahead of him, where he then arrives with its shooter still in the picture. All 18 shots of the stretch are aimed ahead of him and 15 meet him; `film_takes_tests.cpp` counts them. The words follow the player as he is drawn, which between two ticks is not where he was at the last tick.
- **One piece of music for an act, on one beat.** `timeline.py` gives each act a beat in whole pictures, and every cut falls on it. `rhythm.py` lays the music from the act's begin to its end, so a new length needs no new music; the pulse may stop once in an act.
- **The hand in Evo is the game's own, and it acts.** `film-hand-clip` is one take of 25.2 s of seed 54, from 1755 s: out of the brain of grazer 822, the creature of the film's opening, to its camp. Then the clicks a player makes in LAB: a right click on the grazer, MOVE, the ground across the river, a right click beside the fire, FLOOD. The place across the river was chosen because the grazer stays in the picture from there. The film draws what a capture lacks or what is easily missed: the arrow, the ring with THIS ONE, the dots from the grazer to the arrow while it is taken up, the ring round the sense that is named, and ITS HOME. The game itself moves the grazer in one tick, so the film draws no flight. `film_motion_tests.cpp` checks every line about the grazer in the pictures it is spoken over.
- **Every line lies at least 12 dB over the rest.** `mixer.py` turns the rest down under a line until it does, and stops when one falls short.
