"""The hawk of the Reimagined Atreides barracks v3 (tools/models/reimagined_barracks_atreides_v3.py): a bronze hawk
with spread wings, perched on the hall's crown.

  Batch                  many small parts in one mesh per material (a wing's feathers are a handful of objects, not a
                         hundred); every face corner carries "feather_uv" = (along the feather 0..1, across it -1..1,
                         the feather's kind: 1 flight feather, 2 covert, 3 tail feather, 4 body feather; 0 = anything
                         that is no feather) - the house's surface pass draws shaft, barbs, darker roots, worn tips and
                         the hawk's bars with it;
  feather                one feather: a quill, a vane that widens, runs and rounds off into its tip (the outer
                         primaries narrow into "fingers"), cambered across with the shaft as a ridge, curved along its
                         length, a few tenths of a px thick - a closed solid;
  kite                   a small body feather: a pointed scale standing a little off the surface it lies on;
  wing                   a wing on its own surface (WingFrame: span, chord, normal; swept, drooped, hung about its span,
                         bent along it): the arm along the leading edge, eight primaries fanned round the hand (the
                         outer five slotted), seven secondaries (and three tertials on a level wing) behind the arm,
                         and over their roots the rows of coverts - greater, median, lesser, marginal, the primary
                         coverts, the alula - on the upper side AND as the lining on the under side (a mantling wing
                         shows its lining to the front). Every feather is rolled a little about its own shaft, its
                         inner edge under its neighbour (shingled: no gaps), every row lies on the row behind it; a
                         feather that would hang into the hall under the wing is shortened to lie on it;
  tail                   seven tail feathers in a fan, the middle one on top;
  torso / neck           lofted, clad in rows of body feathers (the back dark, the breast pale with darker bars);
  Head / head            a sculpted hawk's head: a flat crown over sharp brow ridges, the eyes sunk under them (cut
                         stones, nodes eye_0 left / eye_1 right), a short hooked beak with a cere and nostrils, a
                         lower mandible, a dark malar stripe down each cheek, hackles down the nape;
  legs                   feathered thighs, scaled shanks, four toes each of three joints wrapped round the crown's
                         perch ring, curved talons.

The bird is built in its own coordinates (x forward, y to its left, z up, px; origin = the middle of the torso) and
put on the hall by one matrix (pose); the head has a matrix of its own (it looks where the house wants), neck and
legs are built in the footprint's px between the two. Nothing is copied from the original art.
"""
import math

import bmesh
from mathutils import Matrix, Vector

import building_common as BC
import ordos_serpent as HS

new_obj, rings_solid, beam = BC.new_obj, BC.rings_solid, BC.beam
curve, catmull, revolve = HS.curve, HS.catmull, HS.revolve

# the bronzes a feather may be (the house's palette: reimagined_barracks_atreides_v3.COL)
FLIGHT = ("ab_feather_a", "ab_feather_b", "ab_feather_a", "ab_feather_c")
COVERT = ("ab_covert_a", "ab_covert_b", "ab_covert_a", "ab_feather_c")
LESSER = ("ab_gilt_a", "ab_gilt_b")     # the smallest coverts along the wings' leading edges: brass, rubbed bright by the wind
UP = Vector((0.0, 0.0, 1.0))


# ------------------------------------------------------------------------------------------------
# Meshes of many parts


class Batch:
    """Parts gathered per material; objects() makes one object of each. ref(centre) -> the way a face there should
    look: for parts that are open sheets (kites) - their side is not decided by a volume."""

    def __init__(self, name):
        self.name, self.bms = name, {}

    def _bm(self, mat):
        e = self.bms.get(mat)
        if e is None:
            bm = bmesh.new()
            e = self.bms[mat] = (bm, bm.loops.layers.float_vector.new("feather_uv"))
        return e

    def loft(self, mat, rings, uvs=None, cap=True):
        """A closed solid through the rings (same vertex count each); uvs = per ring, per vertex (t, x, kind)."""
        bm, lay = self._bm(mat)
        vs = [[bm.verts.new(tuple(p)) for p in ring] for ring in rings]
        n = len(rings[0])
        for i in range(len(vs) - 1):
            a, b = vs[i], vs[i + 1]
            for k in range(n):
                j = (k + 1) % n
                f = bm.faces.new((a[k], a[j], b[j], b[k]))
                if uvs is not None:
                    for lp, uv in zip(f.loops, (uvs[i][k], uvs[i][j], uvs[i + 1][j], uvs[i + 1][k])):
                        lp[lay] = uv
        if cap:
            for ring, uvr in ((vs[0][::-1], uvs[0][::-1] if uvs else None), (vs[-1], uvs[-1] if uvs else None)):
                f = bm.faces.new(ring)
                if uvr is not None:
                    for lp, uv in zip(f.loops, uvr):
                        lp[lay] = uv

    def face(self, mat, pts, uv=None):
        bm, lay = self._bm(mat)
        f = bm.faces.new([bm.verts.new(tuple(p)) for p in pts])
        if uv is not None:
            for lp, q in zip(f.loops, uv):
                lp[lay] = q

    def fan(self, mat, pts, faces, uvs):
        """Faces [(i, j, k)] over the points pts, their vertices shared (the part is smooth across its folds)."""
        bm, lay = self._bm(mat)
        vs = [bm.verts.new(tuple(p)) for p in pts]
        for idx in faces:
            f = bm.faces.new([vs[i] for i in idx])
            for lp, i in zip(f.loops, idx):
                lp[lay] = uvs[i]

    def objects(self, out=None, ref=None):
        res = []
        for mat, (bm, _) in self.bms.items():
            o = new_obj(f"{self.name}_{mat}", bm, mat)
            if ref is not None:
                for p in o.data.polygons:
                    if Vector(p.normal).dot(ref(Vector(p.center))) < 0:
                        p.flip()
            res.append(o)
        self.bms = {}
        if out is not None:
            out.extend(res)
        return res


def limb(batch, mat, pts, radii, sides=8, squash=None, hint=None):
    """A round member through the points (a toe, a talon, the neck): radii per point; squash = per point (across,
    upright) factors; the frame is carried along without twisting from `hint` (the section's upright)."""
    pts = [Vector(p) for p in pts]
    n = len(pts)
    tang = [(pts[min(i + 1, n - 1)] - pts[max(i - 1, 0)]).normalized() for i in range(n)]
    up = Vector(hint) if hint is not None else (UP if abs(tang[0].z) < 0.9 else Vector((1.0, 0.0, 0.0)))
    rings = []
    for i in range(n):
        up = up - tang[i] * up.dot(tang[i])
        if up.length < 1e-6:
            up = tang[i].orthogonal()
        up.normalize()
        side = tang[i].cross(up)
        sq = squash[i] if squash else (1.0, 1.0)
        rings.append([pts[i] + (side * (math.cos(2 * math.pi * k / sides) * sq[0]) + up * (math.sin(2 * math.pi * k / sides) * sq[1])) * radii[i]
                      for k in range(sides)])
    batch.loft(mat, rings)


