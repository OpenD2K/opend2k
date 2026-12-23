#!/usr/bin/env python3
"""Simpler versions of the 3D models for the sizes they have on the screen (docs/3d-models.md "Levels of detail")

    .venv/bin/python tools/models/model_levels.py PACK [--only KEY,KEY] [--out OTHERPACK] [--also MAINPACK] [--threads 5]
                                                  [--pictures DIR] [--report FILE.json] [--verify]

Writes KEY.lods beside each KEY.glb of PACK/models/{building,unit,props} and beside the pose variants with a mesh of their own
(PACK/variants/KEY_unloadNN.glb). The models themselves are never touched. Run tools/models/visible_sides.py first: what nobody can see
is left out here too. A file names the geometry it was made for; the game ignores it beside any other, and a model without one is
drawn as before. What is done and unchanged is skipped. --verify only looks: exit 1 when a .sides or .lods file of the pack is
missing or older than what it was made from (tools/release/package_artpack.sh).

Each model gets up to three levels, each good up to a size on the screen (SIZES: real pixels per world pixel):

1. Shape. A model is hundreds of loose parts: plates, bolts, track links, pipes. Seen from many sides at that size, those parts stay
   without which the picture would be wrong in depth or outline by about a pixel; all others are only marks on what lies under them. Each
   part that stays is simplified on its own, by less than half a pixel (meshoptimizer), and what then never shows is dropped.
2. Surface. The triangles left are unwrapped onto a small sheet and the full model's visible surface is baked onto it: colour, house paint, lamps,
   occlusion, roughness, metal, relief. So paint, emblems, windows and lamps stay exactly where they are, to the pixel. Faces narrower than about two
   pixels get the colours of their corners instead.

Every new corner is a corner of the full model (its number is stored, not its place), so turrets, wheels, track links, doors, flags
and the soldiers' joints move as before. Parts that move by themselves are kept and baked apart from what they hide. Soldiers are looked at in
poses from all of their animations.
Needs numpy, scipy, numba and Pillow (the project venv) and a C++ compiler (third_party/meshoptimizer is built into the temp folder).
"""
import argparse
import ctypes
import glob
import hashlib
import heapq
import io
import json
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
if __name__ == "__main__":  # (before numba is loaded)
    _n = [a.split("=")[-1] if "=" in a else sys.argv[i + 1] for i, a in enumerate(sys.argv[:-1] + [sys.argv[-1]]) if a.startswith("--threads")]
    os.environ.setdefault("NUMBA_NUM_THREADS", _n[0] if _n else "5")

import numpy as np  # noqa: E402
import numba as nb  # noqa: E402
from PIL import Image  # noqa: E402
from scipy.ndimage import distance_transform_edt  # noqa: E402
from scipy.sparse import coo_matrix  # noqa: E402
from scipy.sparse.csgraph import connected_components  # noqa: E402
from scipy.spatial import cKDTree  # noqa: E402

import visible_sides as vs  # noqa: E402

VERSION = 6  # of the result: part of the key that says a file is done
MAGIC = b"D2KLODS1"
TILE = vs.TILE
SIZES = (3.2, 1.6, 0.8)  # real screen pixels per world pixel up to which each level is shown
SHAPE = 0.4   # px: how far a part's shape may be off
DEPTH = 1.5   # px: a part that rises less than this over what is under it is only baked
CLOSE = 0.8   # px: a part this near under another one's face is baked onto that too
LINKS = (8, 8, 12)  # px of a track link's whole surface from which it runs, for each of the SIZES
AREA = 4      # px of one picture that must be at the wrong depth before a part has to stay (missing in the outline: 1)
OUTLINE = (0.04, 0.05, 0.1)  # share of the outline's area that all missing parts together may cost, for each of the SIZES
TEXELS = 1.0  # per screen px on the sheets
NARROW = 1.8  # texels: a group of faces narrower than this gets no place on the sheet, only the colours of its corners
SHARPEN = 0.4  # against what the texture filter blurs
GROOVES = 0.6  # how much darker a groove is that is only baked (in the full model the sun's shadow and the ambient occlusion fill it)
LAMPS = 8.0    # how much more the colour of a lamp counts than that of what is round it
EDGE = (15, 20, 30)  # degrees: corners of a level whose normals are closer than this become one (25 more where a normal map evens it out)
DULL = 0.4     # roughness of a narrow face without a map whose surface is a mirror
AMBIENT = 0.5  # the sky's share of the light: what the occlusion darkens
WORTH = 0.7   # a level is left out when it has more than this share of the next finer one's triangles
SAMPLES = 3   # per px and axis of the test pictures
Image.MAX_IMAGE_PIXELS = None


# ---------------------------------------------------------------- meshoptimizer (third_party, MIT)

def _library():
    src = os.path.join(HERE, "..", "..", "third_party", "meshoptimizer")
    files = [os.path.join(src, f) for f in ("simplifier.cpp", "allocator.cpp")]
    h = hashlib.sha256(b"".join(open(f, "rb").read() for f in files)).hexdigest()[:16]
    lib = os.path.join(tempfile.gettempdir(), f"opend2k-meshoptimizer-{h}.{'dylib' if sys.platform == 'darwin' else 'so'}")
    if not os.path.exists(lib):
        cc = next((c for c in (os.environ.get("CXX"), "c++", "clang++", "g++") if c and shutil.which(c)), None)
        if not cc:
            sys.exit("model_levels.py needs a C++ compiler (c++, clang++ or g++)")
        subprocess.run([cc, "-std=c++11", "-O2", "-shared", "-fPIC", "-o", lib + ".tmp", *files], check=True)
        os.replace(lib + ".tmp", lib)
    fn = ctypes.CDLL(lib).meshopt_simplify
    fn.restype = ctypes.c_size_t
    p, z = ctypes.c_void_p, ctypes.c_size_t
    fn.argtypes = [p, p, z, p, z, z, z, ctypes.c_float, ctypes.c_uint, p]
    return fn


_simplify = None


def simplify(X, T, error):
    """T (indices into X, welded) with fewer triangles; no corner off by more than about `error`."""
    global _simplify
    if _simplify is None:
        _simplify = _library()
    if not len(T):
        return T
    X, I = np.ascontiguousarray(X, np.float32), np.ascontiguousarray(T.ravel(), np.uint32)
    out, absolute = np.empty(len(I), np.uint32), 4
    n = _simplify(out.ctypes.data, I.ctypes.data, len(I), X.ctypes.data, len(X), 12, 0, error, absolute, None)
    return out[:n].reshape(-1, 3).astype(np.int64)


# ---------------------------------------------------------------- drawing

@nb.njit(nogil=True, cache=True, fastmath=True)
def raster(S, T, w, h, depth, owner):
    """S: x, y in samples (y up), distance. The nearest triangle that faces the eye per sample, the first of equals."""
    depth[:] = 1e30
    owner[:] = -1
    for t in range(T.shape[0]):
        a, b, c = T[t, 0], T[t, 1], T[t, 2]
        ax, ay, bx, by, cx, cy = S[a, 0], S[a, 1], S[b, 0], S[b, 1], S[c, 0], S[c, 1]
        area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax)
        if area <= 0:
            continue
        x0, x1 = max(0, int(math.ceil(min(ax, bx, cx) - 0.5))), min(w - 1, int(math.floor(max(ax, bx, cx) - 0.5)))
        y0, y1 = max(0, int(math.ceil(min(ay, by, cy) - 0.5))), min(h - 1, int(math.floor(max(ay, by, cy) - 0.5)))
        if x0 > x1 or y0 > y1:
            continue
        inv = 1.0 / area
        da, db, dc = S[a, 2], S[b, 2], S[c, 2]
        ua, ub = (by - cy) * inv, (cy - ay) * inv
        for y in range(y0, y1 + 1):
            px, py = x0 + 0.5, y + 0.5
            wa = ((cx - bx) * (py - by) - (cy - by) * (px - bx)) * inv
            wb = ((ax - cx) * (py - cy) - (ay - cy) * (px - cx)) * inv
            for x in range(x0, x1 + 1):
                wc = 1.0 - wa - wb
                if wa >= -1e-6 and wb >= -1e-6 and wc >= -1e-6:
                    d = np.float32(wa * da + wb * db + wc * dc)
                    if d < depth[y, x] - 2e-3:
                        depth[y, x] = d
                        owner[y, x] = t
                wa += ua
                wb += ub


@nb.njit(nogil=True, cache=True, fastmath=True)
def weights(S, T, owner, ys, xs, out):
    """Barycentric weights of the samples (ys, xs) in their triangles."""
    for k in range(ys.shape[0]):
        t = owner[ys[k], xs[k]]
        a, b, c = T[t, 0], T[t, 1], T[t, 2]
        ax, ay, bx, by, cx, cy = S[a, 0], S[a, 1], S[b, 0], S[b, 1], S[c, 0], S[c, 1]
        inv, px, py = 1.0 / ((bx - ax) * (cy - ay) - (by - ay) * (cx - ax)), xs[k] + 0.5, ys[k] + 0.5
        out[k, 0] = ((cx - bx) * (py - by) - (cy - by) * (px - bx)) * inv
        out[k, 1] = ((ax - cx) * (py - cy) - (ay - cy) * (px - cx)) * inv
        out[k, 2] = 1.0 - out[k, 0] - out[k, 1]


@nb.njit(nogil=True, cache=True, fastmath=True)
def shown(S, T, depth, near, uv, ch, lo, hi):
    """Widens lo, hi (per group of faces ch) to the places uv of all samples that lie at most `near` behind the depth picture."""
    h, w = depth.shape
    for t in range(T.shape[0]):
        a, b, c = T[t, 0], T[t, 1], T[t, 2]
        ax, ay, bx, by, cx, cy = S[a, 0], S[a, 1], S[b, 0], S[b, 1], S[c, 0], S[c, 1]
        area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax)
        if area <= 0:
            continue
        x0, x1 = max(0, int(math.ceil(min(ax, bx, cx) - 0.5))), min(w - 1, int(math.floor(max(ax, bx, cx) - 0.5)))
        y0, y1 = max(0, int(math.ceil(min(ay, by, cy) - 0.5))), min(h - 1, int(math.floor(max(ay, by, cy) - 0.5)))
        inv, g = 1.0 / area, ch[t]
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                px, py = x + 0.5, y + 0.5
                wa = ((cx - bx) * (py - by) - (cy - by) * (px - bx)) * inv
                wb = ((ax - cx) * (py - cy) - (ay - cy) * (px - cx)) * inv
                wc = 1.0 - wa - wb
                if wa < -1e-6 or wb < -1e-6 or wc < -1e-6 or wa * S[a, 2] + wb * S[b, 2] + wc * S[c, 2] > depth[y, x] + near:
                    continue
                for i in range(2):
                    v = wa * uv[t, 0, i] + wb * uv[t, 1, i] + wc * uv[t, 2, i]
                    if v < lo[g, i]:
                        lo[g, i] = v
                    if v > hi[g, i]:
                        hi[g, i] = v


def axes(yaw, up):
    """Right, up and view direction of a far camera (visible_sides.py look())."""
    f = np.array([math.sin(yaw) * math.cos(up), -math.sin(up), -math.cos(yaw) * math.cos(up)])
    r = np.array([math.cos(yaw), 0, math.sin(yaw)])
    return r, np.array([-r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1]]), f


# ---------------------------------------------------------------- the full model

def to_srgb(x):
    x = np.clip(x, 0, 1)
    return np.where(x <= 0.0031308, x * 12.92, 1.055 * np.maximum(x, 1e-9) ** (1 / 2.4) - 0.055)


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)


