"""The owner's eagle on the Reimagined Atreides barracks v3 (round 3, the owner: "I still love my eagle more, can we
just improve his wings and put it on our building? My eagle looks more beautiful because he is white").

This is HIS bird - the white eagle of his own concept generator (reimagined_atreides_eagle_hall.py, private) - put on
our hall: its frame (bird(s, f, z): s along the wingspan, f along its line of sight, the span rising towards the far
wing), its proportions and its pose are his numbers, used as they are: the body ("mantle") and the head's lofts, the
hooked beak and the lower mandible, the brows, the cheek lamellae, the neck scales, the wings' leading edge (EDGE) and
arm (SPAR), where every feather of his two rows is rooted and where it ends. White body, head and wing tops, brown
flight feathers. What is ours:

  * the WINGS' feathers: where his rows were flat planks, each feather is now a real one (atreides_hawk.feather: quill,
    tapered vane, rounded tip, cambered over its shaft, a little curved, shingled under its neighbour) lying in the
    wing's own surface (no feather stands across its row like the slat of a blind: no gaps) - 17 long brown flight
    feathers a wing hanging from the arm where his 12 planks hung; over their roots 21 brown coverts (his second
    row, now lying on the long feathers), over those a row of white coverts hanging from the arm's front (his "nacre"
    scallops), and rows of small soft white feathers over the arm, from behind over its top to its front;
  * the white body: rows of small soft white feathers lying on the mantle (plumage instead of a bare lump);
  * the eyes: cut amber stones in his sockets, nodes eye_0 (left) / eye_1 (right) for the engine's glint;
  * the FIT to our hall: the bird stands HIS way on OUR crown (shift), the legs end on the crown's perch ring - three
    toes a foot wrapped over it, his hooked talons -, a feather that would hang into the dome, the crown, the fan's
    cowl or the tower ends where it meets them (it lies on the roof: tested along its shaft and both its edges; our
    hall is wider and taller than his, so the wings' inner feathers rest on the dome and the outer ones hang
    outside the wall), the tail's feathers (his eight, now real feathers) are turned a little aside from the tower.

Everything is in ORIGINAL SPRITE PIXELS (x east, y north, z up). Nothing is copied from the original game's art.
"""
import math

from mathutils import Vector

import building_common as BC
import ordos_serpent as HS
import atreides_hawk as HK

K = BC.K
Batch, feather, limb = HK.Batch, HK.feather, HK.limb
UP = Vector((0.0, 0.0, 1.0))
# his bird's frame: per unit of s (along the wingspan, + = the bird's left: north-east) and of f (along its line of
# sight); the span rises 0.23 px a px towards the left wing (the bank)
S_AX, F_AX = Vector((0.65, 0.674, 0.23)), Vector((0.755, -0.525, 0.0))
S_HAT, F_HAT = S_AX.normalized(), F_AX.normalized()
ORIGIN = (4.0, 16.0)                 # where his bird's origin stands by his hall's axis (7, 13) - ours is the same axis

WHITE = ("ae_white", "ae_white_b")
BROWN = ("ae_brown", "ae_brown_mid", "ae_brown", "ae_brown_lt", "ae_brown_mid")      # his BRONZES, in his order

