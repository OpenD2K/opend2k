"""Generate the Imperial palace, its landed frigate, and the battle-damaged variant.

The palace shares the stepped foundation and corner boulders of the first pack.
imperial_court builds the galleries on the four battered walls. imperial_starship
provides the ship, landing gear, boarding stair and rooftop. Both fit within the
foundation's plan to keep placement on the same nine map cells.

The engine animates two chains of cloth strips (flag_0_0..5 and flag_1_0..4).
The order and pivots of moving nodes and effect anchors stay the same in both
states and at both levels of detail. A small anchor marks a broken light.

Run twice into the same output directory, adding --damaged to the second run.
Use a separate work directory for each bake.

    blender -b --factory-startup --python tools/models/reimagined_palace_imperial.py -- \\
        --out DIR --work WORK --bake-size 2048 --samples 24 --lod .36 --tris
    python3 tools/models/wind_trap_check/imperial_palace_check.py DIR

The model files are in DIR/models/building. The effect anchor list for Enhanced
2D must be updated with the flat renders. Coordinates are in 1/32 tile units,
with x east, y north relative to the centre of the foundation, and z up.
"""
import json
import math
import os
import random
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import building_common as BC  # noqa: E402  (the helpers, the surface / weathering pass, build, run, the command line)
import harkonnen_kit as HK  # noqa: E402,F401  (the sandstone and the kit's materials on the shared names)
import harkonnen_imperial_palace as OLD  # noqa: E402  (the approved pyramid: its own generator)
import imperial_court as IC  # noqa: E402
import imperial_starship as SH  # noqa: E402  (the ship: pure geometry)
import reimagined_kit as RK  # noqa: E402

K, PX = BC.K, BC.PX
V2, V3 = BC.V2, BC.V3
log = BC.log
TAU = math.tau

KEY = "IMPERIAL_PALACE"
PLAIN = "--no-bake" in sys.argv or "--preview" in sys.argv     # no atlas: the materials carry their emission themselves
DAMAGED = "--damaged" in sys.argv
if DAMAGED:
    sys.argv.remove("--damaged")
COURSES = "--no-courses" not in sys.argv                       # the pyramid's drawn masonry (off: the plain stone, as the old model)
if not COURSES:
    sys.argv.remove("--no-courses")

NODES = dict(
    main="everything that does not move: the pyramid, the pad, the ship",
    flag_0_0="..flag_0_5: the pennant at the bridge's masthead, a chain of six strips (each hinged on its leading edge: its local +Y in the glb)",
    flag_1_0="..flag_1_4: the ensign on its staff at the starboard quarter, five strips",
)
ANCHOR_DOC = dict(
    fx_light_0="the lamp above the ceremonial door",
    fx_light_1="..3: the three landing lamps on the pad's rim that the game camera sees",
    fx_light_4="the light of the ship's open hatch, at the head of the boarding stair",
    fx_beacon_0="the red lamp on the tail fin's tip (the damaged model: the tip is gone - the point is kept, tiny)",
    fx_beacon_1="the red lamp at the masthead (the damaged model: dark - the point is kept, tiny)",
    fx_work_0="..5: the amber lenses along the ship's spine, from the bridge to the foredeck (they run while the palace works)",
    fx_vent_0="..2: the three engine bells' mouths (a warm puff while the palace works)",
    fx_smoke_0="the coolant stack on the engine deck (a thin wisp while the palace works)",
    fx_glint_0="the jewel of the foredeck's sensor dome (the engine's glint)",
    fx_glint_1="..2: the stones in the two gold suns on the tail fin's faces",
    fx_spark_0="the wires in the hole in the port bow (the engine shows sparks only below half health: the damaged model)",
    fx_spark_1="the masthead: the broken lamp's cable",
)
LID = ("lid", "banner", "eave_sq", "west_mark", "east_mark")   # the old model's lid: its parts' name prefixes

# ------------------------------------------------------------------------------------------------
# The palette, beyond the ship's own (imperial_starship.COL / SPEC / EMIT) and the pyramid's (harkonnen_kit)

COL = dict(SH.COL)
SPEC = dict(SH.SPEC)
EMIT = dict(SH.EMIT)
COL.update(ip_noz_dead=(0.050, 0.044, 0.040), ip_torn=(0.060, 0.050, 0.044), ip_rubble=(0.560, 0.430, 0.260))
SPEC.update(ip_noz_dead=(0.0, 0.9, "dark"), ip_torn=(0.2, 0.8, "dark"), ip_rubble=(0.0, 0.85, "sand"))
if DAMAGED:                              # half the windows' light, the stones dimmer
    EMIT = {k: tuple(c * (0.55 if k in ("ip_window", "ip_grille") else 1.0) for c in v) for k, v in EMIT.items()}
# what the surface pass takes each material for (the pyramid's keep their names, not the kit's kinds)
KIND = dict(hk_sand="sand", hk_sand_dk="sand", rock="rock", rock_dk="rock", hk_gold_lit="glass", copper_dk_lit="glass", recess_lit="dark",
            burnt="dark", soot="dark")
#            mottle film  soft  cavity wear  chips grime streak dust  sand      (at WEATHERING 1: the pass scales them - these are written for 3 / 3)
WEAR = dict(
    sand=(0.060, 0.03, 0.10, 0.24, 0.22, 0.03, 0.04, 0.03, 0.05, 0.30),
    rock=(0.080, 0.03, 0.14, 0.30, 0.20, 0.03, 0.04, 0.02, 0.06, 0.30),
    gold=(0.045, 0.02, 0.08, 0.20, 0.55, 0.00, 0.02, 0.02, 0.02, 0.00),
    trim=(0.050, 0.03, 0.10, 0.30, 0.60, 0.00, 0.03, 0.03, 0.03, 0.00),
    lacquer=(0.030, 0.03, 0.03, 0.34, 0.26, 0.05, 0.02, 0.02, 0.03, 0.00),
    marble=(0.050, 0.02, 0.02, 0.42, 0.25, 0.10, 0.02, 0.03, 0.02, 0.10),
    bell=(0.080, 0.03, 0.16, 0.36, 0.30, 0.00, 0.04, 0.03, 0.03, 0.00),
)
#               blotch run-off low  soot  rust  recess sand
GRIME_W = dict(
    sand=(0.012, 0.0, 0.0, 0.0, 0.0, 0.16),
    rock=(0.015, 0.0, 0.0, 0.0, 0.0, 0.16),
    gold=(0.012, 0.04, 0.0, 0.0, 0.0, 0.04),
    trim=(0.018, 0.05, 0.0, 0.0, 0.0, 0.06),
    lacquer=(0.008, 0.03, 0.0, 0.0, 0.0, 0.05),
    marble=(0.010, 0.035, 0.03, 0.0, 0.0, 0.09),
    bell=(0.03, 0.04, 0.0, 0.0, 0.0, 0.0),
)
# The grime's colours (the Emperor barracks': on dark stone and lacquer dirt is PALE, on gold the same tones read as tarnish)
STAIN = (0.100, 0.100, 0.090)
RUNOFF = (0.460, 0.420, 0.330)
LOW = (0.600, 0.510, 0.375)
DUST = (0.800, 0.690, 0.500)
SAND = (0.720, 0.615, 0.435)
CAVITY = (0.050, 0.046, 0.040)
GRIME = (0.430, 0.370, 0.290)
VEIL = (0.660, 0.580, 0.440)             # the dust film
VEIN, CLOUD = (0.520, 0.600, 0.500), (0.110, 0.150, 0.130)          # the marble's pale veins and clouds
TARNISH, PATINA, WORN = (0.360, 0.255, 0.100), (0.215, 0.140, 0.060), (1.000, 0.840, 0.470)     # the gold: where the wind never rubs it, deep in its hollows, its rubbed edges
INLAY = (1.000, 0.780, 0.330)            # the gold inlaid in the lacquer
SAND_DK, SAND_RUN, SAND_JOINT = (.566, .414, .231), (.395, .26, .136), (.282, .184, .069)     # the sandstone: its darker beds, run-off under the ledges, its joints
SAND_SUN = (0.960, 0.830, 0.570)         # ... and its wind-polished edges
STONE_TONE = (1.072, 1.004, .673)       # the walls' stone x this (measured on the 2D frame: without it 24 % of the picture clipped; the lid palace's: 10 %)
SOOT_RGB, BURNT, ASH, HEAT = (0.035, 0.032, 0.030), (0.130, 0.085, 0.052), (0.440, 0.420, 0.390), (0.200, 0.150, 0.300)
UV_SCALE = dict(ip_core=0.5, ip_hall=0.4, ip_noz_core=0.8, ip_window_dk=0.6, ip_lens=1.4, ip_torn=0.5, ip_lamp=1.6, ip_red=1.6, ip_green=1.6, ip_ruby=1.4,
                ip_ivory=1.9, ip_gold_a=1.9, ip_gold_b=1.9, ip_gold_c=1.9, ip_gold_d=1.9, ip_gold_e=1.9, ip_lacq_a=1.8, ip_lacq_b=1.8, ip_lacq_c=1.8,
                ip_trim=1.3, ip_bell=1.6, ip_window=1.5, ip_marble_a=1.2, ip_noz_in=1.3, ip_noz_warm=1.3, ip_noz_hot=1.3)
