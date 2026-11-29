"""What fits next to what in a Dune 2000 tileset - the knowledge map_tool.py builds maps with.

Two sources, both read when a tool runs (nothing of either is stored in the repository):

1. The piece table below: where the multi-tile pieces of a tileset are (cliff segments, rock and
   dune borders), as rectangles "w.h.x.y" in the 20-tile-wide tileset sheet. It is the same for
   every BLOX tileset. Reference for the positions and the direction keys: D2kEditor's tileset
   .ini files, [Block_Preset_Group_1..4] (MIT, github.com/jkoncick/D2kEditor) - facts about the
   tileset; the code here is ours.
2. The player's own original maps (campaign + multiplayer): which two tiles were ever put side by
   side (the "pair" table), which cliff piece follows which at what offset (the "grammar"), and
   what lies around each piece - sand, rock or more cliff (the "profile"). A new map is checked
   against the pair table: every neighbouring pair of tiles in it must occur in an original map.
   No tile grid of an original map is copied; only these statistics are used, in memory.
"""
import collections
import os
import re

import d2kmap as D

# Direction keys (the editor's keyboard layout): 3 / C / E / D = the low (sand) side is up / down /
# left / right; 2 4 X V Q A T G = the 2x3 / 3x2 diagonal steps; 1 5 Z B = outer corners, W R S F =
# inner corners; the rest are ends and joints.
PIECES = {
    1: "2=2.3.16.22 3=2.2.07.26;2.2.09.26;2.2.00.28;1.2.17.33 4=2.3.14.22 Q=3.2.00.26 "
       "E=2.2.04.22;2.2.06.22;2.2.08.22;2.1.18.34 A=3.2.00.24 T=3.2.11.23 "
       "D=2.2.05.24;2.2.07.24;2.2.09.24;2.1.18.33 G=3.2.11.25 X=2.3.02.20 "
       "C=2.2.04.20;2.2.06.20;2.2.08.20;1.2.16.33 V=2.3.10.20 1=2.2.16.18 5=2.2.18.18 Z=2.2.16.20 "
       "B=2.2.18.20 W=2.2.04.28 R=2.2.06.28 S=2.2.10.28 F=2.2.08.28 6=2.2.05.26 7=2.2.18.24 "
       "8=2.2.18.22 9=2.2.02.28 Y=2.2.00.22 U=2.2.12.00 J=2.2.14.00 H=2.2.03.24 O=2.1.12.22 "
       "I=2.2.14.02 K=2.2.15.04 L=2.2.03.26 N=2.2.00.20 M=2.2.14.25 <=2.2.16.25 >=2.2.12.20",
    2: "2=2.3.06.10 3=2.2.07.04;2.2.00.08;2.2.02.08;1.2.15.33 4=2.3.04.10 Q=3.2.08.12 "
       "E=2.2.18.04;2.2.18.06;2.2.06.08;2.1.12.34 A=3.2.08.10 T=3.2.11.12 "
       "D=2.2.11.04;2.2.13.04;2.2.08.08;2.1.09.34 G=3.2.11.10 X=2.3.00.10 "
       "C=2.2.02.06;2.2.14.06;2.2.16.06;1.2.14.33 V=2.3.02.10 1=2.2.05.04 5=2.2.09.04 Z=2.2.00.06 "
       "B=2.2.04.06 W=2.2.12.06 R=2.2.10.06 S=2.2.08.06 F=2.2.06.06 6=2.2.14.10 7=2.2.18.22 "
       "8=2.2.18.24 9=2.2.16.10 Y=2.2.14.08 U=2.2.14.00 J=2.2.12.00 H=2.2.16.08 O=2.1.18.14 "
       "I=2.2.15.04 K=2.2.14.02 L=2.2.14.12 N=2.2.10.08 M=2.2.16.25 <=2.2.14.25 >=2.2.12.08",
    3: "2=2.2.18.12 3=1.1.11.14;1.1.12.14;1.1.13.14;1.1.14.14;1.1.15.14 4=2.2.16.12 Q=2.2.06.13 "
       "E=1.1.14.16;1.1.15.16;1.1.16.16;1.1.17.16;1.1.14.15 A=2.2.04.13 T=2.2.00.13 "
       "D=1.1.11.16;1.1.12.16;1.1.13.16;1.1.15.15 G=2.2.02.13 X=2.2.18.08 "
       "C=1.1.06.16;1.1.07.16;1.1.17.15 V=2.2.18.10 1=1.1.08.14 5=1.1.16.14;1.1.13.15 Z=1.1.09.16 "
       "B=1.1.18.15 W=1.1.03.15 R=1.1.04.15 S=1.1.03.16 F=1.1.04.16",
    4: "2=2.2.16.0 3=1.1.1.3 4=2.2.18.0 Q=2.2.10.0 E=1.1.0.4 A=2.2.4.1 T=2.2.6.1 D=1.1.2.4 G=2.2.2.1 "
       "X=2.2.16.2 C=1.1.1.5 V=2.2.18.2 1=1.1.0.3 5=1.1.2.3 Z=1.1.0.5 B=1.1.2.5 W=1.1.0.1 R=1.1.1.1 "
       "S=1.1.0.2 F=1.1.1.2",
}
SAND = (48, 49, 50, 51, 52, 68, 69, 70, 71, 72)
ROCK = (552, 553, 554, 555, 556, 572, 573, 574, 575, 576, 592, 593, 594, 595, 596)
DUNE = (63, 64, 65, 66, 81, 83, 84, 103, 104)
ROCK_CLIFF, SAND_CLIFF, ROCK_EDGE, DUNE_EDGE = 1, 2, 3, 4


