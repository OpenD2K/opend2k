"""Reimagined Ordos construction yard, redesign v2 - the wind trap recipe (docs/3d-models.md "Harkonnen and Ordos
refinery / construction yard v2"), the Ordos twin of reimagined_construction_yard_v2.py: the approved model EXACTLY as
it is, plus human-scale detail, real materials and lived-in dirt in the dress of the Ordos wind trap v2 (lacquered
brass, polished gold, dark bronze, teal enamel, teal glass orbs; fine joints, no spikes, no chimneys).

Nothing of the approved model is re-formed. Its parts are built by its own generator (ordos_construction_yard.py: the
ragged rock feet, the big lying gold drum with the house flank, the teal-black eye and the house cradle on its
machine block, the round assembly yard with the pale-gold berm, the bronze crane tower and gold boom, the brown C wing
round the two ribbed house plates, the pipe knob) and get the round-2 detail pass of the Reimagined pack
(reimagined_detail.py). What is new (all of it clear of the crane, ho_common.CraneKeep, and inside the approved plan):

  * wing: a teal service door with a lamp on a bronze step in its outer wall, a ladder up to its top, a railing along
    the top's south-east arc, the unit number `01`, the weather mast on its north end;
  * crane house: a teal door with a lamp, a ladder, a slim steam relief vent; an extractor (`fan_1`) on the wing's top;
  * yard: a railing along the berm's crest on the half away from the crane, a ladder up the berm from the south;
  * drum: an inspection ladder up its south-west flank to a small railed landing on the crest;
  * the free ground north of the wing: a COOLING PIT (a twelve-sided stone plinth with vents, a bronze drum with a gold
    rim, a big open fan - five pale gold blades with lit cyan tips over a glowing ring, under a three-spoke guard:
    `fan_0`, the moving part) and a brass control kiosk with a teal door and a lamp, a lamp post with a teal orb, cargo
    crates with teal bands, a pale gold pipe with a valve to the wing's knob;
  * the crane: a red lamp on its pivot (part of the crane node).
THE CRANE: nodes `crane`, `hook`, `load`, `glow` with the approved generator's parts, origins, rest pose and its 12 poses
(written as node poses for the pack: OUT/variants/).
Materials and dirt: building_common's surface pass at the Atreides yard v2's level (WEATHERING 1.6, MOTTLE 1.8) with
the Ordos wind trap's grime colours (dark tarnish, verdigris, warm dust), soot round the steam vent, grit, oil and
scorch marks on the yard's floor (SURFACE_EXTRA).

    blender -b --factory-startup --python tools/models/reimagined_construction_yard_ordos.py -- --out DIR [--work DIR]
        --lod 0.36 [--no-bake] [--bake-size 2048] [--weathering 1.6] [--mottle 1.8] [--preview DIR] [--tris]
    install: the glb + _lod1 into artpacks/models-reimagined/models/building/, OUT/variants/* into
             artpacks/models-reimagined/variants/

Everything is in ORIGINAL SPRITE PIXELS (1 px = 1/32 tile; x east, y north of the art's centre, z up).
Nothing is copied from the original art.
"""
import math
import os
import sys

from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import building_common as BC  # noqa: E402  (helpers, the surface / weathering pass, build, run)
import ordos_kit as OK  # noqa: E402  (the Ordos palette; orb)
import ordos_construction_yard as OY  # noqa: E402  (the approved model: parts, crane poses)
import reimagined_detail as RDT  # noqa: E402  (round 2's detail pass)
import ho_common as HC  # noqa: E402

K, PX = BC.K, BC.PX
beam, tube, obox, polar = BC.beam, BC.tube, BC.obox, BC.polar
P = OY.P

KEY = "ORDOS_CONSTRUCTION_YARD"