DETAIL = dict(panel_keep=0.0, rivet_keep=0.0, bevel_r=0.010, house_uv=1.5, ao_distance=0.3, dent=0.05, wear=0.3)
# the damaged model: where it burnt (x, y, z, radius px) - the hole in the port bow, the fin's stump, the dead engine,
# the bridge's roof, the pyramid's two gashes
HIT = dict(f=15.2, q=1.5)                # the hole in the port bow: on the hull
_hit = SH.hull(HIT["f"], HIT["q"])
_fin = SH.W(-29.0, 0.0, 22.0)
_eng = SH.bell_mouth(1)[0]
_brg = SH.W(-11.0, 2.0, 20.0)
GASHES = ((0, -10.0, 3.6, 10.6, 7.0, 5), (1, 14.0, 15.4, 22.6, 5.6, 6))      # the holes in the pyramid's south wall: tier, t along the wall, from / to (height), half width, seed


def south_wall(tier, z):
    """Where the pyramid's south wall of tier 0..2 stands at the height z: its place across the pyramid (the old
    generator's numbers: every tier leans in)."""
    P_ = OLD.P
    k0 = 1.0 - (1.0 - P_["top"]) * tier / 3
    k1 = 1.0 - (1.0 - P_["top"]) * (tier + 1) / 3 + 0.035
    za, zb = P_["h"] * tier / 3, P_["h"] * (tier + 1) / 3
    return -P_["depth"] * (k0 + (k1 - k0) * (z - za) / (zb - za))


_gs = [(*OLD.rot(OLD.P["c"], g[1], south_wall(g[0], (g[2] + g[3]) / 2)), (g[2] + g[3]) / 2, g[4] + 1.6) for g in GASHES]
SCORCH = ((*_hit, 6.5), (*_fin, 6.0), (*_eng, 5.0), (*_brg, 3.6), *_gs) if DAMAGED else ()


# ------------------------------------------------------------------------------------------------
# The ship's parts as Blender objects


def face_out(o, inside):
    """An open shell's faces look away from the point `inside` (its biggest face decides for all)."""
    p = max(o.data.polygons, key=lambda f: f.area)
    if Vector(p.normal).dot(Vector(p.center) - Vector(inside)) < 0.0:
        o.data.flip_normals()
    return o


def part_object(part):
    bm = bmesh.new()
    pp = part.attr.get("plate_p")        # (a, b, A, B, mark): px along / across its plate, the plate's size, its kind - the surface pass's
    ou = part.attr.get("own_uv")         # the part laid out flat (px): one island of the atlas (uv_unwrap)
    if pp:                               # (the layers first: a new layer moves the elements already made)
        la, ls = bm.verts.layers.float_vector.new("plate_p"), bm.verts.layers.float_vector.new("plate_s")
    if ou:
        lo = bm.loops.layers.float_vector.new("own_uv")
    vs = [bm.verts.new(v) for v in part.verts]
    if pp:
        for v, (a, b, A, B, mark) in zip(vs, pp):
            v[la] = (a, b, 0.0)
            v[ls] = (A, B, mark)
    flat = {v: q for v, q in zip(vs, ou)} if ou else None
    for f in part.faces:
        try:
            face = bm.faces.new([vs[i] for i in f])
        except ValueError:               # (a face twice)
            continue
        if ou:
            for loop in face.loops:
                loop[lo] = (flat[loop.vert][0], flat[loop.vert][1], 1.0)
    if not ou:
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    o = V3.new_obj(part.name, bm, "ip_core" if part.house is not None else part.material)
    if part.inside is not None:
        face_out(o, part.inside)
    if part.toward is not None:          # (the inside of a bell, a reveal: its faces look AT the point)
        f = max(o.data.polygons, key=lambda q: q.area)
        if Vector(f.normal).dot(Vector(part.toward) - Vector(f.center)) < 0.0:
            o.data.flip_normals()
    if part.house is not None:
        K.house(o, part.house)
    return o


# ------------------------------------------------------------------------------------------------
# The part builders


def pyramid(main, moving, anchors):
    """Reuse the pyramid shell and rock piles, then fit the new galleries."""
    built = OLD.build(False)
    kept, gone = [], 0
    for o in built["nodes"]["main"]:
        if o.name.startswith(LID + ("wrib", "panel", "window", "door")):
            bpy.data.objects.remove(o)
            gone += 1
        else:
            kept.append(o)
    galleries, lamp = IC.galleries(GASHES if DAMAGED else ())
    kept.extend(part_object(part) for part in galleries)
    main.extend(kept)
    STATE["pyramid"] = list(kept)
    anchors.append(("fx_light_0", lamp, 1.0))


STATE = {}


def ship(main, moving, anchors):
    parts, anc, flags = SH.build(DAMAGED)
    if DAMAGED:
        parts = wreck_ship(parts)
    objs = [part_object(p) for p in parts]
    main.extend(objs)
    STATE["ship"] = objs
    anchors.extend(anc)
    for (node, parent, hinge, yaw, part) in flags:
        o = part_object(part)
        for p in o.data.polygons:        # (open sheets: each looks out of the cloth)
            if p.normal.y * p.center.y < 0:
                p.flip()
        opt = dict(yaw=yaw)
        if parent:
            opt["parent"] = parent
        moving.append(([o], node, tuple(hinge), (0, 0, 1), opt))
    STATE["flags"] = flags
    # the sparks' places: both models have the points (the engine shows sparks only below half health)
    anchors.append(("fx_spark_0", SH.hull(HIT["f"], HIT["q"], 0.4), 1.0))
    M_ = SH.MAST
    anchors.append(("fx_spark_1", SH.W(M_["f"] - 0.3, 0.0, SH.BRIDGE["roof"] + 3.3), 0.8))


