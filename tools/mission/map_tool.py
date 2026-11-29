#!/usr/bin/env python3
"""Map layout spec <-> Dune 2000 .MAP for OpenD2K's own missions (campaigns/).

    map_tool.py build  SPEC.map.txt [OUT.MAP] [--png FILE]   layout -> .MAP (next to the spec)
    map_tool.py check  FILE.MAP [--mis FILE.MIS | --tileset NAME ATR] [--stage N] [--spec SPEC]
    map_tool.py render FILE.MAP OUT.png [--scale S] [--tileset NAME ATR]
    map_tool.py stats  [--stage N]        the same measurements for the player's original maps
    map_tool.py pieces                    the cliff grammar read from the player's maps (debug)

Run with the project venv (`.venv/bin/python -I`, Pillow for pictures). Needs the player's game
data (D2K_DATA or game/Dune 2000/data): tile attributes, the tileset picture and the original
maps as the reference for which tiles fit together (tile_rules.py). A map built here is our own
arrangement of the player's tiles; no part of an original map's grid is copied.

The layout spec is hand written: where the plateaus, cliffs, passes and spice fields are. The
tool adds the detail - rough plateau edges, tile variants, border and cliff pieces that join -
from a seed, so a spec always gives the same map. One statement per line, '#' starts a comment,
coordinates are cells (x,y from the top left):

    size W H
    tileset NAME TILEATR             e.g. BLOXBASE TILEATR2 (must match the mission's .mis.txt)
    seed N
    stage N                          campaign mission number whose band `check` compares with
    rock poly X,Y X,Y ... [cliff=I,J..] [rough=A] [lobes=A] [bays=A] [open=I,J..]
                                     a plateau; edge I runs from vertex I to I+1; cliff edges get
                                     a cliff line (rock inside, sand outside), the other edges a
                                     rough border. The outline is bent at three scales: `lobes`
                                     (cells; whole stretches of the outline move in or out and
                                     the cliff lines move with them), `bays` (how deep the odd
                                     notch cuts in) and `rough` (the fringe, which is ragged in
                                     some stretches and nearly straight in others). Vertices may
                                     lie outside the map (a mass that comes in over the edge); a
                                     cliff line that leaves the map ends open there. `open` =
                                     cliff ends at these vertices without an end piece.
                                     `tail=V:X,Y;X,Y[/V:...]`: the cliff run that starts or ends
                                     at vertex V goes on into the sand through these points (a
                                     cliff line that bounds a plateau and then cuts the desert).
    rock ridge X,Y X,Y ... width=W [rough=A] [lobes=A]
                                     a neck or spine of rock along a line (joins plateaus)
    rock blob CX,CY RX,RY [rough=A]  an oval plateau
    sand poly ... | sand blob ... | sand ridge ... width=W
                                     cut sand out of the plateaus above it (a pass, a corridor)
    ramp X,Y [r=2]                   a way up: plateau cliff lines stop within r cells of it
    cliff X,Y X,Y ... [open=start|end|both] [wiggle=A]
                                     a cliff line in the sand; it meanders by `wiggle` cells
                                     around the line written here (default 1)
    dunes blob CX,CY RX,RY | dunes poly ...
    spice X,Y [X,Y ...] R [thick=R2] [core=X,Y;X,Y..|all]
                                     a spice field R cells to either side of a point or a line,
                                     uneven in width, with a thick core of radius R2 around the
                                     `core` line (default: a skewed part of the field's line;
                                     `all`: the whole line)
    spice box X,Y X,Y [X,Y X,Y ...] [fringe=F] [thick=0]
                                     an angular field: every pair of corners is a block of thick
                                     spice (thick=0: of thin spice), with a border of thin spice
                                     F cells wide (default 1) that is a cell wider in stretches.
                                     Blocks that touch or overlap make the stepped fields of
                                     the later original maps
    bloom X,Y [kind=45]              spice bloom;   worm X,Y   sandworm start
    blooms N                         N more spice blooms, placed by the tool on open sand 2.5-9 cells from the
                                     spice, away from bases and objects (the originals have 1.1-2.5 per 1000 cells)
    decor sand=N rock=N              scattered single-tile decorations
    base SIDE X,Y                    a base centre, for the checker (reachability, distances)
    building SIDE GROUP X,Y          pre-placed objects by TILEDATA side and Templates.bin group
    unit SIDE GROUP X,Y              name (construction_yard, wind_trap, trike, ...)
"""
import collections
import math
import os
import random
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import d2kmap as D  # noqa: E402
import tile_rules as TR  # noqa: E402

EDGE_KEYS = {(1, 0, 0, 0): "3", (0, 1, 0, 0): "C", (0, 0, 1, 0): "E", (0, 0, 0, 1): "D",
             (1, 0, 1, 0): "1", (1, 0, 0, 1): "5", (0, 1, 1, 0): "Z", (0, 1, 0, 1): "B"}


# ---------------------------------------------------------------- geometry

