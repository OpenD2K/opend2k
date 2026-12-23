#!/usr/bin/env python3
"""Which triangles of the 3D models can the camera ever see, and from which side? (docs/3d-models.md "Visible sides")

    .venv/bin/python tools/models/visible_sides.py PACK [--also PACK2] [--only KEY,KEY] [--threads 5] [--views 4000]
                                                   [--out OTHERPACK] [--report FILE.json] [--check 200] [--dry-run] [--verify]

Works through PACK/models/{unit,building,props} and the pose variants with a mesh of their own (PACK/variants/KEY_unloadNN.glb)
and writes KEY.sides beside each KEY.glb (or into OTHERPACK): a byte per triangle, 1 = its front can be seen, 2 = its back can be seen, 0 = neither. The game
(render3d/model_gltf.cpp) then leaves out what nobody can see and draws the rest with back-face culling. The models themselves
are never touched, so an update of an installed pack fetches only these small files, and an older game, which does not know
them, draws everything as before. A file names the geometry it was made for; the game ignores it beside any other. What is done
and unchanged is skipped. --verify only looks: exit 1 when a file is missing or outdated.

How: every model is drawn in software from a few thousand directions of the camera (every yaw; from straight above down to 6.5
degrees above the horizon: the camera tilts to 66 degrees, half the picture's height adds 15, a very wide screen the rest), 8
samples per world pixel, and each triangle side that wins a sample anywhere is one that can be seen. The camera is far away
compared with a model, so parallel rays do.

Parts that move by themselves are looked at alone, over the directions they can turn through, and never count as hiding
anything: doors, arms, lifts, fans, dishes, flags, turrets, wheels, everything a pose variant moves. So the result holds in
every pose without a list of poses. Vehicles are looked at from a little below their own ground plane (slopes, a leaning
hull), aircraft from 32 degrees below (they bank). Track links and wheels that are part of the hull's mesh keep all their
triangles. NOT covered, so the game draws the whole model there: build-up and selling, wrecks and crashes, a unit in a worm's
mouth, cargo under a carryall, a vehicle being assembled in a hall. Skinned models (soldiers) are left as they are.

--also PACK2: another pack to look for pose variants in (default: the main pack beside PACK, whose variants the Reimagined
models use; what a pose moves or shows must not count as hidden, so without the main pack it stops). --check N: looks at N
new directions and prints how many screen pixels show a left-out side, at the largest size the model is ever drawn (12 px per
world px on a Retina display, simplified models 1.4).
Needs numpy, scipy and numba (the project venv).
"""
import argparse
import hashlib
import json
import math
import os
import re
import struct
import sys
import time

VERSION = 2  # of the result: part of the key that says a file is done
TILE = 32.0
CLOSEST = 12.0  # screen px per world px: zoom 6 (camera_smooth.hpp kMaxZoom3D) on a display with 2 px per point
SIMPLE = 44 / 32  # ... and the largest a simplified model (_lod1) is ever drawn (models.hpp lodPxPerTile_)
MAGIC = b"D2KSIDE1"  # u32 triangles, u32 0, u64 geometry(), 32 bytes source() (for this tool alone), a byte per triangle

if __name__ == "__main__":  # (before numba is loaded)
    _n = [a.split("=")[-1] if "=" in a else sys.argv[i + 1] for i, a in enumerate(sys.argv[:-1] + [sys.argv[-1]]) if a.startswith("--threads")]
    os.environ.setdefault("NUMBA_NUM_THREADS", _n[0] if _n else "5")

import numpy as np  # noqa: E402
import numba as nb  # noqa: E402

# Building parts that move by themselves: src/render3d/models_life.cpp lifeKind, models_factory.cpp (the workshops' and the
# repair pad's machines). Units: models.cpp buildWheels.
UPRIGHT = ("vane", "anemometer", "dish", "radar")  # they turn about an upright axis: seen from above only, as the building
TURNING = ("turbine", "fan", "rotor", "propeller", "flag", "searchlight")
MACHINES = ("bay_", "svc_")
WHEELS = ("wheel", "sprocket", "idler")
FLYERS = ("CARRYALL", "ORNITHOPTER", "CHOAM_FRIGATE")
TUMBLERS = ("DEATH_HAND_ROCKET",)

