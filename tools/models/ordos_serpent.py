"""The serpent of the Reimagined Ordos barracks v3 (tools/models/reimagined_barracks_ordos_v3.py) and its cut gems.

  pile_path / neck       the body's centre line: turns of their own size, a little off the axis and not quite round
                         (either hand), each resting on what is really under it (the collar, the body below, the
                         core's cap); the neck leaves the last turn for the head (optionally - S["top"], round 4's
                         pose, not used now - after a small coil inside the last turn and up on to its shoulder);
  body                   the swept body: a SMOOTH tube with a low keel along the back and a belly band in the paler
                         gold; every face corner carries the body's own coordinates ("scale_uv": along it in scale
                         lengths, round it in scales), on which the house's surface pass DRAWS the small scales (no
                         triangles spent on them, and the body stays round); towards the head it spreads into a hood;
  head                   a sculpted head: a spade-shaped skull with a sharp brow line, a lower jaw of its own under a
                         cut mouth (a little open at the snout), a chin, head plates far larger than the body's scales
                         (rostral, internasals, prefrontals, frontal, parietals, temporals, lip rows, chin shields,
                         throat plates in the belly's gold), brow ridges over sunk sockets, nostrils; the eyes are cut
                         gems with a slit pupil under a gold lid - nodes of their own (eye_0 left, eye_1 right);
  ring_at / strap        the body's section anywhere along it, and a band round it (the house-colour straps);
  ballast                a hidden flat grid that keeps a small node's shape in the simplified model;
  cut_gem / revolve      a faceted stone (an eight-sided step cut in two tiers under a table: 25 flat facets, no shared
                         vertices, so every facet keeps its own normal) and a ring about any axis (bezels, lids);
  broken_gem             what is left of a shattered one (the damaged model): a jagged ring of dark shards.

Everything is in ORIGINAL SPRITE PIXELS (x east, y north, z up). Nothing is copied from the original art.
"""
import math

import bmesh
from mathutils import Vector

import building_common as BC

K = BC.K
V3 = BC.V3
new_obj, rings_solid, beam, tube = BC.new_obj, BC.rings_solid, BC.beam, BC.tube


# ------------------------------------------------------------------------------------------------
# Small helpers


def curve(pts):
    """A smooth function through the points [(x, y)] (monotone cubic: no overshoot)."""
    xs, ys = [p[0] for p in pts], [p[1] for p in pts]
    n = len(xs)
    d = [(ys[i + 1] - ys[i]) / (xs[i + 1] - xs[i]) for i in range(n - 1)]
    m = [d[0]] + [0.0 if d[i - 1] * d[i] <= 0 else 2.0 * d[i - 1] * d[i] / (d[i - 1] + d[i]) for i in range(1, n - 1)] + [d[-1]]

    def f(x):
        if x <= xs[0]:
            return ys[0]
        if x >= xs[-1]:
            return ys[-1]
        i = max(k for k in range(n - 1) if xs[k] <= x)
        h = xs[i + 1] - xs[i]
        t = (x - xs[i]) / h
        return ((2 * t ** 3 - 3 * t * t + 1) * ys[i] + (t ** 3 - 2 * t * t + t) * h * m[i] + (-2 * t ** 3 + 3 * t * t) * ys[i + 1] +
                (t ** 3 - t * t) * h * m[i + 1])
    return f


def catmull(pts, n):
    """Catmull-Rom through pts (tuples of any length), n samples per span; the last point included."""
    out = []
    q = [pts[0]] + list(pts) + [pts[-1]]
    for i in range(1, len(q) - 2):
        p0, p1, p2, p3 = q[i - 1], q[i], q[i + 1], q[i + 2]
        for k in range(n):
            t = k / n
            out.append(tuple(0.5 * ((2 * p1[j]) + (-p0[j] + p2[j]) * t + (2 * p0[j] - 5 * p1[j] + 4 * p2[j] - p3[j]) * t * t +
                                    (-p0[j] + 3 * p1[j] - 3 * p2[j] + p3[j]) * t ** 3) for j in range(len(p1))))
    out.append(tuple(pts[-1]))
    return out


def frame(axis, hint=(0.0, 0.0, 1.0)):
    """(u, v) across an axis: u as near to `hint` as it gets."""
    n = Vector(axis).normalized()
    u = Vector(hint) - n * n.dot(Vector(hint))
    if u.length < 1e-4:
        u = Vector((1, 0, 0)) - n * n.x
    u.normalize()
    return n, u, n.cross(u)