# ------------------------------------------------------------------------------------------------
# Feathers

TS_FLIGHT = (0.0, 0.07, 0.18, 0.34, 0.52, 0.70, 0.84, 0.93, 0.985)
TS_COVERT = (0.0, 0.16, 0.42, 0.70, 0.90, 0.985)


def vane(t, tip=0.26, quill=0.08, base=0.30, slim=1.0, slim_from=0.48, sharp=0.0):
    """How wide a feather is at t along it (of its widest): a bare quill, the vane widening out of it, a rounded tip
    (sharp 0) or a pointed one (1). slim < 1: the outer part narrows to that (a slotted primary: a "finger")."""
    if t < quill:
        w = 0.20 + 0.10 * t / quill
    elif t < base:
        u = (t - quill) / (base - quill)
        w = 0.30 + 0.70 * u * u * (3.0 - 2.0 * u)
    else:
        w = 1.0
    if slim < 1.0 and t > slim_from:
        u = min(1.0, (t - slim_from) / 0.16)
        w *= 1.0 + (slim - 1.0) * u * u * (3.0 - 2.0 * u)
    t1 = 1.0 - tip
    if t > t1:
        w *= max(0.0, 1.0 - ((t - t1) / tip) ** (2.2 - 0.9 * sharp)) ** (0.5 + 0.3 * sharp)
    return w


def feather(batch, mat, root, d, n, length, width, roll=0.0, droop=0.07, bow=0.0, asym=0.0, tip=0.26, slim=1.0, slim_from=0.48,
            camber=0.10, ridge=0.16, thick=0.26, kind=1.0, ts=TS_FLIGHT, tipup=0.0, sharp=0.0):
    """One feather from `root` along d, lying in the surface whose outward side is n. Seen from the root with n up,
    +l is its left: roll (deg) lifts the left edge, asym > 0 makes the left vane the wider, bow > 0 curves the shaft
    to the left; droop bends it down along its length (x length at the tip), tipup lifts the very tip again."""
    d = Vector(d).normalized()
    n = Vector(n)
    n = (n - d * n.dot(d)).normalized()
    l = n.cross(d)
    if roll:
        a = math.radians(roll)
        l, n = l * math.cos(a) + n * math.sin(a), n * math.cos(a) - l * math.sin(a)
    wl, wr = width * (0.5 + asym / 2.0), width * (0.5 - asym / 2.0)
    rings, uvs = [], []
    for t in ts:
        s = vane(t, tip, slim=slim, slim_from=slim_from, sharp=sharp)
        c = Vector(root) + d * (length * t) - n * (droop * length * t * t) + l * (bow * length * t * t) + n * (tipup * length * t ** 4)
        cm = camber * width * s
        th = thick * (1.0 - 0.72 * t)
        rd = ridge * (1.0 - 0.55 * t) * min(1.0, s * 1.6)
        rings.append([c + l * (wl * s), c + l * (wl * s * 0.5) + n * (cm * 0.8), c + n * (cm + rd), c - l * (wr * s * 0.5) + n * (cm * 0.8),
                      c - l * (wr * s), c - n * th])
        uvs.append([(t, 1.0, kind), (t, 0.5, kind), (t, 0.0, kind), (t, -0.5, kind), (t, -1.0, kind), (t, 0.0, kind)])
    batch.loft(mat, rings, uvs)


def kite(batch, mat, root, tip, n, width, lift=0.1, kind=4.0, ridge=0.07, at=0.36):
    """A small body feather: a pointed leaf from root to tip on the surface that looks along n, cambered over its
    shaft, its tip `lift` px off the surface. An open sheet of four triangles with shared vertices (smooth)."""
    root, tip, n = Vector(root), Vector(tip), Vector(n).normalized()
    d = tip - root
    ln = d.length
    d = d / ln
    side = n.cross(d)
    r = root + n * 0.02
    t = tip + n * lift
    a = root + d * (at * ln) + side * (width / 2.0) + n * (lift * at * 0.5)
    b = root + d * (at * ln) - side * (width / 2.0) + n * (lift * at * 0.5)
    m = root + d * (at * ln) + n * (lift * at * 0.5 + ridge * width)       # (on the shaft: the leaf is cambered, not flat)
    batch.fan(mat, (r, a, m, b, t), ((0, 2, 1), (0, 3, 2), (1, 2, 4), (2, 3, 4)),
              ((0.0, 0.0, kind), (at, 1.0, kind), (at, 0.0, kind), (at, -1.0, kind), (1.0, 0.0, kind)))


# ------------------------------------------------------------------------------------------------
# A wing


def _pick(W, key, side, default=0.0):
    v = W.get(key, default)
    return v[0 if side > 0 else 1] if isinstance(v, (tuple, list)) else v


class WingFrame:
    """A wing's own surface. s along the span from the shoulder, k from the arm to the trailing edge, h off the
    surface (to the wing's upper side).
    The span leaves the shoulder sideways, swept back by `sweep` and lowered by `droop` (deg); `hang` turns the wing
    about its span: 0 = spread level (the feathers trail back), 90 = the feathers hang straight down from the arm,
    more = they hang forward of it (a mantle: the upper side looks back, the lining forward). Two parabolas along
    the span bend it: `bow` px at the tip towards the upper side (on a hanging wing: the tip swept further back),
    `sag` px at the tip towards the trailing edge (on a hanging wing: the tip lower). Each of the five may be a pair
    (left wing, right wing)."""

    def __init__(self, side, W):
        sweep, droop, hang = (math.radians(_pick(W, key, side)) for key in ("sweep", "droop", "hang"))
        self.side = side
        self.o = Vector((W["shoulder"][0], side * W["shoulder"][1], W["shoulder"][2]))
        a = Vector((-math.sin(sweep) * math.cos(droop), side * math.cos(sweep) * math.cos(droop), -math.sin(droop)))
        c0 = Vector((-math.cos(sweep), -side * math.sin(sweep), 0.0))      # back, level: square to the span
        n0 = a.cross(c0) * side
        self.a = a
        self.c = c0 * math.cos(hang) - n0 * math.sin(hang)
        self.n = n0 * math.cos(hang) + c0 * math.sin(hang)
        self.L, self.k = W["L"], W["L"] / 27.0                 # (the planform below is drawn for L = 27)
        self.bow, self.sag = _pick(W, "bow", side), _pick(W, "sag", side)

    def P(self, s, k, h=0.0):
        s, k = s * self.k, k * self.k
        x2 = (max(0.0, s) / self.L) ** 2
        return self.o + self.a * s + self.c * (k + self.sag * x2) + self.n * (h * self.k ** 0.5 + self.bow * x2)

    def N(self, s):
        """The wing's upper normal at s: the frame's, turned with the bow."""
        s = max(0.0, s * self.k)
        return (self.n - self.a * (2.0 * self.bow * s / (self.L * self.L))).normalized()


