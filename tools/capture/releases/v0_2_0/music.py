"""The score of the v0.2.0 video, synthesized, so the repository holds no recording.

A slow progression in A minor (Am, F, C, G) at 92 beats a minute: a soft pad from the first
frame, a bass, a muted pluck and a light pulse once the title has landed, a swell and a low
hit on every cue (the title and the chapter cards), and an ending that rings out. Under the
voice the music ducks by about 12 dB; the result is the mix of music and voice.
"""
from __future__ import annotations

import numpy as np

BPM = 92
CHORDS = [  # semitones from A2 for the pad; the root for the bass
    ([0, 12, 15, 19, 24], 0),       # Am
    ([-4, 8, 12, 15, 20], -4),      # F
    ([3, 15, 19, 22, 27], 3),       # C
    ([-2, 10, 14, 17, 22], -2),     # G
]
A2 = 110.0


def freq(semitones: float) -> float:
    return A2 * 2 ** (semitones / 12)


def lowpass(x: np.ndarray, cutoff: float, rate: int) -> np.ndarray:
    """A gentle low-pass in the frequency domain: a second-order roll-off above `cutoff`."""
    size = 1 << int(np.ceil(np.log2(len(x))))
    spectrum = np.fft.rfft(x, size)
    f = np.fft.rfftfreq(size, 1 / rate)
    spectrum /= 1 + (f / cutoff) ** 4
    return np.fft.irfft(spectrum, size)[: len(x)].astype(np.float32)


