"""Films the shots of one short with the directed Evo build, and runs the short's measurement.

A shot is filmed as tools/capture/releases/v0_2_0/shoot.sh films one: Evo writes PAM frames into
a pipe that ffmpeg encodes, and the director (director.patch with shorts.patch) moves the camera
and writes a JSON line of telemetry per frame. The window takes the shot's size from
EVO_FILM_SIZE, so a short is filmed upright and not cropped from a wide frame.

A script may also ask for stored worlds (WORLDS) that its shots go on from, for scenes of the
other labs from kinetra_capture (CAPTURES), and for a measurement of its own (measure).

Usage: shoot.py KINETRA_EVO SHORT   (KINETRA_FILM_WORK set by film.sh; kinetra_capture beside it)
"""
from __future__ import annotations

import functools
import json
import os
import subprocess
import sys
from pathlib import Path

WORK = Path(os.environ["KINETRA_FILM_WORK"])
REPO = Path(__file__).resolve().parents[3]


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


def census(evo: str, args: list[str], seconds: int, every: int | None = None) -> list[dict]:
    """The census of a run without a window: a row per report, by its column names."""
    out = subprocess.run([evo, *args, "--seconds", str(seconds), "--report", str(every or seconds)],
                         capture_output=True, text=True, check=True).stdout.splitlines()
    # Four of the census's headers are two words ("mean gen", "max gen", "mut rate", "mut step").
    two_words = ("mean gen", "max gen", "mut rate", "mut step")
    header = next(functools.reduce(lambda text, name: text.replace(name, name.replace(" ", "_")), two_words,
                                   line).split()
                  for line in out if line.split()[:2] == ["seconds", "creatures"])
    rows = [dict(zip(header, line.split())) for line in out if line.split() and line.split()[0].isdigit()]
    assert rows and int(rows[-1]["seconds"]) == seconds, out[-1]
    return rows


def eaten(evo: str, args: list[str], seconds: int) -> int:
    """Food eaten in a run without a window, from the census's last line."""
    return int(census(evo, args, seconds)[-1]["eaten"])


def world(evo: str, name: str, seconds: int, args: list[str]) -> None:
    """A world run without a window and stored, for shots that go on from it (--load-world)."""
    path = WORK / f"{name}.world"
    if not path.exists():
        subprocess.run([evo, *args, "--seconds", str(seconds), "--save-world", str(path)], check=True,
                       stdout=subprocess.DEVNULL)
        print(f"shoot: world {name}", flush=True)


def capture(tool: str, name: str, scene: str, crop: str) -> None:
    """A lab's scene from kinetra_capture, its own drawing at 15 frames a second, cropped to `crop`
    (ffmpeg's w:h:x:y), scaled to the frame's width and played at 30 frames a second."""
    video, track = WORK / f"{name}.mp4", WORK / f"{name}.jsonl"
    if video.exists() and track.exists():
        return
    frames = WORK / "capture"
    if not (frames / scene).exists():
        env = dict(os.environ, SDL_VIDEODRIVER="offscreen", LIBGL_ALWAYS_SOFTWARE="1")
        subprocess.run([tool, str(frames), scene], env=env, check=True, cwd=REPO, stderr=subprocess.DEVNULL)
    subprocess.run(["ffmpeg", "-y", "-hide_banner", "-loglevel", "error", "-framerate", "15", "-i",
                    str(frames / scene / "frame-%04d.png"), "-vf", f"crop={crop},scale=1080:-2:flags=lanczos",
                    "-r", "30", "-c:v", "libx264", "-preset", "veryfast", "-crf", "12", "-pix_fmt", "yuv420p",
                    str(video)], check=True)
    count = int(subprocess.run(["ffprobe", "-v", "error", "-count_frames", "-select_streams", "v:0", "-show_entries",
                                "stream=nb_read_frames", "-of", "csv=p=0", str(video)], capture_output=True,
                               text=True, check=True).stdout)
    # A capture has no telemetry: a line per frame keeps the edit's footage alike.
    track.write_text("".join(json.dumps(dict(f=i)) + "\n" for i in range(count)))
    print(f"shoot: {name} from {scene}", flush=True)


def main() -> None:
    evo, number = sys.argv[1], sys.argv[2]
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import shorts_version
    script = shorts_version.script(number)
    for name, seconds, args in getattr(script, "WORLDS", []):
        world(evo, name, seconds, args)
    if hasattr(script, "measure"):
        # The script's own runs: the numbers its voice says, checked again by cut.py.
        result = script.measure(sys.modules[__name__], evo)
        (WORK / "measurement.json").write_text(json.dumps(result, indent=1) + "\n")
        print(f"shoot: measured {json.dumps(result)[:300]}", flush=True)
    for name, size, spec, args in getattr(script, "SHOTS", []):
        take(evo, name, size, spec, [a.replace("{work}", str(WORK)) for a in args])
    for name, scene, crop in getattr(script, "CAPTURES", []):
        capture(str(Path(evo).parent / "kinetra_capture"), name, scene, crop)


if __name__ == "__main__":
    main()