def wreck_ship(parts):
    """The damaged model's hull: a hole blown into the port bow - the plates round the hit are gone or sprung, the
    dark frames show, torn strips hang; the port engine is dead."""
    hit = Vector(SH.hull(HIT["f"], HIT["q"]))
    n = Vector(SH.hull_dir(HIT["f"], HIT["q"]))
    rnd = random.Random(1907)
    out = []
    gone = sprung = 0
    for p in parts:
        if "plate_p" in p.attr:
            c = Vector([sum(v[k] for v in p.verts) / len(p.verts) for k in range(3)])
            d = (c - hit).length
            if d < 4.6:
                gone += 1
                continue
            if d < 8.6 and rnd.random() < 0.6:          # sprung: lifted on one edge
                far = max(p.verts, key=lambda v: (Vector(v) - hit).length)
                axis = (Vector(far) - c).cross(n).normalized()
                m = Matrix.Translation(c + n * 0.3) @ Matrix.Rotation(math.radians(rnd.choice((8.0, -10.0, 12.0))), 4, axis) @ Matrix.Translation(-c)
                p.verts = [tuple(m @ Vector(v)) for v in p.verts]
                sprung += 1
        if p.name.startswith(("bell1_in", "bell1_core")):
            p.material = "ip_noz_dead"
        out.append(p)
    # the hole: a ragged dark patch on the core, bent frames in it, torn strips of plate at its edge
    u = Vector(SH.WV(1.0, 0.0, 0.0))
    v = n.cross(u).normalized()
    ring_ = []
    for k in range(11):
        a = TAU * k / 11
        r = 3.9 * (0.75 + 0.45 * rnd.random())
        ring_.append(hit + (u * math.cos(a) + v * math.sin(a)) * r + n * 0.12)
    out.append(SH.prism("hull_hole", [tuple(q) for q in ring_], tuple(-n * 0.5), "ip_torn"))
    for k in range(3):
        a0 = hit + u * (-2.6 + 2.6 * k) + v * 3.4 + n * 0.1
        a1 = hit + u * (-2.2 + 2.4 * k) - v * 3.2 + n * (0.5 + 0.5 * rnd.random())
        out.append(SH.beam(f"hull_frame{k}", tuple(a0), tuple(a1), 0.5, 0.5, "ip_bronze", hint=tuple(n)))
    for k in range(6):
        a = TAU * (k + 0.3) / 6
        e = hit + (u * math.cos(a) + v * math.sin(a)) * 4.4
        q = e + (u * math.cos(a + 0.5) + v * math.sin(a + 0.5)) * 1.6 + n * (0.9 + 1.2 * rnd.random())
        out.append(SH.beam(f"hull_tear{k}", tuple(e + n * 0.2), tuple(q), 1.3, 0.16, rnd.choice(("ip_gold_e", "ip_gold_d", "ip_lacq_b")), hint=tuple(n)))
    log(f"the hole in the port bow: {gone} plates gone, {sprung} sprung")
    return out


def gash(main, name, tier, t, z0, z1, hl, seed):
    """A hole blown into the south wall of a tier at t along it, from z0 to z1, hl px to either side: a ragged burnt
    hollow lying on the leaning wall, broken blocks of the stone round its edge, more of them fallen at the wall's
    foot (on the ledge below; inside the pyramid's plan)."""
    P, A = OLD.P, OLD.P["ang"]
    rnd = random.Random(seed)
    n = 9
    zm = (z0 + z1) / 2
    for i in range(n):                                     # the hollow: dark slabs on the wall, ragged above and below
        f = (i + 0.5) / n * 2 - 1
        k = 1.0 - 0.5 * abs(f) - 0.3 * rnd.random()
        za, zb = zm - (zm - z0) * k, zm + (z1 - zm) * k
        pa, pb = OLD.rot(P["c"], t + f * hl, south_wall(tier, za) - 0.2), OLD.rot(P["c"], t + f * hl, south_wall(tier, zb) - 0.2)
        main.append(BC.beam(f"{name}_dark{i}", (*pa, za), (*pb, zb), hl / n * 2.25, 0.4, "burnt" if i % 3 else "soot"))
    for i in range(10):                                    # broken blocks standing round its edge
        ang = TAU * (i + rnd.uniform(-0.3, 0.3)) / 10
        tt, zz = t + math.cos(ang) * hl * rnd.uniform(0.9, 1.12), zm + math.sin(ang) * (z1 - z0) * rnd.uniform(0.5, 0.62)
        w, h = rnd.uniform(0.7, 1.4), rnd.uniform(0.5, 1.0)
        p = OLD.rot(P["c"], tt, south_wall(tier, zz) - 0.35)
        main.append(BC.obox(f"{name}_broken{i}", p, A + rnd.uniform(-16.0, 16.0), w, 0.75, zz - h, zz + h, "ip_rubble", 0.0, rnd.uniform(0.6, 0.95)))
    floor = P["h"] * tier / 3 + (1.6 if tier == 0 else 0.3)       # the foot slab's top / the ledge's
    for i in range(6):                                     # fallen: at the wall's foot
        w = rnd.uniform(0.5, 0.9)
        p = OLD.rot(P["c"], t + rnd.uniform(-1.0, 1.0) * hl * 1.15, south_wall(tier, floor) - 0.25 - w * rnd.uniform(0.6, 1.0))
        main.append(BC.obox(f"{name}_fallen{i}", p, rnd.uniform(0.0, 180.0), w, w * rnd.uniform(0.6, 0.9), floor, floor + w * rnd.uniform(0.6, 1.1), "ip_rubble", 0.0, rnd.uniform(0.5, 0.85)))


def wreck_pyramid(main, moving, anchors):
    """The damaged model's pyramid: two holes blown into the south face (where the old model's damaged frame has
    its gashes, each now on one tier's wall)."""
    if not DAMAGED:
        return
    for i, g in enumerate(GASHES):
        gash(main, f"gash{i}", *g)


def check_plan(main, moving, anchors):
    """The ship, its pad and its flags lie inside the pyramid's own plan: Graphics: 3D places a building model by its
    plan (fitToFootprint), so the model stands exactly where the main pack's does. The door lamp is positioned over the stair."""
    def box(objs):
        xs = [v.co.x for o in objs for v in o.data.vertices]
        ys = [v.co.y for o in objs for v in o.data.vertices]
        zs = [v.co.z for o in objs for v in o.data.vertices]
        return min(xs), max(xs), min(ys), max(ys), min(zs), max(zs)
    pb, sb = box(STATE["pyramid"]), box(STATE["ship"])
    fl = []
    for (node, parent, hinge, yaw, part) in STATE["flags"]:
        a = math.radians(yaw)
        fl += [(hinge[0] + v[0] * math.cos(a) - v[1] * math.sin(a), hinge[1] + v[0] * math.sin(a) + v[1] * math.cos(a), hinge[2] + v[2]) for v in part.verts]
    fb = (min(p[0] for p in fl), max(p[0] for p in fl), min(p[1] for p in fl), max(p[1] for p in fl), min(p[2] for p in fl), max(p[2] for p in fl))
    top = max(sb[5], fb[5])
    log(f"plan: the pyramid x {pb[0]:.1f}..{pb[1]:.1f}, y {pb[2]:.1f}..{pb[3]:.1f}, {pb[5]:.1f} px high; the ship and its pad x {sb[0]:.1f}..{sb[1]:.1f}, "
        f"y {sb[2]:.1f}..{sb[3]:.1f}, z {sb[4]:.1f}..{sb[5]:.1f}; the flags x {fb[0]:.1f}..{fb[1]:.1f}, y {fb[2]:.1f}..{fb[3]:.1f}, to {fb[5]:.1f}; "
        f"the model is {top:.1f} px high (the main pack's: 47.4)")
    STATE["plan"] = dict(pyramid=[round(v, 2) for v in pb], ship=[round(v, 2) for v in sb], flags=[round(v, 2) for v in fb], height=round(top, 2))
    bad = []
    for name, b in (("the ship", sb), ("a flag", fb)):
        if b[0] < pb[0] - 0.01 or b[1] > pb[1] + 0.01 or b[2] < pb[2] - 0.01 or b[3] > pb[3] + 0.01:
            bad.append(f"{name} reaches past the pyramid's plan (fitToFootprint would place the model anew)")
    if sb[4] < OLD.P["h"] - 4.0:
        bad.append(f"a part of the ship or the pad hangs down to {sb[4]:.1f} px, into the pyramid")
    names = [a[0] for a in anchors]
    if len(set(names)) != len(names):
        bad.append("an effect point twice: " + ", ".join(sorted(n for n in set(names) if names.count(n) > 1)))
    missing = [n for n in ("fx_light_0", "fx_light_4", "fx_beacon_0", "fx_beacon_1", "fx_work_5", "fx_vent_2", "fx_smoke_0", "fx_glint_2", "fx_spark_1") if n not in names]
    if missing:
        bad.append("effect points missing: " + ", ".join(missing))
    if bad:
        raise SystemExit("check_plan: " + "; ".join(bad))