class Piece:
    def __init__(self, group, key, var, w, h, tiles):
        self.group, self.key, self.var, self.w, self.h, self.tiles = group, key, var, w, h, tiles
        self.name = "%d%s%d" % (group, key, var)
        self.count = 0
        self.around = []     # (dx, dy, 'S' | 'R' | 'c' | '?'): what lies next to each outer cell
        self.next = []       # (other piece, dx, dy, count, edge of this piece)
        self.ports = set()   # edges where the cliff goes on
        self.joint = self.end = False

    def cells(self, x, y):
        return [(x + i, y + j) for j in range(self.h) for i in range(self.w)]


def _pieces():
    out = []
    for g, text in PIECES.items():
        for item in text.split():
            key, vals = item.split("=", 1)
            for var, v in enumerate(vals.split(";")):
                w, h, x, y = (int(a) for a in v.split("."))
                out.append(Piece(g, key, var, w, h, [[(y + j) * D.ATLAS_W + x + i for i in range(w)] for j in range(h)]))
    return out


def original_maps(data):
    """(name, Map, tileset name) of the campaign and multiplayer maps of the player's data."""
    out = []
    mis_dirs = [os.path.join(data, "maps"), os.path.join(data, "Missions")]
    for n in sorted(os.listdir(os.path.join(data, "Missions"))):
        if re.match(r"^[AHO]\dV\d\.MAP$", n, re.I):
            ts = None
            for d in mis_dirs:
                p = D.find_ci(d, "_" + n[:-4] + ".MIS")
                if p:
                    ts = D.mis_tileset(p)
                    break
            out.append((n[:-4].upper(), D.Map.load(os.path.join(data, "Missions", n)), ts))
    for n in sorted(os.listdir(os.path.join(data, "maps"))):
        if re.match(r"^\dPLAY\d+\.MAP$", n, re.I):
            out.append((n[:-4].upper(), D.Map.load(os.path.join(data, "maps", n)), None))
    return out


def edge_of(a, dx, dy, b):
    """The edge of piece a that piece b at offset (dx, dy) touches, or None."""
    if dx >= a.w:
        return "R" if dy < a.h and dy + b.h > 0 else None
    if dx + b.w <= 0:
        return "L" if dy < a.h and dy + b.h > 0 else None
    if dy >= a.h:
        return "B" if dx < a.w and dx + b.w > 0 else None
    if dy + b.h <= 0:
        return "T" if dx < a.w and dx + b.w > 0 else None
    return None


