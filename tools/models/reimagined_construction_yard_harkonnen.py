"""Reimagined Harkonnen construction yard, redesign v2 - the wind trap recipe (docs/3d-models.md "Harkonnen and Ordos
refinery / construction yard v2"), the Harkonnen twin of reimagined_construction_yard_v2.py: the approved model EXACTLY
as it is, plus human-scale detail, real materials and lived-in dirt in the dress of the Harkonnen wind trap v2.

Nothing of the approved model is re-formed. Its parts are built by its own generator (harkonnen_construction_yard.py:
the Atreides yard's layout in the Harkonnen dress - the blackened drum with the pale glints and the house collar on
its machine block, the round walled yard with the concrete berm, the crane house and grey boom, the black armour wing
with the two house panels and the conveyor, the dark dish, the gate, the two tall brown chimneys behind the drum) and
get the round-2 detail pass of the Reimagined pack (reimagined_detail.py: plates, ledges, sidings, hatches, rails, as on
the Atreides yard). What is new (all of it clear of the crane, ho_common.CraneKeep, and inside the approved plan):

  * wing: an armoured door with a lamp in the ledge's south-west face and a ladder up to the deck, a railing round the
    deck, black spikes along the deck's outer corner, a ladder up the conveyor wall and the unit number `01`, the
    weather mast on the conveyor's end block, oil drums and crates in the forecourt;
  * crane house: an armoured door with a lamp, a ladder, a roof extractor (`fan_1`), the crane engine's exhaust stack;
  * yard: a railing along the berm's inner edge on the half away from the crane, a ladder up the berm, drums and a
    crate by the west box;
  * drum: an inspection ladder up its south-west flank to a small railed landing on the crest;
  * the two chimneys: rungs up the tall one, a red lamp on its rim, a tie between them;
  * the free north-east corner behind the dish: a PUMP BUNKER on a slab with hazard edges (battered plating, corner
    straps, an armoured door with a lamp, a railed roof, a red dome lamp) with a big extractor fan in a round cowl
    (`fan_0`: the moving part seen at the default zoom), a lamp post, drums, the unit number `02`;
  * the crane: a red lamp on its pivot (part of the crane node: it does not move when the crane turns).
THE CRANE: nodes `crane`, `hook`, `load`, `glow` with the approved generator's parts, origins, rest pose and its 12 poses
(written as node poses for the pack: OUT/variants/ - the main pack's variants do not fit a model with more nodes).
Materials and dirt: building_common's surface pass at the Atreides yard v2's level (WEATHERING 1.6, MOTTLE 1.8) with
the Harkonnen wind trap's grime colours for dark metal, soot round the chimney tops and the exhaust, grit everywhere,
oil and scorch marks on the yard's floor (SURFACE_EXTRA, as on the Atreides yard).

    blender -b --factory-startup --python tools/models/reimagined_construction_yard_harkonnen.py -- --out DIR [--work DIR]
        --lod 0.36 [--no-bake] [--bake-size 2048] [--weathering 1.6] [--mottle 1.8] [--preview DIR] [--tris]
    install: the glb + _lod1 into artpacks/models-reimagined/models/building/, OUT/variants/* into
             artpacks/models-reimagined/variants/ (wind_trap_check/install.sh DIR PACK HARKONNEN_CONSTRUCTION_YARD)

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
import harkonnen_kit as HK  # noqa: E402  (the Harkonnen palette; puts the frozen Atreides generators first on the path)
import harkonnen_construction_yard as HY  # noqa: E402  (the approved model)
import reimagined_detail as RDT  # noqa: E402  (round 2's detail pass)
import ho_common as HC  # noqa: E402

K, PX = BC.K, BC.PX
beam, tube, obox, polar = BC.beam, BC.tube, BC.obox, BC.polar
P = HY.P
A = HY.A                             # the (frozen) Atreides yard generator the Harkonnen one re-dresses: poses, rest

KEY = "HARKONNEN_CONSTRUCTION_YARD"

NODES = dict(
    main="everything that does not move",
    crane="the boom on its post (origin = the pivot): turned by the poses",
    hook="cable and hook (origin = the boom tip at rest): moved / stretched by the poses",
    load="the load on the hook (hidden at rest)",
    glow="the assembly glow in the yard (hidden at rest)",
    fan_0="the big extractor fan on the pump bunker in the north-east corner (the one seen at the default zoom)",
    fan_1="the extractor on the crane house's roof",
    vane="the wind vane on the weather mast (the conveyor's end block)",
    anemometer="the cup anemometer on the mast's arm",
)
ANCHOR_DOC = dict(
    fx_light_0="the lamps at the gate, unchanged", fx_light_1="the lamp on the wing's south corner, unchanged",
    fx_flue_0="..1: the two chimney tops, unchanged", fx_light_2="the lamp over the door in the wing's ledge",
    fx_light_3="over the crane house's door", fx_light_4="over the bunker's door", fx_light_5="the lamp post by the bunker",
    fx_vent_0="the bunker's big fan", fx_vent_1="the crane house's extractor", fx_smoke_0="the crane engine's exhaust stack",
    fx_beacon_0="the red beacon on the weather mast", fx_beacon_1="the red lamp on the crane's pivot",
    fx_beacon_2="the red lamp on the tall chimney's rim",
)

EXHAUST = [0.0, 0.0, 0.0]


class Frame:
    """A block's own axes: t along ang (deg), s to its left."""

    def __init__(self, c, ang):
        self.c, self.ang = c, ang
        self.u, self.n = BC.unit(ang), BC.unit(ang + 90.0)

    def at(self, t, s, z=None):
        p = (self.c[0] + self.u[0] * t + self.n[0] * s, self.c[1] + self.u[1] * t + self.n[1] * s)
        return p if z is None else (p[0], p[1], z)


