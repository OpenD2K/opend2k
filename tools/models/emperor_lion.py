"""The two lions of the Reimagined Emperor barracks (tools/models/reimagined_barracks_emperor.py), sculpted with
distance fields (sdf_sculpt.py): our own designs, made from nothing but the numbers below.

  skull(frame, ...)    variant "skull": a LION's skull, a trophy - short and broad: the round braincase with its
                       sagittal and nuchal crests, the waist behind the eyes, the high broad forehead with its two
                       postorbital points, the short, deep, square muzzle with the canine roots' bulges and the open
                       nose in its front, the large round eye sockets that look forward, the cheek arches standing
                       wide and free of the braincase, the palate; the lower jaw on its hinge, dropped (the skull
                       roars): two deep bodies meeting in the chin, the ascending plates with the coronoid blades
                       inside the arches. The teeth are parts of their own (tooth()), a cat's: four big canines,
                       the small incisors in a row between them, a gap, then a few low shearing teeth far back.
  statue(frame, ...)   variant "statue": a lion SEJANT - seated upright on its haunches, the forelegs two columns,
                       the head raised and roaring - cast in gold: a deep chest, the shoulders' points, the ribs,
                       folded haunches, big paws with their toes, the tail laid round the flank with its tuft; a
                       mane of large flowing locks in tiers (each a broad tongue with two incised lines and a
                       lifted point); a broad muzzle, a heavy brow, small round ears.

Both return a dict: fields = {material role: Field}, teeth = [(name, points, radii, role)] (lofted by the generator:
crisp, a part each), marks = {name: world point or direction} - the eye sockets, the mouth and where the roar goes,
where the straps and mounts take hold. Everything in ORIGINAL SPRITE PIXELS (x east, y north, z up); a frame's x is
the animal's forward, y its left, z its up. Nothing is copied from any artwork.

Blender is not needed here: tools/models/wind_trap_check/emperor_lion_preview.py renders the fields themselves
(numpy), which is how the shapes were worked out.
"""
import math

import numpy as np

import sdf_sculpt as SD

Frame, Field, Kit = SD.Frame, SD.Field, SD.Kit


def _bounds(kits_boxes, pad):
    """The world box of local boxes [(Kit, (x0, x1, y0, y1, z0, z1))] (px before the kit's scale)."""
    pts = []
    for K, (x0, x1, y0, y1, z0, z1) in kits_boxes:
        for x in (x0, x1):
            for y in (y0, y1):
                for z in (z0, z1):
                    pts.append(K.P(x, y, z))
    pts = np.array(pts)
    return pts.min(0) - pad, pts.max(0) + pad


def tooth(K, name, pts, radii, role="tooth"):
    """A tooth along the points (the kit's coordinates): (name, world points, world radii, role)."""
    return (name, [K.P(*p) for p in pts], [r * K.s for r in radii], role)


# ------------------------------------------------------------------------------------------------
# The skull

SKULL = dict(
    gape=31.0,                           # how far the lower jaw is dropped (deg)
    hinge=(-9.2, 0.0, -3.4),             # the jaw's hinge (the line through the two condyles)
    fang=7.4, fang_low=5.8,              # the upper / lower canines' length out of the bone (a lion's: a sixth of the skull)
)