# ---- his numbers
# the wings' leading edge: (s, f, z) - a muscular shoulder, an arched wrist, a long outer spar that sweeps back and droops
EDGE = ((0.0, 1.0, 32.4), (5.0, 1.6, 33.9), (12.0, 2.0, 34.9), (19.0, 0.35, 34.4), (27.0, -4.7, 30.8), (36.0, -12.1, 24.5))
# the arm round it: (s, half width along f, half height)
SPAR = ((1.8, 2.5, 2.6), (5.0, 3.65, 3.1), (10.0, 3.25, 2.7), (14.0, 2.75, 2.55), (19.0, 2.4, 2.05), (26.0, 1.75, 1.6), (32.0, 1.18, 1.15), (36.0, 0.48, 0.62))
# the body and the head: (f, z, half width along s, half height)
MANTLE = ((-11.0, 27.0, 1.2, 2.0), (-7.0, 29.0, 4.5, 4.4), (-2.0, 31.0, 6.6, 6.0), (2.0, 32.0, 5.1, 5.2), (5.0, 32.1, 3.9, 4.5), (7.7, 33.2, 2.4, 3.2))
CRANIUM = ((2.8, 34.8, 2.9, 2.8), (4.3, 35.8, 3.5, 3.35), (7.4, 36.1, 3.25, 3.25), (9.5, 35.6, 2.8, 2.65), (11.3, 35.1, 1.55, 1.55))
MANDIBLE = ((7.9, 33.2, 2.0, 1.25), (10.1, 33.3, 1.8, 0.89), (12.6, 33.0, 0.55, 0.42))
BEAK = ((9.6, 35.4, 2.45, 1.5), (11.3, 35.4, 2.1, 1.35), (12.75, 34.85, 1.45, 1.15), (13.55, 33.85, 0.85, 0.98), (13.8, 32.8, 0.50, 0.66), (13.55, 31.9, 0.12, 0.19))
_EF, _EZ = HS.curve([(q[0], q[1]) for q in EDGE]), HS.curve([(q[0], q[2]) for q in EDGE])
_SW, _SH = HS.curve([(q[0], q[1]) for q in SPAR]), HS.curve([(q[0], q[2]) for q in SPAR])
_MZ, _MW, _MH = (HS.curve([(q[0], q[i]) for q in MANTLE]) for i in (1, 2, 3))


class Bird:
    """His bird(s, f, z), standing `shift` (x, y, z) from where it stands on his hall."""

    def __init__(self, shift):
        self.o = Vector((ORIGIN[0] + shift[0], ORIGIN[1] + shift[1], shift[2]))

    def __call__(self, s, f, z):
        return self.o + S_AX * s + F_AX * f + UP * z


def ellipse_loft(batch, mat, B, stations, sides):
    """His elliptical_loft: sections (f, z, half width, half height) round the bird's line of sight."""
    batch.loft(mat, [[B(w * math.cos(2 * math.pi * i / sides), f, z + h * math.sin(2 * math.pi * i / sides)) for i in range(sides)] for (f, z, w, h) in stations])


# ------------------------------------------------------------------------------------------------
# Small soft feathers on a curved surface

S_LEN = S_AX.length
G_FRONT = (F_HAT + UP * 0.35).normalized()         # roughly where the upper side of a wing looks (they hang to the front)
SC_T = (0.0, 0.40, 0.74, 0.92)                     # a scallop's stations along it ...
# ... and how wide it is there (of its widest): round at its tip, its full width from its root - the roots lie under
# the row above, and between narrow roots the game showed what is under them as black holes (a face nothing can
# light: the engine's ambient light x the baked occlusion)
SC_W = (1.0, 1.0, 0.90, 0.55)


def scallop(batch, mat, at, width, lift=0.12, ridge=0.05, roll=0.07, kind=2.0):
    """A small soft feather lying ON a curved surface: at(u, v, h) -> the point u along the feather (0 = its root,
    1 = its tip), v px across it, h px off the surface. Rounded at its tip, a little cambered over its middle, its
    tip `lift` px off the surface (over the next row's roots), one edge `roll` px higher than the other (over its
    neighbour's low edge). An open sheet with shared vertices (smooth); the Batch's ref decides its side."""
    pts, uvs = [], []
    for t, w in zip(SC_T, SC_W):
        h = 0.02 + lift * t * t
        for x in (1.0, 0.0, -1.0):
            pts.append(at(t, x * w * width / 2.0, h + roll * (x + 1.0) / 2.0 + (ridge * width * w if x == 0.0 else 0.0)))
            uvs.append((t, x, kind))
    pts.append(at(1.0, 0.0, 0.02 + lift + roll / 2.0))
    uvs.append((1.0, 0.0, kind))
    faces = []
    for i in range(len(SC_T) - 1):
        a, b = 3 * i, 3 * i + 3
        faces += [(a, a + 1, b + 1, b), (a + 1, a + 2, b + 2, b + 1)]
    e = 3 * (len(SC_T) - 1)
    faces += [(e, e + 1, len(pts) - 1), (e + 1, e + 2, len(pts) - 1)]
    batch.fan(mat, pts, faces, uvs)


