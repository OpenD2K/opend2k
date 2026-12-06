#!/usr/bin/env python3
"""Generate the Emperor units' replies "over the radio" (docs/emperor-campaign.md G7) with Yandex SpeechKit.

Two reply sets (--set), each with 3 select + 3 order lines like the game's reply events, in two languages (--lang):
  crew      vehicles and aircraft (VSEL1-3 / VCONF1-3): the crew on the vehicle radio ("radio A");
  infantry  every Emperor infantry type except the Sardaukar, which keeps its original replies from the player's
            data (ISEL1-3 / ICONF1-3): a trooper on the gated infantry radio.
Lines: tools/voice/emperor_unit_radio.tsv (en) / emperor_unit_radio_ru.tsv (ru); the set is the event's first letter
(V = crew, I = infantry). Output: campaigns/emperor/voice/<EVENT>.AUD (en) and campaigns/emperor/voice/ru/<EVENT>.AUD
(ru, played when the speech language is Russian), played as samples E_<EVENT> (Session::unitVoice).

German / French / Spanish: --engine piper (Piper TTS, local; tools/voice/piper_take.py): male CC0 voices
(de_DE-thorsten-high, fr_FR-gilles-low, es_ES-davefx-medium); SpeechKit has no male German and no French / Spanish voice.
Ukrainian: --engine firered (FireRedTTS3, local; tools/voice/firered_take.py, the checkout + venv in --firered-home),
cloned per set from the Russian replies (campaigns/emperor/voice/ru/, the voice cut from between the radio bursts, with
their Russian text), so the Emperor's troops speak Ukrainian with a Russian accent; lines emperor_unit_radio_uk.tsv.

Voices (Yandex SpeechKit v3 stock voices; the owner's picks):
  crew      en `john` speed 1.15, pitch -90 ("john-gruff", 2026-11-25); ru `zahar` (neutral) speed 1.15, pitch -80
  infantry  en `john` speed 1.1, pitch +10 ("john-mid", 2026-11-26);    ru `anton` (neutral) speed 1.2
The announcer (emperor_announcer.py) is `john` 1.2 / -25 and `madirus` 1.1.

Radio framing, fully procedural (seeded noise, filters, envelopes); the targets are numbers measured once from the
original vehicle / infantry replies (third-octave shapes, durations, levels); no game audio is read, copied or
embedded here.
  crew ("radio A"):
    open:  a 1.5 ms key-up click + a 70 ms flat band-noise squelch burst (53 Hz +-2 dB flutter, RMS -25 dBFS) + a
           45 ms hiss tail; a carrier hiss (-60 dBFS) from key-up to key release; 420 ms gap;
    voice: trimmed, 48 kHz -> 22050 Hz, 350 Hz high-pass, one match-EQ FIR per set and language (the average
           spectrum of its 6 lines matched to the measured vehicle-reply curve, about 500-4000 Hz), 2.5:1 compressor
           at -22 dB, light tanh saturation (drive 1.8, 35 % mix), low-pass 7 kHz (2nd order), RMS -20.5 dBFS,
           soft limit -1.5 dBFS;
    close: 110 ms gap, a 70 ms close burst with a 2.5 ms key-release snap, a 55 ms squelch tail.
  infantry (gated: the original infantry replies have digital silence between the bursts and the voice):
    open:  key-up click + a 70 ms burst at RMS -27 dBFS + the 45 ms tail; a SILENT 410 ms gap (no carrier);
    voice: as the crew, but matched to the measured infantry-reply curve (narrower top: 4 kHz -12 dB, 5 kHz -15 dB),
           low-pass 5.5 kHz (4th order), RMS -18.9 dBFS;
    close: a silent 65 ms gap, a 72 ms close burst with the release snap and a 55 ms tail.
Noise seeds are fixed: the output is reproducible bit for bit from the cached takes.

The API key is read only from ~/.config/d2k/yandex_api_key (or --key) at run time, only when a take is not cached,
and is never printed or written (tools/voice/speechkit.py). Raw takes are cached in WORK/<cache>/<NAME>.npy (+ .json
with the request; NAME = the event without its set letter, e.g. SEL1):
  crew en raw-vehicle/john-gruff, infantry en raw-infantry/john-mid, crew ru raw-ru/crew-zahar-gruff,
  infantry ru raw-ru/inf-anton.
Rerunning re-processes the cache without API calls; --resynth calls the API again. Preview WAVs go to
WORK/preview-<set>[-ru]/.

  uv run --no-project --with numpy --with scipy python -I tools/voice/emperor_unit_radio.py
      [--set crew|infantry|all] [--lang en|ru|all] [--out DIR] [--work ~/.cache/opend2k/emperor-voice] [--resynth]
Needs: Python 3.10+, numpy, scipy."""
import argparse, json, os, subprocess, sys, wave
import numpy as np
from scipy.signal import butter, firwin2, resample_poly, sosfilt, welch

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import aud  # noqa: E402
import speechkit  # noqa: E402

