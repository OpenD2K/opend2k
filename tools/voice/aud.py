"""Westwood .AUD (IMA ADPCM, compression 99, mono 16-bit) decode + encode for the AI-voice generator.

Layout (as read by src/formats/aud.cpp): header u16 rate, u32 compressed size, u32 uncompressed size, u8 flags
(bit1 = 16-bit), u8 compression (99); then chunks {u16 compressed size, u16 output size, u32 0x0000DEAF} + data.
Nibbles low-first; predictor and step index carry over from chunk to chunk."""
import struct
import numpy as np

STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
        107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
        876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
        5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623,
        27086, 29794, 32767]
IDX = [-1, -1, -1, -1, 2, 4, 6, 8]


def _step(pred, idx, n):
    st = STEP[idx]
    diff = st >> 3
    if n & 1: diff += st >> 2
    if n & 2: diff += st >> 1
    if n & 4: diff += st
    pred = pred - diff if n & 8 else pred + diff
    pred = max(-32768, min(32767, pred))
    idx = max(0, min(88, idx + IDX[n & 7]))
    return pred, idx


def decode(data):
    """bytes -> (rate, int16 numpy array)."""
    rate, _cs, _us, _flags, comp = struct.unpack_from('<HIIBB', data, 0)
    if comp != 99:
        raise ValueError('only IMA ADPCM (99) AUD files are supported')
    out, pred, idx, pos = [], 0, 0, 12
    while pos + 8 <= len(data):
        clen, _olen, _magic = struct.unpack_from('<HHI', data, pos)
        pos += 8
        for b in data[pos:pos + clen]:
            for n in (b & 15, b >> 4):
                pred, idx = _step(pred, idx, n)
                out.append(pred)
        pos += clen
    return rate, np.array(out, dtype=np.int16)


def encode(samples, rate):
    """int16 numpy array -> AUD bytes (chunks of 512 compressed bytes = 1024 samples)."""
    x = np.asarray(samples, dtype=np.int16)
    if len(x) % 2: x = np.append(x, np.int16(0))
    pred, idx, body = 0, 0, bytearray()
    for c in range(0, len(x), 1024):
        chunk, comp = x[c:c + 1024], bytearray()
        for i in range(0, len(chunk), 2):
            nib = []
            for s in (int(chunk[i]), int(chunk[i + 1])):
                st = STEP[idx]; diff = s - pred; n = 0
                if diff < 0: n = 8; diff = -diff
                if diff >= st: n |= 4; diff -= st
                if diff >= st >> 1: n |= 2; diff -= st >> 1
                if diff >= st >> 2: n |= 1
                pred, idx = _step(pred, idx, n)
                nib.append(n)
            comp.append(nib[0] | (nib[1] << 4))
        body += struct.pack('<HHI', len(comp), len(chunk) * 2, 0x0000DEAF) + comp
    return struct.pack('<HIIBB', rate, len(body), len(x) * 2, 2, 99) + bytes(body)