PRIMARY_RHO = (12.0, 12.9, 13.7, 14.4, 14.9, 15.2, 15.1, 14.4)
TS_UNDER = (0.0, 0.2, 0.52, 0.82, 0.985)
# the arm's section along the span: (s, its middle k, h, half chord, half height) - bone and muscle under the smallest
# feathers, from inside the body to the hand's tip
ARM = ((-0.9, 0.2, 0.2, 1.55, 1.38), (3.0, -0.45, 0.2, 1.36, 1.32), (7.0, -1.05, 0.2, 1.16, 1.2), (11.0, -1.55, 0.18, 0.98, 1.04),
       (13.0, -0.95, 0.16, 0.76, 0.8), (14.8, 0.1, 0.14, 0.46, 0.5), (15.7, 0.7, 0.12, 0.18, 0.2))


def wing(out, side, W, broken=(), M=None, floor=None):
    """One wing in the bird's coordinates. side +1 = the left one. broken = flight feathers left out or cut short
    (the damaged model): {("p" | "s", index): how much of its length is left (0 = gone)}. M, floor: the bird's
    matrix and the height of what stands under a point (x, y) of the footprint - a feather that would hang into it
    is as much shorter as it takes (a mantling wing lies on the roof under it)."""
    F = WingFrame(side, W)
    tag = "L" if side > 0 else "R"
    broken = dict(broken)
    deep = W.get("deep", 1.0)                              # how much longer than a soaring wing's the inner flight feathers are
    hanging = _pick(W, "hang", side) > 45.0
    fl, cv, sm, ar = Batch(f"hawk_wing{tag}_flight"), Batch(f"hawk_wing{tag}_covert"), Batch(f"hawk_wing{tag}_small"), Batch(f"hawk_wing{tag}_arm")
    short = [0]

    def fit(root, end, lift=0.0, margin=0.6):
        """How much of a feather from root to end (planform) is left when it must not hang into the hall."""
        if floor is None or M is None:
            return 1.0
        w0, w1 = M @ F.P(root[0], root[1], lift), M @ F.P(end[0], end[1], lift)
        f = 1.0
        while f > 0.32:
            if all(q.z >= floor(q.x, q.y) + margin for q in (w0.lerp(w1, f * u) for u in (0.45, 0.65, 0.82, 1.0))):
                break
            f -= 0.04
        if f < 0.999:
            short[0] += 1
        return f

    def upper(batch, mat, root, end, width, lift=0.0, roll=9.0, asym=0.2, bow=0.0, part=1.0, **kw):
        """A feather on the wing's upper side. (On the left wing +l is the side of the feather's inner neighbour, on
        the right wing the outer one's: the inner edge lies low, under that neighbour; the inner vane is the wider;
        the shaft curves back.)"""
        f = min(part, fit(root, end, lift))
        end = (root[0] + (end[0] - root[0]) * f, root[1] + (end[1] - root[1]) * f)
        r0, r1 = F.P(root[0], root[1], lift), F.P(end[0], end[1], lift)
        d = r1 - r0
        feather(batch, mat, r0, d, F.N((root[0] + end[0]) / 2.0), d.length, width * F.k, roll=-F.side * roll, asym=F.side * asym, bow=F.side * bow, **kw)

    def under(batch, mat, root, end, width, lift, roll=8.0, asym=0.1, **kw):
        """A covert of the wing's lining: on the under side, over the flight feathers' roots."""
        f = fit(root, end, -lift)
        end = (root[0] + (end[0] - root[0]) * f, root[1] + (end[1] - root[1]) * f)
        r0, r1 = F.P(root[0], root[1], -lift), F.P(end[0], end[1], -lift)
        d = r1 - r0
        feather(batch, mat, r0, d, -F.N((root[0] + end[0]) / 2.0), d.length, width * F.k, roll=-F.side * roll, asym=-F.side * asym, **kw)
    # ---- the primaries: fanned round the hand, the outer five narrowed into fingers with slots between them
    for i in range(8):
        part = broken.get(("p", i), 1.0)
        if part <= 0.0:
            continue
        phi = math.radians(84.0 - 11.2 * i)
        rho = PRIMARY_RHO[i] * (1.0 + (deep - 1.0) * max(0.0, 1.0 - i / 5.0))
        root = (11.2 + 0.47 * i, 0.9 - 0.06 * i)
        tip = (12.2 + rho * math.cos(phi), 0.6 + rho * math.sin(phi))
        finger = i >= 3
        whole = part >= 1.0
        upper(fl, FLIGHT[(2 * i + 1) % 4], root, tip, 3.0 if not finger else 2.85, roll=10.0, asym=0.22 + 0.03 * i, part=part,
              slim=0.60 if finger and whole else 1.0, slim_from=0.44, droop=0.075, tipup=0.02 if finger else 0.0, bow=0.035, tip=0.22 if whole else 0.05, kind=1.0)
    # ---- the secondaries behind the forearm, the tertials against the body (a hanging wing has none: they would
    # hang through the bird's own flank)
    for j in range(7):
        part = broken.get(("s", j), 1.0)
        if part <= 0.0:
            continue
        root = (10.6 - 1.45 * j, 1.0 + 0.25 * j)
        tip = (root[0] + 1.4 - 0.37 * j, 12.3 * deep - 0.12 * j + (0.25 if j % 2 else 0.0))
        upper(fl, FLIGHT[(2 * j) % 4], root, tip, 3.2, roll=9.0, asym=0.16, droop=0.09, part=part, tip=0.22 if part >= 1.0 else 0.05, kind=1.0)
    if not hanging:
        for j, (root, tip) in enumerate((((0.9, 2.6), (0.5, 11.3)), ((0.2, 3.0), (-0.9, 10.1)), ((-0.4, 3.3), (-2.0, 8.7)))):
            upper(fl, FLIGHT[(j + 1) % 4], root, (tip[0], tip[1] * deep), 3.1, lift=0.22 + 0.2 * j, roll=8.0, asym=0.12, droop=0.07, kind=1.0)
    # ---- the coverts over their roots, row on row: greater, median (feathers) ...
    CV = dict(ts=TS_COVERT, kind=2.0, camber=0.06, sharp=0.7, tip=0.36)
    kg, km = 1.0 + 0.6 * (deep - 1.0), 1.0 + 0.4 * (deep - 1.0)
    for j in range(9):
        s = 11.0 - 1.3 * j
        upper(cv, ("ab_covert_b", "ab_feather_c")[j % 2], (s, 0.5 + 0.2 * j), (s + 1.0 - 0.24 * j, 7.6 * kg + (0.3 if j % 2 else 0.0)), 2.7, lift=1.05, roll=8.0,
              asym=0.12, droop=0.06, thick=0.2, ridge=0.1, **CV)
    for j in range(9):
        s = 11.1 - 1.3 * j
        upper(cv, ("ab_covert_a", "ab_gilt_b")[j % 2], (s, -0.55 + 0.15 * j), (s + 0.6 - 0.16 * j, 4.5 * km + (0.0 if j % 2 else 0.25)), 2.5, lift=1.42, roll=8.0,
              asym=0.1, droop=0.075, thick=0.18, ridge=0.09, **CV)
    # ... and the lining: the same two rows on the under side (what a mantling wing shows from the front)
    UV = dict(ts=TS_UNDER, kind=2.0, camber=0.06, sharp=0.7, tip=0.36)
    for j in range(9):
        s = 11.0 - 1.3 * j
        under(cv, ("ab_covert_b", "ab_feather_c")[j % 2], (s, 0.7 + 0.2 * j), (s + 0.9 - 0.22 * j, 6.9 * kg + (0.0 if j % 2 else 0.3)), 2.7, 0.95, droop=0.04,
              thick=0.2, ridge=0.1, **UV)
    for j in range(9):
        s = 11.1 - 1.3 * j
        under(cv, ("ab_covert_a", "ab_gilt_b")[j % 2], (s, -0.35 + 0.15 * j), (s + 0.5 - 0.14 * j, 3.9 * km + (0.25 if j % 2 else 0.0)), 2.5, 1.6, droop=0.07,
              thick=0.18, ridge=0.09, **UV)
    arm = [curve([(q[0], q[i]) for q in ARM]) for i in (1, 2, 3, 4)]

    def on_arm(s, phi, lift=0.0):
        """On the arm's surface: phi round its section (180 = the leading edge, 90 = the upper side, 270 = the under side)."""
        a = math.radians(phi)
        return F.P(s, arm[0](s) + (arm[2](s) + lift) * math.cos(a), arm[1](s) + (arm[3](s) + lift) * math.sin(a))
    # the marginal coverts: scales round the leading edge, over the upper side and down the under side
    rows = ((204.0, 152.0, 17, 1.25, COVERT), (164.0, 110.0, 15, 1.4, LESSER), (122.0, 62.0, 13, 1.6, LESSER),
            (188.0, 240.0, 17, 1.25, LESSER), (228.0, 284.0, 15, 1.4, LESSER), (272.0, 330.0, 13, 1.6, LESSER))
    for row, (p0, p1, n_, w, tones) in enumerate(rows):
        for j in range(n_):
            s = 0.3 + (14.2 - 0.3) * (j + 0.5 * (row % 2)) / n_
            f = min(1.0, 0.5 + 0.5 * arm[2](s) / 1.2)
            pm = math.radians((p0 + p1) / 2)
            nn = (F.c * math.cos(pm) + F.N(s) * math.sin(pm)).normalized()
            kite(sm, tones[(row + (j % 2)) % 2], on_arm(s, p0, 0.04), on_arm(s + 0.25, p1, 0.12), nn, w * f, lift=0.03, kind=2.0)
    # two rows of lesser coverts behind the arm on either side
    for row, (k0, k1, h0, h1, n_, w) in enumerate(((0.25, 3.0, 1.5, 1.54, 14, 1.5), (1.6, 4.5, 1.52, 1.52, 13, 1.65), (0.15, 2.7, -1.42, -1.74, 14, 1.5),
                                                  (1.3, 4.0, -1.74, -1.84, 13, 1.65))):
        for j in range(n_):
            s = 0.4 + (11.4 - 0.4) * (j + 0.5 * (row % 2)) / n_
            f = 0.6 + 0.4 * s / 11.0
            kc = arm[0](s)
            g = 0.82 + 0.18 * f
            kite(sm, LESSER[(row + 1 + (j % 2)) % 2], F.P(s, kc + k0 * f, h0 * g), F.P(s + 0.3, kc + k1 * f, h1 * g), F.N(s) * (1.0 if h0 > 0 else -1.0), w * f,
                 lift=0.08, kind=2.0)
    # ---- the hand: primary coverts along the primaries' roots on both sides, the alula at the wrist
    for i in range(6):
        phi = math.radians(80.0 - 11.5 * i)
        root = (11.25 + 0.55 * i, 0.25 - 0.05 * i)
        ln = 5.2 - 0.18 * i
        end = (root[0] + ln * math.cos(phi), root[1] + ln * math.sin(phi))
        upper(cv, COVERT[(i + 1) % 4], root, end, 2.0, lift=0.9, roll=9.0, asym=0.18, droop=0.07, thick=0.18, ridge=0.09, **CV)
        under(cv, COVERT[(i + 1) % 4], root, (root[0] + 0.92 * (end[0] - root[0]), root[1] + 0.92 * (end[1] - root[1])), 2.0, 0.85, roll=9.0, asym=0.18,
              droop=0.05, thick=0.18, ridge=0.09, **UV)
    for i, (phi, ln) in enumerate(((10.0, 3.4), (17.0, 2.8), (25.0, 2.2))):
        a = math.radians(phi)
        upper(cv, COVERT[i % 4], (11.3, -1.6 + 0.25 * i), (11.3 + ln * math.cos(a), -1.6 + 0.25 * i + ln * math.sin(a)), 1.15, lift=1.2 - 0.1 * i,
              roll=8.0, asym=0.2, droop=0.05, thick=0.16, ridge=0.08, **CV)
    # ---- the arm itself
    rings = []
    for (s, k, h, rk, rh) in ARM:
        rings.append([F.P(s, k + rk * math.cos(2 * math.pi * i / 10), h + rh * math.sin(2 * math.pi * i / 10)) for i in range(10)])
    ar.loft("ab_covert_b", rings)
    fl.objects(out)
    cv.objects(out)
    ar.objects(out)
    spine = [F.P(q[0], q[1], q[2]) for q in ARM]         # (the arm's middle line: its scales look away from it, the lesser coverts off the wing)

    def off_wing(c):
        j = min(range(len(spine) - 1), key=lambda i: ((spine[i] + spine[i + 1]) / 2 - c).length_squared)
        p, q = spine[j], spine[j + 1]
        f = min(1.0, max(0.0, (c - p).dot(q - p) / (q - p).length_squared))
        v = c - (p + (q - p) * f)
        return v if v.dot(F.c) < 0.55 * F.k else (F.n if v.dot(F.n) > 0.0 else -F.n)
    sm.objects(out, ref=off_wing)
    F.short = short[0]
    return F


