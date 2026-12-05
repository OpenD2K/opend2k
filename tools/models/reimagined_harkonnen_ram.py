"""Reimagined Harkonnen Barracks - the ram - in east/north/up game pixels (the owner's own model; its hall is
harkonnen_ram_hall.py). Round 2 keeps the building as it was - the hall, the gate, the layout, the extractor (fan_0),
the lamps and their effect points, the red house panels, the proportions, and THE HEAD'S HEADING (YAW, CENTRE) - and
answers the review of the model in the game:

  * the HORNS are horn: one smooth tapering spiral (the same path and taper, 24 sides instead of 18, no steps), a
    keratin material (no metal, a slight sheen; dark at the root, paler to the tip) whose growth rings are DRAWN on
    the horn's own coordinates - uneven annuli that close up towards the tip, finer ripples between them, fibres
    along the horn - as relief in the normal map and as colour (worn pale crests, dark flanks, dust lying in the
    grooves), not as alternating bands;
  * the SKULL: the flat white plates are one sculpted bone mask - a frontal boss between the horns, the bone rising
    round each horn's root, orbits with a rim and a brow, a nasal ridge, cheek crests, a hollow in front of each eye -
    on a smoother cranium (40 sides, a ring every 1.5 px). The bone is weathered like the hall and then some: a dust
    film that warms and dulls it, sand lying on what faces up, grime in the recesses, streaks under the eyes, chipped
    and dirty edges, sutures, pores and a few cracks (colour and normal map);
  * EYES: cut stones, deep red with one amber facet and a ram's level pupil, in an iron bezel sunk in the orbit -
    the nodes eye_0 (left) / eye_1 (right): the engine's gem glint flashes on eye* nodes;
  * HORN LIGHTS (the owner's idea: "pulse like lamps from time to time"): each horn carries an ember vein inlaid
    along its outer keel and a lamp bead in a bronze ferrule on its tip - the nodes horn_light_0 / horn_light_1, with
    a material of their own (GLOW_horn: real emission, never baked). Their origin is the tip lamp;
  * the ram SNORTS: the nostrils are real bores in the muzzle (dark inside, a steel rim), with the effect points
    fx_snort_0 / fx_snort_1 just in front of them, turned so that their local +Z here = local +Y in the glb is the
    blow's direction;
  * the hall's new fittings (harkonnen_ram_hall.py): two fire braziers at the gate (fx_brazier_0 / fx_brazier_1), a
    searchlight on the service hall's ridge (the node searchlight_0, fx_beam_0 on its lens);
  * TRIANGLES: only what nobody sees went - bevels under 0.2 px, plate undersides, the cranium under the mask, the
    horn sockets buried in the head, 136-triangle rivets - and curves got MORE sides, not fewer (51,744 -> 40,404);
  * the ATLAS: the horns and the bone mask have layouts of their own (one island each instead of dozens of scraps)
    and a larger share - 12 texels per px at 2048 where the rest of the model has 3.5;
  * --damaged: HARKONNEN_BARRACKS_damaged.glb (+ lod1) beside the intact model, the same nodes, origins and effect
    points: burns and cracks (SCORCH), a chunk broken out of the left horn, the gate lamp broken, an armour plate
    torn off, rubble; two more effect points for sparks (fx_spark_0 the lamp's wires, fx_spark_1 the torn bay).

Nodes and effect points: NODES / ANCHOR_DOC below. A direction is always an effect point's local +Z here (= its local
+Y in the glb), as a spinner's axis is its node's.

    blender -b --factory-startup --python tools/models/reimagined_harkonnen_ram.py -- --out DIR [--work DIR]
        [--no-bake] [--bake-size 2048] [--lod 0.34] [--weathering 1.6] [--mottle 1.8] [--preview DIR] [--tris]
        [--damaged]
    --damaged = the damaged variant (a second run into the same DIR).
    review sheets: tools/models/wind_trap_check/shots_harkonnen_barracks.sh WORK OUT
    install: tools/models/wind_trap_check/install.sh DIR artpacks/models-reimagined HARKONNEN_BARRACKS
             (+ copy DIR/models/building/HARKONNEN_BARRACKS_damaged*.glb beside it)

Set fit=contain in the [HARKONNEN_BARRACKS] section of artpacks/models-reimagined/models.ini: the plan lies inside
the barracks' 2 x 3 cells, so the model stands where it is authored (check_plan stops the build otherwise).
Nothing is copied from the original art.
"""

import bisect
import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import building_common as BC
import harkonnen_kit  # installs the house palette on the building kit
import factory_v2_common as FC
import ordos_serpent as HS  # (house-neutral helpers: a smooth curve, a ring about any axis, a cut stone)
import reimagined_kit as RK
import harkonnen_ram_hall as HALL

KEY = "HARKONNEN_BARRACKS"
# --damaged: the DAMAGED variant (the game swaps it in below half health): the same model with the same nodes,
# origins and effect points, written beside the intact one as KEY_damaged.glb / KEY_damaged_lod1.glb (run_damaged).
DAMAGED = "--damaged" in sys.argv
if DAMAGED:
    sys.argv.remove("--damaged")
HALL.DAMAGED = DAMAGED
PLAIN = "--no-bake" in sys.argv or "--preview" in sys.argv     # no atlas: the materials carry their emission themselves

K = BC.K
V2, V3, PX = BC.V2, BC.V3, BC.PX
log = BC.log
TAU = math.tau
YAW = math.radians(39)
LATERAL = Vector((math.cos(YAW), math.sin(YAW), 0))
FORWARD = Vector((math.sin(YAW), -math.cos(YAW), 0))
UP = Vector((0, 0, 1))
CENTRE = Vector((-2, 15, 0))

NODES = dict(
    main="everything that does not move",
    glow="what glows by itself and is never baked: the gate lamp (GLOW_gate), the braziers' embers (GLOW_ember / GLOW_ember_dk)",
    fan_0="the extractor on the service hall (vertical axis)",
    eye_0="the ram's left eye: a cut stone with a level pupil (origin: the stone's middle; the engine's gem glint)",
    eye_1="the ram's right eye",
    horn_light_0="the left horn's lights - the ember vein along its keel and the lamp bead on its tip (material GLOW_horn; origin: the tip lamp)",
    horn_light_1="the right horn's lights",
    searchlight_0="the searchlight's head on the service hall's ridge (origin on the swivel axis = its local +Z, the glb's +Y; the lamp looks along its local +X)",
)
ANCHOR_DOC = dict(
    fx_light_0="the lamp over the gate (the damaged model: broken - the point is kept at size 0.05)",
    fx_light_1="the lamp over the service door at the back",
    fx_work_0="the signal lamp west of the gate (runs while the barracks trains)",
    fx_work_1="the signal lamp east of the gate",
    fx_vent_0="the extractor's outlet",
    fx_snort_0="in front of the left nostril: a puff of steam along the point's local +Z (the glb's +Y); size 1",
    fx_snort_1="in front of the right nostril",
    fx_brazier_0="the west brazier's mouth: flame and smoke; size 1",
    fx_brazier_1="the east brazier's mouth",
    fx_beam_0="on the searchlight's lens (a child of searchlight_0): the beam runs along the point's local +Z (the glb's +Y)",
    fx_spark_0="(the damaged model only) the broken gate lamp's wires",
    fx_spark_1="(the damaged model only) the cables in the torn bay of the troop hall",
)


def head_point(s, f, z):
    return CENTRE + s * LATERAL + f * FORWARD + z * UP


def signed_power(x, power):
    return math.copysign(abs(x) ** power, x)


def _g(x):
    return math.exp(-x * x)


def _ss(x, a, b):
    """0 at a, 1 at b, smooth between (a may be the larger one)."""
    t = min(1.0, max(0.0, (x - a) / (b - a)))
    return t * t * (3.0 - 2.0 * t)


def _hash01(n):
    return (math.sin(n * 12.9898 + 4.1) * 43758.5453) % 1.0


def refine(xs, step):
    """xs with points put between them so that no gap is wider than step."""
    out = []
    for a, b in zip(xs, xs[1:]):
        n = max(1, math.ceil((b - a) / step - 1e-6))
        out.extend(a + (b - a) * k / n for k in range(n))
    out.append(xs[-1])
    return out


def merged(xs, gap=0.2):
    out = []
    for x in sorted(xs):
        if not out or x - out[-1] > gap:
            out.append(x)
    return out


def face_out(o, inside):
    """An open shell's faces look away from the point `inside` (its first face decides for all)."""
    p = o.data.polygons[0]
    if Vector(p.normal).dot(Vector(p.center) - Vector(inside)) < 0.0:
        o.data.flip_normals()
    return o


def glow_part(o, material):
    o.data.materials.clear()
    o.data.materials.append(material)
    return o


# Sections run from the poll to the nose. The narrowing, drooping nasal bridge
# is carried on the cheeks; the underside rises away from the pedestrian gate.
SECTIONS = (
    (-13.0, 32.2, 3.2, 5.2),
    (-10.0, 33.6, 6.8, 8.0),
    (-6.0, 35.1, 8.8, 9.7),
    (-2.0, 36.0, 9.8, 10.1),
    (2.5, 36.0, 10.0, 9.8),
    (6.2, 35.6, 9.15, 9.15),
    (9.5, 34.3, 7.9, 8.2),
    (13.0, 32.8, 6.3, 7.5),
    (16.5, 31.0, 4.65, 6.55),
    (19.9, 29.4, 3.9, 5.05),
    (21.9, 29.1, 3.4, 3.7),
    (22.65, 29.25, 2.45, 2.5),
)
# (round 2: a smooth curve through the sections instead of straight runs between them - no crease at a section)
_SECTION = [HS.curve([(s[0], s[k]) for s in SECTIONS]) for k in (1, 2, 3)]


def section_at(f):
    return tuple(c(f) for c in _SECTION)


def skin(f, degrees, lift=0):
    h, width, depth = section_at(f)
    t = math.radians(degrees)
    return head_point(
        (width + lift) * signed_power(math.sin(t), 0.89),
        f,
        h + (depth + lift) * signed_power(math.cos(t), 0.86),
    )


# ------------------------------------------------------------------------------------------------
# The bone mask: where it lies on the head (f along it, an angle round it: 0 = the crown's middle line, 90 = the side)
# and how far it stands off the skin there.

MASK_F = (-4.6, 20.9)                    # from between the horns' roots to the muzzle
# its lower edge (deg from the middle line): narrow between the roots, down behind the orbit (1.5 px clear of its
# rim), round it, rising to the nose
_A = HS.curve([(-4.6, 17.0), (-2.5, 23.0), (-1.0, 27.0), (0.0, 31.0), (0.7, 50.0), (1.4, 76.0), (2.6, 93.0), (6.8, 100.0), (9.5, 99.0),
               (11.5, 93.0), (13.5, 85.0), (16.0, 77.0), (18.5, 68.0), (20.2, 57.0), (20.9, 50.0)])