def revolve(name, c, axis, profile, material, segs=16, squash=1.0, hint=(0.0, 0.0, 1.0), arc=None):
    """A ring about `axis` through c: the closed profile [(radius, height along the axis)] turned round it (an oval
    with squash: the radius across `hint` x squash). arc = (a0, a1) deg from `hint`: only that part, with ends."""
    n, u, v = frame(axis, hint)
    c = Vector(c)
    if arc is None:
        angs = [2 * math.pi * i / segs for i in range(segs)]
    else:
        angs = [math.radians(arc[0] + (arc[1] - arc[0]) * i / segs) for i in range(segs + 1)]
    bm = bmesh.new()
    rings = [[bm.verts.new(tuple(c + (u * math.cos(a) + v * (math.sin(a) * squash)) * r + n * h)) for (r, h) in profile] for a in angs]
    m = len(profile)
    for i in range(len(angs) if arc is None else len(angs) - 1):
        a, b = rings[i], rings[(i + 1) % len(rings)]
        for k in range(m):
            bm.faces.new([a[k], a[(k + 1) % m], b[(k + 1) % m], b[k]])
    if arc is not None:
        bm.faces.new(rings[0])
        bm.faces.new(rings[-1][::-1])
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-6)        # (a profile point on the axis: one vertex)
    return new_obj(name, bm, material)


def cut_gem(name, c, axis, ru, rv, height, mats, hint=(0.0, 0.0, 1.0), tiers=((0.80, 0.58), (0.46, 1.0)), girdle=0.14, turn=22.5):
    """A cut stone seated at c, its table looking along `axis`: an eight-sided step cut - a girdle band, two tiers of
    crown facets, the table (8 + 8 + 8 + 1 = 25 facets). ru / rv = half sizes along `hint` / across it, `height` from
    the seat to the table. Every facet has vertices of its own (flat). mats = (girdle, lower tier, upper tier, table):
    the table one material, each of the others a tuple of materials taken in turn round the stone - a cut stone shows
    its facets by their different tones (dark beside light, one flashing), whatever the light. -> [objects]"""
    n, u, v = frame(axis, hint)
    c = Vector(c)

    def ring(k, h):
        return [c + (u * (math.cos(math.radians(turn + 45.0 * i)) * ru) + v * (math.sin(math.radians(turn + 45.0 * i)) * rv)) * k + n * (h * height)
                for i in range(8)]
    levels = [(1.0, 0.0), (1.0, girdle)] + [(k, girdle + (1.0 - girdle) * h) for (k, h) in tiers]
    rings = [ring(k, h) for (k, h) in levels]
    bms = {}
    for lv, tones in enumerate(mats[:3]):
        a, b = rings[lv], rings[lv + 1]
        for i in range(8):
            j = (i + 1) % 8
            bm = bms.setdefault(tones[i % len(tones)], bmesh.new())
            bm.faces.new([bm.verts.new(tuple(p)) for p in (a[i], a[j], b[j], b[i])])
    bm = bms.setdefault(mats[3], bmesh.new())
    bm.faces.new([bm.verts.new(tuple(p)) for p in rings[-1]])
    out = [new_obj(f"{name}_{mat}", bm, mat) for mat, bm in bms.items()]
    for o in out:                                          # (open sheets: the normals look out of the stone)
        me = o.data
        for p in me.polygons:
            if Vector(p.normal).dot(Vector(p.center) - (c + n * (height * 0.3))) < 0:
                p.flip()
    return out


def broken_gem(name, c, axis, ru, rv, height, mats, hint=(0.0, 0.0, 1.0), girdle=0.14, turn=22.5,
               left=(0.62, 0.30, 0.16, 0.46, 0.82, 0.24, 0.40, 0.20)):
    """What is left of a shattered stone (the damaged model): its girdle, a jagged ring of shards standing on it -
    each of the eight sides broken off at its own height (`left`, of the stone's height) - and the dark seat between
    them. mats = (girdle, shards, seat): dark tones without any glow. -> [objects]"""
    n, u, v = frame(axis, hint)
    c = Vector(c)

    def pt(i, k, h):
        a = math.radians(turn + 45.0 * i)
        return c + (u * (math.cos(a) * ru) + v * (math.sin(a) * rv)) * k + n * (h * height)
    bms = [bmesh.new() for _ in mats]

    def face(m, pts):
        bms[m].faces.new([bms[m].verts.new(tuple(q)) for q in pts])
    for i in range(8):
        face(0, (pt(i, 1.0, 0.0), pt(i + 1, 1.0, 0.0), pt(i + 1, 1.0, girdle), pt(i, 1.0, girdle)))
        h = girdle + (1.0 - girdle) * left[i % len(left)]
        tip = pt(i + 0.35 + 0.3 * left[(i + 3) % len(left)], 1.0 - 0.42 * left[i % len(left)], h)
        face(1, (pt(i, 1.0, girdle), pt(i + 1, 1.0, girdle), tip))
        face(1, (pt(i + 1, 0.86, girdle * 0.6), pt(i, 0.86, girdle * 0.6), tip))          # the shard's inner side
    face(2, [pt(i, 0.9, girdle * 0.55) for i in range(8)])
    out = [new_obj(f"{name}_{k}", bm, mat) for k, (bm, mat) in enumerate(zip(bms, mats))]
    for o in out[:1] + out[2:]:                            # (the girdle looks out, the seat along the axis; the shards are seen from both sides)
        for p in o.data.polygons:
            ref = n if o is out[2] else (Vector(p.center) - c)
            if Vector(p.normal).dot(ref) < 0:
                p.flip()
    return out


