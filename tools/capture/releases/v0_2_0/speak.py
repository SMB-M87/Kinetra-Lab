import hashlib
import json
import os
import sys
from array import array
from pathlib import Path

import onnxruntime as rt

from story import SCENES

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1]))
from speech import kokoro_synthesizer, write_wav  # noqa: E402

WORK = Path(os.environ["KINETRA_FILM_WORK"])
VOICE = Path(os.environ.get("KINETRA_FILM_VOICE", "."))
NARRATOR = None

_session = rt.InferenceSession


def _limited_session(*args, **kwargs):
    options = kwargs.get("sess_options") or rt.SessionOptions()
    options.intra_op_num_threads = 2
    options.inter_op_num_threads = 1
    kwargs["sess_options"] = options
    return _session(*args, **kwargs)


def line_path(text: str) -> Path:
    name = text
    if NARRATOR:
        voice = {key: value for key, value in NARRATOR.items() if key != "lines"}
        name = json.dumps([text, voice, NARRATOR.get("lines", {}).get(text)], sort_keys=True)
    return WORK / "voice" / (hashlib.sha1(name.encode()).hexdigest()[:12] + ".wav")


def synthesizer():
    if not NARRATOR:
        speak = kokoro_synthesizer(VOICE / "kokoro-v1.0.onnx", VOICE / "voices-v1.0.bin", "af_heart")
        return lambda text: speak(text, 1.0)
    from kokoro_voice import KokoroVoice
    voice = KokoroVoice(VOICE)

    def speak_as_narrator(text: str) -> tuple[array, int]:
        samples, rate = voice.speak(text, NARRATOR)
        return array("h", (samples.clip(-1.0, 1.0) * 32767).astype("<i2").tobytes()), rate

    return speak_as_narrator


def main() -> None:
    rt.InferenceSession = _limited_session
    (WORK / "voice").mkdir(exist_ok=True)
    speak = None
    for scene in SCENES:
        for text in scene["lines"]:
            path = line_path(text)
            if path.exists():
                continue
            if speak is None:
                speak = synthesizer()
            samples, rate = speak(text)
            write_wav(path, samples, rate)
            print(f"{len(samples) / rate:5.1f} s  {text}", flush=True)


if __name__ == "__main__":
    main()
