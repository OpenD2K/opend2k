"""Sculpting with distance fields, for the generators' organic parts (numpy only; Blender is needed for mesh_object
alone). First user: the Emperor barracks' lion skull and lion statue (emperor_lion.py).

A sculpt is put together from simple solids - ellipsoids, tapered capsules, tubes along a curve, rounded boxes -
on a voxel grid (Field): solids are ADDED (a union, sharp or blended over k px: muscle running into muscle), CUT
(eye sockets, the nasal opening, the mouth) or the whole is CLIPPED to a solid (a flat base). The grid holds the
signed distance to the surface (negative inside, px); surface_nets() turns it into a quad mesh (one vertex per cell
the surface crosses, placed at the mean of the crossings on the cell's edges: no stair steps), mesh_object() makes
the Blender object and thins it to a triangle budget. Everything is deterministic: the same numbers give the same
mesh, vertex for vertex.

The field can be asked where its surface is (Field.ray, Field.normal): what is fitted on a sculpt afterwards - a
band round a skull, a gem in a socket, a tooth in its gum - is placed on the sculpt itself, not on a guess.

    F = Field(lo, hi, voxel)                    # the box (px) and the voxel's size
    F.add(Ellipsoid(c, (rx, ry, rz), frame), Capsule(a, b, ra, rb), k=1.5)
    F.cut(Ellipsoid(...), k=0.6)
    F.clip(Plane((0, 0, 1), 0.0))               # keep what is above z = 0
    verts, quads = surface_nets(F)
    obj = mesh_object("lion", verts, quads, "gold", target=12000)

Frames: a Frame is a place and three axes (x forward, y left, z up); a solid given a frame is built in the frame's
own coordinates. Frame.turned(yaw, pitch, roll, at) gives a frame turned about a point of its own (a head on a neck,
a jaw on its hinge).
"""
import math

import numpy as np

BIG = 1.0e3


def unit(v):
    v = np.asarray(v, np.float64)
    n = float(np.linalg.norm(v))
    return v / n if n > 1e-12 else v


class Frame:
    """o = its origin (px); x = forward, z = up (made square to x), y = left."""

    def __init__(self, o=(0.0, 0.0, 0.0), x=(1.0, 0.0, 0.0), z=(0.0, 0.0, 1.0)):
        self.o = np.asarray(o, np.float64)
        self.x = unit(x)
        zz = np.asarray(z, np.float64) - self.x * float(np.dot(z, self.x))
        if np.linalg.norm(zz) < 1e-9:
            zz = np.asarray((0.0, 1.0, 0.0)) - self.x * self.x[1]
        self.z = unit(zz)
        self.y = np.cross(self.z, self.x)

    def P(self, lx, ly=0.0, lz=0.0):
        """A point of the frame in the world."""
        return self.o + self.x * lx + self.y * ly + self.z * lz

    def V(self, lx, ly=0.0, lz=0.0):
        """A direction of the frame in the world."""
        return self.x * lx + self.y * ly + self.z * lz

    def local(self, X, Y, Z):
        dx, dy, dz = X - np.float32(self.o[0]), Y - np.float32(self.o[1]), Z - np.float32(self.o[2])
        x, y, z = self.x.astype(np.float32), self.y.astype(np.float32), self.z.astype(np.float32)
        return (dx * x[0] + dy * x[1] + dz * x[2], dx * y[0] + dy * y[1] + dz * y[2], dx * z[0] + dy * z[1] + dz * z[2])

    def to_local(self, p):
        d = np.asarray(p, np.float64) - self.o
        return np.array((np.dot(d, self.x), np.dot(d, self.y), np.dot(d, self.z)))

    def at(self, lx, ly=0.0, lz=0.0):
        """The same axes at another point of the frame."""
        return Frame(self.P(lx, ly, lz), self.x, self.z)

    def turned(self, yaw=0.0, pitch=0.0, roll=0.0, at=(0.0, 0.0, 0.0)):
        """Turned about the point `at` (local): yaw to the left about z, then pitch up about the new y, then roll about
        the new x (deg). The new frame's origin is that point."""
        o = self.P(*at)
        x, y, z = self.x, self.y, self.z
        a = math.radians(yaw)
        x, y = x * math.cos(a) + y * math.sin(a), y * math.cos(a) - x * math.sin(a)
        a = math.radians(pitch)
        x, z = x * math.cos(a) + z * math.sin(a), z * math.cos(a) - x * math.sin(a)
        a = math.radians(roll)
        y, z = y * math.cos(a) + z * math.sin(a), z * math.cos(a) - y * math.sin(a)
        return Frame(o, x, z)