def skull(frame, s=1.0, voxel=0.3, gape=None, broken=()):
    """The skull in `frame` (x = out of the snout, z = out of the crown), s = its size (1: 38.5 px long, 25.6 wide).
    A LION's, as a cat's skull is and a reptile's is not: short and broad - a round braincase with a crest along
    its crown, a high broad forehead, cheek arches standing wide, large round eye sockets that look forward, a
    short, deep, square muzzle with the open nose in its front - and a cat's teeth: four big canines, small incisors
    in a row between them, a gap, then a few low shearing teeth far back (no row of fangs).
    broken = names of teeth broken off short (the damaged model: "fang_ur", "fang_ul", "fang_lr", "fang_ll")."""
    S = SKULL
    gape = S["gape"] if gape is None else gape
    C = Kit(frame, s)                                        # the cranium
    J = C.sub(pitch=-gape, at=S["hinge"])                    # the lower jaw: the cranium's frame turned about the hinge
    hx, hy, hz = S["hinge"]

    def j(p):                                                # a point given in the cranium's numbers (jaw closed) -> the jaw's kit
        return (p[0] - hx, p[1] - hy, p[2] - hz)
    lo, hi = _bounds([(C, (-19.8, 21.0, -14.5, 14.5, -17.0, 11.5)), (J, (-4.0, 28.5, -10.0, 10.0, -9.5, 9.0))], 1.5 * s)
    F = Field(lo, hi, voxel)

    # ---- the cranium: a round braincase, a high broad forehead, a short deep muzzle
    F.add(C.E((-8.2, 0, 2.0), (9.0, 6.3, 6.1)))                                   # the braincase
    F.add(C.E((-13.4, 0, -1.8), (4.4, 6.6, 3.7)), k=1.5)                          # its base at the back (the mastoids)
    F.add(C.E((3.6, 0, 3.8), (6.4, 7.5, 4.8)), k=2.2)                             # the forehead: high, broad between the eyes
    F.add(C.C((5.0, 0, 5.0), (15.8, 0, 2.2), 3.4, 2.7), k=2.0)                    # the nasal bridge, falling evenly to the nose
    F.add(C.B((12.6, 0, -0.4), (5.0, 5.3, 4.0), 2.6), k=1.6)                      # the muzzle: short, deep and square
    F.add(C.E((17.6, 0, -2.4), (2.3, 4.3, 2.5)), k=1.2)                           # its front (the incisors' bone)
    F.add(C.E2((15.2, 5.0, -0.8), (2.5, 1.9, 4.5)), k=1.0)                        # the canine roots' bulges
    F.add(C.E2((7.4, 7.0, -2.4), (3.9, 2.6, 2.7)), k=1.4)                         # the cheek under the eye
    F.add(C.E2((9.4, 4.8, 0.8), (4.0, 2.7, 4.2)), k=1.6)                          # the muzzle's root: broad
    F.add(C.E2((-9.2, 7.5, -2.5), (3.1, 2.8, 2.2)), k=1.2)                        # the jaw's sockets
    F.add(C.E2((-12.0, 4.3, -4.8), (2.7, 2.1, 1.7)), k=0.7)                       # the ear capsules under the base
    F.add(C.E2((-17.4, 1.9, -3.2), (1.5, 1.5, 1.3)), k=0.5)                       # the neck's knuckles
    # the crests: a blade along the crown that rises towards the back, a plate across the back that overhangs the
    # nape, a ridge from it down either side to the ear
    F.add(C.E((-8.6, 0, 7.6), (8.6, 0.9, 2.0)), k=0.9)
    F.add(C.E((-14.2, 0, 7.9), (4.6, 1.0, 2.9)), k=0.8)
    F.add(C.E((-17.6, 0, 3.6), (1.5, 5.6, 4.9)), k=1.4)
    F.add(C.T2([(-17.4, 0.6, 7.6), (-16.2, 5.0, 2.6), (-12.6, 7.8, -1.0)], [1.0, 0.95, 1.1]), k=0.8)
    # the cheek arches: wide and deep, standing free of the braincase, from the cheek round to the jaw's socket; a
    # point rises from each behind the eye to meet the forehead's (a cat's eye ring: all but closed)
    for dz, r in ((-0.2, 1.4), (1.5, 1.3), (3.0, 1.0)):
        arch = [(8.2, 7.6, -2.6 + dz), (3.4, 11.7, -2.3 + dz), (-2.6, 12.8, -1.6 + dz), (-7.6, 11.0, -1.5 + dz), (-10.3, 8.0, -1.4 + dz)]
        F.add(C.T2(arch, [r * 1.25, r, r, r * 1.05, r * 1.3]), k=0.7)
    F.add(C.C2((2.6, 5.9, 4.9), (1.0, 9.4, 2.9), 1.5, 0.7), k=1.0)
    F.add(C.C2((2.2, 11.6, 0.6), (1.4, 10.4, 2.5), 1.1, 0.6), k=0.6)
    # ---- what is open
    F.cut(C.E2((-3.4, 9.2, 0.6), (6.6, 2.7, 5.4)), k=0.8)                          # between the braincase and the arches
    for sg in (1, -1):                                                             # the eye sockets: large, round, looking forward
        O = C.sub(yaw=22.0 * sg, pitch=14.0, at=(7.0, 6.2 * sg, 1.9))              # (and a little out and up)
        F.cut(O.E((0, 0, 0), (5.2, 3.9, 4.1)), k=0.7)
    N = C.sub(pitch=38.0, at=(17.2, 0.0, 1.6))                                    # the open nose: a wide pear in the muzzle's front
    F.cut(N.E((0.3, 0, -0.5), (4.4, 3.3, 2.5)), k=0.5)
    F.cut(N.E((-0.2, 0, 1.5), (3.8, 2.2, 2.0)), k=0.5)
    F.cut(C.E2((11.2, 5.9, -0.4), (0.9, 0.9, 0.8)), k=0.3)                         # a small hole under each eye
    F.cut(C.B((9.0, 0, -8.9), (15.0, 10.0, 4.4), 0.3), k=0.5)                      # the palate: flat
    F.cut(C.E((7.5, 0, -4.3), (9.0, 3.6, 2.3)), k=0.8)                             # ... and hollow between the tooth rows
    F.cut(C.E((-10.0, 0, -5.6), (5.0, 3.6, 2.6)), k=0.8)                           # the skull's base behind it
    # ---- the lower jaw (its numbers are the closed jaw's, in the cranium's coordinates): short and deep
    for dz, r, sag in ((-1.9, 1.9, 0.9), (1.0, 1.7, 0.0)):                         # (its lower edge bellies down)
        body = [j((-6.0, 7.0, -8.4 + dz)), j((1.5, 6.6, -8.6 + dz - sag)), j((8.0, 5.6, -8.7 + dz - sag)), j((13.0, 3.9, -8.7 + dz - 0.4 * sag)), j((16.0, 1.5, -8.5 + dz))]
        F.add(J.T2(body, [r, r, r, r * 1.05, r * 1.1]), k=0.6)
    F.add(J.E(j((16.0, 0, -8.7)), (3.0, 3.8, 4.3)), k=1.0)                         # the chin: deep and round
    F.add(J.E2(j((-6.6, 7.2, -5.6)), (4.4, 1.4, 4.9)), k=0.9)                      # the ascending plates
    F.add(J.C2(j((-5.4, 7.3, -3.8)), j((-2.8, 7.7, 2.4)), 2.0, 1.0), k=0.8)        # the coronoid blades: tall, up inside the arches
    F.add(J.E2(j((-9.2, 7.3, -3.5)), (1.5, 2.5, 1.35)), k=0.6)                     # the condyles
    F.add(J.C2(j((-8.0, 7.2, -8.6)), j((-11.2, 7.0, -9.8)), 1.5, 0.85), k=0.7)     # the angles
    F.cut(J.E2(j((-6.2, 6.0, -5.8)), (2.6, 0.9, 2.6)), k=0.4)                      # the hollow in each plate's inner side

    # ---- the teeth: a cat's
    teeth = []
    fu, fl = S["fang"], S["fang_low"]
    for sg, tag in ((1, "l"), (-1, "r")):
        # the upper canine: long, round, a little curved back
        pts = [(15.0, 4.9 * sg, -3.2), (15.3, 5.1 * sg, -3.8 - 0.36 * fu), (14.9, 5.15 * sg, -3.8 - 0.72 * fu), (14.0, 5.1 * sg, -3.8 - fu)]
        rad = [1.75, 1.55, 1.0, 0.14]
        if f"fang_u{tag}" in broken:
            pts, rad = pts[:2] + [(15.15, 5.12 * sg, -3.8 - 0.5 * fu)], rad[:2] + [1.15]
        teeth.append(tooth(C, f"fang_u{tag}", pts, rad, "fang"))
        # the lower canine: before the upper one when the jaws close
        pts = [j((17.0, 3.7 * sg, -7.0)), j((17.3, 3.9 * sg, -6.4 + 0.36 * fl)), j((17.1, 4.0 * sg, -6.4 + 0.72 * fl)), j((16.4, 4.0 * sg, -6.4 + fl))]
        rad = [1.5, 1.34, 0.9, 0.12]
        if f"fang_l{tag}" in broken:
            pts, rad = pts[:2] + [j((17.25, 3.95 * sg, -6.4 + 0.5 * fl))], rad[:2] + [1.0]
        teeth.append(tooth(J, f"fang_l{tag}", pts, rad, "fang"))
        for i, (y, r, h) in enumerate(((0.75, 0.5, 1.1), (2.0, 0.55, 1.25), (3.2, 0.7, 1.7))):       # the upper incisors: small, in a row
            x = 19.3 - 0.09 * y * y
            teeth.append(tooth(C, f"inc_u{tag}{i}", [(x, y * sg, -3.9), (x + 0.1, y * sg, -4.3 - h * 0.55), (x + 0.05, y * sg, -4.3 - h)], [r, r * 0.92, r * 0.4]))
        for i, (y, r, h) in enumerate(((0.6, 0.42, 0.9), (1.6, 0.46, 1.0), (2.5, 0.55, 1.2))):       # the lower incisors
            x = 18.6 - 0.10 * y * y
            teeth.append(tooth(J, f"inc_l{tag}{i}", [j((x, y * sg, -6.3)), j((x + 0.1, y * sg, -5.9 + h * 0.55)), j((x, y * sg, -5.9 + h))], [r, r * 0.92, r * 0.4]))
        # behind a gap the cheek teeth, low and broad: a peg, a cone, the shearing tooth's three cusps
        for i, (x, y, r, h) in enumerate(((11.4, 5.7, 0.55, 0.7), (9.5, 6.1, 1.05, 1.5))):
            teeth.append(tooth(C, f"pm_u{tag}{i}", [(x, y * sg, -4.2), (x, y * sg, -4.6 - h * 0.5), (x - 0.1, y * sg, -4.6 - h)], [r, r * 0.85, 0.25]))
        for i, (x, r, h) in enumerate(((7.5, 1.25, 1.9), (5.8, 1.2, 1.5), (4.4, 1.0, 1.0))):
            teeth.append(tooth(C, f"car_u{tag}{i}", [(x, (6.45 + 0.1 * i) * sg, -4.1), (x, (6.5 + 0.1 * i) * sg, -4.5 - h * 0.5), (x - 0.15, (6.5 + 0.1 * i) * sg, -4.5 - h)],
                               [r, r * 0.84, 0.25]))
        for i, (x, y, r, h) in enumerate(((9.8, 5.3, 0.95, 1.3), (7.7, 5.75, 1.1, 1.7), (5.6, 6.05, 1.2, 1.9), (3.9, 6.25, 1.1, 1.5))):   # the lower cheek teeth
            teeth.append(tooth(J, f"ct_l{tag}{i}", [j((x, y * sg, -6.4)), j((x, y * sg, -5.9 + h * 0.5)), j((x - 0.1, y * sg, -5.9 + h))], [r, r * 0.85, 0.25]))

    fwd = C.V(1, 0, 0)
    mouth = (C.P(12.0, 0, -5.5) + J.P(*j((12.0, 0, -6.0)))) / 2          # between the jaws, behind the canines
    roar = SD.unit(C.V(1, 0, 0) + J.V(1, 0, 0))                           # out of the mouth: the jaws' bisector
    marks = dict(
        eye_l=C.P(5.9, 5.3, 1.6), eye_r=C.P(5.9, -5.3, 1.6),              # deep in the sockets
        eye_axis_l=SD.unit(C.V(0.86, 0.36, 0.36)), eye_axis_r=SD.unit(C.V(0.86, -0.36, 0.36)),
        mouth=mouth, roar=roar, forward=fwd, up=C.V(0, 0, 1), left=C.V(0, 1, 0),
        crown=C.P(-9.0, 0, 9.4), occiput=C.P(-18.6, 0, 2.0), chin=J.P(*j((18.2, 0, -9.6))), snout=C.P(19.6, 0, 0.5),
        jaw_fwd=J.V(1, 0, 0), jaw_up=J.V(0, 0, 1), hinge=C.P(*S["hinge"]),
        brow=C.P(1.0, 0, 7.0), length=38.5 * s, width=25.6 * s)
    return dict(fields=dict(bone=F), teeth=teeth, marks=marks, kits=dict(cranium=C, jaw=J, j=j))