SYNTH_SR, SR = speechkit.SYNTH_SR, 22050

# ---- measured targets (third-octave band levels, dB re the loudest band; averages over the original replies)
TO = np.array([100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300,
               8000, 10000])
TARGET_BURST = np.array([-41, -42, -38, -37, -36, -31, -29, -25, -22, -13, -7, -1, 0, -1, -3, -2, -5, -6, -9, -13, -18])
TARGET_VOICE = np.array([-40, -38, -37, -34, -28, -25, -19, -15, -15, -12, -9, -4, -1, -4, -4, -6, -7, -9, -13, -14, -19])
TARGET_GAP = np.array([-27, -24, -21, -21, -18, -19, -16, -14, -15, -12, -8, -4, -1, -2, -3, -3, -4, -7, -13, -15, -19])
# the infantry replies (A/H/O _ISEL1-3 / _ICONF1-3, 18 files): the voice band is narrower at the top
TARGET_VOICE_INF = np.array([-41, -40, -36, -38, -32, -29, -26, -21, -21, -16, -11, -2, 0, -2, 0, -3, -12, -15, -18, -19,
                             -21])

# crew: "radio A", the cleaner variant, closest to the measured vehicle framing
RADIO_CREW = dict(open_ms=70, gap1_ms=420, gap2_ms=110, close_ms=70, burst_rms=-25.0, flutter_hz=53, flutter_db=2.0,
                  click_db=3.0, open_tail_ms=45, close_tail_ms=55, carrier_rms=-60.0, voice_rms=-20.5,
                  comp=(2.5, -22), drive=(1.8, 0.35), lowpass=(7000, 2), target=TARGET_VOICE, seed=1998)
# infantry: gated (carrier_rms None = digital silence between the bursts and the voice)
RADIO_INF = dict(open_ms=70, gap1_ms=410, gap2_ms=65, close_ms=72, burst_rms=-27.0, flutter_hz=53, flutter_db=2.0,
                 click_db=3.0, open_tail_ms=45, close_tail_ms=55, carrier_rms=None, voice_rms=-18.9,
                 comp=(2.5, -22), drive=(1.8, 0.35), lowpass=(5500, 4), target=TARGET_VOICE_INF, seed=1977)

# (set, lang) -> voice settings and cache folder
SETS = {
    ('crew', 'en'): dict(voice=dict(voice='john', speed=1.15, pitch=-90), cache='raw-vehicle/john-gruff'),
    ('infantry', 'en'): dict(voice=dict(voice='john', speed=1.1, pitch=10), cache='raw-infantry/john-mid'),
    ('crew', 'ru'): dict(voice=dict(voice='zahar', role='neutral', speed=1.15, pitch=-80), cache='raw-ru/crew-zahar-gruff'),
    ('infantry', 'ru'): dict(voice=dict(voice='anton', role='neutral', speed=1.2), cache='raw-ru/inf-anton'),
}
# --engine piper (free, local, MIT; CC0 datasets, docs/ai-voices.md): male stock voices where SpeechKit has none.
PIPER_VOICES = {'de': 'de_DE-thorsten-high', 'fr': 'fr_FR-gilles-low', 'es': 'es_ES-davefx-medium'}
PIPER_LENGTH = {'crew': 1.0, 'infantry': 0.9}  # Piper length_scale (< 1 = faster)
PIPER_HOME = '/Volumes/T7/OpenD2K-work/emperor-voice/piper'
RADIOS = {'crew': RADIO_CREW, 'infantry': RADIO_INF}
SET_LETTER = {'crew': 'V', 'infantry': 'I'}
LINES = {l: 'emperor_unit_radio%s.tsv' % ('' if l == 'en' else '_' + l) for l in ('en', 'ru', 'de', 'fr', 'es', 'uk')}
FIRERED_HOME = os.path.expanduser('~/.cache/opend2k/firered-tts3')