# ------------------------------------------------------------------------------------------------
# The surface pass: this building's own layers over building_common's shared ones (SURFACE_EXTRA), and relief for
# the normal map

HEIGHT = {}                              # material -> the socket of its drawn relief (px): the normal map takes it (aux_sockets)


def _attr(T, name):
    a = T.nodes.new("ShaderNodeAttribute")
    a.attribute_name = name
    s = T.nodes.new("ShaderNodeSeparateXYZ")
    T.links.new(a.outputs["Vector"], s.inputs[0])
    return s.outputs["X"], s.outputs["Y"], s.outputs["Z"]


def _along(T, ctx, d, origin=(0.0, 0.0, 0.0)):
    """px along the unit direction d from `origin` (model px) of the point being shaded."""
    dot = T.nodes.new("ShaderNodeVectorMath")
    dot.operation = "DOT_PRODUCT"
    T.links.new(T.geo.outputs["Position"], dot.inputs[0])
    dot.inputs[1].default_value = (d[0] / PX, d[1] / PX, d[2] / PX)
    return T.opf("SUBTRACT", dot.outputs["Value"], origin[0] * d[0] + origin[1] * d[1] + origin[2] * d[2])


def hollows(T, dist, lo, hi):
    """1 in what lies deep (occlusion within `dist` tiles from hi down to lo), 0 on what stands free."""
    ao = T.nodes.new("ShaderNodeAmbientOcclusion")
    ao.inputs["Distance"].default_value = dist
    ao.samples = 16
    return T.remap(ao.outputs["AO"], hi, lo, 0.0, 1.0)


def edges(T, radius):
    """1 on an edge or along a crest (the bevel node's normal against the face's own), 0 on what is flat."""
    bev = T.nodes.new("ShaderNodeBevel")
    bev.samples = 8
    bev.inputs["Radius"].default_value = radius
    dot = T.nodes.new("ShaderNodeVectorMath")
    dot.operation = "DOT_PRODUCT"
    T.links.new(bev.outputs["Normal"], dot.inputs[0])
    T.links.new(T.geo.outputs["Normal"], dot.inputs[1])
    return T.remap(dot.outputs["Value"], 0.996, 0.90, 0.0, 1.0)


def plate_marks(T, name, kind):
    """What is drawn on a hull plate with its own coordinates ("plate_p" = px along / across it, "plate_s" = its
    size and its mark; zero off the plates): a row of rivets inside its edge, a seam across the long ones; on the
    lacquered plates a gold guilloche - two waves crossing, a stud at every crossing - between two gold lines.
    The mark: 1 a plain plate, 2 an inlaid one; 3 / 4 the same on a seamless skin (a nacelle), where the plate's
    size is the size of the panels drawn on it. -> (rivet, seam, inlay, on: 0..1 each)."""
    opf, remap, mul = T.opf, T.remap, T.mul
    a, b, _ = _attr(T, "plate_p")
    A, B, mark = _attr(T, "plate_s")
    on = remap(mark, 0.4, 0.6, 0.0, 1.0)
    tiled = remap(mark, 2.4, 2.6, 0.0, 1.0)
    a = T.mixf(tiled, a, opf("MODULO", a, opf("MAXIMUM", A, 0.1)))
    b = T.mixf(tiled, b, opf("MODULO", b, opf("MAXIMUM", B, 0.1)))
    da = opf("MINIMUM", a, opf("SUBTRACT", A, a))
    db = opf("MINIMUM", b, opf("SUBTRACT", B, b))
    e = opf("MINIMUM", da, db)                             # px from the plate's edge
    # rivets: 0.42 px inside the edge, one every 1.1 px along it
    along = T.mixf(opf("LESS_THAN", da, db), a, b)         # (beside an end: count along the width)
    cell = opf("SUBTRACT", opf("FRACT", opf("DIVIDE", along, 1.1)), 0.5)
    de, dc = opf("SUBTRACT", e, 0.42), opf("MULTIPLY", cell, 1.1)
    d2 = opf("ADD", opf("MULTIPLY", de, de), opf("MULTIPLY", dc, dc))
    rivet = mul(remap(d2, 0.20 ** 2, 0.11 ** 2, 0.0, 1.0), on)
    # a seam across the long plates, a third of the way along; on a skin: the panels' own joints
    long_ = remap(A, 5.6, 6.0, 0.0, 1.0)
    seam = mul(mul(remap(opf("ABSOLUTE", opf("SUBTRACT", a, opf("MULTIPLY", A, 0.36))), 0.13, 0.05, 0.0, 1.0), long_), mul(on, remap(e, 0.1, 0.3, 0.0, 1.0)))
    seam = opf("MAXIMUM", seam, mul(remap(e, 0.12, 0.04, 0.0, 1.0), tiled))
    inlay = None
    if kind == "lacquer":
        marked = opf("MAXIMUM", mul(remap(mark, 1.4, 1.6, 0.0, 1.0), remap(mark, 2.6, 2.4, 0.0, 1.0)), remap(mark, 3.4, 3.6, 0.0, 1.0))
        mid = opf("MULTIPLY", B, 0.5)
        amp = opf("MINIMUM", opf("MULTIPLY", B, 0.17), 0.56)
        per = 2.3
        wave = opf("MULTIPLY", opf("SINE", opf("MULTIPLY", a, TAU / per)), amp)
        y = opf("SUBTRACT", b, mid)
        w1 = remap(opf("ABSOLUTE", opf("SUBTRACT", y, wave)), 0.19, 0.09, 0.0, 1.0)
        w2 = remap(opf("ABSOLUTE", opf("ADD", y, wave)), 0.19, 0.09, 0.0, 1.0)
        cx = opf("MULTIPLY", opf("SUBTRACT", opf("FRACT", opf("ADD", opf("DIVIDE", a, per / 2), 0.5)), 0.5), per / 2)      # px from the nearest crossing
        stud = remap(opf("ADD", opf("MULTIPLY", cx, cx), opf("MULTIPLY", y, y)), 0.30 ** 2, 0.19 ** 2, 0.0, 1.0)
        rule = remap(opf("ABSOLUTE", opf("SUBTRACT", db, 0.46)), 0.14, 0.06, 0.0, 1.0)
        ends = remap(da, 0.4, 0.7, 0.0, 1.0)
        inlay = mul(mul(opf("MAXIMUM", opf("MAXIMUM", opf("MAXIMUM", w1, w2), stud), rule), ends), marked)
    return rivet, seam, inlay, on