# ------------------------------------------------------------------------------------------------
# The centre line


def pile_path(S, roof_z):
    """The pile: [(x, y, z, radius)] from the tail's tip to where the neck leaves it, the levels (inner radius,
    height, centre) the core needs, the cap's (radius, height, centre), the turn each sample belongs to.
    S: phi0 .. phi_end in steps of `step` deg; hand (1 = counter-clockwise going up, -1 = clockwise) and phase: a
    sample's heading from the axis is phase + hand * phi. Up to phi_in the body lies in turns (S["turns"]: centre,
    outer radius, body radius; S["ellipse"]); after it the path's distance from the axis follows S["top"] = ((turns
    from the tail, distance), ...) - a monotone curve from where the last turn ended: in to a coil INSIDE the last
    turn (it lies on the core's cap), out again and so up on to the last turn's inner shoulder, where the neck
    leaves. Without S["top"] the pile simply ends in its last turn (the neck lifts off it) and the cap is the
    hollow inside that turn: (its inner radius, the turn's height, centre). Every sample rests on what is under it:
    the collar, the turn below, the cap."""
    n = int(round((S["phi_end"] - S["phi0"]) / S["step"])) + 1
    per = int(round(360.0 / S["step"]))
    phi = [S["phi0"] + S["step"] * i for i in range(n)]
    turns, ell = S["turns"], S["ellipse"]

    def at(t, k):                                          # the turns' numbers hold at the middle of each turn
        x = min(max(t - 0.5, 0.0), len(turns) - 1.0)
        i = min(int(x), len(turns) - 2)
        f = x - i
        f = f * f * (3.0 - 2.0 * f)
        return turns[i][k] + (turns[i + 1][k] - turns[i][k]) * f
    xy, rad, zz = [], [], []
    length, rho_in, cap, law = 0.0, None, None, None
    hand, phase = S.get("hand", 1), S.get("phase", 0.0)
    for i in range(n):
        t = (phi[i] - S["phi0"]) / 360.0
        a = math.radians(phase + hand * phi[i])
        cx, cy, r_out, r = at(t, 0), at(t, 1), at(t, 2), at(t, 3)
        r *= 1.0 + S["swell"] * math.sin(length / S["swell_len"] * 2 * math.pi)
        e, ea = ell[min(int(t), len(ell) - 1)]
        k_e = 1.0 + e * math.cos(2.0 * (a - math.radians(ea)))
        if not S.get("top") or phi[i] <= S["phi_in"]:
            if length < S["tail"]:
                r = max(0.4, r * max(0.02, length / S["tail"]) ** 0.55)
            ro = (r_out - r) * k_e
        else:
            if rho_in is None:
                rho_in = ro_prev
                third = [j for j in range(i) if 2.0 <= (phi[j] - S["phi0"]) / 360.0 <= 3.0]
                cap = (sum(math.hypot(xy[j][0] - at(2.5, 0), xy[j][1] - at(2.5, 1)) - 0.45 * rad[j] for j in third) / len(third),
                       sum(zz[j] for j in third) / len(third) + S["cap_lift"], (at(2.5, 0), at(2.5, 1)))
                law = curve([((S["phi_in"] - S["phi0"]) / 360.0, rho_in)] + [tuple(q) for q in S["top"]])
            u = (phi[i] - S["phi_in"]) / (S["phi_end"] - S["phi_in"])
            r -= S["thin"] * u
            ro = law(t)
        ro_prev = ro
        x, y = cx + ro * math.cos(a), cy + ro * math.sin(a)
        # what it rests on: the collar, the body under it (the nearest point of the turn below), the cap of the core
        z = roof_z + 0.96 * r
        best = None
        for j in range(max(0, i - int(1.55 * per)), i - int(0.45 * per)):
            d = math.hypot(x - xy[j][0], y - xy[j][1])
            reach = S["kappa"] * (r + rad[j])
            if d < reach:
                zj = zz[j] + math.sqrt(reach * reach - d * d)
                best = zj if best is None else max(best, zj)
        if best is not None:
            z = max(z, best)
        if cap is not None and math.hypot(x - cap[2][0], y - cap[2][1]) - 0.3 * r < cap[0]:
            z = max(z, cap[1] + 0.92 * r)
        xy.append((x, y))
        rad.append(r)
        zz.append(z)
        length += ro * math.radians(S["step"])
    zs = [sum(zz[max(0, i - 2):i + 3]) / len(zz[max(0, i - 2):i + 3]) for i in range(n)]      # no kinks
    if S.get("lean"):                                      # the pile leans: its upper turns stand higher on one side
        amp, head = S["lean"]
        hx, hy = math.cos(math.radians(head)), math.sin(math.radians(head))
        for i in range(n):
            t = min(4.0, (phi[i] - S["phi0"]) / 360.0)
            cx, cy = at(t, 0), at(t, 1)
            zs[i] += amp * (t / 4.0) * ((xy[i][0] - cx) * hx + (xy[i][1] - cy) * hy) / 13.0
    pts = [(xy[i][0], xy[i][1], zs[i], rad[i]) for i in range(n)]
    turn_of = [(phi[i] - S["phi0"]) / 360.0 for i in range(n)]
    levels = []
    for lv in range(3 if S.get("top") else int(turn_of[-1]) + 1):
        idx = [j for j in range(n) if lv + 0.45 <= turn_of[j] <= lv + 1.0]
        if len(idx) < 4:
            break
        c = (at(lv + 0.5, 0), at(lv + 0.5, 1))
        levels.append((min(math.hypot(xy[j][0] - c[0], xy[j][1] - c[1]) - 0.45 * rad[j] for j in idx), sum(zs[j] for j in idx) / len(idx), c))
        if not S.get("top"):
            cap = (min(math.hypot(xy[j][0] - c[0], xy[j][1] - c[1]) - rad[j] for j in idx), levels[-1][1], c)
    return pts, levels, cap, turn_of


