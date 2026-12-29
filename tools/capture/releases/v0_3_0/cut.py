from __future__ import annotations

import argparse
import json
import subprocess
import sys
from contextlib import closing
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.append(str(HERE.parent / "v0_2_0"))

import edit as shared  # noqa: E402
import speak  # noqa: E402
from script import SCENES, TITLE, VERSION, description  # noqa: E402
from timing import FPS, TimingError, film  # noqa: E402

VOICE_RATE = 24000


class Take(shared.Shot):
    def __init__(self, name: str):
        self.name = name
        self.path = shared.WORK / f"{name}.mp4"
        track = shared.WORK / f"{name}.jsonl"
        self.track = [json.loads(line) for line in track.read_text().splitlines()] if track.exists() else []

    def shown(self, pictures: list[int]):
        at, image = pictures[0] - 1, None
        with closing(self.frames(pictures[0], pictures[-1] - pictures[0] + 1)) as frames:
            for picture in pictures:
                while at < picture:
                    before, image, at = image, next(frames), at + 1
                    if image is before:
                        raise TimingError(f"{self.name} is shorter than its cut: it has no picture {at}")
                yield image


def spoken() -> None:
    speak.SCENES = [dict(lines=[line["text"] for line in scene["lines"]]) for scene in SCENES]
    speak.main()


def check(scenes: list[dict]) -> None:
    for scene in scenes:
        take = Take(scene["take"])
        for line in scene["lines"]:
            for key, value in line.get("holds", {}).items():
                for picture in range(line["first"], line["last"] + 1):
                    if picture >= len(take):
                        raise TimingError(f"{scene['id']}: {take.name}.jsonl does not tell {key} at picture {picture}; "
                                          f"film {take.name} again with footage.sh")
                    found = take.telemetry(picture)[key]
                    if found != value:
                        raise TimingError(f"{scene['id']}: \"{line['text']}\" needs {key} {value}, "
                                          f"and picture {picture} of {take.name} has {found}")


def render(scenes: list[dict], target: Path) -> None:
    size = f"{shared.W}x{shared.H}"
    command = ["ffmpeg", "-y", "-hide_banner", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", size,
               "-r", str(FPS), "-i", "-", "-c:v", "libx264", "-preset", "medium", "-crf", "17", "-pix_fmt", "yuv420p",
               "-threads", "3", str(target)]
    black = bytes(shared.W * shared.H * 3)
    with subprocess.Popen(command, stdin=subprocess.PIPE) as encoder:
        for scene in scenes:
            for image in Take(scene["take"]).shown(scene["pictures"]):
                encoder.stdin.write(image.tobytes())
            for _ in range(scene["frames"] - len(scene["pictures"])):
                encoder.stdin.write(black)
            print(f"cut: {scene['id']:8s} {scene['at'] / FPS:6.1f} s  {scene['frames'] / FPS:5.1f} s", flush=True)
    if encoder.returncode:
        raise SystemExit("cut: ffmpeg could not write the picture")


def package(scenes: list[dict], picture: Path) -> None:
    shared.OUTPUT.mkdir(parents=True, exist_ok=True)
    seconds = sum(scene["frames"] for scene in scenes) / FPS
    voice, lines = shared.voice_track([dict(at=scene["at"], lines=[line["text"] for line in scene["lines"]],
                                            line_starts=[line["start"] for line in scene["lines"]])
                                       for scene in scenes], seconds, VOICE_RATE)
    sound = shared.WORK / "voice.wav"
    shared.write_wav(sound, voice, VOICE_RATE)
    video = shared.OUTPUT / "kinetra-lab-video.mp4"
    subprocess.run(["ffmpeg", "-y", "-hide_banner", "-loglevel", "error", "-i", str(picture), "-i", str(sound),
                    "-map", "0:v:0", "-map", "1:a:0", "-metadata", f"title={TITLE}", "-metadata:s:a:0", "language=eng",
                    "-c:v", "copy", "-af", "loudnorm=I=-14:LRA=9:TP=-1.5", "-ar", "48000", "-ac", "2", "-c:a", "aac",
                    "-b:a", "192k", "-movflags", "+faststart", "-t", f"{seconds:.3f}", str(video)], check=True)
    chapters = [f"{shared.stamp(scene['at'] / FPS)} {scene['chapter']}" for scene in scenes if scene.get("chapter")]
    subtitles = [f"{index}\n{shared.srt_time(line['seconds'])} --> "
                 f"{shared.srt_time(line['seconds'] + line['slot_seconds'])}\n{line['text']}\n"
                 for index, line in enumerate(lines, 1)]
    shots = [dict(scene=scene["id"], take=scene["take"], first=line["first"], last=line["last"])
             for scene in scenes for line in scene["lines"]]
    transcript = dict(version=VERSION, frames_per_second=FPS, frames=round(seconds * FPS),
                      lines=[dict(line, **shot) for line, shot in zip(lines, shots)])
    for name, text in {"title.txt": TITLE + "\n", "description.txt": description(chapters),
                       "transcript.json": json.dumps(transcript, ensure_ascii=False, indent=2) + "\n"}.items():
        (shared.OUTPUT / f"kinetra-lab-video-{name}").write_text(text)
    (shared.OUTPUT / "kinetra-lab-video.srt").write_text("\n".join(subtitles))
    print(f"cut: {video} ({shared.stamp(seconds)})")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--timing", action="store_true", help="speak and time the lines, and render nothing")
    options = parser.parse_args()
    spoken()
    try:
        scenes = film(SCENES, lambda text: shared.wav_seconds(speak.line_path(text)))
        check(scenes)
        for scene in scenes if options.timing else []:
            print(f"{scene['at'] / FPS:6.1f} s  {scene['id']} ({scene['frames'] / FPS:.1f} s)")
            for line in scene["lines"]:
                print(f"    {scene['at'] / FPS + line['start']:6.1f} s  {scene['take']} {line['first']} to "
                      f"{line['last']}, seen {line['seen'][0]} to {line['seen'][1]}  {line['text']}")
        if not options.timing:
            picture = shared.WORK / "picture.mp4"
            render(scenes, picture)
            package(scenes, picture)
    except TimingError as error:
        raise SystemExit(f"cut: {error}") from error


if __name__ == "__main__":
    main()
