#!/usr/bin/env python3
"""Generate OpenD2K's Ukrainian AI voices for the game's original speech (docs/languages.md "Ukrainian").

Lines: tools/voice/uk_ai_voices.tsv (sample, voice m/f/-, English, Ukrainian with stress marks). Each line is
synthesized locally (--engine):
  piper    Piper TTS (tools/voice/piper_take.py, the venv in --piper-home), voice uk_UA-ukrainian_tts-medium:
           speaker mykyta for the men's original voices, tetiana for the women's; reads the U+0301 stress marks;
  firered  FireRedTTS3 (tools/voice/firered_take.py, the checkout + venv in --firered-home) in the original
           character's voice without the English accent ("bootstrap"): per original voice (AI, HI, OI and the unit
           sets A_E, A_F, ... O_V) the character first says some of its own Ukrainian lines, cloned from its original
           English reference (--firered-refs: <SET>.wav + <SET>.txt, made locally from the player's GAMESFXEng),
           then says them again --boot-rounds times, each round cloned from the previous round's clip (the English
           recording feeds only round 1: the accent fades, the voice stays; 4 rounds picked by ear 2026-12-06); the
           last clip is the reference for every line of the set. A set with <SET>.vc.wav in --firered-refs takes
           every line the "vc=1" way below (Piper, then Seed-VC into that clip) instead: the Atreides announcer (AI),
           whose breathy original made every FireRed clone rough; her .vc.wav is cut from her least breathy original
           lines (MAP2B, MFAIL, WSIGN, POWER, GUARD) and Piper is Tetiana (picked by ear 2026-12-06). It ignores U+0301, so the stressed
           vowel is sent as a capital letter instead (the rest lower case). An optional fifth TSV column: "seed=N"
           regenerates a line differently; "say=TEXT" (underscores for spaces) is what the model is told to say
           instead, a respelling for a word it keeps stressing wrong; "vc=1" takes the line from Piper instead (its
           stress, which FireRedTTS3 gets wrong in some words, e.g. «слу́хаюсь») and re-voices it into the character's
           last Ukrainian clip with Seed-VC voice conversion (GPL-3.0; the checkout + .venv in --seedvc-home);
           "tempo=X" speeds the line up X times instead of matching the original's length (--orig).
--orig DIR (the player's GAMESFXEng, read locally only for timing): each line is sped up (ffmpeg atempo, pitch kept)
to the length of the original's voice, at most --max-tempo times (the Ukrainian lines have about 50 % more
syllables: unsped they run 12 % longer, the unit replies 22-33 %). Then:
  announcer lines (AI_ / HI_ / OI_): the Emperor announcer's processing (emperor_announcer.process: trim, light EQ,
      compressor, level) and its per-event silence tail (the Atreides original's; the campaign-map lines get the
      default tail); the Ordos announcer (OI_) also gets the robot effect of --ordos-robot (the original Ordos voice
      is machine-like: its envelope pulses at about 22 Hz, the others' do not): ring = ring modulation, comb = a
      metallic 5 ms comb with feedback (the default, picked by ear), both = comb then ring, none;
  unit replies (A_ / H_ / O_ / G_): the Emperor units' procedural radio (emperor_unit_radio: vehicle replies *VSEL /
      *VCONF on the crew radio, every other reply on the gated infantry radio), the EQ fitted per voice and radio;
      the Ordos replies (O_) first get a short room reverb and the announcer's comb, for a synthetic voice.
Written as 22050 Hz mono Westwood AUD to OUT/GAMESFX/<SAMPLE>.AUD. The game plays them for the Ukrainian speech
language from <pref path>/Voices/uk-ai (macOS: ~/Library/Application Support/OpenD2K/Dune 2000/Voices/uk-ai); a
sample missing there plays the English original. Without --orig no game audio is read.

  python -I tools/voice/uk_ai_voices.py --out DIR [--engine piper|firered] [--orig GAMESFXEng] [--max-tempo 1.4]
      [--piper-home DIR] [--firered-home DIR --firered-refs DIR] [--seedvc-home DIR] [--work DIR] [--only REGEX] [--resynth]
Needs: Python 3.10+, numpy, scipy; the Piper venv as for emperor_announcer.py --lang uk."""
import argparse, hashlib, json, os, re, subprocess, sys, tempfile, wave
import numpy as np
from scipy.signal import resample_poly

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import aud  # noqa: E402
import emperor_announcer as ea  # noqa: E402
import emperor_unit_radio as ur  # noqa: E402
import serve  # noqa: E402