class Line:
    """The centre line by its length: at(s) -> (point, tangent, up, out, radius). hint(i, tangent) -> the way the
    body's back looks at point i (default straight up): the frame's `up` is that, squared to the tangent."""

    def __init__(self, pts, hint=None):
        self.p = [Vector(q[:3]) for q in pts]
        self.r = [q[3] for q in pts]
        self.s = [0.0]
        for a, b in zip(self.p[:-1], self.p[1:]):
            self.s.append(self.s[-1] + (b - a).length)
        self.length = self.s[-1]
        self.up = []
        prev = Vector((0, 0, 1))
        for i in range(len(self.p)):
            t = (self.p[min(i + 1, len(self.p) - 1)] - self.p[max(i - 1, 0)]).normalized()
            h = Vector(hint(i, t)) if hint else Vector((0, 0, 1))
            n = h - t * t.dot(h)
            if n.length < 0.12:                            # (straight up: keep the frame it had)
                n = prev - t * prev.dot(t)
            n.normalize()
            prev = n
            self.up.append(n)

    def index(self, s):
        s = min(max(s, 0.0), self.length)
        lo, hi = 0, len(self.s) - 2
        while lo < hi:
            mid = (lo + hi + 1) // 2
            if self.s[mid] <= s:
                lo = mid
            else:
                hi = mid - 1
        f = (s - self.s[lo]) / max(1e-9, self.s[lo + 1] - self.s[lo])
        return lo, f

    def at(self, s):
        i, f = self.index(s)
        p = self.p[i].lerp(self.p[i + 1], f)
        t = (self.p[i + 1] - self.p[i]).normalized()
        n = self.up[i].lerp(self.up[i + 1], f)
        n = (n - t * n.dot(t)).normalized()
        return p, t, n, t.cross(n), self.r[i] + (self.r[i + 1] - self.r[i]) * f


# ------------------------------------------------------------------------------------------------
# The body's section, straps round it, ballast for the simplified model


def ring_at(line, s, B, k=1.0):
    """The body's section at length s along the line, x k: B["segs"] points from the belly line round (the hood's
    spread and the back's keel as body() builds them)."""
    segs = B["segs"]
    half = segs // 2
    hd = sorted(B.get("hood") or ())
    p, t, n, b, r = line.at(s)
    kw = kh = 1.0
    d = line.length - s
    if len(hd) > 1 and d < hd[-1][0]:
        kw, kh = curve([(q[0], q[1]) for q in hd])(d), curve([(q[0], q[2]) for q in hd])(d)
    out = []
    for i in range(segs):
        a = 2 * math.pi * i / segs
        kr = k * (1.0 + (B["ridge"] if i == half and k == 1.0 else 0.0))
        out.append(p + (-n * (math.cos(a) * kh) + b * (math.sin(a) * kw)) * (r * kr))
    return out