NODES = dict(
    main="everything that does not move",
    crane="the boom on its tower (origin = the pivot): turned by the poses",
    hook="cable and hook (origin = the boom tip at rest): moved / stretched by the poses",
    load="the load on the hook (hidden at rest)",
    glow="the assembly glow in the yard (hidden at rest)",
    fan_0="the big open fan of the cooling pit north of the wing (the moving part)",
    fan_1="the extractor on the wing's top (north-east)",
    vane="the wind vane on the weather mast (the wing's north end)",
    anemometer="the cup anemometer on the mast's arm",
)
ANCHOR_DOC = dict(
    fx_light_0="the drum's eye, unchanged", fx_light_1="the lamp over the wing's door", fx_light_2="over the crane house's door",
    fx_light_3="over the kiosk's door", fx_light_4="the lamp post by the cooling pit",
    fx_vent_0="the cooling pit's fan", fx_vent_1="the wing's extractor", fx_smoke_0="the steam relief vent",
    fx_beacon_0="the red beacon on the weather mast", fx_beacon_1="the red lamp on the crane's pivot",
)

STEAM = [0.0, 0.0, 0.0]
# the crane (OY.POSES: the boom turns from its rest direction (-54 deg) clockwise to -50 deg off it and back past it to
# +14): the whole swing about the pivot with the head's and the load's width, the boom's underside at the post / the
# tip, its reach; above 10 px only the head - 3 deg narrower at the high end
KEEP = HC.CraneKeep(P["crane_pivot"][:2], (-112.0, -34.0), 21.4, 16.0, 27.2, ring=7.0, ring_top=4.0)
PROBE = None
PROBE_MAIN = None                    # (roof heights under the boom: without the crane node)


def keep(objs, label, origin=(0.0, 0.0, 0.0)):
    return KEEP(objs, label, origin)


# ------------------------------------------------------------------------------------------------
# Palette, dirt

COL = dict(
    door=(0.150, 0.300, 0.270), door_fr=(0.780, 0.640, 0.400), rail=(0.640, 0.520, 0.320), rd_rail=(0.640, 0.520, 0.320),
    stencil_lt=(0.230, 0.160, 0.090), blade=(0.990, 0.850, 0.500),
    o_pale=(0.990, 0.890, 0.580), o_tip=(0.060, 0.330, 0.330), o_ring=(0.045, 0.250, 0.260), o_plinth=(0.300, 0.215, 0.125),
    o_kiosk=(0.820, 0.555, 0.240), crate=(0.560, 0.470, 0.330), crate_dk=(0.150, 0.300, 0.270), grating=(0.520, 0.400, 0.240),
)
SPEC = dict(door=(0.2, 0.42, "paint"), door_fr=(0.6, 0.36, "steel"), rail=(0.1, 0.5, "rail"), rd_rail=(0.1, 0.5, "rail"),
            stencil_lt=(0.0, 0.55, "paint"), blade=(0.45, 0.28, "steel"), o_pale=(0.30, 0.34, "steel"), o_tip=(0.0, 0.14, "glass"),
            o_ring=(0.0, 0.2, "glass"), o_plinth=(0.0, 0.80, "paint"), o_kiosk=(0.2, 0.44, "paint"), crate=(0.0, 0.75, "paint"),
            crate_dk=(0.2, 0.45, "paint"), grating=(0.3, 0.55, "paint"))
EMIT = dict(o_tip=(0.04, 0.26, 0.26), o_ring=(0.022, 0.15, 0.15))
UV_SCALE = dict(o_tip=0.6, o_ring=0.5, o_plinth=0.7)
KIND = {k: "brass" for k in ("roof", "roof2", "wall", "o_kiosk")}
KIND.update(glow_dk="glass")
WEAR = dict(brass=(0.050, 0.38, 0.34, 0.60, 0.45, 0.06, 0.28, 0.22, 0.38, 0.50),
            rail=(0.030, 0.10, 0.06, 0.08, 0.20, 0.10, 0.10, 0.00, 0.10, 0.30))
GRIME_W = dict(brass=(0.80, 0.55, 0.50, 0.80, 0.75, 0.45), rail=(0.20, 0.00, 0.25, 0.50, 0.00, 0.00))
MAT_GRIME = dict(white=0.7, gold=0.7)
STAIN = (0.215, 0.165, 0.100)
RUNOFF = (0.300, 0.220, 0.130)
RUST = (0.350, 0.650, 0.550)
RUST_DK = (0.250, 0.330, 0.270)
LOW = (0.600, 0.500, 0.360)
SOOT = (0.130, 0.105, 0.080)
CAVITY = (0.105, 0.078, 0.050)
DUST = (0.800, 0.670, 0.440)
SAND = (0.700, 0.585, 0.400)
GRIT = (0.260, 0.190, 0.110)
OIL = (0.110, 0.090, 0.070)
SCORCH = (0.075, 0.066, 0.058)


