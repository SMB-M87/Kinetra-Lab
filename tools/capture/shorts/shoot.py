"""Films the shots of one short with the directed Evo build, and runs the short's measurement.

A shot is filmed as tools/capture/releases/v0_2_0/shoot.sh films one: Evo writes PAM frames into
a pipe that ffmpeg encodes, and the director (director.patch with shorts.patch) moves the camera
and writes a JSON line of telemetry per frame. The window takes the shot's size from
EVO_FILM_SIZE, so a short is filmed upright and not cropped from a wide frame.

Usage: shoot.py KINETRA_EVO SHORT   (KINETRA_FILM_WORK set by film.sh)
"""
from __future__ import annotations

import importlib
import json
import os
import subprocess
import sys
from pathlib import Path

WORK = Path(os.environ["KINETRA_FILM_WORK"])


def take(evo: str, name: str, size: str, spec: str, args: list[str]) -> None:
    video, track = WORK / f"{name}.mp4", WORK / f"{name}.jsonl"
    if video.exists() and track.exists():
        return
    fifo = WORK / f"{name}.fifo"
    fifo.unlink(missing_ok=True)
    os.mkfifo(fifo)
    encoder = subprocess.Popen(["ffmpeg", "-y", "-hide_banner", "-loglevel", "error", "-f", "image2pipe",
                                "-framerate", "30", "-vcodec", "pam", "-i", str(fifo), "-c:v", "libx264",
                                "-preset", "veryfast", "-crf", "14", "-pix_fmt", "yuv420p", str(video)])
    env = dict(os.environ, SDL_VIDEODRIVER="offscreen", LIBGL_ALWAYS_SOFTWARE="1",
               LP_NUM_THREADS=os.environ.get("LP_NUM_THREADS", "3"), EVO_FILM_SIZE=size,
               EVO_FILM=f"fps=30 {spec} track={track}")
    with open(WORK / f"{name}.log", "w") as log:
        done = subprocess.run([evo, *args, "--record", str(fifo)], env=env, stdout=log, stderr=subprocess.STDOUT)
    if done.returncode:
        encoder.kill()
        sys.exit(f"shoot: {name} failed:\n" + (WORK / f"{name}.log").read_text()[-2000:])
    encoder.wait()
    fifo.unlink()
    print(f"shoot: {name}", flush=True)


def eaten(evo: str, args: list[str], seconds: int) -> int:
    """Food eaten in a run without a window, from the census's last line."""
    out = subprocess.run([evo, *args, "--seconds", str(seconds), "--report", str(seconds)], capture_output=True,
                         text=True, check=True).stdout.splitlines()
    # Two of the census's headers are two words ("mean gen", "max gen").
    header = next(line.replace("mean gen", "mean_gen").replace("max gen", "max_gen").split()
                  for line in out if line.split()[:2] == ["seconds", "creatures"])
    last = out[-1].split()
    assert int(last[0]) == seconds, out[-1]
    return int(last[header.index("eaten")])


def measure(evo: str, script) -> dict:
    """Food eaten in SECONDS on each seed, by the same random brain before and after Demo's school."""
    result = dict(seconds=script.SECONDS, before={}, after={})
    for seed in script.SEEDS:
        result["before"][str(seed)] = eaten(evo, ["--seed", str(seed), "--unschooled"], script.SECONDS)
        result["after"][str(seed)] = eaten(evo, ["--seed", str(seed), "--school", "demo"], script.SECONDS)
    (WORK / "measurement.json").write_text(json.dumps(result, indent=1) + "\n")
    print("shoot: measured " + ", ".join(f"seed {s}: {result['before'][s]} -> {result['after'][s]}"
                                         for s in result["before"]), flush=True)
    return result


def main() -> None:
    evo, number = sys.argv[1], sys.argv[2]
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    script = importlib.import_module(f"short{number}")
    if hasattr(script, "SEEDS"):
        measure(evo, script)
    for name, size, spec, args in script.SHOTS:
        take(evo, name, size, spec, args)


if __name__ == "__main__":
    main()