SR = ea.SR
FIRERED_REFS = os.path.expanduser('~/.cache/opend2k/uk-ai-firered/refs')
SEEDVC_HOME = os.path.expanduser('~/.cache/opend2k/seed-vc')
MODEL = 'uk_UA-ukrainian_tts-medium'
SPEAKERS = {'m': ('mykyta', 1), 'f': ('tetiana', 2)}
LENGTH = 0.9
# The announcer's sample suffix -> the Emperor announcer event whose silence tail it takes (emperor_announcer.PAD).
EVENT = {'BDRDY': 'BUILDREADY', 'UNRDY': 'UNITREADY', 'NEWOP': 'NEWOPTIONS', 'SPORT': 'STARPORTOPTN',
         'UPGOP': 'UPGRADEOPTN', 'POWER': 'LOWPOWER', 'SILOS': 'SILOSNEEDED', 'MONEY': 'LOWMONEY', 'TRAIN': 'TRAINING',
         'BUILD': 'BUILDING', 'UPGRD': 'BUILDUPGRADE', 'HOLD': 'ONHOLD', 'CANCL': 'CANCELLED', 'SELL': 'SELL',
         'PRMRY': 'PRIMARY', 'PLACE': 'CANTBUILD', 'DPLOY': 'CANTDEPLOY', 'NROOM': 'NOROOM', 'PREP': 'DEATHPREPPING',
         'DHRDY': 'DEATHREADY', 'LAUNC': 'DEATHLAUNCHED', 'ORDER': 'PORTORDER', '5MIN': 'FRIGATEIN5',
         '4MIN': 'FRIGATEIN4', '3MIN': 'FRIGATEIN3', '2MIN': 'FRIGATEIN2', '1MIN': 'FRIGATEIN1', 'REINF': 'REINFORCE',
         'ATACK': 'UNDERATTACK', 'HATTK': 'HARVATTACK', 'ENEMY': 'ENEMYAPPROACH', 'BLOST': 'BUILDINGLOST',
         'ULOST': 'UNITLOST', 'CAPT': 'CAPTURE', 'MEND': 'REPAIRUNIT', 'GANEW': 'UNITREPAIRED', 'WSIGN': 'WORMSIGN',
         'WATTK': 'WORMATTACK', 'RUN': 'RETREAT', 'GUARD': 'GUARDING', 'MWIN': 'MISSIONWON', 'MFAIL': 'MISSIONFAILED',
         'ABORT': 'MISSIONABORT', 'GSAVE': 'GAMESAVED', 'GLOAD': 'GAMELOADED'}


def caps_stress(text):
    """FireRedTTS3 spelling: lower case, the vowel before each U+0301 as a capital, the marks dropped."""
    out = []
    for c in text.lower():
        if c == '\u0301' and out:
            out[-1] = out[-1].upper()
        else:
            out.append(c)
    return ''.join(out)


def spoken(uk, extra, firered):
    """What the engine is told to say: the "say=" respelling (underscores for spaces) or the line's text. FireRedTTS3
    gets stress marks as capitals (caps_stress); a respelling without marks is sent as typed (its own capitals)."""
    t = extra.get('say', '').replace('_', ' ') or uk
    return caps_stress(t) if firered and (t is uk or '\u0301' in t) else t


