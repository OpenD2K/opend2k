#!/usr/bin/env python3
"""FireRedTTS3 (Apache-2.0, local) raw takes for uk_ai_voices.py --engine firered. Run with the Python of the venv
that has FireRedTTS3 (the Apple Silicon branch: github.com/Talpik/FireRedTTS3, feat/mps-support) and with the
model in HOME/pretrained_models. One model load for the whole batch.

  firered_take.py HOME JOBS.json   JOBS: [{"out": DIR/NAME (no extension), "text", "ref_wav", "ref_text", ["seed"]}]
Writes OUT.npy (48 kHz float) + OUT.json (text + reference), like speechkit.take, and OUT.wav, so a later job of
the same batch can use the take as its reference (a reference is read when first needed). Language: Ukrainian."""
import json, os, sys
import numpy as np
import soundfile as sf
import torch
from scipy.signal import resample_poly

home, jobs = sys.argv[1], json.load(open(sys.argv[2], encoding='utf-8'))
sys.path.insert(0, home)
from fireredtts3.core import FireRedTTS3  # noqa: E402

tts = FireRedTTS3(os.path.join(home, 'pretrained_models'), use_wetext=False, use_llm_tn=False)
refs = {}
for j in jobs:
    if j['ref_wav'] not in refs:
        wav, sr = sf.read(j['ref_wav'], dtype='float32')
        refs[j['ref_wav']] = (torch.from_numpy(wav)[None], sr, open(j['ref_text'], encoding='utf-8').read().strip())
    pa, sr, pt = refs[j['ref_wav']]
    audio, osr = tts.generate(text=j['text'], language='Ukrainian', prompt_text=pt, prompt_audio=pa, prompt_audio_sr=sr,
                              do_tn=False, seed=j.get('seed', 1234))
    x = resample_poly(audio.float().cpu().numpy().reshape(-1).astype(np.float64), 48000, osr)
    os.makedirs(os.path.dirname(j['out']), exist_ok=True)
    np.save(j['out'] + '.npy', x)
    sf.write(j['out'] + '.wav', x.astype(np.float32), 48000)
    meta = dict(text=j['text'], ref=os.path.basename(j['ref_wav']), **({'seed': j['seed']} if 'seed' in j else {}))
    json.dump(meta, open(j['out'] + '.json', 'w', encoding='utf-8'))
    print(os.path.basename(j['out']), f'{len(x) / 48000:.2f} s', flush=True)