# ------------------------------------------------------------------------------------------------
# The torso and the tail (the bird's coordinates)

TORSO = ((-7.3, 0.30, 0.9, 0.8), (-6.2, 0.18, 1.9, 1.6), (-4.2, -0.05, 2.9, 2.6), (-1.6, -0.2, 3.5, 3.2), (1.0, -0.2, 3.7, 3.4), (3.0, 0.0, 3.4, 3.3),
         (4.6, 0.5, 2.75, 2.8), (5.9, 1.1, 2.0, 2.2))    # x, the section's middle (z), half width, half height
_TZ, _TW, _TH = (curve([(q[0], q[i]) for q in TORSO]) for i in (1, 2, 3))


def torso_at(x, ang, lift=0.0):
    """The torso's surface: ang round it from the back's middle line (0) to the left (90) and under (180)."""
    a = math.radians(ang)
    p = Vector((x, _TW(x) * math.sin(a), _TZ(x) + _TH(x) * math.cos(a)))
    if lift:
        n = Vector((0.0, math.sin(a) / max(0.2, _TW(x)), math.cos(a) / max(0.2, _TH(x)))).normalized()
        p += n * lift
    return p


def torso_n(x, ang):
    a = math.radians(ang)
    return Vector((0.0, math.sin(a) / max(0.2, _TW(x)), math.cos(a) / max(0.2, _TH(x)))).normalized()