def surf_f(rows, s_, z_):
    """The f of the surface a row of feathers spans, at (s, z) - all in the bird's coordinates; rows = [((s, f, z) of
    a root, (s, f, z) of its tip)] from the body outwards. Beyond the row's ends: its end feather's."""
    prev = None
    for (s0, f0, z0), (s1, f1, z1) in rows:
        u = min(1.25, max(0.0, (z0 - z_) / max(1e-6, z0 - z1)))
        sv, fv = s0 + (s1 - s0) * u, f0 + (f1 - f0) * u
        if prev is None:
            if s_ <= sv:
                return fv
        elif (prev[0] - s_) * (sv - s_) <= 0.0:
            w = (s_ - prev[0]) / (sv - prev[0]) if abs(sv - prev[0]) > 1e-9 else 0.0
            return prev[1] + (fv - prev[1]) * w
        prev = (sv, fv)
    return prev[1]


# ------------------------------------------------------------------------------------------------
# A wing

N_FLIGHT, N_COVERT = 17, 21


def wing(out, B, side, floor=None, broken=()):
    """One wing. side +1 = the left (far, north-east) one. floor(x, y) -> the height of what stands under a point:
    a feather that would hang into it ends where it meets it (row: the fit). broken = {index of a long feather: how
    much of it is left (0 = gone)} - the damaged model. -> (the tip's point, how many feathers were shortened)"""
    tag = "L" if side > 0 else "R"
    fl, cb, wh, sm, ar = (Batch(f"eagle_wing{tag}_{n}") for n in ("flight", "covert", "white", "small", "arm"))
    short = [0]

    def P(s, f, z):
        return B(side * s, f, z)

    def clear(R, d, n, length, width, bulge=0.0, margin=0.3):
        """How much of a feather from R along d (`length` long, `width` wide, in the surface that looks along n,
        curved out of it by up to `bulge`) is clear of what stands under it: the part of its length up to where its
        shaft or one of its edges first comes within `margin` of the floor."""
        if floor is None:
            return 1.0
        l = n.cross(d)
        nb = n * bulge
        steps = max(4, int(length / 0.5))
        for k in range(1, steps + 1):
            u = k / steps
            c = R + d * (length * u)
            w = 0.55 * width * min(1.0, u / 0.1)           # (its full width from near its root: a shortened feather's vane starts sooner)
            for q in (c, c + l * w, c - l * w, c + l * (w * 0.5), c - l * (w * 0.5)):
                if q.z < floor(q.x, q.y) + margin or (bulge and q.z + nb.z < floor(q.x + nb.x, q.y + nb.y) + margin):
                    return (k - 1) / steps
        return 1.0

    def row(batch, rows, mat, width, lift=0.0, roll=9.0, asym=0.14, droop=0.08, bow=0.02, parts=None, per=None, **kw):
        """A row of feathers hanging from the arm: rows = [((s, f, z) root, (s, f, z) tip)] from the body outwards.
        Every feather lies in the wing's own surface there - what it spans with its neighbours -, so none stands
        across the row like the slat of a blind (the outer wing sweeps back: its surface turns with it); its inner
        edge under its inner neighbour, its inner vane the wider; a little curved - it bulges to the front and comes
        back in at its tip, and bends towards the body.
        The fit to the hall: a feather that would hang into the roof, the crown, the cowl or the tower ends where it
        meets them - it lies on the roof (all of them keep his direction: one raised to clear the eaves would stand
        out of its row)."""
        RT = [(P(*r), P(*t)) for r, t in rows]
        m = len(RT)
        for i, (R, T) in enumerate(RT):
            part = parts.get(i, 1.0) if parts else 1.0
            a, b = RT[max(i - 1, 0)], RT[min(i + 1, m - 1)]
            along = (b[0] - a[0]) + (b[1] - a[1])            # the row's way here: outwards
            d = (T - R).normalized()
            n = along.cross(d)
            n = n - d * n.dot(d)
            if n.length < 1e-6:
                n = G_FRONT - d * G_FRONT.dot(d)
            n.normalize()
            if n.dot(G_FRONT) < 0.0:
                n = -n
            R2 = R + n * lift
            L = (T - R).length
            wd = width(i) if callable(width) else width
            c = clear(R2, d, n, L, wd, 0.25 * droop * L)
            short[0] += c < 1.0
            keep = min(part, c)
            if keep <= 0.0 or keep * L < 2.0:              # (broken off at its root, or nothing of it clear of the roof)
                continue
            L2 = L * keep
            d2 = d * L2 + n * (droop * L2)                 # (aimed a little out, so that the curved feather ends at its tip)
            prox = n.cross(d2.normalized()).dot(along) < 0.0       # its left looks to the body
            k = dict(kw)
            if per:
                k.update(per(i, part))
            feather(batch, mat(i), R2, d2, n, d2.length, wd, roll=-roll if prox else roll, asym=asym if prox else -asym, droop=droop,
                    bow=bow if prox else -bow, **k)
    # ---- the long flight feathers, brown: rooted along the arm where his planks were, ending where they ended
    flight = []
    for i in range(N_FLIGHT):
        t = i / (N_FLIGHT - 1)
        rs, ts_ = 2.2 + 24.0 * t, 10.4 + 25.25 * t
        f, z = _EF(rs), _EZ(rs)
        flight.append(((rs, f + 0.3, z - 0.3), (ts_, f + 8.8 - 8.0 * t, 9.6 + 10.7 * t + (0.7 if i % 2 else 0.0))))
    row(fl, flight, lambda i: BROWN[i % 5], 3.6, roll=9.0, asym=0.2, droop=0.085, bow=0.025, parts=dict(broken), kind=1.0,
        per=lambda i, part: dict(slim=0.8 if i >= 11 and part >= 1.0 else 1.0, slim_from=0.56, tip=0.2 if part >= 1.0 else 0.05))
    # ---- his second row: shorter brown feathers over their roots - lying on them (his stood 2 - 3 px off)
    CV = dict(ts=HK.TS_COVERT, kind=2.0, camber=0.07, sharp=0.45, tip=0.34, thick=0.2, ridge=0.1)
    covert = []
    for i in range(N_COVERT):
        t = i / (N_COVERT - 1)
        rs = 2.4 + 30.0 * t
        f, z = _EF(rs), _EZ(rs)
        s1, z1 = rs + 2.2 + 2.0 * t, z - 7.5 - 2.0 * math.sin(t * math.pi) - (0.5 if i % 2 else 0.0)
        covert.append(((rs, f + 1.45, z - 0.2), (s1, min(f + 4.6, surf_f(flight, s1, z1) + 0.85), z1)))
    row(cb, covert, lambda i: BROWN[(i + 2) % 5], 3.1, roll=8.0, asym=0.12, droop=0.07, bow=0.02, **CV)

    # ---- the white: the arm ...
    def on_arm(s, phi, lift=0.0):
        """On the arm's surface: phi round its section (0 = its front, 90 = on top, 180 = behind)."""
        a = math.radians(phi)
        return P(s, _EF(s) + (_SW(s) + lift) * math.cos(a), _EZ(s) + (_SH(s) + lift) * math.sin(a))
    stations = (1.8, 3.4, 5.0, 7.5, 10.0, 12.0, 14.0, 16.5, 19.0, 22.5, 26.0, 29.0, 32.0, 34.2, 36.0)
    ar.loft("ae_white", [[on_arm(s, 360.0 * i / 16) for i in range(16)] for s in stations])
    # ... a row of white coverts hanging from its front over the brown coverts' roots (his "nacre" scallops; they
    # follow the arm: narrower and shorter where it thins out) ...
    white, widths = [], []
    st = 2.6
    a8 = math.radians(8.0)
    while st < 34.2:
        h = _SH(st)
        w = max(1.3, min(3.1, 1.15 * h + 0.45))
        s1, z1 = st + 0.42 * (0.95 * h + 1.9), _EZ(st) - 0.95 * h - 1.9
        white.append(((st, _EF(st) + (_SW(st) - 0.1) * math.cos(a8), _EZ(st) + h * math.sin(a8)), (s1, surf_f(covert, s1, z1) + 0.6, z1)))
        widths.append(w)
        st += 0.56 * w / S_LEN
    row(wh, white, lambda j: WHITE[j % 2], lambda j: widths[j], roll=7.0, asym=0.1, droop=0.06, bow=0.0, **dict(CV, sharp=0.15, tip=0.42))
    # ... and rows of small soft feathers over it, from behind over its top to its front (the last row's tips over
    # the white coverts' roots); the spar's very end stays bare
    # (a fifth row lies under the white coverts' quills: without it the arm showed between them, black in the game)
    for r_, (p0, p1) in enumerate(((205.0, 143.0), (153.0, 91.0), (101.0, 39.0), (49.0, -13.0), (-3.0, -55.0))):
        j, s = 0, 2.2
        while s < 33.6:
            rad = (_SW(s) + _SH(s)) / 2.0
            w = max(1.15, 0.9 * rad * math.radians(p0 - p1))
            if j == 0 and r_ % 2:
                s += 0.36 * w / S_LEN
            under = r_ == 4                                # (flat on the arm: the white coverts hang close over it)
            scallop(sm, WHITE[(r_ + j) % 2], lambda u, v, h, s=s: on_arm(s + 0.3 * u + v / S_LEN, p0 + (p1 - p0) * u, h), w,
                    lift=0.03 if under else 0.09 + 0.02 * rad, ridge=0.012 if under else 0.05, roll=0.03 if under else 0.07, kind=2.0)
            s += 0.72 * w / S_LEN
            j += 1
    fl.objects(out)
    cb.objects(out)
    wh.objects(out)
    ar.objects(out)
    spine = [P(s, _EF(s), _EZ(s)) for s in [0.4 * q for q in range(4, 91)]]
    sm.objects(out, ref=lambda c: c - min(spine, key=lambda q: (q - c).length_squared))
    return P(36.0, _EF(36.0), _EZ(36.0)), short[0]