WORLD = Frame()


# ------------------------------------------------------------------------------------------------
# Solids: bounds() -> (lo, hi) in the world, dist(X, Y, Z) -> the distance (float32, negative inside)


class Ellipsoid:
    """Centre c and radii r along the frame's axes (c in the frame's coordinates)."""

    def __init__(self, c, r, frame=WORLD):
        self.f = frame
        self.c = np.asarray(c, np.float64)
        self.r = np.maximum(1e-3, np.asarray(r, np.float64))

    def bounds(self):
        w = self.f.P(*self.c)
        ax = np.stack((self.f.x, self.f.y, self.f.z))            # rows: the axes
        half = np.sqrt(((ax * self.r[:, None]) ** 2).sum(0))
        return w - half, w + half

    def dist(self, X, Y, Z):
        lx, ly, lz = self.f.local(X, Y, Z)
        r = self.r.astype(np.float32)
        qx, qy, qz = (lx - np.float32(self.c[0])) / r[0], (ly - np.float32(self.c[1])) / r[1], (lz - np.float32(self.c[2])) / r[2]
        k0 = np.sqrt(qx * qx + qy * qy + qz * qz)
        qx /= r[0]
        qy /= r[1]
        qz /= r[2]
        k1 = np.sqrt(qx * qx + qy * qy + qz * qz)
        return k0 * (k0 - 1.0) / np.maximum(k1, 1e-6)


class Capsule:
    """From a to b (the frame's coordinates) with the radius ra at a and rb at b."""

    def __init__(self, a, b, ra, rb=None, frame=WORLD):
        self.a, self.b = frame.P(*a), frame.P(*b)
        self.ra, self.rb = float(ra), float(ra if rb is None else rb)

    def bounds(self):
        r = max(self.ra, self.rb)
        return np.minimum(self.a, self.b) - r, np.maximum(self.a, self.b) + r

    def dist(self, X, Y, Z):
        a, b = self.a.astype(np.float32), self.b.astype(np.float32)
        ab = b - a
        ll = float(np.dot(ab, ab)) or 1e-9
        px, py, pz = X - a[0], Y - a[1], Z - a[2]
        t = np.clip((px * ab[0] + py * ab[1] + pz * ab[2]) / np.float32(ll), 0.0, 1.0)
        dx, dy, dz = px - t * ab[0], py - t * ab[1], pz - t * ab[2]
        return np.sqrt(dx * dx + dy * dy + dz * dz) - (np.float32(self.ra) + t * np.float32(self.rb - self.ra))


class Tube:
    """A chain of tapered capsules through pts [(x, y, z)] (the frame's coordinates) with the radii r (one per
    point, or one number)."""

    def __init__(self, pts, r, frame=WORLD):
        self.p = [frame.P(*q) for q in pts]
        self.r = [float(r)] * len(pts) if isinstance(r, (int, float)) else [float(q) for q in r]
        self.seg = [Capsule(a, b, ra, rb) for a, b, ra, rb in zip(self.p[:-1], self.p[1:], self.r[:-1], self.r[1:])]

    def bounds(self):
        los, his = zip(*(s.bounds() for s in self.seg))
        return np.min(los, 0), np.max(his, 0)

    def dist(self, X, Y, Z):
        d = None
        for s in self.seg:
            q = s.dist(X, Y, Z)
            d = q if d is None else np.minimum(d, q)
        return d