def strap(name, line, s, width, B, material, k=1.07, part=None, rows=2):
    """A band round the body at s: a sleeve `width` px long standing k x the body's radius (a strap; thin and proud
    with a larger k: its edge). part = (first, last) of the ring's vertices: only that arc (the half of a coil that
    is seen; a torn strap)."""
    segs = B["segs"]
    rows = [ring_at(line, s + width * (q / rows - 0.5), B, k) for q in range(rows + 1)]
    inner = [ring_at(line, s + d, B, 1.0) for d in (-width / 2, width / 2)]
    idx = range(segs) if part is None else range(part[0], part[1])
    bm = bmesh.new()
    for i in idx:
        j = (i + 1) % segs
        for a, b in zip(rows[:-1], rows[1:]):
            bm.faces.new([bm.verts.new(tuple(q)) for q in (a[i], a[j], b[j], b[i])])
        for e, (row, base) in enumerate(((rows[0], inner[0]), (rows[-1], inner[1]))):       # its two edges, down to the body
            q = (row[i], row[j], base[j], base[i])
            bm.faces.new([bm.verts.new(tuple(v)) for v in (q if e else q[::-1])])
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    o = new_obj(name, bm, material)
    c = line.at(s)[0]
    t = line.at(s)[1]
    for p in o.data.polygons:                              # (an open sleeve: the normals look away from the centre line)
        rad = Vector(p.center) - c
        rad = rad - t * rad.dot(t)
        ref = rad if abs(Vector(p.normal).dot(t)) < 0.7 else t * (1.0 if (Vector(p.center) - c).dot(t) > 0 else -1.0)
        if Vector(p.normal).dot(ref) < 0:
            p.flip()
    return o


def ballast(name, c, normal, n=9, size=0.4, material="ob_mouth"):
    """A tiny flat grid of n x n quads at c (hidden inside its node's part). The simplified model
    (reimagined_kit.export_lod) thins EVERY node's mesh to a third by collapsing its cheapest edges first - in a
    small node of its own (an eye, the hall's lights) that wrecks the shape. A flat grid's edges cost nothing, so
    they go first and the node's real faces stay."""
    nn, u, v = frame(normal, (0.0, 0.0, 1.0) if abs(Vector(normal).normalized().z) < 0.9 else (1.0, 0.0, 0.0))
    c = Vector(c)
    bm = bmesh.new()
    vs = [[bm.verts.new(tuple(c + u * (size * (i / n - 0.5)) + v * (size * (j / n - 0.5)))) for j in range(n + 1)] for i in range(n + 1)]
    for i in range(n):
        for j in range(n):
            bm.faces.new([vs[i][j], vs[i + 1][j], vs[i + 1][j + 1], vs[i][j + 1]])
    return new_obj(name, bm, material)


# ------------------------------------------------------------------------------------------------
# The body: a smooth tube; its scales are drawn by the surface pass


def body(name, line, hidden, B, mats):
    """line = the centre line (Line), hidden(s) -> True where the body's inner half is never seen (the lower turns
    of the pile: only the outer arc is built there). A ring of B["segs"] vertices every B["ring"] px (smooth: the
    node is shaded smooth below 32 deg); B["ridge"] = a low keel along the back (of the radius); the B["belly"]
    vertices either side of the belly line are the belly band (mats[1]: wide plates), the rest mats[0]. hand -1: the
    pile winds clockwise (the outer arc is the ring's other half). hood = ((px before the head, wide, high), ...):
    the section's size sideways / upright there, x the radius (the neck spreads into a hood behind the skull).
    Every face corner carries "scale_uv" = (the length along the body / B["scale"][0], the way round in scales -
    B["scale"][1] of them -, 1): the house's surface pass draws the scales, their grooves and the belly's plates
    with it (small scales cost no triangles, and the body stays round). -> [objects] (two: scales, belly)"""
    segs = B["segs"]
    half = segs // 2
    nring = max(2, int(round(line.length / B["ring"])))
    ds = line.length / nring
    l0, n_round = B["scale"]

    def ring(s):
        return ring_at(line, s, B)
    bms = [bmesh.new() for _ in mats[:2]]
    lay = [bm.loops.layers.float_vector.new("scale_uv") for bm in bms]

    def face(m, pts, uvs):
        f = bms[m].faces.new([bms[m].verts.new(tuple(q)) for q in pts])
        for lp, uv in zip(f.loops, uvs):
            lp[lay[m]] = (uv[0], uv[1], 1.0)
    # which of the ring's vertices exist: all, or the outer arc from just under the flank to past the top
    arc = set(range(1, half + 3))
    if B.get("hand", 1) < 0:
        arc = set((segs - i) % segs for i in arc)
    prev, shown_prev, s_prev = None, None, 0.0
    for j in range(nring + 1):
        s = j * ds
        cur = ring(s)
        shown = arc if hidden(s) else set(range(segs))
        if prev is not None:
            for i in range(segs):
                k = (i + 1) % segs
                if not (i in shown and k in shown and i in shown_prev and k in shown_prev):
                    continue
                m = 1 if max(min(i, segs - i), min(k, segs - k)) <= B["belly"] else 0
                v0, v1 = i * n_round / segs, (i + 1) * n_round / segs
                face(m, (prev[i], prev[k], cur[k], cur[i]), ((s_prev / l0, v0), (s_prev / l0, v1), (s / l0, v1), (s / l0, v0)))
        else:                                              # the tail's tip
            tip = line.at(0.0)[0] - line.at(0.0)[1] * (line.r[0] * 1.6)
            for i in range(segs):
                k = (i + 1) % segs
                v0, v1 = i * n_round / segs, (i + 1) * n_round / segs
                face(0, (tip, cur[k], cur[i]), ((-0.5, (v0 + v1) / 2), (0.0, v1), (0.0, v0)))
        prev, shown_prev, s_prev = cur, shown, s
    out = []
    for m, (bm, mat) in enumerate(zip(bms, mats)):
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
        o = new_obj(f"{name}_{m}", bm, mat)
        for p in o.data.polygons:                          # (open sheets: the normals look away from the centre line)
            c = Vector(p.center)
            q = min(range(0, len(line.p) - 1, 2), key=lambda k: (line.p[k] - c).length_squared)
            t = (line.p[q + 1] - line.p[q]).normalized()
            rad = c - line.p[q]
            rad = rad - t * rad.dot(t)
            if Vector(p.normal).dot(rad) < 0:
                p.flip()
        out.append(o)
    return out