# ------------------------------------------------------------------------------------------------
# The body, the tail, the head


def body(out, B):
    b = Batch("eagle_body")
    ellipse_loft(b, "ae_shade", B, MANTLE, 24)
    b.objects(out)
    # soft plumage: rows of small white feathers over the back and the flanks, lying on the mantle (its under side
    # is never seen)
    pl = Batch("eagle_plumage")

    def on_body(f, a, h):
        """On the mantle: f along the bird, a round it (0 = its left flank, 90 deg = its back), h off it."""
        f = max(-10.9, min(7.6, f))
        z, w, hh = _MZ(f), _MW(f), _MH(f)
        n = (S_HAT * (math.cos(a) / max(0.4, w)) + UP * (math.sin(a) / max(0.4, hh))).normalized()
        return B(w * math.cos(a), f, z + hh * math.sin(a)) + n * h
    r_, f = 0, 6.4
    while f > -9.0:
        rad = math.sqrt((_MW(f) ** 2 + _MH(f) ** 2) / 2.0)
        w = min(3.0, max(1.6, 0.62 * rad))
        m = max(5, int(round(math.radians(250.0) * rad / (0.74 * w))))
        for i in range(m):
            a0 = math.radians(-35.0 + 250.0 * (i + 0.5 * (r_ % 2)) / m)
            scallop(pl, WHITE[(r_ + i) % 2], lambda u, v, h, f=f, a0=a0, rad=rad: on_body(f - 3.3 * u, a0 + v / max(1.0, rad), h), w, lift=0.16, ridge=0.045,
                    roll=0.08, kind=4.0)
        f -= 1.95
        r_ += 1
    o = B(0.0, 0.0, 0.0)

    def away(c):                                           # out of the mantle's middle line
        f = max(-11.0, min(7.7, (c - o).dot(F_HAT) / F_AX.length))
        return c - (o + F_AX * f + UP * _MZ(f))
    pl.objects(out, ref=away)