class Group:
    """Several solids as ONE: their union, blended over k px among themselves, less the solids in `less` (incised
    lines). Added to a field with its own, sharper k, the group keeps its edge against what is there - a lock of a
    mane: round inside, crisp against its neighbours."""

    def __init__(self, shapes, k=0.0, less=()):
        self.s, self.k, self.less = list(shapes), float(k), list(less)

    def bounds(self):
        los, his = zip(*(q.bounds() for q in self.s))
        return np.min(los, 0), np.max(his, 0)

    def dist(self, X, Y, Z):
        d = None
        for q in self.s:
            e = q.dist(X, Y, Z)
            d = e if d is None else (smin(d, e, self.k) if self.k > 0 else np.minimum(d, e))
        for q in self.less:
            d = np.maximum(d, -q.dist(X, Y, Z))
        return d


class Box:
    """A box about c with the half sizes `half` along the frame's axes, its edges rounded with the radius r."""

    def __init__(self, c, half, frame=WORLD, r=0.0):
        self.f, self.c, self.h, self.r = frame, np.asarray(c, np.float64), np.asarray(half, np.float64), float(r)

    def bounds(self):
        w = self.f.P(*self.c)
        ax = np.abs(np.stack((self.f.x, self.f.y, self.f.z)))
        half = (ax * self.h[:, None]).sum(0)
        return w - half, w + half

    def dist(self, X, Y, Z):
        lx, ly, lz = self.f.local(X, Y, Z)
        h = (self.h - self.r).astype(np.float32)
        qx, qy, qz = np.abs(lx - np.float32(self.c[0])) - h[0], np.abs(ly - np.float32(self.c[1])) - h[1], np.abs(lz - np.float32(self.c[2])) - h[2]
        out = np.sqrt(np.maximum(qx, 0.0) ** 2 + np.maximum(qy, 0.0) ** 2 + np.maximum(qz, 0.0) ** 2)
        return out + np.minimum(np.maximum(qx, np.maximum(qy, qz)), 0.0) - np.float32(self.r)


class Plane:
    """The half space behind the plane through o whose normal n looks OUT of it (inside where (p - o) . n < 0).
    Field.clip(Plane((0, 0, -1), (0, 0, z))) keeps what is above z; Field.cut(Plane(...)) takes the half space away."""

    def __init__(self, n, o=(0.0, 0.0, 0.0), frame=WORLD):
        self.n = unit(frame.V(*n))
        self.o = frame.P(*o)

    def bounds(self):
        return np.full(3, -BIG), np.full(3, BIG)

    def dist(self, X, Y, Z):
        n, o = self.n.astype(np.float32), self.o.astype(np.float32)
        return (X - o[0]) * n[0] + (Y - o[1]) * n[1] + (Z - o[2]) * n[2]


def smin(a, b, k):
    """The smaller of two distances, blended over k px (a smooth union)."""
    h = np.clip(0.5 + 0.5 * (b - a) / np.float32(k), 0.0, 1.0)
    return b + (a - b) * h - np.float32(k) * h * (1.0 - h)