COMPONENT = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


# ---------------------------------------------------------------- GLB

def read_glb(path):
    d = open(path, "rb").read()
    if d[:4] != b"glTF":
        raise ValueError(f"{path}: not a GLB")
    n = struct.unpack("<I", d[12:16])[0]
    j = json.loads(d[20:20 + n])
    o = 20 + n
    size = struct.unpack("<I", d[o:o + 4])[0] if o + 8 <= len(d) else 0
    return j, d[o + 8:o + 8 + size]


def accessor(j, b, i):
    a = j["accessors"][i]
    v = j["bufferViews"][a["bufferView"]]
    t, c = COMPONENT[a["componentType"]], WIDTH[a["type"]]
    at, step = v.get("byteOffset", 0) + a.get("byteOffset", 0), v.get("byteStride", 0)
    size = np.dtype(t).itemsize * c
    if step and step != size:
        rows = np.lib.stride_tricks.as_strided(np.frombuffer(b, np.uint8, offset=at), (a["count"], size), (step, 1))
        return np.frombuffer(rows.tobytes(), t).reshape(a["count"], c)
    return np.frombuffer(b, t, a["count"] * c, at).reshape(a["count"], c)


def node_local(n):
    if "matrix" in n:
        return np.array(n["matrix"], float).reshape(4, 4).T
    x, y, z, w = n.get("rotation", [0, 0, 0, 1])
    m = np.eye(4)
    m[:3, :3] = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                          [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                          [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]) * np.array(n.get("scale", [1, 1, 1]))
    m[:3, 3] = n.get("translation", [0, 0, 0])
    return m


def node_world(nodes):
    parent = {c: i for i, n in enumerate(nodes) for c in n.get("children", [])}
    done = {}

    def of(i):
        if i not in done:
            done[i] = (of(parent[i]) if i in parent else np.eye(4)) @ node_local(nodes[i])
        return done[i]
    return [of(i) for i in range(len(nodes))], parent


# ---------------------------------------------------------------- the picture of triangle numbers

@nb.njit(cache=True, nogil=True)
def draw(V, T, N, depth, owner, count):
    """V: x, y in samples (y up), distance from the eye. First call (count empty): depth = the nearest distances, owner = triangle
    * 2 + (0 its front, 1 its back). Second: count[the same number] = the samples where it lies in one plane with their owner:
    the depth buffer of the graphics chip may prefer either."""
    n = depth.shape[0]
    for t in range(T.shape[0]):
        a, b, c = T[t, 0], T[t, 1], T[t, 2]
        ax, ay, bx, by, cx, cy = V[a, 0], V[a, 1], V[b, 0], V[b, 1], V[c, 0], V[c, 1]
        x0 = max(0, int(math.ceil(min(ax, bx, cx) - 0.5)))
        x1 = min(n - 1, int(math.floor(max(ax, bx, cx) - 0.5)))
        y0 = max(0, int(math.ceil(min(ay, by, cy) - 0.5)))
        y1 = min(n - 1, int(math.floor(max(ay, by, cy) - 0.5)))
        area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax)
        if x0 > x1 or y0 > y1 or area == 0.0:
            continue
        inv = 1.0 / area
        me = t * 2 + (0 if area > 0 else 1)
        da, db, dc = V[a, 2], V[b, 2], V[c, 2]
        ua, ub = (by - cy) * inv, (cy - ay) * inv
        for y in range(y0, y1 + 1):
            px, py = x0 + 0.5, y + 0.5
            wa = ((cx - bx) * (py - by) - (cy - by) * (px - bx)) * inv
            wb = ((ax - cx) * (py - cy) - (ay - cy) * (px - cx)) * inv
            for x in range(x0, x1 + 1):
                wc = 1.0 - wa - wb
                if wa >= -1e-6 and wb >= -1e-6 and wc >= -1e-6:
                    d = np.float32(wa * da + wb * db + wc * dc)
                    if count.shape[0]:
                        o = owner[y, x] >> 1
                        if o != t and d <= depth[y, x] + 0.02 and abs(N[t, 0] * N[o, 0] + N[t, 1] * N[o, 1] + N[t, 2] * N[o, 2]) > 0.9999:
                            count[me] += 1
                    elif d < depth[y, x]:
                        depth[y, x] = d
                        owner[y, x] = me
                wa += ua
                wb += ub