# its front edge (f, by the angle): the nasal bones end in a blunt point over the muzzle, a notch either side of
# them shows the iron, the cheeks' bone comes forward again
_F1 = HS.curve([(0.0, 20.9), (8.0, 20.8), (13.0, 20.45), (18.0, 19.9), (23.0, 19.6), (28.0, 19.75), (34.0, 20.25), (44.0, 20.45), (60.0, 20.3), (110.0, 20.3)])
EYE = dict(f=6.8, a=72.0, r=(2.05, 1.75), h=1.55)     # the eyes: where on the head, the stone's half sizes (along the head, up), its height
_ROOT = {}


def _ka(f):
    """px per degree round the head at f."""
    _, w, d = section_at(f)
    return 0.5 * (w + d) * math.pi / 180.0


def edge_dist(f, a):
    """px from the mask's edge (about)."""
    return max(0.0, min((_A(f) - abs(a)) * _ka(f), f - MASK_F[0], _F1(abs(a)) - f))


def _eye_rho(f, a):
    """(px from the eye's middle in the orbit's own measure - it is a little longer along the head -, how much of
    that is towards the crown: 1 above the eye, -1 below it)."""
    dx, dy = (f - EYE["f"]) / 1.10, (EYE["a"] - abs(a)) * _ka(f)
    rho = math.hypot(dx, dy)
    return rho, dy / max(rho, 1e-6)


def _to_line(p, pts):
    """px from the point p to the polyline pts."""
    best = 1e9
    for q0, q1 in zip(pts, pts[1:]):
        t = min(1.0, max(0.0, (p - q0).dot(q1 - q0) / (q1 - q0).length_squared))
        best = min(best, (p - (q0 + (q1 - q0) * t)).length)
    return best


def mask_lift(f, a, socket=True):
    """How far the bone stands off the skin at (f, a): its sculpted forms. socket=False: without the orbit's cup
    (what a fitting on the mask stands on)."""
    side = 1 if a >= 0.0 else -1
    aa = abs(a)
    k = _ka(f)
    z = 0.55
    z += 0.38 * _g((f - 0.5) / 4.4) * _g(aa / 30.0)                               # the frontal boss between the horns
    # the nasal bones: a strip with a flattish top and defined flanks, 2.6 px to either side at the forehead, 1.4 at
    # the nose, lower towards its tip
    wn = 2.6 - 1.2 * _ss(f, 5.0, 19.0)
    z += 0.50 * _ss(f, 2.5, 6.5) * (1.0 - 0.40 * _ss(f, 16.0, 20.9)) / (1.0 + (aa * k / wn) ** 4)
    rho, crown = _eye_rho(f, a)
    z += (0.50 + 0.52 * _ss(crown, -0.4, 0.6)) * _g((rho - 3.55) / 1.0)           # the orbit's rim, a brow over it
    p = Vector((f, aa * k))
    # the brow's ridge runs on: back to the horn's root, forward and down beside the nasal bones
    z += 0.40 * _g(_to_line(p, [Vector((3.6, 49.0 * k)), Vector((8.6, 45.0 * k)), Vector((14.5, 31.0 * k))]) / 1.0) * _ss(rho, 2.6, 3.6)
    z += 0.34 * _g(_to_line(p, [Vector((10.6, 93.0 * k)), Vector((17.6, 68.0 * k))]) / 1.15)   # the cheek's crest, from under the eye forward
    z -= 0.30 * _g(math.hypot(f - 11.9, (aa - 63.0) * k) / 2.1)                   # a hollow in front of the eye
    if -3.5 < f < 9.5 and aa < 78.0:                                              # the bone swells up round the horn's root
        if not _ROOT:
            for sd in (-1, 1):
                _ROOT[sd] = [(horn_path(sd, 0.01 * i), horn_radius(0.01 * i)) for i in range(15)]
        p3 = skin(f, a, 0.55)
        z += 0.50 * _ss(min((p3 - c).length - r for c, r in _ROOT[side]), 1.9, 0.15)
    if socket:
        z += (-1.2 - z) * _ss(rho, 2.95, 2.25)                                    # the cup the eye sits in
    return z


def sheet(name, nu, nv, top, bottom, material):
    """An open shell: a grid of nu x nv quads through top(i, j) and a skirt from its border down to bottom(i, j)
    (what lies under a plate is never seen)."""
    bm = bmesh.new()
    g = [[bm.verts.new(top(i, j)) for j in range(nv + 1)] for i in range(nu + 1)]
    for i in range(nu):
        for j in range(nv):
            bm.faces.new((g[i][j], g[i][j + 1], g[i + 1][j + 1], g[i + 1][j]))
    border = [(i, 0) for i in range(nu + 1)] + [(nu, j) for j in range(1, nv + 1)] + [(i, nv) for i in range(nu - 1, -1, -1)] + [(0, j) for j in range(nv - 1, 0, -1)]
    low = [bm.verts.new(bottom(i, j)) for (i, j) in border]
    n = len(border)
    for k in range(n):
        (i0, j0), (i1, j1) = border[k], border[(k + 1) % n]
        bm.faces.new((g[i0][j0], g[i1][j1], low[(k + 1) % n], low[k]))
    o = V3.new_obj(name, bm, material)
    return face_out(o, Vector(bottom(0, 0)) * 2.0 - Vector(top(0, 0)))


def panel(name, rows, material, lift=0.26, on_mask=False):
    """A formed plate following the skull surface: rows = [(f, from, to deg)] are its outline's corners; between
    them it follows the skin (a row every 1.2 px, a stop every 7 deg), so it is curved, not faceted. on_mask: it
    stands `lift` on the bone mask instead of the skin."""
    fs = merged(refine([r[0] for r in rows], 1.2), 0.05)
    left, right = ([(r[0], r[k]) for r in rows] for k in (1, 2))

    def lin(pts, f):
        for (f0, v0), (f1, v1) in zip(pts, pts[1:]):
            if f <= f1:
                return v0 + (v1 - v0) * max(0.0, (f - f0) / (f1 - f0))
        return pts[-1][1]
    span = max(abs(r[2] - r[1]) for r in rows)
    nv = max(3, math.ceil(span / 7.0))

    def at(i, j, under):
        f = fs[i]
        a = lin(left, f) + (lin(right, f) - lin(left, f)) * j / nv
        base = mask_lift(f, a, False) if on_mask else 0.0
        return skin(f, a, base - 0.12 if under else base + lift)
    return sheet(name, len(fs) - 1, nv, lambda i, j: at(i, j, False), lambda i, j: at(i, j, True), material)


def curve_member(name, points, radii, material, sides=12):
    rings = []
    for i, p in enumerate(points):
        tangent = (points[min(i + 1, len(points) - 1)] - points[max(0, i - 1)]).normalized()
        across = tangent.cross(UP)
        if across.length < 0.02:
            across = tangent.cross(FORWARD)
        across.normalize()
        other = tangent.cross(across).normalized()
        rings.append(
            [
                p + radii[i] * (math.cos(k * TAU / sides) * across + math.sin(k * TAU / sides) * other)
                for k in range(sides)
            ]
        )
    return V3.loft(name, rings, material)


def stud(name, p, n, r=0.34, material="ram_shadow"):
    """A rivet head: a low six-sided dome (44 triangles; it was a 136-triangle ball)."""
    n, u, v = HS.frame(n)
    p = Vector(p)
    return V3.loft(name, [[p + n * h + (u * math.cos(TAU * i / 6) + v * math.sin(TAU * i / 6)) * (r * k) for i in range(6)]
                          for (k, h) in ((1.0, -0.1), (1.0, 0.08), (0.62, 0.26), (0.2, 0.32))], material)


def cranium(main):
    """The dark iron head under everything: a ring every 1.5 px, 40 sides. What lies under the bone mask (well
    inside its edge) is left out: nobody sees it, and the orbits' cups reach below it."""
    fs = refine([s[0] for s in SECTIONS], 1.5)
    n = 40
    bm = bmesh.new()
    rings = [[bm.verts.new(skin(f, 360.0 * j / n)) for j in range(n)] for f in fs]

    def covered(f, a):
        a = abs(a if a <= 180.0 else a - 360.0)
        if _eye_rho(f, a)[0] < 3.3:                          # (under an orbit: its cup reaches below the skin)
            return True
        if not MASK_F[0] + 1.2 < f < _F1(a) - 1.1:
            return False
        return a < min(_A(f - 0.6), _A(f), _A(f + 0.6)) - 1.1 / _ka(f)
    for i in range(len(fs) - 1):
        for j in range(n):
            a0, a1 = 360.0 * j / n, 360.0 * (j + 1) / n
            if all(covered(f, a) for f, a in ((fs[i], a0), (fs[i], a1), (fs[i + 1], a1), (fs[i + 1], a0))):
                continue
            k = (j + 1) % n
            bm.faces.new((rings[i][j], rings[i][k], rings[i + 1][k], rings[i + 1][j]))
    bm.faces.new(rings[0][::-1])
    bm.faces.new(rings[-1])
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    main.append(face_out(V3.new_obj("armoured_cranium", bm, "ram_iron"), head_point(0.0, -11.0, 33.0)))