def voice_set(name):
    """The original voice a sample belongs to: AI / HI / OI, or the unit set (A_E, A_F, ..., O_V)."""
    p, s = name.split('_', 1)
    return p if p.endswith('I') else p + '_' + s[0]


def run_firered(jobs, a):
    """Make the jobs whose cached take (OUT.npy + OUT.json) is missing or was made from another request."""
    todo = []
    for j in jobs:
        want = dict(text=j['text'], ref=os.path.basename(j['ref_wav']), **({'seed': j['seed']} if 'seed' in j else {}))
        ok = not a.resynth and os.path.exists(j['out'] + '.npy') and os.path.exists(j['out'] + '.json')
        if ok:
            with open(j['out'] + '.json', encoding='utf-8') as f:
                ok = json.load(f) == want
        if not ok:
            todo.append(j)
    if todo:
        with tempfile.NamedTemporaryFile('w', suffix='.json', delete=False, encoding='utf-8') as f:
            json.dump(todo, f, ensure_ascii=False)
        env = dict(os.environ, FIRERED_WEIGHT_DTYPE='bfloat16')
        subprocess.run([os.path.join(a.firered_home, '.venv', 'bin', 'python'), os.path.join(HERE, 'firered_take.py'),
                        a.firered_home, f.name], check=True, env=env)
        os.unlink(f.name)
    return len(todo)


def boot_text(vs, uks):
    """What a character says in its bootstrap rounds: about 90 characters of its own Ukrainian lines, in order. The
    Atreides announcer: her longest lines first (the campaign-map narration), as in order they are the countdown, a
    flat list that left her cloned voice flat (heard 2026-12-06; the other voices were fine)."""
    said = []
    for u in sorted(dict.fromkeys(uks), key=len, reverse=True) if vs == 'AI' else dict.fromkeys(uks):
        said.append(u)
        if sum(map(len, said)) > 90:
            break
    return ' '.join(said)


def firered_takes(lines, extras, a, rawroot):
    """Every line's cached FireRedTTS3 take (48 kHz) in its character's bootstrapped voice."""
    sets = {}
    for name, _, uk in lines:
        sets.setdefault(voice_set(name), []).append(uk)
    # 1. each character says some of its own Ukrainian lines (about 90 characters): round 1 cloned from the original,
    #    every next round from the previous round's clip (one batch: firered_take reads a reference when first needed)
    boot, jobs = {}, []
    vct = {vs: os.path.join(a.firered_refs, vs + '.vc.wav') for vs in sets}
    vct = {vs: p for vs, p in vct.items() if os.path.exists(p)}
    for vs, uks in sets.items():
        if vs in vct:  # Piper + Seed-VC for the whole set: no FireRed bootstrap
            continue
        text = boot_text(vs, uks)
        ref, ref_text = os.path.join(a.firered_refs, vs + '.wav'), os.path.join(a.firered_refs, vs + '.txt')
        for r in range(1, a.boot_rounds + 1):
            tag = hashlib.sha1(text.encode()).hexdigest()[:8]  # a new text = a new clip = the lines made again
            out = os.path.join(rawroot, 'boot', f'{vs}-{r}-{tag}')
            os.makedirs(os.path.dirname(out), exist_ok=True)
            with open(out + '.txt', 'w', encoding='utf-8') as f:
                f.write(text.replace('\u0301', ''))
            jobs.append(dict(out=out, text=caps_stress(text), ref_wav=ref, ref_text=ref_text))
            ref, ref_text = out + '.wav', out + '.txt'
        boot[vs] = (ref, ref_text)
    # 2. every line from its character's last Ukrainian clip
    for name, _, uk in lines:
        out, vs = os.path.join(rawroot, 'firered', name), voice_set(name)
        if extras.get(name, {}).get('vc') or vs in vct:
            continue
        j = dict(out=out, text=spoken(uk, extras.get(name, {}), True), ref_wav=boot[vs][0], ref_text=boot[vs][1])
        if 'seed' in extras.get(name, {}):
            j['seed'] = int(extras[name]['seed'])
        jobs.append(j)
    calls = run_firered(jobs, a)
    takes = {}
    for name, voice, uk in lines:
        vs = voice_set(name)
        if extras.get(name, {}).get('vc') or vs in vct:
            target = vct.get(vs) or boot[vs][0]
            takes[name], new = seedvc_take(name, voice, spoken(uk, extras.get(name, {}), False), target, a, rawroot)
            calls += new
        else:
            takes[name] = np.load(os.path.join(rawroot, 'firered', name + '.npy'))
    return takes, calls


