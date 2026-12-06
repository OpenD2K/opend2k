#!/usr/bin/env python3
"""Seed-VC (GPL-3.0, local) voice conversions for uk_ai_voices.py: Seed-VC's own inference.py, its models loaded once
per process, full precision, 30 diffusion steps, no pitch conditioning (picked by ear 2026-12-06). Run with the
Python of the venv in HOME (the Seed-VC checkout; its checkpoints download into HOME/checkpoints).

  seedvc_take.py HOME JOBS.json      JOBS: [{"source": WAV, "target": WAV, "out": DIR}], writes DIR/vc_*.wav
  seedvc_take.py HOME --serve SOCK   the same jobs from uk_ai_studio.py over a socket (serve.py)"""
import argparse, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
home = os.path.abspath(sys.argv[1])
os.chdir(home)  # inference.py finds its configs and checkpoints relative to the checkout
sys.path[:0] = [home, HERE]
import inference  # noqa: E402
import serve  # noqa: E402

_load, _models = inference.load_models, {}
inference.load_models = lambda args: _models.get(args.f0_condition) or _models.setdefault(args.f0_condition, _load(args))


def args(source='', target='', output=''):
    return argparse.Namespace(source=source, target=target, output=output, diffusion_steps=30, length_adjust=1.0,
                              inference_cfg_rate=0.7, f0_condition=False, auto_f0_adjust=False, semi_tone_shift=0,
                              checkpoint=None, config=None, fp16=False)


def run(_, jobs):
    for j in jobs:
        inference.main(args(j['source'], j['target'], j['out']))


if sys.argv[2] == '--serve':
    serve.serve(sys.argv[3], lambda: inference.load_models(args()), run)
else:
    import json
    run(None, json.load(open(sys.argv[2], encoding='utf-8')))