def yard_stains(T, name, kind, ctx, cur, rough_s, metal_s, W):
    """SURFACE_EXTRA: grit everywhere; oil on the assembly yard's floor and round its hub, a scorched arc where the
    glow burns (reimagined_construction_yard_v2.yard_stains on this yard)."""
    if kind in ("glass", "rail") or name.startswith("HOUSE"):
        return cur, rough_s, metal_s
    nodes, links = T.nodes, T.links
    ci, ri = P["yard"], P["yard_r"] + 1.0
    grit = T.mul(T.remap(T.noise(38.0, 3.0, offset=71.0), 0.50, 0.64, 0.0, 1.0), T.remap(T.noise(6.0, 3.0, offset=73.0), 0.30, 0.70, 0.30, 1.0))
    cur = T.mix(T.mul(grit, min(0.5, 0.24 * W * BC.MAT_GRIME.get(name, 1.0))), cur, T.rgb(GRIT))
    mp = nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (1.0, 1.0, 0.0)
    links.new(T.geo.outputs["Position"], mp.inputs["Vector"])
    d = nodes.new("ShaderNodeVectorMath")
    d.operation = "DISTANCE"
    links.new(mp.outputs[0], d.inputs[0])
    d.inputs[1].default_value = (ci[0] * PX, ci[1] * PX, 0.0)
    r = d.outputs["Value"]
    inside = T.remap(r, (ri + 0.3) * PX, (ri - 0.6) * PX, 0.0, 1.0)
    z = ctx["pos"].outputs["Z"]
    floor = T.mul(inside, T.remap(z, 4.6 * PX, 3.2 * PX, 0.0, 1.0))
    oil = T.mul(T.remap(T.noise(7.5, 4.0, offset=61.0), 0.42, 0.60, 0.0, 1.0), T.remap(T.noise(23.0, 3.0, offset=63.0), 0.30, 0.70, 0.5, 1.0))
    oil = T.op("MAXIMUM", oil, T.mul(T.remap(r, 6.5 * PX, 3.0 * PX, 0.0, 1.0), 0.7))
    f_oil = T.mul(T.mul(floor, oil), min(0.75, 0.40 * W))
    q = nodes.new("ShaderNodeVectorMath")
    q.operation = "DISTANCE"
    links.new(mp.outputs[0], q.inputs[0])
    g = polar(ci, ri - 2.5, 250.0)                         # (the glow arcs burn along the south-west wall)
    q.inputs[1].default_value = (g[0] * PX, g[1] * PX, 0.0)
    arc = T.mul(T.remap(q.outputs["Value"], 12.0 * PX, 3.0 * PX, 0.0, 1.0), T.remap(r, (ri - 7.0) * PX, (ri - 2.0) * PX, 0.0, 1.0))
    arc = T.mul(T.mul(arc, inside), T.remap(z, 7.5 * PX, 3.6 * PX, 0.0, 1.0))
    f_sc = T.mul(T.mul(arc, T.remap(T.noise(12.0, 3.0, offset=67.0), 0.25, 0.70, 0.45, 1.0)), min(0.7, 0.34 * W))
    cur = T.mix(f_oil, cur, T.rgb(OIL))
    cur = T.mix(f_sc, cur, T.rgb(SCORCH))
    f = T.op("MAXIMUM", f_oil, f_sc)
    return cur, T.mixf(f_oil, T.mixf(f_sc, rough_s, 0.92), 0.55), T.mixf(f, metal_s, 0.0)


# ------------------------------------------------------------------------------------------------
# The approved model with the round-2 detail pass