WING = Frame(P["wing_c"], P["wing_ang"])
CH = Frame((P["crane_pivot"][0] + 1.0, P["crane_pivot"][1] - 9.0), -50.0)      # the crane house (as the Atreides yard v2)
WA = P["wing_ang"]

# the crane (A.POSES: the boom turns from its rest direction clockwise by up to 62 deg): as the Atreides yard v2
KEEP = HC.CraneKeep(P["crane_pivot"][:2], (-128.0, -48.0), 24.3, 16.9, 29.1, ring=7.1, ring_top=4.0)
PROBE = None


def keep(objs, label, origin=(0.0, 0.0, 0.0)):
    return KEEP(objs, label, origin)


# ------------------------------------------------------------------------------------------------
# Palette, dirt

COL = dict(
    door=(0.250, 0.235, 0.230), door_fr=(0.520, 0.500, 0.470), rail=(0.560, 0.540, 0.500), rd_rail=(0.560, 0.540, 0.500),
    stencil_lt=(0.760, 0.720, 0.640), red_p=(0.850, 0.640, 0.130),
    h_bunker=(0.420, 0.385, 0.360), h_bunker_dk=(0.310, 0.285, 0.270), h_strap=(0.215, 0.200, 0.195),
    barrel=(0.280, 0.270, 0.260), crate=(0.420, 0.360, 0.290), crate_dk=(0.250, 0.210, 0.170), grating=(0.450, 0.440, 0.420),
)
SPEC = dict(door=(0.1, 0.5, "paint"), door_fr=(0.7, 0.38, "steel"), rail=(0.1, 0.5, "rail"), rd_rail=(0.1, 0.5, "rail"),
            stencil_lt=(0.0, 0.55, "paint"), red_p=(0.0, 0.45, "paint"), h_bunker=(0.0, 0.60, "paint"),
            h_bunker_dk=(0.0, 0.62, "paint"), h_strap=(0.3, 0.6, "dark"), barrel=(0.0, 0.5, "paint"), crate=(0.0, 0.75, "paint"),
            crate_dk=(0.0, 0.8, "paint"), grating=(0.3, 0.55, "paint"),
            # the armour as on the Harkonnen wind trap v2 (metallic 0.25): at the kit's 0.55-0.6 the PBR shader's sky
            # reflection turned the drum and the conveyor pale grey (first build) - dark paint over steel reads darker
            hk_shell=(0.25, 0.46, "paint"), hk_plate=(0.25, 0.45, "paint"), roof=(0.25, 0.46, "paint"),
            roof2=(0.25, 0.50, "paint"), stone=(0.15, 0.55, "paint"), stone_dk=(0.15, 0.58, "paint"))