def sos(kind, f, order=4): return butter(order, f, kind, fs=SR, output='sos')
HP_VOICE = butter(4, 350, 'highpass', fs=SR, output='sos')  # the TTS low end is far below the radio's band
def rms_db(x): return 20 * np.log10(np.sqrt((x ** 2).mean()) + 1e-12)
def at_rms(x, db): return x * 10 ** ((db - rms_db(x)) / 20)


def third(seg):
    f, P = welch(seg, SR, nperseg=min(1024, len(seg)))
    out = [P[(f >= c / 2 ** (1 / 6)) & (f < c * 2 ** (1 / 6))].sum() for c in TO]
    d = 10 * np.log10(np.array(out) + 1e-20)
    return d - d.max()


def shaping_fir(curve_db, n=511):
    """FIR whose third-octave response on white noise follows curve_db (band power -> PSD: minus 10log10 of the width)."""
    psd = curve_db - 10 * np.log10(TO / 1000)
    f = np.concatenate([[0], TO, [SR / 2]]) / (SR / 2)
    g = np.concatenate([[psd[0] - 12], psd, [psd[-1] - 12]])
    return firwin2(n, f, 10 ** ((g - g.max()) / 20))


def shaped_noise(rng, n, curve, iters=2):
    """White noise shaped to a third-octave target, with a measured correction pass."""
    cur = curve.astype(float).copy()
    for _ in range(iters):
        h = shaping_fir(cur)
        probe = np.convolve(np.random.default_rng(7).standard_normal(SR), h, 'same')
        cur = cur + np.clip(curve - third(probe), -10, 10)
    return np.convolve(rng.standard_normal(n + len(h)), h, 'same')[:n]


def compress(x, ratio, thr_db, att=0.003, rel=0.07):
    a1, r1 = np.exp(-1 / (att * SR)), np.exp(-1 / (rel * SR))
    ax = np.abs(x) / (np.abs(x).max() + 1e-12)
    env, e = np.empty_like(x), 0.0
    for i, v in enumerate(ax):
        c = a1 if v > e else r1
        e = c * e + (1 - c) * v
        env[i] = e
    edb = 20 * np.log10(env + 1e-9)
    return x * 10 ** (np.where(edb > thr_db, (thr_db - edb) * (1 - 1 / ratio), 0.0) / 20)


def trim(x, sr, db=-42, pad=0.02):
    n = int(sr * 0.01)
    e = np.convolve(np.abs(x), np.ones(n) / n, 'same')
    i = np.nonzero(e > e.max() * 10 ** (db / 20))[0]
    y = x[max(0, i[0] - int(pad * sr)):min(len(x), i[-1] + int(pad * sr))].copy()
    f = int(0.004 * sr)
    y[:f] *= np.linspace(0, 1, f)
    y[-f:] *= np.linspace(1, 0, f)
    return y


def voice_eq(takes, target):
    """One FIR for a voice: the average spectrum of its lines matched to the target curve."""
    cur = np.mean([third(sosfilt(HP_VOICE, t)) for t in takes], 0)
    corr = np.clip(target - cur, -20, 12)
    corr -= corr.max()
    f = np.concatenate([[0], TO, [SR / 2]]) / (SR / 2)
    g = np.concatenate([[corr[0] - 6], corr, [corr[-1] - 6]])
    return firwin2(511, f, 10 ** (g / 20))


