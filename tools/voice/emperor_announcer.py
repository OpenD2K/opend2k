#!/usr/bin/env python3
"""Generate the Emperor house's in-battle announcer (docs/emperor-campaign.md G7) with Yandex SpeechKit or Piper.

One AUD per announcer event, in three languages (--lang):
  en  tools/voice/emperor_announcer.tsv, the stock English voice `john` with the "crisp" delivery picked by the
      owner (speed 1.2, pitch shift -25) -> campaigns/emperor/voice/<EVENT>.AUD;
  ru  tools/voice/emperor_announcer_ru.tsv, the stock Russian voice `madirus` (speed 1.1; it takes no role), picked
      by the owner 2026-11-26 -> campaigns/emperor/voice/ru/<EVENT>.AUD (played when the speech language is
      Russian; SoundBank falls back to the English file for a missing one);
  uk  tools/voice/emperor_announcer_uk.tsv, Piper TTS (local, MIT; tools/voice/piper_take.py run with the venv in
      --piper-home) voice uk_UA-ukrainian_tts-medium, speaker mykyta (length_scale 0.9), picked by the owner
      2026-12-06 -> campaigns/emperor/voice/uk/<EVENT>.AUD (played when the speech language is Ukrainian). The TSV's
      third column marks the stressed vowels (U+0301), which this voice needs.
Every take is then processed the same way:
  1. silence trimmed (-42 dB under the peak, 30 ms pad, 5 ms fades), resampled 48 kHz -> 22050 Hz;
  2. light announcer processing: high-pass 140 Hz, low-pass 7 kHz, a small 2-4.5 kHz presence lift, a 2.5:1
     compressor (dry: no room, no radio effect);
  3. level matched to the game's announcer speech: active RMS -15.2 dBFS (samples above -40 dBFS), peaks held
     under -0.3 dBFS by a soft limiter (constants measured once from the English announcer lines; no game
     audio is read here);
  4. padded with digital silence to the original announcer's lead / tail per event (PAD below; --pad overrides,
     --no-pad keeps the bare 30 ms trim pad);
  5. written as 22050 Hz mono Westwood AUD (IMA ADPCM, the game's speech format; tools/voice/aud.py) to
     OUT/<EVENT>.AUD, and preview WAVs to WORK/preview[-ru]/.

No game audio is used anywhere. The API key is read only from ~/.config/d2k/yandex_api_key (or --key) at run time,
only for a take that is not cached, and is never printed or written (tools/voice/speechkit.py). Raw takes are
cached in WORK/raw/ (en), WORK/raw-ru/ann-madirus/ (ru) and WORK/raw-uk/ann-mykyta/ (uk): rerunning re-processes
without synthesis; --resynth synthesizes again. --piper-home holds venv/ (Python with piper-tts, numpy, scipy) and
voices/<model>.onnx + .onnx.json (from huggingface.co/rhasspy/piper-voices).

  uv run --no-project --with numpy --with scipy python -I tools/voice/emperor_announcer.py [--lang en|ru|uk]
      [--out DIR] [--work ~/.cache/opend2k/emperor-voice] [--only REGEX] [--resynth]
      [--pad EVENT=LEAD:TAIL ...] [--no-pad] [--piper-home DIR]
Needs: Python 3.10+, numpy, scipy."""
import argparse, json, os, re, subprocess, sys, wave
import numpy as np
from scipy.signal import butter, resample_poly, sosfilt

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import aud  # noqa: E402
import speechkit  # noqa: E402

SYNTH_SR, SR = speechkit.SYNTH_SR, 22050
# Per language: the lines, the voice (the owner's picks) and where the takes / files go.
LANGS = {
    'en': dict(lines='emperor_announcer.tsv', voice=dict(voice='john', speed=1.2, pitch=-25),  # "crisp", 2026-11-25
               raw='raw', out='', preview='preview'),
    'ru': dict(lines='emperor_announcer_ru.tsv', voice=dict(voice='madirus', speed=1.1),  # 2026-11-26
               raw=os.path.join('raw-ru', 'ann-madirus'), out='ru', preview='preview-ru'),
    'uk': dict(lines='emperor_announcer_uk.tsv',  # Piper, 2026-12-06
               piper=dict(model='uk_UA-ukrainian_tts-medium', speaker=1, length_scale=0.9),
               raw=os.path.join('raw-uk', 'ann-mykyta'), out='uk', preview='preview-uk'),
}
PIPER_HOME = '/Volumes/T7/OpenD2K-work/emperor-voice/piper'  # as emperor_unit_radio.py
TARGET_RMS_DB = -15.2   # the English announcer lines: mean active RMS (|x| > 0.01) -15.2 dBFS, peaks about -0.2 dBFS
PEAK_DB = -0.3

