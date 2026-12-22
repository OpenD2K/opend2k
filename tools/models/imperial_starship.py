"""Geometry for the Imperial frigate and its landing pad.

All parts are ordinary geometry. reimagined_palace_imperial converts them into
Blender objects and bakes the hull plates with their individual UV coordinates.
The port flank faces the camera. Two low manoeuvring pods flank the prow and
three canted engines sit across the stern. The upper hull carries the glazed
bridge, a band of lit portholes, an ensign and a smaller masthead pennant.

All coordinates use 32 model units per tile.
  model   x east, y north of the palace's centre, z up
  ship    f towards the bow, l to port, z up from the landing pad

W(f, l, z) transforms a ship point into the model frame. hull(f, q, lift) returns
a point on the skin, where q runs around a section from the centre of the upper
deck at 0 to its outer edge at 1, the wale at 2 and the keel at 3. Negative q
selects the starboard side.
"""
import math

TAU = math.tau

# ------------------------------------------------------------------------------------------------
# The layout

PALACE = dict(ang=11.0, c=(-1.5, -18.5), half=38.0, depth=39.0, h=37.0, top=0.34)     # harkonnen_imperial_palace.P: the pyramid (kept)
PAD = dict(c=(-1.5, -18.5), r=18.0, z0=37.0, z_drum=38.3, z=39.6, segs=28)            # the round landing pad on the top tier
SHIP = dict(heading=190.,              # prow down the west side of the processional axis
            stern=-36., tip=41.8)
_H = math.radians(SHIP["heading"])
FWD = (math.cos(_H), math.sin(_H), 0.0)
PORT = (-math.sin(_H), math.cos(_H), 0.0)
UP = (0.0, 0.0, 1.0)
AFT = (-FWD[0], -FWD[1], 0.0)


def W(f, l=0.0, z=0.0):
    """A ship point (f, l, z) in the model's frame."""
    c = PAD["c"]
    return (c[0] + f * FWD[0] + l * PORT[0], c[1] + f * FWD[1] + l * PORT[1], PAD["z"] + z)


def WV(f, l=0.0, z=0.0):
    """A ship direction in the model's frame."""
    return (f * FWD[0] + l * PORT[0], f * FWD[1] + l * PORT[1], z)


# ------------------------------------------------------------------------------------------------
# Vectors (tuples)


def add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def mul(a, k):
    return (a[0] * k, a[1] * k, a[2] * k)


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def length(a):
    return math.sqrt(dot(a, a))


def unit(a):
    n = length(a)
    return (a[0] / n, a[1] / n, a[2] / n) if n > 1e-12 else (0.0, 0.0, 1.0)


def lerp(a, b, t):
    return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t)


def frame(axis, hint=UP):
    """(n, u, v): u across the axis as near to `hint` as it gets, v = n x u."""
    n = unit(axis)
    u = sub(hint, mul(n, dot(n, hint)))
    if length(u) < 1e-4:
        u = sub((1.0, 0.0, 0.0), mul(n, n[0]))
    u = unit(u)
    return n, u, cross(n, u)


def curve(pts):
    """A smooth function through the points [(x, y)] (monotone cubic: no overshoot)."""
    xs, ys = [p[0] for p in pts], [p[1] for p in pts]
    n = len(xs)
    d = [(ys[i + 1] - ys[i]) / (xs[i + 1] - xs[i]) for i in range(n - 1)]
    m = [d[0]] + [0.0 if d[i - 1] * d[i] <= 0 else 2.0 * d[i - 1] * d[i] / (d[i - 1] + d[i]) for i in range(1, n - 1)] + [d[-1]]

    def fn(x):
        if x <= xs[0]:
            return ys[0]
        if x >= xs[-1]:
            return ys[-1]
        i = max(k for k in range(n - 1) if xs[k] <= x)
        h = xs[i + 1] - xs[i]
        t = (x - xs[i]) / h
        return ((2 * t ** 3 - 3 * t * t + 1) * ys[i] + (t ** 3 - 2 * t * t + t) * h * m[i] + (-2 * t ** 3 + 3 * t * t) * ys[i + 1] +
                (t ** 3 - t * t) * h * m[i + 1])
    return fn


def refine(xs, step):
    """xs with points put between them so that no gap is wider than step."""
    out = []
    for a, b in zip(xs, xs[1:]):
        n = max(1, math.ceil((b - a) / step - 1e-6))
        out.extend(a + (b - a) * k / n for k in range(n))
    out.append(xs[-1])
    return out


# ------------------------------------------------------------------------------------------------
# Parts


class Part:
    """One piece of the model: vertices (model px), faces (index tuples, any polygon), a material name. house = the
    house-colour shade (the part is then the HOUSE material); an OPEN shell says which way its faces look: away from
    the point `inside`, or towards the point `toward` (the inside of a bell); attr = {name: [a tuple per vertex]} -
    what the surface pass reads; group = pad / ship / flag / palace (the preview's stand-in)."""

    def __init__(self, name, verts, faces, material, house=None, inside=None, toward=None, attr=None, group="ship"):
        self.name, self.verts, self.faces, self.material = name, [tuple(v) for v in verts], [tuple(f) for f in faces], material
        self.house, self.inside, self.toward, self.attr, self.group = house, inside, toward, attr or {}, group

    def tris(self):
        return sum(len(f) - 2 for f in self.faces)


def loft(name, rings, material, caps=(True, True), closed=True, **kw):
    """A solid lofted through rings of points (the same count each); closed: each ring is a loop."""
    n = len(rings[0])
    verts = [p for r in rings for p in r]
    faces = []
    m = n if closed else n - 1
    for i in range(len(rings) - 1):
        a, b = i * n, (i + 1) * n
        for k in range(m):
            j = (k + 1) % n
            faces.append((a + k, a + j, b + j, b + k))
    if caps[0]:
        faces.append(tuple(range(n - 1, -1, -1)))
    if caps[1]:
        faces.append(tuple(range((len(rings) - 1) * n, len(rings) * n)))
    return Part(name, verts, faces, material, **kw)


def ring(c, axis, r, segs, hint=UP, squash=1.0, a0=0.0):
    n, u, v = frame(axis, hint)
    return [add(c, add(mul(u, math.cos(a0 + TAU * i / segs) * r), mul(v, math.sin(a0 + TAU * i / segs) * r * squash))) for i in range(segs)]


def tube(name, p0, p1, r0, material, segs=8, r1=None, hint=UP, **kw):
    d = sub(p1, p0)
    return loft(name, [ring(p0, d, r0, segs, hint), ring(p1, d, r0 if r1 is None else r1, segs, hint)], material, **kw)


def lathe(name, c, axis, profile, material, segs=12, hint=UP, squash=1.0, caps=(True, True), **kw):
    """A solid of revolution about `axis` through c: profile = [(radius, height along the axis)], from one end to the
    other."""
    n, u, v = frame(axis, hint)
    rings = [ring(add(c, mul(n, h)), n, max(r, 0.01), segs, hint, squash) for (r, h) in profile]
    return loft(name, rings, material, caps=caps, **kw)


def torus(name, c, axis, profile, material, segs=12, hint=UP, squash=1.0, **kw):
    """A ring about `axis` through c: the CLOSED profile [(radius, height along the axis)] turned round it."""
    n, u, v = frame(axis, hint)
    m = len(profile)
    verts, faces = [], []
    for i in range(segs):
        a = TAU * i / segs
        e = add(mul(u, math.cos(a)), mul(v, math.sin(a) * squash))
        verts.extend(add(c, add(mul(e, r), mul(n, h))) for (r, h) in profile)
    for i in range(segs):
        j = (i + 1) % segs
        for k in range(m):
            k1 = (k + 1) % m
            faces.append((i * m + k, i * m + k1, j * m + k1, j * m + k))
    return Part(name, verts, faces, material, **kw)


def box(name, c, ax, ay, az, hx, hy, hz, material, top=1.0, **kw):
    """A box about c with half sizes hx, hy, hz along the unit axes ax, ay, az; `top` scales its +az face."""
    def p(sx, sy, sz):
        k = top if sz > 0 else 1.0
        return add(c, add(add(mul(ax, sx * hx * k), mul(ay, sy * hy * k)), mul(az, sz * hz)))
    rings = [[p(-1, -1, s), p(1, -1, s), p(1, 1, s), p(-1, 1, s)] for s in (-1, 1)]
    return loft(name, rings, material, **kw)


