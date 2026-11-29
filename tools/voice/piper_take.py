#!/usr/bin/env python3
"""Piper TTS (MIT, local) raw takes for emperor_unit_radio.py --engine piper. Run with the Python of the venv that has
piper-tts (default /Volumes/T7/OpenD2K-work/emperor-voice/piper/venv): writes DIR/<NAME>.npy (48 kHz float) + .json
(text + voice file + length_scale), like speechkit.take. Usage: piper_take.py MODEL.onnx DIR NAME TEXT LENGTH_SCALE"""
import json, os, sys
import numpy as np
from piper import PiperVoice, SynthesisConfig

os.makedirs(sys.argv[2], exist_ok=True)
model, out, name, text, ls = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4], float(sys.argv[5])
voice = PiperVoice.load(model)
parts = [c.audio_float_array for c in voice.synthesize(text, SynthesisConfig(length_scale=ls))]
x = np.concatenate(parts).astype(np.float64)
sr = voice.config.sample_rate
from math import gcd
g = gcd(48000, sr)
from scipy.signal import resample_poly
x = resample_poly(x, 48000 // g, sr // g)
np.save(f'{out}/{name}.npy', x)
json.dump(dict(text=text, model=model.split('/')[-1], length_scale=ls), open(f'{out}/{name}.json', 'w'))