def envelope(n: int, attack: int, release: int) -> np.ndarray:
    env = np.ones(n, np.float32)
    attack, release = min(attack, n // 2), min(release, n // 2)
    env[:attack] = np.linspace(0, 1, attack) ** 2
    env[n - release:] *= np.linspace(1, 0, release) ** 2
    return env


def pad(seconds: float, rate: int) -> np.ndarray:
    n = int(seconds * rate)
    out = np.zeros(n, np.float32)
    bar = 4 * 60 / BPM
    span = 2 * bar
    t_all = np.arange(int(span * rate) + int(1.5 * rate)) / rate
    k = 0
    start = 0.0
    while start < seconds:
        notes, _ = CHORDS[k % len(CHORDS)]
        seg = np.zeros(len(t_all), np.float32)
        for s in notes:
            f = freq(s)
            for detune in (-0.004, 0.0, 0.004):
                ph = 2 * np.pi * f * (1 + detune) * t_all
                seg += (np.sin(ph) + 0.35 * np.sin(2 * ph) + 0.12 * np.sin(3 * ph)) / 3
        seg *= envelope(len(seg), int(1.2 * rate), int(1.6 * rate)) / len(notes)
        i = int(start * rate)
        j = min(n, i + len(seg))
        out[i:j] += seg[:j - i]
        start += span
        k += 1
    return out


def bass(seconds: float, rate: int, begin: float) -> np.ndarray:
    n = int(seconds * rate)
    out = np.zeros(n, np.float32)
    beat = 60 / BPM
    b = 0
    while begin + b * beat < seconds:
        chord = CHORDS[(int((begin + b * beat) / (8 * beat))) % len(CHORDS)][1]
        f = freq(chord - 12)
        length = int(beat * 0.95 * rate)
        t = np.arange(length) / rate
        note = np.sin(2 * np.pi * f * t) + 0.25 * np.sin(4 * np.pi * f * t)
        note *= envelope(length, int(0.01 * rate), int(0.3 * rate)) * (0.9 if b % 2 == 0 else 0.6)
        i = int((begin + b * beat) * rate)
        out[i:i + length] += note[: max(0, n - i)]
        b += 1
    return out


def pluck(seconds: float, rate: int, begin: float) -> np.ndarray:
    n = int(seconds * rate)
    out = np.zeros(n, np.float32)
    eighth = 30 / BPM
    pattern = [0, 2, 1, 3, 2, 1, 4, 2]
    k = 0
    while begin + k * eighth < seconds:
        at = begin + k * eighth
        notes, _ = CHORDS[int(at / (16 * eighth)) % len(CHORDS)]
        s = notes[1:][pattern[k % 8] % 4] + 12
        f = freq(s)
        length = int(0.9 * rate)
        t = np.arange(length) / rate
        note = (np.sin(2 * np.pi * f * t) + 0.3 * np.sin(4 * np.pi * f * t)) * np.exp(-t * 7)
        i = int(at * rate)
        out[i:i + length] += note[: max(0, n - i)] * (0.8 if k % 2 == 0 else 0.55)
        k += 1
    # A dotted-eighth echo, quieter.
    delay = int(eighth * 1.5 * rate)
    echo = np.zeros_like(out)
    echo[delay:] = out[:-delay] * 0.35
    return out + echo


def pulse(seconds: float, rate: int, begin: float) -> np.ndarray:
    n = int(seconds * rate)
    out = np.zeros(n, np.float32)
    beat = 60 / BPM
    length = int(0.35 * rate)
    t = np.arange(length) / rate
    kick = np.sin(2 * np.pi * (45 * t + 60 * (1 - np.exp(-t * 30)) / 30)) * np.exp(-t * 9)
    b = 0
    while begin + b * beat < seconds:
        if b % 2 == 0:
            i = int((begin + b * beat) * rate)
            out[i:i + length] += kick[: max(0, n - i)]
        b += 1
    return out


def hits(seconds: float, rate: int, cues: list[float]) -> np.ndarray:
    """A noise swell into each cue and a low hit on it."""
    n = int(seconds * rate)
    out = np.zeros(n, np.float32)
    rng = np.random.default_rng(7)
    rise = int(0.9 * rate)
    noise = rng.standard_normal(rise).astype(np.float32)
    noise = np.convolve(noise, np.ones(24) / 24, mode="same") * np.linspace(0, 1, rise) ** 3
    length = int(1.6 * rate)
    t = np.arange(length) / rate
    boom = np.sin(2 * np.pi * (38 * t + 50 * (1 - np.exp(-t * 12)) / 12)) * np.exp(-t * 2.6)
    for cue in cues:
        i = int(cue * rate)
        a = max(0, i - rise)
        out[a:i] += noise[rise - (i - a):] * 0.5
        out[i:i + length] += boom[: max(0, n - i)]
    return out


def reverb(x: np.ndarray, rate: int, seconds: float = 1.8, wet: float = 0.3) -> np.ndarray:
    rng = np.random.default_rng(3)
    length = int(seconds * rate)
    ir = rng.standard_normal(length).astype(np.float32) * np.exp(-np.arange(length) / rate * 3.2)
    ir /= np.sqrt(np.sum(ir ** 2))
    size = 1 << int(np.ceil(np.log2(len(x) + length)))
    tail = np.fft.irfft(np.fft.rfft(x, size) * np.fft.rfft(ir, size), size)[: len(x)].astype(np.float32)
    return x * (1 - wet) + tail * wet


def follow(x: np.ndarray, rate: int, attack: float, release: float) -> np.ndarray:
    """An envelope follower: rises in `attack` seconds, falls in `release`."""
    level = np.abs(x)
    hop = rate // 100
    frames = np.array([level[i:i + hop].max(initial=0) for i in range(0, len(level), hop)])
    out = np.zeros_like(frames)
    up, down = np.exp(-1 / (attack * 100)), np.exp(-1 / (release * 100))
    y = 0.0
    for i, v in enumerate(frames):
        y = up * y + (1 - up) * v if v > y else down * y + (1 - down) * v
        out[i] = y
    return np.repeat(out, hop)[: len(x)]


def score(seconds: float, cues: list[float], voice: np.ndarray, rate: int, title_at: float) -> np.ndarray:
    """The mix: music, ducked under `voice`, plus the voice; a stereo float array."""
    n = len(voice)
    seconds = n / rate
    p = pad(seconds, rate)
    groove_begin = title_at
    music = 0.55 * p / (np.abs(p).max() + 1e-9)
    groove = 0.35 * bass(seconds, rate, groove_begin) + 0.18 * pluck(seconds, rate, groove_begin) \
        + 0.28 * pulse(seconds, rate, groove_begin)
    # The groove fades in after the title and drops out on the last scene.
    ramp = np.clip((np.arange(n) / rate - groove_begin) / 2.0, 0, 1)
    music = music + groove * ramp
    music = lowpass(music, 5200, rate)
    music = reverb(music, rate)
    music += 0.5 * hits(seconds, rate, cues)
    music /= np.abs(music).max() + 1e-9
    # Fade in over the first second and out over the last three.
    t = np.arange(n) / rate
    music *= np.clip(t / 1.0, 0, 1) * np.clip((seconds - t) / 3.0, 0, 1)
    speech = follow(voice, rate, 0.04, 0.45)
    duck = 1 - 0.75 * np.clip(speech / 0.08, 0, 1)
    mixed = voice + music * 0.32 * duck
    left = mixed + 0.02 * np.roll(music, 220) * duck
    right = mixed - 0.02 * np.roll(music, 220) * duck
    stereo = np.stack([left, right], axis=1)
    return stereo / max(1.0, np.abs(stereo).max() / 0.95)