def approved(main, moving, anchors):
    global PROBE, PROBE_MAIN
    RDT.tag_helpers(K)
    RDT.install("building", 34000, skip_nodes=("glow", "load", "hook"))
    built = OY.build(False)
    nodes = built["nodes"]
    for name in ("main", "crane"):
        added, tris = RDT.detail(nodes[name], RDT.STATE["profile"], RDT.STATE["budget"] - RDT.STATE["used"], name)
        RDT.STATE["used"] += tris
        nodes[name] += added
    RDT.uninstall()
    PROBE = HC.Probe(nodes["main"] + nodes["crane"])
    PROBE_MAIN = HC.Probe(nodes["main"])
    KEEP.bounds = HC.plan_bounds(nodes["main"] + nodes["crane"])
    cp = P["crane_pivot"]
    zb = PROBE.top(cp[0], cp[1])
    nodes["crane"].append(K.cyl("pivot_beacon_s", cp[:2], 0.4, zb - 0.1, zb + 0.4, "bronze_dk", 8))
    nodes["crane"].append(K.ball("pivot_beacon", (cp[0], cp[1], zb + 0.7), 0.45, "red", 8))
    anchors.append(("fx_beacon_1", (cp[0], cp[1], zb + 0.7), 0.4))
    main.extend(nodes["main"])
    for name in ("crane", "hook", "load", "glow"):
        moving.append((nodes[name], name, built["origins"][name], "fixed"))
    anchors.extend(built["anchors"])


# ------------------------------------------------------------------------------------------------
# The wing (a C round the house plates: outer wall r1, top at wing_h + 1)


def wing(main, moving, anchors):
    out = []
    wc, r1, wh = P["wing"], P["wing_r1"], P["wing_h"]
    a = -37.0                                             # between two ribs, facing the camera
    z0 = 3.2                                              # (above the rock skirt round the wing)
    pf = polar(wc, r1 + 0.6, a)
    out.append(obox("wing_stoop", polar(wc, r1 + 2.0, a), a + 90.0, 2.4, 1.6, 0.0, z0, "bronze_dk", 0.1))
    out.append(obox("wing_stoop_top", polar(wc, r1 + 2.0, a), a + 90.0, 2.5, 1.7, z0 - 0.3, z0 + 0.02, "grating"))
    lamp = HC.wall_door(out, PROBE, "wing_door", pf, a, z0, "o_kiosk", w=2.4, h=4.4)
    import bpy
    for o in [o for o in out if o.name == "wing_door_step" or o.name.startswith("wing_door_hz")]:   # (it stands on the stoop)
        out.remove(o)
        bpy.data.objects.remove(o)
    anchors.append(("fx_light_1", lamp, 0.6))
    HC.number(out, "wing_num", HC.Round(wc, -57.5, r1 + 0.1, 8.0), "01", w=1.15, h=1.9, lift=0.35)
    # a ladder up the outer wall between two ribs, grab rails onto the top; a railing along the top's south-east arc
    la = -15.0
    zt = PROBE.top(*polar(wc, r1 - 2.0, la))
    prof = [(r1 + 2.6, 0.15), (r1 + 1.5, 3.8), (r1 + 1.3, zt + 0.35)]
    HC.round_ladder(out, "wing_ladder", wc, la, prof, half_deg=1.8, stand=[(r1 - 0.2, r1 + 1.4, 6.0)])
    for s in (-1, 1):
        aa = la + s * 1.8
        pts = [polar(wc, r1 + 1.3, aa, zt + 0.35), polar(wc, r1 + 1.3, aa, zt + 2.0), polar(wc, r1 - 1.6, aa, zt + 2.0), polar(wc, r1 - 1.6, aa, zt)]
        for k, (p0, p1) in enumerate(zip(pts[:-1], pts[1:])):
            out.append(beam(f"wing_ladder_grab{s}_{k}", p0, p1, 0.24, 0.24, "rail"))
    BC.railing(out, "wing_rail", [polar(wc, r1 - 1.4, b, zt) for b in range(-92, -21, 10)], 1.9, step=2.8)
    # an extractor fan on the wing's top (north-east)
    fp, zf = PROBE.spot([polar(wc, (P["wing_r0"] + r1) / 2, b) for b in (40.0, 30.0, 50.0, 20.0, 60.0)], 2.3, "extractor")
    HC.fan(out, moving, anchors, "wing_fan", fp, zf, "fan_1", 1, keep, r=1.5, cowl="gold", base="bronze_dk", guard="bronze_dk", tip_mat="o_tip")
    # the weather mast on the wing's north end
    m = polar(wc, (P["wing_r0"] + r1) / 2, 92.0)
    zm = PROBE.top(*m)
    HC.weather_mast(out, moving, anchors, (m[0], m[1], zm), zm + 11.0, BC.unit(2.0))
    main.extend(keep(out, "wing"))