# ------------------------------------------------------------------------------------------------
# The head


class Skull:
    """The upper head's surface: S(f, q, lift) with f 0 (the back of the skull) .. 1 (the snout's tip) and q from the
    crown's middle line (0) down a side to the lip (+-1; + = the head's right). D = px per unit of f."""
    Q = (0.0, 0.17, 0.33, 0.62, 0.86, 1.0)                 # the section's points: middle, crown, brow line, cheek, over the lip, lip

    def __init__(self, base, d, side, up, H):
        self.base, self.d, self.side, self.up, self.H = Vector(base), d, side, up, H
        self.D = H["length"]
        self.W, self.T, self.L = curve(H["width"]), curve(H["top"]), curve(H["lip"])
        self.cw = curve(H["crown"])

    def section(self, f):
        w, t, lip, cw = self.W(f), self.T(f), self.L(f), self.cw(f)
        return [(0.0, t), (0.52 * cw * w, t - 0.06 * t), (cw * w, t - 0.14 * t), (w, lip + 0.52 * (t - lip)), (0.985 * w, lip + 0.16 * (t - lip)), (0.95 * w, lip)]

    def local(self, f, q):
        sec = self.section(f)
        a = min(abs(q), 1.0)
        i = max(k for k in range(len(self.Q) - 1) if self.Q[k] <= a)
        g = (a - self.Q[i]) / (self.Q[i + 1] - self.Q[i])
        x = sec[i][0] + (sec[i + 1][0] - sec[i][0]) * g
        y = sec[i][1] + (sec[i + 1][1] - sec[i][1]) * g
        return (x if q >= 0 else -x), y

    def world(self, f, x, y):
        return self.base + self.d * (f * self.D) + self.side * x + self.up * y

    def N(self, f, q):
        e = 0.012
        f0, f1 = max(-0.05, f - e), min(1.0, f + e)
        p = lambda ff, qq: self.world(ff, *self.local(ff, qq))
        n = (p(f1, q) - p(f0, q)).cross(p(f, q + e) - p(f, q - e))
        if n.length < 1e-9:
            return self.up.copy()
        n.normalize()
        return n if n.dot(p(f, q) - self.world(f, 0.0, 0.5 * self.L(f))) > 0 else -n

    def S(self, f, q, lift=0.0):
        p = self.world(f, *self.local(f, q))
        return p + self.N(f, q) * lift if lift else p