def torso(out):
    b = Batch("hawk_torso")
    rings = [[torso_at(q[0], 360.0 * i / 16) for i in range(16)] for q in TORSO]
    b.loft("ab_down_dk", rings)
    b.objects(out)
    # rows of body feathers, neat as roof tiles: the back dark, the flanks brassier, the breast and the belly pale
    # with a darker row every third (a hawk's barred underside)
    sc = Batch("hawk_torso_scales")
    row = 0
    x = 5.5
    while x > -6.0:
        girth = 2.0 * math.pi * math.sqrt((_TW(x) ** 2 + _TH(x) ** 2) / 2.0)
        m = max(10, int(round(girth / 1.2)))
        ln = 2.9
        for i in range(m):
            ang = 360.0 * (i + 0.5 * (row % 2)) / m - 180.0
            if abs(ang) > 100.0:
                mat = "ab_bar" if row % 3 == 2 else "ab_down"
            elif abs(ang) > 58.0:
                mat = COVERT[row % 2]
            else:
                mat = FLIGHT[row % 2]
            kite(sc, mat, torso_at(x, ang, 0.02), torso_at(x - ln, ang, 0.02), torso_n(x - ln * 0.5, ang), girth / m * 1.45, lift=0.08, kind=4.0)
        x -= 1.3
        row += 1
    sc.objects(out, ref=lambda c: Vector((0.0, c.y, c.z - _TZ(c.x))))


def scapulars(out):
    """The big feathers of the shoulders: they lie over the wings' roots and hide where wing meets body."""
    b = Batch("hawk_scapulars")
    for side in (1, -1):
        for i in range(5):
            root = Vector((3.9 - 1.0 * i, side * (1.5 + 0.28 * i), 3.05 - 0.04 * i))
            d = Vector((-1.0, side * (0.20 + 0.11 * i), 0.02 - 0.012 * i))
            n = Vector((0.05, side * 0.22, 1.0))
            feather(b, FLIGHT[(i + (0 if side > 0 else 2)) % 4], root, d, n, 7.0 + 0.4 * i, 2.8, roll=-side * 7.0, asym=side * 0.1, droop=0.06, ts=TS_COVERT,
                    kind=2.0, thick=0.2, ridge=0.1, camber=0.07, sharp=0.6, tip=0.34)
    b.objects(out)


def tail(out, T, broken=()):
    """The tail: a fan of seven feathers, the middle one on top. T: root (x, z), pitch (deg, down), spread (deg, half
    the fan), length, width."""
    b = Batch("hawk_tail")
    tp, ty = math.radians(T["pitch"]), math.radians(T.get("yaw", 0.0))        # yaw: its end turned to the bird's right
    back, n0 = Vector((-math.cos(tp) * math.cos(ty), -math.cos(tp) * math.sin(ty), -math.sin(tp))), Vector((-math.sin(tp), 0.0, math.cos(tp)))
    left = Vector((-math.sin(ty), math.cos(ty), 0.0))
    root = Vector((T["root"][0], 0.0, T["root"][1]))
    for i in (-3, 3, -2, 2, -1, 1, 0):
        if i in broken:
            continue
        a = math.radians(T["spread"] * i / 3.0)
        d = back * math.cos(a) + left * math.sin(a)
        ln = T["length"] * (1.0 - 0.035 * abs(i))
        feather(b, FLIGHT[(i + 4) % 4], root + Vector((0.0, 0.42 * i, 0.0)) + n0 * (0.16 * (3 - abs(i))), d, n0, ln, T["width"],
                roll=(-7.0 if i > 0 else 7.0 if i < 0 else 0.0), asym=0.10 * (1 if i > 0 else -1 if i < 0 else 0), droop=0.03, tip=0.16, kind=3.0)
    for i in (-2, 2, -1, 1, 0):                              # the upper tail coverts
        a = math.radians(T["spread"] * i / 2.6)
        d = back * math.cos(a) + left * math.sin(a)
        feather(b, COVERT[(i + 4) % 4], root + Vector((1.6, 0.5 * i, 0.5)) + n0 * 0.5, d, n0, 5.0 - 0.3 * abs(i), 2.3, roll=(-6.0 if i > 0 else 6.0 if i < 0 else 0.0),
                droop=0.09, ts=TS_COVERT, kind=2.0, thick=0.18, ridge=0.09, camber=0.07, sharp=0.6, tip=0.34)
    b.objects(out)


# ------------------------------------------------------------------------------------------------
# The head (its own coordinates: x along the beak, y to its left, z up; origin = the middle of the skull's back)


class Head:
    """The skull's surface S(f, q, lift): f 0 (the back of the skull) .. 1 (where the beak begins), q from the
    crown's middle line (0) down a side to the middle line under the chin (+-1; + = the head's LEFT). D = px per f."""
    Q = (0.0, 0.22, 0.38, 0.55, 0.75, 0.90, 1.0)         # middle, crown, brow line, cheek, jowl, under, the chin's line

    def __init__(self, H):
        self.H, self.D = H, H["length"]
        self.T, self.W, self.B = curve(H["top"]), curve(H["width"]), curve(H["bottom"])

    def section(self, f):
        t, w, b = self.T(f), self.W(f), self.B(f)
        h = t - b
        return [(0.0, t), (0.50 * w, t - 0.03 * h), (0.86 * w, t - 0.15 * h), (w, t - 0.44 * h), (0.80 * w, t - 0.75 * h), (0.42 * w, t - 0.95 * h), (0.0, b)]

    def local(self, f, q):
        sec = self.section(f)
        a = min(abs(q), 1.0)
        i = max(k for k in range(len(self.Q) - 1) if self.Q[k] <= a)
        g = (a - self.Q[i]) / (self.Q[i + 1] - self.Q[i])
        y = sec[i][0] + (sec[i + 1][0] - sec[i][0]) * g
        z = sec[i][1] + (sec[i + 1][1] - sec[i][1]) * g
        return Vector((f * self.D, y if q >= 0 else -y, z))

    def N(self, f, q):
        e = 0.012
        f0, f1 = max(-0.1, f - e), min(1.0, f + e)
        q0, q1 = max(-1.0, q - e), min(1.0, q + e)
        n = (self.local(f1, q) - self.local(f0, q)).cross(self.local(f, q1) - self.local(f, q0))
        if n.length < 1e-9:
            return UP.copy()
        n.normalize()
        return n if n.dot(self.local(f, q) - Vector((f * self.D, 0.0, 0.5 * (self.T(f) + self.B(f))))) > 0 else -n

    def S(self, f, q, lift=0.0):
        p = self.local(f, q)
        return p + self.N(f, q) * lift if lift else p