# ------------------------------------------------------------------------------------------------
# The statue: a lion sejant - seated upright, roaring

# The mane: large flame-shaped locks in tiers, as a founder would model them for casting - few and big, each of
# three strands that run together into one point, laid along the mane's volume: away from the face, then down.
# (angle from the face's axis in deg; where round that axis, in deg from the crest, the left side's - the right side
# mirrors them, 0 and 180 lie on the middle line; length; a strand's radius). Round the head (from the brow back to
# the nape), then round the neck (down the chest, over the shoulders, down the back).
MANE_HEAD = [
    (44.0, (26.0, 74.0, 122.0, 166.0), 8.8, 1.22),
    (66.0, (0.0, 47.0, 93.0, 139.0), 10.6, 1.38),
    (90.0, (23.0, 67.0, 111.0, 153.0), 11.8, 1.48),
    (116.0, (0.0, 45.0, 89.0, 133.0), 11.6, 1.50),
    (142.0, (30.0, 86.0), 9.8, 1.42),
]
MANE_BODY = [
    (64.0, (38.0, 92.0, 142.0, 180.0), 11.0, 1.42),
    (90.0, (0.0, 60.0, 114.0, 162.0), 11.6, 1.46),
    (116.0, (32.0, 88.0, 140.0, 180.0), 11.2, 1.44),
]
LION = dict(
    head_at=(3.8, 0.0, 30.2),            # where the head sits on the neck (the body's coordinates)
    head_yaw=0.0, head_pitch=21.0,       # the head looks straight ahead, raised
    gape=27.0,                           # the roar
    jaw_hinge=(1.6, 0.0, -1.9),          # in the head's coordinates
)
# a lock from its root to its point: (how far along it, a strand's radius, how far apart its strands lie, how high
# it stands off the mane) - the last three in strand radii: sunk at its root, lifted at its point
LOCK = ((0.0, 0.80, 1.0, -0.75), (0.2, 1.0, 1.0, 0.0), (0.42, 0.98, 0.94, 0.5), (0.64, 0.84, 0.78, 0.9), (0.84, 0.56, 0.48, 1.25), (1.0, 0.10, 0.0, 1.7))