# Silence around each line, in ms (lead, tail) = the total silence at the start / end of the file, the trim pad
# included. The game's speech queue (Sound__UpdateSpeech 0x46faa0, re/notes/audio.md section 3) starts the next
# queued line one frame after channel 0 goes idle, so the pause between two lines spoken back to back (PORTORDER ->
# FRIGATEIN5, BUILDREADY -> NEWOPTIONS, ...) is only the silence baked into the files. Of the original announcers
# only the Atreides one has pauses: leads 0-17 ms, tails about 0.2-0.56 s (GAMESFXEng/AI_*.AUD, measured with a
# -42 dB-under-peak envelope; the Harkonnen tails are about 40 ms, the Ordos ones a few ms of reverb). Ours follow
# the Atreides file of the same event (tail rounded to 10 ms; leads stay at the 30 ms trim pad, which already covers
# the original 0-17 ms). Same for both languages. Measured once; no game audio is read here.
PAD_DEFAULT = (30, 430)   # events without an Atreides file (HARVLOST, HARVSTUCK): the Atreides median tail
PAD = {
    'BUILDREADY': (30, 430), 'UNITREADY': (30, 70), 'NEWOPTIONS': (30, 500), 'STARPORTOPTN': (30, 520),
    'UPGRADEOPTN': (30, 470), 'LOWPOWER': (30, 140), 'SILOSNEEDED': (30, 80), 'LOWMONEY': (30, 510),
    'TRAINING': (30, 240), 'BUILDING': (30, 220), 'BUILDUPGRADE': (30, 380), 'ONHOLD': (30, 170),
    'CANCELLED': (30, 500), 'SELL': (30, 250), 'PRIMARY': (30, 480), 'CANTBUILD': (30, 410), 'CANTDEPLOY': (30, 380),
    'NOROOM': (30, 450), 'DEATHPREPPING': (30, 440), 'DEATHREADY': (30, 500), 'DEATHLAUNCHED': (30, 510),
    'PORTORDER': (30, 490),   # AI_ORDER: the pause before the delivery countdown (owner feedback 2026-11-26)
    'FRIGATEIN5': (30, 560), 'FRIGATEIN4': (30, 500), 'FRIGATEIN3': (30, 530), 'FRIGATEIN2': (30, 240),
    'FRIGATEIN1': (30, 350), 'REINFORCE': (30, 390), 'UNDERATTACK': (30, 510), 'HARVATTACK': (30, 500),
    'ENEMYAPPROACH': (30, 450), 'BUILDINGLOST': (30, 530), 'UNITLOST': (30, 230), 'CAPTURE': (30, 530),
    'REPAIRUNIT': (30, 390), 'UNITREPAIRED': (30, 500), 'WORMSIGN': (30, 290), 'WORMATTACK': (30, 510),
    'RETREAT': (30, 340), 'GUARDING': (30, 300), 'MISSIONWON': (30, 450), 'MISSIONFAILED': (30, 310),
    'MISSIONABORT': (30, 30), 'GAMESAVED': (30, 440), 'GAMELOADED': (30, 390),
}
TRIM_PAD_MS = 30  # trim() leaves this much (minus the 5 ms fade) at each end


def hp(x, f): return sosfilt(butter(2, f, 'highpass', fs=SR, output='sos'), x)
def lp(x, f): return sosfilt(butter(4, f, 'lowpass', fs=SR, output='sos'), x)
def bp(x, lo, hi): return sosfilt(butter(2, [lo, hi], 'bandpass', fs=SR, output='sos'), x)


def trim(x, sr, db=-42, pad=0.03):
    n = int(sr * 0.01)
    e = np.convolve(np.abs(x), np.ones(n) / n, 'same')
    i = np.nonzero(e > e.max() * 10 ** (db / 20))[0]
    y = x[max(0, i[0] - int(pad * sr)):min(len(x), i[-1] + int(pad * sr))].copy()
    f = int(0.005 * sr)
    y[:f] *= np.linspace(0, 1, f)
    y[-f:] *= np.linspace(1, 0, f)
    return y


def compress(x, ratio=2.5, thr_db=-16, att=0.003, rel=0.08):
    a1, r1 = np.exp(-1 / (att * SR)), np.exp(-1 / (rel * SR))
    ax = np.abs(x) / (np.abs(x).max() + 1e-12)
    env, e = np.zeros_like(x), 0.0
    for n, v in enumerate(ax):
        c = a1 if v > e else r1
        e = c * e + (1 - c) * v
        env[n] = e
    edb = 20 * np.log10(env + 1e-9)
    return x * 10 ** (np.where(edb > thr_db, (thr_db - edb) * (1 - 1 / ratio), 0.0) / 20)


def level(x):
    x = x / (np.abs(x).max() + 1e-12)
    for _ in range(4):  # the soft limiter changes the RMS a little: converge
        a = x[np.abs(x) > 0.01]
        x = x * 10 ** ((TARGET_RMS_DB - 20 * np.log10(np.sqrt((a ** 2).mean()))) / 20)
        lim = 10 ** (PEAK_DB / 20)
        knee = 0.7 * lim
        over = np.abs(x) > knee
        x[over] = np.sign(x[over]) * (knee + (lim - knee) * np.tanh((np.abs(x[over]) - knee) / (lim - knee)))
    return x


