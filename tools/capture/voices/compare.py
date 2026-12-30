from __future__ import annotations

import argparse
import base64
import hashlib
import json
import re
import subprocess
import sys
from pathlib import Path

import numpy as np
from benchmark import Line, voice_test
from delivery import delivery

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from kokoro_voice import KokoroVoice  # noqa: E402

LOUDNESS = -16.0
LOUDNESS_MARGIN = 0.2
HIGHEST_PEAK = -1.5
ROUNDS = 6
BARS = 160


def filtered(track: np.ndarray, rate: int, *options: str) -> subprocess.CompletedProcess:
    return subprocess.run(["ffmpeg", "-y", "-hide_banner", "-nostats", "-f", "f32le", "-ar", str(rate), "-ac", "1",
                           "-i", "-", *options], input=track.astype("<f4").tobytes(), capture_output=True, check=True)


def loudness(track: np.ndarray, rate: int) -> float:
    report = filtered(track, rate, "-af", "ebur128", "-f", "null", "-").stderr.decode()
    return float(re.findall(r"I:\s+(-?[\d.]+) LUFS", report)[-1])


def assemble(spoken: list[np.ndarray], lines: list[Line], rate: int) -> tuple[np.ndarray, list[list[float]]]:
    parts, times, at = [], [], 0
    for samples, line in zip(spoken, lines):
        silence = np.zeros(int(line.pause * rate), np.float32)
        times.append([round(at / rate, 3), round((at + len(samples)) / rate, 3)])
        parts += [samples, silence]
        at += len(samples) + len(silence)
    return np.concatenate(parts), times


def equally_loud(name: str, track: np.ndarray, rate: int) -> np.ndarray:
    gain, result, reached = 0.0, track, loudness(track, rate)
    for _ in range(ROUNDS):
        if abs(reached - LOUDNESS) <= LOUDNESS_MARGIN:
            break
        gain += LOUDNESS - reached
        limited = filtered(track, rate, "-af", f"volume={gain:.2f}dB,alimiter=limit={HIGHEST_PEAK}dB:level=false:latency=1",
                           "-f", "f32le", "-").stdout
        result = np.frombuffer(limited, "<f4")
        reached = loudness(result, rate)
    if abs(reached - LOUDNESS) > LOUDNESS_MARGIN:
        raise SystemExit(f"compare: {name} stays at {reached} LUFS instead of {LOUDNESS}")
    return result


def bars(track: np.ndarray) -> list[int]:
    tops = np.array([np.abs(part).max() for part in np.array_split(track, BARS)])
    return [int(round(100 * top)) for top in tops / tops.max()]


def write_page(target: Path, lines: list[Line], voices: list[dict]) -> None:
    data = json.dumps(dict(lines=[line.text for line in lines], voices=voices)).replace("</", "<\\/")
    target.write_text((HERE / "page.html").read_text(encoding="utf-8").replace("/*DATA*/null", data), encoding="utf-8")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("page", type=Path)
    parser.add_argument("voice", type=Path)
    parser.add_argument("output", type=Path)
    arguments = parser.parse_args()
    arguments.output.mkdir(parents=True, exist_ok=True)
    lines = voice_test(arguments.page.read_text(encoding="utf-8"))
    texts = [line.text for line in lines]
    candidates = json.loads((HERE / "candidates.json").read_text(encoding="utf-8"))["candidates"]
    services = dict(kokoro=KokoroVoice(arguments.voice))
    voices, report = [], []
    for candidate in sorted(candidates, key=lambda candidate: candidate["label"]):
        speak, settings = services[candidate["service"]].speak, candidate["settings"]
        for text in settings.get("lines", {}):
            if text not in texts:
                print(f"compare: {candidate['id']} shapes a line that the script no longer has: {text}")
        results = [speak(text, settings) for text in texts]
        rate = results[0][1]
        spoken = [samples for samples, _ in results]
        track, times = assemble(spoken, lines, rate)
        track = equally_loud(candidate["id"], track, rate)
        audio = arguments.output / f"{candidate['label']}.mp3"
        filtered(track, rate, "-map_metadata", "-1", "-c:a", "libmp3lame", "-b:a", "96k", str(audio))
        voices.append(dict(label=candidate["label"], seconds=round(len(track) / rate, 2), times=times, bars=bars(track),
                           audio=base64.b64encode(audio.read_bytes()).decode()))
        report.append(dict(id=candidate["id"], label=candidate["label"], total=round(len(track) / rate, 1),
                           characters=sum(map(len, texts)), **delivery(spoken, texts, rate),
                           sha256=hashlib.sha256(audio.read_bytes()).hexdigest()))
        print(*(f"{name}={value}" for name, value in report[-1].items()), flush=True)
    write_page(arguments.output / "index.html", lines, voices)
    (arguments.output / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