def seedvc_take(name, voice, text, target, a, rawroot):
    """Piper's take of `text` (right stress, Piper's voice) in the character's voice: Seed-VC from `target` (the
    character's last bootstrap clip). Cached as rawroot/vc/NAME.npy (48 kHz) + .json like the FireRed takes."""
    spk, sid = SPEAKERS[voice]
    src, _ = ea.piper_take(os.path.join(rawroot, 'piper', spk), name, text, dict(model=MODEL, speaker=sid, length_scale=LENGTH),
                           a.piper_home, a.resynth)
    out = os.path.join(rawroot, 'vc', name)
    want = dict(text=text, speaker=spk, ref=os.path.basename(target))
    if not a.resynth and os.path.exists(out + '.npy') and os.path.exists(out + '.json'):
        with open(out + '.json', encoding='utf-8') as f:
            if json.load(f) == want:
                return np.load(out + '.npy'), False
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        sw = os.path.join(tmp, 'src.wav')
        with wave.open(sw, 'wb') as w:
            w.setnchannels(1); w.setsampwidth(2); w.setframerate(ea.SYNTH_SR)
            w.writeframes(np.round(np.clip(src, -1, 1) * 32767).astype(np.int16).tobytes())
        jobs = [dict(source=sw, target=os.path.abspath(target), out=tmp)]
        if not serve.call('D2K_SEEDVC_SOCK', jobs):  # uk_ai_studio.py keeps the model loaded; else load it here
            with open(os.path.join(tmp, 'jobs.json'), 'w', encoding='utf-8') as f:
                json.dump(jobs, f)
            subprocess.run([os.path.join(a.seedvc_home, '.venv', 'bin', 'python'), os.path.join(HERE, 'seedvc_take.py'),
                            a.seedvc_home, f.name], check=True, capture_output=True)
        res = [f for f in os.listdir(tmp) if f.startswith('vc_')]  # a float WAV: read and resampled by ffmpeg
        r = subprocess.run(['ffmpeg', '-v', 'error', '-i', os.path.join(tmp, res[0]), '-ac', '1', '-ar', str(ea.SYNTH_SR),
                            '-f', 'f32le', 'pipe:1'], capture_output=True, check=True)
    x = np.frombuffer(r.stdout, '<f4').astype(np.float64)
    np.save(out + '.npy', x)
    with open(out + '.json', 'w', encoding='utf-8') as f:
        json.dump(want, f, ensure_ascii=False)
    print(f'{name}: Seed-VC from Piper {spk}', flush=True)
    return x, True


def voice_seconds(x, sr, unit):
    """Length of the speech: announcers from the first to the last loud 10 ms frame, unit replies the longest loud
    stretch (the voice between the radio bursts)."""
    hop = int(sr * 0.01)
    e = np.array([np.sqrt((x[i:i + hop] ** 2).mean()) for i in range(0, len(x) - hop, hop)])
    on = 20 * np.log10(e + 1e-9) > 20 * np.log10(e.max() + 1e-9) - 30
    idx = np.flatnonzero(on)
    if not unit:
        return (idx[-1] - idx[0] + 1) * hop / sr
    best = run = 0
    for i in range(len(on)):  # loud stretches joined over gaps under 120 ms
        run = run + 1 if on[i:i + 12].any() else 0
        best = max(best, run)
    return best * hop / sr