def ship_soot(T, ctx):
    """Soot behind the nozzles: on the engine section's skin towards the transom, in streaks along the hull, and round
    each bell's mouth. 0..1."""
    remap, mul, noise, opf = T.remap, T.mul, T.noise, T.opf
    c = SH.PAD["c"]
    o = (c[0], c[1], SH.PAD["z"])
    f = _along(T, ctx, SH.FWD, o)
    aft = remap(f, -27.0, -36.5, 0.0, 1.0)
    streak = remap(noise(22.0, 3.0, mapping=(0.9, 0.9, 0.9), offset=141.0), 0.30, 0.66, 0.25, 1.0)
    return mul(mul(aft, aft), streak)


def lower_dust(T, ctx):
    """Dust up the ship's lower hull (the landing raises it): from the keel up to the wale, thinning. 0..1."""
    z = T.opf("SUBTRACT", T.opf("DIVIDE", ctx["pos"].outputs["Z"], PX), SH.PAD["z"])
    up = T.remap(z, 9.6, 4.4, 0.0, 1.0)
    return T.mul(up, T.remap(T.noise(9.0, 3.0, offset=151.0), 0.28, 0.70, 0.35, 1.0))


def sandstone(T, name, ctx, cur, rough_s, metal_s, k):
    """The pyramid's stone: beds of a darker sand running level through it, its blocks' courses and joints (drawn on
    the walls: colour and relief), wind-polished pale edges, run-off below every ledge, sand lying on what faces up."""
    opf, remap, mix, mixf, mul, noise = T.opf, T.remap, T.mix, T.mixf, T.mul, T.noise
    zpx = opf("DIVIDE", ctx["pos"].outputs["Z"], PX)
    # the beds: level bands, uneven in thickness
    bed = remap(noise(1.8, 3.0, mapping=(.6, .6, 7.8), offset=161.0), 0.42, 0.62, 0.0, 1.0)
    cur = mix(mul(bed, 0.40 * k), cur, T.rgb(SAND_DK))
    stain = remap(noise(7., 4.1, mapping=(1., 1., .29), offset=192.), .425, .704, 0., 1.)
    cur = mix(mul(stain, .42 * k), cur, T.rgb((.434, .254, .119)))
    grain = remap(noise(70.0, 2.0, mapping=(1.0, 1.0, 0.25), offset=163.0), 0.30, 0.70, 0.83, 1.14)
    cur = mix(1.0, cur, grain, "MULTIPLY")
    if name == "hk_sand":                # the walls a tone deeper than the kit's pale sand: in full sun the west face burnt out in the 2D frame
        cur = mix(1.0, cur, T.rgb(STONE_TONE), "MULTIPLY")
    if name == "hk_sand_dk":             # the dark trim: weathered deeper than the walls, dirt lying on its ledges (the old model's bands)
        cur = mix(0.30 * k, cur, T.rgb(SAND_RUN))
        lying = mul(remap(ctx["nrm"].outputs["Z"], 0.6, 0.9, 0.0, 1.0), remap(noise(6.0, 3.0, offset=175.0), 0.30, 0.65, 0.35, 1.0))
        cur = mix(mul(lying, 0.30 * k), cur, T.rgb(SAND_JOINT))
    h = None
    exposed = remap(ctx["nrm"].outputs["Z"], .94, .46, 0., 1.)
    if COURSES and name == "hk_sand":
        A = math.radians(OLD.P["ang"])
        c = OLD.P["c"]
        t = _along(T, ctx, (math.cos(A), math.sin(A), 0.0), (c[0], c[1], 0.0))
        s = _along(T, ctx, (-math.sin(A), math.cos(A), 0.0), (c[0], c[1], 0.0))
        # which wall: the south / north ones run along t, the west / east ones along s (the normal tells)
        nd = T.nodes.new("ShaderNodeVectorMath")
        nd.operation = "DOT_PRODUCT"
        T.links.new(T.geo.outputs["Normal"], nd.inputs[0])
        nd.inputs[1].default_value = (math.cos(A), math.sin(A), 0.0)
        along = T.mixf(remap(opf("ABSOLUTE", nd.outputs["Value"]), 0.45, 0.55, 0.0, 1.0), t, s)
        H_, L_ = 4.1, 7.4                                  # a course's height, a block's length
        zc = opf("DIVIDE", zpx, H_)
        row = opf("FLOOR", zc)
        fz = opf("FRACT", zc)
        u = opf("ADD", opf("DIVIDE", along, L_), opf("MULTIPLY", opf("MODULO", row, 2.0), 0.5))
        fu = opf("FRACT", u)
        jz = remap(opf("MINIMUM", fz, opf("SUBTRACT", 1.0, fz)), 0.30 / H_, 0.069 / H_, 0.0, 1.0)
        ju = remap(opf("MINIMUM", fu, opf("SUBTRACT", 1.0, fu)), 0.31 / L_, 0.069 / L_, 0.0, 1.0)
        joint = mul(opf("MAXIMUM", jz, ju), exposed)
        # every block its own tone
        wn = T.nodes.new("ShaderNodeTexWhiteNoise")
        wn.noise_dimensions = "3D"
        cmb = T.nodes.new("ShaderNodeCombineXYZ")
        T.links.new(row, cmb.inputs[0])
        T.links.new(opf("FLOOR", u), cmb.inputs[1])
        T.links.new(remap(opf("ABSOLUTE", nd.outputs["Value"]), 0.45, 0.55, 0.0, 7.0), cmb.inputs[2])
        T.links.new(cmb.outputs[0], wn.inputs["Vector"])
        tone = mul(remap(wn.outputs["Value"], 0.0, 1.0, 0.0, 1.0), exposed)
        cur = mix(mul(tone, 0.59 * k), cur, T.rgb(SAND_DK))
        cur = mix(mul(joint, 0.80), cur, T.rgb(SAND_JOINT))
        rough_s = mixf(joint, rough_s, 0.95)
        h = opf("MULTIPLY", joint, -0.16)
    pit = mul(remap(noise(46.0, 3.0, offset=165.0), 0.60, 0.70, 0.0, 1.0), remap(noise(4.0, 2.0, offset=167.0), 0.35, 0.65, 0.2, 1.0))
    cur = mix(mul(pit, 0.45 * k), cur, T.rgb(SAND_JOINT))
    hp = opf("MULTIPLY", pit, -0.05)
    HEIGHT[name] = hp if h is None else opf("ADD", h, hp)
    # run-off: dark streaks down the walls from every ledge and sill, strongest right under them
    st = remap(noise(30.0, 2.0, mapping=(1.0, 1.0, 0.05), offset=171.0), 0.50, 0.70, 0.0, 1.0)
    under = remap(ctx["part_h"], 0.45, 1.0, 0.0, 1.0)
    run = mul(mul(mul(st, exposed), opf("MAXIMUM", under, mul(ctx["near"], 0.8))), 0.78 * k)
    cur = mix(run, cur, T.rgb(SAND_RUN))
    # the wind has polished the edges pale
    # (the dark trim - ledges, foot, panel frames, ribs - is all edge: a ledge is 1.4 px wide. It keeps its tone, the old
    # model's dark bands between the tiers; only its very arrises catch the light)
    ed = mul(edges(T, 0.022 if name == "hk_sand" else 0.008), remap(noise(14.0, 3.0, offset=173.0), 0.25, 0.7, 0.4, 1.0))
    cur = mix(mul(ed, (0.5 if name == "hk_sand" else 0.22) * k), cur, T.rgb(SAND_SUN))
    return cur, rough_s, metal_s