def key_click(rng, kind, db_over, ref_peak):
    """Key-up / key-release transient: a 1.5-2.5 ms broadband snap (decaying band-limited impulse + a small step)."""
    n = int((0.0015 if kind == 'open' else 0.0025) * SR)
    t = np.arange(n) / SR
    z = rng.standard_normal(n) * np.exp(-t / (0.0006 if kind == 'open' else 0.0009))
    step = (1 if kind == 'open' else -1) * np.exp(-t / 0.0012) * 0.8
    c = sosfilt(sos('highpass', 400, 2), z + step)
    return c / (np.abs(c).max() + 1e-12) * ref_peak * 10 ** (db_over / 20)


def burst(rng, r, kind):
    """Squelch burst: a flat band-noise box (abrupt key edge), measured spectrum, ~50 Hz flutter, then a hiss tail."""
    ms = r['open_ms'] if kind == 'open' else r['close_ms']
    n = int(ms / 1000 * SR)
    t = np.arange(n) / SR
    z = shaped_noise(rng, n, TARGET_BURST)
    ph = rng.uniform(0, 2 * np.pi)
    z = z * 10 ** (r['flutter_db'] / 2 * np.sin(2 * np.pi * r['flutter_hz'] * t + ph) / 20)
    f = int(0.003 * SR)
    z[-f:] *= np.linspace(1, 0.3, f)  # squelch closing edge (fast, not a fade)
    z = at_rms(z, r['burst_rms'])
    tail_n = int((r['open_tail_ms'] if kind == 'open' else r['close_tail_ms']) / 1000 * SR)
    tt = np.arange(tail_n) / SR
    tail_curve = TARGET_BURST + np.where(TO >= 2000, 3, -3)  # the tail is a little brighter than the box
    tail = shaped_noise(rng, tail_n, tail_curve) * np.exp(-tt / (0.012 if kind == 'open' else 0.016))
    tail = tail * 10 ** ((r['burst_rms'] - 6 - rms_db(tail[:int(0.004 * SR)])) / 20)  # starts 6 dB under the box
    click = key_click(rng, kind, r['click_db'], np.abs(z).max())
    out = np.concatenate([z, tail])
    if kind == 'open':
        out[:len(click)] += click
    else:
        out[n - len(click) // 2: n - len(click) // 2 + len(click)] += click  # release snap at the squelch edge
    return out


def radio_voice(x, eq, r):
    v = np.convolve(sosfilt(HP_VOICE, x), eq, 'same')
    v = compress(v, *r['comp'])
    d, mix = r['drive']
    v = v / np.abs(v).max()
    v = (1 - mix) * v + mix * np.tanh(d * v) / np.tanh(d)
    v = sosfilt(sos('lowpass', *r['lowpass']), v)  # saturation harmonics back into the band
    v = at_rms(v, r['voice_rms'])
    lim = 10 ** (-1.5 / 20)
    if np.abs(v).max() > lim:  # soft limit the odd peak (no hard clipping)
        knee = 0.75 * lim
        o = np.abs(v) > knee
        v[o] = np.sign(v[o]) * (knee + (lim - knee) * np.tanh((np.abs(v[o]) - knee) / (lim - knee)))
    return v


def frame(v, r, seed):
    rng = np.random.default_rng(seed)
    ob, cb = burst(rng, r, 'open'), burst(rng, r, 'close')
    g1, g2 = int(r['gap1_ms'] / 1000 * SR), int(r['gap2_ms'] / 1000 * SR)
    on, cn = int(r['open_ms'] / 1000 * SR), int(r['close_ms'] / 1000 * SR)
    s = on + g1 + len(v) + g2
    if r['carrier_rms'] is None:  # gated: silence between the bursts and the voice
        y = np.zeros(s + len(cb))
    else:
        total = s + len(cb)
        y = np.zeros(total + len(ob))
        # carrier hiss from the key-up edge to the key release; it rises in 15 ms after the open burst
        car = at_rms(shaped_noise(rng, total - on - len(cb) + cn, TARGET_GAP), r['carrier_rms'])
        rise = int(0.015 * SR)
        car[:rise] *= np.linspace(0, 1, rise)
        y[on:on + len(car)] += car
    y[:len(ob)] += ob
    y[on + g1:on + g1 + len(v)] += v
    y[s:s + len(cb)] += cb
    return y[:s + len(cb)]


def piper_take(rawdir, name, text, lang, kind, a):
    model = os.path.join(a.piper_home, 'voices', PIPER_VOICES[lang] + '.onnx')
    want = dict(text=text, model=os.path.basename(model), length_scale=PIPER_LENGTH[kind])
    cache, meta = os.path.join(rawdir, name + '.npy'), os.path.join(rawdir, name + '.json')
    if not a.resynth and os.path.exists(cache) and os.path.exists(meta) and json.load(open(meta, encoding='utf-8')) == want:
        return np.load(cache), False
    subprocess.run([os.path.join(a.piper_home, 'venv', 'bin', 'python'), os.path.join(HERE, 'piper_take.py'), model, rawdir,
                    name, text, str(PIPER_LENGTH[kind])], check=True, capture_output=True)
    return np.load(cache), True


def russian_reference(kind, a):
    """The set's Russian replies as one FireRedTTS3 reference: (wav path, transcript path) in WORK."""
    import soundfile as sf
    ru_dir = os.path.join(REPO, 'campaigns', 'emperor', 'voice', 'ru')
    lines = [ln for ln in speechkit.read_lines(os.path.join(HERE, LINES['ru'])) if ln[0].startswith(SET_LETTER[kind])]
    parts, texts = [], []
    for ev, text, _ in lines:
        sr, s = aud.decode(open(os.path.join(ru_dir, ev + '.AUD'), 'rb').read())[:2]
        x = np.asarray(s, np.float64) / 32768
        hop = int(sr * 0.01)  # the longest loud stretch (gaps under 120 ms joined): the voice, not the bursts
        e = np.array([np.sqrt((x[i:i + hop] ** 2).mean()) for i in range(0, len(x) - hop, hop)])
        on = 20 * np.log10(e + 1e-9) > 20 * np.log10(e.max()) - 30
        best, run, end = 0, 0, 0
        for i in range(len(on)):
            run = run + 1 if on[i:i + 12].any() else 0
            if run > best:
                best, end = run, i + 1
        parts += [x[max(0, end - best) * hop:end * hop], np.zeros(int(0.3 * sr))]
        texts.append(text)
    os.makedirs(a.work, exist_ok=True)
    wav, txt = os.path.join(a.work, f'ref-ru-{kind}.wav'), os.path.join(a.work, f'ref-ru-{kind}.txt')
    y = np.concatenate(parts[:-1])
    sf.write(wav, (y / np.abs(y).max() * 0.9).astype(np.float32), sr)
    open(txt, 'w', encoding='utf-8').write(' '.join(texts))
    return wav, txt


def firered_takes(kind, lines, rawdir, a):
    import tempfile
    from uk_ai_voices import caps_stress
    wav, txt = russian_reference(kind, a)
    jobs = []
    for ev, _text, spoken in lines:
        out, want = os.path.join(rawdir, ev[1:]), dict(text=caps_stress(spoken), ref=os.path.basename(wav))
        if a.resynth or not os.path.exists(out + '.json') or json.load(open(out + '.json', encoding='utf-8')) != want:
            jobs.append(dict(out=out, text=want['text'], ref_wav=wav, ref_text=txt))
    if jobs:
        with tempfile.NamedTemporaryFile('w', suffix='.json', delete=False, encoding='utf-8') as f:
            json.dump(jobs, f, ensure_ascii=False)
        subprocess.run([os.path.join(a.firered_home, '.venv', 'bin', 'python'), os.path.join(HERE, 'firered_take.py'),
                        a.firered_home, f.name], check=True, env=dict(os.environ, FIRERED_WEIGHT_DTYPE='bfloat16'))
        os.unlink(f.name)
    return {ev: np.load(os.path.join(rawdir, ev[1:] + '.npy')) for ev, _, _ in lines}, len(jobs)


def generate(kind, lang, a):
    if a.engine == 'piper':
        SETS[(kind, lang)] = dict(cache=f'raw-piper/{kind}-{PIPER_VOICES[lang]}')
    if a.engine == 'firered':
        SETS[(kind, lang)] = dict(cache=f'raw-firered/{kind}-ru-accent')
    cfg, r = SETS[(kind, lang)], RADIOS[kind]
    letter = SET_LETTER[kind]
    lines = [ln for ln in speechkit.read_lines(os.path.join(HERE, LINES[lang])) if ln[0].startswith(letter)]
    if len(lines) != 6:
        sys.exit(f'{LINES[lang]}: expected 6 {kind} lines ({letter}SEL1-3 / {letter}CONF1-3), found {len(lines)}')
    out = a.out or os.path.join(REPO, 'campaigns', 'emperor', 'voice', '' if lang == 'en' else lang)
    rawdir = os.path.join(a.work, cfg['cache'])
    preview = os.path.join(a.work, f'preview-{kind}' + ('' if lang == 'en' else '-' + lang))
    for d in (out, preview):
        os.makedirs(d, exist_ok=True)
    # the voice EQ is fitted to all lines of the set together, so every line is processed on each run
    takes, calls = [], 0
    if a.engine == 'firered':
        raw, calls = firered_takes(kind, lines, rawdir, a)
    for ev, _text, spoken in lines:
        if a.engine == 'firered':
            takes.append(trim(resample_poly(trim(raw[ev], SYNTH_SR), 147, 320), SR))
            continue
        if a.engine == 'piper':
            x48, new = piper_take(rawdir, ev[1:], spoken, lang, kind, a)
        else:
            x48, new = speechkit.take(rawdir, ev[1:], spoken, cfg['voice'], a.key, a.resynth)
        calls += new
        takes.append(trim(resample_poly(trim(x48, SYNTH_SR), 147, 320), SR))
    eq = voice_eq(takes, r['target'])
    total = 0
    for i, ((ev, text, _), x) in enumerate(zip(lines, takes), 1):
        v = radio_voice(x, eq, r)
        y = frame(v, r, r['seed'] * 100 + i)
        pcm = np.round(np.clip(y, -1, 1) * 32767).astype(np.int16)
        data = aud.encode(pcm, SR)
        with open(os.path.join(out, ev + '.AUD'), 'wb') as f:
            f.write(data)
        with wave.open(os.path.join(preview, ev + '.wav'), 'wb') as w:
            w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes(pcm.tobytes())
        total += len(data)
        print(f'{ev:7s} {len(y) / SR:4.2f} s (voice {len(v) / SR:4.2f} s)  voice rms {rms_db(v):5.1f}  '
              f'peak {20 * np.log10(np.abs(y).max()):5.1f}  {len(data):6d} B  "{text}"', flush=True)
    print(f'{kind}/{lang}: {len(lines)} lines ({calls} synthesized), {total / 1024:.0f} KB -> {out}')


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--set', dest='kind', choices=['crew', 'infantry', 'all'], default='all')
    ap.add_argument('--lang', choices=['en', 'ru', 'de', 'fr', 'es', 'uk', 'all'], default='all')
    ap.add_argument('--out', help='output folder (default: campaigns/emperor/voice for en, .../voice/ru for ru)')
    ap.add_argument('--work', default=os.path.expanduser('~/.cache/opend2k/emperor-voice'))
    ap.add_argument('--engine', choices=['yandex', 'piper', 'firered'], default='yandex')
    ap.add_argument('--firered-home', default=FIRERED_HOME)
    ap.add_argument('--piper-home', default=PIPER_HOME)
    ap.add_argument('--key', default=speechkit.DEFAULT_KEY)
    ap.add_argument('--resynth', action='store_true', help='call the API again even when a cached take exists')
    a = ap.parse_args()
    for lang in (['en', 'ru', 'de'] if a.lang == 'all' else [a.lang]):
        if a.engine == 'piper' and lang not in PIPER_VOICES:
            sys.exit('--engine piper: de, fr, es only')
        if (a.engine == 'firered') != (lang == 'uk'):
            sys.exit('--lang uk needs --engine firered (and firered does uk only)')
        for kind in (['crew', 'infantry'] if a.kind == 'all' else [a.kind]):
            if a.engine == 'yandex' and (kind, lang) not in SETS:
                sys.exit(f'no SpeechKit voice for {lang}')
            generate(kind, lang, a)


if __name__ == '__main__':
    main()