class Full(vs.Model):
    """A GLB as model_gltf.cpp reads it. Corners are numbered as there: node after node, primitive after primitive."""

    def __init__(self, path, kind, key, variants=()):
        super().__init__(path, kind, key, variants)
        j, b = self.json, self.bin
        self.world = [vs.node_world(j["nodes"])[0]]
        names = [n.get("name") for n in j["nodes"]]
        for v in variants:
            vn = vs.read_glb(v)[0].get("nodes", [])
            if [n.get("name") for n in vn] == names:
                self.world.append(vs.node_world(vn)[0])
        lay, norm, uv, rgb, node, mat, joints, bones = [], [], [], [], [], [], [], []
        mats = j.get("materials", [])
        texd = [k for k, m in enumerate(mats) if "baseColorTexture" in m.get("pbrMetallicRoughness", {})]
        assert len(texd) <= 1, f"{path}: more than one textured material"
        for i, n in enumerate(j["nodes"]):
            if "mesh" not in n:
                continue
            for p in j["meshes"][n["mesh"]]["primitives"]:
                if p.get("mode", 4) != 4:
                    continue
                a = p["attributes"]
                q = vs.accessor(j, b, a["POSITION"]).astype(np.float64)
                m = p.get("material", -1)
                lay.append(q)
                norm.append(vs.accessor(j, b, a["NORMAL"]).astype(np.float64))
                uv.append(vs.accessor(j, b, a["TEXCOORD_0"]).astype(np.float64) if "TEXCOORD_0" in a else np.zeros((len(q), 2)))
                c = np.ones((len(q), 3)) * (mats[m].get("pbrMetallicRoughness", {}).get("baseColorFactor", [1, 1, 1])[:3] if m >= 0 else 1)
                if "COLOR_0" in a:
                    k = vs.accessor(j, b, a["COLOR_0"])
                    c = c * (k[:, :3] / (1 if k.dtype == np.float32 else np.iinfo(k.dtype).max))
                rgb.append(to_srgb(c))
                node.append(np.full(len(q), i))
                mat.append(np.full(len(q), m if "TEXCOORD_0" in a or m not in texd else -1))
                if self.skinned:
                    joints.append(vs.accessor(j, b, a["JOINTS_0"]).astype(np.int64))
                    w = vs.accessor(j, b, a["WEIGHTS_0"])
                    bones.append(w / (1.0 if w.dtype == np.float32 else np.iinfo(w.dtype).max))
        self.lay, self.lnorm, self.uv, self.rgb = (np.concatenate(x) for x in (lay, norm, uv, rgb))
        self.node, self.mat = np.concatenate(node), np.concatenate(mat)
        self.textured = np.isin(self.mat, texd)
        self._materials(mats, texd[0] if texd else None)
        turrets = set()
        parent = {c: i for i, n in enumerate(j["nodes"]) for c in n.get("children", [])}
        for i in range(len(j["nodes"])):
            k = i
            while k is not None:
                if j["nodes"][k].get("name", "").lower() == "turret":
                    turrets.add(i)
                k = parent.get(k)
        self.on_turret = np.isin(self.node, list(turrets))
        if self.skinned:
            self._bones(np.concatenate(joints), np.concatenate(bones))
        # as large as each node is ever shown (Model's own points): what is simplified and baked
        self.big = self.P if not self.skinned else self.at(self.scenes()[0])[0]
        self.bignorm = self._bignormals()

    def _image(self, tex):
        v = self.json["bufferViews"][self.json["images"][self.json["textures"][tex["index"]]["source"]]["bufferView"]]
        im = Image.open(io.BytesIO(self.bin[v.get("byteOffset", 0):v.get("byteOffset", 0) + v["byteLength"]]))
        return np.asarray(im.convert("RGBA" if im.mode in ("RGBA", "LA", "PA") else "RGB")).astype(np.float32)

    def _materials(self, mats, texd):
        n = max(1, len(mats))
        self.m_house, self.m_lit, self.m_rough, self.m_metal = np.zeros(n), np.ones(n), np.ones(n), np.zeros(n)
        self.base = self.orm = self.relief = self.glow = None
        for k, m in enumerate(mats):  # (as loadGltfModel)
            pbr, name = m.get("pbrMetallicRoughness", {}), m.get("name", "")
            self.m_house[k] = name.startswith("HOUSE")
            self.m_rough[k], self.m_metal[k] = np.clip(pbr.get("roughnessFactor", 1.0), 0, 0.98), np.clip(pbr.get("metallicFactor", 1.0), 0, 1)
            if max(m.get("emissiveFactor", [0])) > 0.05:
                self.m_lit[k] = 0.0 if any(g in name.upper() for g in ("GLOW", "LIGHT", "LAMP", "FLASH")) else 0.35
        self.pbr = False
        if texd is None:
            return
        m = mats[texd]
        self.base = self._image(m["pbrMetallicRoughness"]["baseColorTexture"])[..., :3]
        if "emissiveTexture" in m:
            k = max(m.get("emissiveFactor", [0])) * m.get("extensions", {}).get("KHR_materials_emissive_strength", {}).get("emissiveStrength", 1.0)
            if k > 0:
                self.glow = np.minimum(self._image(m["emissiveTexture"])[..., :3].max(2) * k, 255)
        if "normalTexture" in m:
            self.pbr, self.relief = True, self._image(m["normalTexture"])[..., :2] / 127.5 - 1.0
            mr = m["pbrMetallicRoughness"].get("metallicRoughnessTexture")
            if mr:
                a = self._image(mr)
                ao = m.get("occlusionTexture", {}).get("index") == mr["index"] or (
                    "occlusionTexture" in m and self.json["textures"][m["occlusionTexture"]["index"]]["source"] == self.json["textures"][mr["index"]]["source"])
                self.orm = np.stack([a[..., 0] if ao else np.full(a.shape[:2], 255.0), a[..., 1] * self.m_rough[texd] / 0.98 if self.m_rough[texd] >= 0.98 else a[..., 1] * self.m_rough[texd],
                                     a[..., 2] * self.m_metal[texd], a[..., 3] if a.shape[2] == 4 else np.zeros(a.shape[:2])], 2)
            else:
                self.orm = np.tile(np.array([255.0, 255 * self.m_rough[texd], 255 * self.m_metal[texd], 0]), (4, 4, 1))

    # -- poses

    def _bones(self, joints, weight):
        j, skin = self.json, self.json["skins"][0]
        self.jn = np.array(skin["joints"])
        ibm = vs.accessor(j, self.bin, skin["inverseBindMatrices"]).astype(np.float64).reshape(-1, 4, 4).transpose(0, 2, 1)
        self.ibm, self.jw, self.ji = ibm, weight / np.maximum(weight.sum(1, keepdims=True), 1e-9), joints

    def _animated(self, anim, t):
        """The nodes' world matrices of animation `anim` at time t."""
        nodes = [dict(n) for n in self.json["nodes"]]
        a = self.json["animations"][anim]
        for c in a["channels"]:
            s, i, path = a["samplers"][c["sampler"]], c["target"].get("node"), c["target"]["path"]
            if i is None or path == "weights":
                continue
            at = vs.accessor(self.json, self.bin, s["input"])[:, 0]
            v = vs.accessor(self.json, self.bin, s["output"]).astype(np.float64)
            k = int(np.clip(np.searchsorted(at, t, side="right") - 1, 0, len(at) - 1))
            q = v[k]
            if s.get("interpolation", "LINEAR") == "LINEAR" and k + 1 < len(at) and at[k + 1] > at[k]:
                f, e = np.clip((t - at[k]) / (at[k + 1] - at[k]), 0, 1), v[k + 1]
                q = q * (1 - f) + (e if path != "rotation" or q @ e >= 0 else -e) * f
                q = q / np.linalg.norm(q) if path == "rotation" else q
            nodes[i].pop("matrix", None)
            nodes[i][path] = q.tolist()
        return vs.node_world(nodes)[0]

    def scenes(self):
        """What the pictures show: (world matrices, "all", or 0: only what never moves by itself, or one moving part alone)."""
        if hasattr(self, "_scenes"):
            return self._scenes
        if self.skinned:
            poses = [self.world[0]]
            for k, a in enumerate(self.json.get("animations", [])):
                end = max(float(vs.accessor(self.json, self.bin, s["input"])[-1, 0]) for s in a["samplers"])
                poses += [self._animated(k, end * f) for f in (0.0, 0.5)]
            self._scenes = [(w, "all") for w in poses]
        else:
            step = max(1, (len(self.world) - 1 + 5) // 6) if self.key != "WALL" else 1
            self._scenes = [(w, "all") for w in self.world[:1] + self.world[1::step]]
            if len(self.group) > 1:  # a gate open, a turret turned: the body and everything that moves, each alone and as large as it gets
                self._scenes += [(self.shown, int(g)) for g in np.unique(self.G)]
        return self._scenes

    def at(self, scene):
        """Points (world px) and normals of all corners in a scene."""
        w = scene[0]
        if self.skinned:
            m = np.stack([w[n] for n in self.jn]) @ self.ibm
            k = (m[self.ji] * self.jw[..., None, None]).sum(1)
        else:
            k = np.stack(w)[self.node]
        r = k[:, :3, :3]
        det = np.linalg.det(r)
        inv = np.linalg.inv(np.where(np.abs(det)[:, None, None] > 1e-12, r, np.eye(3)))
        return (np.einsum("nij,nj->ni", r, self.lay) + k[:, :3, 3]) * TILE, unit(np.einsum("nji,nj->ni", inv, self.lnorm))

    def _bignormals(self):
        if self.skinned:
            return self.at(self.scenes()[0])[1]
        best = {}
        for i in np.unique(self.node):
            best[i] = max(range(len(self.world)), key=lambda k: abs(np.linalg.det(self.world[k][i][:3, :3])))
        out = np.zeros_like(self.lnorm)
        for i, k in best.items():
            s, r = self.node == i, self.world[k][i][:3, :3]
            out[s] = self.lnorm[s] @ np.linalg.inv(r if abs(np.linalg.det(r)) > 1e-12 else np.eye(3))
        return unit(out)


# ---------------------------------------------------------------- parts

def weld(X, extra=None):
    """Corners at the same place get the same number."""
    k = np.round(X * 4096).astype(np.int64)
    if extra is not None:
        k = np.c_[k, extra]
    return np.unique(k, axis=0, return_inverse=True)[1].ravel()


def pieces(T, n):
    """Which loose part each of the n points belongs to (points joined by triangles)."""
    g = coo_matrix((np.ones(2 * len(T), np.uint8), (np.r_[T[:, 0], T[:, 1]], np.r_[T[:, 1], T[:, 2]])), (n, n))
    return connected_components(g, directed=False)[1]


class Parts:
    """The model as loose parts, and what they are made of"""

    def __init__(self, m, marks):
        self.m, self.marks = m, marks
        moving = m.G[:, None] > 0
        n = len(m.big)
        fixed = np.ones(n, bool)
        fixed[np.unique(m.T[moving[:, 0]])] = False
        # corners weld within what moves together: a node, the whole fixed body, a joint of a soldier
        together = np.where(fixed & (not m.skinned), -1, m.node)
        w = whole = weld(m.big, together)
        # what a corner says for all of a large face (house paint without a map, lit by the sun or shining by itself): its edge stays a seam
        kind = 2 * np.rint(2 * m.m_lit[np.maximum(m.mat, 0)]).astype(np.int64) + ((m.m_house[np.maximum(m.mat, 0)] > 0) & (not m.pbr))
        if np.ptp(kind):
            w = weld(m.big, together * 8 + kind)
        self.first = np.zeros(w.max() + 1, np.int64)
        self.first[w[::-1]] = np.arange(n)[::-1]
        self.place = whole[self.first]  # the same for both sides of such a seam
        self.X, self.T = m.big[self.first], w[m.T]
        ok = (self.T[:, 0] != self.T[:, 1]) & (self.T[:, 1] != self.T[:, 2]) & (self.T[:, 0] != self.T[:, 2]) & (marks != 255)
        self.src = np.flatnonzero(ok)  # the model's triangles
        self.T = self.T[ok]
        self.isl = pieces(self.place[self.T], whole.max() + 1)[self.place]
        self.n = self.isl.max() + 1
        self.t_isl = self.isl[self.T[:, 0]]
        self.seen = np.bincount(self.t_isl, marks[ok] > 0, self.n) > 0
        self.sheetlike = np.bincount(self.t_isl, (marks[ok] & 2) > 0, self.n) > 0  # its back shows too: a flag, an awning
        a, b, c = (self.X[self.T[:, k]] for k in range(3))
        self.area = np.bincount(self.t_isl, np.linalg.norm(np.cross(b - a, c - a), axis=1) / 2, self.n)
        # what is baked together: everything that moves together; wheels and track links apart from the hull they run on
        group = m.G[self.src].copy()
        self.gear = np.zeros(self.n, np.int64)  # 1: a track link, 2: of a wheel
        if m.kind == "unit" and not m.skinned:
            s = np.flatnonzero(m.G == 0)
            if len(s):
                g = np.zeros(len(m.T), np.int64)
                g[s] = m.running_gear(s)
                np.maximum.at(self.gear, self.t_isl, g[self.src])
                group = np.where(self.gear[self.t_isl] > 0, group.max() + 1, group)
        self.group = np.zeros(self.n, np.int64)
        self.group[self.t_isl] = group
        k = np.maximum(m.mat[m.T[self.src, 0]], 0)
        self.paint = np.bincount(self.t_isl, m.m_house[k] * (marks[ok] > 0), self.n) > 0
        self.lamp = np.bincount(self.t_isl, (m.m_lit[k] == 0) & (marks[ok] > 0), self.n) > 0
        self.shapes = {}

    def simplified(self, error):
        """Every part made simpler on its own -> triangles (both sides of sheets)."""
        if error in self.shapes:
            return self.shapes[error]
        T = simplify(self.X, self.T, error) if error else self.T
        for e in (error / 3, error / 9, 0):  # thin things (aerials, rails) must not collapse
            a, b, c = (self.X[T[:, k]] for k in range(3))
            area = np.bincount(self.isl[T[:, 0]], np.linalg.norm(np.cross(b - a, c - a), axis=1) / 2, self.n) if len(T) else np.zeros(self.n)
            lost = self.seen & (area < 0.6 * self.area)
            if not lost.any():
                break
            s = self.T[lost[self.t_isl]]
            T = np.concatenate([T[~lost[self.isl[T[:, 0]]]], simplify(self.X, s, e) if e else s])
        back = self.sheetlike[self.isl[T[:, 0]]]
        T = np.concatenate([T[self.seen[self.isl[T[:, 0]]]], T[back & self.seen[self.isl[T[:, 0]]]][:, [0, 2, 1]]])
        self.shapes[error] = T
        return T


# ---------------------------------------------------------------- the test pictures

class Pictures:
    """The full model from many sides at `size` px per world px: which triangle, how far"""

    def __init__(self, parts, size, count, pool, seed=1):
        m = self.m = parts.m
        self.parts, self.size, self.pool, self.k = parts, size, pool, size * SAMPLES
        rng, self.views = np.random.default_rng(seed), []
        low = 24.0 if m.kind != "unit" else (-20.0 if m.key in vs.FLYERS else 5.0)
        inv = np.full(len(m.T), -1)
        inv[parts.src] = parts.t_isl
        front, back = (np.flatnonzero((parts.marks & bit > 0) & (inv >= 0)) for bit in (1, 2))
        src, self.fronts = np.concatenate([front, back]), len(front)
        self.full, self.full_isl, g = np.concatenate([m.T[front], m.T[back][:, [0, 2, 1]]]).astype(np.int32), inv[src], m.G[src]
        self.shown, self.of_node = g, np.zeros(len(m.nodes), np.int64)
        self.of_node[m.node[m.T[:, 0]]] = m.G
        scenes = m.scenes()
        everything = [s for s in scenes if s[1] == "all"]
        plan = [everything[int(i * len(everything) / max(count, len(everything)))] if len(everything) > count else everything[i % len(everything)] for i in range(count)]
        # (what moves may turn any side to the camera: a gate that hangs under the ceiling now)
        every = {k: h[1] == "free" for h, k in m.group.items()}
        for s in scenes:
            if s[1] != "all" and (g == s[1]).any():
                plan += [s] * (min(2 * count // 3, max(count // 3, 6 * count // len(every))) if every[s[1]] else count // 2)
        placed = {}
        for v, s in enumerate(plan):
            yaw, up = 2 * math.pi * ((v * 0.618034 + 0.03) % 1), math.radians(low + (82.0 - low) * ((v * 0.754878) % 1))
            if s[1] != "all" and every[s[1]]:
                up = 0.97 * math.asin(2 * ((v * 0.754878) % 1) - 1)
            if id(s[0]) not in placed:
                placed[id(s[0])] = m.at(s)
            self.views.append((yaw, up, s, placed[id(s[0])], rng.random(2)))
        self.ref = list(pool.map(self._reference, self.views))

    def _reference(self, view):
        yaw, up, scene, (P, _), off = view
        r, u, f = axes(yaw, up)
        S = np.stack([P @ r * self.k, P @ u * self.k, P @ f], 1)
        T = self.full[self.parts_of(scene[1], self.shown)]
        a = S[T.ravel()][:, :2]
        lo, hi = a.min(0), a.max(0)
        w, h = (int(math.ceil((hi[q] - lo[q]) / SAMPLES)) + 4 for q in (0, 1))
        S[:, :2] += SAMPLES * (1.5 + off) - lo
        S = np.ascontiguousarray(S, np.float32)
        depth, owner = self.draw(S, T, w, h)
        back = np.flatnonzero(self.parts_of(scene[1], self.shown))
        return S, w, h, depth, np.where(owner >= 0, back[np.maximum(owner, 0)], -1).astype(np.int32)

    @staticmethod
    def parts_of(what, group):
        return np.ones(len(group), bool) if what == "all" else group == what

    @staticmethod
    def draw(S, T, w, h):
        depth, owner = np.empty((h * SAMPLES, w * SAMPLES), np.float32), np.empty((h * SAMPLES, w * SAMPLES), np.int32)
        raster(S, np.ascontiguousarray(T, np.int32), w * SAMPLES, h * SAMPLES, depth, owner)
        return depth, owner

    def shown_in(self, k, T):
        """Which of these triangles (corners of the full model) belong into view k."""
        return np.flatnonzero(self.parts_of(self.views[k][2][1], self.of_node[self.m.node[T[:, 0]]]))

    def level(self, T):
        """The same views of other triangles (corners of the full model) -> (depth, owner) per view."""
        def one(k):
            s = self.shown_in(k, T)
            S, w, h = self.ref[k][:3]
            d, o = self.draw(S, T[s], w, h) if len(s) else (np.full((h * SAMPLES, w * SAMPLES), 1e30, np.float32), np.full((h * SAMPLES, w * SAMPLES), -1, np.int32))
            return d, np.where(o >= 0, s[np.maximum(o, 0)], -1).astype(np.int32) if len(s) else o
        return list(self.pool.map(one, range(len(self.views))))


@nb.njit(nogil=True, cache=True)
def compared(depth, owner, d, o, part, limit, n):
    """The full model's picture (depth, owner) against the level's (d, o): the samples each part loses in the outline where a px is
    (nearly) empty, all it loses in the outline, those with something else more than `limit` off in depth."""
    out = np.zeros((3, n), np.int64)
    for y0 in range(0, owner.shape[0], SAMPLES):
        for x0 in range(0, owner.shape[1], SAMPLES):
            gone = 0
            for y in range(y0, y0 + SAMPLES):
                for x in range(x0, x0 + SAMPLES):
                    gone += owner[y, x] >= 0 and o[y, x] < 0
            for y in range(y0, y0 + SAMPLES):
                for x in range(x0, x0 + SAMPLES):
                    if owner[y, x] < 0:
                        continue
                    p = part[owner[y, x]]
                    if o[y, x] < 0:
                        out[1, p] += 1
                        out[0, p] += gone >= 0.7 * SAMPLES * SAMPLES
                    elif abs(depth[y, x] - d[y, x]) > limit:
                        out[2, p] += 1
    return out


@nb.njit(nogil=True, cache=True)
def swapped(depth, owner, d, o, part, of, on, group, gear, plain, limit):
    """The px where the full model shows a part and the level (nearly all over the px: an edge may move a little) another one that does not
    have it on its surface: it is a shape itself and not within `limit`, one of the two cannot be baked (`plain`), or they move apart
    -> both parts, one row per px."""
    out = []
    for y0 in range(0, owner.shape[0], SAMPLES):
        for x0 in range(0, owner.shape[1], SAMPLES):
            p, q, much, others = -1, -1, 0, 0
            for i in range(SAMPLES * SAMPLES):
                y, x = y0 + (i // SAMPLES + SAMPLES // 2) % SAMPLES, x0 + (i + SAMPLES // 2) % SAMPLES  # (the middle first)
                if owner[y, x] < 0 or o[y, x] < 0:
                    continue
                a, b = part[owner[y, x]], of[o[y, x]]
                if a == b:
                    continue
                apart = group[a] != group[b] and not (gear[a] and group[b] == 0)
                if apart or (on[a] and (plain[a] or plain[b] or abs(depth[y, x] - d[y, x]) > limit)):
                    p, q, much = (a, b, 1) if much == 0 else (p, q, much + 1)
                else:
                    others += 1
            if 2 * much > SAMPLES * SAMPLES and 4 * (much + others) > 3 * SAMPLES * SAMPLES:
                out.append((p, q))
    pairs = np.empty((len(out), 2), np.int64)
    for i in range(len(out)):
        pairs[i, 0], pairs[i, 1] = out[i]
    return pairs


@nb.njit(nogil=True, cache=True)
def holes(depth, owner, d, o, limit, n):
    """The triangles of the first picture that are missing in the second where a third of a px and more is missing or deeper."""
    out = np.zeros(n, np.uint8)
    for y0 in range(0, owner.shape[0], SAMPLES):
        for x0 in range(0, owner.shape[1], SAMPLES):
            for turn in range(2):
                bad = 0
                for y in range(y0, y0 + SAMPLES):
                    for x in range(x0, x0 + SAMPLES):
                        if owner[y, x] >= 0 and (o[y, x] < 0 or d[y, x] - depth[y, x] > limit):
                            bad += 1
                            if turn:
                                out[owner[y, x]] = 1
                if bad < 3:
                    break
    return out


def choose(parts, pics, size, force):
    """The triangles of the parts that have to stay as shapes: without each of them the outline misses a px somewhere (or a bit of one
    that is missing altogether: a rifle is many small parts), or a few px lie too deep. All that is missing together may be OUTLINE
    of the picture (a soldier is hundreds of tiny parts). A part whose own simpler shape leaves whole px of the outline empty (a wing that got
    narrower) is made less simple, and so are two parts where one shows in place of the other (a roof through the stripe that is painted on it):
    first the hidden one, if it is small, then both."""
    error, fine = SHAPE / size, np.zeros(parts.n, np.int64)
    first = parts.simplified(error)
    has = np.bincount(parts.isl[first[:, 0]], minlength=parts.n) > 0
    on = force & has & parts.seen
    limit, px = DEPTH / size, SAMPLES * SAMPLES
    may, tiny = OUTLINE[SIZES.index(size)], np.bincount(parts.t_isl, minlength=parts.n) <= 200
    all_of_it, plain = sum(int((r[4] >= 0).sum()) for r in pics.ref), (parts.paint & (not parts.m.pbr)) | parts.lamp

    def shape():
        out = []
        for f in range(4):
            T = parts.simplified(error / 3 ** f if f < 3 else 0) if (fine[on] == f).any() else first[:0]
            i = parts.isl[T[:, 0]]
            out.append(T[on[i] & (fine[i] == f)])
        return np.concatenate(out)
    for _ in range(32):
        T = shape()
        drawn = pics.level(parts.first[T])
        c = np.stack(list(pics.pool.map(lambda k: compared(*pics.ref[k][3:], *drawn[k], pics.full_isl, limit, parts.n), range(len(pics.views)))))
        pixels, out, deep = c[:, 0], c[:, 1], c[:, 2]
        need = has & ~on & ((pixels.max(0) >= 2) | (out.max(0) >= px) | (deep.max(0) >= AREA * px))
        narrow = on & (fine < 2) & (pixels.max(0) >= px)
        behind, exact = np.zeros(parts.n, bool), np.zeros(parts.n, bool)
        for pq in pics.pool.map(lambda k: swapped(*pics.ref[k][3:], *drawn[k], pics.full_isl, parts.isl[T[:, 0]], on, parts.group, parts.gear > 0, plain, CLOSE / size), range(len(pics.views))):
            pair, many = np.unique(pq, axis=0, return_counts=True)
            order = np.lexsort((-many, pair[:, 1]))  # (what hides a few px, and at least what it hides most of)
            pair, many = pair[order], many[order]
            most = np.r_[True, pair[1:, 1] != pair[:-1, 1]][:len(pair)] & (np.bincount(pair[:, 1], many, parts.n)[pair[:, 1]] >= AREA)
            pair = pair[most | (many >= AREA)]
            a, s = pair[:, 0], on[pair[:, 0]]
            need[a[~s]] |= has[a[~s]]
            q = s & tiny[a] & (fine[a] < 3)
            exact[a[q]] = behind[pair[s & ~q]] = True
        behind &= on & (fine < 3)
        if need.any():
            total = (AREA * (out + pixels) + deep).sum(0) * need + need
            order = np.argsort(-total)
            n = int(np.searchsorted(np.cumsum(total[order]), 0.6 * total.sum())) + 1
            on[order[:n]] = True
        elif narrow.any() or behind.any() or exact.any():
            fine[narrow | behind] += 1
            fine[exact] = 3
        else:
            share = out.sum(0) / all_of_it  # of the outlines that is missing, by part
            can = has & (~on | (fine < 2))
            if share.sum() <= may or not (share * can).any():
                break
            order = np.argsort(-share * can)
            n = int(np.searchsorted(np.cumsum(share[order]), 0.5 * (share.sum() - may))) + 1
            order = order[:n][(share * can)[order[:n]] > 0]
            fine[order[on[order]]] += 1
            on[order] = True
    return on, shape()


def showing(parts, pics, T, size):
    """Drops triangles that never show: less than a third of a px in every picture, and no hole comes out where many of them were."""
    m, ti = parts.m, parts.isl[T[:, 0]]
    group, corners = parts.group[ti], parts.first[T]
    if m.skinned:
        most = np.zeros(len(T), np.int64)
    else:  # from everywhere, every moving part alone (visible_sides.py)
        most, free = np.zeros(len(T), np.int64), {k for h, k in m.group.items() if h[1] == "free"}
        for g in np.unique(group):
            s = np.flatnonzero(group == g)
            P = parts.X[T[s]].reshape(-1, 3)
            q, ext = max(1.5, 1.5 * size), np.linalg.norm(np.ptp(P, axis=0))
            low = -90.0 if parts.gear[ti[s]].any() or g in free else 0.0 if m.kind != "unit" else (-32.0 if m.key in vs.FLYERS else -8.0)  # (wheels turn)
            n = np.cross(P[1::3] - P[::3], P[2::3] - P[::3])
            best = vs.look(P, np.arange(len(P)).reshape(-1, 3), unit(n), vs.directions(300, low), q, int(ext * q) + 8, (P.max(0) + P.min(0)) / 2, nb.get_num_threads())[0]
            most[s] = best.max(0).reshape(-1, 2)[:, 0]
    before = pics.level(corners)
    for _, o in before:
        most = np.maximum(most, np.bincount(o[o >= 0], minlength=len(T)))
    keep = most >= 3
    for _ in range(6):
        s = np.flatnonzero(keep)
        after = pics.level(corners[s])
        back = np.any(list(pics.pool.map(lambda k: holes(*before[k], *after[k], DEPTH / size, len(T)), range(len(before)))), 0)
        if not back.any():
            break
        keep |= back
    return keep


def treads(parts, pics, T, small):
    """Of small track links and lugs only the face one sees most stays, two triangles that still run; of hidden ones the outer one."""
    X, ti = parts.X[T], parts.isl[T[:, 0]]
    keep = np.ones(len(T), bool)
    if not small[ti].any():
        return keep
    n = np.cross(X[:, 1] - X[:, 0], X[:, 2] - X[:, 0])
    a = np.linalg.norm(n, axis=1)
    n, shown = n / np.maximum(a, 1e-12)[:, None], np.zeros(len(T))
    for view, (_, o) in zip(pics.views, pics.level(parts.first[T])):
        if view[2][1] == "all":
            shown += np.bincount(o[o >= 0], minlength=len(T))
    mid = np.stack([np.bincount(ti, X[:, :, k].mean(1), parts.n) / np.maximum(np.bincount(ti, minlength=parts.n), 1) for k in range(3)], 1)
    for i in np.unique(ti[small[ti]]):
        s = np.flatnonzero(ti == i)
        score = shown[s]
        if not score.any():  # away from the middle of the track
            others = np.flatnonzero(small & (np.abs(mid[:, 0] - mid[i, 0]) < 2))
            score = a[s] * (n[s] @ (mid[i] - mid[others].mean(0)) > 0) + 1e-9 * a[s]
        c = n[s] @ n[s].T > 0.9
        keep[s] = c[np.argmax(c @ score)]
    return keep


# ---------------------------------------------------------------- the sheet

def charts(P, T, own, turn=50.0):
    """Neighbouring triangles (P: their corners' places, T: numbers of them) that face about the same way, grown from the largest ->
    group per triangle."""
    n = np.cross(P[:, 1] - P[:, 0], P[:, 2] - P[:, 0])
    area = np.linalg.norm(n, axis=1)
    n = n / np.maximum(area, 1e-12)[:, None]
    e = np.sort(np.concatenate([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]]), 1)
    t = np.tile(np.arange(len(T)), 3)
    o = np.lexsort((e[:, 1], e[:, 0]))
    e, t, near = e[o], t[o], [[] for _ in T]
    for i in np.flatnonzero((e[1:] == e[:-1]).all(1)):
        near[t[i]].append(t[i + 1])
        near[t[i + 1]].append(t[i])
    out, count, limit = np.full(len(T), -1), 0, math.cos(math.radians(turn))
    for s in np.argsort(-area, kind="stable"):
        if out[s] >= 0:
            continue
        out[s], mean, heap = count, n[s] * area[s], [(-area[j], j) for j in near[s]]
        heapq.heapify(heap)
        while heap:
            j = heapq.heappop(heap)[1]
            if out[j] >= 0 or own[j] != own[s] or n[j] @ mean < limit * np.linalg.norm(mean):
                continue
            out[j], mean = count, mean + n[j] * area[j]
            for q in near[j]:
                if out[q] < 0:
                    heapq.heappush(heap, (-area[q], q))
        count += 1
    return out, n, area


def pack(size):
    """The smallest sheet for the rectangles (w, h): free places, best short side first -> places, sheet width and height."""
    order = np.lexsort((-size[:, 0], -size[:, 1]))
    need = int((size[:, 0] * size[:, 1]).sum())
    steps = [16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 448, 512, 640, 768, 896, 1024, 1280, 1536, 2048]
    for w, h in sorted(((a, b) for a in steps for b in steps if b <= a <= 2 * b), key=lambda s: (s[0] * s[1], s[0])):
        if w * h < need or w < size[:, 0].max() or h < size[:, 1].max():
            continue
        at = _place(size[order].astype(np.int64), w, h)
        if at[0, 0] >= 0:
            out = np.zeros_like(size)
            out[order] = at
            return out, w, h
    raise ValueError("the sheet is too large")


@nb.njit(cache=True)
def _place(size, w, h):
    """Skyline: each rectangle as low as possible, then as far left as possible; (-1, ...) = it does not fit."""
    top, out = np.zeros(w, np.int64), np.full(size.shape, -1, np.int64)
    for i in range(size.shape[0]):
        a, b, best, bx = size[i, 0], size[i, 1], h + 1, -1
        x = 0
        while x + a <= w:
            y = 0
            for k in range(x, x + a):
                if top[k] > y:
                    y = top[k]
            if y + b <= h and y < best:
                best, bx = y, x
            x += 1
        if bx < 0:
            out[0, 0] = -1
            return out
        out[i, 0], out[i, 1] = bx, best
        top[bx:bx + a] = best + b
    return out


class Surface:
    """Points on the visible surface of the full model with everything that is baked"""

    @staticmethod
    def detail(m, T):
        """World px per width of the textures."""
        T = T[m.textured[T[:, 0]]]
        a, b, c = (m.big[T[:, k]] for k in range(3))
        return math.sqrt(np.linalg.norm(np.cross(b - a, c - a), axis=1).sum() / 2 / max(1e-12, Surface._uvarea(m.uv[T])))

    def __init__(self, parts, size):
        m = parts.m
        vis = parts.marks[parts.src] > 0
        src, ti = parts.src[vis], parts.t_isl[vis]
        self.m, self.size, self.near, self.gear = m, size, {}, parts.gear > 0
        self.T = T = m.T[src]
        a, b, c = (m.big[T[:, k]] for k in range(3))
        n = np.cross(b - a, c - a)
        area = np.linalg.norm(n, axis=1) / 2
        self.turned = np.where(parts.marks[src] & 1, 1, -1)[:, None]  # (seen only from behind)
        self.n, self.t_group, self.t_part = n / np.maximum(2 * area, 1e-12)[:, None] * self.turned, parts.group[ti], ti
        tx = m.textured[T[:, 0]]
        if tx.any():  # the textures' own smaller versions at about this size
            scale = self.detail(m, T)
            fine = lambda img: small(img, img.shape[0] / max(scale, 1e-6) / (2.2 * TEXELS * size))  # noqa: E731
            self.base, self.light = fine(m.base), None if m.glow is None else fine(m.glow)
            if m.glow is not None:  # (a lamp shines in the hue of the colour under it: where it shares a texel, its colour counts more)
                g = m.glow if m.glow.shape == m.base.shape[:2] else np.asarray(Image.fromarray(m.glow).resize(m.base.shape[1::-1]))
                much = 1 + LAMPS * g / 255
                self.base = fine(m.base * much[..., None]) / fine(much)[..., None]
            if m.pbr:
                self.maps, self.relief = fine(m.orm), fine(m.relief)
                p, q = m.big[T], m.uv[T]
                e1, e2, d1, d2 = p[:, 1] - p[:, 0], p[:, 2] - p[:, 0], q[:, 1] - q[:, 0], q[:, 2] - q[:, 0]
                det = d1[:, 0] * d2[:, 1] - d1[:, 1] * d2[:, 0]
                det = np.where(np.abs(det) < 1e-14, 1e-14, det)[:, None]
                self.along, self.down = (e1 * d2[:, 1:] - e2 * d1[:, 1:]) / det, (e2 * d1[:, :1] - e1 * d2[:, :1]) / det
        # points all over it, for what is looked up instead
        dens = min((1.6 * TEXELS * size) ** 2, 1.5e6 / max(area.sum(), 1e-9))
        t = np.repeat(np.arange(len(T)), np.maximum(3, np.ceil(area * dens)).astype(np.int64))
        u = np.random.default_rng(3).random((len(t), 2))
        u[u.sum(1) > 1] = 1 - u[u.sum(1) > 1]
        w = np.stack([u[:, 0], u[:, 1], 1 - u.sum(1)], 1)
        self.P, self.F, self.group, self.part = (m.big[T[t]] * w[..., None]).sum(1), self.n[t], self.t_group[t], ti[t]
        self.v = self.values(t, w)

    def values(self, t, w):
        """Colour 3, lamps, occlusion, roughness, metal, house paint, normal 3, in the sun or not, normal without the relief 3 at places
        (triangle, weights)."""
        m, T = self.m, self.T
        mix = lambda A: (A[T[t]] * w[..., None]).sum(1)  # noqa: E731
        k = np.maximum(m.mat[T[t, 0]], 0)
        N = unit(mix(m.bignorm)) * self.turned[t]
        smooth = N.copy()
        rgb, house, glow = np.clip(mix(m.rgb), 0, 1), m.m_house[k].astype(float), np.zeros(len(t))
        orm = np.stack([np.ones(len(t)), m.m_rough[k], m.m_metal[k]], 1)
        tx = m.textured[T[t, 0]]
        if tx.any():
            uv = mix(m.uv)[tx]

            def texel(img):
                h, w_ = img.shape[:2]
                return img[(np.mod(uv[:, 1], 1) * h).astype(np.int64) % h, (np.mod(uv[:, 0], 1) * w_).astype(np.int64) % w_]
            rgb[tx] *= texel(self.base) / 255
            if self.light is not None:
                glow[tx] = texel(self.light) / 255
            if m.pbr:
                o, xy, nn = texel(self.maps) / 255, np.clip(texel(self.relief), -1, 1), N[tx]
                orm[tx], house[tx] = o[:, :3], np.maximum(house[tx], o[:, 3])
                flat = lambda v: unit(v - nn * (v * nn).sum(1, keepdims=True))  # noqa: E731
                z = np.sqrt(np.clip(1 - (xy ** 2).sum(1), 0.05 ** 2, 1))
                N[tx] = unit(flat(self.along[t[tx]]) * xy[:, :1] - flat(self.down[t[tx]]) * xy[:, 1:] + nn * z[:, None])
        return np.c_[rgb, glow, orm, house, N, m.m_lit[k] == 1, smooth]

    def of(self, group, groups, part, on):
        """What is baked onto this group: what moves with it, and onto the hull also the track links that are too small to run."""
        return (groups == group) | ((group == 0) & self.gear[part] & ~on[part])

    def onto(self, U, W, mean, group, part, on, tex, z, d, lo, reach):
        """The texel samples of one chart (their places `tex` and the level's own depth z there, along `mean`): the outermost visible
        triangle that faces them within `reach` world px -> triangle (-1 = none) and weights. Another part that is a shape (`on`)
        itself is seen as what it is: of those only what lies close, like paint (it may be under this part once both are simpler), but not
        what lies in this very plane."""
        a, b = tex.min(0), tex.max(0)
        if group not in self.near:  # (the triangles of the group by the places of their middles, large ones apart)
            s = np.flatnonzero(self.of(group, self.t_group, self.t_part, on))
            p = self.m.big[self.T[s]]
            c = p.mean(1)
            r = np.linalg.norm(p - c[:, None], axis=2).max(1) if len(s) else np.zeros(0)
            q = r <= 6 * max(np.median(r), 1e-3) if len(s) else np.zeros(0, bool)
            self.near[group] = (s[q], cKDTree(c[q]) if q.any() else None, r[q].max() if q.any() else 0, s[~q])
        s, tree, r, large = self.near[group]
        middle = U * ((a[0] + b[0]) / 2 + lo[0]) / d - W * ((a[1] + b[1]) / 2 + lo[1]) / d + mean * (z.min() + z.max()) / 2
        r += np.linalg.norm(b - a) / 2 / d + (z.max() - z.min()) / 2 + reach
        s = np.r_[s[tree.query_ball_point(middle, r, return_sorted=True)] if tree is not None else s, large].astype(np.int64)
        s = s[self.n[s] @ mean > 0.1]
        other = on[self.t_part[s]] & (self.t_part[s] != part)
        reach = np.where(other, CLOSE / self.size, reach)
        p = self.m.big[self.T[s]]
        x, y, h = p @ U * d - lo[0], -(p @ W) * d - lo[1], p @ mean - 0.03 / self.size * other[:, None]
        ok = (x.max(1) >= a[0]) & (x.min(1) <= b[0]) & (y.max(1) >= a[1]) & (y.min(1) <= b[1]) & (h.max(1) >= z.min() - reach) & (h.min(1) <= z.max() + reach)
        hit, w = np.full(len(tex), -1, np.int64), np.zeros((len(tex), 3))
        _onto(x[ok], y[ok], h[ok], tex, z, reach[ok], hit, w)
        return np.where(hit >= 0, s[ok][np.maximum(hit, 0)] if ok.any() else -1, -1), w

    @staticmethod
    def _uvarea(q):
        a, b = q[:, 1] - q[:, 0], q[:, 2] - q[:, 0]
        return np.abs(a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0]).sum() / 2


def small(img, texels):
    """The picture halved until a sample covers at most one and a half of its texels."""
    while texels > 1.5 and min(img.shape[:2]) > 8 and img.shape[0] % 2 == 0 and img.shape[1] % 2 == 0:
        img, texels = 0.25 * (img[::2, ::2] + img[1::2, ::2] + img[::2, 1::2] + img[1::2, 1::2]), texels / 2
    return img


def walled(rise, step):
    """How much of the sky round each place lies behind walls close by (0..1); step: samples per texel."""
    q = 2 * step
    a, out = np.pad(rise, q, constant_values=-99.0), np.zeros(rise.shape)
    for r in (step, q):
        for dy, dx in ((0, 1), (1, 1), (1, 0), (1, -1), (0, -1), (-1, -1), (-1, 0), (-1, 1)):
            far = math.hypot(dx, dy) * r / step
            out += np.clip((a[q + dy * r:q + dy * r + rise.shape[0], q + dx * r:q + dx * r + rise.shape[1]] - rise) / far - 0.25, 0, 1) / 16
    return out


def sharper(img, on):
    """Colours a little apart from their neighbours' mean (of the same sheet, `on` = in use)."""
    a, k = np.where(on[..., None], img, 0), on.astype(float)
    for axis in (0, 1):
        q = lambda v: (np.roll(v, 1, axis) + 2 * v + np.roll(v, -1, axis)) / 4  # noqa: E731
        a, k = q(a), q(k)
    return np.where(on[..., None], np.clip(img + SHARPEN * (img - a / np.maximum(k, 1e-6)[..., None]), 0, 1), img)


class Level:
    pass


def fitted(tri, wt, want, n):
    """Per face the three corner normals that come closest to the normals `want` at its samples (weights wt; 0 = not on the face)."""
    on, count = wt.sum(1) > 0, len(n)
    t, w, v = tri[on], wt[on], want[on]
    many = np.bincount(t, minlength=count)
    mean = np.where((many > 0)[:, None], np.stack([np.bincount(t, v[:, k], count) for k in range(3)], 1), n)
    size = np.linalg.norm(mean, axis=1, keepdims=True)
    mean = np.where((size > 0.3 * np.maximum(many, 1)[:, None]) & ((mean * n).sum(1, keepdims=True) > 0), mean / np.maximum(size, 1e-9), n)
    A = np.stack([np.stack([np.bincount(t, w[:, i] * w[:, j], count) for j in range(3)], 1) for i in range(3)], 1)
    b = np.stack([np.stack([np.bincount(t, w[:, i] * v[:, k], count) for k in range(3)], 1) for i in range(3)], 1)
    hold = 0.003 * many + 0.15  # (few samples say little about the corners: then all three are about the mean)
    A += np.eye(3) * hold[:, None, None]
    b += mean[:, None] * hold[:, None, None]
    out = unit(np.linalg.solve(A, b).reshape(-1, 3)).reshape(-1, 3, 3)
    return np.where((out * n[:, None]).sum(2, keepdims=True) > 0.1, out, mean[:, None])


@nb.njit(cache=True)
def alike(order, place, N, weight, near):
    """The corners of all faces at one place in groups with about the same normal -> group of each, normal of each group."""
    group, total = np.empty(len(order), np.int64), np.zeros((len(order), 3))
    count = i = 0
    while i < len(order):
        j, first = i, count
        while j < len(order) and place[order[j]] == place[order[i]]:
            j += 1
        for k in order[i:j][np.argsort(-weight[order[i:j]], kind="mergesort")]:
            best, g = near[k], -1
            for c in range(first, count):
                d = (total[c] * N[k]).sum() / max(1e-12, math.sqrt((total[c] ** 2).sum()))
                if d > best:
                    best, g = d, c
            if g < 0:
                g = count
                count += 1
            total[g] += N[k] * max(weight[k], 1e-6)
            group[k] = g
        i = j
    for c in range(count):
        total[c] /= max(1e-12, math.sqrt((total[c] ** 2).sum()))
    return group, total[:count]


def relief(want, N, face, U, W):
    """The normal map's x, y, z that turn the corner normals N into `want` as pbrNormal (render3d/model_pbr_msl.hpp) does: its two
    directions follow the sheet's axes on the face itself, square to N, and are not longer than the longer of them."""
    dot = lambda a, b: (a * b).sum(1)  # noqa: E731
    k = 1 / np.maximum(dot(face, N), 0.2)
    t, b = U - face * (dot(U, N) * k)[:, None], W - face * (dot(W, N) * k)[:, None]  # (W runs against v: green)
    s = 1 / np.maximum(np.maximum(np.linalg.norm(t, axis=1), np.linalg.norm(b, axis=1)), 1e-6)
    t, b = t * s[:, None], b * s[:, None]
    tt, tb, bb, wt, wb = dot(t, t), dot(t, b), dot(b, b), dot(want, t), dot(want, b)
    det = np.maximum(tt * bb - tb * tb, 1e-3)
    out = np.stack([(wt * bb - wb * tb) / det, (wb * tt - wt * tb) / det, np.maximum(dot(want, N), 0.05)], 1)
    return unit(out)


def bake(parts, pics, T, on, size, surface):
    """The triangles T (welded corners) of the parts that are `on` unwrapped onto a sheet, with the full model's surface on it."""
    m, L, ti = parts.m, Level(), parts.isl[T[:, 0]]
    P, group, corners = parts.X[T], parts.group[ti], parts.first[T]
    ch, n, area = charts(P, parts.place[T], group)
    count, d = ch.max() + 1, size * TEXELS
    mean = unit(np.stack([np.bincount(ch, n[:, k] * area, count) for k in range(3)], 1))
    U = unit(np.cross(np.where(np.abs(mean[:, 1:2]) > 0.9, [[1.0, 0, 0]], [[0, 1.0, 0]]), mean))
    W = np.cross(mean, U)
    order = np.argsort(ch, kind="stable")
    at = np.searchsorted(ch[order], np.arange(count + 1))
    for c in range(count):  # each group turned so that its box is small and lies down
        q = P[order[at[c]:at[c + 1]]].reshape(-1, 3)
        x, y = q @ U[c], q @ W[c]
        ang = np.linspace(0, math.pi, 13)[:-1]
        a, b = np.ptp(x[:, None] * np.cos(ang) + y[:, None] * np.sin(ang), axis=0), np.ptp(y[:, None] * np.cos(ang) - x[:, None] * np.sin(ang), axis=0)
        t = ang[np.argmin((a + 3 / d) * (b + 3 / d) + 1e-3 * (b > a))]
        U[c], W[c] = U[c] * math.cos(t) + W[c] * math.sin(t), W[c] * math.cos(t) - U[c] * math.sin(t)
    # (the shader's green axis runs against v; a mirrored group would turn the relief round: U x W = mean, so none is)
    uv = np.stack([(P * U[ch][:, None]).sum(2), -(P * W[ch][:, None]).sum(2)], 2) * d
    # only what shows gets a place on the sheet, and what lies so close under it that it may come out in the game
    lo, hi = np.full((count, 2), 1e9), np.full((count, 2), -1e9)
    for k, (dep, _) in enumerate(pics.level(corners)):
        s = pics.shown_in(k, corners)
        shown(pics.ref[k][0], np.ascontiguousarray(corners[s], np.int32), dep, 2 * SHAPE / size, uv[s], ch[s], lo, hi)
    box_lo, box_hi = np.full((count, 2), 1e9), np.full((count, 2), -1e9)
    np.minimum.at(box_lo, np.repeat(ch, 3), uv.reshape(-1, 2))
    np.maximum.at(box_hi, np.repeat(ch, 3), uv.reshape(-1, 2))
    none = hi[:, 0] < lo[:, 0]
    lo[none], hi[none] = (box_lo[none] + box_hi[none]) / 2, (box_lo[none] + box_hi[none]) / 2
    lo, hi = np.maximum(lo - 1.0, box_lo), np.minimum(hi + 1.0, box_hi)
    # what the full model shows at the corners (looked up a little inside each face) and in the middle
    k = 0.6 / size
    tree = cKDTree(np.c_[surface.P, surface.F * k, surface.group * 1e4])
    q = np.concatenate([0.75 * P + 0.25 * P.mean(1, keepdims=True), P.mean(1, keepdims=True)], 1).reshape(-1, 3)
    near = tree.query(np.c_[q, np.repeat(n, 4, 0) * k, np.repeat(group, 4) * 1e4], k=min(6, len(surface.P)), workers=nb.get_num_threads())[1].reshape(len(T), 4, -1)
    lamps = np.bincount(ch, surface.v[near, 3].max((1, 2)) > 0.15, count) > 0
    plain = ((hi - lo).min(1) < NARROW) & ~lamps
    if plain.all():
        plain[np.argmax((hi - lo).prod(1))] = False
    pad = np.ones(count, np.int64)
    box = np.ceil(hi - lo).astype(np.int64) + 2 * pad[:, None]
    place = np.zeros_like(box)
    place[~plain], w, h = pack(box[~plain])
    uv += (place + pad[:, None] - lo)[ch][:, None]
    # (normals smooth within a group, to look things up with)
    q = np.unique(np.stack([parts.place[T.ravel()], np.repeat(ch, 3)], 1), axis=0, return_inverse=True)[1].ravel()
    N = unit(np.stack([np.bincount(q, np.repeat(n[:, k] * area, 3)) for k in range(3)], 1))[q].reshape(-1, 3, 3)
    # every texel (2 x 2 samples), and places all over the narrow groups: the point on the level, what the full model shows there
    ss, tex, own = 2, [], []
    for c in range(count):
        if plain[c]:
            a = np.maximum(hi[c] - lo[c], 1e-3)
            many = np.clip(np.round(3 * a / a.min()), 3, 24)
            gx, gy = (pad[c] + (np.arange(many[q]) + 0.5) * a[q] / many[q] for q in (0, 1))
        else:
            gx, gy = (place[c, q] + (np.arange(box[c, q] * ss) + 0.5) / ss for q in (0, 1))
        gx, gy = np.meshgrid(gx, gy)
        tex.append(np.stack([gx.ravel(), gy.ravel()], 1))
        own.append(np.full(gx.size, c))
    tex, own = np.concatenate(tex), np.concatenate(own)
    start = np.searchsorted(own, np.arange(count + 1))
    pt, nr, tri, wt, off = np.zeros((len(tex), 3)), np.zeros((len(tex), 3)), np.zeros(len(tex), np.int64), np.zeros((len(tex), 3)), np.zeros(len(tex))
    _texels(tex, start, order, at, uv, P, N, pt, nr, tri, wt, off)
    nr = unit(nr)
    of, part = group[order[at[:-1]]][own], ti[order[at[:-1]]]
    # straight along each group's normal; where nothing is within reach, the nearest point of the surface
    val = np.zeros((len(tex), 15))
    hit, hw = np.full(len(tex), -1, np.int64), np.zeros((len(tex), 3))
    for c in range(count):
        q = slice(start[c], start[c + 1])
        hit[q], hw[q] = surface.onto(U[c], W[c], mean[c], group[order[at[c]]], part[c], on, tex[q], pt[q] @ mean[c], d, lo[c] - place[c] - pad[c], (DEPTH + 1.0) / size)
    miss = hit < 0
    val[~miss] = surface.values(hit[~miss], hw[~miss])
    for g in np.unique(of[miss]):
        q, s = np.flatnonzero((of == g) & miss), np.flatnonzero(surface.of(g, surface.group, surface.part, on))
        if not len(s):
            s = np.arange(len(surface.P))
        far = 1e4 * np.where(on[surface.part[s]], 1 + surface.part[s], 0)
        tree = cKDTree(np.c_[surface.P[s], surface.F[s] * k, far])
        ask = [tree.query(np.c_[pt[q] + nr[q] * 0.35 / size, nr[q] * k, np.full(len(q), 1.0) * a], workers=nb.get_num_threads()) for a in (0.0, 1e4 * (1 + part[own[q]]))]
        val[q] = surface.v[s[np.where(ask[0][0] < ask[1][0], ask[0][1], ask[1][1])]]
    # how far the full model stands over the level there, in px: a gap goes deep, beside the faces there is nothing
    rise = np.where(miss, -DEPTH - 1.0, 0.0)
    rise[~miss] = (((m.big[surface.T[hit[~miss]]] * hw[~miss][..., None]).sum(1) - pt[~miss]) * mean[own[~miss]]).sum(1) * size
    rise[off > 1e-9] = -99
    for c in np.flatnonzero(~plain):
        q = slice(start[c], start[c + 1])
        r = rise[q].reshape(box[c, 1] * ss, box[c, 0] * ss)
        if (r[r > -99] < -0.3).any():
            val[q, :3] *= 1 - GROOVES * (0.4 + 0.6 * val[q, 11:12]) * np.where(r > -99, walled(r, ss), 0).reshape(-1, 1)
    # the corners: normals that shade the faces as the full model does, one corner for all faces of a group that agree there
    N = fitted(tri, wt * (off <= 1e-9)[:, None], val[:, 12:], n)
    spot = parts.place[T.ravel()]
    turn = np.radians(EDGE[SIZES.index(size)] + 25.0 * (~plain[ch] if m.pbr else np.zeros(len(T))))
    same, N = alike(np.argsort(spot, kind="stable"), spot, N.reshape(-1, 3), np.repeat(area, 3), np.repeat(np.cos(turn), 3))
    key, at_key, inv = np.unique(np.stack([T.ravel(), np.repeat(ch, 3), same], 1), axis=0, return_index=True, return_inverse=True)
    inv = inv.ravel()
    L.corner, L.normal, L.index, L.uv = parts.first[key[:, 0]], N[same[at_key]], inv.reshape(-1, 3), uv.reshape(-1, 2)[at_key]
    L.sheet, L.plain = (w, h), plain[key[:, 1]]
    nr = unit((L.normal[L.index[tri]] * wt[..., None]).sum(1))
    # the corners of the narrow groups: the mean of what is round them
    q = plain[own]
    wt[(off > 1e-9) & q] *= 1e-3  # (beside the faces: only where there is nothing else)
    c, w3 = L.index[tri[q]].ravel(), wt[q].ravel()
    many = np.maximum(np.bincount(c, w3, len(key)), 1e-12)
    at_corner = lambda v: np.bincount(c, np.repeat(v[q], 3) * w3, len(key)) / many  # noqa: E731
    L.v_house = np.where(L.plain, at_corner(val[:, 7]), 0 if m.pbr else m.m_house[np.maximum(m.mat[L.corner], 0)])
    shade = 1 - AMBIENT * val[:, 11] * (1 - val[:, 4])  # (a plain face has no occlusion map)
    L.v_rgb = np.stack([at_corner(val[:, k] * shade) for k in range(3)], 1)
    L.v_rough, L.v_metal = at_corner(val[:, 5]), at_corner(val[:, 6])
    # the sheet
    tex, own, nr, tri, val = tex[~q], own[~q], nr[~q], tri[~q], val[~q]
    val = np.c_[val[:, :8], relief(val[:, 8:11], nr, n[tri], U[own], W[own]), relief(val[:, 12:], nr, n[tri], U[own], W[own])]
    much = 1 + LAMPS * val[:, 3:4]
    acc, cnt, sum_rgb = np.zeros((h, w, 14)), np.zeros((h, w)), np.zeros((h, w, 1))
    i = np.minimum(tex.astype(np.int64), [w - 1, h - 1])
    np.add.at(acc, (i[:, 1], i[:, 0]), np.c_[val[:, :3] * much, val[:, 3:]])
    np.add.at(cnt, (i[:, 1], i[:, 0]), 1)
    np.add.at(sum_rgb, (i[:, 1], i[:, 0]), much)
    img = acc / np.maximum(cnt, 1)[..., None]
    img[..., :3] = acc[..., :3] / np.maximum(sum_rgb, 1)
    if SHARPEN:
        img[..., :3] = sharper(img[..., :3], cnt > 0)
    if (cnt == 0).any():  # a rim round every group (for the smaller versions of the sheet), else one flat colour: it costs no bytes
        far, i = distance_transform_edt(cnt == 0, return_indices=True)
        mean = img[cnt > 0].mean(0)
        img = np.where((far > 2.5)[..., None], mean, img[i[0], i[1]])
    # where the shape inside one texel turns, the highlight is wider and duller (not for the normal map's own grain: the full model's
    # smaller texture sizes even that out too)
    spread = np.clip(1 / np.maximum((img[..., 11:] ** 2).sum(2), 0.5) - 1, 0, 0.5)
    img[..., 5] = (np.clip(img[..., 5], 0, 1) ** 4 + spread) ** 0.25
    L.rgb, L.glow, L.orm, L.house, L.relief = img[..., :3], img[..., 3], np.clip(img[..., 4:7], 0, 1), img[..., 7], img[..., 8:10]
    L.uv /= [w, h]
    return L


@nb.njit(cache=True, fastmath=True)
def _onto(x, y, h, tex, z, reach, hit, w):
    """tex: a grid of samples row by row, each way with a step of its own."""
    n = tex.shape[0]
    cols = 1
    while cols < n and tex[cols, 1] == tex[0, 1]:
        cols += 1
    rows, x0, y0 = n // cols, tex[0, 0], tex[0, 1]
    dx, dy = tex[1, 0] - x0 if cols > 1 else 1.0, tex[cols, 1] - y0 if rows > 1 else 1.0
    top = np.full(n, -1e30)
    for t in range(x.shape[0]):
        ax, bx, cx, ay, by, cy = x[t, 0], x[t, 1], x[t, 2], y[t, 0], y[t, 1], y[t, 2]
        den = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax)
        if abs(den) < 1e-12:
            continue
        i0, i1 = max(0, int(math.ceil((min(ax, bx, cx) - x0) / dx))), min(cols - 1, int(math.floor((max(ax, bx, cx) - x0) / dx)))
        j0, j1 = max(0, int(math.ceil((min(ay, by, cy) - y0) / dy))), min(rows - 1, int(math.floor((max(ay, by, cy) - y0) / dy)))
        for j in range(j0, j1 + 1):
            for i in range(i0, i1 + 1):
                px, py = x0 + i * dx, y0 + j * dy
                wb, wc = ((px - ax) * (cy - ay) - (py - ay) * (cx - ax)) / den, ((bx - ax) * (py - ay) - (by - ay) * (px - ax)) / den
                wa = 1 - wb - wc
                if wa < -1e-6 or wb < -1e-6 or wc < -1e-6:
                    continue
                k = j * cols + i
                d = wa * h[t, 0] + wb * h[t, 1] + wc * h[t, 2]
                if d > top[k] and abs(d - z[k]) <= reach[t]:
                    top[k], hit[k] = d, t
                    w[k, 0], w[k, 1], w[k, 2] = wa, wb, wc


@nb.njit(cache=True, fastmath=True)
def _texels(tex, start, order, at, uv, P, N, pt, nr, tri, wt, off):
    """Per sample the nearest place on its group's triangles, in the plane of the sheet: point, normal, triangle, weights, how far off."""
    for c in range(at.shape[0] - 1):
        for s in range(start[c], start[c + 1]):
            x, y, best = tex[s, 0], tex[s, 1], 1e30
            for k in range(at[c], at[c + 1]):
                t = order[k]
                ax, ay, bx, by, cx, cy = uv[t, 0, 0], uv[t, 0, 1], uv[t, 1, 0], uv[t, 1, 1], uv[t, 2, 0], uv[t, 2, 1]
                den = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax)
                if abs(den) < 1e-9:
                    continue
                wb, wc = ((x - ax) * (cy - ay) - (y - ay) * (cx - ax)) / den, ((bx - ax) * (y - ay) - (by - ay) * (x - ax)) / den
                wa = 1 - wb - wc
                if wa < 0 or wb < 0 or wc < 0:
                    wa, wb, wc = max(0.0, wa), max(0.0, wb), max(0.0, wc)
                    q = 1 / (wa + wb + wc)
                    wa, wb, wc = wa * q, wb * q, wc * q
                dx, dy = wa * ax + wb * bx + wc * cx - x, wa * ay + wb * by + wc * cy - y
                d = dx * dx + dy * dy
                if d < best:
                    best = d
                    tri[s], off[s] = t, d
                    wt[s, 0], wt[s, 1], wt[s, 2] = wa, wb, wc
                    for i in range(3):
                        pt[s, i] = wa * P[t, 0, i] + wb * P[t, 1, i] + wc * P[t, 2, i]
                        nr[s, i] = wa * N[t, 0, i] + wb * N[t, 1, i] + wc * N[t, 2, i]
                    if d == 0:
                        break