# ------------------------------------------------------------------------------------------------
# The crane house (block at the tower's foot, turned 40 deg; the second block with the gold dome south of it)


def crane_house(main, moving, anchors):
    out = []
    cp = P["crane_pivot"]
    hc, ha = (cp[0] + 1.0, cp[1] + 1.0), 40.0
    ux, uy = BC.unit(ha)
    nx, ny = BC.unit(ha - 90.0)                           # its south-east face
    c = (hc[0] + nx * 5.5 - ux * 2.6, hc[1] + ny * 5.5 - uy * 2.6)
    lamp = HC.wall_door(out, PROBE, "ch_door", c, ha - 90.0, 0.0, "o_kiosk", w=2.4, h=4.6)
    anchors.append(("fx_light_2", lamp, 0.6))
    lc = (hc[0] + nx * 5.5 + ux * 4.0, hc[1] + ny * 5.5 + uy * 4.0)          # (the far end from the post and its cap)
    zr = PROBE_MAIN.top(hc[0] + nx * 3.0 + ux * 4.0, hc[1] + ny * 3.0 + uy * 4.0)
    HC.wall_ladder(out, PROBE, "ch_ladder", lc, ha - 90.0, 0.15, zr, grab_in=1.3)
    e, ze = PROBE_MAIN.spot([(hc[0] + ux * t + nx * s, hc[1] + uy * t + ny * s) for t in (5.0, -5.0, 4.0) for s in (-4.0, 4.0, 3.0)], 0.8, "steam vent")
    STEAM[:] = [e[0], e[1], ze + 4.2]
    out.append(K.cyl("ch_vent_foot", e, 0.8, ze - 0.1, ze + 0.5, "bronze_dk", 10))
    out.append(tube("ch_vent", (e[0], e[1], ze), (e[0], e[1], ze + 3.8), 0.35, "o_pale", 8))
    out.append(K.cyl("ch_vent_cap", e, 0.6, ze + 3.8, ze + 4.2, "gold", 10, 0.3))
    anchors.append(("fx_smoke_0", (e[0], e[1], ze + 4.3), 0.3))
    main.extend(keep(out, "crane house"))


# ------------------------------------------------------------------------------------------------
# The assembly yard's berm, the drum


def yard(main, moving, anchors):
    out = []
    gc, gr, br, bh = P["yard"], P["yard_r"], P["berm_r"], P["berm_h"]
    zc = bh + 0.8
    BC.railing(out, "berm_rail", [polar(gc, gr + 1.6, a, zc) for a in range(198, 344, 12)], 1.9, step=2.8)
    a = 268.0
    prof = [(br + 2.2, 0.15), (br + 0.4, bh - 0.5), (br - 0.6, zc + 0.35)]
    HC.round_ladder(out, "berm_ladder", gc, a, prof, half_deg=1.8)
    for s in (-1, 1):
        aa = a + s * 1.8
        pts = [polar(gc, br - 0.6, aa, zc + 0.35), polar(gc, br - 0.6, aa, zc + 2.0), polar(gc, br - 3.0, aa, zc + 2.0), polar(gc, br - 3.0, aa, zc)]
        for k, (p0, p1) in enumerate(zip(pts[:-1], pts[1:])):
            out.append(beam(f"berm_ladder_grab{s}_{k}", p0, p1, 0.24, 0.24, "rail"))
    HC.crate(out, "crate0", (14.4, -8.6), 20.0, 1.3, 1.1, 2.2)
    HC.crate(out, "crate1", (16.8, -7.2), 50.0, 1.0, 0.9, 1.7)
    main.extend(keep(out, "yard"))


