import sys
import wave
from array import array
from pathlib import Path

from timeline import FOLDER, NAME, SHAPED, TEXT, VOICE

sys.path.insert(0, str(Path(__file__).resolve().parents[3]))
from speech import kokoro_synthesizer, write_wav  # noqa: E402


def speaker(shaped: bool):
    if NAME == "b":
        speak = kokoro_synthesizer(VOICE / "kokoro-v1.0.onnx", VOICE / "voices-v1.0.bin", "af_heart")
        return lambda text: speak(text, 1.0)
    from kokoro_voice import KokoroVoice, kinetra
    settings = kinetra({TEXT[key]: segments for key, segments in SHAPED.items()} if shaped else None)
    voice = KokoroVoice(VOICE)

    def say(text: str) -> tuple[array, int]:
        samples, rate = voice.speak(text, settings)
        return array("h", (samples.clip(-1.0, 1.0) * 32767).astype("<i2").tobytes()), rate

    return say


def speak_all(folder: Path, shaped: bool) -> None:
    folder.mkdir(parents=True, exist_ok=True)
    speak = speaker(shaped)
    for key, text in TEXT.items():
        write_wav(folder / f"{key}.wav", *speak(text))
        with wave.open(str(folder / f"{key}.wav")) as line:
            print(f"{key:3} {line.getnframes() / line.getframerate():5.2f} s  {text}")


speak_all(FOLDER / "v", True)
if NAME != "b":
    speak_all(FOLDER / "plain", False)
