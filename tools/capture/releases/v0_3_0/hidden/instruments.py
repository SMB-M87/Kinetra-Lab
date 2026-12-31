from __future__ import annotations

import numpy as np

RATE = 48000
Sound = np.ndarray
chance = np.random.default_rng(3)


def clock(seconds: float) -> Sound:
    return np.arange(int(seconds * RATE)) / RATE


def noise(time: Sound) -> Sound:
    return chance.normal(size=len(time))


def band(sound: Sound, low: float = 0, high: float | None = None) -> Sound:
    pitches = np.fft.rfftfreq(len(sound), 1 / RATE)
    gain = np.ones_like(pitches)
    if low:
        gain *= 1 / np.sqrt(1 + (low / np.maximum(pitches, 1e-3)) ** 6)
    if high:
        gain *= 1 / np.sqrt(1 + (pitches / high) ** 6)
    return np.fft.irfft(np.fft.rfft(sound) * gain, len(sound))


def pitch(note: float) -> float:
    return 440 * 2 ** ((note - 69) / 12)


def sine(frequency: float, time: Sound) -> Sound:
    return np.sin(2 * np.pi * frequency * time)


def saw(frequency: float, time: Sound, begin: float = 0) -> Sound:
    return ((frequency * time + begin) % 1) * 2 - 1


def closing(time: Sound, seconds: float, by: float = 60) -> Sound:
    return np.minimum(1, (seconds - time) * by)


def pluck(note: int, seconds: float = 0.9, bright: float = 0.5) -> Sound:
    period, length = int(RATE / pitch(note)), int(seconds * RATE)
    string = band(np.tile(chance.uniform(-1, 1, period), 3), 0, 3000 + 6000 * bright)[period:2 * period]
    heard = np.empty(length)
    for first in range(0, length, period):
        size = min(period, length - first)
        heard[first:first + size] = string[:size]
        string = 0.5 * (string + np.roll(string, 1)) * 0.992
    return heard * np.exp(-clock(seconds)[:length] * 4) * 1.4


def kick() -> Sound:
    time = clock(0.32)
    falling = 48 * time + 95 * (1 - np.exp(-time * 34)) / 34 * 1.6
    return np.sin(2 * np.pi * falling) * np.exp(-time * 11) + 0.25 * np.exp(-time * 300)


def snare() -> Sound:
    time = clock(0.24)
    return 0.55 * band(noise(time), 900, 9000) * np.exp(-time * 19) + 0.6 * sine(190, time) * np.exp(-time * 26)


def hat(seconds: float = 0.05) -> Sound:
    time = clock(seconds * 3)
    return 0.3 * band(noise(time), 7500) * np.exp(-time / seconds)


def crash() -> Sound:
    time = clock(1.8)
    return 0.4 * band(noise(time), 4500) * np.exp(-time * 2.4)


def thud() -> Sound:
    time = clock(0.5)
    heavy = 1.1 * np.sin(2 * np.pi * (52 * time + 3.2 * (1 - np.exp(-time * 22)))) * np.exp(-time * 10)
    heard = heavy + 0.8 * band(noise(time), 80, 650) * np.exp(-time * 22)
    for late in (0.05, 0.13, 0.19, 0.29, 0.36):
        first, rattle = int(late * RATE), clock(0.05)
        heard[first:first + len(rattle)] += 0.35 * sine(700 + 900 * chance.random(), rattle) * np.exp(-rattle * 130)
    return heard


def held(time: Sound, hold: float, release: float) -> Sound:
    return np.clip(np.minimum(time / 0.001, (hold + release - time) / release), 0, 1)


def hit() -> Sound:
    time = clock(0.14)
    share = np.minimum(1, time / 0.12)
    heavy = np.sign(np.sin(2 * np.pi * np.cumsum(220 - 130 * share) / RATE))
    return 0.45 * band(noise(time), 0, 6000) * held(time, 0.02, 0.12) + 0.35 * heavy * held(time, 0.02, 0.1)


def power_chord(note: int, seconds: float, mute: bool = False) -> Sound:
    time = clock(seconds)
    strings = sum(saw(pitch(each) * bent, time) for each in (note, note + 7, note + 12) for bent in (0.996, 1.004))
    heard = band(np.tanh(band(strings, 90) * 1.6), 110, 3600)
    return heard * np.exp(-time * (9 if mute else 1.2)) * np.minimum(1, time * 300) * closing(time, seconds) * 0.42


def bass(note: int, seconds: float) -> Sound:
    time = clock(seconds)
    string = sine(pitch(note), time) + 0.4 * saw(pitch(note), time)
    return np.tanh(2.2 * string) * closing(time, seconds) * 0.4 * np.exp(-time * 1.5)


def pad(notes: tuple[int, ...], seconds: float, rise: float, fall: float) -> Sound:
    time = clock(seconds)
    voices = sum(saw(pitch(note) * bent, time, chance.random()) for note in notes for bent in (0.997, 1, 1.003))
    return band(voices, 120, 1300) * 0.055 * np.minimum(1, time / rise) * np.minimum(1, (seconds - time) / fall)