class Rules:
    def __init__(self, data=None, tileset="BLOXBASE"):
        self.data = data or D.data_dir()
        self.tileset = tileset.upper()
        self.maps = original_maps(self.data)
        if not self.maps:
            raise SystemExit("no original maps in " + self.data)
        self.pieces = _pieces()
        self.by_name = {p.name: p for p in self.pieces}
        self.piece_tiles = {}
        for p in self.pieces:
            for row in p.tiles:
                for t in row:
                    self.piece_tiles.setdefault(t, p.group)
        self._fold = {}
        for t in SAND:
            self._fold[t] = "S"
        for t in ROCK:
            self._fold[t] = "R"
        self.H, self.V, self.used = collections.Counter(), collections.Counter(), collections.Counter()
        self.used_here = collections.Counter()   # in maps of this tileset only
        # Tiles outside the piece table mean different things in different tilesets: their pairs
        # are counted in maps of this tileset only.
        self.Hh, self.Vh = collections.Counter(), collections.Counter()
        self.common = set(SAND) | set(ROCK) | set(DUNE) | set(self.piece_tiles)
        f = self.fold
        for name, m, ts in self.maps:
            here = ts is not None and ts[0] == self.tileset
            for y in range(m.h):
                row = m.tile[y]
                for x in range(m.w):
                    t = row[x]
                    self.used[t] += 1
                    if here:
                        self.used_here[t] += 1
                    if x + 1 < m.w:
                        self.H[(f(t), f(row[x + 1]))] += 1
                        if here:
                            self.Hh[(f(t), f(row[x + 1]))] += 1
                    if y + 1 < m.h:
                        self.V[(f(t), f(m.tile[y + 1][x]))] += 1
                        if here:
                            self.Vh[(f(t), f(m.tile[y + 1][x]))] += 1
        self._profiles()
        self._grammar()

    def fold(self, t):
        return self._fold.get(t, t)

    def ok_h(self, a, b):
        if a in self.common and b in self.common:
            return (self.fold(a), self.fold(b)) in self.H
        return (self.fold(a), self.fold(b)) in self.Hh

    def ok_v(self, a, b):
        if a in self.common and b in self.common:
            return (self.fold(a), self.fold(b)) in self.V
        return (self.fold(a), self.fold(b)) in self.Vh

    def cls(self, t):
        """'S' plain sand, 'R' plain rock, 'b' rock border, 'c' cliff piece, '?' other."""
        f = self._fold.get(t)
        if f:
            return f
        g = self.piece_tiles.get(t)
        if g == ROCK_EDGE:
            return "b"
        if g in (ROCK_CLIFF, SAND_CLIFF):
            return "c"
        return "?"

    def _grammar(self):
        first = collections.defaultdict(list)
        for i, p in enumerate(self.pieces):
            first[p.tiles[0][0]].append(i)
        trans = collections.Counter()
        for name, m, ts in self.maps:
            inst = {}
            for y in range(m.h):
                for x in range(m.w):
                    for i in first.get(m.tile[y][x], ()):
                        p = self.pieces[i]
                        if x + p.w <= m.w and y + p.h <= m.h and all(
                                m.tile[y + j][x + k] == p.tiles[j][k] for j in range(p.h) for k in range(p.w)):
                            inst.setdefault((x, y), []).append(p)
                            p.count += 1
            cell = collections.defaultdict(list)
            for (x, y), ps in inst.items():
                for p in ps:
                    if p.group <= SAND_CLIFF:
                        for c in p.cells(x, y):
                            cell[c].append((p, x, y))
            for (x, y), ps in inst.items():
                for p in ps:
                    if p.group > SAND_CLIFF:
                        continue
                    seen = set()
                    for j in range(-1, p.h + 1):
                        for i in range(-1, p.w + 1):
                            if (0 <= i < p.w) == (0 <= j < p.h):
                                continue  # inside, or a corner
                            for q, qx, qy in cell.get((x + i, y + j), ()):
                                if (qx, qy) != (x, y) and (q.name, qx, qy) not in seen and q.group == p.group:
                                    seen.add((q.name, qx, qy))
                                    trans[(p.name, q.name, qx - x, qy - y)] += 1
        for (a, b, dx, dy), n in trans.items():
            pa, pb = self.by_name[a], self.by_name[b]
            e = edge_of(pa, dx, dy, pb)
            if not e or n < max(3, pa.count // 60):
                continue
            # the pieces must meet where both expect more cliff, and nowhere else
            cb = set(pb.cells(dx, dy))
            ca = set(pa.cells(-dx, -dy))
            if not any((x, y) in cb for x, y, c in pa.around if c == "c"):
                continue
            if any((x, y) in cb for x, y, c in pa.around if c in "SR"):
                continue
            if any((x, y) in ca for x, y, c in pb.around if c in "SR"):
                continue
            pa.next.append((pb, dx, dy, n, e))
        both = collections.defaultdict(set)
        for p in self.pieces:
            both[p.tiles[0][0]].add(p.group)
        for p in self.pieces:
            p.next.sort(key=lambda t: -t[3])
            p.ports = set(t[4] for t in p.next)
            # a joint leads from a rock cliff into a sand cliff (the same tiles are in both groups)
            p.joint = len(both[p.tiles[0][0]]) > 1
            sides = set(c for _, _, c in p.around)
            p.end = len(p.ports) == 1 and not p.joint and (p.group != SAND_CLIFF or "R" not in sides)

    def _profiles(self):
        left, right, top, bottom = (collections.defaultdict(collections.Counter) for _ in range(4))
        for (a, b), n in self.H.items():
            ca = a if isinstance(a, str) else self.cls(a)
            cb = b if isinstance(b, str) else self.cls(b)
            right[a][cb] += n
            left[b][ca] += n
        for (a, b), n in self.V.items():
            ca = a if isinstance(a, str) else self.cls(a)
            cb = b if isinstance(b, str) else self.cls(b)
            bottom[a][cb] += n
            top[b][ca] += n

        def major(c):
            tot = sum(c.values())
            if not tot:
                return "?"
            s, r, cl = c["S"], c["R"] + c["b"], c["c"]
            if cl * 2 > tot:
                return "c"
            if s * 2 > tot:
                return "S"
            if r * 2 > tot:
                return "R"
            return "?"

        for p in self.pieces:
            for i in range(p.w):
                p.around.append((i, -1, major(top[p.tiles[0][i]])))
                p.around.append((i, p.h, major(bottom[p.tiles[-1][i]])))
            for j in range(p.h):
                p.around.append((-1, j, major(left[p.tiles[j][0]])))
                p.around.append((p.w, j, major(right[p.tiles[j][-1]])))

    def group(self, g, key=None):
        return [p for p in self.pieces if p.group == g and (key is None or p.key == key)]

    def decor_pieces(self):
        """Decorations of this tileset as its original maps use them: {'sand': [...], 'rock': [...]},
        each piece a (count, {(dx, dy): tile}): a rectangle of the tileset sheet (boulders, wrecks,
        craters are drawn there as whole pictures) whose inner joins all occur in this tileset's
        maps and whose every outer side was seen next to plain sand / plain rock."""
        Hh, Vh = self.Hh, self.Vh
        ok = lambda t: t < D.TILES and t not in self.common and self.used_here[t] >= 2
        found = {"sand": [], "rock": []}
        for h in (1, 2, 3):
            for w in (1, 2, 3, 4):
                for y0 in range(D.TILES // D.ATLAS_W - h + 1):
                    for x0 in range(D.ATLAS_W - w + 1):
                        tl = [[(y0 + j) * D.ATLAS_W + x0 + i for i in range(w)] for j in range(h)]
                        if not all(ok(t) for r in tl for t in r):
                            continue
                        if any(Hh[(tl[j][i], tl[j][i + 1])] < 2 for j in range(h) for i in range(w - 1)):
                            continue
                        if any(Vh[(tl[j][i], tl[j + 1][i])] < 2 for j in range(h - 1) for i in range(w)):
                            continue
                        for kind, c in (("sand", "S"), ("rock", "R")):
                            if all((c, tl[j][0]) in Hh and (tl[j][-1], c) in Hh for j in range(h)) and \
                                    all((c, tl[0][i]) in Vh and (tl[-1][i], c) in Vh for i in range(w)):
                                n = min(self.used_here[t] for r in tl for t in r)
                                found[kind].append((n, x0, y0, w, h, tl))
        out = {"sand": [], "rock": []}
        for kind, lst in found.items():
            for n, x0, y0, w, h, tl in lst:
                # keep the largest pictures: drop a rectangle that lies inside a bigger one
                if any((a, b, c, d) != (x0, y0, w, h) and a <= x0 and b <= y0 and a + c >= x0 + w and b + d >= y0 + h
                       for _, a, b, c, d, _ in lst):
                    continue
                out[kind].append((n, {(i, j): tl[j][i] for j in range(h) for i in range(w)}))
        return out