def dust_and_sand(T, name, kind, ctx, cur, rough_s, metal_s, k):
    """A patchy dust film that takes colour and gloss, sand lying in drifts on whatever faces up - the pyramid's
    ledges, the pad, the ship's back a little -, sand banked up the pyramid's foot."""
    film, lie, bank = dict(sand=(0.0, 0.55, 0.8), rock=(0.0, 0.5, 0.9), marble=(0.03, 0.42, 0.0), gold=(0.02, 0.05, 0.0), trim=(0.03, 0.10, 0.0),
                           lacquer=(0.04, 0.10, 0.0), bell=(0.03, 0.06, 0.0)).get(kind, (0.10, 0.30, 0.0))
    if name == "hk_sand_dk":             # the pyramid's dark trim: a little sand in streaks on its ledges, a low bank at its foot - the bands stay
        lie, bank = 0.20, 0.38
    remap, mix, mixf, mul, noise = T.remap, T.mix, T.mixf, T.mul, T.noise
    z, nz = ctx["pos"].outputs["Z"], ctx["nrm"].outputs["Z"]
    if film:
        f = mul(mul(remap(noise(3.2, 3.0, offset=101.0), 0.30, 0.70, 0.45, 1.0), remap(noise(21.0, 2.0, offset=103.0), 0.30, 0.70, 0.75, 1.0)), film * k)
        cur = mix(f, cur, T.rgb(VEIL))
        rough_s = mixf(f, rough_s, 0.92)
        metal_s = mixf(f, metal_s, 0.0)
    if lie:
        streak = mul(remap(noise(9.0, 3.0, mapping=(0.28, 1.5, 1.0), offset=105.0), 0.50, 0.66, 0.0, 1.0), remap(noise(2.4, 2.0, offset=106.0), 0.38, 0.62, 0.25, 1.0))
        lee = T.op("MAXIMUM", streak, mul(ctx["near"], 2.4))
        m = mul(mul(remap(nz, 0.86, 0.97, 0.0, 1.0) if kind in ("gold", "trim", "lacquer") else remap(nz, 0.74, 0.94, 0.0, 1.0), lee), lie * k)
        cur = mix(m, cur, T.rgb(SAND))
        rough_s = mixf(m, rough_s, 0.95)
        metal_s = mixf(m, metal_s, 0.0)
    if bank:
        top = remap(noise(1.9, 2.0, offset=107.0), 0.30, 0.70, 1.0 * PX, 3.6 * PX)       # how high the sand stands here
        mr = T.nodes.new("ShaderNodeMapRange")
        T.links.new(z, mr.inputs["Value"])
        T.links.new(top, mr.inputs["From Min"])
        T.links.new(T.opf("SUBTRACT", top, 2.0 * PX), mr.inputs["From Max"])
        mr.inputs["To Min"].default_value = 0.0
        mr.inputs["To Max"].default_value = 1.0
        b = mul(mul(mr.outputs[0], remap(noise(9.0, 3.0, offset=109.0), 0.25, 0.60, 0.55, 1.0)), bank * k)
        cur = mix(b, cur, T.rgb(SAND))
        rough_s = mixf(b, rough_s, 0.95)
    return cur, rough_s, metal_s