UV_SCALE = dict(h_strap=0.6)
KIND = dict(glow_dk="glass")
#            mottle film  soft  cavity wear chips grime streak dust  sand
# Dark steel stays dark (the brief: "heavy, dark-steel"): the shared rows' dust film, top dust and blown sand suit cream
# paint and turned the first build's gun-metal pale grey; here they are low (as the Atreides yard v2 did for its browns)
# and the dirt is the dark kind - stains, run-off, grime at the foot.
#                 mottle film  soft  cavity wear chips grime streak dust  sand
DARK_WEAR = dict(paint=(0.100, 0.10, 0.36, 0.60, 0.35, 0.20, 0.30, 0.26, 0.10, 0.28),
                 steel=(0.090, 0.05, 0.35, 0.60, 0.50, 0.00, 0.28, 0.14, 0.05, 0.22),
                 dark=(0.040, 0.00, 0.10, 0.40, 0.00, 0.00, 0.00, 0.00, 0.06, 0.12))
#                    blotch run-off low  soot  rust  recess sand
DARK_GRIME_W = dict(paint=(0.85, 0.55, 0.55, 0.80, 0.75, 0.18), steel=(0.75, 0.32, 0.45, 0.80, 0.00, 0.10))
WEAR = dict(rail=(0.030, 0.10, 0.06, 0.08, 0.20, 0.10, 0.10, 0.00, 0.10, 0.30), **DARK_WEAR)
GRIME_W = dict(rail=(0.20, 0.00, 0.25, 0.50, 0.00, 0.00), **DARK_GRIME_W)
MAT_GRIME = dict(white=0.85, concrete=0.9)
STAIN = (0.200, 0.168, 0.140)
RUNOFF = (0.470, 0.400, 0.315)      # (pale dusty, but darker than the wind trap's: no grey wash)
LOW = (0.420, 0.355, 0.280)
CAVITY = (0.085, 0.072, 0.062)
GRIT = (0.250, 0.200, 0.160)
OIL = (0.090, 0.080, 0.070)
SCORCH = (0.070, 0.064, 0.060)


def yard_stains(T, name, kind, ctx, cur, rough_s, metal_s, W):
    """SURFACE_EXTRA: grit everywhere; oil on the yard's floor and round its hub, a scorched arc where the assembly
    glow burns, drips down the inner wall (reimagined_construction_yard_v2.yard_stains on this yard's pit)."""
    if kind in ("glass", "rail") or name.startswith("HOUSE"):
        return cur, rough_s, metal_s
    nodes, links = T.nodes, T.links
    ci, ri = P["pit_in"]
    grit = T.mul(T.remap(T.noise(38.0, 3.0, offset=71.0), 0.50, 0.64, 0.0, 1.0), T.remap(T.noise(6.0, 3.0, offset=73.0), 0.30, 0.70, 0.30, 1.0))
    cur = T.mix(T.mul(grit, min(0.5, 0.26 * W * BC.MAT_GRIME.get(name, 1.0))), cur, T.rgb(GRIT))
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
    floor = T.mul(inside, T.remap(z, 4.0 * PX, 2.6 * PX, 0.0, 1.0))
    oil = T.mul(T.remap(T.noise(7.5, 4.0, offset=61.0), 0.42, 0.60, 0.0, 1.0), T.remap(T.noise(23.0, 3.0, offset=63.0), 0.30, 0.70, 0.5, 1.0))
    oil = T.op("MAXIMUM", oil, T.mul(T.remap(r, 7.5 * PX, 3.5 * PX, 0.0, 1.0), 0.7))
    f_oil = T.mul(T.mul(floor, oil), min(0.75, 0.42 * W))
    q = nodes.new("ShaderNodeVectorMath")
    q.operation = "DISTANCE"
    links.new(mp.outputs[0], q.inputs[0])
    g = polar(ci, ri - 1.5, -38.0)
    q.inputs[1].default_value = (g[0] * PX, g[1] * PX, 0.0)
    arc = T.mul(T.remap(q.outputs["Value"], 13.0 * PX, 3.0 * PX, 0.0, 1.0), T.remap(r, (ri - 6.5) * PX, (ri - 2.0) * PX, 0.0, 1.0))
    arc = T.mul(T.mul(arc, inside), T.remap(z, 7.5 * PX, 3.0 * PX, 0.0, 1.0))
    f_sc = T.mul(T.mul(arc, T.remap(T.noise(12.0, 3.0, offset=67.0), 0.25, 0.70, 0.45, 1.0)), min(0.7, 0.36 * W))
    streak = T.remap(T.noise(30.0, 2.0, mapping=(1.0, 1.0, 0.05), offset=69.0), 0.45, 0.72, 0.0, 1.0)
    f_dr = T.mul(T.mul(T.mul(inside, ctx["upright"]), streak), min(0.6, 0.30 * W))
    cur = T.mix(f_oil, cur, T.rgb(OIL))
    cur = T.mix(f_sc, cur, T.rgb(SCORCH))
    cur = T.mix(f_dr, cur, T.rgb(BC.RUNOFF))
    f = T.op("MAXIMUM", f_oil, f_sc)
    return cur, T.mixf(f_oil, T.mixf(f_sc, rough_s, 0.92), 0.55), T.mixf(f, metal_s, 0.0)