def skull_mask(main):
    """The bone mask: one shell over the forehead, the orbits, the bridge and the cheeks, its forms in mask_lift. A
    grid in (f, angle), fine round the eyes (0.45 px) and where its edge turns down behind them, 1 px elsewhere;
    the grid lines that would cross the edge end ON it (no stair). Every vertex carries "skull_p" = (f, angle, px
    from the edge): the surface pass draws the sutures, the dirt and the chips along the edge with it. Its UVs are
    its own ("own_uv": the mask laid out flat, one island - uv_unwrap)."""
    fs = merged(refine([MASK_F[0], -0.4], 0.75) + refine([-0.4, 2.4], 0.32) + refine([2.4, 11.4], 0.46) + refine([11.4, 17.6], 0.78)
                + refine([17.6, MASK_F[1]], 0.5))
    half = merged(refine([0.0, 40.0], 3.35) + refine([40.0, 102.0], 2.85), 0.5)
    angs = [-a for a in half[:0:-1]] + half
    bm = bmesh.new()
    lay = bm.verts.layers.float_vector.new("skull_p")
    own = bm.loops.layers.float_vector.new("own_uv")
    cache, on_ring, flat = {}, {}, {}

    def vert(i, a):
        f = fs[i]
        lim = _A(f)
        ac = max(-lim, min(lim, a))
        if abs(ac) > lim - 0.6:                              # (no sliver along the edge)
            ac = math.copysign(lim, ac)
        ring = None
        if f > _F1(abs(ac)) - 0.12:                          # the front edge: the grid lines end on it
            f = _F1(abs(ac))
        elif edge_dist(f, ac) > 0.5:
            # the orbit's cup: the grid's vertices next to the top and the foot of its wall are put ON them (two
            # clean rings instead of a stair)
            rho, _ = _eye_rho(f, ac)
            ring = next((r for r in (2.95, 2.25) if 1e-6 < abs(rho - r) < 0.235), None)
            if ring:
                k = _ka(f)
                dx, dy = (f - EYE["f"]) * ring / rho, (EYE["a"] - abs(ac)) * k * ring / rho
                f, ac = EYE["f"] + dx, math.copysign(EYE["a"] - dy / k, ac)
        key = (round(f, 3), round(ac, 3))
        v = cache.get(key)
        if v is None:
            v = cache[key] = bm.verts.new(skin(f, ac, mask_lift(f, ac)))
            v[lay] = (f, ac, edge_dist(f, ac))
            flat[v] = Vector((f, ac * _ka(f)))               # the mask laid out flat (px): its own UVs
            if ring:
                on_ring[v] = (ring, ac > 0.0)
        return v
    for i in range(len(fs) - 1):
        for j in range(len(angs) - 1):
            q = []
            for v in (vert(i, angs[j]), vert(i, angs[j + 1]), vert(i + 1, angs[j + 1]), vert(i + 1, angs[j])):
                if v not in q:
                    q.append(v)
            if len(q) == 4:                                  # a quad with two opposite corners on a ring is cut along it
                for d in (0, 1):
                    a, b = on_ring.get(q[d]), on_ring.get(q[d + 2])
                    if a and a == b and not (on_ring.get(q[d + 1]) == a and on_ring.get(q[(d + 3) % 4]) == a):
                        bm.faces.new((q[d], q[d + 1], q[d + 2]))
                        bm.faces.new((q[d], q[d + 2], q[(d + 3) % 4]))
                        break
                else:
                    bm.faces.new(q)
            elif len(q) == 3:
                bm.faces.new(q)
    low = {}

    def under(v):                                            # the edge's skirt goes down into the cranium
        if v not in low:
            f, a, _ = v[lay]
            low[v] = bm.verts.new(skin(f, a, -0.4))
            low[v][lay] = (f, a, 0.0)
            flat[low[v]] = flat[v] + (flat[v] - Vector((8.0, 0.0))).normalized() * 0.95      # (the skirt: a rim round the layout)
        return low[v]
    for e in [e for e in bm.edges if len(e.link_faces) == 1]:
        a, b = e.verts
        bm.faces.new((a, b, under(b), under(a)))
    for face in bm.faces:
        for loop in face.loops:
            loop[own] = (flat[loop.vert].x, flat[loop.vert].y, 1.0)
    main.append(face_out(V3.new_obj("ram_skull", bm, "ram_bone"), head_point(0.0, 0.0, 34.0)))


def eyes(main, moving, side, index):
    """A cut stone in the orbit: seated a little under the skin's level in a dark iron bezel that fills the cup, its
    table level with the orbit's lower rim, under the brow. It looks sideways, a little forward and up (as the lens
    it replaces). The stone and its pupil - a ram's: a level bar - are the node eye_<index>."""
    f, a = EYE["f"], side * EYE["a"]
    seat = skin(f, a, -0.2)
    out = (skin(f, a, 1.0) - skin(f, a, 0.0)).normalized()
    axis = (out + 0.34 * FORWARD + 0.10 * UP).normalized()
    hint = (FORWARD - axis * FORWARD.dot(axis)).normalized()          # along the head: the stone is wider than high
    ru, rv = EYE["r"]
    main.append(HS.revolve(f"orbit_bezel_{index}", seat - axis * 1.0, axis,
                           [(ru + 0.06, 0.0), (ru + 0.55, 0.0), (ru + 0.55, 1.02), (ru + 0.30, 1.26), (ru + 0.06, 1.10)],
                           "ram_shadow", 20, squash=rv / ru, hint=hint))
    gem = HS.cut_gem(f"eye{index}", seat, axis, ru, rv, EYE["h"], EYE_MATS, hint=hint, tiers=((0.82, 0.55), (0.5, 1.0)), girdle=0.1)
    n, u, v = HS.frame(axis, hint)
    c = seat + n * EYE["h"]
    bar = [c + u * (x * 0.47 * ru) + v * (y * 0.19 * rv) for (x, y) in ((-1.0, -0.6), (-0.8, -1.0), (0.8, -1.0), (1.0, -0.6), (1.0, 0.6), (0.8, 1.0), (-0.8, 1.0), (-1.0, 0.6))]
    gem.append(V3.loft(f"eye{index}_pupil", [[p - n * 0.03 for p in bar], [p + n * 0.035 for p in bar]], "hk_pupil"))
    moving.append((gem, f"eye_{index}", tuple(seat + axis * 0.55), "fixed"))


def dorsal_crest(main):
    # The enamel spine keys into a continuous gunmetal socket along the poll.
    # A short exposed heel at the back makes the crest visible above the collar.
    sections = (
        (-18.2, 31.0, 1.38),
        (-15.5, 37.25, 3.24),
        (-12.1, 43.0, 4.1),
        (-8.6, 46.5, 4.54),
        (-5.35, 47.8, 3.7),
        (-2.05, 47.85, 2.45),
        (-0.35, 47.58, 0.58),
    )

    def ring(f, top, width, border, rise):
        half = width + border
        heel = -5.2 if border else -1.47
        return [
            head_point(half * k, f, top + rise + dz)
            for k, dz in (
                (-0.74, heel),
                (-1, -0.47),
                (-0.70, 0.07),
                (0, 0.53),
                (0.70, 0.07),
                (1, -0.47),
                (0.74, heel),
            )
        ]

    main.append(V3.loft("poll_crest_socket", [ring(*row, 0.60, 0) for row in sections], "ram_shadow", 0.14))
    for j in range(len(sections) - 1):
        a, b = sections[j : j + 2]
        rings = [ring(*(a[k] + (b[k] - a[k]) * t for k in range(3)), 0, 0.44) for t in (0.035, 0.965)]
        cap = V3.loft("enamel_crest_scale", rings, "ram_iron", 0.11)
        main.append(K.house(cap, 0.49 if j in (0, 5) else 0.57))


def muzzle(main, anchors):
    """The rounded iron nose, twice the rings it had, and the nostrils: two slanted bores drilled into it (dark
    inside), a steel rim round each. fx_snort_<K> stands just in front of each bore and looks along it."""
    rows = ((20.45, 29.24, 3.83, 4.35, 0.42), (21.55, 29.12, 3.70, 3.97, 0.52), (22.52, 29.02, 3.22, 3.39, 0.54), (23.28, 29.01, 2.44, 2.50, 0.40),
            (23.68, 29.07, 1.53, 1.54, 0.23), (23.84, 29.14, 0.48, 0.57, 0.10))
    cols = [HS.curve([(float(i), r[k]) for i, r in enumerate(rows)]) for k in range(5)]
    rings = []
    for q in refine([0.0, 2.0], 0.5) + refine([2.0, 5.0], 0.34)[1:]:
        f, z, w, h, slope = (c(q) for c in cols)
        rings.append([head_point(w * signed_power(math.sin(TAU * i / 32), 0.84), f + slope * math.cos(TAU * i / 32), z + h * math.cos(TAU * i / 32))
                      for i in range(32)])
    nose = V3.loft("muzzle_casting", rings, "ram_iron")
    nose.data.materials.append(V3.mat("ram_bore"))
    from mathutils.bvhtree import BVHTree
    probe = bmesh.new()
    probe.from_mesh(nose.data)
    tree = BVHTree.FromBMesh(probe)
    bores = []
    for index, side in enumerate((-1, 1)):
        n = (0.40 * side * LATERAL + 0.90 * FORWARD - 0.12 * UP).normalized()      # the blow's direction: the bore's axis
        mouth, out = tree.ray_cast(head_point(side * 2.15, 23.0, 29.23) + n * 5.0, -n)[:2]
        if mouth is None:
            raise SystemExit("muzzle: no skin where a nostril should be")
        _, u, v = HS.frame(n, UP)                              # (u up, v across)
        lean = math.radians(-24.0 * side)                      # the slits slant: their outer ends are the higher ones
        bores.append((index, n, mouth, u * math.sin(lean) + v * math.cos(lean), u * math.cos(lean) - v * math.sin(lean), (out + n * 0.5).normalized()))
    probe.free()
    for index, n, mouth, long_, short, out in bores:
        cutter = V3.loft("cutter", [[mouth + n * d + long_ * (0.88 * math.cos(TAU * i / 16)) + short * (0.56 * math.sin(TAU * i / 16)) for i in range(16)]
                                    for d in (1.4, -2.6)], "ram_bore")
        m = nose.modifiers.new("bore", "BOOLEAN")
        m.operation, m.object, m.solver = "DIFFERENCE", cutter, "EXACT"
        bpy.ops.object.select_all(action="DESELECT")
        nose.select_set(True)
        bpy.context.view_layer.objects.active = nose
        bpy.ops.object.modifier_apply(modifier=m.name)
        bpy.data.objects.remove(cutter)
        # (the rim lies on the skin - its axis between the skin's normal and the bore's - round the bore's mouth)
        main.append(HS.revolve(f"nostril_rim_{index}", mouth - out * 0.16, out, [(0.93, 0.0), (1.28, 0.0), (1.28, 0.36), (1.08, 0.56), (0.93, 0.38)],
                               "ram_alloy", 18, squash=0.60 / 0.93, hint=long_))
        anchors.append((f"fx_snort_{index}", tuple(mouth + n * 0.9), 1.0))
        HALL.AIM[f"fx_snort_{index}"] = tuple(n)
    bored = 0
    for p in nose.data.polygons:                               # the bores' walls and bottoms are dark inside
        for index, n, mouth, long_, short, out in bores:
            q = Vector(p.center) - mouth
            if -2.75 < q.dot(n) < -0.04 and (q.dot(long_) / 0.93) ** 2 + (q.dot(short) / 0.61) ** 2 < 1.0:
                p.material_index = 1
                bored += 1
    log(f"muzzle: the nostrils' bores have {bored} faces; they open at "
        + ", ".join(f"({b[2].x:.1f}, {b[2].y:.1f}, {b[2].z:.1f})" for b in bores))
    if bored < 12:
        raise SystemExit("muzzle: the nostrils were not drilled")
    main.append(nose)