def tail(out, B, turn=1.3, broken=()):
    """His eight tail plates as real feathers: from under the mantle's end back and down, bronze, turned `turn` units
    of s aside at their ends (clear of the tower)."""
    b = Batch("eagle_tail")
    for side in (-1, 1):
        for i in (3, 2, 1, 0):
            if (side, i) in broken:
                continue
            s = side * (0.55 + i * 1.03)
            R, T = B(0.7 * s, -4.0, 30.5 - 0.12 * i), B(1.45 * s - turn, -13.8 + abs(s) * 0.55, 26.7 - 0.2 * i)
            d = T - R
            n = (UP - d.normalized() * d.normalized().z).normalized()
            prox = n.cross(d.normalized()).dot(-S_HAT * side) > 0.0
            feather(b, "ae_brown_lt" if i % 2 else "ae_brown_mid", R + n * (0.14 * (3 - i)), d, n, d.length, 2.6, roll=-7.0 if prox else 7.0, asym=0.1 if prox else -0.1,
                    droop=0.04, tip=0.18, kind=3.0)
    b.objects(out)


def head(out, eyes, B, E):
    """His head: the white cranium, the hooked beak over the lower mandible, the brows, the cheek lamellae, the neck's
    scales - and the eyes: a cut stone in each of his sockets (nodes eye_0 left, eye_1 right)."""
    b = Batch("eagle_head")
    ellipse_loft(b, "ae_white", B, CRANIUM, 20)
    ellipse_loft(b, "ae_brown_mid", B, MANDIBLE, 18)
    ellipse_loft(b, "ae_beak", B, BEAK, 18)
    for side in (-1, 1):
        limb(b, "ae_beak", [B(side * s, f, z) for s, f, z in ((2.5, 5.4, 37.5), (3.16, 7.1, 37.26), (3.16, 8.8, 36.78), (2.18, 10.4, 36.5))], (0.4, 0.64, 0.46, 0.12), sides=10)
        for i in range(5):
            limb(b, "ae_shade", [B(side * s, f, z) for s, f, z in ((2.9, 7.5 - i * 0.36, 35.5 - i * 0.7), (3.65, 5.6 - i * 0.65, 34.9 - i * 0.65),
                                                                  (4.15, 2.7 - i * 0.8, 33.5 - i * 0.8))], (0.34, 0.66, 0.12), sides=10)
            s = (1.0 + i * 0.82) * side
            limb(b, "ae_white", [B(s * 0.7, 6.0, 34.0), B(s, 4.5, 32.5), B(s * 1.12, 3.2, 31.0 - i * 0.22)], (0.48, 0.78, 0.13), sides=10)
    b.objects(out)
    er, eh = E["eye"]
    for i, side in enumerate((1, -1)):                     # 0 = the left eye
        c = B(side * 2.85, 8.0, 36.05)
        out.append(K.ball(f"eagle_socket{i}", tuple(c), 0.94, "ae_socket", 14))
        ax = (B(side * 3.76, 8.36, 36.18) - c).normalized()
        up = (UP - ax * ax.z).normalized()
        gem = HS.cut_gem(f"eye{i}", (0.0, 0.0, 0.0), ax, er, er, eh, E["eye_mats"], hint=up, tiers=((0.82, 0.55), (0.5, 1.0)), girdle=0.1)
        gem.append(HS.revolve(f"eye{i}_pupil", (0.0, 0.0, 0.0), ax, [(0.0, eh + 0.01), (er * 0.4, eh + 0.01), (er * 0.4, eh + 0.05), (0.0, eh + 0.07)], "ab_pupil", 10, hint=up))
        gem.append(HS.ballast(f"eye{i}_ballast", -ax * 0.5, ax, 9, 0.35, "ae_socket"))      # (inside the socket: keeps the stone whole in the simplified model)
        eyes.append((gem, f"eye_{i}", tuple(c + ax * 0.72), None))