# ------------------------------------------------------------------------------------------------
# The approved model, node for node, with the round-2 detail pass (as the Atreides yard v2)


def approved(main, moving, anchors):
    global PROBE
    RDT.tag_helpers(K)
    RDT.install("building", 34000, skip_nodes=("glow", "load", "hook"))
    built = HY.build(False)
    nodes = built["nodes"]
    for name in ("main", "crane"):
        added, tris = RDT.detail(nodes[name], RDT.STATE["profile"], RDT.STATE["budget"] - RDT.STATE["used"], name)
        RDT.STATE["used"] += tris
        nodes[name] += added
    RDT.uninstall()
    PROBE = HC.Probe(nodes["main"] + nodes["crane"])
    KEEP.bounds = HC.plan_bounds(nodes["main"] + nodes["crane"])
    cp = P["crane_pivot"]
    zb = PROBE.top(cp[0], cp[1])
    nodes["crane"].append(K.cyl("pivot_beacon_s", cp[:2], 0.4, zb - 0.1, zb + 0.4, "steel_dk", 8))
    nodes["crane"].append(K.ball("pivot_beacon", (cp[0], cp[1], zb + 0.7), 0.45, "red", 8))
    anchors.append(("fx_beacon_1", (cp[0], cp[1], zb + 0.7), 0.4))
    main.extend(nodes["main"])
    for name in ("crane", "hook", "load", "glow"):
        moving.append((nodes[name], name, built["origins"][name], "fixed"))
    anchors.extend(built["anchors"])


# ------------------------------------------------------------------------------------------------
# The wing


def wing(main, moving, anchors):
    out = []
    sw = WA - 90.0
    face = -(P["wing_hw"] + 2.0)
    deck = PROBE.top(*WING.at(14.0, face + 2.2))
    lamp = HC.wall_door(out, PROBE, "wing_door", WING.at(12.2, face), sw, 0.0, "h_bunker")
    anchors.append(("fx_light_2", lamp, 0.6))
    HC.wall_ladder(out, PROBE, "wing_ladder", WING.at(20.4, face), sw, 0.15, deck, grab_in=1.3)
    BC.railing(out, "wing_rail_a", [WING.at(9.6, face + 1.55, deck), WING.at(19.3, face + 1.55, deck)], 2.0)
    BC.railing(out, "wing_rail_b", [WING.at(21.5, face + 1.55, deck), WING.at(P["wing_hl"] - 1.2, face + 1.55, deck),
                                    WING.at(P["wing_hl"] - 1.2, face + 8.5, deck)], 2.0)
    for k, t in enumerate((9.6, 19.3, 21.5, P["wing_hl"] - 1.2)):              # spiked railing posts
        p = WING.at(t, face + 1.55)
        out.append(K.cyl(f"wing_spike{k}", p, 0.34, deck + 2.0, deck + 3.6, "h_strap", 6, 0.04))
    cf = 9.5 - 4.6
    zr = PROBE.top(*WING.at(5.0, cf - 1.0))
    zc = P["wing_z"] + 5.5
    HC.wall_ladder(out, PROBE, "conv_ladder", WING.at(5.0, cf), sw, zr + 0.1, zc, grab_in=1.2, half=0.65)
    lift = PROBE.snap(WING.at(10.5, cf), sw, (14.4, 15.0, 15.6), 1.6) + 0.1
    BC.stencil(out, "conv_num", HC.Flat(WING.at(8.85, cf), WA, sw, 13.95), "01", 0.0, 0.0, 1.35, 2.2, lift, "stencil_lt")
    m, zm = PROBE.spot([WING.at(t, s) for s in (10.5, 9.0, 7.5, 6.0, 4.5, 3.0) for t in (21.5, 20.0, 18.5, 17.0)], 0.8, "weather mast")
    HC.weather_mast(out, moving, anchors, (m[0], m[1], zm), zm + 11.5, WING.u)
    HC.crate(out, "crate0", WING.at(2.6, face + 1.2), WA, 1.4, 1.3, 2.5)
    HC.crate(out, "crate1", WING.at(5.4, face + 1.6), WA + 12.0, 1.1, 0.9, 1.7)
    HC.barrel(out, "barrel0", WING.at(-0.2, face + 1.8), "rust")
    HC.barrel(out, "barrel1", WING.at(0.4, face - 0.6), "barrel")
    main.extend(keep(out, "wing"))