def bell(note: int, seconds: float = 1.6) -> Sound:
    time = clock(seconds)
    shimmer = 1.6 * sine(pitch(note) * 3.5, time) * np.exp(-time * 9)
    return np.sin(2 * np.pi * pitch(note) * time + shimmer) * np.exp(-time * 3.2) * 0.3


def whoosh(seconds: float, low: float, high: float) -> Sound:
    time = clock(seconds)
    air, passed = noise(time), time / seconds
    rising = (1 - passed) * band(air, 200, low) + passed * band(air, low, high) * 1.4
    return rising * np.sin(np.pi * passed) ** 2 * 0.55


def riser(seconds: float) -> Sound:
    time = clock(seconds)
    air, passed = noise(time), time / seconds
    climbing = (1 - passed) * band(air, 200, 900) + passed * band(air, 900, 6000)
    return climbing * passed ** 2 * np.minimum(1, (seconds - time) / 0.02) * 0.5


def tick(frequency: float, seconds: float = 0.05, fade: float = 90) -> Sound:
    time = clock(seconds)
    return sine(frequency, time) * np.exp(-time * fade)


def tape_rewind() -> Sound:
    time = clock(0.8)
    heard = np.sin(2 * np.pi * (500 * time + 1500 * time * time)) * 0.12 + band(noise(time), 1200, 6000) * 0.16
    return heard * (0.6 + 0.4 * np.sign(sine(22, time))) * closing(time, 0.8, 30)


def disc() -> Sound:
    time = clock(0.16)
    wood = sine(820, time) * np.exp(-time * 60) + 0.6 * sine(1730, time) * np.exp(-time * 95)
    return wood + 0.8 * band(noise(time), 300, 3500) * np.exp(-time * 150) + 0.6 * sine(170, time) * np.exp(-time * 40)


def bullet(slowed: bool) -> Sound:
    seconds, drop = (0.5, 9) if slowed else (0.14, 30)
    time = clock(seconds)
    top = 700 if slowed else 1500
    falling = top / drop * (1 - np.exp(-time * drop)) + 160 * time
    fade = 7 if slowed else 28
    return (np.sin(2 * np.pi * falling) + 0.4 * band(noise(time), 900, 5000)) * np.exp(-time * fade) * 0.6


def machine_stops() -> Sound:
    time = clock(1.3)
    falling = 130 * (1 - np.exp(-time * 2.2)) / 2.2 + 18 * time
    motor = np.tanh(3 * (np.sin(2 * np.pi * falling) + 0.5 * np.sin(4 * np.pi * falling))) * np.exp(-time * 2.6)
    clank = sum(sine(each, time) * np.exp(-time * 14) for each in (311, 523, 787, 1240)) * 0.22
    return 0.5 * motor + clank + 0.7 * band(noise(time), 60, 900) * np.exp(-time * 30)


def machine_hum(seconds: float) -> Sound:
    time = clock(seconds)
    heard = sine(55, time) + 0.5 * sine(110.4, time) + 0.25 * band(noise(time), 200, 700)
    return heard * np.minimum(1, time * 4) * closing(time, seconds, 8) * 0.12


def fire(seconds: float) -> Sound:
    time = clock(seconds)
    heard = band(noise(time), 60, 420) * 0.10
    for first in chance.integers(0, len(time) - 2000, int(seconds * 9)):
        crackle = clock(0.012)
        snap = band(noise(crackle), 1500, 8000) * np.exp(-crackle * 500)
        heard[first:first + len(crackle)] += snap * chance.uniform(0.1, 0.5)
    return heard * np.minimum(1, time * 2) * closing(time, seconds, 4)


def hiss() -> Sound:
    time = clock(1.6)
    steam = band(noise(time), 2500, 9000) * np.exp(-time * 2.6) + 0.5 * band(noise(time), 500, 2500) * np.exp(-time * 6)
    return steam * np.minimum(1, time * 60) * closing(time, 1.6, 8) * 0.5


def lifted() -> Sound:
    time = clock(0.45)
    rising = 330 * time + 420 * time * time
    return np.sin(2 * np.pi * rising) * np.sin(np.pi * time / 0.45) ** 2 * 0.4


def water(seconds: float, full: float) -> Sound:
    time = clock(seconds)
    grain, coming = noise(time), np.minimum(1, time / full)
    rush = band(grain, 120, 1600) * np.sin(np.pi * np.minimum(1, time / (2 * full))) ** 2
    lapping = band(grain, 150, 700) * (0.55 + 0.25 * sine(0.55, time) + 0.2 * sine(0.83, time)) * coming
    return (rush * 1.1 + lapping * 0.35) * np.minimum(1, time * 8) * closing(time, seconds, 3)


def broken(seconds: float) -> Sound:
    time = clock(seconds)
    return (np.sign(sine(58, time)) * 0.35 + band(noise(time), 2000, 9000) * 0.35) * (sine(31, time) > -0.3)


def wheels(seconds: float) -> Sound:
    time = clock(seconds)
    rumble = band(noise(time), 90, 900) * (0.75 + 0.25 * sine(9, time))
    return rumble * np.minimum(1, time * 6) * closing(time, seconds, 25) * 0.4