# ------------------------------------------------------------------------------------------------
# The legs: his, ending on our crown's perch ring


def legs(out, B, G):
    """His thick bronze shanks from under the mantle forward and down to the ring; on it three toes a foot wrapped over
    the tube, each ending in one of his hooked talons. G: ring = (x, y) of its axis, ring_r, ring_z (the tube's
    middle), tube (its radius), feet = the ring's azimuths of the two feet (deg: left, right)."""
    cx, cy = G["ring"]
    rho = G["tube"]
    b, tl = Batch("eagle_legs"), Batch("eagle_talons")

    def ring_pt(th_deg, alpha_deg, rr):
        """Round the ring: th = its azimuth, alpha = round its tube (0 = outwards, 90 = on top), rr from the tube's middle."""
        a, al = math.radians(th_deg), math.radians(alpha_deg)
        er = Vector((math.cos(a), math.sin(a), 0.0))
        return Vector((cx, cy, G["ring_z"])) + er * G["ring_r"] + (er * math.cos(al) + UP * math.sin(al)) * rr
    for side, az in zip((1, -1), G["feet"]):
        hip = B(side * 3.2, 2.1, 32.6)
        ankle = ring_pt(az, 102.0, rho + 1.0)
        pts = [hip, hip.lerp(ankle, 0.42) + UP * 0.55, hip.lerp(ankle, 0.84) + UP * 0.3, ankle]
        limb(b, "ae_brown", pts, (1.6, 1.25, 1.0, 1.02), sides=14)          # his tarsus
        t = (pts[3] - pts[2]).normalized()
        for k in range(3):                                 # his three scales on it
            c = pts[2].lerp(pts[3], 0.1 + 0.3 * k)
            limb(b, "ae_brown_lt", [c - t * 0.2, c + t * 0.2], (1.1 - 0.02 * k, 0.98 - 0.02 * k), sides=14)
        for j in (-1, 0, 1):                               # the toes: his three, spread, each over the tube and down its outer side
            th1 = az + j * 20.0
            joints = (102.0, 66.0, 32.0, 2.0) if j == 0 else (102.0, 68.0, 36.0, 8.0)
            tp, tr = [], []
            for q, al in enumerate(joints):
                g = (q / 3.0) ** 0.8
                tp.append(ring_pt(az + (th1 - az) * g, al, rho + 0.6 * (1.0 if q else 1.5)))
                tr.append((0.59, 0.66, 0.56, 0.48)[q])
                if q < 3:
                    g2 = ((q + 0.5) / 3.0) ** 0.8
                    tp.append(ring_pt(az + (th1 - az) * g2, (al + joints[q + 1]) / 2.0, rho + 0.6 * (1.0 if q else 1.25) + 0.05))
                    tr.append((0.5, 0.5, 0.42)[q])
            limb(b, "ae_brown_lt", tp, tr, sides=8, hint=UP)
            cp, cr = [], []
            for q in range(7):                             # his talon: a hook that leaves the last joint and comes back to the ring
                f = q / 6.0
                cp.append(ring_pt(th1, joints[-1] - 6.0 - 88.0 * f ** 0.9, rho + 0.55 * (1.0 - f) + 0.9 * math.sin(math.pi * f ** 0.75) + 0.06))
                cr.append(0.45 * (1.0 - f) ** 0.85 + 0.035)
            limb(tl, "ae_beak", cp, cr, sides=6, hint=UP)
    b.objects(out)
    tl.objects(out)