# ------------------------------------------------------------------------------------------------
# The crane house


def crane_house(main, moving, anchors):
    out = []
    lamp = HC.wall_door(out, PROBE, "ch_door", CH.at(-3.6, -6.0), -140.0, 0.0, "h_bunker")
    anchors.append(("fx_light_3", lamp, 0.6))
    zr = PROBE.top(*CH.at(6.0, -3.2))
    HC.wall_ladder(out, PROBE, "ch_ladder", CH.at(8.0, -3.2), -50.0, 0.15, zr, grab_in=1.3)
    fp, zf = PROBE.spot([CH.at(t, s) for t in (4.4, 3.4, 2.4, 5.2, -4.0, -5.0, 1.4, 0.4) for s in (2.2, 1.2, 0.0, -1.5, -2.8, 3.0)], 2.5, "extractor")
    HC.fan(out, moving, anchors, "ch_fan", fp, zf, "fan_1", 1, keep, r=1.6, cowl="hk_shell", base="h_strap")
    e, ze = PROBE.spot([CH.at(t, s) for t in (-5.6, -4.6, -3.6, 5.6, 6.4) for s in (-3.6, -2.6, -1.6, 3.0, 2.0)], 0.9, "exhaust")
    EXHAUST[:] = [e[0], e[1], ze + 3.6]
    out.append(K.cyl("ch_stack_foot", e, 0.85, ze - 0.1, ze + 0.5, "steel_dk", 8))
    out.append(tube("ch_stack", (e[0], e[1], ze), (e[0], e[1], ze + 3.4), 0.5, "copper_dk", 8))
    out.append(K.cyl("ch_stack_lip", e, 0.65, ze + 3.2, ze + 3.5, "steel_dk", 8))
    out.append(K.cyl("ch_stack_bore", e, 0.38, ze + 3.5, ze + 3.54, "burnt", 8))
    anchors.append(("fx_smoke_0", (e[0], e[1], ze + 3.6), 0.35))
    main.extend(keep(out, "crane house"))


# ------------------------------------------------------------------------------------------------
# The yard, the drum, the chimneys


def yard(main, moving, anchors):
    out = []
    (co, ro), (ct, rt), (ci, ri), ph = P["pit_out"], P["pit_top"], P["pit_in"], P["pit_h"]
    zc = ph + 0.5
    BC.railing(out, "pit_rail", [polar(ci, ri + 1.0, a, zc) for a in range(-168, 31, 11)], 2.0, step=2.9)
    th = -20.0
    tx, ty = BC.unit(th + 90.0)
    prof = [(co, ro + 2.1, 0.15), (co, ro + 0.9, 2.75), (ct, rt + 1.6, ph - 0.05), (ct, rt + 0.9, zc + 0.75)]

    def side(s):
        return [(c[0] + r * math.cos(math.radians(th)) + tx * s * 0.75, c[1] + r * math.sin(math.radians(th)) + ty * s * 0.75, z) for (c, r, z) in prof]
    BC.ladder(out, "pit_ladder", side(-1), side(1))
    for s in (-1, 1):
        top = side(s)[-1]
        g = [top, (top[0], top[1], zc + 2.0), (*polar(ct, rt - 1.0, th), zc + 2.0), (*polar(ct, rt - 1.0, th), zc)]
        g = [g[0], g[1]] + [(p[0] + tx * s * 0.75, p[1] + ty * s * 0.75, p[2]) for p in g[2:]]
        for k, (p0, p1) in enumerate(zip(g[:-1], g[1:])):
            out.append(beam(f"pit_ladder_grab{s}_{k}", p0, p1, 0.24, 0.24, "rail"))
    HC.barrel(out, "barrel3", (-42.6, 16.2), "barrel")
    HC.barrel(out, "barrel4", (-40.4, 17.4), "rust")
    HC.crate(out, "crate4", (-42.8, 19.0), 10.0, 1.2, 1.0, 2.0)
    main.extend(keep(out, "yard"))