def seg_dist(px, py, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay
    L = dx * dx + dy * dy
    t = 0 if L == 0 else max(0, min(1, ((px - ax) * dx + (py - ay) * dy) / L))
    return math.hypot(px - ax - t * dx, py - ay - t * dy)


def poly_dist(px, py, pts):
    """Distance to an open polyline (or a single point)."""
    if len(pts) == 1:
        return math.hypot(px - pts[0][0], py - pts[0][1])
    return min(seg_dist(px, py, *pts[i], *pts[i + 1]) for i in range(len(pts) - 1))


def densify(pts, step=1.0):
    out = []
    for i in range(len(pts) - 1):
        (ax, ay), (bx, by) = pts[i], pts[i + 1]
        k = max(1, int(math.ceil(math.hypot(bx - ax, by - ay) / step)))
        out += [(ax + (bx - ax) * j / k, ay + (by - ay) * j / k) for j in range(k)]
    out.append(pts[-1])
    return out


def in_poly(px, py, pts):
    inside = False
    n = len(pts)
    for i in range(n):
        ax, ay = pts[i]
        bx, by = pts[(i + 1) % n]
        if (ay > py) != (by > py) and px < ax + (py - ay) * (bx - ax) / (by - ay):
            inside = not inside
    return inside


class Noise:
    """Smooth value noise in -1..1 (defined a little beyond the map; clamped further out)."""
    PAD = 24.0

    def __init__(self, rng, w, h, cell=4.0):
        self.cell = cell
        self.gw, self.gh = int((w + 2 * self.PAD) / cell) + 3, int((h + 2 * self.PAD) / cell) + 3
        self.g = [[rng.uniform(-1, 1) for _ in range(self.gw)] for _ in range(self.gh)]

    def at(self, x, y):
        fx = min(max((x + self.PAD) / self.cell, 0.0), self.gw - 2.001)
        fy = min(max((y + self.PAD) / self.cell, 0.0), self.gh - 2.001)
        ix, iy = int(fx), int(fy)
        tx, ty = fx - ix, fy - iy
        tx, ty = tx * tx * (3 - 2 * tx), ty * ty * (3 - 2 * ty)
        g = self.g
        a = g[iy][ix] * (1 - tx) + g[iy][ix + 1] * tx
        b = g[iy + 1][ix] * (1 - tx) + g[iy + 1][ix + 1] * tx
        return a * (1 - ty) + b * ty


class Shape:
    def __init__(self, kind, form, pts, opts):
        self.kind, self.form, self.pts, self.opts = kind, form, pts, opts
        self.cliff = [int(a) for a in opts.get("cliff", "").split(",") if a != ""]
        self.open = [int(a) for a in opts.get("open", "").split(",") if a != ""]
        self.rough = float(opts.get("rough", 1.5))
        self.lobes = float(opts.get("lobes", 2.4 if form != "blob" else 1.0))
        self.bays = float(opts.get("bays", 1.0))
        self.width = float(opts.get("width", 4.0))
        self.tails = {}       # vertex -> points of the cliff's continuation into the sand
        for item in opts.get("tail", "").split("/"):
            if item:
                v, pts = item.split(":")
                self.tails[int(v)] = [tuple(float(c) for c in a.split(",")) for a in pts.split(";")]

    def sd(self, x, y):
        """Signed distance in cells, positive inside (approximate for blobs)."""
        if self.form == "blob":
            (cx, cy), (rx, ry) = self.pts
            return (1 - math.hypot((x - cx) / rx, (y - cy) / ry)) * min(rx, ry)
        if self.form == "ridge":
            return self.width / 2.0 - poly_dist(x, y, self.pts)
        n = len(self.pts)
        d = min(seg_dist(x, y, *self.pts[i], *self.pts[(i + 1) % n]) for i in range(n))
        return d if in_poly(x, y, self.pts) else -d

    def cliff_dist(self, x, y):
        if self.form != "poly" or not self.cliff:
            return 99.0
        n = len(self.pts)
        return min(seg_dist(x, y, *self.pts[i], *self.pts[(i + 1) % n]) for i in self.cliff)

    def cliff_runs(self):
        """[(points, open_start, open_end, first vertex, last vertex)] - merged runs of cliff
        edges, moved one cell inside."""
        if self.form != "poly" or not self.cliff:
            return []
        n = len(self.pts)
        flag = [i in self.cliff for i in range(n)]
        if all(flag):
            starts = [0]
        else:
            starts = [i for i in range(n) if flag[i] and not flag[i - 1]]
        runs = []
        for s in starts:
            idx = [s]
            i = s
            while flag[i % n] and len(idx) <= n:
                i += 1
                idx.append(i % n)
            pts = []
            for k, vi in enumerate(idx):
                # inward normal: mean of the normals of the run's edges at this vertex
                nx = ny = 0.0
                for e in ([idx[k - 1]] if k > 0 else []) + ([vi] if k < len(idx) - 1 else []):
                    ax, ay = self.pts[e]
                    bx, by = self.pts[(e + 1) % n]
                    ex, ey = bx - ax, by - ay
                    L = math.hypot(ex, ey) or 1
                    px, py = -ey / L, ex / L
                    mx, my = (ax + bx) / 2, (ay + by) / 2
                    if not in_poly(mx + px * 0.3, my + py * 0.3, self.pts):
                        px, py = -px, -py
                    nx, ny = nx + px, ny + py
                L = math.hypot(nx, ny) or 1
                pts.append((self.pts[vi][0] + nx / L, self.pts[vi][1] + ny / L))
            runs.append((pts, idx[0] in self.open, idx[-1] in self.open, idx[0], idx[-1]))
        return runs


# ---------------------------------------------------------------- the spec

class Spec:
    def __init__(self, path):
        self.path = path
        self.w = self.h = 0
        self.tileset, self.tileatr = "BLOXBASE", "TILEATR2"
        self.seed, self.stage = 1, 0
        self.shapes, self.ridges, self.dunes, self.spice, self.ramps = [], [], [], [], []
        self.spice_boxes = []
        self.blooms, self.worms, self.bases, self.objects = [], [], [], []
        self.bloom_count = 0
        self.decor = {"sand": 0, "rock": 0}
        for ln, line in enumerate(open(path, encoding="utf-8"), 1):
            line = line.split("#", 1)[0].strip()
            if not line:
                continue
            try:
                self._line(line.split())
            except (ValueError, IndexError) as e:
                raise SystemExit("%s:%d: %s (%s)" % (path, ln, line, e))
        if not self.w:
            raise SystemExit(path + ": no size")

    @staticmethod
    def _split(words):
        pts, opts = [], {}
        for w in words:
            if "=" in w:
                k, v = w.split("=", 1)
                opts[k] = v
            else:
                a, b = w.split(",")
                pts.append((float(a), float(b)))
        return pts, opts

    def _line(self, w):
        k = w[0]
        if k == "size":
            self.w, self.h = int(w[1]), int(w[2])
        elif k == "tileset":
            self.tileset, self.tileatr = w[1].upper(), w[2].upper()
        elif k == "seed":
            self.seed = int(w[1])
        elif k == "stage":
            self.stage = int(w[1])
        elif k in ("rock", "sand", "dunes"):
            pts, opts = self._split(w[2:])
            if w[1] not in ("poly", "blob", "ridge") or (w[1] == "blob" and len(pts) != 2) or \
                    (w[1] == "poly" and len(pts) < 3) or (w[1] == "ridge" and (len(pts) < 2 or k == "dunes")):
                raise ValueError("poly needs 3+ points, blob a centre and radii, ridge 2+ points")
            (self.dunes if k == "dunes" else self.shapes).append(Shape(k, w[1], pts, opts))
        elif k == "cliff":
            pts, opts = self._split(w[1:])
            self.ridges.append((pts, opts.get("open", ""), float(opts.get("wiggle", 1.0))))
        elif k == "ramp":
            pts, opts = self._split(w[1:])
            self.ramps.append((pts[0][0], pts[0][1], float(opts.get("r", 2.0))))
        elif k == "spice" and w[1] == "box":
            pts, opts = self._split(w[2:])
            if not pts or len(pts) % 2:
                raise ValueError("spice box needs pairs of corners")
            rects = [(int(min(a[0], b[0])), int(min(a[1], b[1])), int(max(a[0], b[0])), int(max(a[1], b[1])))
                     for a, b in zip(pts[::2], pts[1::2])]
            self.spice_boxes.append((rects, int(opts.get("fringe", 1)), opts.get("thick", "1") != "0"))
        elif k == "spice":
            radius = [a for a in w[1:] if "," not in a and "=" not in a]
            pts, opts = self._split([a for a in w[1:] if a not in radius])
            if len(radius) != 1 or not pts:
                raise ValueError("spice needs points and one radius")
            core = None
            if opts.get("core") == "all":
                core = pts
            elif "core" in opts:
                core = [tuple(float(v) for v in a.split(",")) for a in opts["core"].split(";")]
            self.spice.append((pts, float(radius[0]), float(opts.get("thick", 0)), core))
        elif k == "bloom":
            pts, opts = self._split(w[1:])
            self.blooms.append((int(pts[0][0]), int(pts[0][1]), int(opts.get("kind", 45))))
        elif k == "blooms":
            self.bloom_count = int(w[1])                 # auto-placed blooms (see Builder.objects)
        elif k == "worm":
            pts, _ = self._split(w[1:])
            self.worms.append((int(pts[0][0]), int(pts[0][1])))
        elif k == "decor":
            _, opts = self._split(w[1:])
            for a, b in opts.items():
                self.decor[a] = int(b)
        elif k == "base":
            pts, _ = self._split(w[2:])
            self.bases.append((int(w[1]), int(pts[0][0]), int(pts[0][1])))
        elif k in ("building", "unit"):
            pts, _ = self._split(w[3:])
            self.objects.append((k, int(w[1]), w[2].lower(), int(pts[0][0]), int(pts[0][1])))
        else:
            raise ValueError("unknown statement")


def group_names(data):
    """Templates.bin: unit and building group names, lower case (index = group number)."""
    with open(D.find_ci(os.path.join(data, "bin"), "Templates.bin"), "rb") as f:
        b = f.read()
    off = b.find(b"CONSTRUCTION_YARD\x00")
    if off < 3000:
        raise SystemExit("Templates.bin: group names not found")

    def table(o, n):
        out = []
        for i in range(n):
            s = b[o + i * 50:o + i * 50 + 50]
            out.append(s[:s.index(0)].decode("latin-1").lower() if 0 in s else "")
        return out
    return table(off - 3000, 60), table(off, 100)


def footprints(data):
    """Templates.bin: building group -> list of (dx, dy) cells it occupies (4x4 mask, the first
    template of the group)."""
    with open(D.find_ci(os.path.join(data, "bin"), "Templates.bin"), "rb") as f:
        b = f.read()
    out = {}
    for i in range(100):
        o = 60 * 256 + i * 268
        hp, = struct.unpack_from("<I", b, o)
        mask, = struct.unpack_from("<I", b, o + 80)
        g = b[o + 136]
        if hp and mask and g not in out:
            out[g] = [(k % 4, k // 4) for k in range(16) if mask >> k & 1]
    return out


# ---------------------------------------------------------------- the builder

class Builder:
    def __init__(self, spec, rules=None, log=None):
        self.spec = spec
        self.w, self.h = spec.w, spec.h
        self.rng = random.Random(spec.seed)
        self.rules = rules or TR.Rules(tileset=spec.tileset)
        self.ts = D.Tileset(spec.tileset, spec.tileatr, self.rules.data)
        self.log = log or (lambda s: None)
        self.tile = [[None] * self.w for _ in range(self.h)]
        self.role = [[None] * self.w for _ in range(self.h)]   # ('sand',) ('rock',) ('edge', g, key) ('fixed',)
        self.special = [[0] * self.w for _ in range(self.h)]
        self.chain = {}        # cell -> group of the cliff piece on it
        self.halo = {}         # cell next to a cliff piece -> 'S' / 'R'
        self.warnings = []

    def inside(self, x, y):
        return 0 <= x < self.w and 0 <= y < self.h

    # ---- cliffs

    def route(self, group, pts, open_start, open_end, sd=None, phases=None):
        """A chain of cliff pieces along the polyline: [(piece, x, y)] or None.
        `phases` = [(group, point where this part ends), ...] for a line that changes between a
        plateau's cliff and a cliff in the sand (through one of the joint pieces); the last
        part runs to the end of the line."""
        R = self.rules
        samples = []
        for i in range(len(pts) - 1):
            (ax, ay), (bx, by) = pts[i], pts[i + 1]
            k = max(1, int(math.hypot(bx - ax, by - ay) / 0.5))
            samples += [(ax + (bx - ax) * j / k, ay + (by - ay) * j / k) for j in range(k)]
        samples.append(pts[-1])
        n = len(samples)
        if not phases:
            phases = [(group, None)]
        group = phases[0][0]
        last = len(phases) - 1
        switch = [min(range(n), key=lambda i: math.hypot(samples[i][0] - pt[0], samples[i][1] - pt[1]))
                  for _, pt in phases[:-1]]
        twin = {}
        if last:
            for a in R.pieces:
                if a.joint and a.group <= TR.SAND_CLIFF:
                    for b in R.pieces:
                        if b is not a and b.group <= TR.SAND_CLIFF and b.group != a.group and b.tiles == a.tiles:
                            twin[a.name] = b
        pieces = [p for p in R.group(group) if p.count >= 5 and p.next and not p.joint]
        ends = set(p.name for g, _ in phases for p in R.group(g) if p.end and not p.joint)

        def nearest(cx, cy, i0):
            best, bi = 1e9, i0
            for i in range(max(0, i0 - 2), min(n, i0 + 18)):
                d = math.hypot(cx - samples[i][0], cy - samples[i][1])
                if d < best - 1e-9:
                    best, bi = d, i
            return best, bi

        def penalty(p, x, y):
            pen = 0
            for dx, dy, c in p.around:
                cx, cy = x + dx, y + dy
                if not self.inside(cx, cy):
                    continue
                if (cx, cy) in self.chain:
                    pen += 3
                if sd is not None:
                    v = sd(cx + 0.5, cy + 0.5)
                    if (c == "R" and v < 0.4) or (c == "S" and v > 1.9):
                        pen += 1
            return pen

        def free(p, x, y, used):
            if x < 0 or y < 0 or x + p.w > self.w or y + p.h > self.h:
                return False
            for c in p.cells(x, y):
                if c in used or c in self.chain or c in self.halo:
                    return False
            return True

        def border(p, x, y):
            return set(e for e, hit in (("L", x == 0), ("T", y == 0), ("R", x + p.w == self.w), ("B", y + p.h == self.h)) if hit)

        beam = []
        sx, sy = samples[0]
        for p in pieces:
            if (p.name in ends) == bool(open_start):
                continue
            for y in range(int(sy) - 3, int(sy) + 3):
                for x in range(int(sx) - 3, int(sx) + 3):
                    if not free(p, x, y, ()):
                        continue
                    dev, idx = nearest(x + p.w / 2, y + p.h / 2, 0)
                    if dev > 1.7 or idx > 4:
                        continue
                    first_edge = None
                    if open_start:      # an open end is one that runs off the map through a port
                        off = border(p, x, y) & p.ports
                        if not off:
                            continue
                        first_edge = sorted(off)[0]
                    pen = penalty(p, x, y)
                    beam.append((idx - 2 * dev - 6 * pen, self.rng.random(), p, x, y, first_edge, idx, dev, pen, None, 0))
        done = []
        for step in range(n + 4):
            if not beam:
                break
            beam.sort(key=lambda t: (-t[0], t[1]))
            beam = beam[:140]
            nxt = {}
            for node in beam:
                score, _, p, x, y, in_edge, idx, devs, pens, parent, ph = node
                used = set()
                k = node
                while k is not None:
                    used.update(k[2].cells(k[3], k[4]))
                    k = k[9]
                for q, dx, dy, cnt, e in p.next:
                    if e == in_edge or q.count < 3:
                        continue
                    if q.joint and (ph == last or q.name not in twin or phases[ph + 1][0] != twin[q.name].group):
                        continue
                    if not q.joint and q.count < 5:
                        continue
                    is_end = q.name in ends
                    if is_end and (open_end or idx < n - 1 - 10 or ph != last):
                        continue
                    qx, qy = x + dx, y + dy
                    if not free(q, qx, qy, used):
                        continue
                    dev, idx2 = nearest(qx + q.w / 2, qy + q.h / 2, idx)
                    if dev > 2.4 or idx2 < idx:
                        continue
                    ph2 = ph
                    if q.joint:
                        if abs(idx2 - switch[ph]) > 12:
                            continue
                        ph2 = ph + 1
                    elif ph != last and idx2 > switch[ph] + 12:
                        continue
                    pen = pens + penalty(q, qx, qy)
                    sc = idx2 - 2 * dev - 6 * pen - 0.2 * (step + 1) + 0.25 * math.log(cnt)
                    in2 = TR.edge_of(q, -dx, -dy, p)
                    if q.joint:
                        q = twin[q.name]      # the same tiles, read as the first piece of the next part
                    nn = (sc, self.rng.random(), q, qx, qy, in2, idx2, devs + dev, pen, node, ph2)
                    key = (q.name, qx, qy)
                    if key not in nxt or nxt[key][0] < sc:
                        nxt[key] = nn
                    at_edge = bool(border(q, qx, qy) & (q.ports - {nn[5]}))
                    if (is_end and idx2 >= n - 1 - 8) or (open_end and at_edge and idx2 >= n - 8):
                        done.append(nn)
            beam = [v for v in nxt.values() if v[2].name not in ends]
            if done and step > n // 2:
                break
        if not done:
            return None
        best = min(done, key=lambda t: (t[8], t[7] / 3.0 - t[6] * 0.1, t[1]))
        out = []
        k = best
        while k is not None:
            out.append((k[2], k[3], k[4]))
            k = k[9]
        return out[::-1]

    def stamp_chain(self, chain):
        for p, x, y in chain:
            for j in range(p.h):
                for i in range(p.w):
                    self.tile[y + j][x + i] = p.tiles[j][i]
                    self.role[y + j][x + i] = ("fixed",)
                    self.chain[(x + i, y + j)] = TR.ROCK_CLIFF if p.joint else p.group
        for p, x, y in chain:
            for dx, dy, c in p.around:
                cell = (x + dx, y + dy)
                if self.inside(*cell) and cell not in self.chain and c in "SR":
                    self.halo[cell] = c

    def split_runs(self, line, open_start, open_end):
        """Cut a plateau's cliff line where it leaves the map (it ends open there) and at the
        ramps (it ends with an end piece on either side): [(points, open_start, open_end)]."""
        w, h = self.w, self.h
        runs, cur, cur_open = [], [], open_start
        for (x, y) in line:
            out = not (0.5 <= x <= w - 0.5 and 0.5 <= y <= h - 0.5)
            gap = any(math.hypot(x - rx, y - ry) < rr for rx, ry, rr in self.spec.ramps)
            if out or gap:
                if cur:
                    runs.append((cur, cur_open, out))
                cur, cur_open = [], out
            else:
                cur.append((x, y))
        if cur:
            runs.append((cur, cur_open, open_end))
        good = []
        for pts, o1, o2 in runs:
            length = sum(math.hypot(pts[i + 1][0] - pts[i][0], pts[i + 1][1] - pts[i][1]) for i in range(len(pts) - 1))
            if length >= 5:
                good.append((pts, o1, o2))
        return good

    # ---- masks

    def regularize(self, mask, like, locked_out, locked_in=(), necks=False):
        """Make every border cell of a mask one a border tile exists for."""
        w, h = self.w, self.h
        for _ in range(60):
            changed = False
            for y in range(h):
                for x in range(w):
                    if not mask[y][x]:
                        continue
                    n, s, we, e = like(x, y - 1), like(x, y + 1), like(x - 1, y), like(x + 1, y)
                    if ((not n and not s) or (not we and not e)) and (x, y) not in locked_in:
                        mask[y][x] = False
                        changed = True
                    elif n and s and we and e:
                        miss = [(i, j) for i, j in ((-1, -1), (1, -1), (-1, 1), (1, 1)) if not like(x + i, y + j)]
                        if len(miss) >= 2:
                            for i, j in miss:
                                c = (x + i, y + j)
                                if self.inside(*c) and c not in locked_out and c not in self.chain:
                                    mask[c[1]][c[0]] = True
                                    changed = True
            # a slot one cell wide between two parts of the mask: fill it
            for y in range(h):
                for x in range(w):
                    if mask[y][x] or (x, y) in locked_out or (x, y) in self.chain:
                        continue
                    if (x > 0 and x < w - 1 and like(x - 1, y) and like(x + 1, y)) or \
                            (y > 0 and y < h - 1 and like(x, y - 1) and like(x, y + 1)):
                        mask[y][x] = True
                        changed = True
            for y in range(h - 1):
                for x in range(w - 1):
                    a, b, c, d = like(x, y), like(x + 1, y), like(x, y + 1), like(x + 1, y + 1)
                    fill = None
                    if a and d and not b and not c:
                        fill = [(x + 1, y), (x, y + 1)]
                    elif b and c and not a and not d:
                        fill = [(x, y), (x + 1, y + 1)]
                    if fill:
                        for cx, cy in fill:
                            if (cx, cy) not in locked_out and (cx, cy) not in self.chain:
                                mask[cy][cx] = True
                                changed = True
                                break
                        else:
                            for cx, cy in ((x, y), (x + 1, y), (x, y + 1), (x + 1, y + 1)):
                                if mask[cy][cx] and (cx, cy) not in locked_in:
                                    mask[cy][cx] = False
                                    changed = True
                                    break
            if necks:
                # two inner corners side by side (a notch on either side of a two-cell neck): the
                # dune borders have no such join in the original maps - fill the notches
                def inner(x, y):
                    return mask[y][x] and like(x, y - 1) and like(x, y + 1) and like(x - 1, y) and like(x + 1, y)
                for y in range(1, h - 1):
                    for x in range(1, w - 2):
                        if inner(x, y) and inner(x + 1, y):
                            for dy in (-1, 1):
                                if not like(x - 1, y + dy) and not like(x + 2, y + dy):
                                    mask[y + dy][x - 1] = mask[y + dy][x + 2] = True
                                    changed = True
                for y in range(1, h - 2):
                    for x in range(1, w - 1):
                        if inner(x, y) and inner(x, y + 1):
                            for dx in (-1, 1):
                                if not like(x + dx, y - 1) and not like(x + dx, y + 2):
                                    mask[y - 1][x + dx] = mask[y + 2][x + dx] = True
                                    changed = True
            if not changed:
                return
        self.warnings.append("mask did not settle")

    def drop_small(self, mask, least):
        seen = [[False] * self.w for _ in range(self.h)]
        for y in range(self.h):
            for x in range(self.w):
                if mask[y][x] and not seen[y][x]:
                    comp, q = [], [(x, y)]
                    seen[y][x] = True
                    while q:
                        cx, cy = q.pop()
                        comp.append((cx, cy))
                        for nx, ny in ((cx + 1, cy), (cx - 1, cy), (cx, cy + 1), (cx, cy - 1)):
                            if self.inside(nx, ny) and mask[ny][nx] and not seen[ny][nx]:
                                seen[ny][nx] = True
                                q.append((nx, ny))
                    if len(comp) < least:
                        for cx, cy in comp:
                            mask[cy][cx] = False

    def edge_key(self, like, x, y):
        miss = (int(not like(x, y - 1)), int(not like(x, y + 1)), int(not like(x - 1, y)), int(not like(x + 1, y)))
        if any(miss):
            return EDGE_KEYS.get(miss)
        d = [k for k, (i, j) in zip("FSRW", ((-1, -1), (1, -1), (-1, 1), (1, 1))) if not like(x + i, y + j)]
        if not d:
            return ""
        return d[0] if len(d) == 1 else None

    def pick(self, g, key):
        ps = [p for p in self.rules.group(g, key) if p.w == 1 and p.h == 1]
        weights = [max(1, p.count) for p in ps]
        return self.rng.choices(ps, weights)[0].tiles[0][0]

    # ---- the whole map

    def build(self):
        spec, w, h, rng = self.spec, self.w, self.h, self.rng
        noise = Noise(rng, w, h, 3.5)
        # The outline of a plateau is bent at several scales, so that it does not read as an oval
        # with an even fringe: two warps of the plane (lobes: whole stretches move, and the cliff
        # lines with them), bays (the odd deep notch), and a fringe whose strength itself varies
        # along the outline (ragged stretches next to nearly straight ones).
        big = (Noise(rng, w, h, 11.0), Noise(rng, w, h, 11.0))
        mid = (Noise(rng, w, h, 5.0), Noise(rng, w, h, 5.0))
        fine, fine2 = Noise(rng, w, h, 2.2), Noise(rng, w, h, 4.5)
        ragged, bay = Noise(rng, w, h, 8.0), Noise(rng, w, h, 6.0)

        def warp(sh, x, y):
            a, b = sh.lobes, sh.lobes * 0.4
            if not a:
                return x, y
            return (x + a * big[0].at(x, y) + b * mid[0].at(x, y), y + a * big[1].at(x, y) + b * mid[1].at(x, y))

        def unwarp(sh, x, y):
            """The point that `warp` sends to x, y (two fixed-point steps are plenty)."""
            qx, qy = x, y
            for _ in range(3):
                wx, wy = warp(sh, qx, qy)
                qx, qy = qx + x - wx, qy + y - wy
            return qx, qy

        def shape_sd(sh):
            return lambda x, y: sh.sd(*warp(sh, x, y))
        # 1. plateaus (before the cliffs: a sand ridge must not cross one)
        rock = [[False] * w for _ in range(h)]
        for sh in spec.shapes:
            for y in range(h):
                for x in range(w):
                    cx, cy = x + 0.5, y + 0.5
                    wx, wy = warp(sh, cx, cy)
                    v = sh.sd(wx, wy)
                    if abs(v) < 7:
                        calm = min(1.0, max(0.0, (sh.cliff_dist(wx, wy) - 1.5) / 3.0))
                        if any(math.hypot(cx - rx, cy - ry) < rr + 2.5 for rx, ry, rr in spec.ramps):
                            calm *= 0.3
                        rag = sh.rough * (0.3 + 1.4 * max(0.0, 0.55 + ragged.at(cx, cy)))
                        v += calm * rag * (0.75 * fine.at(cx, cy) + 0.45 * fine2.at(cx, cy))
                        b = bay.at(cx, cy)
                        if b > 0.45 and sh.kind == "rock" and v < 2.6:     # a notch from the outline, never a hole inside
                            v -= calm * sh.bays * (b - 0.45) * 9.0
                    if v > 0:
                        rock[y][x] = sh.kind == "rock"
        # 2. cliff lines
        for sh in spec.shapes:
            if sh.kind != "rock":
                continue
            for pts, o1, o2, v1, v2 in sh.cliff_runs():
                line = [unwarp(sh, *p) for p in densify(pts, 1.0)]
                runs = self.split_runs(line, o1, o2)
                for k, (run, r1, r2) in enumerate(runs):
                    # the cliff goes on into the sand at an end that has a tail
                    head = sh.tails.get(v1) if k == 0 and run[0] == line[0] and not r1 else None
                    tail = sh.tails.get(v2) if k == len(runs) - 1 and run[-1] == line[-1] and not r2 else None
                    ch = None
                    if head or tail:
                        full, phases = list(run), [(TR.ROCK_CLIFF, None)]
                        if head:
                            full = head[::-1] + full
                            phases = [(TR.SAND_CLIFF, run[0])] + phases
                        if tail:
                            full = full + tail
                            phases = phases[:-1] + [(TR.ROCK_CLIFF, run[-1]), (TR.SAND_CLIFF, None)]
                        ch = self.route(None, full, False, False, shape_sd(sh), phases)
                        if ch is None:
                            self.warnings.append("cliff with a tail: no joint found near %s, the tail is left out" % (
                                ["%.0f,%.0f" % p for p in (run[0], run[-1])],))
                    if ch is None:
                        ch = self.route(TR.ROCK_CLIFF, run, r1, r2, shape_sd(sh))
                    if ch is None:
                        self.warnings.append("no cliff route along %s" % (["%.0f,%.0f" % p for p in (run[0], run[-1])],))
                        continue
                    self.stamp_chain(ch)
        wig = (Noise(rng, w, h, 6.0), Noise(rng, w, h, 6.0))
        for pts, op, wiggle in spec.ridges:
            line = [(x + wiggle * wig[0].at(x, y), y + wiggle * wig[1].at(x, y)) for x, y in densify(pts, 1.5)]
            line[0], line[-1] = pts[0], pts[-1]
            ch = self.route(TR.SAND_CLIFF, line, op in ("start", "both"), op in ("end", "both"))
            if ch is None:
                self.warnings.append("no ridge route along %s" % (["%.0f,%.0f" % p for p in pts],))
                continue
            self.stamp_chain(ch)
        # Steps 3-5 as a function of a few single cells set to sand or rock by hand: where a
        # plateau's border meets a cliff piece in a way no original map has (a piece's profile is
        # only what the originals have next to it most of the time), cells around the bad join are
        # switched one at a time, and a switch is kept when it leaves fewer unknown joins.
        rock0 = rock

        def borders(extra_s, extra_r):
            # 3. plateaus meet their cliffs
            self.rng = rng = random.Random(spec.seed * 31 + 5)
            rock = [row[:] for row in rock0]
            force_s = (set(c for c, v in self.halo.items() if v == "S") | extra_s) - extra_r
            force_r = (set(c for c, v in self.halo.items() if v == "R") | extra_r) - extra_s
            for (x, y) in self.chain:
                rock[y][x] = False
            for (x, y) in force_r:
                rock[y][x] = True
            for (x, y) in extra_s:
                rock[y][x] = False
            # sand side of a rock cliff: clear what is left of the plateau outside the line
            q = collections.deque((c, 0) for c in force_s)
            seen = set(force_s)
            while q:
                (x, y), d = q.popleft()
                rock[y][x] = False
                if d >= 3:
                    continue
                for c in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
                    if self.inside(*c) and c not in seen and c not in self.chain and c not in force_r and rock[c[1]][c[0]]:
                        near = any(self.chain.get((c[0] + i, c[1] + j)) for i in (-2, -1, 0, 1, 2) for j in (-2, -1, 0, 1, 2))
                        inner = max((sh.sd(*warp(sh, c[0] + 0.5, c[1] + 0.5)) for sh in spec.shapes if sh.kind == "rock"), default=-9)
                        if near and inner < 1.2:
                            seen.add(c)
                            q.append((c, d + 1))

            def rocklike(x, y):
                if not self.inside(x, y):
                    x, y = min(max(x, 0), w - 1), min(max(y, 0), h - 1)
                return rock[y][x] or self.chain.get((x, y)) == TR.ROCK_CLIFF
            self.drop_small(rock, 8)
            for c in force_r:
                rock[c[1]][c[0]] = True
            self.regularize(rock, rocklike, force_s, force_r)
            self.rock = rock
            # 4. dunes: only on open sand, two cells away from everything else
            dune = [[False] * w for _ in range(h)]
            for sh in spec.dunes:
                for y in range(h):
                    for x in range(w):
                        v = sh.sd(x + 0.5, y + 0.5) + sh.rough * 0.7 * noise.at(x + 0.5, y + 0.5)
                        if v > 0 and x > 0 and y > 0 and x < w - 1 and y < h - 1 and not any(
                                rocklike(x + i, y + j) or (x + i, y + j) in self.chain
                                for i in (-2, -1, 0, 1, 2) for j in (-2, -1, 0, 1, 2)):
                            dune[y][x] = True

            def dunelike(x, y):
                return self.inside(x, y) and dune[y][x]
            self.drop_small(dune, 9)
            self.regularize(dune, dunelike, set(), necks=True)
            # 5. tiles
            for y in range(h):
                for x in range(w):
                    if (x, y) in self.chain:
                        continue
                    for mask, like, g, plain, name in ((rock, rocklike, TR.ROCK_EDGE, TR.ROCK, "rock"),
                                                       (dune, dunelike, TR.DUNE_EDGE, TR.DUNE, "dune")):
                        if mask[y][x]:
                            key = self.edge_key(like, x, y)
                            if key is None:
                                self.warnings.append("no border tile for %s at %d,%d" % (name, x, y))
                                key = ""
                            if key == "":
                                self.tile[y][x] = rng.choice(plain)
                                self.role[y][x] = (name,)
                            else:
                                self.tile[y][x] = self.pick(g, key)
                                self.role[y][x] = ("edge", g, key)
                            break
                    else:
                        self.tile[y][x] = rng.choice(TR.SAND)
                        self.role[y][x] = ("sand",)
            self.diagonals(rock, TR.ROCK_EDGE)
            self.diagonals(dune, TR.DUNE_EDGE)
            self.repair()
            bad = []
            for y in range(h):
                for x in range(w):
                    if x + 1 < w and not self.rules.ok_h(self.tile[y][x], self.tile[y][x + 1]):
                        bad.append(((x, y), (x + 1, y)))
                    if y + 1 < h and not self.rules.ok_v(self.tile[y][x], self.tile[y + 1][x]):
                        bad.append(((x, y), (x, y + 1)))
            return bad

        extra_s, extra_r, tried = set(), set(), set()
        warn0 = len(self.warnings)
        bad = borders(extra_s, extra_r)
        for _ in range(80):
            if not bad:
                break
            moves = []
            for pair in bad:
                near = list(pair) + [(c[0] + i, c[1] + j) for c in pair for i, j in ((1, 0), (-1, 0), (0, 1), (0, -1))]
                for c in near:
                    if self.inside(*c) and c not in self.chain and c not in tried and c not in moves:
                        moves.append(c)
            if not moves:
                break
            c = moves[0]
            tried.add(c)
            s2, r2 = set(extra_s), set(extra_r)
            if self.rock[c[1]][c[0]]:
                s2.add(c)
                r2.discard(c)
            else:
                r2.add(c)
                s2.discard(c)
            del self.warnings[warn0:]
            bad2 = borders(s2, r2)
            if len(bad2) < len(bad):
                extra_s, extra_r, bad = s2, r2, bad2
        else:
            bad = None
        if bad is None or bad:
            del self.warnings[warn0:]
            borders(extra_s, extra_r)
        self.decorate()
        self.objects()
        return self.result()

    def pair_ok(self, x, y, t=None):
        """Number of bad pairs around a cell (with tile t in it)."""
        R = self.rules
        t = self.tile[y][x] if t is None else t
        bad = 0
        if x > 0 and not R.ok_h(self.tile[y][x - 1], t):
            bad += 1
        if x + 1 < self.w and not R.ok_h(t, self.tile[y][x + 1]):
            bad += 1
        if y > 0 and not R.ok_v(self.tile[y - 1][x], t):
            bad += 1
        if y + 1 < self.h and not R.ok_v(t, self.tile[y + 1][x]):
            bad += 1
        return bad

    def diagonals(self, mask, g):
        """Replace stair steps of a border by the 2x2 diagonal pieces where they fit."""
        cand = {(0, 0): "2Q", (1, 0): "4T", (0, 1): "XA", (1, 1): "VG"}
        R = self.rules
        cells = [(x, y) for y in range(self.h - 1) for x in range(self.w - 1)]
        self.rng.shuffle(cells)
        for x, y in cells:
            quad = [(x, y), (x + 1, y), (x, y + 1), (x + 1, y + 1)]
            if any(c in self.chain or (self.role[c[1]][c[0]] or ("",))[0] in ("fixed", "diag") for c in quad):
                continue
            out = [c for c in quad if not mask[c[1]][c[0]]]
            if len(out) != 1 or self.role[out[0][1]][out[0][0]] != ("sand",):
                continue
            if sum(1 for c in quad if self.role[c[1]][c[0]][0] == "edge") < 3 or self.rng.random() < 0.25:
                continue
            keys = cand[(out[0][0] - x, out[0][1] - y)]
            for key in self.rng.sample(keys, 2):
                ps = R.group(g, key)
                if not ps:
                    continue
                p = ps[0]
                old = [self.tile[c[1]][c[0]] for c in quad]
                before = sum(self.pair_ok(*c) for c in quad)
                for c, t in zip(quad, (p.tiles[0][0], p.tiles[0][1], p.tiles[1][0], p.tiles[1][1])):
                    self.tile[c[1]][c[0]] = t
                if sum(self.pair_ok(*c) for c in quad) == 0 or before > 0 and sum(self.pair_ok(*c) for c in quad) < before:
                    for c in quad:
                        self.role[c[1]][c[0]] = ("diag",)
                    break
                for c, t in zip(quad, old):
                    self.tile[c[1]][c[0]] = t

    def alternatives(self, x, y):
        r = self.role[y][x]
        if r[0] == "sand":
            return TR.SAND
        if r[0] == "rock":
            return TR.ROCK
        if r[0] == "dune":
            return TR.DUNE
        if r[0] == "edge":
            return [p.tiles[0][0] for p in self.rules.group(r[1], r[2]) if p.w == 1 and p.h == 1]
        return ()

    def repair(self):
        for _ in range(8):
            bad = [(x, y) for y in range(self.h) for x in range(self.w) if self.pair_ok(x, y)]
            if not bad:
                return
            self.rng.shuffle(bad)
            for x, y in bad:
                alts = self.alternatives(x, y)
                if not alts:
                    continue
                cur = self.pair_ok(x, y)
                order = list(alts)
                self.rng.shuffle(order)
                for t in order:
                    k = self.pair_ok(x, y, t)
                    if k < cur:
                        self.tile[y][x], cur = t, k
                        if k == 0:
                            break

    def decorate(self):
        """Scatter the tileset's decorations (whole pieces) on open sand and inside plateaus,
        away from the bases."""
        spec, rng = self.spec, self.rng
        pieces = self.rules.decor_pieces()
        for kind in ("sand", "rock"):
            want = spec.decor.get(kind, 0)
            ps = pieces[kind]
            if not want or not ps:
                continue
            weights = [math.sqrt(n) for n, _ in ps]
            placed = tries = 0
            while placed < want and tries < want * 60:
                tries += 1
                _, piece = rng.choices(ps, weights)[0]
                x0, y0 = rng.randrange(1, self.w - 1), rng.randrange(1, self.h - 1)
                cells = [(x0 + dx, y0 + dy) for dx, dy in piece]
                ring = set(cells)
                for x, y in cells:
                    ring.update(((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1), (x + 1, y + 1), (x - 1, y - 1),
                                 (x + 1, y - 1), (x - 1, y + 1)))
                if not all(self.inside(x, y) and self.role[y][x] == (kind,) for x, y in ring):
                    continue
                if any(abs(x0 - bx) < 9 and abs(y0 - by) < 9 for _, bx, by in spec.bases):
                    continue
                if any(abs(x0 - ox) < 4 and abs(y0 - oy) < 4 for _, _, _, ox, oy in spec.objects):
                    continue
                if any(poly_dist(x0, y0, pts) < r + 2 for pts, r, _, _ in spec.spice):
                    continue
                if any(x1 - f - 3 <= x0 <= x2 + f + 3 and y1 - f - 3 <= y0 <= y2 + f + 3
                       for rects, f, _ in spec.spice_boxes for x1, y1, x2, y2 in rects):
                    continue
                old = [self.tile[y][x] for x, y in cells]
                for (x, y), t in zip(cells, piece.values()):
                    self.tile[y][x] = t
                if any(self.pair_ok(x, y) for x, y in cells):
                    for (x, y), t in zip(cells, old):
                        self.tile[y][x] = t
                    continue
                for x, y in cells:
                    self.role[y][x] = ("decor",)
                placed += 1

    def objects(self):
        spec = self.spec
        rng = random.Random(spec.seed * 7919 + 17)     # its own stream: a field keeps its outline when the rock changes
        noise, wide = Noise(rng, self.w, self.h, 2.6), Noise(rng, self.w, self.h, 7.0)
        for pts, r, thick, core in spec.spice:
            if core is None and thick:
                # a skewed core: part of the field's line, pushed off its middle
                line = densify(pts, 0.5)
                a = rng.uniform(0.05, 0.45)
                b = min(1.0, a + rng.uniform(0.3, 0.5))
                ang = rng.uniform(0, 2 * math.pi)
                off = rng.uniform(0.1, 0.3) * r
                core = [(px + off * math.cos(ang), py + off * math.sin(ang))
                        for px, py in line[int(a * (len(line) - 1)):int(b * (len(line) - 1)) + 1]]
            for y in range(self.h):
                for x in range(self.w):
                    if self.role[y][x][0] not in ("sand", "dune", "decor") or not self.ts.sand(self.tile[y][x]):
                        continue
                    cx, cy = x + 0.5, y + 0.5
                    n = 0.30 * noise.at(cx, cy) + 0.35 * wide.at(cx, cy)
                    d = poly_dist(cx, cy, pts) + r * n
                    if d >= r:
                        continue
                    if thick and d < r - 0.9 and poly_dist(cx, cy, core) + thick * (0.45 * noise.at(cx + 11, cy + 7) + 0.2 * wide.at(cx, cy)) < thick:
                        self.special[y][x] = D.SP_THICK
                    elif not self.special[y][x]:
                        self.special[y][x] = D.SP_THIN
        # angular fields: the blocks only say where the field is and how much spice it holds. The
        # outline is bent by two scales of noise (thick core and thin rim each with their own),
        # and the cells are taken by rank so that the thick and thin counts are those of the
        # plain blocks: the same amount of spice in a blob with a thick core, a thin rim and
        # tongues of thin spice, never a rectangle.
        brng = random.Random(spec.seed * 104729 + 31)
        bn1, bw1 = Noise(brng, self.w, self.h, 3.0), Noise(brng, self.w, self.h, 8.0)
        bn2, bw2 = Noise(brng, self.w, self.h, 2.2), Noise(brng, self.w, self.h, 6.0)
        bf = Noise(brng, self.w, self.h, 1.6)                                          # ragged rim
        wx, wy = Noise(brng, self.w, self.h, 7.0), Noise(brng, self.w, self.h, 7.0)   # domain warp: curves, not edges
        wx2, wy2 = Noise(brng, self.w, self.h, 3.5), Noise(brng, self.w, self.h, 3.5)
        for rects, fringe, thick in spec.spice_boxes:
            def sdf(x, y):
                best = 1e9
                for x1, y1, x2, y2 in rects:
                    dx, dy = max(x1 - x, x - x2, 0), max(y1 - y, y - y2, 0)
                    if dx or dy:
                        f = math.hypot(dx, dy)
                    else:
                        f = -(min(x - x1, x2 - x, y - y1, y2 - y) + 1)
                    best = min(best, f)
                return best
            pad = fringe + 6
            cand, n_thick, n_thin = [], 0, 0
            for y in range(self.h):
                for x in range(self.w):
                    if self.role[y][x][0] not in ("sand", "dune", "decor") or not self.ts.sand(self.tile[y][x]):
                        continue
                    d = min(max(x1 - x, x - x2, y1 - y, y - y2, 0) for x1, y1, x2, y2 in rects)
                    if d > pad:
                        continue
                    if d == 0 and thick:
                        n_thick += 1
                    elif d <= fringe + (1 if wide.at((x // 2) * 2 + 1.0, (y // 2) * 2 + 1.0) > 0.15 else 0):
                        if not self.special[y][x]:
                            n_thin += 1
                    cand.append((x, y, sdf(x + 0.5 + 3.4 * wx.at(x, y) + 1.2 * wx2.at(x, y),
                                           y + 0.5 + 3.4 * wy.at(x, y) + 1.2 * wy2.at(x, y))))
            sk = [(f + 1.6 * (0.6 * bw1.at(x + .5, y + .5) + 0.5 * bn1.at(x + .5, y + .5)) + 0.7 * bf.at(x + 7.5, y + .5), x, y) for x, y, f in cand]
            sr = [(f + 1.5 * (0.6 * bw2.at(x + 9.5, y + 5.5) + 0.9 * bn2.at(x + 9.5, y + 5.5)) + 1.5 * bf.at(x + 3.5, y + 1.5), x, y) for x, y, f in cand]
            sk.sort()
            thick_set = {(x, y) for _, x, y in sk[:n_thick]}
            sr.sort()
            thin_set = [(x, y) for _, x, y in sr if (x, y) not in thick_set and not self.special[y][x]][:int(n_thin * 0.88)]   # the rim guarantee below adds thin cells
            for x, y in thick_set:
                self.special[y][x] = D.SP_THICK
            for x, y in thin_set:
                if not self.special[y][x]:
                    self.special[y][x] = D.SP_THIN
        # thick spice has no edge pieces: every sand cell beside a thick cell carries at least thin
        # spice (the game picks the thin edge pieces by itself from the neighbours)
        for y in range(self.h):
            for x in range(self.w):
                if self.special[y][x] != D.SP_THICK:
                    continue
                for dy in (-1, 0, 1):
                    for dx in (-1, 0, 1):
                        nx, ny = x + dx, y + dy
                        if (dx or dy) and self.inside(nx, ny) and not self.special[ny][nx] \
                                and self.role[ny][nx][0] in ("sand", "dune", "decor") and self.ts.sand(self.tile[ny][nx]):
                            self.special[ny][nx] = D.SP_THIN
        td = D.load_tiledata(D.find_ci(os.path.join(self.rules.data, "bin"), "TILEDATA.BIN"))
        units, blds = group_names(self.rules.data)
        for kind, side, name, x, y in spec.objects:
            names = blds if kind == "building" else units
            if name not in names:
                raise SystemExit("%s: no %s group '%s' (known: %s)" % (spec.path, kind, name, " ".join(n for n in names if n)))
            g = names.index(name)
            sp = [i for i, e in enumerate(td) if e and e[0] == side and e[1] == g and e[2] == (kind == "building")
                  and i not in (D.SP_START,) + D.SP_BLOOMS]
            if not sp:
                raise SystemExit("%s: TILEDATA has no %s '%s' for side %d" % (spec.path, kind, name, side))
            if not self.inside(x, y):
                raise SystemExit("%s: %s %s outside the map" % (spec.path, kind, name))
            self.special[y][x] = sp[0]
        for x, y, k in spec.blooms:
            self.special[y][x] = k
        self.auto_blooms()
        for x, y in spec.worms:
            self.special[y][x] = D.SP_WORM

    def auto_blooms(self):
        """`blooms N`: N spice blooms on open sand near or between the spice fields (the originals have
        about 1.1-2.5 per 1000 cells): the 5x5 around a bloom is plain sand without spice, 2-9 cells
        from the nearest spice, away from the bases and placed objects and from each other."""
        spec = self.spec
        if not spec.bloom_count:
            return
        rng = random.Random(spec.seed * 7561 + 5)
        spice = [(x, y) for y in range(self.h) for x in range(self.w) if self.special[y][x] in (D.SP_THIN, D.SP_THICK)]
        def open_sand(x, y, r):
            return all(self.inside(x + i, y + j) and self.role[y + j][x + i][0] in ("sand", "dune", "decor")
                       and self.ts.sand(self.tile[y + j][x + i]) and not self.special[y + j][x + i]
                       and self.ts.drive(self.tile[y + j][x + i]) for i in range(-r, r + 1) for j in range(-r, r + 1))
        placed = []
        # the first pass is strict; if the map has too little open sand for the count, the limits relax
        for base_d, rad, dmax, gap in ((14, 2, 9, 8), (12, 1, 11, 7), (10, 1, 13, 6), (8, 1, 16, 5)):
            cands = []
            for y in range(3, self.h - 3):
                for x in range(3, self.w - 3):
                    if not open_sand(x, y, rad):
                        continue
                    if any(math.hypot(x - bx, y - by) < base_d for _, bx, by in spec.bases):
                        continue
                    if any(math.hypot(x - ox, y - oy) < base_d * 0.7 for _, _, _, ox, oy in spec.objects):
                        continue
                    d = min((math.hypot(x - sx, y - sy) for sx, sy in spice), default=99)
                    if 2.5 <= d <= dmax:
                        cands.append((x, y))
            rng.shuffle(cands)
            for x, y in cands:
                if len(placed) >= spec.bloom_count:
                    break
                if all(math.hypot(x - px, y - py) >= gap for px, py in placed):
                    placed.append((x, y))
            if len(placed) >= spec.bloom_count:
                break
        for x, y in placed:
            self.special[y][x] = D.SP_BLOOMS[-1]
        if len(placed) < spec.bloom_count:
            print("warning: only %d of %d blooms placed" % (len(placed), spec.bloom_count))

    def result(self):
        m = D.Map(self.w, self.h)
        m.tile = [row[:] for row in self.tile]
        m.special = [row[:] for row in self.special]
        return m


# ---------------------------------------------------------------- measuring and checking

def drive_grid(m, ts):
    return [[ts.drive(m.tile[y][x] & 0xFFF) if (m.tile[y][x] & 0xFFF) < D.TILES else False for x in range(m.w)]
            for y in range(m.h)]


def bfs(m, ok, starts):
    dist = {}
    q = collections.deque()
    for c in starts:
        if ok[c[1]][c[0]]:
            dist[c] = 0
            q.append(c)
    while q:
        x, y = q.popleft()
        for nx, ny in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
            if 0 <= nx < m.w and 0 <= ny < m.h and ok[ny][nx] and (nx, ny) not in dist:
                dist[(nx, ny)] = dist[(x, y)] + 1
                q.append((nx, ny))
    return dist


def disc(m, x, y, r):
    return [(i, j) for j in range(max(0, y - r), min(m.h, y + r + 1)) for i in range(max(0, x - r), min(m.w, x + r + 1))
            if (i - x) ** 2 + (j - y) ** 2 <= r * r]


def min_cut(m, ok, a, b, cap=40):
    """Cell-disjoint drive paths between two cell sets = the width of the narrowest way through
    (unit-capacity flow over split cells; stops counting at `cap`)."""
    a, b = set(c for c in a if ok[c[1]][c[0]]), set(c for c in b if ok[c[1]][c[0]])
    if not a or not b or a & b:
        return cap
    w, h = m.w, m.h
    n = w * h
    src, dst = 2 * n, 2 * n + 1
    head = [[] for _ in range(2 * n + 2)]
    to, capa = [], []

    def edge(u, v, c):
        head[u].append(len(to)); to.append(v); capa.append(c)
        head[v].append(len(to)); to.append(u); capa.append(0)
    for y in range(h):
        for x in range(w):
            if not ok[y][x]:
                continue
            i = y * w + x
            c = (x, y)
            edge(2 * i, 2 * i + 1, cap if (c in a or c in b) else 1)
            if c in a:
                edge(src, 2 * i, cap)
            if c in b:
                edge(2 * i + 1, dst, cap)
            for nx, ny in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
                if 0 <= nx < w and 0 <= ny < h and ok[ny][nx]:
                    edge(2 * i + 1, 2 * (ny * w + nx), 1)
    flow = 0
    while flow < cap:
        prev = {src: -1}
        q = collections.deque([src])
        while q and dst not in prev:
            u = q.popleft()
            for e in head[u]:
                if capa[e] > 0 and to[e] not in prev:
                    prev[to[e]] = e
                    q.append(to[e])
        if dst not in prev:
            break
        v = dst
        while v != src:
            e = prev[v]
            capa[e] -= 1
            capa[e ^ 1] += 1
            v = to[e ^ 1]
        flow += 1
    return flow


def components(mask, w, h, diagonal):
    """Connected groups of cells of a mask (lists of cells)."""
    seen = [[False] * w for _ in range(h)]
    steps = [(1, 0), (-1, 0), (0, 1), (0, -1)] + ([(1, 1), (1, -1), (-1, 1), (-1, -1)] if diagonal else [])
    out = []
    for y in range(h):
        for x in range(w):
            if mask[y][x] and not seen[y][x]:
                comp, q = [], [(x, y)]
                seen[y][x] = True
                while q:
                    cx, cy = q.pop()
                    comp.append((cx, cy))
                    for dx, dy in steps:
                        nx, ny = cx + dx, cy + dy
                        if 0 <= nx < w and 0 <= ny < h and mask[ny][nx] and not seen[ny][nx]:
                            seen[ny][nx] = True
                            q.append((nx, ny))
                out.append(comp)
    return out


def elongation(cells):
    """Long axis over short axis of a group of cells (1 = round), from its second moments."""
    n = float(len(cells))
    mx, my = sum(c[0] for c in cells) / n, sum(c[1] for c in cells) / n
    sxx = sum((c[0] - mx) ** 2 for c in cells) / n + 1 / 12.0
    syy = sum((c[1] - my) ** 2 for c in cells) / n + 1 / 12.0
    sxy = sum((c[0] - mx) * (c[1] - my) for c in cells) / n
    d = math.sqrt(((sxx - syy) / 2) ** 2 + sxy * sxy)
    return math.sqrt(((sxx + syy) / 2 + d) / max(1e-9, (sxx + syy) / 2 - d))


def hull_fill(cells):
    """Area of a group of cells over the area of its convex hull (1 = convex, like an oval)."""
    pts = set()
    for x, y in cells:
        pts.update(((x, y), (x + 1, y), (x, y + 1), (x + 1, y + 1)))
    pts = sorted(pts)

    def half(seq):
        hull = []
        for p in seq:
            while len(hull) >= 2 and (hull[-1][0] - hull[-2][0]) * (p[1] - hull[-2][1]) - \
                    (hull[-1][1] - hull[-2][1]) * (p[0] - hull[-2][0]) <= 0:
                hull.pop()
            hull.append(p)
        return hull
    hull = half(pts)[:-1] + half(pts[::-1])[:-1]
    area = abs(sum(hull[i][0] * hull[(i + 1) % len(hull)][1] - hull[(i + 1) % len(hull)][0] * hull[i][1]
                   for i in range(len(hull)))) / 2.0
    return len(cells) / max(1.0, area)


def measure(m, ts, td=None, bases=None):
    """Numbers of a map: areas, spice, and for each pair of bases distance and narrowest way."""
    out = collections.OrderedDict()
    kinds = collections.Counter(ts.kind(m.tile[y][x] & 0xFFF) for y in range(m.h) for x in range(m.w))
    cells = m.w * m.h
    thin = sum(row.count(D.SP_THIN) for row in m.special)
    thick = sum(row.count(D.SP_THICK) for row in m.special)
    out["size"] = "%dx%d" % (m.w, m.h)
    out["cells"] = cells
    out["rock"] = kinds["rock"]
    out["rock%"] = round(100.0 * kinds["rock"] / cells, 1)
    out["blocked%"] = round(100.0 * (kinds["cliff"] + kinds["inf"]) / cells, 1)
    out["thin"], out["thick"] = thin, thick
    out["spice"] = thin + thick
    out["spice_units"] = thin + 2 * thick
    # Shape: how much of the cliff lies in long lines, how elongated the spice fields are, and
    # how far the rock masses are from round (the three things a generated map gets wrong).
    cliff = [[ts.kind(m.tile[y][x] & 0xFFF) == "cliff" for x in range(m.w)] for y in range(m.h)]
    runs = sorted((len(c) for c in components(cliff, m.w, m.h, True)), reverse=True)
    out["cliff_long%"] = round(100.0 * sum(n for n in runs if n >= 40) / max(1, sum(runs)), 0)
    out["cliff_max"] = runs[0] if runs else 0
    spice = [[m.special[y][x] in (D.SP_THIN, D.SP_THICK) for x in range(m.w)] for y in range(m.h)]
    fields = [c for c in components(spice, m.w, m.h, False) if len(c) >= 12]
    out["spice_elong"] = round(sum(len(c) * elongation(c) for c in fields) / max(1, sum(len(c) for c in fields)), 2)
    rockm = [[ts.kind(m.tile[y][x] & 0xFFF) in ("rock", "inf") for x in range(m.w)] for y in range(m.h)]
    masses = [c for c in components(rockm, m.w, m.h, False) if len(c) >= 30]
    out["rock_fill"] = round(sum(len(c) * hull_fill(c) for c in masses) / max(1, sum(len(c) for c in masses)), 2)
    if bases is None and td is not None:
        per = collections.defaultdict(list)
        for y in range(m.h):
            for x in range(m.w):
                s = m.special[y][x]
                if s < len(td) and td[s] and td[s][2] and s not in (D.SP_START,) + D.SP_BLOOMS:
                    per[td[s][0]].append((x, y))
        bases = []
        for side, cs in sorted(per.items()):
            if len(cs) >= 1:
                bases.append((side, sum(c[0] for c in cs) // len(cs), sum(c[1] for c in cs) // len(cs)))
    out["bases"] = bases or []
    ok = drive_grid(m, ts)
    pairs = []
    spice_cells = [(x, y) for y in range(m.h) for x in range(m.w) if m.special[y][x] in (D.SP_THIN, D.SP_THICK)]
    for i, (sa, ax, ay) in enumerate(bases or []):
        da = bfs(m, ok, disc(m, ax, ay, 3))
        near = min((da[c] for c in spice_cells if c in da), default=-1)
        out["spice_dist_side%d@%d,%d" % (sa, ax, ay)] = near
        for sb, bx, by in (bases or [])[i + 1:]:
            if sb == sa:
                continue
            d = min((da[c] for c in disc(m, bx, by, 3) if c in da), default=-1)
            cut = min_cut(m, ok, disc(m, ax, ay, 4), disc(m, bx, by, 4)) if d >= 0 else 0
            pairs.append((sa, sb, d, cut))
    out["pairs"] = pairs
    return out


def check_map(m, ts, rules, spec=None, stage=0, out=print):
    """Print the check of a map; return the number of errors."""
    errors = 0
    bad_tiles = [(x, y, m.tile[y][x]) for y in range(m.h) for x in range(m.w)
                 if m.tile[y][x] >= D.TILES or rules.used[m.tile[y][x]] == 0]
    if bad_tiles:
        errors += 1
        out("ERROR tiles never used by an original map: %s" % bad_tiles[:12])
    bad = []
    for y in range(m.h):
        for x in range(m.w):
            t = m.tile[y][x]
            if x + 1 < m.w and not rules.ok_h(t, m.tile[y][x + 1]):
                bad.append((x, y, "H", t, m.tile[y][x + 1]))
            if y + 1 < m.h and not rules.ok_v(t, m.tile[y + 1][x]):
                bad.append((x, y, "V", t, m.tile[y + 1][x]))
    total = 2 * m.w * m.h - m.w - m.h
    out("joins: %d of %d tile pairs do not occur in an original map (%.2f %%)" % (len(bad), total, 100.0 * len(bad) / total))
    if bad:
        out("  first: " + " ".join("%d,%d%s(%d|%d)" % b for b in bad[:16]))
    if len(bad) > total * 0.003:
        errors += 1
        out("ERROR too many unknown joins")
    spice_bad = [(x, y) for y in range(m.h) for x in range(m.w)
                 if m.special[y][x] in (D.SP_THIN, D.SP_THICK) and not ts.sand(m.tile[y][x])]
    if spice_bad:
        errors += 1
        out("ERROR spice on tiles that are not sand: %s" % spice_bad[:10])
    if not any(D.SP_WORM in row for row in m.special):
        out("note: no sandworm start (special 20)")
    td = D.load_tiledata(D.find_ci(os.path.join(rules.data, "bin"), "TILEDATA.BIN"))
    foot = footprints(rules.data)
    taken = {}
    for y in range(m.h):
        for x in range(m.w):
            s = m.special[y][x]
            if s and s < len(td) and td[s] and s not in (D.SP_START,) + D.SP_BLOOMS + (D.SP_WORM,):
                side, g, bld = td[s]
                t = m.tile[y][x]
                if bld:
                    cells = [(x + i, y + j) for i, j in foot.get(g, [(0, 0)])]
                    if not all(m.inside(*c) and ts.build(m.tile[c[1]][c[0]]) for c in cells):
                        errors += 1
                        out("ERROR building (side %d group %d) at %d,%d is not all on buildable rock" % (side, g, x, y))
                    for c in cells:
                        if c in taken:
                            errors += 1
                            out("ERROR building at %d,%d overlaps the one at %d,%d" % ((x, y) + taken[c]))
                            break
                    for c in cells:
                        taken[c] = (x, y)
                if not bld and not ts.walk(t) and side != 7:
                    errors += 1
                    out("ERROR unit (side %d group %d) at %d,%d stands on a blocked tile" % (side, g, x, y))
    bases = spec.bases if spec and spec.bases else None
    ms = measure(m, ts, td, bases)
    out("map: %s, buildable rock %d (%.1f %%), cliffs and rough %.1f %%, spice %d thin + %d thick" % (
        ms["size"], ms["rock"], ms["rock%"], ms["blocked%"], ms["thin"], ms["thick"]))
    ok = drive_grid(m, ts)
    for side, bx, by in ms["bases"]:
        room = sum(1 for c in disc(m, bx, by, 7) if ts.build(m.tile[c[1]][c[0]]))
        d = ms.get("spice_dist_side%d@%d,%d" % (side, bx, by), -1)
        out("base side %d at %d,%d: %d buildable cells within 7, nearest spice %d steps" % (side, bx, by, room, d))
        if room < 40:
            errors += 1
            out("ERROR too little room to build")
        if d < 0:
            errors += 1
            out("ERROR no way from this base to any spice")
    for sa, sb, d, cut in ms["pairs"]:
        out("side %d <-> side %d: %d steps by vehicle, narrowest way %s cells" % (sa, sb, d, cut if cut < 40 else "40+"))
        if d < 0:
            errors += 1
            out("ERROR no vehicle route between these bases")
    if stage:
        band = stage_band(rules, stage)
        out("band of original mission %d (%d maps):" % (stage, band["n"]))
        for key in ("cells", "rock%", "blocked%", "spice", "thick", "base_dist", "cut", "cliff_long%", "spice_elong", "rock_fill"):
            lo, mid, hi = band[key]
            far = max(ms["pairs"], key=lambda p: p[2], default=None)
            if key == "base_dist":
                val = far[2] if far else None
            elif key == "cut":
                val = far[3] if far else None
            else:
                val = ms[key]
            if val is None or lo is None:
                continue
            mark = "ok" if lo <= val <= hi else ("LOW" if val < lo else "HIGH")
            out("  %-11s %8s   originals %s .. %s (median %s)   %s" % (key, val, lo, hi, mid, mark))
            if mark != "ok" and key in ("cells", "spice"):
                slack = (hi - lo) * 0.15 + 1
                if val < lo - slack or val > hi + slack:
                    errors += 1
                    out("ERROR %s outside the band" % key)
    return errors


_BANDS = {}


def stage_band(rules, stage):
    if stage in _BANDS:
        return _BANDS[stage]
    td = D.load_tiledata(D.find_ci(os.path.join(rules.data, "bin"), "TILEDATA.BIN"))
    rows = []
    for name, m, tsn in rules.maps:
        if tsn is None or not re.match(r"^[AHO]%dV\d$" % stage, name):
            continue
        ms = measure(m, D.Tileset(tsn[0], tsn[1], rules.data), td)
        far = max((p for p in ms["pairs"] if p[2] >= 0), key=lambda p: p[2], default=None)
        ms["base_dist"] = far[2] if far else None
        ms["cut"] = far[3] if far else None
        ms["name"] = name
        rows.append(ms)
    band = {"n": len(rows), "rows": rows}
    for key in ("cells", "rock%", "blocked%", "spice", "thick", "base_dist", "cut", "cliff_long%", "spice_elong", "rock_fill"):
        vals = sorted(r[key] for r in rows if r.get(key) is not None)
        band[key] = (vals[0], vals[len(vals) // 2], vals[-1]) if vals else (None, None, None)
    _BANDS[stage] = band
    return band


# ---------------------------------------------------------------- commands

def opt(args, name, n=1, default=None):
    if name in args:
        i = args.index(name)
        vals = args[i + 1:i + 1 + n]
        del args[i:i + 1 + n]
        return vals[0] if n == 1 else vals
    return default


def cmd_build(args):
    png = opt(args, "--png")
    scale = float(opt(args, "--scale", default="0.5"))
    spec = Spec(args[0])
    out = args[1] if len(args) > 1 else re.sub(r"\.map\.txt$", "", args[0]) + ".MAP"
    b = Builder(spec)
    m = b.build()
    m.save(out)
    for wmsg in b.warnings:
        print("WARNING " + wmsg)
    errors = check_map(m, b.ts, b.rules, spec, spec.stage)
    if png:
        td = D.load_tiledata(D.find_ci(os.path.join(b.rules.data, "bin"), "TILEDATA.BIN"))
        D.render(m, b.ts, png, scale=scale, tiledata=td)
    print("%s: %s, %d warnings, %d errors" % (out, "ok" if not errors and not b.warnings else "PROBLEMS", len(b.warnings), errors))
    return 1 if errors else 0


def _tileset_for(args, path, rules_data):
    ts = opt(args, "--tileset", 2)
    mis = opt(args, "--mis")
    if not ts:
        mis = mis or os.path.splitext(path)[0] + ".MIS"
        if os.path.exists(mis):
            ts = D.mis_tileset(mis)
    if not ts:
        ts = ("BLOXBASE", "TILEATR2")
    return ts


def cmd_check(args):
    stage = int(opt(args, "--stage", default="0"))
    sp = opt(args, "--spec")
    data = D.data_dir()
    ts = _tileset_for(args, args[0], data)
    spec = Spec(sp) if sp else None
    if spec and not stage:
        stage = spec.stage
    rules = TR.Rules(data, ts[0])
    errors = check_map(D.Map.load(args[0]), D.Tileset(ts[0], ts[1], data), rules, spec, stage)
    print("%s: %s" % (args[0], "ok" if not errors else "%d errors" % errors))
    return 1 if errors else 0


def cmd_render(args):
    scale = float(opt(args, "--scale", default="0.5"))
    data = D.data_dir()
    ts = _tileset_for(args, args[0], data)
    td = D.load_tiledata(D.find_ci(os.path.join(data, "bin"), "TILEDATA.BIN"))
    D.render(D.Map.load(args[0]), D.Tileset(ts[0], ts[1], data), args[1], scale=scale, tiledata=td)
    return 0


def cmd_stats(args):
    stage = int(opt(args, "--stage", default="0"))
    rules = TR.Rules()
    for st in ([stage] if stage else range(1, 10)):
        band = stage_band(rules, st)
        print("mission %d:" % st)
        for r in band["rows"]:
            print("  %-5s %-7s rock %4d (%4.1f %%) blocked %4.1f %% spice %4d (thick %4d) bases %s dist %s cut %s"
                  "  shape: cliff in long lines %3d %% (longest %3d), spice elongation %.2f, rock fill %.2f" % (
                      r["name"], r["size"], r["rock"], r["rock%"], r["blocked%"], r["spice"], r["thick"],
                      len(r["bases"]), r["base_dist"], r["cut"], r["cliff_long%"], r["cliff_max"], r["spice_elong"], r["rock_fill"]))
        print("  band: " + "  ".join("%s %s..%s (%s)" % (k, band[k][0], band[k][2], band[k][1])
                                      for k in ("cells", "rock%", "blocked%", "spice", "thick", "base_dist", "cut",
                                                "cliff_long%", "spice_elong", "rock_fill")))
    return 0


def cmd_pieces(args):
    rules = TR.Rules()
    for p in rules.pieces:
        if p.group <= 2:
            print("%s %dx%d n=%d ports=%s around=%s" % (p.name, p.w, p.h, p.count, "".join(sorted(p.ports)),
                                                       "".join(c for _, _, c in p.around)))
            print("    -> " + " ".join("%s(%+d,%+d)%s x%d" % (q.name, dx, dy, e, n) for q, dx, dy, n, e in p.next[:10]))
    return 0


def main(argv):
    cmds = {"build": cmd_build, "check": cmd_check, "render": cmd_render, "stats": cmd_stats, "pieces": cmd_pieces}
    if len(argv) < 2 or argv[1] not in cmds:
        print(__doc__)
        return 2
    return cmds[argv[1]](argv[2:])


if __name__ == "__main__":
    sys.exit(main(sys.argv))