# ---------------------------------------------------------------- one model

def marks_of(path, m, pool):
    """visible_sides.py's byte per triangle; soldiers are looked at here, in all of their poses. 255 = has no area."""
    a, b, c = (m.big[m.T[:, k]] for k in range(3))
    flat = np.linalg.norm(np.cross(b - a, c - a), axis=1) < 1e-9
    beside = path[:-4] + ".sides"
    if m.skinned:
        best = np.zeros((len(m.T), 2), np.int64)
        scenes = m.scenes()
        for k, s in enumerate(scenes[::max(1, len(scenes) // 48)]):
            P = m.at(s)[0]
            n = unit(np.cross(P[m.T[:, 1]] - P[m.T[:, 0]], P[m.T[:, 2]] - P[m.T[:, 0]]))
            d = vs.directions(40, 6.5, k)[:40]
            ext = np.linalg.norm(np.ptp(P, axis=0))
            best = np.maximum(best, vs.look(P, m.T, n, d, 6.0, int(ext * 6) + 8, (P.max(0) + P.min(0)) / 2, nb.get_num_threads())[0].max(0).reshape(-1, 2))
        out = (best[:, 0] > 0).astype(np.int64) + 2 * (best[:, 1] > 0)
    else:
        with open(beside, "rb") as f:
            d = f.read()
        s, at, by = np.frombuffer(d[56:], np.uint8), 0, {}
        for mesh, p, _, ix in vs.triangle_primitives(m.json, m.bin):
            q = len(ix) // 3 if ix is not None else m.json["accessors"][m.json["meshes"][mesh]["primitives"][p]["attributes"]["POSITION"]]["count"] // 3
            by[mesh, p], at = s[at:at + q], at + q
        out = np.concatenate([by[mesh, p] for mesh, p, _ in m.prims]).astype(np.int64) & 3
    out[flat] = 255
    return out


def lost(parts, T, size):
    """Moving parts (doors, lifts, arms) with 24 px and more of surface of which a level kept less than a quarter."""
    m, src = parts.m, parts.src
    area = lambda P: np.linalg.norm(np.cross(P[:, 1] - P[:, 0], P[:, 2] - P[:, 0]), axis=1) / 2  # noqa: E731
    seen, names = parts.marks[src] > 0, {g: m.nodes[k[0]].get("name", "") for k, g in m.group.items() if k[0] >= 0}
    full = np.bincount(m.G[src[seen]], area(parts.X[parts.T[seen]]), len(m.group))
    of_node = np.zeros(len(m.nodes), np.int64)
    of_node[m.node[m.T[:, 0]]] = m.G
    kept = np.bincount(of_node[m.node[parts.first[T[:, 0]]]], area(parts.X[T]), len(m.group))
    return [names[g] for g in range(len(m.group)) if g in names and full[g] * size * size > 24 and kept[g] < 0.25 * full[g]]


def levels_of(m, marks, pool, views=30, log=None):
    parts, out, full = Parts(m, marks), [], int(((marks > 0) & (marks < 255)).sum())
    for size in SIZES:
        pics = Pictures(parts, size, views, pool)
        # what must stay a shape: running gear while its movement shows; what cannot be baked: house paint without a map, lamps
        px, link = parts.area * size * size, parts.gear > 0
        force = (link & (px > LINKS[SIZES.index(size)])) | (parts.paint & (not m.pbr) & (px > 2)) | (parts.lamp & (px > 1))
        on, T = choose(parts, pics, size, force)
        T = T[showing(parts, pics, T, size)]
        T = T[treads(parts, pics, T, link & (px <= 60))]
        if not len(T) or len(T) > WORTH * full:
            continue
        if gone := lost(parts, T, size):
            print(f"{m.path} at {size}: most of {', '.join(gone)} is missing", file=sys.stderr)
        L = bake(parts, pics, T, on, size, Surface(parts, size))
        L.size, full = size, len(T)
        out.append(L)
        if log:
            log(f"{size}: {len(T)} triangles, {len(L.corner)} corners, {int(on.sum())} of {int(parts.seen.sum())} parts, sheet {L.sheet[0]} x {L.sheet[1]}, {100 * L.plain[L.index[:, 0]].mean():.0f} % plain")
    return parts, out


# ---------------------------------------------------------------- the file

def jpeg(img, quality=None, step=None):
    """(h, w) or (h, w, 3) 0..255 as a JPEG with full colour resolution. step (grey): every frequency in steps of this size."""
    f, how = io.BytesIO(), {"qtables": [[step] * 64]} if step else {"quality": quality, "subsampling": 0}
    Image.fromarray(np.clip(np.rint(img), 0, 255).astype(np.uint8)).save(f, "JPEG", optimize=True, **how)
    return f.getvalue()


def halve(a):
    a = np.pad(a, ((0, a.shape[0] % 2), (0, a.shape[1] % 2)) + ((0, 0),) * (a.ndim - 2), mode="edge")
    return (a[0::2, 0::2] + a[1::2, 0::2] + a[0::2, 1::2] + a[1::2, 1::2]) * 0.25


def at_rest(m, L):
    """The corner normals as the model file has its parts, not as they are shown largest."""
    out = L.normal.copy()
    for i in np.unique(m.node[L.corner]) if not m.skinned else []:
        if m.shown[i] is not m.world[0][i] and np.abs(m.shown[i] - m.world[0][i]).max() > 1e-6:
            s, r = m.node[L.corner] == i, m.world[0][i][:3, :3]
            out[s] = unit(L.normal[s] @ m.shown[i][:3, :3] @ np.linalg.inv(r)) if abs(np.linalg.det(r)) > 1e-30 else out[s]
    return out


def write(path, m, levels, source):
    """KEY.lods (docs/3d-models.md "Levels of detail"): what LodsFile in model_gltf.cpp reads"""
    out = MAGIC + struct.pack("<II", len(levels), 0) + struct.pack("<Q", geometry(m)) + source
    for L in levels:
        turret = m.on_turret[L.corner[L.index[:, 0]]]
        order = np.argsort(turret, kind="stable")
        idx = L.index[order]
        used, idx = np.unique(idx, return_inverse=True)
        o = np.argsort(L.corner[used], kind="stable")  # (in the full model's order: the packs' zip makes the numbers small)
        used, idx = used[o], np.argsort(o)[idx].reshape(-1, 3)
        pics = [(0, jpeg(L.rgb * 255, 82))]  # colour
        if (L.glow > 2 / 255).any():
            pics.append((1, jpeg(L.glow * 255, 80)))  # lamps
        if m.pbr:
            relief = halve(L.relief) if L.size > 2 else L.relief  # (the smaller levels need every texel for smooth highlights)
            # (its two directions side by side in grey: in colour, a flat mirror got a relief of 2 to 4 % from the JPEG)
            pics += [(2, jpeg(halve(L.orm) * 255, 80)), (4, jpeg(np.concatenate([relief[..., 0], relief[..., 1]], 1).clip(-1, 1) * 127.5 + 127.5, step=8))]
            if (L.house > 2 / 255).any():
                pics.append((3, jpeg(L.house * 255, 80)))
        out += struct.pack("<fIIIHHI", L.size, len(used), int((~turret).sum()), int(turret.sum()), L.sheet[0], L.sheet[1], len(pics))
        c = np.zeros(len(used), [("from", "<u4"), ("normal", "i1", 3), ("plain", "u1"), ("a", "<u2", 2), ("house", "u1"), ("metal", "u1"), ("zero", "u1", 2)])
        by = lambda v: np.clip(np.rint(v[used] * 255), 0, 255).astype(np.uint8)  # noqa: E731
        c["from"], c["normal"], c["plain"] = L.corner[used], np.rint(np.clip(at_rest(m, L)[used], -1, 1) * 127), L.plain[used]
        c["a"] = np.rint(np.clip(L.uv[used], 0, 1) * 65535)
        q = L.plain[used]
        # r, g, b, roughness (duller than the full model: a narrow face with one normal would flash as a whole)
        c["a"][q] = np.frombuffer(np.c_[by(L.v_rgb), by(DULL + (1 - DULL) * L.v_rough)][q].tobytes(), "<u2").reshape(-1, 2)
        c["house"], c["metal"] = by(L.v_house), by(L.v_metal)
        out += c.tobytes() + idx.astype("<u4" if len(used) > 65535 else "<u2").tobytes()
        out += b"\0" * (-len(out) % 4)
        for kind, data in pics:
            out += struct.pack("<II", kind, len(data)) + data + b"\0" * (-len(data) % 4)
    with open(path + ".tmp", "wb") as f:
        f.write(out)
    os.replace(path + ".tmp", path)
    return len(out)


def geometry(m):
    """The hash the game checks (visible_sides.py write())."""
    h = np.uint64(0xcbf29ce484222325)
    for _, _, pos, ix in vs.triangle_primitives(m.json, m.bin):
        for words in (pos, ix):
            if words is not None:
                h = np.uint64(vs.fnv(h, np.frombuffer(words.tobytes(), np.uint32)))
    return int(h)


# ---------------------------------------------------------------- pictures to look at

def picture(m, parts, levels, path, zoom=None):
    """Full model and levels side by side at the size where each level takes over, enlarged -> how far apart they are, 0 to 255"""
    pool, rows, off = ThreadPoolExecutor(nb.get_num_threads()), [], []
    for L in levels:
        pics, by = Pictures(parts, L.size, 6, pool, seed=5), []
        for k in range(6):
            a, b = shaded(m, pics, k, None), shaded(m, pics, k, L)
            seen = pics.ref[k][4].reshape(a.shape[0], SAMPLES, -1, SAMPLES).max((1, 3)) >= 0
            by.append((np.abs(a - b)[seen].mean(), (b - a)[seen].mean()))
            if k > 2:
                continue
            z = zoom or max(1, round(6 / L.size))
            rows.append(np.concatenate([np.kron(x[::-1], np.ones((z, z, 1))) for x in (a, b, np.minimum(np.abs(a - b) * 3, 255))], 1))
        off.append([round(float(x), 1) for x in np.mean(by, 0)])
    w = max(r.shape[1] for r in rows)
    Image.fromarray(np.concatenate([np.pad(r, ((0, 6), (0, w - r.shape[1]), (0, 0))) for r in rows]).clip(0, 255).astype(np.uint8)).save(path)
    return off


def smooth(img, uv):
    """Between texels, as the GPU reads the sheet."""
    x, y = uv[:, 0] * img.shape[1] - 0.5, uv[:, 1] * img.shape[0] - 0.5
    i, j = np.floor(x).astype(int), np.floor(y).astype(int)
    f, g = (x - i)[:, None], (y - j)[:, None]
    at = lambda a, b: img[np.clip(b, 0, img.shape[0] - 1), np.clip(a, 0, img.shape[1] - 1)]  # noqa: E731
    return (at(i, j) * (1 - f) + at(i + 1, j) * f) * (1 - g) + (at(i, j + 1) * (1 - f) + at(i + 1, j + 1) * f) * g


def shaded(m, pics, k, L, sun=(-0.45, 0.75, 0.48), house=(0.95, 0.16, 0.13)):
    """One view with a plain sun, the house paint red."""
    S, w, h, depth, owner = pics.ref[k]
    if L is None:
        T = pics.full
    else:
        T = L.corner[L.index]
        depth, owner = pics.level(T)[k]
    out = np.tile(np.array([196.0, 146, 92]), (h * SAMPLES, w * SAMPLES, 1))
    ys, xs = np.nonzero(owner >= 0)
    wt = np.empty((len(ys), 3))
    weights(S, np.ascontiguousarray(T, np.int32), owner, ys, xs, wt)
    t = owner[ys, xs]
    texel = lambda img, uv: img[np.minimum((np.mod(uv[:, 1], 1) * img.shape[0]).astype(int), img.shape[0] - 1), np.minimum((np.mod(uv[:, 0], 1) * img.shape[1]).astype(int), img.shape[1] - 1)]  # noqa: E731
    if L is None:
        c, mat = T[t], np.maximum(m.mat[T[t, 0]], 0)
        n = unit((m.bignorm[c] * wt[..., None]).sum(1)) * np.where(t < pics.fronts, 1, -1)[:, None]
        rgb, hs, tx = np.clip((m.rgb[c] * wt[..., None]).sum(1), 0, 1), m.m_house[mat].copy(), m.textured[T[t, 0]]
        uv = (m.uv[c] * wt[..., None]).sum(1)[tx]
        if tx.any():
            fine = lambda img: small(img, img.shape[0] / (Surface.detail(m, T) * pics.k))  # noqa: E731
            rgb[tx] *= texel(fine(m.base), uv) / 255
            if m.pbr:
                o = texel(fine(m.orm), uv) / 255
                hs[tx] = np.maximum(hs[tx], o[:, 3])
                rgb[tx] *= 1 - AMBIENT * (m.m_lit[mat][tx] == 1)[:, None] * (1 - o[:, :1])
    else:
        i = L.index[t]
        n, uv = unit((L.normal[i] * wt[..., None]).sum(1)), (L.uv[i] * wt[..., None]).sum(1)
        rgb, q = smooth(np.dstack([L.rgb, L.house, L.orm[..., 0]]), uv), L.plain[i[:, 0]]
        sunny = m.m_lit[np.maximum(m.mat[L.corner[i[:, 0]]], 0)] == 1
        rgb, hs = rgb[:, :3] * (1 - AMBIENT * sunny[:, None] * (1 - rgb[:, 4:])), rgb[:, 3] if m.pbr else (L.v_house[i] * wt).sum(1)
        rgb[q], hs[q] = (L.v_rgb[i] * wt[..., None]).sum(1)[q], (L.v_house[i] * wt).sum(1)[q]
    sun = np.array(sun) / np.linalg.norm(sun)
    f = np.where(m.m_lit[mat] == 1 if L is None else sunny, 0.45 + 0.62 * np.maximum(0, n @ sun), 0.85)
    lum = (rgb @ [0.299, 0.587, 0.114])[:, None]
    out[ys, xs] = np.clip((rgb * (1 - hs[:, None]) + lum * 1.8 * np.array(house) * hs[:, None]) * f[:, None] * 255, 0, 255)
    return out.reshape(h, SAMPLES, w, SAMPLES, 3).mean((1, 3))


# ---------------------------------------------------------------- the pack

def work(pack, also):
    """(name, GLB, the files its result depends on, kind, key) of everything that gets a .lods file"""
    for kind in ("building", "unit", "props"):
        d = os.path.join(pack, "models", kind)
        for n in sorted(os.listdir(d)) if os.path.isdir(d) else []:
            if n.endswith(".glb") and not n.startswith("._") and not n.endswith(("_lod1.glb", "_turret.glb")):
                key = re.sub(r"_damaged$", "", n[:-4])
                yield f"{kind}/{n[:-4]}", os.path.join(d, n), vs.variants_of(key, [pack] + also), kind, key
    for n in sorted(glob.glob(os.path.join(pack, "variants", "*_unload??.glb"))):
        if not os.path.basename(n).startswith("._") and vs.read_glb(n)[0].get("meshes"):
            yield f"variants/{os.path.basename(n)[:-4]}", n, [], "unit", re.sub(r"_unload\d\d$", "", os.path.basename(n)[:-4])


def source(glb, variants, skinned):
    h = hashlib.sha256(f"{VERSION} {SIZES} {SHAPE} {DEPTH} {CLOSE} {LINKS} {AREA} {OUTLINE} {TEXELS} {NARROW} {SHARPEN} {GROOVES} {LAMPS} {EDGE} {DULL} {AMBIENT} {WORTH}".encode())
    beside = glb[:-4] + ".sides"
    for f in [glb] + variants + ([beside] if os.path.exists(beside) else []):
        h.update(open(f, "rb").read())
    return h.digest()


def made_from(path):
    try:
        with open(path, "rb") as f:
            head = f.read(56)
    except FileNotFoundError:
        return None
    return head[24:] if head[:8] == MAGIC else None


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("pack")
    ap.add_argument("--out", default="", help="another pack folder to write to (default: PACK)")
    ap.add_argument("--also", action="append", default=[], help="another pack with pose variants (default: the main pack beside PACK)")
    ap.add_argument("--only", default="", help="comma-separated names without .glb")
    ap.add_argument("--threads", type=int, default=5)
    ap.add_argument("--pictures", default="", help="a folder for pictures of every level beside the full model")
    ap.add_argument("--report", default="")
    ap.add_argument("--verify", action="store_true", help="only check that every .sides and .lods file is there and up to date")
    a = ap.parse_args()
    a.also = vs.main_pack(a.pack, a.also)
    if a.verify:
        bad = vs.outdated(a.pack, a.also)
        for name, glb, variants, kind, key in work(a.pack, a.also):
            if made_from(glb[:-4] + ".lods") != source(glb, variants, False):
                bad.append(name + ".lods")
        for n in bad:
            print(f"missing or outdated: {n}")
        if bad:
            print("run tools/models/visible_sides.py and tools/models/model_levels.py on the pack")
        sys.exit(1 if bad else 0)
    nb.set_num_threads(a.threads)
    pool, only, report, total = ThreadPoolExecutor(a.threads), {k for k in a.only.split(",") if k}, {}, 0
    for name, glb, variants, kind, key in work(a.pack, a.also):
        if only and os.path.basename(name) not in only:
            continue
        dst = os.path.join(a.out, os.path.relpath(glb, a.pack))[:-4] + ".lods" if a.out else glb[:-4] + ".lods"
        made = source(glb, variants, False)
        if made_from(dst) == made and not a.pictures:
            continue
        t0, lines = time.time(), []
        m = Full(glb, "building" if kind == "props" else kind, key, variants)
        if not m.skinned and not os.path.exists(glb[:-4] + ".sides"):
            sys.exit(f"{glb[:-4]}.sides is missing: run tools/models/visible_sides.py on the pack first")
        marks = marks_of(glb, m, pool)
        parts, levels = levels_of(m, marks, pool, log=lines.append)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        size = write(dst, m, levels, made)
        total += size
        if a.pictures and levels:
            os.makedirs(a.pictures, exist_ok=True)
            lines.append("off by " + ", ".join(f"{e} ({b:+})" for e, b in picture(m, parts, levels, os.path.join(a.pictures, os.path.basename(name) + ".png"))))
        report[name] = {"triangles": len(m.T), "seen": int(((marks > 0) & (marks < 255)).sum()), "bytes": size,
                        "levels": [{"size": L.size, "triangles": len(L.index), "corners": len(L.corner), "sheet": L.sheet} for L in levels]}
        print(f"{name:42s} {len(m.T):6d} triangles, {report[name]['seen']:6d} seen | " + " | ".join(lines) + f" | {size / 1024:.0f} KB  ({time.time() - t0:.0f} s)", flush=True)
        if a.report:
            old = json.load(open(a.report)) if os.path.exists(a.report) else {}
            json.dump({**old, **report}, open(a.report, "w"), indent=1, sort_keys=True)
    if report:
        print(f"{len(report)} models, {total / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