def drum(main, moving, anchors):
    out = []
    a, b, r = Vector(P["drum_a"]), Vector(P["drum_b"]), P["drum_r"]
    d = (b - a).normalized()
    side = d.cross(Vector((0.0, 0.0, 1.0))).normalized()
    up = side.cross(d)
    ln = (b - a).length
    t0 = 0.835

    def at(t, psi, rr):
        return tuple(a + (b - a) * t + side * (rr * math.cos(math.radians(psi))) + up * (rr * math.sin(math.radians(psi))))
    psis = [-42.0, -22.0, -2.0, 18.0, 38.0, 58.0, 76.0]
    BC.ladder(out, "drum_ladder", [at(t0 - 0.75 / ln, p, r + 1.5) for p in psis], [at(t0 + 0.75 / ln, p, r + 1.5) for p in psis])
    for k, p in enumerate((-30.0, 28.0)):
        for s in (-1, 1):
            out.append(beam(f"drum_ladder_st{k}{s}", at(t0 + s * 0.75 / ln, p, r + 0.1), at(t0 + s * 0.75 / ln, p, r + 1.5), 0.2, 0.2, "rail"))
    hl = 2.3 / ln
    pts = [at(t0 - hl, 77.0, r + 0.9), at(t0 + hl, 77.0, r + 0.9), at(t0 + hl, 103.0, r + 0.9), at(t0 - hl, 103.0, r + 0.9)]
    zt = max(p[2] for p in pts) + 0.1
    import bmesh
    bm = bmesh.new()
    BC.rings_solid(bm, [[(p[0], p[1], zt - 0.3) for p in pts], [(p[0], p[1], zt) for p in pts]])
    out.append(BC.new_obj("drum_landing", bm, "grating"))
    c = [(p[0], p[1], zt) for p in pts]
    BC.railing(out, "drum_rail", [c[0], c[3], c[2], c[1]], 2.0, step=2.4)
    main.extend(keep(out, "drum"))


def chimneys(main, moving, anchors):
    out = []
    x0, y0, h0, r0 = P["stack0"]
    x1, y1, h1, r1 = P["stack1"]
    HC.rungs(out, "st_rung", (x0, y0), r0, -60.0, 10.5, h0 - 3.5)
    bq = (x0 + 3.6, y0 - 1.2, h0 - 0.9)
    out.append(beam("st_beacon_arm", (x0 + 2.4, y0 - 0.8, h0 - 1.4), bq[:2] + (h0 - 1.4,), 0.3, 0.25, "steel_dk"))
    out.append(K.cyl("st_beacon_s", bq[:2], 0.36, h0 - 1.5, h0 - 1.15, "steel_dk", 8))
    out.append(K.ball("st_beacon", bq, 0.42, "red", 8))
    anchors.append(("fx_beacon_2", bq, 0.4))
    for k, z in enumerate((20.0, 31.0)):                  # ties between the two chimneys
        out.append(beam(f"st_tie{k}", (x0, y0, z), (x1, y1, z), 0.6, 0.6, "h_strap"))
    main.extend(keep(out, "chimneys"))


# ------------------------------------------------------------------------------------------------
# The free north-east corner behind the dish: the pump bunker