class Kit:
    """Solids in a frame's coordinates, everything x `s` (the sculpt's size), with left / right pairs:
    K.E(c, r) an ellipsoid, K.C(a, b, ra, rb) a capsule, K.T(pts, r) a tube, K.B(c, half, r) a box; the same with
    a 2 (E2, C2, T2, B2) -> the solid and its mirror image in the frame's x-z plane (y -> -y).
    K.sub(yaw, pitch, roll, at) -> a Kit on the frame turned about `at`; K.P(x, y, z) -> the world point."""

    def __init__(self, frame=WORLD, s=1.0):
        self.f, self.s = frame, float(s)

    def _v(self, p):
        return tuple(float(q) * self.s for q in p)

    def P(self, x, y=0.0, z=0.0):
        return self.f.P(x * self.s, y * self.s, z * self.s)

    def V(self, x, y=0.0, z=0.0):
        return self.f.V(x, y, z)

    def sub(self, yaw=0.0, pitch=0.0, roll=0.0, at=(0.0, 0.0, 0.0)):
        return Kit(self.f.turned(yaw, pitch, roll, self._v(at)), self.s)

    def E(self, c, r):
        return Ellipsoid(self._v(c), self._v(r), self.f)

    def C(self, a, b, ra, rb=None):
        return Capsule(self._v(a), self._v(b), ra * self.s, None if rb is None else rb * self.s, self.f)

    def T(self, pts, r):
        r = r * self.s if isinstance(r, (int, float)) else [q * self.s for q in r]
        return Tube([self._v(q) for q in pts], r, self.f)

    def B(self, c, half, r=0.0):
        return Box(self._v(c), self._v(half), self.f, r * self.s)

    @staticmethod
    def _m(p):
        return (p[0], -p[1], p[2])

    def E2(self, c, r):
        return [self.E(c, r), self.E(self._m(c), r)]

    def C2(self, a, b, ra, rb=None):
        return [self.C(a, b, ra, rb), self.C(self._m(a), self._m(b), ra, rb)]

    def T2(self, pts, r):
        return [self.T(pts, r), self.T([self._m(q) for q in pts], r)]

    def B2(self, c, half, r=0.0):
        return [self.B(c, half, r), self.B(self._m(c), half, r)]


# ------------------------------------------------------------------------------------------------
# The grid