def ram_face(main, moving, anchors):
    own = []
    cranium(own)
    skull_mask(own)
    dorsal_crest(own)
    for index, side in enumerate((-1, 1)):

        def plate(name, rows, mat, lift=0.34, on_mask=False):
            own.append(panel(name, [(f, side * a, side * b) for f, a, b in rows], mat, lift, on_mask))

        # (the temple plate now ends under the mask's edge behind the orbit; the white orbital and nasal plates,
        # the lens hood and the alloy plates down the bridge are the bone mask)
        plate("temple_plate", [(-9, 18, 47), (-6, 13, 65), (-2.2, 16, 66), (0.9, 30, 62), (2.3, 50, 58)], "ram_alloy")
        plate(
            "cheek_guard",
            [
                (-3.2, 88, 119),
                (-0.6, 86, 137),
                (3.1, 97, 145),
                (7.1, 106, 144),
                (11.4, 92, 138),
                (14.6, 88, 116),
            ],
            "ram_edge",
            0.40,
        )
        plate(
            "jaw_return",
            [(0.2, 146, 166), (4, 148, 169), (10.2, 145, 164), (15.4, 126, 151), (18.2, 126, 135)],
            "ram_iron",
        )
        # Narrow slits articulate the nasal breathing passage, following the downward run of the bridge: an iron
        # insert set in the bone (moved 8 deg up the cheek: it lies wholly on the mask).
        plate("nasal_grille_recess", [(12.4, 58, 63), (13.2, 53, 75), (16.35, 53, 71), (17.25, 58, 63)], "ram_shadow", 0.20, True)
        for k in range(3):
            f = 13.12 + k * 1.06
            plate("nasal_grille_blade", [(f, 54, 56), (f + 0.20, 53.5, 61), (f + 0.73, 64, 72), (f + 0.97, 70, 72)], "ram_edge", 0.42, True)
        # Short cast louvers open under the cheek guard. A shared dark well
        # makes their spacing visible deep in the shadow of the horn.
        plate("cheek_vent_well", [(-1.0, 100, 106), (0.5, 97, 124), (5.9, 103, 134), (8.2, 113, 127)], "ram_shadow", 0.69)
        for f, angle in ((0.15, 101), (2.24, 103), (4.32, 106)):
            plate(
                "cheek_vent_lip",
                [
                    (f, angle, angle + 3),
                    (f + 0.32, angle, angle + 10),
                    (f + 1.24, angle + 15, angle + 23),
                    (f + 1.74, angle + 22, angle + 24),
                ],
                "ram_edge",
                0.98,
            )
        eyes(own, moving, side, index)
        lip = [
            skin(f, side * a, 0.22)
            for f, a in ((7.0, 126), (10.1, 128), (13.7, 125), (17.2, 119), (20.0, 116), (21.7, 114))
        ]
        own.append(curve_member("lip_parting", lip, [0.10, 0.19, 0.25, 0.30, 0.23, 0.09], "ram_shadow", 9))
        # iron rivets: three hold the bone along the bridge, the others the plates
        for f, angle in ((-6.7, 48), (-1.7, 51), (9.5, 35), (13.3, 36), (17.2, 33), (15.9, 100)):
            on = MASK_F[0] < f < MASK_F[1] and angle < _A(f)
            base = mask_lift(f, side * angle, False) if on else 0.36
            own.append(stud("flush_stud", skin(f, side * angle, base), skin(f, side * angle, 1.0) - skin(f, side * angle, 0.0)))
    muzzle(own, anchors)
    # The poll slopes down into the rear wall, under layered neck plates.
    rows = ((-18, 23.8, 4.0, 2.4), (-16, 25.9, 6.6, 4.0), (-13.4, 29.45, 7.4, 5.7), (-10.9, 32.2, 8.05, 6.85), (-8, 34.4, 8.25, 8.0), (-5.1, 35.6, 7.6, 7.9))
    cols = [HS.curve([(r[0], r[k]) for r in rows]) for k in (1, 2, 3)]
    nape = []
    for f in refine([r[0] for r in rows], 1.4):
        z, w, h = (c(f) for c in cols)
        nape.append([head_point(w * math.sin(TAU * i / 28), f, z + h * math.cos(TAU * i / 28)) for i in range(28)])
    own.append(V3.loft("nuchal_armour", nape, "ram_iron"))
    for side in (-1, 1):
        for j in range(3):
            lateral = side * (1.15 + 1.9 * j)
            ribs = [
                head_point(lateral * k, f, z - j * drop)
                for k, f, z, drop in (
                    (0.8, -17.3, 27.0, 0.48),
                    (1, -14.5, 33.2, 0.65),
                    (1.1, -11.2, 39.4, 0.85),
                    (0.83, -8.5, 42.4, 0.95),
                )
            ]
            own.append(
                curve_member(
                    "nuchal_rib", ribs, [0.22, 0.47, 0.54, 0.2], "ram_edge" if j == 2 else "ram_iron", 10
                )
            )
    for j in range(4):
        f = -11.8 + j * 1.98
        own.append(panel("poll_lamella", [(f, -37, 37), (f + 0.75, -48, 48), (f + 1.6, -40, 40)], "ram_iron" if j % 2 else "ram_edge", 0.82))
    # The chin reads as a separate casting even at the rear quarter.
    chin = [
        head_point(0, f, z)
        for f, z in ((4.8, 27.7), (9, 26.8), (13.5, 25.9), (17.4, 25.7), (20.4, 26.3), (21.4, 27.0))
    ]
    own.append(curve_member("lower_mandible", chin, [1.55, 2.35, 2.10, 1.77, 1.18, 0.32], "ram_shadow", 16))
    log(f"ram mask: slim() left out {HALL.slim(own)} triangles")
    main.extend(own)


# ------------------------------------------------------------------------------------------------
# The horns

# segs: sides round the horn; d0, kappa: the growth rings' spacing at the root (px) and how much of it is gone at
# the tip; end: where the horn ends in its ferrule; step: a ring of vertices every .. px (root, tip); vein: the
# ember vein's run; the damaged model: a chunk is broken out of horn `chip_side` over chip_t (deep: of the radius)
HORN = dict(segs=24, d0=8.0, kappa=0.80, end=0.972, step=(1.35, 0.62), vein=(0.20, 0.905), chip_side=-1, chip_t=(0.188, 0.275), chip=0.56)


def horn_path(side, t):
    # Conical helix: the root sweeps over the poll, widens into the cheek
    # plane and hooks inward. The upper return leans inwards to clear the eye.
    theta = math.radians(49 + 402 * t)
    radius = 13.65 - 9.5 * t + 1.55 * math.sin(math.pi * t)
    h = radius * math.sin(theta)
    root_blend = max(0, 1 - t / 0.19) ** 2
    lateral = 9.3 + 12.3 * (1 - (1 - t) ** 2.1) - 0.46 * h
    lateral -= 1.4 * root_blend
    return head_point(side * lateral, -4.7 + radius * math.cos(theta), 34.3 + 0.90 * h - 3.5 * root_blend)


def horn_radius(t):
    return 0.19 + 5.38 * (1 - t) ** 0.83


def horn_axis(side, t, step=0.0002):
    return (horn_path(side, min(1, t + step)) - horn_path(side, max(0, t - step))).normalized()


def horn_frame(side, t):
    axis = horn_axis(side, t)
    outward = side * LATERAL + 0.46 * UP
    across = (outward - axis * outward.dot(axis)).normalized()
    return across, axis.cross(across).normalized()


def horn_radial(t):
    """Away from the spiral's middle: where the horn's keel (its back) looks."""
    theta = math.radians(49 + 402 * t)
    return FORWARD * math.cos(theta) + UP * math.sin(theta)


def horn_surface(side, t, a):
    """The point of the horn's skin at angle a round it (a flattened, rounded triangle), and the way it looks."""
    c, r = horn_path(side, t), horn_radius(t)
    across, other = horn_frame(side, t)
    return (c + (across * (0.78 * math.cos(a)) + other * math.sin(a)) * (r * (1.0 + 0.105 * math.cos(3.0 * a + 0.3))),
            across * math.cos(a) + other * math.sin(a))


def horn_psi(u, length, side):
    """The growth rings: how many of them lie between the root and u px along the horn (a ring at every whole
    number). Their spacing is d0 at the root and closes up to (1 - kappa) d0 at the tip; two slow waves make it
    uneven (0.7 to 1.7 times that), differently on either horn."""
    d0, kappa = HORN["d0"], HORN["kappa"]
    p = -(length / (kappa * d0)) * math.log(1.0 - kappa * min(u, length) / length)
    return p + 0.20 * math.sin(0.9 * p + 1.3 + 0.7 * side) + 0.10 * math.sin(2.3 * p + 0.4 - 0.5 * side)