def surface_extra(T, name, kind, ctx, cur, rough_s, metal_s, W):
    k = min(1.0, W / 2.0)
    remap, mix, mixf, mul, noise, opf = T.remap, T.mix, T.mixf, T.mul, T.noise, T.opf
    nz = ctx["nrm"].outputs["Z"]
    if kind in ("sand", "rock"):
        if kind == "sand":
            cur, rough_s, metal_s = sandstone(T, name, ctx, cur, rough_s, metal_s, k)
    elif kind == "marble":
        # polished marble: clouds of a paler green in it, pale veins that wander - here and there, not everywhere
        off = 7.0 * (sum(ord(ch) for ch in name) % 5)
        cloud = mul(remap(noise(2.6, 4.0, offset=61.0 + off), 0.40, 0.66, 0.0, 1.0), 0.22 * k)
        cur = mix(cloud, cur, T.rgb(CLOUD))
        v1 = noise(4.2, 5.0, offset=63.0 + off)
        vein = mul(remap(v1, 0.474, 0.497, 0.0, 1.0), remap(v1, 0.503, 0.526, 1.0, 0.0))
        v2 = noise(10.0, 4.0, mapping=(1.0, 1.0, 0.5), offset=65.0 + off)
        fine = mul(remap(v2, 0.480, 0.497, 0.0, 1.0), remap(v2, 0.503, 0.520, 1.0, 0.0))
        where = remap(noise(1.7, 2.0, offset=67.0 + off), 0.36, 0.62, 0.12, 1.0)
        vv = mul(T.op("MAXIMUM", vein, mul(fine, 0.55)), mul(where, 0.66 * k))
        cur = mix(vv, cur, T.rgb(VEIN))
        rough_s = mixf(mul(vv, 0.6), rough_s, 0.55)
        rough_s = T.op("ADD", rough_s, remap(noise(2.2, 3.0, offset=69.0), 0.3, 0.7, -0.07, 0.10))
    elif kind in ("gold", "trim"):
        plated = kind == "gold"
        # aged gold: nearly black in its hollows and on what faces down, brown round them and in cloudy patches, worn
        # bright along every crest and edge - it is the contrast that makes it metal at the game's size
        deep = hollows(T, 0.075, 0.60, 0.95)
        under = remap(nz, 0.15, -0.6, 0.0, 1.0)
        pat = mul(T.op("MAXIMUM", deep, mul(under, 0.6)), remap(noise(11.0, 3.0, offset=81.0), 0.25, 0.70, 0.6, 1.0))
        soft = hollows(T, 0.14, 0.58, 0.97)
        tar = mul(T.op("MAXIMUM", mul(soft, 0.95), remap(noise(5.5, 4.0, offset=85.0), 0.46, 0.70, 0.0, 0.25 if plated else 0.5)), (0.22 if plated else 0.36) * k)
        cur = mix(tar, cur, T.rgb(TARNISH))
        rough_s = mixf(tar, rough_s, 0.52)
        cur = mix(mul(pat, 0.82 * k), cur, T.rgb(PATINA))
        rough_s = mixf(mul(pat, 0.9), rough_s, 0.66)
        metal_s = mixf(mul(pat, 0.9), metal_s, 0.6)
        crest = mul(mul(edges(T, 0.014), remap(deep, 0.30, 0.0, 0.0, 1.0)), remap(noise(15.0, 3.0, offset=87.0), 0.25, 0.7, 0.5, 1.0))
        cur = mix(mul(crest, 0.90 * k), cur, T.rgb(WORN))
        rough_s = mixf(mul(crest, 0.9), rough_s, 0.16)
        metal_s = mixf(crest, metal_s, 1.0)
        # Discolouration around the rivets and dust streaks on the paler shields.
        bloom = remap(noise(13., 3., mapping=(1., .48, 1.21), offset=71.), .45, .68, 0., 1.)
        cur = mix(mul(bloom, (.34 if plated else .27) * k), cur, T.rgb(TARNISH))
        rough_s = mixf(mul(bloom, .52 * k), rough_s, .68)
        # beaten and brushed, not mirror-polished: fine streaks along the hull in the gloss
        rough_s = T.op("ADD", rough_s, remap(noise(60.0, 2.0, mapping=(1.0, 1.0, 0.08), offset=83.0), 0.3, 0.7, -0.07, 0.09))
        if plated:
            rivet, seam, _, on = plate_marks(T, name, kind)
            cur = mix(mul(seam, 0.85), cur, T.rgb(PATINA))
            ring_ = mul(remap(rivet, 0.0, 0.5, 0.0, 1.0), remap(rivet, 0.5, 1.0, 1.0, 0.0))
            cur = mix(mul(ring_, 0.42), cur, T.rgb(TARNISH))
            cur = mix(mul(remap(rivet, 0.6, 1.0, 0.0, 1.0), 0.28), cur, T.rgb(WORN))
            HEIGHT[name] = opf("ADD", opf("MULTIPLY", rivet, 0.055), opf("MULTIPLY", seam, -0.09))
    elif kind == "lacquer":
        # lacquer: a deep gloss that comes and goes, chips along the edges down to the bronze under it; on the bilge's
        # plates the gold inlay
        rough_s = T.op("ADD", rough_s, remap(noise(2.6, 3.0, offset=69.0), 0.3, 0.7, -0.06, 0.12))
        chip = mul(mul(edges(T, 0.012), remap(noise(40.0, 3.0, offset=89.0), 0.46, 0.60, 0.0, 1.0)), 0.75 * k)
        cur = mix(chip, cur, T.rgb((0.330, 0.240, 0.130)))
        rough_s = mixf(chip, rough_s, 0.5)
        metal_s = mixf(chip, metal_s, 0.8)
        rivet, seam, inlay, on = plate_marks(T, name, kind)
        worn_in = remap(noise(6.0, 3.0, offset=91.0), 0.30, 0.62, 0.45, 1.0)       # (the inlay is rubbed thin in places)
        g = mul(inlay, worn_in)
        cur = mix(g, cur, T.rgb(INLAY))
        rough_s = mixf(g, rough_s, 0.26)
        metal_s = mixf(g, metal_s, 1.0)
        cur = mix(mul(remap(rivet, 0.5, 1.0, 0.0, 1.0), 0.7), cur, T.rgb(TARNISH))
        metal_s = mixf(mul(rivet, 0.7), metal_s, 1.0)
        cur = mix(mul(seam, 0.9), cur, T.rgb((0.012, 0.014, 0.014)))
        HEIGHT[name] = opf("ADD", opf("ADD", opf("MULTIPLY", rivet, 0.06), opf("MULTIPLY", g, 0.035)), opf("MULTIPLY", seam, -0.08))
    elif kind == "bell":
        # the bells: the alloy tempered in bands by the heat - straw, purple, blue towards the mouth -, soot at the lip
        a = SH.bell_axis()
        d = _along(T, ctx, a, SH.W(SH.BLOCK_F, 0.0, 0.0))
        band = opf("FRACT", opf("ADD", opf("MULTIPLY", d, 0.42), opf("MULTIPLY", noise(8.0, 2.0, offset=93.0), 0.5)))
        cur = mix(mul(remap(opf("ABSOLUTE", opf("SUBTRACT", band, 0.5)), 0.0, 0.5, 0.75, 0.0), remap(d, 0.5, 4.5, 0.2, 1.0)), cur, T.rgb(HEAT))
        cur = mix(mul(remap(opf("ABSOLUTE", opf("SUBTRACT", band, 0.18)), 0.0, 0.14, 0.6, 0.0), 0.8), cur, T.rgb((0.560, 0.400, 0.170)))
        ribs = remap(opf("ABSOLUTE", opf("SUBTRACT", opf("FRACT", opf("MULTIPLY", d, 0.9)), 0.5)), 0.42, 0.5, 0.0, 1.0)
        HEIGHT[name] = opf("MULTIPLY", ribs, 0.05)
        lip = remap(d, 3.4, 5.4, 0.0, 1.0)
        cur = mix(mul(lip, 0.7), cur, T.rgb(SOOT_RGB))
        rough_s = mixf(lip, rough_s, 0.9)
        metal_s = mixf(lip, metal_s, 0.1)
    if kind in ("gold", "trim", "lacquer", "bell", "steel"):
        # the ship's own dirt: soot behind the nozzles, dust up the lower hull
        so = mul(ship_soot(T, ctx), 0.72 * k)
        cur = mix(so, cur, T.rgb(SOOT_RGB))
        rough_s = mixf(so, rough_s, 0.92)
        metal_s = mixf(so, metal_s, 0.1)
        if kind in ("lacquer", "gold", "trim"):
            du = mul(lower_dust(T, ctx), (0.42 if kind == "lacquer" else 0.2) * k)
            cur = mix(du, cur, T.rgb(VEIL))
            rough_s = mixf(du, rough_s, 0.9)
            metal_s = mixf(du, metal_s, 0.0)
    cur, rough_s, metal_s = dust_and_sand(T, name, kind, ctx, cur, rough_s, metal_s, k)
    if DAMAGED:
        cur, rough_s, metal_s = damage(T, name, kind, ctx, cur, rough_s, metal_s)
    return cur, rough_s, metal_s


def damage(T, name, kind, ctx, cur, rough_s, metal_s):
    """The damaged model's burns, over the dust (they are fresh): round every SCORCH point a ragged patch - burnt
    brown at its rim, soot black at its heart, matt; the gold blistered to its dark core there, cracks through the
    stone."""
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
    if kind in ("gold", "trim"):                               # blistered: flakes of the gold gone, the dark core under it
        chip = mul(remap(noise(26.0, 4.0, offset=135.0), 0.50, 0.56, 0.0, 1.0), remap(rim, 0.05, 0.5, 0.0, 1.0))
        cur = mix(mul(chip, 0.95), cur, T.rgb((0.150, 0.105, 0.070)))
        rough_s = mixf(chip, rough_s, 0.8)
        metal_s = mixf(chip, metal_s, 0.3)
    if kind in ("lacquer", "marble"):                          # (black on black shows nothing: pale ash lies round the burn's heart)
        ash = mul(mul(remap(rim, 0.0, 0.45, 0.0, 1.0), remap(heart, 0.15, 0.75, 1.0, 0.0)), remap(noise(18.0, 3.0, offset=137.0), 0.30, 0.66, 0.25, 1.0))
        cur = mix(mul(ash, 0.62), cur, T.rgb(ASH))
    else:
        cur = mix(mul(rim, 0.90 if kind not in ("gold", "trim") else 0.6), cur, T.rgb(BURNT))
    cur = mix(mul(heart, 0.94 if kind not in ("gold", "trim") else 0.75), cur, T.rgb(SOOT_RGB))
    rough_s = mixf(mul(rim, 0.9), rough_s, 0.95)
    metal_s = mixf(mul(rim, 0.8 if kind not in ("gold", "trim") else 0.5), metal_s, 0.05)
    if kind in ("sand", "rock"):                               # cracked through where it burnt
        vor = T.nodes.new("ShaderNodeTexVoronoi")
        vor.feature = "DISTANCE_TO_EDGE"
        vor.inputs["Scale"].default_value = 6.0
        T.links.new(T.geo.outputs["Position"], vor.inputs["Vector"])
        crack = mul(remap(vor.outputs["Distance"], 0.012, 0.05, 1.0, 0.0), remap(rim, 0.05, 0.45, 0.0, 1.0))
        cur = mix(crack, cur, T.rgb((0.070, 0.055, 0.040)))
    return cur, rough_s, metal_s


# ---- the bake: the drawn relief goes into the normal map (as reimagined_harkonnen_ram.py)

if not hasattr(RK, "_ip_aux0"):          # (several runs in one Blender - blender_batch.py: wrap the originals once)
    RK._ip_aux0, RK._ip_bake0, BC._ip_mat0 = RK.aux_sockets, RK.bake_reimagined, BC.RF.mat