def drum(main, moving, anchors):
    out = []
    a, b, r = Vector(P["drum_a"]), Vector(P["drum_b"]), P["drum_r"]
    d = (b - a).normalized()
    side = d.cross(Vector((0.0, 0.0, 1.0))).normalized()
    up = side.cross(d)
    if up.z < 0:
        up = -up
    ln = (b - a).length
    t0 = 0.59                                             # between two hoops

    def at(t, psi, rr):
        return tuple(a + (b - a) * t + side * (rr * math.cos(math.radians(psi))) + up * (rr * math.sin(math.radians(psi))))
    psis = [-28.0, -10.0, 8.0, 26.0, 44.0, 62.0, 78.0]
    BC.ladder(out, "drum_ladder", [at(t0 - 0.75 / ln, p, r + 1.3) for p in psis], [at(t0 + 0.75 / ln, p, r + 1.3) for p in psis])
    for k, p in enumerate((-18.0, 30.0)):
        for s in (-1, 1):
            out.append(beam(f"drum_ladder_st{k}{s}", at(t0 + s * 0.75 / ln, p, r + 0.3), at(t0 + s * 0.75 / ln, p, r + 1.3), 0.2, 0.2, "rail"))
    hl = 2.2 / ln
    pts = [at(t0 - hl, 79.0, r + 0.8), at(t0 + hl, 79.0, r + 0.8), at(t0 + hl, 101.0, r + 0.8), at(t0 - hl, 101.0, r + 0.8)]
    zt = max(p[2] for p in pts) + 0.1
    import bmesh
    bm = bmesh.new()
    BC.rings_solid(bm, [[(p[0], p[1], zt - 0.3) for p in pts], [(p[0], p[1], zt) for p in pts]])
    out.append(BC.new_obj("drum_landing", bm, "grating"))
    c = [(p[0], p[1], zt) for p in pts]
    BC.railing(out, "drum_rail", [c[0], c[3], c[2], c[1]], 1.9, step=2.4)
    main.extend(keep(out, "drum"))


# ------------------------------------------------------------------------------------------------
# The free ground north of the wing: the cooling pit and the kiosk


def pit(main, moving, anchors):
    out = []
    x0, x1, y0, y1 = 17.4, 40.6, 46.2, 60.2
    HC.slab(out, "slab", x0, x1, y0, y1, material="grey")
    pc, pr = (32.6, 53.4), 5.6
    out.append(K.cyl("pit_plinth", pc, pr, 0.9, 3.6, "o_plinth", 12, pr - 0.3))
    for k in range(4):
        a = -135.0 + 30.0 * k
        out.extend(K.vent(f"pit_vent{k}", polar(pc, pr - 0.25, a), a + 90.0, 1.0, 1.6, 2.9, 0.25, 2, "bronze_dk"))
    out.append(K.lathe_loop("pit_drum", pc, [(3.6, 3.6), (4.2, 3.6), (4.2, 5.8), (3.6, 5.8)], "bronze", 24))
    out.append(K.lathe_loop("pit_rim", pc, [(3.5, 5.7), (4.45, 5.7), (4.45, 6.2), (3.5, 6.2)], "gold", 24))
    out.append(K.cyl("pit_well", pc, 3.6, 3.5, 3.65, "duct_dk", 24))
    out.append(K.lathe_loop("pit_ring", pc, [(1.2, 3.65), (2.9, 3.65), (2.9, 3.8), (1.2, 3.8)], "o_ring", 24))
    for k in range(3):
        a = 90.0 + 120.0 * k
        out.append(beam(f"pit_guard{k}", (pc[0], pc[1], 6.15), polar(pc, 4.0, a, 6.15), 0.3, 0.22, "bronze_dk"))
    out.append(K.cyl("pit_guard_hub", pc, 0.6, 6.0, 6.35, "gold", 10))
    parts = BC.rotor("fan_0", 5, 0.45, 3.3, 1.0, 1.6, 0.14, 22.0, "blade", hub=(0.6, -0.1, 0.15, 0.4), tips=0.7, tip_mat="o_tip")
    origin = (pc[0], pc[1], 4.6)
    keep(parts, "fan_0", origin)
    moving.append((parts, "fan_0", origin, (0, 0, 1)))
    anchors.append(("fx_vent_0", (pc[0], pc[1], 5.6), 0.5))
    kx0, kx1, ky0, ky1, kz = 19.2, 24.0, 50.6, 56.8, 8.0
    out.append(K.box("kiosk", kx0, kx1, ky0, ky1, 0.9, kz, "o_kiosk", 0.2, 0.97))
    out.append(K.box("kiosk_lid", kx0 - 0.25, kx1 + 0.25, ky0 - 0.25, ky1 + 0.25, kz, kz + 0.55, "gold", 0.15))
    for k, (x, y) in enumerate(((kx0, ky0), (kx1, ky0), (kx0, ky1), (kx1, ky1))):
        out.append(K.box(f"kiosk_pil{k}", x - 0.4, x + 0.4, y - 0.4, y + 0.4, 0.9, kz + 0.2, "bronze_dk", 0.1))
    lamp = BC.door(out, "ks_door", (21.6, ky0), -90.0, 0.9, 2.3, 4.8)
    anchors.append(("fx_light_3", lamp, 0.6))
    out.extend(K.vent("ks_vent", (kx1, 54.4), 90.0, 1.0, 3.0, 5.6, 0.25, 3, "bronze_dk"))
    out.extend(OK.orb("ks_orb", (kx0 + 1.4, ky1 - 1.4, kz + 0.55 + 0.9), 0.9))
    # the pale gold pipe from the pit to the wing's knob, a valve with a red hand wheel
    pa, pb = (37.2, 50.4, 3.0), (43.0, 47.4, 3.0)
    BC.flanged_pipe(out, "pit_pipe", [pa, pb], 0.8, "o_pale", flange="bronze_dk")
    v = (39.6, 49.2)
    out.append(K.cyl("pit_valve", v, 1.3, 1.7, 4.3, "bronze", 10))
    BC.handwheel(out, "pit_valve_w", v, 5.3, 1.1)
    HC.lamp_post(out, anchors, "post", (26.6, 47.6), 0.9, 7.4, "fx_light_4", material="bronze")
    HC.crate(out, "slab_crate0", (25.6, 58.2), 0.0, 1.3, 1.0, 2.2, 0.9)
    HC.crate(out, "slab_crate1", (28.6, 58.6), 15.0, 1.0, 0.9, 1.7, 0.9)
    main.extend(keep(out, "cooling pit"))