def _mane(F, M, centre, face, tiers, mirror, k=0.08, sag=0.2, curl=0.13, seed=7):
    """The mane's locks on its volume M (a field of the mane alone). A lock's root lies on M where the ray from
    `centre` at the tier's angle from `face` meets it; its line runs over M's surface away from the face, sinking a
    little with every step (sag: hair hangs), and curls outward towards its point, which stands off the mane (the
    next tier's roots lie under it). The lock is a broad tongue - three strands run together, blended into one -
    with two lines incised along it; it is joined to the rest sharply (k), so every lock keeps its edge. mirror =
    (a point, the normal) of the animal's middle plane: the right side is the left one's mirror image.
    -> how many locks."""
    centre = np.asarray(centre, np.float64)
    fx = SD.unit(face)
    up0 = np.array((0.0, 0.0, 1.0))
    u = SD.unit(np.cross(up0, fx))
    v = np.cross(fx, u)
    mo, ml = np.asarray(mirror[0], np.float64), SD.unit(mirror[1])
    n_done = 0
    for (ang, wheres, length, r) in tiers:
        a = math.radians(ang)
        for c in wheres:
            cr = math.radians(c)
            d = fx * math.cos(a) + (v * math.cos(cr) + u * math.sin(cr)) * math.sin(a)
            q = M.ray(centre, d, 34.0, inside=True)
            if q is None:
                continue
            q = np.asarray(q, np.float64)
            mid = c in (0.0, 180.0)
            ln = length * (1.0 + 0.07 * math.sin(2.4 * n_done + seed))        # (no two quite alike)
            pts, nrm, tan = [], [], []
            t = -fx
            for i, (f, _, _, _) in enumerate(LOCK):                            # the lock's line, over the mane's surface
                n = M.normal(q)
                t = t - up0 * (sag if i else 0.0)
                t = t - n * float(np.dot(t, n))
                if np.linalg.norm(t) < 1e-3:
                    t = np.cross(n, u)
                t = SD.unit(t)
                pts.append(q)
                nrm.append(n)
                tan.append(t)
                if i + 1 < len(LOCK):
                    q2 = q + t * ((LOCK[i + 1][0] - f) * ln)
                    dist = float(M.sample(q2)[0])
                    q = q2 - M.normal(q2) * dist if abs(dist) < 5.0 else q2
            out = ml * (1.0 if float(np.dot(pts[0] - mo, ml)) >= 0 else -1.0)  # away from the middle plane
            side, base = [], []
            for i, (f, rr, sp, lf) in enumerate(LOCK):
                e = out - nrm[i] * float(np.dot(out, nrm[i]))
                side.append(np.cross(nrm[i], tan[i]))
                base.append(pts[i] + (e * (curl * ln * f * f) if not mid else 0.0))
            strands, lines = [], []
            for j in (-1, 0, 1):                                               # the tongue: three strands, to one point
                strands.append(([base[i] + nrm[i] * (lf * r) + side[i] * (j * 0.95 * r * sp) for i, (f, rr, sp, lf) in enumerate(LOCK)],
                                [r * rr * (1.0 if j == 0 else 0.92) for (f, rr, sp, lf) in LOCK]))
            for j in (-1, 1):                                                  # two lines incised along it, short of its point
                lines.append(([base[i] + nrm[i] * ((lf + 0.9 * rr) * r) + side[i] * (j * 0.50 * r * sp) for i, (f, rr, sp, lf) in enumerate(LOCK[:-1])],
                              [0.36 * r * min(1.0, rr + 0.25) for (f, rr, sp, lf) in LOCK[:-1]]))
            for flip in ((False,) if mid else (False, True)):
                def at(x):
                    return tuple(x - ml * (2.0 * float(np.dot(x - mo, ml)))) if flip else tuple(x)
                F.add(SD.Group([SD.Tube([at(x) for x in line], radii) for line, radii in strands], k=0.8 * r,
                               less=[SD.Tube([at(x) for x in line], radii) for line, radii in lines]), k=k)
            n_done += 1 if mid else 2
    return n_done