def aux_sockets(pr, mat_id, bevel_r):
    """As reimagined_kit's - and for a material with drawn relief (HEIGHT: px) the "bevel normal", which the normal
    map is made of, is that normal bumped by the relief."""
    RK._ip_aux0(pr, mat_id, bevel_r)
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


def bake_reimagined(objs, size, surface, out_png_dir, det=None, samples=24):
    HEIGHT.clear()
    return RK._ip_bake0(objs, size, surface, out_png_dir, det, samples)


RK.aux_sockets = aux_sockets
RK.bake_reimagined = bake_reimagined


def uv_unwrap(objs, margin=0.0022):
    """As combat_tank_v3's (smart projection, a share of the atlas per material, packing) - but faces that carry
    their own layout ("own_uv": px, z = 1 - the hull's plates, each laid out flat with its edge folded out) keep it,
    at the scale the projection gave the other faces: one island a plate instead of five scraps."""
    # Thousands of small islands. Keep the final atlas margin a little under
    # three texels at the target size to leave space for the stone courses.
    margin = min(margin, .0013)
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=margin, scale_to_bounds=False)
    bpy.ops.object.mode_set(mode="OBJECT")
    n_own = 0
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
            scale = ratios[int(0.9 * (len(ratios) - 1))] if ratios else 1.0
        for poly in me.polygons:
            material = me.materials[poly.material_index].name
            k = V3.UV_SCALE.get(material, 1.)
            if material in ("hk_sand", "hk_sand_dk"):
                # The hidden faces of the plinth and the inside of the stepped
                # shell used to take as much space as the visible courses.
                nz = poly.normal.z
                if nz < -.8 or (nz > .95 and poly.area > .4):
                    k = .32
                elif .26 < nz < .71:
                    k = 2.45
                else:
                    k = 1.46
            if own is not None and own.data[poly.loop_start].vector.z > 0.5:
                n_own += 1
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
    log(f"  unwrap: {n_own} faces in their plates' own layouts")


V3.uv_unwrap = uv_unwrap


def _mat(name):
    """Without an atlas (--no-bake, --preview) the glass carries its emission in the material itself."""
    m = BC._ip_mat0(name)
    e = V2.EMIT.get(name)
    if PLAIN and e and max(e) > 0:
        b = m.node_tree.nodes.get("Principled BSDF")
        kk = max(e)
        b.inputs["Emission Color"].default_value = (e[0] / kk, e[1] / kk, e[2] / kk, 1.0)
        b.inputs["Emission Strength"].default_value = kk
    return m


BC.RF.mat = _mat

# ------------------------------------------------------------------------------------------------

_pl = SH.places()
_hd = _pl["heading"]
PREVIEW_VIEWS = ((_hd + 108.0, 26.0, 4.4, (_pl["ship"][0] * PX, _pl["ship"][1] * PX, 1.5)), (-90.0, 85.0, 5.4, (0.0, -0.5, 1.2)),
                 (_hd + 180.0 + 35.0, 16.0, 3.4, tuple(v * PX for v in _pl["engines"])), (_hd - 30.0, 22.0, 3.6, tuple(v * PX for v in _pl["nose"])),
                 (40.0, 28.0, 5.4, (0.0, -0.4, 1.2)))
REVIEW = dict(dist=9.0, target=(0.0, -0.5, 1.2), closeups=[])
# the close-ups of the review renders (imperial_palace_views.py --only ship): azimuth, elevation, distance (tiles), lens, the point looked at (model px)
CLOSEUPS = dict(
    nose=[_hd + 62.0, 20.0, 2.5, 70.0, _pl["nose"]],
    bridge=[_hd + 118.0, 24.0, 2.1, 70.0, _pl["bridge"]],
    engines=[_hd + 180.0 + 28.0, 18.0, 2.5, 70.0, _pl["engines"]],
    gear=[_hd + 100.0, 9.0, 2.7, 70.0, _pl["gear"]],
    fin=[_hd + 104.0, 16.0, 2.6, 70.0, _pl["fin"]],
    game_ship=[-90.0, 45.0, 4.3, 85.0, _pl["ship"]],
    deck=[_hd + 90.0, 62.0, 3.4, 70.0, [_pl["bridge"][0] - 6.0, _pl["bridge"][1], _pl["bridge"][2]]],
    damage=[_hd + 78.0, 30.0, 2.4, 70.0, list(SH.hull(HIT["f"], HIT["q"]))],
)

def pin_footprint(nodes):
    # Decimation can push the corner boulders a fraction of a unit outwards.
    # Both LODs must place every flag hinge and light on the same roof.
    main = nodes["main"]
    group = main.vertex_groups.get("lod_pins") or main.vertex_groups.new(name="lod_pins")
    pins = [v.index for v in main.data.vertices
            if abs(v.co.x) > 44. * PX or abs(v.co.y + 18.5 * PX) > 44. * PX]
    group.add(pins, 1., "REPLACE")


BC.setup(KEY, [("the pyramid", pyramid), ("the pad and the ship", ship), ("damage", wreck_pyramid), ("checks", check_plan)],
         col=COL, spec=SPEC, emit=EMIT, uv_scale=UV_SCALE, kind=KIND, wear=WEAR, grime_w=GRIME_W,
         NODES=NODES, REST=pin_footprint, ANCHOR_DOC=ANCHOR_DOC, SHELL_MATS=(), SHELL_STREAKS=None, FLUE_TOP=None, POLISH=("steel", "gold", "trim", "bell"),
         STAIN=STAIN, RUNOFF=RUNOFF, LOW=LOW, DUST=DUST, SAND=SAND, CAVITY=CAVITY, GRIME=GRIME, SURFACE_EXTRA=surface_extra,
         DETAIL=DETAIL, REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=8.6)
BC.WEATHERING, BC.MOTTLE = 3.0, 3.0                 # the Emperor barracks' level: a desert building (the rows above are written for it)
V3.DIRT["chip_light"] = (0.300, 0.310, 0.300)        # (the pass chips dark surfaces to this)


def write_places(out):
    """DIR/stats/KEY_places.json: where the review renders look."""
    os.makedirs(os.path.join(out, "stats"), exist_ok=True)
    d = dict(_pl, closeups=CLOSEUPS, plan=STATE.get("plan"), damaged=DAMAGED, hit=list(SH.hull(HIT["f"], HIT["q"])))
    json.dump(d, open(os.path.join(out, "stats", KEY + ("_damaged" if DAMAGED else "") + "_places.json"), "w"), indent=1)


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
        for sub_, a, b in (("models/building", KEY + ".glb", KEY + "_damaged.glb"), ("models/building", KEY + "_lod1.glb", KEY + "_damaged_lod1.glb"),
                           ("stats", KEY + ".json", KEY + "_damaged.json")):
            src = os.path.join(tmp, sub_, a)
            if os.path.exists(src):
                os.makedirs(os.path.join(out, sub_), exist_ok=True)
                shutil.move(src, os.path.join(out, sub_, b))
        shutil.rmtree(tmp, ignore_errors=True)
        log(f"the damaged variant: {os.path.join(out, 'models', 'building', KEY + '_damaged.glb')}")
    return out


if __name__ == "__main__":
    log("the Emperor's palace with its starship" + (", damaged" if DAMAGED else "") + ("" if COURSES else ", plain stone"))
    out = sys.argv[sys.argv.index("--out") + 1] if "--out" in sys.argv else None
    if DAMAGED:
        run_damaged()
    else:
        BC.main()
    if out:
        write_places(out)