# ------------------------------------------------------------------------------------------------


def eagle(main, moving, anchors, E, floor=None, damaged=None, log=None):
    """The whole bird. E: shift = (x, y, z) from where it stands on his hall, eye = (radius, height) of the stones,
    eye_mats, legs = the perch ring (legs' G), tail_turn. damaged = dict(wing_L / wing_R: {feather: part left},
    tail: [(side, index)]) - the damaged model."""
    dmg = damaged or {}
    B = Bird(E["shift"])
    own = []
    tips = {}
    for side in (1, -1):
        tips[side] = wing(own, B, side, floor, dmg.get("wing_L" if side > 0 else "wing_R", ()))
    body(own, B)
    tail(own, B, E.get("tail_turn", 1.3), dmg.get("tail", ()))
    eyes = []
    head(own, eyes, B, E)
    legs(own, B, E["legs"])
    main.extend(own)
    moving.extend(eyes)
    if log:
        beak = B(0.0, BEAK[-1][0], BEAK[-1][1])
        log("eagle: his origin at ({:.1f}, {:.1f}, +{:.1f}); wing tips left ({:.1f}, {:.1f}, {:.1f}) right ({:.1f}, {:.1f}, {:.1f}); the beak's tip ({:.1f}, {:.1f}, {:.1f}); "
            "{} + {} feathers shortened to lie on the hall; {} triangles".format(*B.o, *tips[1][0], *tips[-1][0], *beak, tips[1][1], tips[-1][1],
                                                                             BC.V2.tri_count(own) + sum(BC.V2.tri_count(e[0]) for e in eyes)))
    return B