def beam(name, p0, p1, w, h, material, hint=UP, **kw):
    """A bar from p0 to p1: w wide across, h high (along `hint` as near as it gets)."""
    n, u, v = frame(sub(p1, p0), hint)
    def r(p):
        return [add(p, add(mul(v, sv * w / 2), mul(u, su * h / 2))) for (sv, su) in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    return loft(name, [r(p0), r(p1)], material, **kw)


def prism(name, pts, d, material, **kw):
    """A flat polygon pts (3D, in order) given the thickness vector d."""
    return loft(name, [list(pts), [add(p, d) for p in pts]], material, **kw)


def ship_box(name, f0, f1, l0, l1, z0, z1, material, top=1.0, **kw):
    """An axis-aligned box in the ship's frame."""
    c = W((f0 + f1) / 2, (l0 + l1) / 2, (z0 + z1) / 2)
    return box(name, c, FWD, PORT, UP, (f1 - f0) / 2, (l1 - l0) / 2, (z1 - z0) / 2, material, top, **kw)


# ------------------------------------------------------------------------------------------------
# The hull's form

_B = curve([(-36, 11.6), (-28, 12.35), (-12, 12.2), (0, 12.), (14, 11.8),
            (25, 11.2), (32, 9.8), (37, 7.3), (40, 4.1), (41.8, 1.7)])
_BD = curve([(-36, .86), (0, .86), (28, .85), (37, .82), (41.8, .70)])
_ZS = curve([(-36, 13.3), (-20, 13.0), (0, 12.9), (24, 12.9), (32, 13.4), (37, 13.2), (41.8, 12.95)])
_ZK = curve([(-36, 5.7), (-28, 5.1), (-10, 4.6), (8, 4.9), (22, 5.45), (32, 6.4), (38, 7.2), (41.8, 8.7)])
_CR = curve([(-36, 1.7), (-10, 2.3), (20, 1.9), (36, 1.1), (41.8, 0.42)])                    # the back's crown over the deck's edge
_WM = curve([(-36, 0.40), (0, 0.38), (30, 0.34), (44, 0.3)])                               # the wale: how far down the side, of its depth
_NN = curve([(-36, 2.7), (-10, 2.4), (20, 2.2), (36, 2.0), (44, 2.0)])                     # the bilge's fullness sideways ...
_MM = curve([(-36, 2.7), (-20, 2.2), (0, 1.9), (20, 1.6), (34, 1.3), (44, 1.2)])           # ... and downwards (small: a sharp V)


def section(f):
    b = _B(f)
    zs, zk = _ZS(f), _ZK(f)
    return dict(b=b, bd=b * _BD(f), zs=zs, zk=zk, zm=zs - (zs - zk) * _WM(f), cr=_CR(f), n=_NN(f), m=_MM(f))


def _sec_lz(S, a):
    """(l, z) of the port side of a section at a = |q|."""
    if a <= 1.0:                                           # the back: a parabola from the middle line to the deck's edge
        return S["bd"] * a, S["zs"] + S["cr"] * (1.0 - a * a)
    if a <= 2.0:                                           # the topside: a slanted flat with a slight bulge
        t = a - 1.0
        bulge = 0.22 * math.sin(math.pi * t)
        dl, dz = S["b"] - S["bd"], S["zs"] - S["zm"]
        ln = math.hypot(dl, dz) or 1.0
        return S["bd"] + dl * t + bulge * dz / ln, S["zs"] - dz * t + bulge * dl / ln
    t = min(1.0, a - 2.0) * math.pi / 2                   # the bilge, down and under to the keel
    return S["b"] * max(0.0, math.cos(t)) ** (2.0 / S["n"]), S["zm"] - (S["zm"] - S["zk"]) * math.sin(t) ** (2.0 / S["m"])


def hull_local(f, q, lift=0.0):
    """The hull's surface in the ship's frame; lift = px out along its normal."""
    S = section(f)
    l, z = _sec_lz(S, abs(q))
    s = 1.0 if q >= 0 else -1.0
    p = (f, s * l, z)
    if lift:
        n = hull_normal(f, q)
        p = add(p, mul(n, lift))
    return p


def hull_normal(f, q):
    """The hull's outward normal in the ship's frame."""
    e = 1e-3
    s = 1.0 if q >= 0 else -1.0
    a = min(max(abs(q), 2 * e), 3.0 - 2 * e)
    q0 = s * a
    ff = min(max(f, SHIP["stern"] + 0.05), SHIP["tip"] - 0.05)
    pf = sub(hull_local(ff + 0.05, q0), hull_local(ff - 0.05, q0))
    pq = sub(hull_local(ff, q0 + e), hull_local(ff, q0 - e))
    n = unit(cross(pf, pq))
    S = section(ff)
    p = hull_local(ff, q0)
    if dot(n, sub(p, (ff, 0.0, (S["zs"] + S["zk"]) / 2))) < 0:
        n = mul(n, -1.0)
    return n


def hull(f, q, lift=0.0):
    """The hull's surface in the model's frame."""
    return W(*hull_local(f, q, lift))


def hull_dir(f, q):
    return WV(*hull_normal(f, q))


def deck_z(f, l):
    """The back's height at (f, l) (inside the deck's edge)."""
    S = section(f)
    a = min(1.0, abs(l) / max(S["bd"], 1e-6))
    return S["zs"] + S["cr"] * (1.0 - a * a)


# ------------------------------------------------------------------------------------------------
# Plates: every one a patch of the hull between two stations and two q lines, drawn in by half a joint, standing a
# little proud of the dark core - real joints. Its vertices carry "plate_p" = (a, b, A, B): px along / across the
# plate from its aft / upper corner and the plate's size - the surface pass draws rivets and inlays with them.

GOLD = ("ip_gold_a", "ip_gold_a", "ip_gold_b", "ip_gold_b", "ip_gold_c", "ip_gold_a", "ip_gold_d", "ip_gold_b", "ip_gold_c", "ip_gold_a", "ip_gold_e")
LACQ = ("ip_lacq_a", "ip_lacq_b", "ip_lacq_a", "ip_lacq_c", "ip_lacq_b", "ip_lacq_a")


def plate(name, f0, f1, q0, q1, material, lift=0.24, thick=0.42, gap=0.34, nf=None, nq=2, mark=1.0):
    """A plate on the hull from f0 to f1 (f0 aft) and q0 to q1. mark: 1 = a plain plate (rivets, a seam), 2 = a
    lacquered one with the gold inlay. attr: plate_p = (a, b, A, B, mark) per vertex; own_uv = the plate laid out
    flat with its edge folded out (px): one island of the atlas instead of five."""
    fm, qm = (f0 + f1) / 2, (q0 + q1) / 2
    per_q = max(0.2, length(sub(hull_local(fm, qm + 0.02), hull_local(fm, qm - 0.02))) / 0.04)      # px per unit of q
    f0, f1 = f0 + gap / 2, f1 - gap / 2
    dq = gap / 2 / per_q
    s = 1.0 if qm >= 0 else -1.0
    q0, q1 = (q0 + s * dq, q1 - s * dq) if abs(q1) > abs(q0) else (q0 - s * dq, q1 + s * dq)
    nf = nf or max(1, math.ceil((f1 - f0) / 3.0))
    A, B = f1 - f0, abs(q1 - q0) * per_q
    verts, faces, pp, uv = [], [], [], []
    for i in range(nf + 1):
        f = f0 + (f1 - f0) * i / nf
        for k in range(nq + 1):
            q = q0 + (q1 - q0) * k / nq
            verts.append(W(*hull_local(f, q, lift)))
            pp.append((f - f0, B * k / nq, A, B, mark))
            uv.append((f - f0, B * k / nq))
    n1 = nq + 1
    for i in range(nf):
        for k in range(nq):
            faces.append((i * n1 + k, i * n1 + k + 1, (i + 1) * n1 + k + 1, (i + 1) * n1 + k))
    # the skirt: the plate's edge, down into the core
    border = [(i, 0) for i in range(nf + 1)] + [(nf, k) for k in range(1, nq + 1)] + [(i, nq) for i in range(nf - 1, -1, -1)] + [(0, k) for k in range(nq - 1, 0, -1)]
    base = len(verts)
    for (i, k) in border:
        f = f0 + (f1 - f0) * i / nf
        q = q0 + (q1 - q0) * k / nq
        verts.append(W(*hull_local(f, q, lift - thick)))
        pp.append((f - f0, B * k / nq, A, B, mark))
        uv.append((f - f0 + (-thick if i == 0 else thick if i == nf else 0.0), B * k / nq + (-thick if k == 0 else thick if k == nq else 0.0)))
    nb = len(border)
    for j in range(nb):
        (i0, k0), (i1, k1) = border[j], border[(j + 1) % nb]
        faces.append((i0 * n1 + k0, i1 * n1 + k1, base + (j + 1) % nb, base + j))
    return Part(name, verts, faces, material, inside=W(fm, 0.0, (section(fm)["zs"] + section(fm)["zk"]) / 2), attr=dict(plate_p=pp, own_uv=uv))


def strake(out, name, q0, q1, f_from, f_to, step, mats, tone=0, shift=0.0, nq=2, min_w=1.1, skip=None, **kw):
    """A run of plates along the hull between two q lines, a joint every `step` px (shifted by `shift`: the bond)."""
    cuts = [f_from]
    f = f_from + step * (1.0 - shift) if shift else f_from + step
    while f < f_to - step * 0.45:
        cuts.append(f)
        f += step
    cuts.append(f_to)
    k = 0
    for a, b in zip(cuts[:-1], cuts[1:]):
        k += 1
        fm = (a + b) / 2
        wide = length(sub(hull_local(fm, q1), hull_local(fm, q0)))
        if wide < min_w or (skip and skip(a, b)):
            continue
        out.append(plate(f"{name}_{k}", a, b, q0, q1, mats[(tone * 5 + k * 3 + (k // 4)) % len(mats)], nq=nq, **kw))


# ------------------------------------------------------------------------------------------------
# The hull

ENGINE_F = -22.6                         # aft of it the back is the dark engine deck
BANDS = ((24.4, 26.9), (2.6, 5.1))       # the two house-colour bands round the back and the topsides (f0, f1)
SPINE = (-2.2, 34.0)                     # the dark spine along the back's middle line, from the bridge to the foredeck
HATCH_F = -1.4                           # the boarding hatch on the port side: its middle (f)
HATCH = dict(w=2.7, q0=1.1, q1=1.97)     # the doorway: its width along the hull, from where to where on the topside


def in_band(f0, f1):
    return any(f0 < b1 and f1 > b0 for (b0, b1) in BANDS)


def hull_core(out):
    """The dark hull under the plates (what shows in the joints), from the transom to the stem."""
    fs = refine([SHIP["stern"], 30.0], 3.0) + refine([30.0, SHIP["tip"]], 1.6)[1:]
    qs = [-3.0 + 0.25 * k for k in range(1, 24)]           # round the section, the keel once
    rings = []
    for f in fs:
        S = section(f)
        rings.append([W(f, 0.0, S["zk"])] + [W(*hull_local(f, q)) for q in qs])
    out.append(loft("hull_core", rings, "ip_core"))


def hull_plates(out):
    """The plating: gold on the back; dark lacquer with a gold inlay on the topsides and the upper bilge (the flanks
    the camera sees: the lit portholes and the banners stand out on them); dark all over the engine section; left
    out under the two house bands (they lie on the core there) and at the boarding hatch."""
    tip = SHIP["tip"]

    def cut_bands(q0, q1, f_from, f_to, step, mats, tone, shift, nq, name, skip=None, **kw):
        """A strake, interrupted by the house bands."""
        edges = [f_from] + [v for b in sorted(BANDS, key=lambda b: b[0]) for v in b if f_from < v < f_to] + [f_to]
        for i in range(0, len(edges) - 1, 2):
            strake(out, f"{name}{i}", q0, q1, edges[i], edges[i + 1], step, mats, tone, shift if i == 0 else 0.0, nq, skip=skip, **kw)
    for s in (1, -1):
        sd = "p" if s > 0 else "s"
        # the back: two strakes a side (one where it is narrow), a dark spine between them
        cut_bands(s * 0.10, s * 0.53, ENGINE_F, 31.5, 6.4, GOLD, 1 if s > 0 else 4, 0.0, 2, f"deck_in_{sd}")
        cut_bands(s * 0.55, s * 0.955, ENGINE_F, 31.5, 6.4, GOLD, 2 if s > 0 else 6, 0.5, 2, f"deck_out_{sd}")
        strake(out, f"deck_bow_{sd}", s * 0.08, s * 0.95, 31.5, tip - 7.3, 5.1, GOLD, 3, 0.0, 2, min_w=0.5)
        # the engine deck: dark, inlaid
        strake(out, f"eng_in_{sd}", s * 0.06, s * 0.53, SHIP["stern"] + 0.1, ENGINE_F, 6.6, LACQ, 1, 0.0, 2, mark=2.0)
        strake(out, f"eng_out_{sd}", s * 0.55, s * 0.955, SHIP["stern"] + 0.1, ENGINE_F, 6.6, LACQ, 2, 0.5, 2, mark=2.0)
        # the topsides: dark lacquer with the gold inlay (the hatch cuts the port one)
        hatch = (lambda a, b: a < HATCH_F + HATCH["w"] / 2 + 0.2 and b > HATCH_F - HATCH["w"] / 2 - 0.2) if s > 0 else None
        cut_bands(s * 1.035, s * 1.975, ENGINE_F, tip - 7.3, 8.8, LACQ, 5 if s > 0 else 2, 0.25, 1, f"top_{sd}", skip=hatch, mark=2.0)
        strake(out, f"eng_top_{sd}", s * 1.035, s * 1.975, SHIP["stern"] + 0.1, ENGINE_F, 6.6, LACQ, 3, 0.0, 1)
        # the bilge: dark lacquer, an upper strake (inlaid: seen from a low camera) and a lower one
        strake(out, f"bilge_up_{sd}", s * 2.03, s * 2.56, SHIP["stern"] + 0.1, tip - 7.3, 8.2, LACQ, 0 if s > 0 else 3, 0.6, 2, mark=2.0)
        strake(out, f"bilge_lo_{sd}", s * 2.58, s * 2.96, SHIP["stern"] + 0.1, tip - 7.3, 10.5, LACQ, 4, 0.2, 2, min_w=1.3)


def hull_lines(out):
    """The gold wale along the widest line, the dark spine with its gold ribs, the two house bands, the stem's
    gold blade and its lance."""
    tip = SHIP["tip"]
    for s in (1, -1):
        sd = "p" if s > 0 else "s"
        fs = refine([SHIP["stern"] + 0.2, 30.0], 3.0) + refine([30.0, tip - 1.2], 2.0)[1:]
        rings = []
        for f in fs:
            k = 1.0 if f < 34 else max(0.45, (tip - f) / 10.0)
            rings.append([W(*hull_local(f, s * (2.0 - 0.07 * k), 0.1)), W(*hull_local(f, s * 2.0, 0.1 + 0.42 * k)), W(*hull_local(f, s * (2.0 + 0.05 * k), 0.1))])
        out.append(loft(f"wale_{sd}", rings, "ip_trim"))
    # the spine: a low dark strip, gold ribs across it, the working lamps on some of them
    f0, f1 = SPINE
    fs = refine([f0, f1], 3.2)
    rings = []
    for f in fs:
        w = 0.085 * section(f)["bd"]
        z = deck_z(f, 0.0)
        rings.append([W(f, w, z - 0.25), W(f, w * 0.8, z + 0.34), W(f, -w * 0.8, z + 0.34), W(f, -w, z - 0.25)])
    out.append(loft("spine", rings, "ip_lacq_b"))
    f = f0 + 1.6
    k = 0
    while f < f1 - 0.5:
        if not in_band(f - 0.6, f + 0.6):
            w = 0.085 * section(f)["bd"] + 0.3
            z = deck_z(f, 0.0)
            out.append(ship_box(f"spine_rib{k}", f - 0.24, f + 0.24, -w, w, z - 0.2, z + 0.5, "ip_trim"))
        f += 3.2
        k += 1
    # the house bands: a raised strip from wale to wale over the back, a gold bead either side of it
    for i, (b0, b1) in enumerate(BANDS):
        qs = [-1.97, -1.5, -1.03, -0.97, -0.62, -0.3, 0.0, 0.3, 0.62, 0.97, 1.03, 1.5, 1.97]
        for name, (a, b), lift, mat, shade in ((f"band{i}", (b0 + 0.36, b1 - 0.36), 0.32, "HOUSE", 0.86), (f"band{i}_bead_a", (b0, b0 + 0.36), 0.42, "ip_trim", None),
                                               (f"band{i}_bead_f", (b1 - 0.36, b1), 0.42, "ip_trim", None)):
            verts, faces = [], []
            for q in qs:
                verts += [W(*hull_local(a, q, lift)), W(*hull_local(b, q, lift)), W(*hull_local(b, q, -0.1)), W(*hull_local(a, q, -0.1))]
            for k in range(len(qs) - 1):
                for e in range(4):
                    e1 = (e + 1) % 4
                    faces.append((k * 4 + e, k * 4 + e1, (k + 1) * 4 + e1, (k + 1) * 4 + e))
            faces.append((0, 1, 2, 3))
            n = (len(qs) - 1) * 4
            faces.append((n + 3, n + 2, n + 1, n))
            out.append(Part(name, verts, faces, mat, house=shade))
    # the stem: a gold cutwater from the forefoot to the tip, standing proud of the hull's own edge
    rings = []
    fs = refine([27.0, tip], 1.7)
    for i, f in enumerate(fs):
        S = section(f)
        k = i / (len(fs) - 1)
        pr = 0.45 + 0.75 * k                               # how far the blade stands off the keel line
        w = 0.34 - 0.12 * k
        zt = S["zk"] + (S["zs"] + S["cr"] - S["zk"]) * (0.1 + 0.9 * k * k)      # (it climbs the stem: at the tip it covers it all)
        rings.append([W(f - 0.3, 0.0, zt), W(f + pr * 0.4, w, S["zk"] + 0.1), W(f + pr, 0.0, S["zk"] - pr * 0.75), W(f + pr * 0.4, -w, S["zk"] + 0.1)])
    out.append(loft("stem_blade", rings, "ip_trim"))
    cap0 = tip - 7.4
    qs = [-2.86 + 5.72 * k / 14 for k in range(15)]
    rings = []
    for f in refine([cap0, tip - 0.1], 1.5):
        rings.append([W(f, 0.0, section(f)["zk"] - 0.28)] + [W(*hull_local(f, q, 0.3)) for q in qs])
    out.append(loft("nose_cap", rings, "ip_gold_d", caps=(False, True), inside=W(tip - 4.0, 0.0, (section(tip - 4.0)["zs"] + section(tip - 4.0)["zk"]) / 2)))
    out.append(torus("nose_cap_band", W(cap0, 0.0, (section(cap0)["zs"] + section(cap0)["zk"]) / 2 + 0.5), FWD,
                     [(0.5, -0.3), (0.5, 0.3), (0.2, 0.3), (0.2, -0.3)], "ip_gold_dk", 4))
    # Recessed navigation optics between the two foredeck rails.
    lens = W(tip - .15, 0., 11.3)
    out.append(lathe("bow_ring", lens, FWD, [(1.22, 0), (1.18, .62), (1.05, .73)], "ip_lacq_b", 12))
    out.append(lathe("bow_lens", lens, FWD, [(.74, .66), (.63, .82), (.35, .9)], "ip_lens", 12))


# ------------------------------------------------------------------------------------------------
# The engines: three bells in a row on a dark thrust block, their mouths cut on the slant

BELLS = ((0.0, 9.9, 4.1, 5.7), (11.9, 9.5, 3.75, 4.5), (-11.9, 9.5, 3.75, 4.5))      # l, z of the axis at the block; the mouth's radius; the bell's length
NACELLE = dict(f0=-5.9, r=((0.0, 2.35), (0.1, 2.86), (0.42, 3.56), (0.8, 3.39), (1.0, 3.25)), segs=12,     # the outer engines' fairings: where their intakes are; radius along them
               tile=(5.2, 4))                      # their skin's drawn panels: px along, how many round
BELL_CANT = 6.0                          # deg: the bells look a little up
BELL_SCARF = 0.42                        # the upper lip is cut back by this much of the mouth's diameter
BLOCK_F = SHIP["stern"] - 1.3            # the thrust block's aft face


def bell_axis():
    c = math.radians(BELL_CANT)
    return unit(WV(-math.cos(c), 0.0, math.sin(c)))


def bell_frame():
    """(aft along the bells' axis, up across it, port)."""
    a = bell_axis()
    n, u, v = frame(a, UP)
    return a, u, PORT


def bell_mouth(i):
    """The middle of bell i's mouth (model px) and the way it looks: for the effect points and the soot."""
    l, z, R, D = BELLS[i]
    a, u, _ = bell_frame()
    cut = BELL_SCARF * 2 * R
    return add(W(BLOCK_F, l, z), mul(a, D - cut * 0.5)), unit(add(a, mul(u, cut / (2 * R))))


def _bell_r(R, t):
    """A bell's radius at t = 0 (the throat) .. 1 (the mouth): a quick flare, then nearly straight."""
    r0 = 0.36 * R
    return r0 + (R - r0) * (1.0 - (1.0 - t) ** 2.3) ** 0.62


def nacelle_axis(s):
    """A nacelle's axis in the ship's frame (s = 1 port, -1 starboard): from its intake to its bell's root."""
    f0 = NACELLE["f0"]
    S0 = section(f0)
    l1, z1 = BELLS[1][0], BELLS[1][1]
    return (f0, s * (S0["b"] + 0.15), S0["zm"] + 0.5), (BLOCK_F + 0.45, s * l1, z1)


_NAC_R = curve(NACELLE["r"])


def nacelle_at(s, f):
    """(centre in the ship's frame, radius) of nacelle s at f."""
    a0, a1 = nacelle_axis(s)
    t = min(1.0, max(0.0, (f - a0[0]) / (a1[0] - a0[0])))
    return lerp(a0, a1, t), _NAC_R(t)


def nacelles(out, anchors, damaged=False):
    """The two outer engines' fairings along the flanks: an intake with a gold lip at the front, the bell at the
    back, two gold hoops, a lantern on the stern end of each."""
    segs = NACELLE["segs"]
    for i, s in enumerate((1, -1)):
        sd = "p" if s > 0 else "s"
        a0, a1 = nacelle_axis(s)
        axis = unit(WV(*sub(a1, a0)))
        rings, pp = [], []
        ln = length(sub(a1, a0))
        circ = TAU * 2.9
        stops = ((0.0, 2.0), (0.03, 2.22), (0.1, 2.36), (0.26, 2.78), (0.44, 3.0), (0.72, 2.97), (0.93, 2.84), (1.0, 2.6))
        for (t, r) in stops:
            rings.append(ring(W(*lerp(a0, a1, t)), axis, r, segs, hint=mul(PORT, -s)))      # (the ring starts on the hull's side: the marks' seam is hidden there)
            pp += [(t * ln, circ * k / segs, NACELLE["tile"][0], circ / NACELLE["tile"][1], 4.0) for k in range(segs)]
        skin = loft(f"nacelle_{sd}", rings, "ip_lacq_a", caps=(False, True), inside=W(*lerp(a0, a1, 0.5)))
        skin.attr["plate_p"] = pp
        out.append(skin)
        c0 = W(*a0)
        out.append(torus(f"nacelle_{sd}_lip", c0, axis, [(1.62, 0.25), (2.0, -0.42), (2.34, 0.1), (2.3, 0.75), (1.9, 0.6)], "ip_trim", segs))
        throat = [ring(add(c0, mul(axis, d)), axis, r, segs) for (d, r) in ((0.3, 1.66), (2.6, 0.9))]
        out.append(loft(f"nacelle_{sd}_throat", throat, "ip_hall", caps=(False, True), toward=add(c0, mul(axis, -3.0))))
        for k, t in enumerate((0.3, 0.66)):
            r = _NAC_R(t)
            out.append(torus(f"nacelle_{sd}_hoop{k}", W(*lerp(a0, a1, t)), axis, [(r - 0.1, -0.34), (r + 0.2, -0.3), (r + 0.2, 0.3), (r - 0.1, 0.34)], "ip_trim", segs))
        # a stern lantern on a short post: gold, six lit panes
        c, r = nacelle_at(s, -32.6)
        base = W(c[0], c[1], c[2] + r - 0.25)
        out.append(tube(f"lantern_{sd}_post", base, add(base, (0.0, 0.0, 1.5)), 0.2, "ip_bronze", 5))
        lp = add(base, (0.0, 0.0, 1.5))
        out.append(lathe(f"lantern_{sd}_base", lp, UP, [(0.3, -0.1), (0.62, 0.1), (0.62, 0.3)], "ip_trim", 6, caps=(False, False)))
        out.append(lathe(f"lantern_{sd}", lp, UP, [(0.52, 0.3), (0.56, 1.25)], "ip_window_dk" if (damaged and s < 0) else "ip_window", 6, caps=(False, False)))
        out.append(lathe(f"lantern_{sd}_cap", lp, UP, [(0.75, 1.25), (0.5, 1.5), (0.12, 1.95), (0.03, 2.4)], "ip_trim", 6, caps=(True, False)))
        anchors.append((f"fx_light_{5 + i}", add(lp, (0.0, 0.0, 0.8)), 0.05 if (damaged and s < 0) else 0.45))


def engines(out):
    st = SHIP["stern"]
    S = section(st)
    # the thrust block: the transom's own outline, drawn in, a gold frame round it
    zc = (S["zs"] + S["zk"]) / 2 + 0.6

    def transom(f, k):
        pts = [W(f, 0.0, zc + (S["zk"] - zc) * k)]
        for j in range(1, 20):
            q = -3.0 + 0.3 * j
            l, z = _sec_lz(S, abs(q))
            pts.append(W(f, (1.0 if q >= 0 else -1.0) * l * k, zc + (z - zc) * k))
        return pts
    out.append(loft("thrust_block", [transom(st - 0.05, 0.9), transom(BLOCK_F, 0.88)], "ip_lacq_c"))
    out.append(loft("thrust_frame", [transom(st - 0.3, 0.99), transom(st + 0.55, 0.99)], "ip_trim"))
    a, u, v = bell_frame()
    for i, (l, z, R, D) in enumerate(BELLS):
        segs = 24 if i == 0 else 20
        o = W(BLOCK_F, l, z)
        cut = BELL_SCARF * 2 * R
        wall = 0.3

        def at(t, phi, r_off=0.0, i=i, R=R, D=D, o=o, cut=cut, r_abs=None, deep=0.0):
            d_end = D - cut * (0.5 + 0.5 * math.sin(phi))
            r = (_bell_r(R, t) + r_off) if r_abs is None else r_abs
            return add(o, add(mul(a, d_end * t + deep), add(mul(u, math.sin(phi) * r), mul(v, math.cos(phi) * r))))
        ts = (0.0, 0.14, 0.34, 0.62, 0.88, 1.0)
        mid = add(o, mul(a, D * 0.5))                       # a point on the bell's axis: its inside looks at it
        outer = [[at(t, TAU * k / segs) for k in range(segs)] for t in ts]
        out.append(loft(f"bell{i}", outer, "ip_bell", caps=(True, False), inside=mid))
        # the lip: a gold rim round the mouth, closed (it wraps the wall's end)
        prof = []
        for k in range(segs):
            phi = TAU * k / segs
            prof.append([at(0.94, phi, 0.02), at(1.0, phi, 0.36), add(at(1.0, phi, 0.36), mul(a, 0.5)), add(at(1.0, phi, -wall), mul(a, 0.5)), at(0.9, phi, -wall)])
        verts = [p for ring_ in prof for p in ring_]
        faces = []
        for k in range(segs):
            k1 = (k + 1) % segs
            for e in range(5):
                e1 = (e + 1) % 5
                faces.append((k * 5 + e, k * 5 + e1, k1 * 5 + e1, k1 * 5 + e))
        out.append(Part(f"bell{i}_lip", verts, faces, "ip_trim"))
        # inside: burnt, hotter towards the throat, the throat itself the brightest
        r_lip, r_thr = _bell_r(R, 0.9) - wall, 0.27 * R

        def liner(t):
            return r_thr + (r_lip - r_thr) * (t / 0.9) ** 0.9

        def deep(t):                                       # the throat stands clear of the thrust block's face (the bells are canted: the
            return 0.34 * (1.0 - t / 0.9)                  # block's flat face would cut through a throat that lay on it), the lip's joint stays
        inner = [[at(t, TAU * k / segs, r_abs=liner(t), deep=deep(t)) for k in range(segs)] for t in (0.9, 0.7, 0.5, 0.3, 0.12)]
        for k, m_ in enumerate(("ip_noz_in", "ip_noz_in", "ip_noz_warm", "ip_noz_hot")):
            out.append(loft(f"bell{i}_in{k}", [inner[k], inner[k + 1]], m_, caps=(False, False), toward=mid))
        core = [at(0.05, TAU * k / segs, r_abs=liner(0.12) * 0.5, deep=deep(0.05)) for k in range(segs)]
        out.append(loft(f"bell{i}_core", [inner[-1], core], "ip_noz_core", caps=(False, True), toward=mid))
        # Refractory vanes follow the sloping mouth right into the hot liner.
        # Each vane sinks a little into the liner on both sides of the break.
        for j in range(9):
            def vane(t):
                phi = j * TAU / 9. + t * .16
                return [at(t, phi + sign * .048, r_abs=liner(t) + reach, deep=deep(t))
                        for sign, reach in ((-1, -.17), (-1, .14), (1, .14), (1, -.17))]
            out.append(loft(f"bell{i}_rib{j}", [vane(t) for t in (.26, .48, .72, .892)], "ip_bell"))
        # A narrow, dark annulus sets off the bright pilot in the centre.
        lip = add(o, mul(a, .12 * D + deep(.12)))
        out.append(torus(f"bell{i}_throat", lip, a,
                         [(R * .192, .02), (R * .32, .03), (R * .324, .29), (R * .216, .28)],
                         "ip_bronze", 16))
        # a gold collar where the bell leaves the block
        out.append(torus(f"bell{i}_collar", add(o, mul(a, 0.1)), a, [(_bell_r(R, 0.0) + 0.1, -0.2), (_bell_r(R, 0.0) + 0.75, -0.2), (_bell_r(R, 0.0) + 0.75, 0.5),
                                                                     (_bell_r(R, 0.1) + 0.12, 0.7)], "ip_gold_dk", segs))
    # the engine deck's heat exchangers: two glowing grilles under dark louvres, a coolant stack between them
    for i, s in enumerate((1, -1)):
        f0, f1, l0, l1 = -33.6, -27.2, s * 2.6, s * 6.4
        la, lb = sorted((l0, l1))
        z = max(deck_z(f0, la), deck_z(f0, lb), deck_z(f1, la), deck_z(f1, lb)) - 0.25
        out.append(ship_box(f"grille{i}_frame", f0 - 0.4, f1 + 0.4, la - 0.4, lb + 0.4, z - 1.0, z + 0.62, "ip_gold_dk"))
        out.append(ship_box(f"grille{i}_glow", f0, f1, la, lb, z + 0.3, z + 0.7, "ip_grille"))
        n = 5
        for k in range(n):
            f = f0 + (f1 - f0) * (k + 0.5) / n
            out.append(ship_box(f"grille{i}_slat{k}", f - 0.34, f + 0.34, la - 0.05, lb + 0.05, z + 0.62, z + 0.98, "ip_bronze"))
    z = deck_z(-30.4, 0.0)
    out.append(lathe("stack", W(-25.4, 0.0, deck_z(-25.4, 0.0) - 0.3), UP, [(0.95, 0.0), (0.8, 1.2), (0.62, 2.9), (0.78, 3.0), (0.78, 3.4), (0.5, 3.4)], "ip_bronze", 10))


# ------------------------------------------------------------------------------------------------
# The tail fin and the two stabilisers

FIN = dict(root=(-18.2, -35.6), tip=(-31.2, -38.0), z_tip=24.2, th=(1.15, 0.42))
STAB = dict(f=(-24.4, -36.4), tip=(-33.6, -39.6), span=6.9, drop=1.4, th=(0.85, 0.32))


def _slab(name, outline, mid_n, th, material, inset=0.55, **kw):
    """A thin fin: `outline` = points in its middle plane (in order), mid_n = that plane's unit normal, th(p) = its
    thickness at a point. A sharp edge all round, flat faces inside it."""
    c = (sum(p[0] for p in outline) / len(outline), sum(p[1] for p in outline) / len(outline), sum(p[2] for p in outline) / len(outline))
    def inner(p, side):
        d = sub(c, p)
        ln = length(d)
        q = add(p, mul(d, min(0.45, inset / max(ln, 1e-6))))
        return add(q, mul(mid_n, side * th(q) / 2))
    n = len(outline)
    verts = list(outline) + [inner(p, 1) for p in outline] + [inner(p, -1) for p in outline]
    faces = []
    for i in range(n):
        j = (i + 1) % n
        faces.append((i, j, n + j, n + i))
        faces.append((j, i, 2 * n + i, 2 * n + j))
    faces.append(tuple(range(n, 2 * n)))
    faces.append(tuple(range(3 * n - 1, 2 * n - 1, -1)))
    return Part(name, verts, faces, material, **kw)


def _field(name, outline, mid_n, th, inset, lift, material, shade=None, **kw):
    """A panel let into a fin's face, on both sides: the outline drawn in by `inset`, `lift` proud of the face."""
    c = (sum(p[0] for p in outline) / len(outline), sum(p[1] for p in outline) / len(outline), sum(p[2] for p in outline) / len(outline))
    parts = []
    for side in (1, -1):
        pts = []
        for p in outline:
            d = sub(c, p)
            q = add(p, mul(unit(d), min(inset, 0.6 * length(d))))
            pts.append(add(q, mul(mid_n, side * (th(q) / 2 - 0.05))))
        parts.append(prism(f"{name}_{'p' if side > 0 else 's'}", pts if side > 0 else pts[::-1], mul(mid_n, side * (lift + 0.05)), material, house=shade, **kw))
    return parts


def fins(out, anchors, damaged=False):
    F_ = FIN
    r0, r1 = F_["root"]
    t0, t1 = F_["tip"]
    zt = F_["z_tip"]
    z0a, z0b = deck_z(r0, 0.0) - 0.4, deck_z(r1, 0.0) - 0.6

    def th(p):                                             # (thick at the root, thin at the tip)
        zl = p[2] - PAD["z"]
        k = min(1.0, max(0.0, (zl - z0a) / (zt - z0a)))
        return F_["th"][0] + (F_["th"][1] - F_["th"][0]) * k
    if damaged:                                            # the tip is shot away: a ragged edge two thirds up
        zc = z0a + (zt - z0a) * 0.66
        fa, fb = r0 + (t0 - r0) * 0.66, r1 + (t1 - r1) * 0.66
        outline = [W(r0, 0, z0a), W(fa, 0, zc), W(fa - 1.6, 0, zc + 2.2), W(fa - 3.0, 0, zc + 0.6), W(fa - 4.6, 0, zc + 2.6), W(fb + 0.4, 0, zc + 1.0), W(fb, 0, zc - 0.2), W(r1, 0, z0b)]
    else:
        outline = [W(r0, 0, z0a), W(t0, 0, zt - 0.5), W(t0 - 1.6, 0, zt + 0.3), W(t1, 0, zt + 0.9), W(t1 + 0.5, 0, zt - 1.6), W(r1 - 0.6, 0, z0b + 3.0), W(r1, 0, z0b)]
    out.append(_slab("fin", outline, PORT, th, "ip_lacq_a", inset=1.0))
    # its faces: the house's field, a gold disc on it (the Emperor's sun), gold along the leading edge
    if damaged:
        fld = [W(r0 - 2.6, 0, z0a + 1.6), W(fa - 0.7, 0, zc - 0.6), W(fb + 1.6, 0, zc - 1.0), W(r1 + 1.2, 0, z0b + 2.6)]
    else:
        fld = [W(r0 - 2.6, 0, z0a + 1.6), W(t0 - 0.5, 0, zt - 1.6), W(t1 + 1.5, 0, zt - 1.2), W(r1 + 1.2, 0, z0b + 2.6)]
    out.extend(_field("fin_field", fld, PORT, th, 0.0, 0.14, "HOUSE", shade=0.5 if damaged else 0.9))
    ec = W(r1 + 5.6, 0, z0b + 6.4)
    for side in (1, -1):
        c = add(ec, mul(PORT, side * (th(ec) / 2 + 0.12)))
        out.append(torus(f"fin_sun_{side}", c, mul(PORT, side), [(1.25, 0.0), (1.95, 0.0), (1.95, 0.2), (1.25, 0.2)], "ip_trim", 14))
        out.append(lathe(f"fin_gem_{side}", c, mul(PORT, side), [(0.72, 0.0), (0.72, 0.16), (0.42, 0.42), (0.05, 0.5)], "ip_ruby", 8))
        anchors.append((f"fx_glint_{1 if side > 0 else 2}", add(c, mul(PORT, side * 0.6)), 0.8))
    a, b = outline[0], outline[1]
    out.append(beam("fin_lead", add(a, mul(sub(b, a), 0.04)), add(a, mul(sub(b, a), 0.985)), 0.5, 0.62, "ip_trim", hint=PORT))
    tip_pt = W(t1, 0, zt + 0.9)                            # the fin's highest point (the intact fin's)
    top = add(tip_pt, (0.0, 0.0, 0.25))
    if not damaged:
        out.append(beam("fin_top", outline[2], outline[3], 0.42, 0.5, "ip_trim", hint=PORT))
        out.append(lathe("fin_beacon_s", add(tip_pt, (0.0, 0.0, -0.1)), UP, [(0.42, 0.0), (0.42, 0.35), (0.3, 0.45)], "ip_gold_dk", 8))
        out.append(lathe("fin_beacon", top, UP, [(0.34, 0.2), (0.44, 0.5), (0.34, 0.85), (0.06, 1.0)], "ip_red", 8))
    anchors.append(("fx_beacon_0", add(top, (0.0, 0.0, 0.6)), 0.05 if damaged else 0.5))      # (the damaged model: the tip is gone - the point is kept, tiny)
    # the stabilisers: swept, a little down, at the stern's quarters; a house chevron, a lamp on each tip
    St = STAB
    for i, s in enumerate((1, -1)):
        fa, fb = St["f"]
        ta, tb = St["tip"]
        (ca, qa), (cb, qb) = nacelle_at(s, fa), nacelle_at(s, fb)      # the root: along the nacelle's outer side
        ra, rb = (fa, ca[1] + s * qa * 0.82, ca[2] - qa * 0.25), (fb, cb[1] + s * qb * 0.82, cb[2] - qb * 0.25)
        la = ra[1] + s * St["span"]
        pa, pb = (ta, la, ra[2] - St["drop"]), (tb, la, ra[2] - St["drop"] - 0.2)
        ol = [W(*ra), W(*pa), W(*pb), W(rb[0], rb[1], rb[2])]
        ol[0], ol[3] = W(ra[0], ra[1] - s * 1.0, ra[2]), W(rb[0], rb[1] - s * 1.0, rb[2])      # (the root: inside the nacelle)
        nrm = unit(cross(sub(ol[1], ol[0]), sub(ol[3], ol[0])))
        if nrm[2] < 0:
            nrm = mul(nrm, -1.0)
        root_l = abs(ra[1])

        def th2(p, root_l=root_l, s=s):
            k = min(1.0, max(0.0, (abs(dot(sub(p, W(0, 0, 0)), PORT)) - root_l) / St["span"]))
            return St["th"][0] + (St["th"][1] - St["th"][0]) * k
        out.append(_slab(f"stab{i}", ol if s > 0 else ol[::-1], nrm, th2, "ip_lacq_b", inset=0.8))
        lead_a, lead_b = W(ra[0] - 0.4, ra[1] + s * 0.2, ra[2]), W(*pa)
        out.append(beam(f"stab{i}_lead", lead_a, add(lead_a, mul(sub(lead_b, lead_a), 0.99)), 0.46, 0.5, "ip_trim", hint=nrm))
        m0, m1 = lerp(ol[0], ol[3], 0.5), lerp(ol[1], ol[2], 0.5)
        ch = [lerp(lerp(ol[0], ol[1], 0.42), lerp(ol[3], ol[2], 0.42), k) for k in (0.16, 0.84)] + [lerp(lerp(ol[0], ol[1], 0.74), lerp(ol[3], ol[2], 0.74), k) for k in (0.84, 0.16)]
        up_pts = [add(p, mul(nrm, th2(p) / 2 - 0.03)) for p in ch]
        out.append(prism(f"stab{i}_mark", up_pts, mul(nrm, 0.16), "HOUSE", house=0.86))
        tipc = add(lerp(ol[1], ol[2], 0.35), mul(nrm, 0.25))
        out.append(lathe(f"stab{i}_lamp", tipc, nrm, [(0.36, -0.05), (0.42, 0.18), (0.24, 0.42), (0.05, 0.5)], "ip_red" if s > 0 else "ip_green", 8))


# ------------------------------------------------------------------------------------------------
# The bridge: a streamlined pod on the back, a wrap-round band of lit windows, a gold roof, a mast

BRIDGE = dict(fc=-7.0, rf=5.6, ra=11.4, hw=5.5, z0=13.0, sill=16.5, head=19.2, roof=21.6, segs=28)
MAST = dict(f=-9.6, top=27.6)


def _pod(theta, k=1.0):
    """The bridge's plan at angle theta (0 = dead ahead): (f, l), drawn in to k."""
    B_ = BRIDGE
    c, s = math.cos(theta), math.sin(theta)
    if c >= 0:
        return B_["fc"] + B_["rf"] * c * k, B_["hw"] * s * k
    taper = 1.0 - 0.9 * (-c) ** 2.4
    return B_["fc"] + B_["ra"] * c * (0.3 + 0.7 * k), B_["hw"] * s * k * taper


def _pod_h(f):
    """How much of its height the pod has at f: it runs down aft into the fin's root."""
    B_ = BRIDGE
    t = min(1.0, max(0.0, (B_["fc"] - 1.5 - f) / (B_["ra"] - 1.5)))
    return 1.0 - 0.62 * t * t * (3 - 2 * t)


def _pod_pt(theta, k, z):
    B_ = BRIDGE
    f, l = _pod(theta, k)
    return W(f, l, B_["z0"] + (z - B_["z0"]) * _pod_h(f))


def bridge(out, anchors, damaged=False):
    B_ = BRIDGE
    n = B_["segs"]
    th = [TAU * i / n for i in range(n)]
    K0, K1 = 0.97, 0.80                                    # the lit band leans in: its panes look up at the camera
    levels = [(1.0, B_["z0"]), (0.985, B_["sill"] - 0.3), (K0, B_["sill"]), (K1, B_["head"]), (K1 + 0.035, B_["head"] + 0.28), (K1 + 0.035, B_["head"] + 0.6),
              (K1 - 0.03, B_["head"] + 0.72), (0.58, B_["roof"] - 0.62), (0.3, B_["roof"] - 0.1), (0.05, B_["roof"])]
    rings = [[_pod_pt(t, k, z) for t in th] for (k, z) in levels]
    heart = W(B_["fc"] - 2.0, 0.0, B_["sill"])
    out.append(loft("bridge_wall", rings[:3], "ip_lacq_a", caps=(False, False), inside=heart))
    out.append(loft("bridge_band", rings[2:4], "ip_lacq_c", caps=(False, False), inside=heart))
    out.append(loft("bridge_eave", rings[3:7], "ip_trim", caps=(False, False), inside=heart))
    out.append(loft("bridge_roof", rings[6:], "ip_lacq_a", caps=(False, True), inside=heart))
    # gold ribs over the dark roof: one down the middle, two a side
    for j, a in enumerate((0.0, 0.62, -0.62, 1.45, -1.45, math.pi)):
        pts = [_pod_pt(a, k, z + 0.08) for (k, z) in levels[6:]]
        for i, (p0, p1) in enumerate(zip(pts[:-1], pts[1:])):
            out.append(beam(f"bridge_rib{j}_{i}", p0, p1, 0.36, 0.24, "ip_trim", hint=UP))
    # the windows: panes round the front and down both sides, gold mullions between them
    lit = (-118.0, 118.0)
    panes = 14
    for i in range(panes):
        a0 = math.radians(lit[0] + (lit[1] - lit[0]) * (i + 0.13) / panes)
        a1 = math.radians(lit[0] + (lit[1] - lit[0]) * (i + 0.87) / panes)
        z0_, z1_ = B_["sill"] + 0.22, B_["head"] - 0.2
        k0 = K0 + (K1 - K0) * 0.085 + 0.02
        k1 = K0 + (K1 - K0) * 0.925 + 0.02
        pts = [_pod_pt(a0, k0, z0_), _pod_pt(a1, k0, z0_), _pod_pt(a1, k1, z1_), _pod_pt(a0, k1, z1_)]
        am = (a0 + a1) / 2
        nrm = unit(WV(math.cos(am), math.sin(am), 0.4))
        dark = damaged and i in (2, 3, 9, 10, 11)
        out.append(prism(f"window{i}", pts, mul(nrm, -0.3), "ip_window_dk" if dark else "ip_window"))
    for i in range(panes + 1):
        a = math.radians(lit[0] + (lit[1] - lit[0]) * i / panes)
        p0, p1 = _pod_pt(a, K0 + 0.025, B_["sill"]), _pod_pt(a, K1 + 0.03, B_["head"])
        out.append(beam(f"mullion{i}", p0, p1, 0.3, 0.28, "ip_bronze", hint=WV(math.cos(a), math.sin(a), 0.0)))
    # a crown of small gold finials on the eave
    for i in range(9):
        a = math.radians(-128.0 + 256.0 * i / 8)
        p = _pod_pt(a, K1 + 0.02, B_["head"] + 0.6)
        out.append(lathe(f"crown{i}", p, UP, [(0.3, 0.0), (0.3, 0.2), (0.13, 0.55), (0.03, 1.2)], "ip_trim", 5, caps=(False, False)))
    # a small dish aerial on the roof's tail, looking up and aft
    dp = _pod_pt(math.pi, 0.5, B_["roof"] - 0.5)
    dn = unit(WV(-0.5, -0.25, 0.83))
    out.append(tube("dish_stalk", add(dp, (0.0, 0.0, -0.8)), add(dp, mul(dn, 1.0)), 0.2, "ip_bronze", 5))
    out.append(lathe("dish", add(dp, mul(dn, 1.0)), dn, [(0.2, 0.0), (1.0, 0.3), (1.6, 0.8), (1.6, 0.92), (0.95, 0.45), (0.15, 0.16)], "ip_trim", 12, caps=(True, True)))
    out.append(tube("dish_horn", add(dp, mul(dn, 1.1)), add(dp, mul(dn, 2.1)), 0.09, "ip_bronze", 4))
    # the mast: a yard, a lamp, the pennant's hoist (the flag itself is a chain of nodes: flags())
    M = MAST
    zf = B_["roof"] - 0.3
    mp = W(M["f"], 0.0, zf)
    top = W(M["f"] - 0.5, 0.0, M["top"])
    out.append(tube("mast", mp, top, 0.3, "ip_bronze", 6, r1=0.15))
    out.append(lathe("mast_lamp", top, UP, [(0.3, 0.0), (0.4, 0.3), (0.3, 0.62), (0.05, 0.75)], "ip_window_dk" if damaged else "ip_red", 8))
    anchors.append(("fx_beacon_1", add(top, (0.0, 0.0, 0.45)), 0.05 if damaged else 0.4))      # (the damaged model: the lamp is dark - the point is kept, tiny)
    out.append(lathe("mast_foot", mp, UP, [(0.75, -0.2), (0.75, 0.3), (0.4, 0.75)], "ip_trim", 8))
    yz = zf + 3.0
    if damaged:                                            # the yard's port arm is broken and hangs
        out.append(beam("mast_yard", W(M["f"] - 0.25, -1.7, yz), W(M["f"] - 0.25, 0.2, yz), 0.22, 0.22, "ip_trim"))
        out.append(beam("mast_yard_hang", W(M["f"] - 0.25, 0.25, yz), W(M["f"] - 0.05, 0.9, yz - 1.6), 0.22, 0.22, "ip_trim"))
    else:
        out.append(beam("mast_yard", W(M["f"] - 0.25, -1.7, yz), W(M["f"] - 0.25, 1.7, yz), 0.22, 0.22, "ip_trim"))
    for s in ((-1,) if damaged else (1, -1)):
        out.append(lathe(f"mast_yard_end{s}", W(M["f"] - 0.25, s * 1.7, yz), mul(PORT, s), [(0.24, -0.1), (0.24, 0.12), (0.05, 0.4)], "ip_trim", 6))
    # two whip aerials aft of the mast
    b = _pod_pt(math.pi + 0.7, 0.5, B_["roof"] - 0.6)
    out.append(tube("aerial", b, add(b, WV(-1.6, -0.5, 4.4)), 0.1, "ip_bronze", 4, r1=0.04))


# ------------------------------------------------------------------------------------------------
# Along the flanks: lit portholes, the banner row, the working lamps on the spine, deck fittings

PORTHOLES = (7.3, 11.5, 15.7, 19.9, 29.4, 32.8)      # the lit portholes along either topside (f): forward of the hatch and the nacelles
BANNERS = (9.4, 13.6, 17.8, 22.0)                    # the pennons hanging between them
WORK = (6.7, 10.6, 14.5, 18.4, 22.3, 29.5)     # the working lamps: on the spine, from the bridge to the foredeck


def flank(out, anchors, damaged=False):
    for s in (1, -1):
        sd = "p" if s > 0 else "s"
        for i, f in enumerate(PORTHOLES):
            q = s * 1.5
            c, n = hull(f, q, 0.2), hull_dir(f, q)
            r = 0.62 if f < 26 else 0.5
            out.append(lathe(f"port_{sd}{i}_bezel", c, n, [(r + 0.36, -0.3), (r + 0.3, 0.22), (r, 0.32)], "ip_trim", 6, hint=FWD, caps=(False, False)))
            dark = damaged and (i * 3 + (1 if s > 0 else 0)) % 4 == 0
            out.append(lathe(f"port_{sd}{i}", c, n, [(r, 0.3), (r * 0.5, 0.42)], "ip_window_dk" if dark else "ip_window", 6, hint=FWD, caps=(False, True)))
        # the banners: the house's cloth hanging from a gold rod under the deck's edge, down over the wale, to a point
        for i, f in enumerate(BANNERS):
            hw = 1.0
            burnt = damaged and s > 0 and i in (1, 2)
            rows = ((1.08, 1.0), (1.5, 1.0), (1.95, 1.0), (2.18, 0.6)) if burnt else ((1.08, 1.0), (1.5, 1.0), (1.95, 1.0), (2.3, 0.62), (2.6, 0.06))
            verts, faces = [], []
            for (q, k) in rows:
                verts += [hull(f - hw * k, s * q, 0.42), hull(f + hw * k, s * q, 0.42), hull(f + hw * k, s * q, 0.2), hull(f - hw * k, s * q, 0.2)]
            m = len(rows)
            for k in range(m - 1):
                a_, b_ = k * 4, (k + 1) * 4
                faces += [(a_, a_ + 1, b_ + 1, b_), (a_ + 1, a_ + 2, b_ + 2, b_ + 1), (a_ + 2, a_ + 3, b_ + 3, b_ + 2), (a_ + 3, a_, b_, b_ + 3)]
            faces.append((3, 2, 1, 0))
            e = (m - 1) * 4
            faces.append((e, e + 1, e + 2, e + 3))
            out.append(Part(f"banner_{sd}{i}", verts, faces, "HOUSE", house=(0.45 if burnt else (0.9 if i % 2 else 0.78))))
            ra, rb = hull(f - hw - 0.35, s * 1.06, 0.55), hull(f + hw + 0.35, s * 1.06, 0.55)
            out.append(beam(f"banner_{sd}{i}_rod", ra, rb, 0.34, 0.34, "ip_trim", hint=hull_dir(f, s * 1.06)))
    # the working lamps: amber lenses on the spine's ribs (fx_work: they run while the palace works)
    for i, f in enumerate(WORK):
        z = deck_z(f, 0.0) + 0.5
        c = W(f, 0.0, z)
        out.append(lathe(f"work{i}_socket", c, UP, [(0.62, -0.3), (0.62, 0.12), (0.45, 0.2)], "ip_gold_dk", 6, caps=(False, True)))
        out.append(lathe(f"work{i}_lens", c, UP, [(0.44, 0.15), (0.36, 0.4), (0.05, 0.52)], "ip_lens", 6, caps=(False, True)))
        anchors.append((f"fx_work_{i}", add(c, (0.0, 0.0, 0.5)), 0.7))
    # the foredeck: a round hatch, a low sensor dome further forward
    for name, f, l, r in (("hatch_fwd", 19.6, 3.1, 1.55), ("hatch_aft", -0.6, -3.6, 1.5)):
        z = deck_z(f, l) + 0.2
        n = unit(WV(0.0, l * 0.08, 1.0))
        c = W(f, l, z)
        out.append(torus(f"{name}_ring", c, n, [(r, -0.25), (r + 0.42, -0.25), (r + 0.42, 0.3), (r, 0.3)], "ip_trim", 12))
        out.append(lathe(f"{name}_lid", c, n, [(r, 0.12), (r * 0.6, 0.3), (0.05, 0.34)], "ip_lacq_b", 12, caps=(False, True)))
        out.append(beam(f"{name}_bar", add(c, mul(FWD, -r * 0.6)), add(c, mul(FWD, r * 0.6)), 0.26, 0.5, "ip_trim", hint=n))
    c = W(30.8, 0.0, deck_z(30.8, 0.0))
    out.append(lathe("sensor_ring", c, UP, [(1.25, -0.2), (1.25, 0.3), (0.95, 0.4)], "ip_trim", 10, caps=(False, True)))
    out.append(lathe("sensor", c, UP, [(0.95, 0.3), (0.82, 0.75), (0.45, 1.1), (0.05, 1.2)], "ip_ruby", 10, caps=(False, True)))
    anchors.append(("fx_glint_0", add(c, (0.0, 0.0, 1.3)), 0.9))


# ------------------------------------------------------------------------------------------------
# The landing gear and the boarding stair

GEAR = ((11.0, 0.0), (-14.0, 8.4), (-14.0, -8.4))      # the feet on the pad (f, l): the nose leg, the two main legs


def gear(out, damaged=False):
    for i, (f, l) in enumerate(GEAR):
        s = (1 if l > 0 else -1) if l else 0
        q = s * 2.72 if s else 3.0
        top = hull_local(f + (0.0 if s else -0.4), q) if s else (f - 0.4, 0.0, section(f - 0.4)["zk"])
        top = (top[0], top[1], top[2] + 0.9)
        foot = (f, l, 0.0)
        k = 1.0 if s else 0.85
        knee = lerp(foot, top, 0.52)
        out.append(lathe(f"gear{i}_foot", W(foot[0], foot[1], 0.0), UP, [(2.15 * k, 0.0), (2.15 * k, 0.34), (1.5 * k, 0.62), (0.7 * k, 0.9)], "ip_gold_dk", 10, caps=(False, True)))
        out.append(torus(f"gear{i}_ring", W(foot[0], foot[1], 0.32), UP, [(2.1 * k, -0.1), (2.42 * k, -0.1), (2.42 * k, 0.14), (2.1 * k, 0.14)], "ip_trim", 10))
        out.append(tube(f"gear{i}_piston", W(foot[0], foot[1], 0.7), W(*knee), 0.5 * k, "ip_steel", 6))
        out.append(tube(f"gear{i}_leg", W(*lerp(foot, top, 0.44)), W(*top), 0.92 * k, "ip_gold_dk", 8, r1=1.05 * k))
        out.append(torus(f"gear{i}_collar", W(*lerp(foot, top, 0.44)), WV(*sub(top, foot)), [(0.9 * k, -0.2), (1.2 * k, -0.2), (1.2 * k, 0.25), (0.9 * k, 0.25)], "ip_trim", 8))
        # a drag brace from the hull, aft of the leg, down to its knee
        b0 = hull_local(f - 3.4, q if s else 2.95) if s else (f - 3.6, 0.0, section(f - 3.6)["zk"] + 0.4)
        out.append(tube(f"gear{i}_brace", W(b0[0], b0[1], b0[2] + 0.4), W(*lerp(foot, top, 0.36)), 0.3, "ip_bronze", 6))
        # the open door of its bay: a lacquer panel hanging beside the leg
        if s:
            d0 = hull_local(f + 1.5, s * 2.5)
            d1 = hull_local(f - 1.5, s * 2.5)
            pts = [W(*d0), W(*d1), W(d1[0], d1[1] + s * 0.7, d1[2] - 2.5), W(d0[0], d0[1] + s * 0.7, d0[2] - 2.5)]
            out.append(prism(f"gear{i}_door", pts if s > 0 else pts[::-1], WV(0.0, s * 0.22, 0.0), "ip_lacq_b"))


STAIR = dict(n=9, run=1.06, w=2.1)       # the flight: steps (the pad is the last), a tread's run, its width


def stair(out, anchors, damaged=False):
    """The boarding stair on the port side, as a ship's accommodation ladder: a lit doorway in the topside under a
    small gold canopy, a landing at the wale, a flight of steps forward along the hull down to the pad - the house's
    carpet all the way, gold rails."""
    f = HATCH_F
    hw = HATCH["w"] / 2
    q0, q1 = HATCH["q0"], HATCH["q1"]
    # the doorway: a lit panel in a deep gold frame, a canopy over it
    corners = [(f - hw, q1), (f + hw, q1), (f + hw, q0), (f - hw, q0)]
    out.append(Part("hatch_light", [hull(ff, qq, 0.14) for (ff, qq) in corners], [(0, 1, 2, 3)], "ip_window", toward=W(f, 40.0, 12.0)))
    out.append(prism("hatch_back", [hull(ff, qq, 0.02) for (ff, qq) in corners], mul(hull_dir(f, 1.5), 0.1), "ip_hall"))
    for i, (a, b) in enumerate(((0, 1), (1, 2), (2, 3), (3, 0))):
        pa, pb = hull(*corners[a], 0.35), hull(*corners[b], 0.35)
        out.append(beam(f"hatch_frame{i}", pa, pb, 0.46, 0.62, "ip_trim", hint=hull_dir(f, 1.5)))
    ca, cb = hull_local(f - hw - 0.3, q0 - 0.06, 0.3), hull_local(f + hw + 0.3, q0 - 0.06, 0.3)
    out.append(prism("hatch_canopy", [W(*ca), W(*cb), W(cb[0], cb[1] + 1.5, cb[2] - 0.2), W(ca[0], ca[1] + 1.5, ca[2] - 0.2)], (0.0, 0.0, 0.3), "ip_trim"))
    # the landing at the wale
    S = section(f)
    zp = S["zm"] - 0.3
    l_in, l_out = S["b"] - 0.5, S["b"] + STAIR["w"] + 0.35
    out.append(ship_box("landing", f - hw - 0.5, f + hw + 0.5, l_in, l_out, zp - 0.4, zp, "ip_bronze"))
    out.append(ship_box("landing_carpet", f - hw - 0.2, f + hw + 0.5, l_in + 0.5, l_out - 0.28, zp - 0.02, zp + 0.1, "HOUSE", house=0.86))
    for i, ff in enumerate((f - hw - 0.2, f + hw + 0.2)):
        b0 = hull_local(ff, 2.55)
        out.append(tube(f"landing_strut{i}", W(ff, l_out - 0.3, zp - 0.3), W(*b0), 0.2, "ip_bronze", 5))
    # the flight: forward along the hull, down to the pad
    n, run, w = STAIR["n"], STAIR["run"], STAIR["w"]
    rise = zp / n
    fs = f + hw + 0.5
    la, lb = S["b"] + 0.3, S["b"] + 0.3 + w
    for k in range(n - 1):                                 # tread k: one rise below the one before; the pad is the last step
        fa, zt = fs + run * k, zp - rise * (k + 1)
        out.append(ship_box(f"step{k}", fa, fa + run + 0.06, la, lb, zt - 0.3, zt, "ip_bronze"))
        out.append(ship_box(f"carpet{k}", fa - 0.02, fa + run + 0.08, la + 0.3, lb - 0.3, zt - 0.02, zt + 0.1, "HOUSE", house=0.92 if k % 2 else 0.84))
    fe = fs + run * (n - 1)
    out.append(ship_box("carpet_foot", fe - 0.1, fe + 2.3, la + 0.3, lb - 0.3, 0.0, 0.12, "HOUSE", house=0.84))
    for j, l in enumerate((la - 0.12, lb + 0.12)):
        a, b = W(fs - 0.2, l, zp - 0.2), W(fe + 0.1, l, 0.2)
        out.append(beam(f"stair_string{j}", a, b, 0.26, 0.7, "ip_lacq_b"))
        if j == 1:                                         # the rail on the open side, round the landing's corner too
            ra, rb = add(a, (0, 0, 2.3)), add(b, (0, 0, 2.3))
            out.append(beam("stair_rail", ra, rb, 0.2, 0.2, "ip_trim"))
            for k in (0.0, 0.33, 0.66, 1.0):
                out.append(beam(f"stair_post{int(k * 3)}", add(lerp(a, b, k), (0, 0, 0.3)), lerp(ra, rb, k), 0.18, 0.18, "ip_trim"))
            lz = W(f - hw - 0.5, l_out - 0.1, zp + 2.1)
            out.append(beam("landing_rail", lz, ra, 0.2, 0.2, "ip_trim"))
            out.append(beam("landing_post", W(f - hw - 0.4, l_out - 0.1, zp), lz, 0.18, 0.18, "ip_trim"))
            out.append(beam("landing_rail_end", lz, W(f - hw - 0.5, l_in + 0.9, zp + 2.1), 0.2, 0.2, "ip_trim"))
    anchors.append(("fx_light_4", hull(f, 1.5, 1.0), 0.6))


# ------------------------------------------------------------------------------------------------
# The pad: a round deck of the Emperor's green-black marble on the palace's top tier, gold inlay, landing lamps

PAD_LAMPS = 8


def pad(out, anchors, damaged=False):
    P = PAD
    c, r = P["c"], P["r"]
    segs = P["segs"]
    co = (c[0], c[1], 0.0)
    out.append(lathe("pad_drum", (c[0], c[1], P["z0"] - 0.3), UP, [(r - 2.8, 0.0), (r - 2.8, P["z_drum"] - P["z0"] + 0.35)], "ip_marble_b", segs, group="pad"))
    out.append(lathe("pad_slab", (c[0], c[1], P["z_drum"]), UP, [(r - 1.0, 0.0), (r, 0.35), (r, P["z"] - P["z_drum"] - 0.28), (r - 0.3, P["z"] - P["z_drum"])],
                     "ip_marble_a", segs, group="pad"))
    out.append(torus("pad_rim", (c[0], c[1], P["z"] - 0.62), UP, [(r - 0.05, 0.0), (r + 0.3, 0.0), (r + 0.3, 0.44), (r - 0.05, 0.44)], "ip_trim", segs, group="pad"))
    # the inlay: a gold ring inside the rim, a smaller one about the middle, a line along the ship's keel, ticks
    zt = P["z"]
    for name, rr, w in (("pad_ring_o", r - 2.6, 0.42), ("pad_ring_i", 6.4, 0.34)):       # (flat: a band lying on the marble)
        ri = ring((c[0], c[1], zt + 0.05), UP, rr, segs)
        ro = ring((c[0], c[1], zt + 0.05), UP, rr + w, segs)
        out.append(loft(name, [ri, ro], "ip_trim", caps=(False, False), inside=(c[0], c[1], zt - 5.0), group="pad"))
    for s in (1, -1):
        out.append(beam(f"pad_axis{s}", W(s * 6.9, 0.0, 0.0), W(s * (r - 2.7), 0.0, 0.0), 0.36, 0.12, "ip_trim", group="pad"))
    for k in range(8):
        a = TAU * (k + 0.5) / 8
        d = add(mul(FWD, math.cos(a)), mul(PORT, math.sin(a)))
        p0, p1 = add((c[0], c[1], zt), mul(d, r - 5.4)), add((c[0], c[1], zt), mul(d, r - 2.7))
        out.append(beam(f"pad_tick{k}", p0, p1, 0.3, 0.1, "ip_trim", group="pad"))
    # the lamps round the rim; the three the camera sees best get a light of their own
    lit = {}
    for k in range(PAD_LAMPS):
        a = TAU * (k + 0.5) / PAD_LAMPS
        d = add(mul(FWD, math.cos(a)), mul(PORT, math.sin(a)))
        p = add((c[0], c[1], zt), mul(d, r - 1.3))
        broken = damaged and k in (1, 6)
        out.append(lathe(f"pad_lamp{k}_s", p, UP, [(0.62, -0.1), (0.62, 0.3), (0.4, 0.42)], "ip_gold_dk", 6, caps=(False, False), group="pad"))
        if not broken:
            out.append(lathe(f"pad_lamp{k}", add(p, (0, 0, 0.36)), UP, [(0.4, 0.0), (0.46, 0.25), (0.3, 0.55), (0.05, 0.66)], "ip_lamp", 6, caps=(False, True), group="pad"))
        lit[k] = (add(p, (0.0, 0.0, 0.7)), broken)
    order = sorted(lit, key=lambda k: lit[k][0][1])[:3]     # the three southernmost
    for j, k in enumerate(sorted(order, key=lambda k: lit[k][0][0])):
        anchors.append((f"fx_light_{j + 1}", lit[k][0], 0.05 if lit[k][1] else 0.5))
    # the ship is being looked after: two chests and a hose reel on the pad aft of the stair, a hose up to the belly
    if True:
        zt = P["z"]
        for k, (f, l, hf, hl_, hh, yaw) in enumerate(((-5.4, 15.2, 1.3, 0.95, 1.5, 0.3), (-8.2, 14.0, 1.0, 0.8, 1.1, -0.25))):
            ca, sa = math.cos(yaw), math.sin(yaw)
            ax_, ay_ = add(mul(FWD, ca), mul(PORT, sa)), add(mul(FWD, -sa), mul(PORT, ca))
            cc = W(f, l, hh / 2)
            out.append(box(f"chest{k}", cc, ax_, ay_, UP, hf, hl_, hh / 2, "ip_lacq_b", group="pad"))
            out.append(box(f"chest{k}_band", add(cc, (0, 0, hh * 0.18)), ax_, ay_, UP, hf + 0.08, hl_ + 0.08, 0.16, "ip_trim", group="pad"))
            out.append(box(f"chest{k}_lid", add(cc, (0, 0, hh / 2 + 0.08)), ax_, ay_, UP, hf + 0.05, hl_ + 0.05, 0.1, "ip_gold_dk", group="pad"))
        rc = W(-11.6, 10.4, 0.9)
        out.append(lathe("reel", add(rc, mul(FWD, -0.55)), FWD, [(0.5, 0.0), (1.0, 0.0), (1.0, 0.14), (0.62, 0.2), (0.62, 0.9), (1.0, 0.96), (1.0, 1.1), (0.5, 1.1)], "ip_bronze", 10, group="pad"))
        out.append(ship_box("reel_foot", -12.3, -10.9, 9.9, 10.9, 0.0, 0.5, "ip_gold_dk", group="pad"))
        hose = [W(-11.6, 10.4, 1.5), W(-11.4, 9.2, 2.6), W(-10.8, 7.6, 3.4), W(-10.2, 6.2, 4.4), W(-9.8, 5.0, section(-9.8)["zk"] + 1.4)]
        for k, (p0, p1) in enumerate(zip(hose[:-1], hose[1:])):
            out.append(tube(f"hose{k}", p0, p1, 0.26, "rubber", 5, group="pad"))
    # gold corbels under the slab's overhang: two on each face of the top tier
    ang0 = math.radians(PALACE["ang"])
    half = PALACE["half"] * PALACE["top"] + 1.4            # the top tier's ledge
    for k in range(4):
        a = ang0 + TAU * k / 4
        d = (math.cos(a), math.sin(a), 0.0)
        t = (-d[1], d[0], 0.0)
        for j, off in enumerate((-5.6, 5.6)):
            base = add(add((c[0], c[1], 0.0), mul(d, half - 0.2)), mul(t, off))
            tip_ = add(add((c[0], c[1], 0.0), mul(d, r - 1.0)), mul(t, off))
            pts = [add(base, (0, 0, P["z0"] - 3.4)), add(tip_, (0, 0, P["z_drum"] + 0.05)), add(base, (0, 0, P["z_drum"] + 0.05))]
            out.append(prism(f"pad_corbel{k}{j}", [add(p, mul(t, -0.6)) for p in pts], mul(t, 1.2), "ip_gold_dk", group="pad"))


# ------------------------------------------------------------------------------------------------
# The flags: two chains of cloth strips (nodes flag_K_N: the engine waves them)

WIND = math.degrees(math.atan2(6.0, 13.0))     # the engine's wind blows to (13, 6) in the model's frame: east-north-east
FLAGS = (dict(name="pennant", n=6, strip=1.45, h=(2.5, 0.5), wave=(5.0, -9.0, -7.0, 8.0, 9.0, -6.0)),     # at the masthead: long, tapering
         dict(name="ensign", n=5, strip=1.5, h=(4.4, 4.4), wave=(6.0, -10.0, -8.0, 8.0, 10.0)))          # on its staff at the stern


def flag_hoists(damaged=False):
    """Where the two flags are hoisted (model px): the hinge of each chain's first strip, the flag's middle height."""
    M = MAST
    zf = BRIDGE["roof"] - 0.3
    p0 = W(M["f"] - 0.42, 0.0, zf + 5.0)
    st = SHIP["stern"]
    p1 = W(st + 2.7, -8.0, deck_z(st + 2.7, -8.0) + 4.9)
    return [p0, p1]


def staff(out, damaged=False):
    """The ensign's staff at the starboard quarter (the pennant flies from the mast)."""
    st = SHIP["stern"]
    f, l = st + 2.7, -8.0
    z = deck_z(f, l) - 0.3
    top = z + 8.0
    out.append(lathe("staff_foot", W(f, l, z), UP, [(0.6, 0.0), (0.6, 0.5), (0.34, 0.8)], "ip_trim", 8))
    out.append(tube("staff", W(f, l, z), W(f, l, top), 0.24, "ip_bronze", 6, r1=0.16))
    out.append(lathe("staff_finial", W(f, l, top), UP, [(0.16, 0.0), (0.4, 0.3), (0.3, 0.7), (0.04, 1.2)], "ip_trim", 6))


def flag_strips(damaged=False):
    """-> [(node name, parent node or None, hinge (model px), yaw deg, Part built about the hinge: x along the cloth,
    z up)]: the strips of both chains."""
    out = []
    for k, (F_, hoist) in enumerate(zip(FLAGS, flag_hoists(damaged))):
        yaw = WIND
        hinge = hoist
        n = F_["n"]
        for i in range(n):
            yaw += F_["wave"][i]
            h0 = F_["h"][0] + (F_["h"][1] - F_["h"][0]) * i / n
            h1 = F_["h"][0] + (F_["h"][1] - F_["h"][0]) * (i + 1) / n
            torn = damaged
            rag = (0.85, 0.7, 0.5, 0.36, 0.2, 0.1) if k == 1 else (1.0, 0.9, 0.6, 0.72, 0.3, 0.12, 0.05)     # how much of its height is left along it
            t0, t1 = (rag[i], rag[i + 1]) if torn else (1.0, 1.0)
            L_ = F_["strip"] + 0.04
            verts, faces = [], []
            nx = 4
            for side in (-1, 1):
                b = len(verts)
                for j in range(nx + 1):
                    x = L_ * j / nx
                    h = h0 + (h1 - h0) * j / nx
                    tt = t0 + (t1 - t0) * j / nx
                    verts += [(x, side * 0.06, -h / 2), (x, side * 0.06, -h / 2 + h * tt)]
                for j in range(nx):
                    q = (b + 2 * j, b + 2 * j + 2, b + 2 * j + 3, b + 2 * j + 1)
                    faces.append(q if side < 0 else q[::-1])
            shade = (0.5 if i % 2 else 0.42) if torn else (0.92 if i % 2 else 0.84)
            out.append((f"flag_{k}_{i}", f"flag_{k}_{i - 1}" if i else None, hinge, yaw, Part(f"flag{k}_{i}", verts, faces, "HOUSE", house=shade, group="flag")))
            a = math.radians(yaw)
            hinge = add(hinge, (math.cos(a) * F_["strip"], math.sin(a) * F_["strip"], 0.0))
    return out


# ------------------------------------------------------------------------------------------------
# Everything


def bow_armour(out, damaged):
    """Underslung manoeuvring pods, with sloped armoured fronts and inset grilles.

    Their inner ends are buried in the keel. The trailing edges stop clear of
    the staircase and clear the landing pad even on the port side.
    """
    for side in (-1, 1):
        key = 'port' if side > 0 else 'starboard'
        hit = damaged and side > 0

        def shroud(suffix, sections, material, shade=None):
            # f, inner edge, outer edge, chine height, top
            rings = []
            for f, inner, width, bottom, top in sections:
                rings.append([W(f, side * l, z) for l, z in
                              [(inner, bottom), (width - .93, bottom), (width, bottom + .85),
                               (width, top - .72), (width - .84, top), (inner, top)]])
            out.append(loft(f"pod_{key}_{suffix}", rings, material, house=shade))

        shroud("lower", [(9.9, 6., 12.6, 6.45, 9.5), (15., 6., 15., 5.85, 9.76),
                         (31.7, 6., 15., 6.1, 10.1), (37., 5., 10.5, 7.22, 10.6)], "ip_lacq_c")
        shroud("beak", [(29., 6., 15.26, 6., 10.42), (32., 4.5, 15.26, 6., 10.7),
                        (39., 3., 9.56, 7.7, 13.42), (40.4, 2., 6.4, 8.93, 13.16)], "ip_gold_c")
        shroud("aft", [(9.7, 6., 12.5, 6.3, 9.4), (14.63, 6., 15.3, 5.75, 9.75),
                       (16.1, 6., 15.3, 5.8, 9.8)], "ip_gold_d")
        for j in range(3):
            f = 16.3 + j * 4.2
            if hit and j == 0:
                continue
            shroud(f"scale{j}", [(f, 9., 15.19, 5.9, 9.82 + .12 * j),
                                  (f + 4., 9., 15.19, 5.9, 9.93 + .12 * j)], GOLD[2+j])
        out.append(ship_box(f"pod_{key}_grille", 17., 28., side * 15.245 - .195, side * 15.245 + .195,
                            7.2, 8.96, "ip_core"))
        for j in range(8):
            f = 17.56 + j * 1.37
            if hit and j < 3:
                continue
            out.append(beam(f"pod_{key}_fin{j}", W(f - .36, side * 15.5, 7.23),
                            W(f + .36, side * 15.5, 8.92), .28, .34, "ip_gold_dk", hint=PORT))
        out.append(beam(f"pod_{key}_needle", W(32., side * 14.66, 10.45),
                        W(38.85, side * 9.08, 13.26), .52, .45, "ip_trim", hint=UP))
        # Recessed cooling louvres follow the diagonal shoulder of the pod.
        # The slot narrows towards the bow where the chine rises.
        def vane(t, height, recess):
            f = 32. + 7. * t
            extent = 15.26 - 5.70 * t
            return W(f, side * (extent + recess), 8.48 + 2.26 * t + height)

        def inset(name, span, top, bottom, forward, material):
            outline = [vane(t, z, forward) for t, z in
                       ((span[0], top), (span[1], top), (span[1], bottom), (span[0], bottom))]
            out.append(prism(f"pod_{key}_{name}", outline, WV(-.18, -.17 * side), material))

        inset("frame", (.15, .81), .75, -.84, .047, "ip_bronze")
        inset("inlet", (.19, .77), .53, -.64, .093, "ip_lacq_a")
        for j in range(5):
            f = .235 + .117 * j
            inset(f"louvre{j}", (f, f + .044), .52, -.65, .164, "ip_gold_dk")

        # The forward section gets small dark flight windows, separate from the
        # brighter row of passenger portholes along the flank.
        for j, (start, end) in enumerate(((34.72, 36.3), (36.65, 38.23), (38.58, 40.0))):
            out.append(plate(f"bow_{key}_glass{j}", start, end, side * .17, side * .98,
                             "ip_lacq_b", lift=.53, thick=.3, gap=.13, nf=2))


def armoured_deck(out, damaged):
    """Two low ridges of overlapping heat shields either side of the lamp rail.

    The latch plates follow the camber, including where the bow falls away.
    Every cover sits on the same underlying dark casing. A missing shield in
    the damaged version exposes the top of that casing and three conduits.
    """
    for side in (-1, 1):
        key = 'port' if side > 0 else 'starboard'
        sections = ((-.3, 8.44, 16.23), (5.92, 10.1, 17.76), (12., 10.7, 18.18),
                    (18.24, 10.64, 18.26), (24.44, 10.3, 18.17), (30.4, 9.11, 17.45),
                    (35.87, 7.07, 15.58))

        def profile(f, y, h, drop, inset):
            # Centre of the ship to outer eave, with a shallow chamfer each side.
            e = 1.53 + inset
            y -= inset
            h -= drop
            return [W(f, side * l, z) for l, z in
                    ((e, 13.02), (y, 12.97), (y, h - 1.48), (y - 1.89, h - .24),
                     (e + .72, h), (e, h - .68))]

        out.append(loft(f"deck_{key}_well", [profile(*s, .76, .12) for s in sections], "ip_lacq_a"))
        for i, (start, end) in enumerate(zip(sections, sections[1:])):
            tag = f"deck_{key}_{i}_"

            def span(k):
                return tuple(a * (1.-k) + k * b for a, b in zip(start, end))

            def roof(k, v, lift=0.):
                # v interpolates from the inside rail to the wide chamfer.
                f, y, h = span(k)
                return W(f, side * (2.25 + v * (y - 4.14)), h - .24 * v + lift)

            if damaged and side > 0 and i == 2:
                for j in range(3):
                    t = .19 + .296 * j
                    out.append(beam(tag + str(j), roof(t, .07, -.76), roof(t, .99, -.76),
                                    .49, .69, "ip_bronze"))
                continue

            rings = [profile(*span(k), edge * .26, edge * .2)
                     for k, edge in ((.014, 1), (.05, 0), (.95, 0), (.986, 1))]
            out.append(loft(tag + "shield", rings, "ip_ivory" if i not in (0, 4) else "ip_gold_c"))

            # Engraved bronze seat for the coloured or gilded top plate.
            def facing(suffix, k0, k1, v0, v1, rise, mat, shade=None):
                out.append(loft(tag + suffix, [[roof(k, v, z) for k, v in
                                                ((k0, v0), (k1, v0), (k1, v1), (k0, v1))]
                                               for z in (-.11, rise)], mat, house=shade))

            if i in (0, 4):
                facing("rim", .225, .735, -.01, 1.02, .055, "ip_bronze")
                facing("flash", .275, .68, .01, 1., .087, "HOUSE", .79)
            else:
                facing("rim", .145, .841, .13, .97, .045, "ip_gold_dk")
                facing("field", .181, .79, .182, .92, .076, "ip_gold_c")
                for j in range(3):
                    k = .196 + .102 * j
                    facing(f"vent{j}", k, k + .051, .42, .83, .105, "ip_bronze")

            if i != 5:
                # The rectangular latches sit against the vertical flank.
                for j, t in enumerate((.17, .78)):
                    f, y, h = span(t)
                    out.append(ship_box(f"{tag}latch{j}", f - .36, f + .36, side * y - .29, side * y + .29,
                                        h - 2.95, h - 1.65, "ip_bronze", .82))
                    out.append(lathe(f"{tag}rivet{j}", W(f, side * y, h - 2.03), mul(PORT, side),
                                     [(.24, .24), (.19, .39)], "ip_trim", 6))


def build(damaged=False):
    """-> (parts, anchors [(name, (x, y, z) model px, size)], flags [flag_strips()])."""
    out, anchors = [], []
    pad(out, anchors, damaged)
    hull_core(out)
    hull_plates(out)
    hull_lines(out)
    bow_armour(out, damaged)
    armoured_deck(out, damaged)
    engines(out)
    nacelles(out, anchors, damaged)
    fins(out, anchors, damaged)
    bridge(out, anchors, damaged)
    flank(out, anchors, damaged)
    gear(out, damaged)
    stair(out, anchors, damaged)
    staff(out, damaged)
    for i in range(3):                                     # the engines' heat (a warm puff while the palace works)
        p, d = bell_mouth(i)
        anchors.append((f"fx_vent_{i}", add(p, mul(d, 0.6)), 0.6 if i else 0.8))
    anchors.append(("fx_smoke_0", W(-25.4, 0.0, deck_z(-25.4, 0.0) + 3.3), 0.3))
    return out, anchors, flag_strips(damaged)


def places():
    """Points of the ship in the model's frame for the review renders (the nose, the bridge, the engines, the legs)."""
    B_ = BRIDGE
    tip = SHIP["tip"]
    return dict(centre=[PALACE["c"][0], PALACE["c"][1] + 2.0, 32.0], ship=list(W(2.0, 0.0, 9.0)), nose=list(W(tip - 6.0, 0.0, _ZS(tip - 6.0))), bridge=list(W(B_["fc"], 0.0, B_["head"])),
                engines=list(W(BLOCK_F - 2.0, 0.0, 9.9)), gear=list(W(-2.0, 9.0, 2.0)), fin=list(W(-30.0, 0.0, 20.0)),
                heading=SHIP["heading"], pad_top=PAD["z"])


# The palette (sRGB; (metallic, roughness, kind)): the ship's own materials. The kinds are the surface pass's
# (reimagined_palace_imperial.py); HOUSE is the kits'.
COL = dict(
    ip_ivory=(.928, .726, .372),      # insulated covers on the forward deck
    ip_gold_a=(.84, .567, .278), ip_gold_b=(.805, .526, .235), ip_gold_c=(.887, .628, .315), ip_gold_d=(.761, .465, .208),
    ip_gold_e=(.732, .449, .22),     # the plating's gold in close tones (deep: a plate that faces the sky mirrors it pale); e: a plate replaced once, duller
    ip_trim=(.95, .65, .33),       # gilding: the wale, the nose, rims, frames
    ip_gold_dk=(0.700, 0.490, 0.170),    # collars, sockets, corbels: darker
    ip_lacq_a=(0.050, 0.086, 0.076), ip_lacq_b=(0.040, 0.070, 0.064), ip_lacq_c=(0.064, 0.100, 0.086),      # green-black lacquer
    ip_core=(0.020, 0.024, 0.024),       # under the plates: the joints
    ip_bronze=(0.270, 0.195, 0.115),     # dark bronze: legs, slats, poles
    ip_steel=(0.640, 0.630, 0.600),      # the legs' pistons
    ip_bell=(0.250, 0.205, 0.165),       # the engine bells: heat-stained alloy
    ip_noz_in=(0.110, 0.060, 0.038),     # inside a bell: sooted at the lip
    ip_noz_warm=(0.270, 0.095, 0.040),   # ... burnt further in, a faint glow
    ip_noz_hot=(0.480, 0.170, 0.050),    # ... hotter towards the throat
    ip_noz_core=(0.640, 0.270, 0.075),   # ... the throat itself
    ip_grille=(0.900, 0.330, 0.080),     # the heat exchangers' glow under their louvres
    ip_window=(1.000, 0.900, 0.620),     # lit glass: the bridge, the portholes, the hatch - paler and whiter than the gold round it
    ip_window_dk=(0.085, 0.070, 0.055),  # ... a dark pane (the damaged model)
    ip_lens=(0.780, 0.400, 0.090),       # the working lamps' lenses: amber
    ip_ruby=(0.620, 0.070, 0.050),       # the jewels: the sensor dome, the fin's suns
    ip_lamp=(1.000, 0.930, 0.720),       # lamp beads: the pad's landing lamps
    ip_red=(0.800, 0.140, 0.080),        # the beacons, the port lamp
    ip_green=(0.300, 0.850, 0.350),      # the starboard lamp
    ip_lantern=(.836, .556, .227),     # warm glass behind the galleries
    ip_hall=(0.050, 0.044, 0.040),       # inside the hatch
    ip_marble_a=(0.066, 0.092, 0.084), ip_marble_b=(0.052, 0.074, 0.068),      # the pad: the Emperor's green-black marble
    rubber=(0.070, 0.070, 0.070),        # (building_common's: the hose)
)
SPEC = dict(
    ip_ivory=(.73, .49, "gold"),
    ip_gold_a=(.82, .46, "gold"), ip_gold_b=(.73, .47, "gold"), ip_gold_c=(.83, .415, "gold"), ip_gold_d=(.78, .51, "gold"), ip_gold_e=(.64, .50, "gold"),
    ip_trim=(1.0, 0.26, "trim"), ip_gold_dk=(1.0, 0.40, "trim"),
    ip_lacq_a=(0.0, 0.22, "lacquer"), ip_lacq_b=(0.0, 0.26, "lacquer"), ip_lacq_c=(0.0, 0.20, "lacquer"),
    ip_core=(0.0, 0.8, "dark"), ip_bronze=(0.8, 0.46, "trim"), ip_steel=(0.9, 0.24, "steel"), ip_bell=(0.7, 0.42, "bell"),
    ip_noz_in=(0.0, 0.9, "glass"), ip_noz_warm=(0.0, 0.85, "glass"), ip_noz_hot=(0.0, 0.8, "glass"), ip_noz_core=(0.0, 0.6, "glass"), ip_grille=(0.0, 0.6, "glass"),
    ip_window=(0.0, 0.18, "glass"), ip_window_dk=(0.0, 0.2, "glass"), ip_lens=(0.0, 0.1, "glass"), ip_ruby=(0.6, 0.1, "glass"),
    ip_lamp=(0.0, 0.3, "glass"), ip_red=(0.0, 0.3, "glass"), ip_green=(0.0, 0.3, "glass"),
    ip_lantern=(.0, .28, "glass"),
    ip_hall=(0.0, 0.9, "dark"), ip_marble_a=(0.0, 0.28, "marble"), ip_marble_b=(0.0, 0.32, "marble"), rubber=(0.0, 0.9, "rubber"),
)
# (linear RGB, the brightest channel = strength: docs/3d-models.md "Emission")
EMIT = dict(ip_lantern=(.22, .09, .022), ip_window=(1.000, 0.700, 0.330), ip_noz_in=(0.012, 0.004, 0.001), ip_noz_warm=(0.060, 0.015, 0.003), ip_noz_hot=(0.185, 0.046, 0.009),
            ip_noz_core=(0.450, 0.165, 0.034),    # (dim: the engines idle - an ember in the throat, not a running drive)
            ip_grille=(0.420, 0.095, 0.015), ip_lamp=(1.000, 0.760, 0.420), ip_red=(0.900, 0.100, 0.050), ip_green=(0.200, 0.900, 0.250), ip_lens=(0.500, 0.220, 0.040), ip_ruby=(0.090, 0.008, 0.004))


if __name__ == "__main__":
    parts, anchors, flags = build()
    by = {}
    for p in parts:
        by[p.name.split("_")[0].rstrip("0123456789")] = by.get(p.name.split("_")[0].rstrip("0123456789"), 0) + p.tris()
    print(sum(p.tris() for p in parts) + sum(f[4].tris() for f in flags), "triangles;", len(parts), "parts")
    for k, v in sorted(by.items(), key=lambda kv: -kv[1]):
        print(f"  {k}: {v}")
    xs = [v for p in parts for v in p.verts]
    print("x %.1f..%.1f  y %.1f..%.1f  z %.1f..%.1f" % (min(v[0] for v in xs), max(v[0] for v in xs), min(v[1] for v in xs), max(v[1] for v in xs),
                                                      min(v[2] for v in xs), max(v[2] for v in xs)))
    for a in anchors:
        print("  anchor %-12s (%.1f, %.1f, %.1f) size %g" % (a[0], *a[1], a[2]))