def statue(frame, s=1.0, voxel=0.3, gape=None, chipped=False):
    """The lion in `frame` (x = the way it looks, z up; the origin on its pedestal under the body's middle), s = its
    size (1: 40 px to the crown of its mane, 23 px from the rump to the forepaws' toes, 19 px across the haunches)."""
    L = LION
    gape = L["gape"] if gape is None else gape
    B = Kit(frame, s)                                        # the body
    H = B.sub(yaw=L["head_yaw"], pitch=L["head_pitch"], at=L["head_at"])      # the head
    HJ = H.sub(pitch=-gape, at=L["jaw_hinge"])               # its lower jaw
    lo, hi = _bounds([(B, (-14.5, 12.5, -12.5, 11.5, -0.5, 33.0)), (H, (-11.0, 18.0, -11.5, 11.5, -13.0, 11.5))], 1.5 * s)
    F = Field(lo, hi, voxel)

    # ---- the body: sat down on its haunches, the trunk upright, the chest out, the forelegs two straight columns
    F.add(B.E((-6.2, 0, 5.8), (6.6, 7.0, 6.4)))                                    # the hindquarters
    F.add(B.C((-5.0, 0, 8.5), (2.6, 0, 21.8), 6.0, 6.2), k=3.0)                    # the trunk
    F.add(B.E((-2.0, 0, 11.5), (5.6, 6.0, 7.6)), k=2.5)                            # the belly
    F.add(B.E((3.9, 0, 19.8), (4.9, 6.0, 6.8)), k=2.2)                             # the chest
    F.add(B.T([(-9.6, 0, 8.8), (-6.6, 0, 15.5), (-2.4, 0, 23.0)], [1.2, 1.9, 2.2]), k=1.8)       # the spine: a low ridge down the back
    F.add(B.E2((-3.2, 5.5, 5.4), (6.4, 3.2, 5.8)), k=0.7)                          # the thighs
    F.add(B.E2((-1.2, 6.9, 7.0), (3.8, 1.5, 3.5)), k=0.5)                          # ... their great muscle, a mass of its own
    F.add(B.E2((1.6, 6.2, 4.2), (2.9, 2.5, 3.6)), k=0.9)                           # the knees
    F.add(B.E2((-8.8, 5.6, 2.4), (2.3, 1.9, 2.3)), k=1.0)                          # the hocks
    F.add(B.C2((-7.6, 6.2, 1.85), (4.4, 6.8, 1.65), 1.9, 1.7), k=0.9)              # the hind feet along the ground
    F.add(B.E2((6.2, 6.9, 1.6), (2.9, 2.3, 1.7)), k=0.9)                           # the hind paws
    F.add(B.E2((3.0, 4.8, 21.4), (3.8, 2.9, 4.8)), k=1.2)                          # the shoulders
    F.add(B.E2((4.5, 5.7, 19.0), (2.3, 1.8, 3.1)), k=0.7)                          # ... their points
    F.add(B.T2([(3.6, 4.7, 20.2), (4.9, 4.45, 13.6), (5.25, 4.3, 7.4), (5.3, 4.2, 3.0)], [3.0, 2.5, 1.95, 2.1]), k=1.0)  # the forelegs: lean above the wrist
    F.add(B.E2((6.0, 4.9, 12.8), (1.6, 1.9, 3.7)), k=0.6)                          # the forearms' muscle
    F.add(B.E2((2.0, 4.9, 16.4), (2.4, 2.1, 2.6)), k=0.6)                          # their elbows
    F.add(B.E2((5.6, 4.3, 5.4), (2.35, 2.3, 2.2)), k=0.6)                          # ... and wrists
    for i in range(4):                                                             # the ribs: four low ridges round the flank
        t_ = 0.40 + 0.125 * i                                                      # (along the trunk's axis, (-5, 0, 8.5) to (2.6, 0, 21.8))
        rib = []
        for th in (28.0, 56.0, 84.0, 112.0):                                       # from the back round to the belly, slanting towards the tail
            ct, st, f_ = math.cos(math.radians(th)), math.sin(math.radians(th)), th / 112.0
            rib.append((-5.0 + 7.6 * t_ - 0.869 * 6.3 * ct - 0.497 * 1.3 * f_, 6.3 * st, 8.5 + 13.3 * t_ + 0.497 * 6.3 * ct - 0.869 * 1.3 * f_))
        F.add(B.T2(rib, [0.5, 0.78, 0.78, 0.45]), k=0.3)
    F.add(B.E2((7.0, 4.3, 1.85), (3.5, 2.9, 2.05)), k=1.0)                         # the forepaws
    for sg in (1, -1):                                                             # their toes, the hind paws' toes
        for i, dy in enumerate((-1.85, -0.62, 0.62, 1.85)):
            F.add(B.E((9.6 - 0.3 * abs(dy), sg * 4.3 + dy, 1.3), (1.4, 0.82, 1.15)), k=0.4)
        for i, dy in enumerate((-1.35, -0.45, 0.45, 1.35)):
            F.add(B.E((8.5 - 0.3 * abs(dy), sg * 6.9 + dy, 1.1), (1.15, 0.62, 0.95)), k=0.35)
    # the tail: laid round the right haunch, its tuft beside the right hind paw
    tail = [(-11.6, 0.0, 3.2), (-12.6, -3.6, 1.7), (-10.2, -8.2, 1.4), (-4.0, -9.7, 1.35), (2.4, -9.6, 1.4)]
    F.add(B.T(tail, [1.7, 1.4, 1.2, 1.1, 1.0]), k=0.9)
    F.add(B.E((5.2, -9.5, 1.9), (3.3, 1.8, 1.9)), k=0.6)
    for i, (dx, dy, dz) in enumerate(((3.0, 0.8, 0.5), (3.4, -0.4, 0.1), (2.8, 0.2, -0.6))):
        F.add(B.C((6.0, -9.5 + dy * 0.6, 1.9 + dz * 0.6), (6.0 + dx * 1.3, -9.5 + dy * 1.8, 1.6 + dz), 1.1, 0.2), k=0.35)

    # ---- the neck and the head
    F.add(B.C((2.0, 0, 23.0), L["head_at"], 5.4, 4.8), k=2.5)
    F.add(H.E((2.6, 0, 1.5), (6.0, 5.6, 5.4)), k=1.5)                              # the skull
    F.add(H.E((6.2, 0, 3.3), (3.7, 4.6, 2.7)), k=1.2)                              # the forehead
    F.add(H.C2((7.6, 1.0, 4.3), (6.5, 4.9, 3.5), 1.35, 1.2), k=0.5)                # the brow: heavy, drawn down to the nose
    F.add(H.C((7.0, 0, 3.0), (13.6, 0, 2.5), 2.3, 2.05), k=1.2)                    # the nose's bridge
    F.add(H.B((11.2, 0, 0.55), (3.7, 3.35, 2.55), 1.5), k=0.9)                     # the muzzle: square
    F.add(H.E((14.9, 0, 1.95), (1.3, 1.95, 1.3)), k=0.5)                           # the nose
    F.add(H.E2((12.5, 1.95, -0.85), (2.7, 2.15, 1.95)), k=0.6)                     # the lip's pads
    F.add(H.E2((5.7, 4.8, 0.2), (3.5, 2.3, 3.0)), k=0.9)                           # the cheeks
    F.add(HJ.B((5.4, 0, -1.7), (5.6, 3.15, 1.6), 1.2), k=0.8)                      # the lower jaw
    F.add(HJ.E((10.6, 0, -1.8), (2.2, 2.8, 2.05)), k=0.8)                          # the chin
    F.add(H.E2((1.0, 4.7, 5.5), (1.15, 2.1, 2.2)), k=0.6)                          # the ears

    # ---- the mane: its volume (behind the face, round the neck, down the chest, over the shoulders, down the back),
    # then the locks
    M = Field(lo, hi, voxel)
    M.add(H.E((0.2, 0, 0.2), (6.4, 9.2, 8.9)))
    M.add(B.E((1.6, 0, 25.0), (6.8, 8.5, 7.8)), k=2.5)
    M.add(B.E((5.2, 0, 19.0), (3.6, 5.0, 6.6)), k=2.5)
    M.add(B.E((-1.6, 0, 24.0), (4.6, 6.0, 5.6)), k=2.5)
    F.merge(M, k=1.6)
    rows = lambda spec: [(a_, wh, ln * s, r_ * s) for (a_, wh, ln, r_) in spec]
    middle = (B.P(0, 0, 0), B.V(0, 1, 0))
    n_locks = _mane(F, M, H.P(0.5, 0, 0.5), H.V(1, 0, 0), rows(MANE_HEAD), middle, k=0.10 * s, sag=0.16)
    n_locks += _mane(F, M, B.P(1.5, 0, 23.5), B.V(0.62, 0, 0.78), rows(MANE_BODY), middle, k=0.10 * s, sag=0.34, seed=31)

    # ---- the face's hollows: the mouth between the jaws, the eyes, the ears, the nostrils
    MO = H.sub(pitch=-gape * 0.5, at=L["jaw_hinge"])
    F.cut(MO.E((6.8, 0, -0.2), (6.0, 2.45, 1.9)), k=0.5)
    F.cut(H.E2((8.5, 2.95, 2.35), (1.35, 1.3, 0.95)), k=0.3)
    F.cut(H.E2((1.9, 4.7, 5.5), (0.9, 1.35, 1.45)), k=0.3)
    F.cut(H.E2((15.6, 0.9, 1.75), (0.6, 0.5, 0.42)), k=0.15)

    F.clip(SD.Plane((0, 0, -1), (0, 0, 0), B.f))             # it sits on its pedestal: flat underneath

    teeth = []
    for sg, tag in ((1, "l"), (-1, "r")):
        teeth.append(tooth(H, f"fang_u{tag}", [(12.7, 2.35 * sg, -1.5), (12.9, 2.45 * sg, -3.3), (12.4, 2.5 * sg, -5.3)], [0.85, 0.72, 0.1], "fang"))
        teeth.append(tooth(HJ, f"fang_l{tag}", [(9.6, 2.0 * sg, -0.7), (9.9, 2.1 * sg, 0.9), (9.5, 2.15 * sg, 2.7)], [0.78, 0.66, 0.1], "fang"))
        for i, y in enumerate((0.55, 1.5)):
            teeth.append(tooth(H, f"inc_u{tag}{i}", [(14.3 - 0.15 * i, y * sg, -1.7), (14.35 - 0.15 * i, y * sg, -2.9)], [0.42, 0.2]))
            teeth.append(tooth(HJ, f"inc_l{tag}{i}", [(11.4 - 0.15 * i, y * 0.9 * sg, -0.5), (11.45 - 0.15 * i, y * 0.9 * sg, 0.55)], [0.38, 0.18]))
        for i, dy in enumerate((-1.85, -0.62, 0.62, 1.85)):                        # the forepaws' claws
            x = 10.8 - 0.3 * abs(dy)
            teeth.append(tooth(B, f"claw_{tag}{i}", [(x - 0.5, sg * 4.3 + dy, 1.45), (x + 0.5, sg * 4.3 + dy, 1.0), (x + 1.05, sg * 4.3 + dy, 0.25)], [0.45, 0.36, 0.07], "claw"))
    if chipped:
        teeth = [t for t in teeth if t[0] != "fang_ur"]
    mouth = (H.P(10.5, 0, -2.2) + HJ.P(8.5, 0, 0.6)) / 2
    marks = dict(
        eye_l=H.P(8.75, 2.95, 2.35), eye_r=H.P(8.75, -2.95, 2.35),
        eye_axis_l=SD.unit(H.V(0.80, 0.42, 0.42)), eye_axis_r=SD.unit(H.V(0.80, -0.42, 0.42)),
        mouth=mouth, roar=SD.unit(H.V(1, 0, 0) + HJ.V(1, 0, 0)), forward=B.V(1, 0, 0), up=B.V(0, 0, 1), left=B.V(0, 1, 0),
        head=H.P(4.0, 0, 1.0), head_fwd=H.V(1, 0, 0), head_up=H.V(0, 0, 1), crown=H.P(2.0, 0, 7.5), locks=float(n_locks),
        collar=B.P(2.0, 0, 14.0), height=40.0 * s)
    return dict(fields=dict(gold=F), teeth=teeth, marks=marks, kits=dict(body=B, head=H, jaw=HJ))


# ------------------------------------------------------------------------------------------------

POINTS = ("eye_l", "eye_r", "mouth", "crown", "occiput", "chin", "snout", "hinge", "brow", "head", "collar")


def shift(sc, delta):
    """Moves a finished sculpt (its fields, teeth, marks and kits) by delta px - the generator seats it on what it
    lies on once it knows where its lowest point came out."""
    d = np.asarray(delta, np.float64)
    for F in sc["fields"].values():
        F.lo = F.lo + d
        F.ax = [F.ax[i] + d[i] for i in range(3)]
    sc["teeth"] = [(n, [np.asarray(p) + d for p in pts], r, role) for (n, pts, r, role) in sc["teeth"]]
    for k in POINTS:
        if k in sc["marks"]:
            sc["marks"][k] = np.asarray(sc["marks"][k]) + d
    for kit in sc["kits"].values():
        if isinstance(kit, Kit):
            kit.f.o = kit.f.o + d
    return sc