def great_horn(main, moving, side, index):
    """One horn: a smooth tube along horn_path (a ring every 1.35 px at the root, 0.6 px at the tip; 24 sides) that
    ends in a bronze ferrule. Its vertices carry the horn's own coordinates - "horn_p" = (px along it, cos, sin of
    the angle round it), "horn_k" = (t, the growth rings' count, how much the point looks to the worn outer side) -
    for the surface pass, which draws the growth rings (keratin()) - and its own UVs ("own_uv": slit along its inner
    side and laid out flat, one island: the rings run straight across the texture). Its lights are the node
    horn_light_<index>."""
    import heavy_factory_kit as HF
    n = 1600
    pts = [horn_path(side, i / n) for i in range(n + 1)]
    s = [0.0]
    for a, b in zip(pts, pts[1:]):
        s.append(s[-1] + (b - a).length)
    length = s[-1]

    def t_at(u):
        i = min(n, max(1, bisect.bisect_left(s, u)))
        return (i - 1 + (u - s[i - 1]) / max(1e-9, s[i] - s[i - 1])) / n

    def u_at(t):
        return s[int(round(t * n))]
    end = u_at(HORN["end"])
    us = [0.0]
    while True:
        step = HORN["step"][0] + (HORN["step"][1] - HORN["step"][0]) * us[-1] / end
        if us[-1] + 1.5 * step >= end:
            break
        us.append(us[-1] + step)
    us.append(end)
    chipped = DAMAGED and side == HORN["chip_side"]
    if chipped:                                              # the break needs rings of its own
        u0, u1 = (u_at(t) for t in HORN["chip_t"])
        us = sorted([u for u in us if not u0 - 0.3 < u < u1 + 0.3] + refine([u0, u1], 0.34))
    segs = HORN["segs"]
    bm = bmesh.new()
    lp, lk = bm.verts.layers.float_vector.new("horn_p"), bm.verts.layers.float_vector.new("horn_k")
    own = bm.loops.layers.float_vector.new("own_uv")
    rings, bitten, girth = [], set(), []
    for i, u in enumerate(us):
        t = t_at(u)
        c = horn_path(side, t)
        radial = horn_radial(t)
        crest = (radial + side * 0.56 * LATERAL).normalized()
        psi = horn_psi(u, length, side)
        ring = []
        for j in range(segs):
            a = TAU * j / segs
            p, looks = horn_surface(side, t, a)
            bite = 0.0
            if chipped and HORN["chip_t"][0] < t < HORN["chip_t"][1]:
                w = math.sin(math.pi * (t - HORN["chip_t"][0]) / (HORN["chip_t"][1] - HORN["chip_t"][0])) ** 0.6
                bite = HORN["chip"] * w * _ss(radial.dot(looks), 0.15, 0.75) * (0.72 + 0.56 * _hash01(i * 31 + j * 7))
            v = bm.verts.new(c + (p - c) * (1.0 - bite))
            v[lp] = (u, math.cos(a), math.sin(a))
            v[lk] = (t, psi, crest.dot(looks))
            if bite > 0.08:
                bitten.add(v)
            ring.append(v)
        rings.append(ring)
        girth.append(TAU * horn_radius(t) * 0.89)
    for i, (a, b) in enumerate(zip(rings, rings[1:])):
        for j in range(segs):
            k = (j + 1) % segs
            face = bm.faces.new((a[j], a[k], b[k], b[j]))
            if all(v in bitten for v in face.verts):
                face.material_index = 1                      # the broken face: the horn's pale, fibrous inside
            # its own UVs: the horn slit along its inner side (where it looks at the head) and laid out flat
            m = (j - segs // 2) % segs
            for loop, (ii, mm) in zip(face.loops, ((i, m), (i, m + 1), (i + 1, m + 1), (i + 1, m))):
                loop[own] = (us[ii], (mm / segs - 0.5) * girth[ii], 1.0)
    horn = V3.new_obj("ram_horn", bm, "ram_horn")
    horn.data.materials.append(V3.mat("ram_horn_core"))
    main.append(face_out(horn, horn_path(side, 0.0)))
    # the tip: a bronze ferrule with a bead round its foot; the horn ends inside it
    cap = []
    for t, k in ((0.908, 1.02), (0.914, 1.30), (0.926, 1.30), (0.932, 1.13), (0.955, 1.15), (0.972, 1.30), (0.978, 1.10)):
        across, other = horn_frame(side, t)
        r = horn_radius(t) * 1.105 * k + 0.10
        cap.append([horn_path(side, t) + (across * math.cos(TAU * j / 14) + other * math.sin(TAU * j / 14)) * r for j in range(14)])
    main.append(V3.loft(f"horn_ferrule_{index}", cap, "horn_dark"))
    # ---- the lights (never baked: the material glows by itself): the lamp bead in the ferrule ...
    # (the damaged model's smoulder at half - not lower: the engine takes a material for a light only while its
    # emission is above 0.05)
    k = 0.55 if DAMAGED else 1.0
    ember = HF.glow_material("GLOW_horn", (0.56 * k, 0.125 * k, 0.03 * k), 1.0)
    tip, d = horn_path(side, 0.978), horn_axis(side, 0.978)
    across, other = horn_frame(side, 0.978)
    bead = V3.loft(f"horn_lamp_{index}", [[tip + d * h + (across * math.cos(TAU * j / 8) + other * math.sin(TAU * j / 8)) * r for j in range(8)]
                                          for (h, r) in ((-0.12, 0.40), (0.30, 0.62), (0.85, 0.56), (1.35, 0.33), (1.75, 0.05))], "lamp")
    lights = [glow_part(bead, ember)]
    # ... and the ember vein inlaid along the keel (the horn's back): a low bead of light, pointed at its start
    t0, t1 = HORN["vein"]
    if chipped:                                              # (cut where the horn broke)
        t0 = HORN["chip_t"][1] + 0.012
    u0, u1 = u_at(t0), u_at(t1)
    m = max(8, int((u1 - u0) / 1.1))
    bm = bmesh.new()
    course = []
    for q in range(m + 1):
        t = t_at(u0 + (u1 - u0) * q / m)
        across, other = horn_frame(side, t)
        radial = horn_radial(t)
        a = math.atan2(radial.dot(other), radial.dot(across) / 0.78)
        p, looks = horn_surface(side, t, a)
        e = (horn_surface(side, t, a + 0.02)[0] - horn_surface(side, t, a - 0.02)[0]).normalized()
        nrm = e.cross(horn_axis(side, t)).normalized()
        if nrm.dot(looks) < 0.0:
            nrm = -nrm
        w = 0.21 * min(1.0, 0.2 + q / 3.0) * (1.0 - 0.3 * q / m)
        course.append([bm.verts.new(x) for x in (p - e * w - nrm * 0.10, p - e * w + nrm * 0.08, p + e * w + nrm * 0.08, p + e * w - nrm * 0.10)])
    for a, b in zip(course, course[1:]):
        for j in range(3):
            bm.faces.new((a[j], a[j + 1], b[j + 1], b[j]))
    bm.faces.new(course[0])
    bm.faces.new(course[-1][::-1])
    vein = V3.new_obj(f"horn_vein_{index}", bm, "lamp")
    top = vein.data.polygons[1]                              # (the first span's upper face looks away from the horn)
    if Vector(top.normal).dot(Vector(top.center) - horn_path(side, t0)) < 0.0:
        vein.data.flip_normals()
    lights.append(glow_part(vein, ember))
    moving.append((lights, f"horn_light_{index}", tuple(tip + d * 0.7), "fixed"))
    log(f"horn {index}: {length:.1f} px long, {len(us)} rings x {segs}, {horn_psi(length, length, side):.1f} growth rings; its tip lamp at "
        f"({(tip + d * 0.7).x:.1f}, {(tip + d * 0.7).y:.1f}, {(tip + d * 0.7).z:.1f})")


def mantle(main, moving, anchors):
    # Curved neck armour bears into the hall. Deep-chested at the front,
    # narrower at its seat and open all the way back to the troop passage.
    rings = []
    for z, half_s, half_f, f0 in (
        (22.8, 8.2, 6.8, -1.3),
        (23.4, 9.25, 7.0, -1.4),
        (26.5, 9.6, 8.8, -2.5),
        (29.5, 10, 9.2, -3.6),
        (32.4, 8.8, 8.4, -3.2),
        (34.5, 6.2, 6.7, -3.3),
    ):
        rings.append(
            [
                head_point(half_s * math.sin(TAU * i / 40), f0 + half_f * math.cos(TAU * i / 40), z)
                for i in range(40)
            ]
        )
    main.append(V3.loft("neck_cuirass", rings, "ram_shadow"))
    for index, side in enumerate((-1, 1)):
        for i in range(5):
            f = -10.7 + 2.55 * i
            ridge = [
                head_point(side * s, f + df, z)
                for s, df, z in ((7.7, -1, 24.3), (9.0, -0.55, 26.7), (9.4, 0.15, 29.1), (8.5, 0.9, 32.0))
            ]
            main.append(curve_member("collar_flute", ridge, [0.50, 0.95, 1.03, 0.44], "ram_iron"))
        great_horn(main, moving, side, index)


# ------------------------------------------------------------------------------------------------
# The plan: where the game puts the model, the soldiers' way


def check_plan(main, moving, anchors):
    """The barracks' cells are 2 x 3 (64 x 96 px) about the origin: the two northern rows solid, the southern one
    walkable. fit=contain leaves a model alone whose plan lies inside them (models.cpp fitToFootprint): this one must.
    A trained soldier appears at (7, 2) and walks straight south: nothing may stand in his way."""
    pts = [(v.co.x, v.co.y, v.co.z, o.name) for o in main for v in o.data.vertices]
    for mv in moving:
        parts, name, origin, axis = mv[:4]
        yaw = math.radians((mv[4] if len(mv) > 4 else {}).get("yaw", 0.0))
        c, sn = math.cos(yaw), math.sin(yaw)
        for o in parts:
            for v in o.data.vertices:
                if axis == "fixed":
                    pts.append((v.co.x, v.co.y, v.co.z, name))
                else:
                    pts.append((origin[0] + v.co.x * c - v.co.y * sn, origin[1] + v.co.x * sn + v.co.y * c, origin[2] + v.co.z, name))
    x0, x1 = min(pts, key=lambda p: p[0]), max(pts, key=lambda p: p[0])
    y0, y1 = min(pts, key=lambda p: p[1]), max(pts, key=lambda p: p[1])
    top = max(pts, key=lambda p: p[2])
    gate = [abs(p[0] - HALL.GATE["x"]) for p in pts if -16.0 < p[1] < HALL.GATE["front"] - 1.0 and 0.3 < p[2] < 22.5] or [99.0]
    log(f"plan x {x0[0]:.2f} ({x0[3]}) .. {x1[0]:.2f} ({x1[3]}), y {y0[1]:.2f} ({y0[3]}) .. {y1[1]:.2f} ({y1[3]}), top {top[2]:.2f} ({top[3]}): "
        f"inside the 64 x 96 px of cells, fit=contain leaves it where it is; in front of the gate the way is clear {min(gate):.2f} px "
        f"either side of the soldiers' line (x = {HALL.GATE['x']:g})")
    bad = []
    if min(gate) < 6.8:
        bad.append(f"something stands {min(gate):.2f} px from the soldiers' line in front of the gate (6.8 px are kept clear)")
    if x0[0] < -32.5 or x1[0] > 32.5 or y0[1] < -48.5 or y1[1] > 48.5:
        bad.append("the plan reaches past its cells (fit=contain would move or shrink the model)")
    walk = [p for p in pts if p[1] < -16.0 and p[2] > 0.45]
    if walk:
        bad.append(f"{len(walk)} vertices stand on the walkable row, e.g. {walk[0]}")
    way = [p for p in pts if 4.0 < p[0] < 10.0 and -30.0 < p[1] < 2.0 and 0.3 < p[2] < 22.5]
    if way:
        bad.append(f"{len(way)} vertices in the soldiers' way, e.g. {way[:3]}")
    if bad:
        raise SystemExit("check_plan: " + "; ".join(bad))


# ------------------------------------------------------------------------------------------------
# The surface pass: this building's own layers over building_common's (SURFACE_EXTRA), and relief for the normal map

HEIGHT = {}                              # material -> the socket of its drawn relief (px): the normal map takes it (aux_sockets)
H_DARK, H_PALE = (0.185, 0.118, 0.078), (0.720, 0.585, 0.380)      # the horn at its root, towards its tip
H_FLANK, H_WORN, H_DUST = (0.150, 0.098, 0.066), (0.740, 0.625, 0.440), (0.690, 0.585, 0.420)   # a groove's flanks, a worn crest, dust
B_VEIL, B_SAND = (0.660, 0.570, 0.430), (0.700, 0.600, 0.440)      # the bone: the dust film, sand lying on it
B_GRIME, B_SUTURE, B_CHIP = (0.250, 0.195, 0.140), (0.270, 0.210, 0.150), (0.300, 0.250, 0.200)
BURNT, SOOT_RGB = (0.135, 0.090, 0.055), (0.035, 0.032, 0.030)      # the damaged model: burnt round a fire's heart, soot
ASH = (0.470, 0.405, 0.335)                                          # ... and what a burn's rim is on dark iron: pale ash, heat-dulled
# where it burnt (x, y, z, radius px): the torn bay, the gate's lamp, the service hall's front, the ram's left cheek
# and the broken horn over it, the troop hall's roof at the back, the service hall's roof
SCORCH = ((-21.5, -8.5, 8.0, 8.0), (7.6, -6.6, 24.0, 4.2), (18.0, -4.5, 9.0, 6.0), (-9.5, 7.5, 33.0, 6.0), (-19.0, 12.5, 43.0, 4.6),
          (-13.0, 28.0, 18.0, 7.0), (23.0, 15.0, 16.0, 5.5))
SOOT_UP = ((-21.5, -8.5, 8.0), (18.0, -4.5, 9.0))                    # soot rises up the walls over these two


def _attr(T, name):
    a = T.nodes.new("ShaderNodeAttribute")
    a.attribute_name = name
    s = T.nodes.new("ShaderNodeSeparateXYZ")
    T.links.new(a.outputs["Vector"], s.inputs[0])
    return a.outputs["Vector"], s.outputs["X"], s.outputs["Y"], s.outputs["Z"]


def keratin(T, ctx, cur, rough_s, metal_s, W):
    """The horn: its growth rings, drawn on the horn's own coordinates (great_horn: "horn_p", "horn_k"). x = the
    rings' count + a slow wobble (they are not perfect hoops); at every whole x a narrow groove (an annulus), the
    segment between two bulging a little; 4.3 finer ripples per segment, stronger on the outer face, and 11.7 very
    fine ones; fibres along the horn. Height (px) for the normal map; colour: dark at the root, paler to the tip, a
    groove's flanks dark, the crests on the outer face worn pale and smooth, dust lying in the grooves."""
    opf, remap, mix, mixf, mul = T.opf, T.remap, T.mix, T.mixf, T.mul
    pv, u, ca, sa = _attr(T, "horn_p")
    _, t, psi, facing = _attr(T, "horn_k")

    def hnoise(scale, detail, k, off):
        n = T.nodes.new("ShaderNodeTexNoise")
        n.inputs["Scale"].default_value = scale
        n.inputs["Detail"].default_value = detail
        n.inputs["Roughness"].default_value = 0.55
        mp = T.nodes.new("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = k
        mp.inputs["Location"].default_value = (off, off * 0.7, off * 1.3)
        T.links.new(pv, mp.inputs["Vector"])
        T.links.new(mp.outputs[0], n.inputs["Vector"])
        return n.outputs["Fac"]

    def sine(x):
        return opf("SINE", opf("MULTIPLY", x, TAU))
    x = opf("ADD", psi, opf("MULTIPLY", opf("SUBTRACT", hnoise(0.33, 2.0, (1.0, 3.0, 3.0), 3.0), 0.5), 0.55))
    d = opf("PINGPONG", x, 0.5)                              # 0 on an annulus, 0.5 midway between two
    # (a groove is 0.085 of its segment wide at the root, 0.185 at the tip, where the segments are short: it stays
    # two texels wide)
    g1 = opf("MAXIMUM", opf("SUBTRACT", 1.0, opf("DIVIDE", d, remap(t, 0.0, 1.0, 0.085, 0.185))), 0.0)
    groove = mul(g1, g1)
    seg = remap(d, 0.0, 0.5, 0.0, 1.0)
    bulge = mul(seg, opf("SUBTRACT", 2.0, seg))
    r2 = sine(opf("ADD", opf("MULTIPLY", x, 4.3), opf("MULTIPLY", hnoise(0.5, 2.0, (1.0, 3.0, 3.0), 9.0), 1.2)))
    r3 = sine(opf("ADD", opf("MULTIPLY", x, 8.3), opf("MULTIPLY", hnoise(0.9, 2.0, (1.0, 3.0, 3.0), 13.0), 1.5)))
    fib = hnoise(1.0, 2.0, (0.05, 14.0, 14.0), 5.0)
    taper = remap(t, 0.0, 1.0, 1.0, 0.45)
    front = remap(facing, -0.6, 0.6, 0.45, 1.0)
    # the ripples die out towards the tip (a horn's tip is worn smooth - and they would be finer than the texture)
    fine2, fine3 = mul(front, remap(t, 0.52, 0.93, 1.0, 0.0)), mul(front, remap(t, 0.30, 0.72, 1.0, 0.0))
    h = opf("ADD", opf("MULTIPLY", groove, -0.20), opf("MULTIPLY", bulge, 0.05))
    h = opf("ADD", h, opf("ADD", opf("MULTIPLY", opf("MULTIPLY", r2, fine2), 0.048), opf("MULTIPLY", opf("MULTIPLY", r3, fine3), 0.014)))
    h = opf("ADD", opf("MULTIPLY", h, taper), opf("MULTIPLY", opf("SUBTRACT", fib, 0.5), 0.024))
    HEIGHT["ram_horn"] = h
    k = min(1.0, W / 1.6)
    cur = mix(remap(t, 0.02, 0.21, 0.74, 0.0), cur, T.rgb(H_DARK))
    cur = mix(remap(t, 0.55, 0.97, 0.0, 0.50), cur, T.rgb(H_PALE))
    cur = mix(1.0, cur, remap(fib, 0.3, 0.7, 0.87, 1.13), "MULTIPLY")
    flank = remap(d, 0.20, 0.03, 0.0, 1.0)
    cur = mix(mul(flank, 0.60), cur, T.rgb(H_FLANK))
    rough_s = mixf(mul(flank, 0.7), rough_s, 0.78)
    crest = mul(mul(remap(r2, 0.2, 1.0, 0.0, 1.0), fine2), remap(d, 0.08, 0.22, 0.0, 1.0))
    cur = mix(mul(crest, 0.32), cur, T.rgb(H_WORN))
    rough_s = mixf(mul(crest, 0.65), rough_s, 0.27)
    up = remap(ctx["nrm"].outputs["Z"], -0.2, 0.7, 0.25, 1.0)
    patch = remap(hnoise(0.25, 2.0, (1.0, 3.0, 3.0), 21.0), 0.30, 0.65, 0.35, 1.0)
    dust = opf("MAXIMUM", mul(mul(groove, patch), 0.66), mul(mul(remap(r2, -0.35, -1.0, 0.0, 1.0), mul(fine2, patch)), 0.36))
    dust = mul(mul(dust, up), k)
    cur = mix(dust, cur, T.rgb(H_DUST))
    rough_s = mixf(dust, rough_s, 0.92)
    return cur, rough_s, metal_s


def bone(T, ctx, cur, rough_s, metal_s, W):
    """The skull's bone, over the shared layers: sutures (down the middle, across between the eyes, either side of
    the nasal bones: zig-zag lines), pores, a few cracks - colour and height for the normal map -, a dust film that
    warms and dulls the white, sand lying on what faces up, grime in the recesses, streaks under the eyes, a dirty
    band and chips along the mask's edge. "skull_p" = (f, angle, px from the edge): skull_mask."""
    opf, remap, mix, mixf, mul, noise = T.opf, T.remap, T.mix, T.mixf, T.mul, T.noise
    _, f, a, de = _attr(T, "skull_p")
    aa = opf("ABSOLUTE", a)
    k = min(1.0, W / 1.6)

    def zig(x, period, amp):                                 # a triangle wave about 0
        return opf("MULTIPLY", opf("SUBTRACT", opf("PINGPONG", opf("DIVIDE", x, period / 2.0), 1.0), 0.5), 2.0 * amp)

    def line(dist, w):
        return remap(dist, w, w * 0.35, 0.0, 1.0)
    on = mul(remap(f, -4.2, -3.2, 0.0, 1.0), remap(f, 20.6, 19.6, 0.0, 1.0))
    wander = opf("MULTIPLY", opf("SUBTRACT", noise(9.0, 2.0, offset=55.0), 0.5), 2.4)       # (no two teeth alike)
    fw = opf("ADD", f, wander)
    s1 = mul(line(opf("ABSOLUTE", opf("ADD", a, zig(fw, 1.5, 1.4))), 1.5), on)
    s2 = mul(line(opf("ABSOLUTE", opf("SUBTRACT", opf("SUBTRACT", f, 4.3), zig(a, 5.0, 0.45))), 0.22), remap(aa, 27.0, 24.0, 0.0, 1.0))
    edge3 = opf("ADD", remap(f, 4.3, 20.0, 16.0, 17.5), zig(fw, 1.9, 0.9))     # (along the foot of the nasal bones)
    s3 = mul(line(opf("ABSOLUTE", opf("SUBTRACT", aa, edge3)), 1.4), mul(remap(f, 4.3, 4.9, 0.0, 1.0), on))
    suture = opf("MAXIMUM", opf("MAXIMUM", s1, mul(s2, 0.8)), mul(s3, 0.55))
    pores = mul(remap(noise(150.0, 2.0, offset=51.0), 0.60, 0.70, 0.0, 1.0), remap(noise(6.0, 2.0, offset=53.0), 0.40, 0.60, 0.2, 1.0))
    vor = T.nodes.new("ShaderNodeTexVoronoi")
    vor.feature = "DISTANCE_TO_EDGE"
    vor.inputs["Scale"].default_value = 4.2
    T.links.new(T.geo.outputs["Position"], vor.inputs["Vector"])
    where = remap(noise(2.2, 2.0, offset=57.0), 0.40, 0.50, 0.0, 1.0) if DAMAGED else remap(noise(2.2, 2.0, offset=57.0), 0.54, 0.62, 0.0, 1.0)
    crack = mul(remap(vor.outputs["Distance"], 0.011, 0.003, 0.0, 1.0), where)
    chip = mul(mul(remap(de, 0.75, 0.15, 0.0, 1.0), remap(noise(38.0, 3.0, offset=71.0), 0.52, 0.60, 0.0, 1.0)), 0.85 * k)
    h = opf("ADD", opf("ADD", opf("MULTIPLY", suture, -0.07), opf("MULTIPLY", pores, -0.03)), opf("ADD", opf("MULTIPLY", crack, -0.09), opf("MULTIPLY", chip, -0.06)))
    HEIGHT["ram_bone"] = h
    cur = mix(mul(pores, 0.30), cur, T.rgb(B_CHIP))
    # the dust film (it takes the white and the gloss), sand lying on what faces up
    veil = mul(mul(remap(noise(3.4, 3.0, offset=61.0), 0.30, 0.70, 0.35, 1.0), remap(noise(22.0, 2.0, offset=63.0), 0.30, 0.70, 0.70, 1.0)), 0.42 * k)
    cur = mix(veil, cur, T.rgb(B_VEIL))
    rough_s = mixf(veil, rough_s, 0.90)
    lie = mul(mul(remap(ctx["nrm"].outputs["Z"], 0.62, 0.92, 0.0, 1.0), remap(noise(6.5, 4.0, offset=65.0), 0.36, 0.62, 0.0, 1.0)), 0.50 * k)
    cur = mix(lie, cur, T.rgb(B_SAND))
    rough_s = mixf(lie, rough_s, 0.95)
    # grime: in the recesses, a band along the mask's edge, streaks down from the orbits
    grime = mul(mul(ctx["near"], remap(noise(11.0, 3.0, offset=67.0), 0.30, 0.65, 0.35, 1.0)), 0.62 * k)
    band = mul(mul(remap(de, 1.3, 0.0, 0.0, 1.0), remap(noise(15.0, 3.0, offset=69.0), 0.30, 0.70, 0.30, 1.0)), 0.45 * k)
    tears = mul(mul(remap(opf("ABSOLUTE", opf("SUBTRACT", f, EYE["f"])), 3.4, 1.0, 0.0, 1.0), remap(aa, 84.0, 92.0, 0.0, 1.0)),
                remap(noise(28.0, 2.0, mapping=(1.0, 1.0, 0.06), offset=73.0), 0.42, 0.66, 0.0, 1.0))
    dirt = opf("MAXIMUM", opf("MAXIMUM", grime, band), mul(tears, 0.5 * k))
    cur = mix(dirt, cur, T.rgb(B_GRIME))
    rough_s = mixf(dirt, rough_s, 0.90)
    cur = mix(mul(suture, 0.60), cur, T.rgb(B_SUTURE))
    cur = mix(mul(crack, 0.80), cur, T.rgb((0.160, 0.120, 0.090)))
    cur = mix(chip, cur, T.rgb(B_CHIP))
    rough_s = mixf(chip, rough_s, 0.85)
    return cur, rough_s, metal_s


def damage(T, name, kind, ctx, cur, rough_s, metal_s):
    """The damaged model's burns, over the dust (they are fresh): round every SCORCH point a ragged patch - burnt
    brown at its rim, soot black at its heart, matt -, cracks through paint and bone where it burnt, soot up the
    walls over SOOT_UP."""
    opf, remap, mix, mixf, mul, noise = T.opf, T.remap, T.mix, T.mixf, T.mul, T.noise
    px = [opf("DIVIDE", ctx["pos"].outputs[a], PX) for a in "XYZ"]
    rag = remap(noise(8.0, 4.0, offset=131.0), 0.25, 0.75, -0.5, 0.5)
    rim = heart = None
    for (x, y, z, r) in SCORCH:
        d2 = None
        for q, c in zip(px, (x, y, z)):
            dq = opf("SUBTRACT", q, c)
            d2 = opf("MULTIPLY", dq, dq) if d2 is None else opf("ADD", d2, opf("MULTIPLY", dq, dq))
        d = opf("ADD", opf("SQRT", d2), opf("MULTIPLY", rag, r * 0.55))
        a, b = remap(d, r, 0.45 * r, 0.0, 1.0), remap(d, 0.62 * r, 0.22 * r, 0.0, 1.0)
        rim = a if rim is None else T.op("MAXIMUM", rim, a)
        heart = b if heart is None else T.op("MAXIMUM", heart, b)
    c = V3.COL.get(name, (0.5, 0.5, 0.5))
    dark = 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2] < 0.30       # (soot on dark iron is nothing: there the rim is pale ash)
    cur = mix(mul(rim, 0.62 if dark else 0.90), cur, T.rgb(ASH if dark else BURNT))
    cur = mix(mul(heart, 0.93), cur, T.rgb(SOOT_RGB))
    rough_s = mixf(mul(rim, 0.9), rough_s, 0.95)
    metal_s = mixf(mul(rim, 0.8), metal_s, 0.05)
    if kind in ("paint", "bone"):                              # cracked through where it burnt
        vor = T.nodes.new("ShaderNodeTexVoronoi")
        vor.feature = "DISTANCE_TO_EDGE"
        vor.inputs["Scale"].default_value = 6.5
        T.links.new(T.geo.outputs["Position"], vor.inputs["Vector"])
        crack = mul(remap(vor.outputs["Distance"], 0.012, 0.05, 1.0, 0.0), remap(rim, 0.05, 0.45, 0.0, 1.0))
        cur = mix(crack, cur, T.rgb((0.020, 0.018, 0.016)))
    up = None
    for (x, y, z) in SOOT_UP:                                  # soot up the walls
        dx, dy = opf("SUBTRACT", px[0], x), opf("SUBTRACT", px[1], y)
        hd = opf("SQRT", opf("ADD", opf("MULTIPLY", dx, dx), opf("MULTIPLY", dy, dy)))
        s = mul(mul(remap(px[2], z - 2.0, z + 1.5, 0.0, 1.0), remap(px[2], z + 3.0, z + 13.0, 1.0, 0.0)), remap(hd, 9.0, 3.0, 0.0, 1.0))
        up = s if up is None else T.op("MAXIMUM", up, s)
    up = mul(up, remap(noise(20.0, 2.0, mapping=(1.0, 1.0, 0.06), offset=133.0), 0.34, 0.62, 0.15, 1.0))
    cur = mix(mul(up, 0.80), cur, T.rgb(SOOT_RGB))
    rough_s = mixf(mul(up, 0.9), rough_s, 0.95)
    metal_s = mixf(mul(up, 0.8), metal_s, 0.05)
    return cur, rough_s, metal_s


def surface_extra(T, name, kind, ctx, cur, rough_s, metal_s, W):
    if name == "ram_horn":
        cur, rough_s, metal_s = keratin(T, ctx, cur, rough_s, metal_s, W)
    elif name == "ram_bone":
        cur, rough_s, metal_s = bone(T, ctx, cur, rough_s, metal_s, W)
    if DAMAGED and kind != "glass":
        cur, rough_s, metal_s = damage(T, name, kind, ctx, cur, rough_s, metal_s)
    return cur, rough_s, metal_s


# ---- the bake: the drawn relief goes into the normal map; what glows by itself is not baked; small nodes keep their
# mesh in the simplified model

_AUX = RK.aux_sockets


def aux_sockets(pr, mat_id, bevel_r):
    """As reimagined_kit's - and for a material with drawn relief (HEIGHT: px) the "bevel normal", which the normal
    map is made of, is that normal bumped by the relief."""
    _AUX(pr, mat_id, bevel_r)
    h = HEIGHT.get(pr["mat"].name.split(".")[0])
    if h is None:
        return
    nt = pr["mat"].node_tree
    bev = nt.nodes.new("ShaderNodeBevel")
    bev.samples = 16
    bev.inputs["Radius"].default_value = bevel_r
    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 1.0
    bump.inputs["Distance"].default_value = PX
    nt.links.new(h, bump.inputs["Height"])
    nt.links.new(bev.outputs["Normal"], bump.inputs["Normal"])
    enc = nt.nodes.new("ShaderNodeVectorMath")
    enc.operation = "MULTIPLY_ADD"
    enc.inputs[1].default_value = (0.5, 0.5, 0.5)
    enc.inputs[2].default_value = (0.5, 0.5, 0.5)
    nt.links.new(bump.outputs["Normal"], enc.inputs[0])
    pr["aux"]["bev"] = enc.outputs[0]


RK.aux_sockets = aux_sockets
_BAKE = RK.bake_reimagined


def bake_reimagined(objs, size, surface, out_png_dir, det=None, samples=24):
    """Nodes whose materials glow by themselves (GLOW_*: the horn lights; building_common keeps the "glow" node out
    already) are not baked."""
    HEIGHT.clear()
    return _BAKE([o for o in objs if not any(m is not None and m.name.startswith("GLOW_") for m in o.data.materials)], size, surface, out_png_dir, det,
                 samples)


RK.bake_reimagined = bake_reimagined


def uv_unwrap(objs, margin=0.003):
    """As combat_tank_v3's (smart projection, a share of the atlas per material, packing) - but faces that carry
    their own layout ("own_uv": px, z = 1 - the horns, the bone mask) keep it, at the scale the projection gave the
    other faces: one island each instead of dozens of scraps."""
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=margin, scale_to_bounds=False)
    bpy.ops.object.mode_set(mode="OBJECT")
    for o in objs:
        me = o.data
        uv = me.uv_layers.active.data
        own = me.attributes.get("own_uv")
        scale = 0.0
        if own is not None:                                  # uv per tile of what the projection laid out flat
            ratios = []
            for poly in me.polygons:
                if own.data[poly.loop_start].vector.z > 0.5 or poly.area < 1e-8:
                    continue
                q = [uv[li].uv for li in poly.loop_indices]
                area = 0.5 * abs(sum(q[i].x * q[(i + 1) % len(q)].y - q[(i + 1) % len(q)].x * q[i].y for i in range(len(q))))
                ratios.append(math.sqrt(area / poly.area))
            ratios.sort()
            scale = ratios[int(0.9 * (len(ratios) - 1))]
            log(f"  uv_unwrap {o.name}: own layouts at {scale:.4f} uv per tile")
        for poly in me.polygons:
            k = V3.UV_SCALE.get(me.materials[poly.material_index].name, 1.0)
            if own is not None and own.data[poly.loop_start].vector.z > 0.5:
                for li in poly.loop_indices:
                    v = own.data[li].vector
                    uv[li].uv = (v.x * PX * scale * k, v.y * PX * scale * k)
            elif k != 1.0:
                for li in poly.loop_indices:
                    uv[li].uv = uv[li].uv * k
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.pack_islands(margin=margin, rotate=True, scale=True)
    bpy.ops.object.mode_set(mode="OBJECT")