class Field:
    """A box lo .. hi (px) of voxels `voxel` px wide holding the signed distance to the sculpt's surface."""

    def __init__(self, lo, hi, voxel):
        self.lo = np.asarray(lo, np.float64)
        self.h = float(voxel)
        self.n = np.maximum(2, np.ceil((np.asarray(hi, np.float64) - self.lo) / self.h).astype(int) + 1)
        self.d = np.full(tuple(self.n), BIG, np.float32)
        self.ax = [self.lo[i] + self.h * np.arange(self.n[i]) for i in range(3)]
        self.count = 0

    def _block(self, lo, hi, pad):
        i0 = np.maximum(0, np.floor((np.asarray(lo) - pad - self.lo) / self.h).astype(int))
        i1 = np.minimum(self.n, np.ceil((np.asarray(hi) + pad - self.lo) / self.h).astype(int) + 1)
        if np.any(i1 <= i0):
            return None
        sl = tuple(slice(int(a), int(b)) for a, b in zip(i0, i1))
        X = self.ax[0][sl[0]].astype(np.float32)[:, None, None]
        Y = self.ax[1][sl[1]].astype(np.float32)[None, :, None]
        Z = self.ax[2][sl[2]].astype(np.float32)[None, None, :]
        return sl, X, Y, Z

    def _each(self, shapes, k):
        for s in shapes:
            if isinstance(s, (list, tuple)):
                yield from self._each(s, k)
                continue
            lo, hi = s.bounds()
            b = self._block(lo, hi, k + 2.0 * self.h)
            if b is not None:
                self.count += 1
                yield s, b

    def add(self, *shapes, k=0.0):
        """Union with the solids; k > 0 blends each into what is there over k px."""
        for s, (sl, X, Y, Z) in self._each(shapes, k):
            q = s.dist(X, Y, Z)
            self.d[sl] = smin(self.d[sl], q, k) if k > 0 else np.minimum(self.d[sl], q)
        return self

    def cut(self, *shapes, k=0.0):
        """The solids are taken out; k > 0 rounds the cut's edge over k px."""
        for s, (sl, X, Y, Z) in self._each(shapes, k):
            q = -s.dist(X, Y, Z)
            self.d[sl] = -smin(-self.d[sl], -q, k) if k > 0 else np.maximum(self.d[sl], q)
        return self

    def clip(self, *shapes, k=0.0):
        """Only what lies inside the solids is kept (the whole grid is visited)."""
        sl, X, Y, Z = self._block(self.lo, self.lo + self.h * (self.n - 1), 0.0)
        for s in shapes:
            q = s.dist(X, Y, Z)
            self.d[sl] = -smin(-self.d[sl], -q, k) if k > 0 else np.maximum(self.d[sl], q)
        return self

    def merge(self, other, k=0.0):
        """Union with another field on the same grid."""
        self.d = smin(self.d, other.d, k) if k > 0 else np.minimum(self.d, other.d)
        return self

    # ---- asking the field
    def sample(self, pts):
        """The distance at the points (N, 3), trilinear."""
        g = (np.asarray(pts, np.float64).reshape(-1, 3) - self.lo) / self.h
        i = np.clip(np.floor(g).astype(int), 0, self.n - 2)
        f = np.clip(g - i, 0.0, 1.0)
        d = self.d
        x0, y0, z0 = i[:, 0], i[:, 1], i[:, 2]
        fx, fy, fz = f[:, 0], f[:, 1], f[:, 2]
        c00 = d[x0, y0, z0] * (1 - fx) + d[x0 + 1, y0, z0] * fx
        c10 = d[x0, y0 + 1, z0] * (1 - fx) + d[x0 + 1, y0 + 1, z0] * fx
        c01 = d[x0, y0, z0 + 1] * (1 - fx) + d[x0 + 1, y0, z0 + 1] * fx
        c11 = d[x0, y0 + 1, z0 + 1] * (1 - fx) + d[x0 + 1, y0 + 1, z0 + 1] * fx
        return (c00 * (1 - fy) + c10 * fy) * (1 - fz) + (c01 * (1 - fy) + c11 * fy) * fz

    def normal(self, p):
        """Out of the surface near p."""
        p = np.asarray(p, np.float64)
        e = self.h
        g = np.array([float(self.sample(p + np.eye(3)[i] * e)[0] - self.sample(p - np.eye(3)[i] * e)[0]) for i in range(3)])
        return unit(g)

    def ray(self, origin, direction, reach, inside=False):
        """Where the ray from `origin` first meets the surface within `reach` px (None if it does not). inside: the
        ray starts inside the sculpt and the point where it leaves is wanted."""
        o, dv = np.asarray(origin, np.float64), unit(direction)
        ts = np.arange(0.0, reach + self.h, self.h * 0.5)
        v = self.sample(o[None, :] + ts[:, None] * dv[None, :])
        if inside:
            v = -v
        hit = np.nonzero(v < 0.0)[0]
        if not len(hit) or hit[0] == 0:
            return None if not len(hit) else o.copy()
        j = int(hit[0])
        t = ts[j - 1] + (ts[j] - ts[j - 1]) * float(v[j - 1] / (v[j - 1] - v[j]))
        return o + dv * t

    def volume_bounds(self):
        """The box of the cells the surface crosses (px)."""
        m = self.d < 0.0
        out = []
        for i in range(3):
            a = np.nonzero(m.any(axis=tuple(j for j in range(3) if j != i)))[0]
            out.append((self.ax[i][a[0]], self.ax[i][a[-1]]) if len(a) else (0.0, 0.0))
        return out


# ------------------------------------------------------------------------------------------------
# The surface


