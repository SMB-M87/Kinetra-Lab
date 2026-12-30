import os, sys, wave
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[3]))
from speech import kokoro_synthesizer, write_wav
V=Path(os.environ['PROOF_VOICE']); O=Path(os.environ['PROOF_WORK'])/'v'; O.mkdir(parents=True,exist_ok=True)
sp=kokoro_synthesizer(V/'kokoro-v1.0.onnx',V/'voices-v1.0.bin','af_heart')
L=dict(a="Watch this.",b="Effortless.",c="That... was take five.",t1="Take one.",t2="Take two. Same mistake.",t3="Three.",t4="Oh, I liked four.",
 m1="They practice where you can't see them.",m2="In one minute, these four riders fell thirty-three times.",m3="You were never supposed to see this.",m4="You're welcome.",
 k1="I'm Kinetra. I run these worlds.",k2="And I hide things from you.")
for k,t in L.items():
    write_wav(O/f'{k}.wav',*sp(t,1.0))
    with wave.open(str(O/f'{k}.wav')) as w: print(k,round(w.getnframes()/w.getframerate(),2),t)