V3.uv_unwrap = uv_unwrap
LOD_WHOLE = 900                          # a node with fewer triangles keeps its mesh in the simplified model


_KIT_EXPORT_LOD = RK.export_lod


def export_lod(root, path, ratio):
    """As reimagined_kit's (fresh shading normals on the collapsed meshes) - but the small nodes (the eyes, the horn
    lights, the searchlight, the fan, the lights) are not thinned: a third of a 60-triangle cut stone is no stone."""
    return _KIT_EXPORT_LOD(root, path, ratio, whole=LOD_WHOLE)


RK.export_lod = export_lod
_BUILD = BC.build


def build(tris=False):
    """As building_common's - and the effect points that look somewhere are turned: their local +Z (the glb's local
    +Y) along HALL.AIM's direction. Their place and size stay."""
    root, nodes, anchors = _BUILD(tris)
    bpy.context.view_layer.update()
    for name, d in HALL.AIM.items():
        e = bpy.data.objects.get(name)
        if e is None:
            raise SystemExit(f"build: no effect point {name}")
        at, size = e.matrix_world.translation.copy(), e.matrix_world.to_scale().x
        turn = Vector((0.0, 0.0, 1.0)).rotation_difference(Vector(d).normalized()).to_matrix().to_4x4()
        e.matrix_world = Matrix.Translation(at) @ turn @ Matrix.Scale(size, 4)
        log(f"  effect point {name} looks along ({d[0]:.3f}, {d[1]:.3f}, {d[2]:.3f})")
    bpy.context.view_layer.update()
    return root, nodes, anchors