def tempo_for(name, x48, orig_dir, files, max_tempo):
    sr, s = aud.decode(open(os.path.join(orig_dir, files[name]), 'rb').read())[:2]
    orig = voice_seconds(np.asarray(s, np.float64) / 32768, sr, not re.match(r'^[AHO]I_', name))
    ours = len(ea.trim(x48, ea.SYNTH_SR)) / ea.SYNTH_SR
    return float(np.clip(ours / orig, 1.0, max_tempo))


def stretch(x48, tempo):
    """Faster by `tempo` (slower below 1), pitch kept (ffmpeg atempo, WSOLA)."""
    if abs(tempo - 1) < 0.001:
        return x48
    r = subprocess.run(['ffmpeg', '-v', 'error', '-f', 'f32le', '-ar', str(ea.SYNTH_SR), '-ac', '1', '-i', 'pipe:0',
                        '-filter:a', f'atempo={tempo:.4f}', '-f', 'f32le', 'pipe:1'],
                       input=x48.astype('<f4').tobytes(), capture_output=True, check=True)
    return np.frombuffer(r.stdout, '<f4').astype(np.float64)


def robot(y, kind):
    """The Ordos announcer's machine voice on a processed line (22050 Hz), levelled again afterwards."""
    if kind in ('comb', 'both'):  # y[n] + 0.55 y[n - 5 ms] fed back: a metallic resonance at 200 Hz and its multiples
        d, g, z = int(SR * 0.005), 0.55, y.copy()
        for i in range(d, len(z)):
            z[i] += g * z[i - d]
        y = z
    if kind in ('ring', 'both'):  # multiplied by a 30 Hz sine, mixed with the dry voice
        t = np.arange(len(y)) / SR
        mix = 0.6 if kind == 'both' else 0.75
        y = y * ((1 - mix) + mix * np.sin(2 * np.pi * 30 * t))
    return ea.level(y)


def reverb(y, tail=0.3, wet=0.12):
    """A short dull room (decaying noise, fixed seed) under the Ordos unit replies (22050 Hz), picked by ear."""
    n = int(SR * tail)
    ir = np.convolve(np.random.default_rng(7).standard_normal(n) * np.exp(-6.9 * np.arange(n) / n), np.ones(11) / 11, 'same')
    w = np.convolve(y, ir)
    w *= np.abs(y).max() / (np.abs(w).max() + 1e-9)
    return np.pad(y, (0, len(w) - len(y))) * (1 - wet) + w * wet


def read_lines(path):
    out = []
    with open(path, encoding='utf-8') as f:
        for raw in f:
            if raw.startswith('#') or not raw.strip():
                continue
            cols = raw.rstrip('\n').split('\t')
            name, voice, en, uk = cols[:4]
            extra = dict(kv.split('=', 1) for kv in cols[4].split()) if len(cols) > 4 and cols[4] else {}
            out.append((name, voice, uk, en, extra))
    return out