def head(out, eyes, H, M, plain_eyes=False, log=None):
    """The head, built in its own coordinates and put in place by M (4 x 4). Its still parts into `out` (already in
    the footprint's px), its eyes into `eyes` as moving nodes (eye_0 the left one, eye_1 the right)."""
    hd = Head(H)
    own = []
    sc = M.to_3x3().col[0].length                          # (the head's matrix may scale it)
    b = Batch("hawk_head")
    # ---- the skull
    rings = []
    for f in H["stations"]:
        sec = hd.section(f)
        rings.append([Vector((f * hd.D, y, z)) for (y, z) in sec] + [Vector((f * hd.D, -y, z)) for (y, z) in sec[-2:0:-1]])
    b.loft("ab_feather_a", rings)
    # ---- the beak: the upper mandible hooked over the lower one
    bk = H["beak"]
    rings = []
    for (xt, zt), (xb, zb), w in zip(bk["culmen"], bk["tomium"], bk["half"]):
        sh = (xt + (xb - xt) * 0.40, zt + (zb - zt) * 0.40)
        un = (xb + (xt - xb) * 0.22, zb + (zt - zb) * 0.22)
        rings.append([Vector((xt, 0.0, zt)), Vector((sh[0], -0.80 * w, sh[1])), Vector((xb, -w, zb)), Vector((un[0], 0.0, un[1])), Vector((xb, w, zb)),
                      Vector((sh[0], 0.80 * w, sh[1]))])
    b.loft("ab_beak", rings)
    rings = []
    for x, zt, zb, w in bk["lower"]:
        rings.append([Vector((x, 0.0, zt - 0.06)), Vector((x, -w, zt)), Vector((x, -0.62 * w, zb + 0.1)), Vector((x, 0.0, zb)), Vector((x, 0.62 * w, zb + 0.1)),
                      Vector((x, w, zt))])
    b.loft("ab_beak", rings)
    b.objects(own)
    # ---- plates on the skull (building_common.plate: proud, with joints): the dark cap, the cere over the beak's
    # root, the cheeks with the dark malar stripe down each, the pale throat
    for (tag, f0, f1, q0, q1, lift, thick, mat, both) in H["plates"]:
        for sgn in ((1, -1) if both else (1,)):
            a0, a1 = (q0, q1) if sgn > 0 else (-q1, -q0)
            na = max(1, min(5, round(abs(q1 - q0) / 0.11)))
            nt = max(1, min(4, round(abs(f1 - f0) / 0.10)))
            own.append(BC.plate(f"hawk_{tag}{'' if sgn > 0 else '_r'}", hd, f0, f1, a0, a1, lift, thick, mat, na=na, nt=nt, gap=H["joint"]))
    # ---- the brow ridges: a wedge over each eye, standing out past the brow line (the hawk's scowl)
    f0, f1, q_b, outw, drop = H["brow"]
    for i, sgn in enumerate((1, -1)):
        rings = []
        for k in range(7):
            f = f0 + (f1 - f0) * k / 6
            g = math.sin(math.pi * (0.08 + 0.84 * k / 6)) ** 0.7
            p, n = hd.S(f, sgn * q_b), hd.N(f, sgn * q_b)
            o = (Vector((0.0, sgn, 0.0)) - UP * 0.10).normalized()
            rings.append([p - o * 1.0 - n * 0.2, p + o * (outw * g) - UP * (drop * g), p + o * (outw * g) - UP * (drop * g) + n * (0.2 + 0.3 * g),
                          p - o * 0.15 + n * (0.22 + 0.42 * g), p - o * 1.0 + n * (0.1 + 0.16 * g)])
        bm = bmesh.new()
        rings_solid(bm, [[tuple(q) for q in r] for r in rings])
        own.append(new_obj(f"hawk_brow{i}", bm, "ab_feather_b"))
    # ---- the nostrils in the cere, the gape's corner under each eye
    fn, qn = H["nostril"]
    for i, sgn in enumerate((1, -1)):
        p, n = hd.S(fn, sgn * qn, 0.2), hd.N(fn, sgn * qn)
        own.append(revolve(f"hawk_nostril{i}", p - n * 0.12, n, [(0.0, 0.0), (0.26, 0.0), (0.26, 0.2), (0.0, 0.2)], "ab_pit", 8, squash=0.7, hint=(1.0, 0.0, 0.0)))
        g0, g1 = hd.S(H["gape"][0], sgn * H["gape"][2], 0.06), hd.S(H["gape"][1], sgn * H["gape"][3], 0.10)
        own.append(beam(f"hawk_gape{i}", tuple(g0), tuple(g1), 0.3, 0.26, "ab_cere"))
    # ---- hackles down the nape and the sides of the neck
    hk = Batch("hawk_hackles")
    for row, f in enumerate((0.34, 0.22, 0.10, -0.02)):
        m = 15
        for i in range(m):
            q = -0.84 + 1.68 * (i + 0.5 * (row % 2)) / (m - 0.5)
            if abs(q) > 0.86 or (row == 0 and abs(q) < 0.40):      # (the crown's plate lies there)
                continue
            p, n = hd.S(f, q, 0.03), hd.N(f, q)
            d = (Vector((-1.0, 0.0, 0.0)) - n * n.dot(Vector((-1.0, 0.0, 0.0)))).normalized()
            kite(hk, FLIGHT[row % 2] if abs(q) < 0.45 else COVERT[row % 2], p, p + d * 2.1, n, 1.0, lift=0.06, kind=4.0)
    hk.objects(own, ref=lambda c: Vector((0.0, c.y, c.z)) + UP * 0.3)
    # ---- the eyes: a dark socket under the brow, a cut stone with a round pupil (a node of its own), bronze lids
    R3 = M.to_3x3()
    fe, qe, er, eh = H["eye"]
    for i, sgn in enumerate((1, -1)):                      # 0 = the left eye
        p, n = hd.S(fe, sgn * qe), hd.N(fe, sgn * qe)
        ax = (n + Vector((H["eye_fwd"], 0.0, H["eye_up"]))).normalized()
        c = p - ax * H["eye_sink"]
        up = (UP - ax * ax.dot(UP)).normalized()
        own.append(revolve(f"hawk_socket{i}", c, ax, [(0.0, -0.25), (er + 0.42, -0.25), (er + 0.42, 0.26), (er + 0.2, 0.3), (er + 0.08, 0.08), (0.0, 0.06)],
                           "ab_pit", 14, hint=up))
        own.append(revolve(f"hawk_lid{i}", c, ax, [(er + 0.02, 0.2), (er + 0.46, 0.2), (er + 0.46, 0.58), (er + 0.02, 0.7)], "ab_cere", 10, hint=up, arc=(-75.0, 75.0)))
        own.append(revolve(f"hawk_lid_low{i}", c, ax, [(er + 0.02, 0.2), (er + 0.36, 0.2), (er + 0.36, 0.44), (er + 0.02, 0.5)], "ab_cere", 8, hint=up, arc=(112.0, 248.0)))
        axw, upw = (R3 @ ax).normalized(), (R3 @ up).normalized()
        er, eh = er * sc, eh * sc
        if plain_eyes:                                     # (the comparison's flat pass: a plain stone)
            gem = [revolve(f"eye{i}", (0.0, 0.0, 0.0), axw, [(0.0, 0.0), (er, 0.0), (er * 0.7, eh * 0.7), (0.0, eh)], "ab_eye", 10, hint=upw)]
        else:
            gem = HS.cut_gem(f"eye{i}", (0.0, 0.0, 0.0), axw, er, er, eh, H["eye_mats"], hint=upw, tiers=((0.82, 0.55), (0.5, 1.0)), girdle=0.1)
            gem.append(revolve(f"eye{i}_pupil", (0.0, 0.0, 0.0), axw, [(0.0, eh + 0.01), (er * H["pupil"], eh + 0.01), (er * H["pupil"], eh + 0.05), (0.0, eh + 0.07)],
                               "ab_pupil", 10, hint=upw))
        gem.append(HS.ballast(f"eye{i}_ballast", -axw * 1.2, axw, 9, 0.4, "ab_pit"))      # (inside the skull: keeps the stone whole in the simplified model)
        eyes.append((gem, f"eye_{i}", tuple(M @ (c + ax * 0.08)), None))
        er, eh = er / sc, eh / sc
    for o in own:
        o.data.transform(M)
        o.data.update()
    out.extend(own)
    if log:
        tip = M @ Vector((bk["culmen"][-1][0], 0.0, bk["culmen"][-1][1]))
        d = R3 @ Vector((1.0, 0.0, 0.0))
        log(f"hawk head: {bk['culmen'][-2][0]:.1f} px long with the beak, {2 * max(hd.W(f) for f in H['stations']):.1f} wide; the beak's tip at "
            f"({tip.x:.1f}, {tip.y:.1f}, {tip.z:.1f}), it looks {math.degrees(math.atan2(d.y, d.x)) % 360:.0f} deg, {-math.degrees(math.asin(d.z)):.0f} deg down")
    return hd


