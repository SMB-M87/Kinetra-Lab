from __future__ import annotations

import numpy as np

HOP = 0.01
WINDOW = 0.04
LOWEST, HIGHEST = 65.0, 420.0
LARGEST_STEP = 3.0
SHORTEST_RUN = 5
QUIET = 1e-4
SHORTEST_SILENCE = 0.15


def pitch(samples: np.ndarray, rate: int) -> np.ndarray:
    window, hop = int(WINDOW * rate), int(HOP * rate)
    if len(samples) < window:
        return np.zeros(0)
    count = 1 + (len(samples) - window) // hop
    frames = np.stack([samples[i * hop:i * hop + window] for i in range(count)]).astype(np.float64)
    frames -= frames.mean(axis=1, keepdims=True)
    energy = (frames ** 2).mean(axis=1)
    size = 2 * window
    spectrum = np.fft.rfft(frames * np.hanning(window), size)
    likeness = np.fft.irfft(np.abs(spectrum) ** 2, size)[:, :window]
    shape = np.fft.irfft(np.abs(np.fft.rfft(np.hanning(window), size)) ** 2, size)[:window]
    likeness = likeness / np.maximum(likeness[:, :1], 1e-12) / np.maximum(shape / shape[0], 1e-3)
    low, high = int(rate / HIGHEST), min(int(rate / LOWEST), window - 1)
    best = likeness[:, low:high].max(axis=1)
    lag = low + np.argmax(likeness[:, low:high] >= 0.9 * best[:, None], axis=1)
    while True:
        later = np.minimum(lag + 1, high - 1)
        climbing = likeness[np.arange(count), later] > likeness[np.arange(count), lag]
        if not climbing.any():
            break
        lag = np.where(climbing, later, lag)
    voiced = (best > 0.6) & (energy > 1e-3 * energy.max())
    return steady(np.where(voiced, rate / lag, 0.0))


def steady(track: np.ndarray) -> np.ndarray:
    kept = np.zeros_like(track)
    start = 0
    for index in range(1, len(track) + 1):
        broken = index == len(track) or min(track[index - 1], track[index]) <= 0 or (
            abs(12 * np.log2(track[index] / track[index - 1])) > LARGEST_STEP)
        if broken:
            if index - start >= SHORTEST_RUN:
                kept[start:index] = track[start:index]
            start = index
    return kept


def silent_seconds(samples: np.ndarray, rate: int) -> float:
    hop = int(HOP * rate)
    frames = samples[:len(samples) // hop * hop].reshape(-1, hop).astype(np.float64)
    quiet = np.concatenate([[False], (frames ** 2).mean(axis=1) < QUIET * (frames ** 2).mean(axis=1).max(), [False]])
    edges = np.flatnonzero(np.diff(quiet.astype(int)))
    runs = edges[1::2] - edges[::2]
    return float(runs[runs * HOP >= SHORTEST_SILENCE].sum() * HOP)


def semitones(hertz: np.ndarray, reference: float) -> np.ndarray:
    return 12 * np.log2(hertz / reference)


def delivery(lines: list[np.ndarray], texts: list[str], rate: int) -> dict[str, float]:
    tracks = [pitch(line, rate) for line in lines]
    voiced = np.concatenate([track[track > 0] for track in tracks])
    middle = float(np.median(voiced))
    spread = semitones(voiced, middle)
    falls = []
    for track in tracks:
        heard = track[track > 0]
        if not len(heard):
            continue
        falls.append(float(np.median(semitones(heard[-15:], float(np.median(heard))))))
    seconds = sum(len(line) for line in lines) / rate
    speaking = seconds - sum(silent_seconds(line, rate) for line in lines)
    return dict(seconds=round(seconds, 1), words_per_second=round(sum(len(t.split()) for t in texts) / speaking, 2),
                silence=round(seconds - speaking, 1), pitch=round(middle),
                pitch_range=round(float(np.percentile(spread, 95) - np.percentile(spread, 5)), 1),
                pitch_spread=round(float(spread.std()), 2), line_end=round(float(np.mean(falls)), 1))