BC.build = build
_RF_MAT = BC.RF.mat


def _mat(name):
    """Without an atlas (--no-bake, --preview) the glass carries its emission in the material itself."""
    m = _RF_MAT(name)
    e = V2.EMIT.get(name)
    if PLAIN and e:
        b = m.node_tree.nodes.get("Principled BSDF")
        k = max(e)
        b.inputs["Emission Color"].default_value = (e[0] / k, e[1] / k, e[2] / k, 1.0)
        b.inputs["Emission Strength"].default_value = k
    return m


BC.RF.mat = _mat

# ------------------------------------------------------------------------------------------------
# Palette (sRGB; (metallic, roughness, kind)) and dirt

# a stone's facets: (girdle, lower tier, upper tier - each taken in turn round the stone -, table): deep red, dark
# beside light, one amber facet flashing
EYE_MATS = (("hk_eye_lo",), ("hk_eye_dk", "hk_eye_lo", "hk_eye_dk", "hk_eye_md"),
            ("hk_eye", "hk_eye_md", "hk_eye_hi", "hk_eye_md", "hk_eye", "hk_eye_dk", "hk_eye", "hk_eye_md"), "hk_eye")
# (linear RGB, the brightest channel = strength: the stones smoulder, the engine's glow swells them at night)
EMIT = dict(hk_eye=(0.150, 0.020, 0.005), hk_eye_md=(0.070, 0.008, 0.002), hk_eye_dk=(0.028, 0.003, 0.001), hk_eye_hi=(0.300, 0.120, 0.025),
            hk_lens=(0.900, 0.760, 0.500))