@nb.njit(parallel=True, cache=True)
def look(P, T, N, dirs, scale, n, centre, threads):
    """Per thread and triangle side the most samples it won in one view; and per view (back-facing, seen triangles)."""
    sides = T.shape[0] * 2
    best = np.zeros((threads, sides), np.uint32)
    views = np.zeros((dirs.shape[0], 2), np.int64)
    none = np.zeros(0, np.uint32)
    for k in nb.prange(threads):
        depth, owner, count = np.empty((n, n), np.float32), np.empty((n, n), np.int32), np.zeros(sides, np.uint32)
        V = np.empty((P.shape[0], 3), np.float32)
        for d in range(k, dirs.shape[0], threads):
            yaw, up = dirs[d, 0], dirs[d, 1]
            fx, fy, fz = math.sin(yaw) * math.cos(up), -math.sin(up), -math.cos(yaw) * math.cos(up)  # the way the eye looks
            rx, rz = math.cos(yaw), math.sin(yaw)                                                   # right on the screen
            ux, uy, uz = -rz * fy, rz * fx - rx * fz, rx * fy                                        # up on the screen
            for i in range(P.shape[0]):
                x, y, z = P[i, 0] - centre[0], P[i, 1] - centre[1], P[i, 2] - centre[2]
                V[i, 0] = (x * rx + z * rz) * scale + n * 0.5 + dirs[d, 2]
                V[i, 1] = (x * ux + y * uy + z * uz) * scale + n * 0.5 + dirs[d, 3]
                V[i, 2] = x * fx + y * fy + z * fz
            depth[:] = 1e30
            owner[:] = -1
            draw(V, T, N, depth, owner, none)
            for y in range(n):
                for x in range(n):
                    if owner[y, x] >= 0:
                        count[owner[y, x]] += 1
            if d % 4 == 0:  # (parts in one plane are so in every view)
                draw(V, T, N, depth, owner, count)
            for t in range(T.shape[0]):
                a, b, c = T[t, 0], T[t, 1], T[t, 2]
                if (V[b, 0] - V[a, 0]) * (V[c, 1] - V[a, 1]) - (V[b, 1] - V[a, 1]) * (V[c, 0] - V[a, 0]) <= 0:
                    views[d, 0] += 1
                if count[t * 2] or count[t * 2 + 1]:
                    views[d, 1] += 1
                    for s in range(t * 2, t * 2 + 2):
                        if count[s] > best[k, s]:
                            best[k, s] = count[s]
                        count[s] = 0
    return best, views


def directions(count, low, seed=0):
    """(yaw, height above the horizon, sample offset x, y): spread evenly over the part of the sphere above `low` degrees."""
    s0 = math.sin(math.radians(low))
    i = np.arange(count) + 0.5
    rng = np.random.default_rng(seed)
    d = np.zeros((count, 4))
    d[:, 0] = (i * math.pi * (3 - math.sqrt(5)) + seed) % (2 * math.pi)
    d[:, 1] = np.arcsin(np.clip(s0 + (1 - s0) * i / count, -1, 1))
    d[:, 2:] = rng.random((count, 2)) - 0.5
    ring = np.zeros((72, 4))  # and round the lowest edge, the most awkward views
    ring[:, 0], ring[:, 1] = np.arange(72) * math.pi / 36 + 0.01, math.radians(low)
    return np.concatenate([d, ring]) if low > -90 else d


# ---------------------------------------------------------------- a model