# ------------------------------------------------------------------------------------------------
# Neck and legs (the footprint's px)


def neck(out, M, MH, H, k=1.0):
    """From the torso's front to the back of the skull: a short, thick neck under hackles. k = the bird's scale."""
    hd_d = H["length"]
    pts = [M @ Vector((4.2, 0.0, 0.55)), M @ Vector((5.6, 0.0, 1.25)), MH @ Vector((-0.7, 0.0, -0.1)), MH @ Vector((0.25 * hd_d, 0.0, -0.05))]
    rad = [(2.9 + (2.35 - 2.9) * i / 9) * k for i in range(10)]
    b = Batch("hawk_neck")
    limb(b, "ab_feather_a", catmull(pts, 3), rad, sides=12)
    b.objects(out)
    hk = Batch("hawk_neck_hackles")
    line = [Vector(p) for p in catmull(pts, 3)]
    for row, i in enumerate((1, 2, 3, 4, 5, 6, 7)):
        c, t = line[i], (line[i + 1] - line[i - 1]).normalized()
        r = rad[i]
        u = (UP - t * t.dot(UP)).normalized()
        s = t.cross(u)
        m = 16
        for j in range(m):
            a = 2 * math.pi * (j + 0.5 * (row % 2)) / m
            n = u * math.cos(a) + s * math.sin(a)
            if math.cos(a) < -0.3:
                mat = "ab_bar" if row % 3 == 1 else "ab_down"
            else:
                mat = FLIGHT[row % 2] if math.cos(a) > 0.45 else COVERT[row % 2]
            kite(hk, mat, c + n * (r + 0.03), c + n * (r + 0.03) - t * (2.6 * k), n, 2.0 * math.pi * r / m * 1.45, lift=0.07 * k, kind=4.0)
    hk.objects(out, ref=lambda c: c - min(line, key=lambda q: (q - c).length_squared))