def piper_take(rawdir, name, text, p, home, resynth):
    """The cached Piper take, as speechkit.take (the request in NAME.json; piper_take.py writes both files)."""
    want = dict(text=text, model=p['model'] + '.onnx', length_scale=p['length_scale'], speaker=p['speaker'])
    cache, meta = os.path.join(rawdir, name + '.npy'), os.path.join(rawdir, name + '.json')
    if not resynth and os.path.exists(cache) and os.path.exists(meta):
        with open(meta, encoding='utf-8') as f:
            if json.load(f) == want:
                return np.load(cache), False
    subprocess.run([os.path.join(home, 'venv', 'bin', 'python'), os.path.join(HERE, 'piper_take.py'),
                    os.path.join(home, 'voices', p['model'] + '.onnx'), rawdir, name, text, str(p['length_scale']),
                    str(p['speaker'])], check=True, capture_output=True)
    return np.load(cache), True


def process(x48):
    x = trim(resample_poly(trim(x48, SYNTH_SR), 147, 320), SR)
    y = lp(hp(x, 140), 7000)
    y = y + 0.25 * bp(y, 2000, 4500)
    return level(compress(y))


def pad(y, lead_ms, tail_ms):
    """Digital silence so the file has about lead_ms / tail_ms of silence at its ends (the trim pad counted)."""
    n = lambda ms: int(SR * max(0, ms - TRIM_PAD_MS) / 1000)
    return np.concatenate([np.zeros(n(lead_ms)), y, np.zeros(n(tail_ms))])


def parse_pad(s):
    ev, _, v = s.partition('=')
    lead, _, tail = v.partition(':')
    try:
        return ev.strip().upper(), (int(lead), int(tail))
    except ValueError:
        raise argparse.ArgumentTypeError(f'--pad wants EVENT=LEAD:TAIL in ms, got {s!r}')


def stats(x):
    a = x[np.abs(x) > 0.01]
    return 20 * np.log10(np.sqrt((a ** 2).mean())), 20 * np.log10(np.abs(x).max())


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--lang', choices=sorted(LANGS), default='en')
    ap.add_argument('--lines', help="TSV of lines (default: the language's)")
    ap.add_argument('--out', help='output folder (default: campaigns/emperor/voice for en, .../voice/<lang> otherwise)')
    ap.add_argument('--work', default=os.path.expanduser('~/.cache/opend2k/emperor-voice'))
    ap.add_argument('--key', default=speechkit.DEFAULT_KEY)
    ap.add_argument('--only', help='regex over event names')
    ap.add_argument('--resynth', action='store_true', help='call the API again even when a cached take exists')
    ap.add_argument('--pad', type=parse_pad, action='append', default=[], metavar='EVENT=LEAD:TAIL',
                    help='silence at the start / end of one line in ms, trim pad included (overrides PAD)')
    ap.add_argument('--no-pad', action='store_true', help='only the 30 ms trim pad on every line')
    ap.add_argument('--piper-home', default=PIPER_HOME, help='venv/ + voices/ for the Piper languages (uk)')
    a = ap.parse_args()
    L = LANGS[a.lang]
    out = a.out or os.path.join(REPO, 'campaigns', 'emperor', 'voice', L['out'])
    lines = [ln for ln in speechkit.read_lines(a.lines or os.path.join(HERE, L['lines']))
             if not a.only or re.search(a.only, ln[0])]
    rawdir, preview = os.path.join(a.work, L['raw']), os.path.join(a.work, L['preview'])
    for d in (out, rawdir, preview):
        os.makedirs(d, exist_ok=True)
    pads = dict(PAD, **dict(a.pad))
    total = calls = 0
    for ev, text, spoken in lines:
        if 'piper' in L:
            x48, new = piper_take(rawdir, ev, spoken, L['piper'], a.piper_home, a.resynth)
        else:
            x48, new = speechkit.take(rawdir, ev, spoken, L['voice'], a.key, a.resynth)
        calls += new
        y = process(x48)
        lead, tail = (TRIM_PAD_MS, TRIM_PAD_MS) if a.no_pad else pads.get(ev, PAD_DEFAULT)
        y = pad(y, lead, tail)
        pcm = np.round(np.clip(y, -1, 1) * 32767).astype(np.int16)
        data = aud.encode(pcm, SR)
        with open(os.path.join(out, ev + '.AUD'), 'wb') as f:
            f.write(data)
        with wave.open(os.path.join(preview, ev + '.wav'), 'wb') as w:
            w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes(pcm.tobytes())
        total += len(data)
        rms, pk = stats(y)
        print(f'{ev:14s} {len(y) / SR:4.2f} s  pad {lead:3d}/{tail:3d} ms  rms {rms:5.1f}  peak {pk:5.1f}  {len(data):6d} B  "{text}"', flush=True)
    print(f'{len(lines)} lines ({calls} synthesized), {total / 1024:.0f} KB -> {out}')


if __name__ == '__main__':
    main()