def write(out, preview, name, y):
    pcm = np.round(np.clip(y, -1, 1) * 32767).astype(np.int16)
    data = aud.encode(pcm, SR)
    with open(os.path.join(out, name + '.AUD'), 'wb') as f:
        f.write(data)
    with wave.open(os.path.join(preview, name + '.wav'), 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes(pcm.tobytes())
    return len(data)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--out', required=True, help='the uk-ai folder (AUDs go to OUT/GAMESFX)')
    ap.add_argument('--lines', default=os.path.join(HERE, 'uk_ai_voices.tsv'))
    ap.add_argument('--work', default=os.path.expanduser('~/.cache/opend2k/uk-ai-voices'))
    ap.add_argument('--engine', choices=['piper', 'firered'], default='piper')
    ap.add_argument('--piper-home', default=ea.PIPER_HOME)
    ap.add_argument('--firered-home', default=os.path.expanduser('~/.cache/opend2k/firered-tts3'))
    ap.add_argument('--seedvc-home', default=SEEDVC_HOME)
    ap.add_argument('--firered-refs', default=FIRERED_REFS)
    ap.add_argument('--orig', help="the player's GAMESFXEng: match each line's speaking rate to the original")
    ap.add_argument('--max-tempo', type=float, default=1.4)
    ap.add_argument('--boot-rounds', type=int, default=4, help='firered: Ukrainian rounds between the English original and the lines')
    ap.add_argument('--ordos-robot', choices=['ring', 'comb', 'both', 'none'], default='comb')  # picked by ear 2026-12-06
    ap.add_argument('--only', help='regex over sample names')
    ap.add_argument('--resynth', action='store_true')
    a = ap.parse_args()
    out, preview = os.path.join(a.out, 'GAMESFX'), os.path.join(a.work, 'preview')
    for d in (out, preview):
        os.makedirs(d, exist_ok=True)
    rows = [ln for ln in read_lines(a.lines) if ln[1] in SPEAKERS]
    lines = [ln[:3] for ln in rows]
    extras = {ln[0]: ln[4] for ln in rows if ln[4]}
    calls = total = 0
    takes = {}
    if a.engine == 'firered':
        takes, calls = firered_takes(lines, extras, a, os.path.join(a.work, 'raw'))
    else:
        for name, voice, uk in lines:  # every take (the radio EQ is fitted per voice and radio over all its lines)
            spk, sid = SPEAKERS[voice]
            p = dict(model=MODEL, speaker=sid, length_scale=LENGTH)
            x48, new = ea.piper_take(os.path.join(a.work, 'raw', spk), name, uk, p, a.piper_home, a.resynth)
            calls += new
            takes[name] = x48
    tempos = {}
    files = {f.upper()[:-4]: f for f in os.listdir(a.orig) if f.upper().endswith('.AUD')} if a.orig else {}
    for name, _, uk in lines:
        t = extras.get(name, {}).get('tempo')
        if t or a.orig:
            tempos[name] = float(t) if t else tempo_for(name, takes[name], a.orig, files, a.max_tempo)
            takes[name] = stretch(takes[name], tempos[name])
    def radio(name): return 'crew' if re.match(r'^[AHO]_V', name) else 'infantry'
    groups = {}
    for name, voice, _ in lines:
        if not re.match(r'^[AHO]I_', name):
            groups.setdefault((voice, radio(name)), []).append(name)
    clean = {n: ur.trim(resample_poly(ur.trim(takes[n], ea.SYNTH_SR), 147, 320), SR) for g in groups.values() for n in g}
    eqs = {k: ur.voice_eq([clean[n] for n in g], ur.RADIOS[k[1]]['target']) for k, g in groups.items()}
    done = 0
    for i, (name, voice, uk) in enumerate(lines, 1):
        if a.only and not re.search(a.only, name):
            continue
        if re.match(r'^[AHO]I_', name):
            ev = EVENT.get(name.split('_', 1)[1])
            y = ea.process(takes[name])
            if name.startswith('OI_') and a.ordos_robot != 'none':
                y = robot(y, a.ordos_robot)
            y = ea.pad(y, *ea.PAD.get(ev, ea.PAD_DEFAULT))
        else:
            r = ur.RADIOS[radio(name)]
            v = robot(reverb(clean[name]), 'comb') if name.startswith('O_') else clean[name]  # Ordos: synthetic
            y = ur.frame(ur.radio_voice(v, eqs[(voice, radio(name))], r), r, r['seed'] * 1000 + i)
        total += write(out, preview, name, y)
        done += 1
        print(f'{name:9s} {SPEAKERS[voice][0]:8s} {len(y) / SR:4.2f} s  x{tempos.get(name, 1.0):.2f}  "{uk}"', flush=True)
    print(f'{done} lines ({calls} synthesized), {total / 1024:.0f} KB -> {out}')


if __name__ == '__main__':
    main()
