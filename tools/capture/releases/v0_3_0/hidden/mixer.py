from __future__ import annotations

import wave
from pathlib import Path

import numpy as np

from .footage import WORK
from .instruments import RATE, Sound, band
from .timeline import LINES, SECONDS, spoken

LENGTH = round(RATE * SECONDS)
VOICE_LEVEL = 0.115


class Bus:
    def __init__(self, seconds: float = SECONDS) -> None:
        self.sound = np.zeros((round(RATE * seconds), 2))

    def play(self, sound: Sound, at: float, gain: float = 1, side: float = 0) -> None:
        first = int(at * RATE)
        size = min(len(sound), len(self.sound) - first)
        if size <= 0:
            return
        for channel, share in enumerate(((1 - side) / 2, (1 + side) / 2)):
            self.sound[first:first + size, channel] += sound[:size] * gain * np.sqrt(share) * 1.2

    def add(self, other: Bus, at: float = 0) -> None:
        first = int(at * RATE)
        size = min(len(other.sound), len(self.sound) - first)
        self.sound[first:first + size] += other.sound[:size]

    def silence_after(self, at: float) -> None:
        self.sound[int(at * RATE):] = 0

    def fade_out(self, begin: float, end: float) -> None:
        first, last = int(begin * RATE), int(end * RATE)
        self.sound[first:last] *= np.linspace(1, 0, last - first)[:, None]
        self.sound[last:] = 0


def level_while_talking(samples: Sound, rate: int) -> float:
    size = rate // 100
    loudness = [np.sqrt(np.mean(samples[first:first + size] ** 2)) for first in range(0, len(samples), size)]
    kept, quiet = np.ones(len(samples), bool), 0
    for place, loud in enumerate([*loudness, 1]):
        if loud < 0.01:
            quiet += 1
            continue
        if quiet >= 40:
            kept[(place - quiet) * size:place * size] = False
        quiet = 0
    return float(np.sqrt(np.mean(samples[kept] ** 2)))


def recording(key: str) -> Sound:
    with wave.open(str(WORK / "voice" / f"{key}.wav")) as file:
        samples = np.frombuffer(file.readframes(file.getnframes()), "<i2") / 32768
        rate = file.getframerate()
    places = np.arange(int(len(samples) * RATE / rate)) * rate / RATE
    even = np.interp(places, np.arange(len(samples)), samples) / level_while_talking(samples, rate) * VOICE_LEVEL
    return np.tanh(even * 1.5) / 1.25 + band(even, 2500) * 0.25


def voices() -> tuple[Sound, Sound]:
    voice, talking = np.zeros(LENGTH), np.zeros(LENGTH)
    for line in LINES:
        sound, first = recording(line.key), int(spoken(line)[0] * RATE)
        size = min(len(sound), LENGTH - first)
        voice[first:first + size] += sound[:size]
        talking[max(0, first - int(0.06 * RATE)):first + size + int(0.12 * RATE)] = 1
    ramp = int(0.09 * RATE)
    return voice, np.convolve(talking, np.ones(ramp) / ramp, "same")


def mixed(music: Bus, effects: Bus) -> Sound:
    voice, talking = voices()
    under = music.sound * (1 - 0.62 * talking)[:, None] * 0.62 + effects.sound * (1 - 0.3 * talking)[:, None] * 0.7
    return np.tanh((under + voice[:, None] * 1.25) * 0.9)


def save(sound: Sound, path: Path) -> None:
    with wave.open(str(path), "wb") as file:
        file.setnchannels(2)
        file.setsampwidth(2)
        file.setframerate(RATE)
        file.writeframes((np.clip(sound, -1, 1) * 32000).astype("<i2").tobytes())