class Model:
    def __init__(self, path, kind, key, variants=()):
        self.path, self.kind, self.key = path, kind, key
        self.json, self.bin = read_glb(path)
        j = self.json
        self.nodes = nodes = j.get("nodes", [])
        self.skinned = bool(j.get("skins"))
        world, parent = node_world(nodes)
        rest = [node_local(n) for n in nodes]
        place = {i: world[i] for i in range(len(nodes))}
        size = {i: abs(np.linalg.det(world[i][:3, :3])) for i in range(len(nodes))}
        posed = set()  # nodes a pose variant moves; each is looked at where it is largest (hidden parts are modelled tiny)
        for v in variants:
            vn = read_glb(v)[0].get("nodes", [])
            if [n.get("name") for n in vn] != [n.get("name") for n in nodes]:
                continue
            vw, _ = node_world(vn)
            for i, n in enumerate(vn):
                if np.abs(node_local(n) - rest[i]).max() > 1e-5:
                    posed.add(i)
                if abs(np.linalg.det(vw[i][:3, :3])) > size[i] * 1.001:
                    size[i], place[i] = abs(np.linalg.det(vw[i][:3, :3])), vw[i]
        self.prims, points, tris, groups, self.group = [], [], [], [], {}
        self.shown = world[:]  # the matrices of the points below
        at = 0
        for i, n in enumerate(nodes):
            if "mesh" not in n:
                continue
            g = self.group.setdefault(self._part_of(i, parent, posed), len(self.group))
            for p, prim in enumerate(j["meshes"][n["mesh"]]["primitives"]):
                if prim.get("mode", 4) != 4:
                    continue
                m = self.shown[i] = place[i] if g else world[i]
                v = accessor(j, self.bin, prim["attributes"]["POSITION"]).astype(np.float64) @ m[:3, :3].T + m[:3, 3]
                t = (accessor(j, self.bin, prim["indices"]).astype(np.int64) if "indices" in prim else np.arange(len(v))).reshape(-1, 3)
                self.prims.append((n["mesh"], p, len(t)))
                points.append(v * TILE)
                tris.append(t + at)
                groups.append(np.full(len(t), g))
                at += len(v)
        self.P = np.concatenate(points) if points else np.zeros((0, 3))
        self.T = np.concatenate(tris) if tris else np.zeros((0, 3), np.int64)
        self.G = np.concatenate(groups) if groups else np.zeros(0, int)

    def _part_of(self, i, parent, posed):
        """(the outermost node this one moves with, how), (-1, "fixed") for the body. The body comes first: group 0."""
        self.group.setdefault((-1, "fixed"), 0)
        part = (-1, "fixed")
        while i is not None:
            name = self.nodes[i].get("name", "").lower()
            if name == "turret":
                return (i, "turret")
            if name.startswith(MACHINES) or i in posed:
                part = (i, "free")
            elif self.kind == "building" and name.startswith(UPRIGHT):
                part = (i, "upright")
            elif self.kind == "building" and name.startswith(TURNING) and "pole" not in name:
                part = (i, "free")
            elif self.kind == "unit" and name.startswith(WHEELS):
                part = (i, "free")
            i = parent.get(i)
        return part

    def low(self, how):
        """How far down (degrees above the horizon, seen from the model) the camera can be for such a part."""
        if how == "free" or self.key in TUMBLERS:
            return -90.0
        if self.kind == "building":
            return 6.5
        return -32.0 if self.key in FLYERS else -8.0

    def running_gear(self, sel):
        """Triangles of the hull's mesh that render3d/model_drive.cpp turns (2: wheels) or moves along (1: track links), else 0. Found
        a little more generously than there (rows of 8 or more equal small pieces, round pieces near the ground)."""
        from scipy.sparse import coo_matrix
        from scipy.sparse.csgraph import connected_components
        T = self.T[sel]
        q, inv = np.unique(np.round(self.P * 64).astype(np.int64), axis=0, return_inverse=True)
        W = inv.reshape(-1)[T]
        g = coo_matrix((np.ones(len(W) * 2), (np.r_[W[:, 0], W[:, 0]], np.r_[W[:, 1], W[:, 2]])), shape=(len(q), len(q)))
        piece = connected_components(g, directed=False)[1][W[:, 0]]
        ids, piece = np.unique(piece, return_inverse=True)
        lo, hi = np.full((len(ids), 3), 1e30), np.full((len(ids), 3), -1e30)
        for c in range(3):
            np.minimum.at(lo, piece, self.P[T[:, c]])
            np.maximum.at(hi, piece, self.P[T[:, c]])
        size, mid, ground = hi - lo, (hi + lo) / 2, lo[:, 1].min()
        gear = np.zeros(len(ids), np.int8)
        small = np.where(size.max(1) < 7)[0]
        order = small[np.lexsort((np.round(size[small, 0], 1), np.round(mid[small, 0], 1)))]
        key = np.c_[np.round(mid[order, 0], 1), np.round(size[order, 0], 1)]
        start = 0
        for k in range(1, len(order) + 1):
            if k == len(order) or np.abs(key[k] - key[k - 1]).max() > 0.11:
                if k - start >= 8:
                    gear[order[start:k]] = 1
                start = k
        r = size[:, 1:].max(1) / 2
        wheel = (r >= 0.8) & (np.abs(size[:, 1] - size[:, 2]) <= 0.24 * r) & (size[:, 0] <= 2.5 * r) & (lo[:, 1] <= ground + 0.4 * r + 0.6)
        for w in np.where(wheel)[0]:
            away = np.hypot(np.maximum(np.abs(lo[:, 1] - mid[w, 1]), np.abs(hi[:, 1] - mid[w, 1])),
                            np.maximum(np.abs(lo[:, 2] - mid[w, 2]), np.abs(hi[:, 2] - mid[w, 2])))
            gear[(away <= 1.5 * r[w]) & (lo[:, 0] >= lo[w, 0] - 1) & (hi[:, 0] <= hi[w, 0] + 1)] = 2
        return gear[piece]

    def look(self, sel, dirs, scale, threads):
        """(Per view group: the most samples each side of the triangles `sel` got in one view; per view: facing away, seen)"""
        used, inv = np.unique(self.T[sel], return_inverse=True)
        P, T = self.P[used], inv.reshape(-1, 3).astype(np.int64)
        N = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
        N /= np.maximum(np.linalg.norm(N, axis=1), 1e-20)[:, None]
        c = (P.min(0) + P.max(0)) / 2
        n = int(math.ceil(2 * np.linalg.norm(P - c, axis=1).max() * scale)) + 4
        return look(P.astype(np.float32), T, N.astype(np.float32), dirs, float(scale), n, c, threads)

    def sides(self, views, scale, threads):
        """The byte per triangle, and what the report wants to know."""
        out = np.zeros(len(self.T), np.uint8)
        back = seen = 0.0
        for (node, how), g in self.group.items():
            sel = np.where(self.G == g)[0]
            if not len(sel):
                continue
            low = self.low(how)
            best, per_view = self.look(sel, directions(views if g == 0 else max(400, views // 3), low), scale, threads)
            best = best.max(0).reshape(-1, 2)
            out[sel] = (best[:, 0] > 0) + 2 * (best[:, 1] > 0).astype(np.uint8)
            back += per_view[:, 0].mean()
            seen += per_view[:, 1].mean()
            if self.kind == "unit" and g == 0:
                gear = self.running_gear(sel) > 0
                if gear.any():  # all of it from the front; what is modelled inside out from behind
                    alone = self.look(sel[gear], directions(400, -90.0), scale, threads)[0].max(0).reshape(-1, 2)
                    out[sel[gear]] |= (1 + 2 * (alone[:, 1] > alone[:, 0])).astype(np.uint8)
        A, B, C = (self.P[self.T[:, k]] for k in range(3))
        flat = np.linalg.norm(np.cross(B - A, C - A), axis=1) < 1e-9
        out[flat] = 0  # no area at all
        return out, back / max(1, len(self.T)), seen / max(1, len(self.T))

    def check(self, sides, count, threads, px):
        """Screen px (at px per world px) that show a side which was left out, per view of the body from `count` new directions."""
        sel = np.where(self.G == 0)[0]
        if not len(sel):
            return np.zeros(1)
        left = np.c_[(sides[sel] & 1) == 0, (sides[sel] & 2) == 0].reshape(-1)
        wrong = []
        rng = np.random.default_rng(7)
        s0 = math.sin(math.radians(max(self.low("fixed"), -90)))
        for k in range(0, count, threads):
            d = np.zeros((threads, 4))
            d[:, 0], d[:, 1] = rng.random(threads) * 2 * math.pi, np.arcsin(s0 + rng.random(threads) * (1 - s0))
            best, _ = self.look(sel, d, 8.0, threads)
            wrong += [int(b[left].sum()) * (px / 8) ** 2 for b in best]
        return np.array(wrong)

    def write(self, path, sides, source):
        """KEY.sides: every triangle primitive in the file's order. A mesh two nodes share: what either of them shows."""
        marks, first = {}, 0
        for mesh, p, n in self.prims:
            marks[mesh, p] = marks.get((mesh, p), 0) | sides[first:first + n]
            first += n
        body, state = b"", np.uint64(0xcbf29ce484222325)
        for mesh, p, positions, indices in triangle_primitives(self.json, self.bin):
            n = (len(positions) if indices is None else len(indices)) // 3
            body += marks.get((mesh, p), np.full(n, 3, np.uint8)).tobytes()  # (a mesh no node shows: as before)
            for words in (positions, indices):
                if words is not None:
                    state = np.uint64(fnv(state, np.frombuffer(words.tobytes(), np.uint32)))  # (numba returns an int)
        with open(path + ".tmp", "wb") as f:
            f.write(MAGIC + struct.pack("<IIQ", len(body), 0, int(state)) + source + body)
        os.replace(path + ".tmp", path)


def triangle_primitives(j, b):
    """(mesh, primitive, positions, indices or None) in the file's order: what model_gltf.cpp SidesFile walks through."""
    for m, mesh in enumerate(j.get("meshes", [])):
        for p, prim in enumerate(mesh["primitives"]):
            if prim.get("mode", 4) == 4 and "POSITION" in prim["attributes"]:
                yield (m, p, np.ascontiguousarray(accessor(j, b, prim["attributes"]["POSITION"]), np.float32),
                       np.ascontiguousarray(accessor(j, b, prim["indices"]), np.uint32) if "indices" in prim else None)


@nb.njit(cache=True)
def fnv(h, words):
    """FNV-1a over 32-bit words."""
    for w in words:
        h = (h ^ np.uint64(w)) * np.uint64(0x100000001b3)
    return h


def source(files, views):
    """What a result depends on: this tool's version, the number of views, the model and its pose variants."""
    h = hashlib.sha256(f"{VERSION} {views}".encode())
    for f in files:
        h.update(open(f, "rb").read())
    return h.digest()


def made_from(path):
    """The source() a .sides file was made from, None = there is no such file."""
    try:
        with open(path, "rb") as f:
            head = f.read(56)
    except FileNotFoundError:
        return None
    return head[24:] if head[:8] == MAGIC else None


def variants_of(key, packs):
    for pack in packs:
        for d in (os.path.join(pack, "variants"), os.path.join(pack, "models", "variants")):
            if os.path.isdir(d):
                f = [os.path.join(d, n) for n in sorted(os.listdir(d)) if re.fullmatch(re.escape(key) + r"_(pose|unload|row)\d\d\.glb", n)]
                if f:
                    return f
    return []


def main_pack(pack, also):
    """The other packs to look for pose variants in: `also`, else the main pack beside `pack`."""
    beside = os.path.join(os.path.dirname(os.path.abspath(pack)), "opend2k-redesign")
    if also or os.path.basename(os.path.abspath(pack)) == "opend2k-redesign":
        return also
    if not os.path.isdir(beside):
        sys.exit(f"{beside} is not there: without the main pack's pose variants, parts that a pose shows would count as hidden (--also)")
    return [beside]


def models(pack, also):
    """(name, GLB, its pose variants, kind, key) of every model of the pack that may get a .sides file"""
    for kind in ("building", "unit", "props"):
        d = os.path.join(pack, "models", kind)
        for n in sorted(os.listdir(d)) if os.path.isdir(d) else []:
            if n.endswith(".glb") and not n.startswith("._"):
                key = re.sub(r"(_damaged)?(_lod1)?$", "", n[:-4])
                yield f"{kind}/{n[:-4]}", os.path.join(d, n), variants_of(key, [pack] + also), "building" if kind == "props" else kind, key
    d = os.path.join(pack, "variants")
    for n in sorted(os.listdir(d)) if os.path.isdir(d) else []:
        if re.fullmatch(r"[A-Z0-9_]+_unload\d\d\.glb", n) and read_glb(os.path.join(d, n))[0].get("meshes"):  # (else only its nodes move)
            yield f"variants/{n[:-4]}", os.path.join(d, n), [], "unit", re.sub(r"_unload\d\d$", "", n[:-4])


def outdated(pack, also, views=4000):
    """The .sides files that are missing or were made from something else."""
    bad = []
    for name, glb, variants, _, _ in models(pack, also):
        if made_from(glb[:-4] + ".sides") != source([glb] + variants, views) and not glb.endswith("_turret.glb") and not read_glb(glb)[0].get("skins"):
            bad.append(name + ".sides")
    return bad


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("pack")
    ap.add_argument("--out", default="", help="another pack folder to write to (default: PACK)")
    ap.add_argument("--also", action="append", default=[], help="another pack with pose variants (default: the main pack beside PACK)")
    ap.add_argument("--only", default="", help="comma-separated file names without .glb")
    ap.add_argument("--threads", type=int, default=5)
    ap.add_argument("--views", type=int, default=4000)
    ap.add_argument("--check", type=int, default=0)
    ap.add_argument("--report", default="")
    ap.add_argument("--dry-run", action="store_true", help="only the numbers, no files")
    ap.add_argument("--verify", action="store_true", help="only check that every file is there and up to date")
    a = ap.parse_args()
    a.also = main_pack(a.pack, a.also)
    if a.verify:
        bad = outdated(a.pack, a.also)
        for n in bad:
            print(f"missing or outdated: {n}")
        sys.exit(1 if bad else 0)
    nb.set_num_threads(a.threads)
    only = {k for k in a.only.split(",") if k}
    report = {}
    for key_, src, variants, kind, key in models(a.pack, a.also):
        name = os.path.basename(src)
        if only and name[:-4] not in only:
            continue
        dst = os.path.join(a.out or a.pack, os.path.relpath(src, a.pack))[:-4] + ".sides"
        made = source([src] + variants, a.views)
        if not a.dry_run and made_from(dst) == made:
            continue
        t0 = time.time()
        m = Model(src, kind, key, variants)
        if m.skinned or not len(m.T) or name.endswith("_turret.glb"):  # (*_turret.glb: for the 2D pictures only)
            print(f"{name[:-4]:34s} {len(m.T):6d} triangles: drawn whole", flush=True)
            if not a.dry_run and os.path.exists(dst):  # (made from an older version of the model)
                os.remove(dst)
            continue
        simple = name.endswith("_lod1.glb")
        sides, back, seen = m.sides(max(400, a.views // 3) if simple else a.views, 4.0 if simple else 8.0, a.threads)
        front, rear = (sides & 1) > 0, (sides & 2) > 0
        r = {"triangles": len(sides), "vertices": int(sum(j["count"] for j in _positions(m))), "never": int((sides == 0).sum()),
             "two_sided": int((front & rear).sum()), "back_only": int((rear & ~front).sum()),
             "vertices_needed": int(len(np.unique(m.T[sides > 0]))), "back_facing_per_view": round(back, 3), "seen_per_view": round(seen, 3)}
        text = (f"{name[:-4]:34s} {len(sides):6d} triangles, {100 * r['never'] / len(sides):4.1f} % never seen, {100 * r['two_sided'] / len(sides):4.1f} % from both "
                f"sides, {100 * r['back_only'] / len(sides):4.1f} % only from behind; one view: {100 * back:4.1f} % face away, {100 * seen:4.1f} % seen")
        if a.check:
            w = m.check(sides, a.check, a.threads, SIMPLE if simple else CLOSEST)
            r["check"] = {"mean": round(float(w.mean()), 2), "p95": float(np.percentile(w, 95)), "worst": float(w.max())}
            text += f"; left-out px per view {w.mean():.2f}, worst {w.max():.0f}"
        print(f"{text}  ({time.time() - t0:.0f} s)", flush=True)
        report[key_ + ".glb"] = r
        if not a.dry_run:
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            m.write(dst, sides, made)
    if a.report:
        old = json.load(open(a.report)) if os.path.exists(a.report) else {}
        json.dump({**old, **report}, open(a.report, "w"), indent=1, sort_keys=True)
    t = sum(r["triangles"] for r in report.values())
    if t:
        print(f"{len(report)} models, {t} triangles, {100 * sum(r['never'] for r in report.values()) / t:.1f} % never seen")


def _positions(m):
    return [m.json["accessors"][m.json["meshes"][mesh]["primitives"][p]["attributes"]["POSITION"]] for mesh, p, _ in m.prims]


if __name__ == "__main__":
    main()
