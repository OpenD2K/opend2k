"""Yandex SpeechKit v3 client and raw-take cache shared by the Emperor voice generators (emperor_announcer.py,
emperor_unit_radio.py).

The API key is read only from the given file (default ~/.config/d2k/yandex_api_key) at the moment a take is not
cached, and is never printed or written. A take is cached as DIR/<NAME>.npy (48 kHz float PCM) + DIR/<NAME>.json
(the request: text + voice settings); a cached take is reused while its .json matches the request exactly."""
import base64, json, os, time, urllib.error, urllib.request
import numpy as np

URL = 'https://tts.api.cloud.yandex.net/tts/v3/utteranceSynthesis'
SYNTH_SR = 48000
DEFAULT_KEY = os.path.expanduser('~/.config/d2k/yandex_api_key')


def synth(text, key_path, voice, role=None, speed=1.0, pitch=0, retries=4):
    """One utterance as float64 PCM at 48 kHz. `text` may carry SpeechKit markup ("+" before a stressed vowel)."""
    with open(key_path) as f:
        key = f.read().strip()
    hints = [{'voice': voice}]
    if role:
        hints.append({'role': role})
    if speed != 1.0:
        hints.append({'speed': speed})
    if pitch:
        hints.append({'pitchShift': pitch})
    body = json.dumps({'text': text, 'hints': hints,
                       'outputAudioSpec': {'rawAudio': {'audioEncoding': 'LINEAR16_PCM', 'sampleRateHertz': SYNTH_SR}}}).encode()
    for attempt in range(retries):
        req = urllib.request.Request(URL, data=body, headers={'Authorization': 'Api-Key ' + key,
                                                              'Content-Type': 'application/json'})
        try:
            with urllib.request.urlopen(req, timeout=60) as r:
                txt = r.read().decode()
        except urllib.error.HTTPError as e:
            if e.code in (429, 500, 503):
                time.sleep(2 * (attempt + 1))
                continue
            raise RuntimeError(f'SpeechKit HTTP {e.code}: {e.read().decode()[:300]}') from None
        pcm = b''.join(base64.b64decode(json.loads(q)['result']['audioChunk']['data'])
                       for q in txt.splitlines() if 'audioChunk' in q)
        return np.frombuffer(pcm, '<i2').astype(np.float64) / 32768
    raise RuntimeError('SpeechKit: too many retries')


def take(cache_dir, name, text, voice, key_path=DEFAULT_KEY, resynth=False):
    """The cached take DIR/NAME for `text` with the voice settings dict `voice` (voice, [role], [speed], [pitch]),
    synthesized (and cached) when missing or made with another request. Returns (pcm48, synthesized)."""
    os.makedirs(cache_dir, exist_ok=True)
    cache, meta = os.path.join(cache_dir, name + '.npy'), os.path.join(cache_dir, name + '.json')
    want = dict(text=text, **voice)
    if not resynth and os.path.exists(cache) and os.path.exists(meta):
        with open(meta, encoding='utf-8') as f:
            if json.load(f) == want:
                return np.load(cache), False
    args = dict(voice)
    x = synth(text, key_path, args.pop('voice'), **args)
    np.save(cache, x)
    with open(meta, 'w', encoding='utf-8') as f:
        json.dump(want, f)
    return x, True


def read_lines(path):
    """TSV lines EVENT <tab> text [<tab> spoken]: [(event, text, spoken)] (spoken = text when the column is empty)."""
    out = []
    with open(path, encoding='utf-8') as f:
        for raw in f:
            if raw.startswith('#') or not raw.strip():
                continue
            cols = raw.rstrip('\n').split('\t')
            out.append((cols[0], cols[1], cols[2] if len(cols) > 2 and cols[2] else cols[1]))
    return out
