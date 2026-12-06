import os, sys
from pathlib import Path
from story import D, shots
import onnxruntime as rt
Orig=rt.InferenceSession
def cpu_session(*args, **kwargs):
    opts=kwargs.get('sess_options') or rt.SessionOptions()
    opts.intra_op_num_threads=2
    opts.inter_op_num_threads=1
    kwargs['sess_options']=opts
    return Orig(*args, **kwargs)
rt.InferenceSession=cpu_session
sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from tour_voice import kokoro_synthesizer, write_wav
speak=kokoro_synthesizer(Path(os.environ['KINETRA_FILM_VOICE'])/'kokoro-v1.0.onnx',Path(os.environ['KINETRA_FILM_VOICE'])/'voices-v1.0.bin','af_heart')
for i, row in enumerate(shots):
    path=D/f'line{i:02}.wav'
    if path.exists(): continue
    samples,rate=speak(row[-1],1.0)
    write_wav(path,samples,rate)
    print(i,round(len(samples)/rate,1),flush=True)