class Jaw(Skull):
    """The lower jaw: q from its lip (0) down the side to the keel under the chin (+-1)."""
    Q = (0.0, 0.2, 0.5, 0.8, 1.0)

    def __init__(self, base, d, side, up, H):
        Skull.__init__(self, base, d, side, up, H)
        self.G, self.B = curve(H["gape"]), curve(H["chin"])

    def section(self, f):
        w = self.W(min(f, self.H["jaw_end"])) * self.H["jaw_narrow"] * (1.0 if f < self.H["jaw_end"] - 0.06 else max(0.25, (self.H["jaw_end"] - f) / 0.06) ** 0.6)
        lip, bot = self.L(f) - self.G(f), self.B(f)
        return [(0.94 * w, lip), (w, lip - 0.22 * (lip - bot)), (0.9 * w, lip - 0.62 * (lip - bot)), (0.5 * w, bot + 0.06 * (lip - bot)), (0.0, bot)]

    def N(self, f, q):
        e = 0.012
        f0, f1 = max(-0.05, f - e), min(self.H["jaw_end"], f + e)
        p = lambda ff, qq: self.world(ff, *self.local(ff, qq))
        n = (p(f1, q) - p(f0, q)).cross(p(f, min(1.0, q + e)) - p(f, max(-1.0, q - e)))
        if n.length < 1e-9:
            return -self.up
        n.normalize()
        return n if n.dot(p(f, q) - self.world(f, 0.0, self.L(f) - 0.5)) > 0 else -n