def surface_nets(F):
    """-> (vertices (N, 3) float64 px, quads (M, 4) int): one vertex in every cell the surface crosses, at the mean of
    the crossings on the cell's twelve edges; a quad round every grid edge that crosses the surface, wound so that
    it looks out of the sculpt."""
    d = F.d
    inside = d < 0.0
    nx, ny, nz = d.shape
    cnt = np.zeros((nx - 1, ny - 1, nz - 1), np.uint8)
    for i in (0, 1):
        for j in (0, 1):
            for k in (0, 1):
                cnt += inside[i:nx - 1 + i, j:ny - 1 + j, k:nz - 1 + k]
    act = (cnt > 0) & (cnt < 8)
    ci, cj, ck = np.nonzero(act)
    n = len(ci)
    idx = np.full(act.shape, -1, np.int64)
    idx[ci, cj, ck] = np.arange(n)
    # the eight corners' values of every active cell
    cv = np.empty((n, 2, 2, 2), np.float32)
    for i in (0, 1):
        for j in (0, 1):
            for k in (0, 1):
                cv[:, i, j, k] = d[ci + i, cj + j, ck + k]
    acc = np.zeros((n, 3), np.float64)
    num = np.zeros(n, np.float64)
    corners = [(i, j, k) for i in (0, 1) for j in (0, 1) for k in (0, 1)]
    for a in corners:
        for axis in range(3):
            if a[axis]:
                continue
            b = list(a)
            b[axis] = 1
            va, vb = cv[:, a[0], a[1], a[2]], cv[:, b[0], b[1], b[2]]
            cross = (va < 0.0) != (vb < 0.0)
            den = np.where(cross, va - vb, 1.0)
            t = np.where(cross, va / den, 0.0).astype(np.float64)
            p = np.array(a, np.float64)[None, :].repeat(n, 0)
            p[:, axis] += t
            acc += p * cross[:, None]
            num += cross
    verts = (np.stack((ci, cj, ck), 1) + acc / np.maximum(num, 1.0)[:, None]) * F.h + F.lo
    quads = []
    # x edges: between (i, j, k) and (i + 1, j, k); the four cells round it
    e = inside[:-1, 1:-1, 1:-1] != inside[1:, 1:-1, 1:-1]
    i, j, k = np.nonzero(e)
    j, k = j + 1, k + 1
    q = np.stack((idx[i, j - 1, k - 1], idx[i, j, k - 1], idx[i, j, k], idx[i, j - 1, k]), 1)
    flip = inside[i, j, k]
    q[flip] = q[flip][:, ::-1]
    quads.append(q)
    # y edges
    e = inside[1:-1, :-1, 1:-1] != inside[1:-1, 1:, 1:-1]
    i, j, k = np.nonzero(e)
    i, k = i + 1, k + 1
    q = np.stack((idx[i - 1, j, k - 1], idx[i - 1, j, k], idx[i, j, k], idx[i, j, k - 1]), 1)
    flip = inside[i, j, k]
    q[flip] = q[flip][:, ::-1]
    quads.append(q)
    # z edges
    e = inside[1:-1, 1:-1, :-1] != inside[1:-1, 1:-1, 1:]
    i, j, k = np.nonzero(e)
    i, j = i + 1, j + 1
    q = np.stack((idx[i - 1, j - 1, k], idx[i, j - 1, k], idx[i, j, k], idx[i - 1, j, k]), 1)
    flip = inside[i, j, k]
    q[flip] = q[flip][:, ::-1]
    quads.append(q)
    quads = np.concatenate(quads, 0)
    quads = quads[(quads >= 0).all(1)]
    return verts, quads


def mesh_object(name, verts, quads, material, target=None, smooth=1, keep=None):
    """The Blender object of a surface (px), its material from the generators' palette (combat_tank_v3.mat).
    smooth = rounds of light smoothing (takes the voxels' ripple off), target = the triangle budget it is thinned to
    (Decimate, collapse). keep(co) -> True for vertices the smoothing must not move."""
    import bmesh
    import bpy
    import combat_tank_v3 as V3
    me = bpy.data.meshes.new(name)
    me.from_pydata(np.asarray(verts, np.float64).tolist(), [], np.asarray(quads).tolist())
    me.update()
    bm = bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-6)
    loose = [v for v in bm.verts if not v.link_faces]
    if loose:
        bmesh.ops.delete(bm, geom=loose, context="VERTS")
    for _ in range(smooth):
        vs = [v for v in bm.verts if keep is None or not keep(v.co)]
        bmesh.ops.smooth_vert(bm, verts=vs, factor=0.5, use_axis_x=True, use_axis_y=True, use_axis_z=True)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    me.materials.append(V3.mat(material))
    tris = sum(len(p.vertices) - 2 for p in me.polygons)
    if target and tris > target:
        m = o.modifiers.new("thin", "DECIMATE")
        m.decimate_type = "COLLAPSE"
        m.ratio = target / tris
        m.use_collapse_triangulate = True
        bpy.ops.object.select_all(action="DESELECT")
        o.select_set(True)
        bpy.context.view_layer.objects.active = o
        bpy.ops.object.modifier_apply(modifier=m.name)
    return o