# ------------------------------------------------------------------------------------------------

REVIEW = dict(dist=9.0, target=(0.0, 0.6, 0.45),
              closeups=[("closeup_yard", -70, 30, 5.2, 70, (-0.4, 0.2, 0.5)), ("closeup_wing", -50, 34, 5.0, 70, (0.7, 0.5, 0.3)),
                        ("closeup_game", -90, 50, 8.0, 60, (0.0, 0.6, 0.4))])
PREVIEW_VIEWS = ((-70, 30, 5.2, (-0.4, 0.2, 0.5)), (-50, 34, 5.0, (0.7, 0.5, 0.3)), (-90, 55, 7.5, (0.0, 0.6, 0.3)),
                 (-60, 35, 3.6, (0.9, 1.7, 0.2)), (-140, 28, 3.6, (-1.1, 1.2, 0.3)))

BC.setup(KEY, [("the approved model", approved), ("wing", wing), ("crane house", crane_house), ("yard", yard), ("drum", drum),
               ("cooling pit", pit)],
         col=COL, spec=SPEC, emit=EMIT, uv_scale=UV_SCALE, kind=KIND, wear=WEAR, grime_w=GRIME_W, POLISH=("steel", "brass"),
         NODES=NODES, ANCHOR_DOC=ANCHOR_DOC, FLUE_TOP=STEAM, SHELL_MATS=(), SHELL_STREAKS=None, MAT_GRIME=MAT_GRIME,
         STAIN=STAIN, RUNOFF=RUNOFF, RUST=RUST, RUST_DK=RUST_DK, LOW=LOW, SOOT=SOOT, CAVITY=CAVITY, DUST=DUST, SAND=SAND,
         SURFACE_EXTRA=yard_stains, REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=8.0,
         DETAIL=dict(panel_keep=0.0, rivet_keep=0.0, bevel_r=0.016, house_uv=0.6, ao_distance=0.3, dent=0.16, wear=0.4),
         REST=OY.rest, POSES=OY.POSES, POSE_SPEC=dict(anim_frames=OY.ANIM))

BC.WEATHERING, BC.MOTTLE = 1.6, 1.8

if __name__ == "__main__":
    BC.main()