def legs(out, M, G, damaged=False):
    """Two legs from the hips down to the perch ring: feathered thighs, scaled shanks, and feet that grip the ring -
    three toes forward over it and one back, each of three joints, each ending in a curved talon.
    G: ring = (x, y) of its axis, ring_r, ring_z (the tube's middle), tube (its radius), feet = the ring's azimuths
    of the two feet (deg: left, right), hips (the bird's coordinates: x, |y|, z)."""
    cx, cy = G["ring"]
    rho = G["tube"]
    sc = G.get("scale", 1.0)
    b, tl, th, thk = Batch("hawk_legs"), Batch("hawk_talons"), Batch("hawk_thighs"), Batch("hawk_thigh_scales")
    axes = []
    cap_r, cap_z, cap_h = G["cap"]

    def surf(r):
        """The crown's height at r from its axis: the cap's dome, the ring's tube."""
        z = G["ring_z"]
        if r < cap_r:
            z = max(z, cap_z + cap_h * math.sqrt(max(0.0, 1.0 - (r / cap_r) ** 2)))
        if abs(r - G["ring_r"]) < rho:
            z = max(z, G["ring_z"] + math.sqrt(rho * rho - (r - G["ring_r"]) ** 2))
        return z
    for i, (sgn, az) in enumerate(zip((1, -1), G["feet"])):
        hip = M @ Vector((G["hips"][0], sgn * G["hips"][1], G["hips"][2]))

        def ring_pt(th_deg, alpha_deg, rr):
            """Round the ring: th = its azimuth, alpha = round its tube (0 = outwards, 90 = on top), rr from the tube's middle."""
            a, al = math.radians(th_deg), math.radians(alpha_deg)
            er = Vector((math.cos(a), math.sin(a), 0.0))
            return Vector((cx, cy, G["ring_z"])) + er * G["ring_r"] + (er * math.cos(al) + UP * math.sin(al)) * rr
        er = Vector((math.cos(math.radians(az)), math.sin(math.radians(az)), 0.0))
        ankle = ring_pt(az, 104.0, rho + 1.05 * sc)
        knee = hip.lerp(ankle, 0.55) - er * (0.55 * sc) + UP * (0.5 * sc)
        # the thigh: a feathered drop from inside the belly down to the shank
        limb(th, "ab_down_dk", [hip, hip.lerp(knee, 0.4), hip.lerp(knee, 0.8), knee], (2.0 * sc, 1.75 * sc, 1.15 * sc, 0.72 * sc), sides=10)
        t = (knee - hip).normalized()
        u0 = (er - t * t.dot(er)).normalized()
        s0 = t.cross(u0)
        for row, f in enumerate((0.14, 0.32, 0.50, 0.68)):
            c = hip.lerp(knee, f)
            r = (2.0 + (0.85 - 2.0) * f) * sc
            for k in range(11):
                a = 2 * math.pi * (k + 0.5 * (row % 2)) / 11
                n = u0 * math.cos(a) + s0 * math.sin(a)
                kite(thk, "ab_bar" if row % 2 else "ab_down", c + n * (r + 0.03), c + n * (r * 0.82 + 0.03) + t * (2.4 * sc), n, 2.0 * math.pi * r / 11 * 1.45, lift=0.07, kind=4.0)
        axes.append((hip, knee))
        # the shank: bare, three scutes round it
        limb(b, "ab_foot", [knee, knee.lerp(ankle, 0.5), ankle], (0.6 * sc, 0.52 * sc, 0.62 * sc), sides=8)
        for k in range(3):
            c = knee.lerp(ankle, 0.25 + 0.25 * k)
            limb(b, "ab_foot_dk", [c - (ankle - knee).normalized() * 0.14, c + (ankle - knee).normalized() * 0.14], (0.64 * sc, 0.64 * sc), sides=8)
        # the toes: (the ring's azimuth they end at, the angles round the tube of their three joints, their radius)
        toes = ((az, (104.0, 70.0, 38.0, 12.0), 0.47 * sc), (az + sgn * 19.0 * sc, (104.0, 70.0, 42.0, 18.0), 0.42 * sc), (az - sgn * 17.0 * sc, (104.0, 70.0, 42.0, 18.0), 0.42 * sc))
        for k, (th1, joints, r0) in enumerate(toes):
            pts, rad = [], []
            for j, al in enumerate(joints):
                g = (j / 3.0) ** 0.8
                pts.append(ring_pt(az + (th1 - az) * g, al, rho + r0 * (1.0 if j else 1.6)))
                rad.append(r0 * (1.16 if j else 1.0))      # a knuckle
                if j < 3:                                  # the phalanx between two joints: slimmer
                    g2 = ((j + 0.5) / 3.0) ** 0.8
                    pts.append(ring_pt(az + (th1 - az) * g2, (al + joints[j + 1]) / 2.0, rho + r0 * (1.0 if j else 1.25) + 0.05))
                    rad.append(r0 * 0.8)
            limb(b, "ab_foot", pts, rad, sides=8, hint=UP)
            # the talon: a curved, tapering hook that leaves the last joint, stands off the ring and comes back to it
            cp, cr = [], []
            for j in range(7):
                f = j / 6.0
                al = joints[-1] - 6.0 - 92.0 * f ** 0.9
                cp.append(ring_pt(th1, al, rho + r0 * (1.0 - f) + 0.95 * sc * math.sin(math.pi * f ** 0.75) + 0.06))
                cr.append(0.44 * r0 / 0.47 * (1.0 - f) ** 0.85 + 0.03)
            limb(tl, "ab_talon", cp, cr, sides=6, hint=UP)
        # the hind toe: back over the ring's inner side, its talon the biggest
        def on_cap(r, lift):
            return Vector((cx + er.x * r, cy + er.y * r, surf(r) + lift))
        pts = [ankle - UP * 0.3, on_cap(G["ring_r"] - 0.75, 0.6), on_cap(G["ring_r"] - 1.5, 0.56), on_cap(G["ring_r"] - 2.2, 0.56)]
        limb(b, "ab_foot", pts, (0.5 * sc, 0.42 * sc, 0.5 * sc, 0.44 * sc), sides=8, hint=UP)
        cp, cr = [], []
        for j in range(7):
            f = j / 6.0
            cp.append(on_cap(G["ring_r"] - 2.2 - 1.9 * f, 0.5 - 0.5 * f * f + 0.85 * sc * math.sin(math.pi * f ** 0.8)))
            cr.append(0.46 * sc * (1.0 - f) ** 0.85 + 0.03)
        limb(tl, "ab_talon", cp, cr, sides=6, hint=UP)
    th.objects(out)
    b.objects(out)
    tl.objects(out)

    def away(c):                                           # out of the nearer thigh
        best = None
        for (p, q) in axes:
            d = q - p
            f = min(1.0, max(0.0, (c - p).dot(d) / d.length_squared))
            v = c - (p + d * f)
            if best is None or v.length_squared < best.length_squared:
                best = v
        return best
    thk.objects(out, ref=away)


# ------------------------------------------------------------------------------------------------


def pose(H):
    """The bird's coordinates -> the footprint's px: heading (deg), pitch (deg, the beak down), bank (deg, the left
    wing up), at = where the torso's middle is."""
    return (Matrix.Translation(Vector(H["at"])) @ Matrix.Rotation(math.radians(H["heading"]), 4, "Z") @ Matrix.Rotation(math.radians(H["pitch"]), 4, "Y") @
            Matrix.Rotation(math.radians(H["bank"]), 4, "X") @ Matrix.Scale(H.get("scale", 1.0), 4))


def head_pose(H, M):
    """The head's coordinates -> px: it sits on the neck's end (the bird's coordinates) and looks its own way."""
    at = M @ Vector(H["neck"])
    return (Matrix.Translation(at) @ Matrix.Rotation(math.radians(H["head_heading"]), 4, "Z") @ Matrix.Rotation(math.radians(H["head_pitch"]), 4, "Y") @
            Matrix.Rotation(math.radians(H.get("head_roll", 0.0)), 4, "X") @ Matrix.Scale(H.get("head_scale", 1.0) * H.get("scale", 1.0), 4))


def hawk(main, moving, anchors, H, damaged=None, plain_eyes=False, log=None):
    """The whole bird. H = the house's numbers (HAWK): pose, wing, tail, head, legs. damaged = dict(primaries /
    secondaries / tail: what is broken) for the damaged model."""
    dmg = damaged or {}
    M = pose(H)
    MH = head_pose(H, M)
    own = []
    frames = {}
    for side in (1, -1):
        frames[side] = wing(own, side, H["wing"], dmg.get("wing_L" if side > 0 else "wing_R", ()), M, H.get("floor"))
    torso(own)
    scapulars(own)
    tail(own, H["tail"], dmg.get("tail", ()))
    for o in own:
        o.data.transform(M)
        o.data.update()
    main.extend(own)
    world = []
    k = H.get("scale", 1.0)
    neck(world, M, MH, H["head"], k)
    eyes = []
    head(world, eyes, H["head"], MH, plain_eyes, log)
    legs(world, M, dict(H["legs"], scale=k), bool(damaged))
    main.extend(world)
    moving.extend(eyes)
    if log:
        tips = {s: M @ frames[s].P(26.6, 4.5) for s in frames}
        tl = M @ Vector((H["tail"]["root"][0] - H["tail"]["length"], 0.0, H["tail"]["root"][1]))
        sh = {s: M @ frames[s].o for s in frames}
        log("hawk: shoulders left ({:.1f}, {:.1f}, {:.1f}) right ({:.1f}, {:.1f}, {:.1f}); wing tips left ({:.1f}, {:.1f}, {:.1f}) right ({:.1f}, {:.1f}, {:.1f}), "
            "the tail's end ({:.1f}, {:.1f}, {:.1f}); {} + {} feathers shortened to lie on the hall; {} triangles".format(
                *sh[1], *sh[-1], *tips[1], *tips[-1], *tl, frames[1].short, frames[-1].short,
                BC.V2.tri_count(own + world) + sum(BC.V2.tri_count(e[0]) for e in eyes)))
    return M, MH, frames