if DAMAGED:                              # the eyes at two thirds
    EMIT = {k: tuple(c * (0.65 if k.startswith("hk_eye") else 1.0) for c in v) for k, v in EMIT.items()}

FC.setup(
    KEY,
    [("troop hall", HALL.hall), ("gorget and horns", mantle), ("ram mask", ram_face), ("checks", check_plan)],
    house="HARKONNEN",
    col={
        "ram_iron": (0.29, 0.303, 0.321),
        "ram_ivory": (0.96, 0.91, 0.78),
        "ram_alloy": (0.70, 0.69, 0.64),
        "ram_shadow": (0.115, 0.108, 0.112),
        "ram_edge": (0.52, 0.495, 0.45),
        # the hall's bronze fittings (the roof hatch, the gate's actuators), the horns' ferrules
        "horn": (0.46, 0.287, 0.172),
        "horn_rim": (0.78, 0.59, 0.348),
        "horn_dark": (0.245, 0.139, 0.091),
        # round 2
        "ram_horn": (0.530, 0.355, 0.195),       # keratin: a warm brown (the surface pass darkens the root, pales the tip)
        "ram_horn_core": (0.760, 0.660, 0.480),  # the horn's inside, where it broke (the damaged model)
        "ram_bone": (0.860, 0.805, 0.670),       # the skull: old ivory, not paint white
        "ram_bore": (0.030, 0.026, 0.024),       # inside the nostrils
        "hk_eye_lo": (0.085, 0.010, 0.008), "hk_eye_dk": (0.200, 0.022, 0.012), "hk_eye_md": (0.400, 0.050, 0.020),
        "hk_eye": (0.640, 0.115, 0.030), "hk_eye_hi": (0.960, 0.540, 0.170),
        "hk_pupil": (0.012, 0.008, 0.008),
        "hk_pad": (0.330, 0.310, 0.290),         # the braziers' stone pads
        "hk_brazier": (0.105, 0.095, 0.090),     # forged, sooted iron
        "hk_coal": (0.045, 0.040, 0.038),
        "hk_lens": (0.900, 0.840, 0.660),        # the searchlight's lens
        "hk_broken": (0.070, 0.050, 0.035),      # what is left of the gate lamp's glass (the damaged model)
    },
    spec={
        "ram_iron": (0.35, 0.43, "steel"),
        "ram_ivory": (0.16, 0.33, "paint"),
        "ram_alloy": (0.35, 0.35, "steel"),
        "ram_shadow": (0.32, 0.54, "steel"),
        "ram_edge": (0.54, 0.38, "steel"),
        "horn": (0.68, 0.38, "steel"),
        "horn_rim": (0.52, 0.32, "steel"),
        "horn_dark": (0.61, 0.5, "steel"),
        "ram_horn": (0.0, 0.44, "keratin"),
        "ram_horn_core": (0.0, 0.78, "keratin"),
        "ram_bone": (0.0, 0.56, "bone"),
        "ram_bore": (0.0, 0.9, "dark"),
        # the cut stones: no refraction in the game - each flat facet mirrors another part of the sky or the ground
        "hk_eye_lo": (0.7, 0.16, "glass"), "hk_eye_dk": (0.7, 0.12, "glass"), "hk_eye_md": (0.7, 0.10, "glass"),
        "hk_eye": (0.7, 0.09, "glass"), "hk_eye_hi": (0.7, 0.06, "glass"),
        "hk_pupil": (0.0, 0.3, "glass"),
        "hk_pad": (0.0, 0.85, "paint"),
        "hk_brazier": (0.5, 0.62, "steel"),
        "hk_coal": (0.0, 0.9, "dark"),
        "hk_lens": (0.0, 0.10, "glass"),
        "hk_broken": (0.0, 0.2, "glass"),
    },
    kind={
        "ram_iron": "steel",
        "ram_shadow": "steel",
        "ram_edge": "steel",
        "horn": "steel",
        "horn_rim": "steel",
        "horn_dark": "steel",
    },
    #          mottle film  soft  cavity wear  chips grime streak dust  sand
    wear={"bone": (0.090, 0.30, 0.34, 0.55, 0.30, 0.22, 0.30, 0.30, 0.24, 0.0),
          "keratin": (0.100, 0.07, 0.30, 0.50, 0.0, 0.0, 0.16, 0.08, 0.11, 0.0)},
    #             blotch run-off low  soot  rust  recess sand
    grime_w={"bone": (0.70, 0.60, 0.0, 0.0, 0.0, 0.30), "keratin": (0.12, 0.14, 0.0, 0.0, 0.0, 0.26)},
    # the horns and the skull carry fine drawn detail: more of the atlas, and layouts of their own (uv_unwrap)
    # (measured at 2048: the horns 12.5, the skull 12.4 texels per px, everything else 3.5 - 3.9 without this share)
    uv_scale={"ram_horn": 3.4, "ram_horn_core": 3.4, "ram_bone": 4.0, "ram_bore": 1.2, "hk_coal": 0.6, "hk_lens": 0.8, "hk_pupil": 0.6,
              "hk_eye": 1.6, "hk_eye_lo": 1.6, "hk_eye_dk": 1.6, "hk_eye_md": 1.6, "hk_eye_hi": 1.6},
    MAT_GRIME={
        **FC.STYLES["HARKONNEN"]["settings"]["MAT_GRIME"],
        "ram_ivory": 0.85,                       # (the rain hood on the hall: it was 0.17 - too clean for a desert)
        "ram_alloy": 0.43,
        "ram_iron": 0.67,
        "ram_shadow": 0.48,
        "horn": 0.64,
        "horn_dark": 0.66,
        "horn_rim": 0.32,
        "hk_brazier": 0.6,
        "hk_coal": 0.2,
        "ram_bore": 0.0,                         # (the nostrils stay dark inside)
    },
    emit=EMIT,
    SURFACE_EXTRA=surface_extra,
    NODES=NODES,
    ANCHOR_DOC=ANCHOR_DOC,
    PREVIEW_DIST=5.1,
    PREVIEW_VIEWS=((-97, 14, 3.3, (0.0, 0.34, 1.12)), (-141, 8, 2.6, (-0.52, 0.22, 1.1)), (-113, 9, 1.25, (-0.14, 0.13, 1.17)),
                   (-65, 2, 1.7, (0.36, -0.09, 0.93)), (266, 13, 3.3, (0.22, -0.22, 0.33))),
    REVIEW={"dist": 5, "target": (0, 0.4, 0.7), "closeups": []},
)


def run_damaged():
    """--damaged: the variant is built into a folder of its own inside --out and then put beside the intact model as
    KEY_damaged.glb / KEY_damaged_lod1.glb (stats/KEY_damaged.json) - so its root node keeps the model's name, as
    every other node keeps its own."""
    import shutil
    out = None
    if "--out" in sys.argv:
        i = sys.argv.index("--out") + 1
        out = sys.argv[i]
        sys.argv[i] = os.path.join(out, "_damaged")
    BC.main()
    if out:
        tmp = os.path.join(out, "_damaged")
        for sub, a, b in (("models/building", KEY + ".glb", KEY + "_damaged.glb"), ("models/building", KEY + "_lod1.glb", KEY + "_damaged_lod1.glb"),
                          ("stats", KEY + ".json", KEY + "_damaged.json")):
            src = os.path.join(tmp, sub, a)
            if os.path.exists(src):
                os.makedirs(os.path.join(out, sub), exist_ok=True)
                shutil.move(src, os.path.join(out, sub, b))
        shutil.rmtree(tmp, ignore_errors=True)
        log(f"the damaged variant: {os.path.join(out, 'models', 'building', KEY + '_damaged.glb')}")


if __name__ == "__main__":
    if DAMAGED:
        run_damaged()
    else:
        BC.main()