def bunker(main, moving, anchors):
    out = []
    x0, x1, y0, y1 = 37.6, 46.5, 49.6, 58.3
    HC.slab(out, "slab", x0, x1, y0, y1)
    HC.hazard_edge(out, "slab_hz", x0 + 0.3, x1 - 0.3, y0, 0.3, 0.85, n=6)
    bx0, bx1, by0, by1, bz = 39.4, 46.1, 52.4, 58.0, 7.4
    out.append(K.box("bunker", bx0, bx1, by0, by1, 0.9, bz, "h_bunker", 0.25, 0.95))
    out.append(K.box("bunker_cap", bx0 - 0.2, bx1 + 0.1, by0 - 0.2, by1 + 0.1, bz, bz + 0.6, "h_bunker_dk", 0.1))
    for k, (x, y) in enumerate(((bx0, by0), (bx1, by0), (bx0, by1), (bx1, by1))):
        out.append(K.box(f"bunker_strap{k}", x - 0.4, min(x + 0.4, 46.6), y - 0.4, min(y + 0.4, 58.4), 0.9, bz + 0.3, "h_strap", 0.08))
    out.append(K.box("bunker_band", bx0 - 0.12, bx1 + 0.12, by0 - 0.12, by1 + 0.12, 3.6, 4.1, "h_strap"))
    lamp = BC.door(out, "bk_door", (41.4, by0), -90.0, 0.9, 2.3, 4.6)
    anchors.append(("fx_light_4", lamp, 0.6))
    HC.number(out, "bk_num", HC.Flat((44.6, by0), 0.0, -90.0, 6.3), "02", w=1.1, h=1.8, lift=0.12)
    zr = bz + 0.6
    HC.fan(out, moving, anchors, "bk_fan", (42.4, 55.3), zr + 0.1, "fan_0", 0, keep, r=2.2, base_r=2.75, cowl="hk_shell", base="h_strap")
    out.append(K.ball("bk_lamp_r", (bx1 - 0.7, by0 + 0.7, zr + 0.5), 0.36, "red", 8))
    BC.railing(out, "bk_rail", [(bx0 + 0.35, by1 - 0.35, zr), (bx1 - 0.35, by1 - 0.35, zr)], 1.8)
    HC.lamp_post(out, anchors, "post", (38.4, 50.6), 0.9, 7.2, "fx_light_5")
    HC.barrel(out, "slab_barrel0", (38.6, 53.4), "barrel", 0.9)
    HC.barrel(out, "slab_barrel1", (38.4, 55.8), "rust", 0.9)
    main.extend(keep(out, "bunker"))


# ------------------------------------------------------------------------------------------------

REVIEW = dict(dist=9.0, target=(0.0, 0.5, 0.45),
              closeups=[("closeup_yard", -70, 30, 5.2, 70, (-0.35, 0.1, 0.55)), ("closeup_wing", -50, 34, 5.0, 70, (0.75, 0.45, 0.35)),
                        ("closeup_game", -90, 50, 8.0, 60, (0.0, 0.5, 0.4))])
PREVIEW_VIEWS = ((-70, 30, 5.2, (-0.35, 0.1, 0.55)), (-50, 34, 5.0, (0.75, 0.45, 0.35)), (-90, 55, 7.5, (0.0, 0.5, 0.3)),
                 (-60, 30, 3.6, (1.3, 1.7, 0.2)), (-140, 28, 3.6, (-1.0, 1.0, 0.3)))


def flue_tops():
    return [EXHAUST, (P["stack0"][0], P["stack0"][1], P["stack0"][2]), (P["stack1"][0], P["stack1"][1], P["stack1"][2])]


BC.setup(KEY, [("the approved model", approved), ("wing", wing), ("crane house", crane_house), ("yard", yard), ("drum", drum),
               ("chimneys", chimneys), ("bunker", bunker)],
         col=COL, spec=SPEC, uv_scale=UV_SCALE, kind=KIND, wear=WEAR, grime_w=GRIME_W, NODES=NODES, ANCHOR_DOC=ANCHOR_DOC,
         FLUE_TOP=flue_tops(), SHELL_MATS=(), SHELL_STREAKS=None, MAT_GRIME=MAT_GRIME, STAIN=STAIN, RUNOFF=RUNOFF, LOW=LOW,
         CAVITY=CAVITY, SURFACE_EXTRA=yard_stains, REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=8.0,
         DETAIL=dict(panel_keep=0.0, rivet_keep=0.0, bevel_r=0.016, house_uv=0.6, ao_distance=0.3, dent=0.16, wear=0.4),
         REST=A.rest, POSES=A.POSES, POSE_SPEC=dict(anim_frames=A.ANIM))

# the Atreides yard v2's dirt level ("we need to add dirt for sure", the owner on the refinery v2)
BC.WEATHERING, BC.MOTTLE = 1.6, 1.8

if __name__ == "__main__":
    BC.main()