def head(main, moving, base, d, H, log=None):
    """The head at `base` (the back of the skull) looking along d. H = the head's numbers (reimagined_barracks_ordos_v3
    HEAD). Parts into main, the eyes into moving (nodes eye_0 left, eye_1 right)."""
    d = Vector(d).normalized()
    side = d.cross(Vector((0, 0, 1))).normalized()         # the head's right
    up = side.cross(d).normalized()
    sk, jw = Skull(base, d, side, up, H), Jaw(base, d, side, up, H)
    L = H["length"]
    fs = H["stations"]
    # ---- the skull and the jaw: lofts through their sections
    def loft(name, sh, stations, material, close_under):
        rings = []
        for f in stations:
            sec = sh.section(f)
            ring = [sh.world(f, x, y) for (x, y) in sec]
            if close_under:                                # the skull: closed across under the lips (the palate)
                lip = sec[-1]
                ring += [sh.world(f, 0.55 * lip[0], lip[1] - 0.25), sh.world(f, -0.55 * lip[0], lip[1] - 0.25)]
            else:                                          # the jaw: closed across its top (the mouth's floor)
                ring = [sh.world(f, 0.0, sec[0][1] + 0.12)] + ring
            mirror = [sh.world(f, -x, y) for (x, y) in (sec[::-1] if close_under else sec[-2::-1])]
            if close_under:
                mirror = mirror[:-1]                       # (the crown's middle point once)
            rings.append([tuple(p) for p in ring + mirror])
        bm = bmesh.new()
        rings_solid(bm, rings)
        return new_obj(name, bm, material)
    main.append(loft("serpent_skull", sk, fs, "ob_gold", True))
    main.append(loft("serpent_jaw", jw, [f for f in fs if f <= H["jaw_end"]], "ob_gold_pale", False))
    # ---- the mouth: dark between the lips, from the jaw's hinge to the snout
    hinge = H["hinge"]
    rings = []
    for f in [hinge + (H["jaw_end"] - hinge) * k / 8 for k in range(9)]:
        w = sk.W(f) * 0.9
        y0, y1 = sk.L(f) - jw.G(f) - 0.05, sk.L(f) + 0.05
        rings.append([tuple(sk.world(f, x, y)) for (x, y) in ((-w, y0), (w, y0), (w, y1), (-w, y1))])
    bm = bmesh.new()
    rings_solid(bm, rings)
    main.append(new_obj("serpent_mouth", bm, "ob_mouth"))
    # ---- the head plates (BC.plate on the skull / the jaw: proud, with joints)
    n_pl = 0
    for (sh, plates) in ((sk, H["plates"]), (jw, H["jaw_plates"])):
        for (tag, f0, f1, q0, q1, lift, thick, mat, both) in plates:
            for sgn in ((1, -1) if both else (1,)):
                a0, a1 = (q0, q1) if sgn > 0 else (-q1, -q0)
                na = max(1, min(4, round(abs(q1 - q0) / 0.16)))
                nt = max(1, min(4, round(abs(f1 - f0) / 0.09)))
                main.append(BC.plate(f"serpent_{tag}{'' if sgn > 0 else '_l'}", sh, f0, f1, a0, a1, lift, thick, mat, na=na, nt=nt, gap=H["joint"]))
                n_pl += 1
    # ---- the brow ridges: a wedge over each eye, standing out past the brow line (it shades the socket)
    f0, f1, q_b, out, drop = H["brow"]
    for i, sgn in enumerate((-1, 1)):
        rings = []
        for k in range(7):
            f = f0 + (f1 - f0) * k / 6
            g = math.sin(math.pi * k / 6) ** 0.6           # thickest over the eye, tapering to both ends
            p = sk.S(f, sgn * q_b)
            n = sk.N(f, sgn * q_b)
            o = (side * sgn - up * 0.12).normalized()
            rings.append([tuple(p - o * 1.2 - n * 0.25), tuple(p + o * (out * g) - up * (drop * g)), tuple(p + o * (out * g) - up * (drop * g) + n * (0.22 + 0.33 * g)),
                          tuple(p - o * 0.2 + n * (0.25 + 0.55 * g)), tuple(p - o * 1.2 + n * (0.12 + 0.2 * g))])
        bm = bmesh.new()
        rings_solid(bm, rings)
        main.append(new_obj(f"serpent_brow{i}", bm, "ob_gold"))
    # ---- the eyes: a sunk socket, a cut stone with a slit pupil (a node of its own), a gold lid over it
    fe, qe, er, eh = H["eye"]
    for i, sgn in enumerate((-1, 1)):                      # 0 = the left eye
        p, n = sk.S(fe, sgn * qe), sk.N(fe, sgn * qe)
        ax = (n + d * H.get("eye_fwd", 0.10) + up * H.get("eye_up", 0.06)).normalized()
        c = p - ax * H.get("eye_sink", 0.55)
        main.append(revolve(f"serpent_socket{i}", c, ax, [(0.0, -0.3), (er + 0.55, -0.3), (er + 0.55, 0.36), (er + 0.3, 0.42), (er + 0.12, 0.12), (0.0, 0.1)],
                            "ob_gold_dk", 16, hint=up))
        main.append(revolve(f"serpent_lid{i}", c, ax, [(er + 0.05, 0.3), (er + 0.62, 0.3), (er + 0.62, 0.8), (er + 0.05, 0.98)], "ob_gold", 12, hint=up, arc=(-68.0, 68.0)))
        main.append(revolve(f"serpent_lid_low{i}", c, ax, [(er + 0.05, 0.3), (er + 0.5, 0.3), (er + 0.5, 0.62), (er + 0.05, 0.72)], "ob_gold", 10, hint=up, arc=(118.0, 242.0)))
        gem = cut_gem(f"eye{i}", (0.0, 0.0, 0.0), ax, er, er, eh, H["eye_mats"], hint=up, tiers=((0.82, 0.55), (0.5, 1.0)), girdle=0.1)
        # the slit pupil: a thin dark blade through the stone, its edge just proud of the facets, standing upright
        nn, uu, vv = frame(ax, up)
        prof = [(1.0, 0.0), (1.0, 0.1), (0.82, 0.1 + 0.9 * 0.55), (0.5, 1.0)]
        edge = [(-k * er * 0.955, h * eh + 0.03) for (k, h) in prof[::-1]] + [(k * er * 0.955, h * eh + 0.03) for (k, h) in prof]
        bm = bmesh.new()
        rings_solid(bm, [[tuple(uu * a + nn * h + vv * t) for (a, h) in edge] for t in (-H["pupil"], H["pupil"])])
        gem.append(new_obj(f"eye{i}_pupil", bm, "ob_pupil"))
        gem.append(ballast(f"eye{i}_ballast", -ax * 1.7, ax, 9))      # (inside the skull: keeps the stone whole in the simplified model)
        moving.append((gem, f"eye_{i}", tuple(c + ax * 0.1), None))
    # ---- the nostrils: a dark pit in a low rim on either side of the snout
    fn, qn = H["nostril"]
    for i, sgn in enumerate((-1, 1)):
        p, n = sk.S(fn, sgn * qn), sk.N(fn, sgn * qn)
        ax = (n + d * 0.35).normalized()
        main.append(revolve(f"serpent_nostril{i}", p - ax * 0.12, ax, [(0.0, 0.0), (0.62, 0.0), (0.62, 0.3), (0.42, 0.34), (0.36, 0.1), (0.0, 0.08)], "ob_gold_dk", 8, hint=up))
        main.append(revolve(f"serpent_nostril_pit{i}", p - ax * 0.1, ax, [(0.0, 0.0), (0.36, 0.0), (0.36, 0.2), (0.0, 0.2)], "ob_mouth", 8, hint=up))
    if log:
        tip = sk.world(1.0, 0.0, sk.T(1.0) * 0.4)
        log(f"serpent head: {L:g} px long, {2 * max(sk.W(f) for f in fs):.1f} wide, {max(sk.T(f) for f in fs) - min(jw.B(f) for f in fs if f <= H['jaw_end']):.1f} high, "
            f"{n_pl} plates; the snout at ({tip.x:.1f}, {tip.y:.1f}, {tip.z:.1f}), heading {math.degrees(math.atan2(d.y, d.x)) % 360:.0f} deg, "
            f"{math.degrees(math.asin(d.z)):.1f} deg up")
    return sk, jw
