"""Reimagined Ordos refinery, redesign v2 - the wind trap recipe (docs/3d-models.md "Harkonnen and Ordos refinery /
construction yard v2"), the Ordos twin of reimagined_refinery_v2.py: the approved model EXACTLY as it is, plus
human-scale detail, real materials and lived-in dirt in the dress of the Ordos wind trap v2 (lacquered brass, polished
gold, dark bronze, teal enamel, teal glass orbs; fine joints, flush studs, no spikes, no new chimneys).

Nothing of the approved model is re-formed. Every part is built by its own generator (ordos_refinery.py on its 3D
layout: the low west drum on its flared pale-gold foot with the radiating house strips on its bronze deck, the tall
north drum on its rock skirt with the house panels, orbs and vents, the gold domes and the two bronze stacks, the
grey duct between them, the standing house ring, the yellow unloading pad, the inlet socket on its bronze
standpipe) - same shapes, places and colours, same nodes `base` / `main`, same anchors fx_flue_0..1 / fx_inlet_0 (the
main pack's [ORDOS_REFINERY] section still applies). What is new (all of it outside the harvester's reach,
ho_common.dock_keep_out):

  * west drum: a teal service door with a lamp in a bronze porch on top of the flared foot, a short stair down the
    foot; a ladder up the foot and the wall over the rim with grab rails; a railing along the rim's south-east arc;
    an extractor fan with pale gold blades in a bay of the deck (`fan_0`); the unit number `01` on the rim;
  * north drum: the long ladder up its east flank from the rock skirt to the rim, stand-offs and grab rails; a deck
    extractor (`fan_1`); a railing along the rim's south-west arc; the weather mast on its deck (vane, anemometer,
    beacon, whip antenna); the unit number `02`; rungs and a red lamp on the tall stack;
  * the yard between the drums: a pale gold pipe from drum to drum with a valve and a red hand wheel, cargo crates
    with teal bands;
  * the standpipe: rungs up its north side, a teal glass orb on its cap;
  * the free north-east corner: a COOLING PIT (a twelve-sided stone plinth with vents, a bronze drum with a gold rim,
    a big open fan - five pale gold blades with lit cyan tips over a glowing ring, under a three-spoke guard: `fan_2`,
    the moving part seen at the default zoom) and a brass control kiosk with a teal door and a lamp, a pale gold pipe
    with a valve from the standpipe, crates, a lamp post with a teal orb, on a pale stone slab;
  * eight small lit cyan studs in the pad's floor just inside the rims (below them: nothing on the pad is higher).
Materials and dirt: building_common's surface pass at the Atreides refinery v2's level (WEATHERING 1.6, MOTTLE 1.8)
with the Ordos wind trap's grime colours (dark tarnish, verdigris, a warm dust that does not turn brass khaki), soot
round both stack tops, spice dust round the pad and down the wall under the inlet (SURFACE_EXTRA).

    blender -b --factory-startup --python tools/models/reimagined_refinery_ordos.py -- --out DIR [--work DIR]
        [--no-bake] [--bake-size 2048] [--lod 0.34] [--weathering 1.6] [--mottle 1.8] [--preview DIR] [--tris]
    install: copy DIR/models/building/ORDOS_REFINERY*.glb into artpacks/models-reimagined/models/building/
    check:   .venv/bin/python -I tools/models/refinery_dock_check.py artpacks/models-reimagined \
                 --refinery DIR/models/building/ORDOS_REFINERY.glb --scale 1.25 --allow-turn 5

Everything is in ORIGINAL SPRITE PIXELS (1 px = 1/32 tile; x east, y north of the footprint centre, z up).
Nothing is copied from the original art.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import building_common as BC  # noqa: E402  (helpers, the surface / weathering pass, build, run)
import ordos_kit as OK  # noqa: E402  (the Ordos palette on the shared material names; orb)
import ordos_refinery as OR  # noqa: E402  (the approved model)
import ho_common as HC  # noqa: E402

K, PX = BC.K, BC.PX
beam, tube, obox, polar = BC.beam, BC.tube, BC.obox, BC.polar
P = OR.P
OR.layout_3d()                       # the 3D layout (the pack's glb): every place below is the laid-out one

KEY = "ORDOS_REFINERY"

NODES = dict(
    base="the approved model's ground parts (the west drum's foot, the pad), as before",
    main="everything else that does not move",
    fan_0="the extractor fan in a bay of the west drum's deck (vertical axis)",
    fan_1="the extractor fan on the north drum's deck",
    fan_2="the big open fan of the cooling pit in the north-east corner (the one seen at the default zoom)",
    vane="the wind vane on the weather mast (the north drum's deck)",
    anemometer="the cup anemometer on the mast's arm",
)
ANCHOR_DOC = dict(
    fx_flue_0="..1: the two stack tops, unchanged (the refinery vent effect)", fx_inlet_0="the harvester inlet, unchanged",
    fx_vent_0="the west deck's extractor", fx_vent_1="the north deck's extractor", fx_vent_2="the cooling pit's fan",
    fx_beacon_0="the red beacon on the weather mast", fx_beacon_1="the red lamp on the tall stack's rim",
    fx_light_0="the lamp over the west drum's door", fx_light_1="the lamp over the kiosk's door",
    fx_light_2="the lamp post by the cooling pit",
)


def keep(objs, label, origin=(0.0, 0.0, 0.0)):
    return HC.dock_keep_out(objs, label, P["pad_h"], origin)


# ------------------------------------------------------------------------------------------------
# Palette: the Ordos kit's tones on the approved parts (ordos_kit.COL); the fittings and the new parts as on the Ordos
# wind trap v2 (teal enamel doors, pale brass frames, brass rails, pale gold blades with lit cyan tips)

COL = dict(
    door=(0.150, 0.300, 0.270),         # door leaves: teal enamel
    door_fr=(0.780, 0.640, 0.400),      # frames, handles, small fittings: pale brass
    rail=(0.640, 0.520, 0.320),         # railings, ladders
    stencil_lt=(0.230, 0.160, 0.090),   # stencilled numbers: dark on the brass
    blade=(0.990, 0.850, 0.500),        # fan blades: pale gold
    o_pale=(0.990, 0.890, 0.580),       # pale gold: the pipes, caps, frames
    o_tip=(0.060, 0.330, 0.330),        # the lit blade tips
    o_ring=(0.045, 0.250, 0.260),       # the glowing ring under the pit's fan
    o_plinth=(0.300, 0.215, 0.125),     # the pit's stone plinth
    o_kiosk=(0.820, 0.555, 0.240),      # the kiosk's lacquered brass cabinet
    crate=(0.560, 0.470, 0.330),
    crate_dk=(0.150, 0.300, 0.270),     # crates' bands: teal
)
SPEC = dict(door=(0.2, 0.42, "paint"), door_fr=(0.6, 0.36, "steel"), rail=(0.6, 0.42, "steel"), stencil_lt=(0.0, 0.55, "paint"),
            blade=(0.45, 0.28, "steel"), o_pale=(0.30, 0.34, "steel"), o_tip=(0.0, 0.14, "glass"), o_ring=(0.0, 0.2, "glass"),
            o_plinth=(0.0, 0.80, "paint"), o_kiosk=(0.2, 0.44, "paint"), crate=(0.0, 0.75, "paint"), crate_dk=(0.2, 0.45, "paint"))
EMIT = dict(o_tip=(0.04, 0.26, 0.26), o_ring=(0.022, 0.15, 0.15))
UV_SCALE = dict(o_tip=0.6, o_ring=0.5, o_plinth=0.7)
# lacquered brass (the Ordos wind trap's kind): the paint's grime, polished worn edges, hardly any chips
KIND = {k: "brass" for k in ("roof", "roof2", "wall", "o_kiosk")}
KIND.update(padf="signal")
WEAR = dict(brass=(0.050, 0.38, 0.34, 0.60, 0.45, 0.06, 0.28, 0.22, 0.38, 0.50),
            signal=(0.040, 0.20, 0.34, 0.60, 0.35, 0.25, 0.22, 0.16, 0.16, 0.22))
GRIME_W = dict(brass=(0.80, 0.55, 0.50, 0.80, 0.75, 0.45), signal=(0.65, 0.35, 0.25, 0.15, 0.00, 0.30))
MAT_GRIME = dict(white=0.7, gold=0.7)
# the grime that reads on brass (the Ordos wind trap's): dark tarnish, verdigris, a pale dusty foot
STAIN = (0.215, 0.165, 0.100)
RUNOFF = (0.300, 0.220, 0.130)
RUST = (0.350, 0.650, 0.550)           # verdigris
RUST_DK = (0.250, 0.330, 0.270)
LOW = (0.600, 0.500, 0.360)
SOOT = (0.130, 0.105, 0.080)
CAVITY = (0.105, 0.078, 0.050)
DUST = (0.800, 0.670, 0.440)
SAND = (0.700, 0.585, 0.400)
SPICE = HC.spice_extra(P["inlet_3d"], dict(padf=0.60, rim=0.45, recess=0.0, burnt=0.0, soot=0.0, inlet=0.22),
                       dict(paint=0.5, steel=0.45, dark=0.3, rubber=0.3, brass=0.4, signal=0.6), skip=("HOUSE",))


# ------------------------------------------------------------------------------------------------
# The approved model, part by part (ordos_refinery.build without its node / export code)

PROBE = None


def approved(main, moving, anchors):
    global PROBE
    built = OR.build(False)
    base, mn = built["nodes"]["base"], built["nodes"]["main"]
    PROBE = HC.Probe(base + mn)
    main.extend(mn)
    moving.append((base, "base", (0.0, 0.0, 0.0), None))
    anchors.extend(built["anchors"])


def deck_z(c, r, h, dome_r, d):
    """The drum's deck (ordos_refinery.drum: zf) at d px from the centre."""
    return h + 0.3 + 2.2 * max(0.0, min(1.0, (r - 1.4 - d) / (r - 4.4 - dome_r)))


def deck_fan(out, moving, anchors, tag, c, r, h, dome_r, az, d, node, vent, fr=1.4):
    br = fr + 0.6
    z_hi, z_lo = deck_z(c, r, h, dome_r, d - br), deck_z(c, r, h, dome_r, d + br)
    HC.fan(out, moving, anchors, f"{tag}_fan", polar(c, d, az), z_hi + 0.1, node, vent, keep, r=fr, base_r=br, foot=z_hi - z_lo + 0.3,
           cowl="gold", base="bronze_dk", guard="bronze_dk", tip_mat="o_tip")


def rim_rail(out, name, c, r, h, a0, a1, step=8.0):
    n = max(2, int(abs(a1 - a0) / step) + 1)
    pts = [polar(c, r - 1.1, a0 + (a1 - a0) * k / (n - 1), h + 0.55) for k in range(n)]
    BC.railing(out, name, pts, 1.9, step=2.8)


# ------------------------------------------------------------------------------------------------
# The drums


def west_drum(main, moving, anchors):
    out = []
    c, r, h = P["d1"], P["r1"], P["h1"]
    zf = 4.8                                              # the flared foot's top (ordos_refinery: r1 - 1.2 at 4.8 px)
    a = 306.0                                             # (between two piers)
    ox, oy = BC.unit(a)
    # the porch: a bronze hood on two pilasters round a teal door, on the foot's top
    d0 = PROBE.snap(polar(c, r - 1.1, a), a, (zf + 1.5, zf + 3.0, zf + 4.5), 2.0)
    face = r - 1.1 + d0
    for k, s in enumerate((-1, 1)):
        out.append(obox(f"d1_pil{k}", polar(c, face + 0.9, a + s * 8.0), a + 90.0, 0.5, 0.9, zf - 0.2, zf + 6.4, "bronze", 0.08))
    out.append(obox("d1_hood", polar(c, face + 1.1, a), a + 90.0, 2.9, 1.25, zf + 6.2, zf + 6.8, "gold", 0.15))
    lamp = BC.door(out, "d1_door", polar(c, face + 0.2, a), a, zf, 2.5, 4.9)
    import bpy
    for nm in ("d1_door_step", "d1_door_hz0", "d1_door_hz1", "d1_door_hz2", "d1_door_hz3"):   # (it stands on the foot)
        o = next(o for o in out if o.name == nm)
        out.remove(o)
        bpy.data.objects.remove(o)
    anchors.append(("fx_light_0", lamp, 0.6))
    # a short stair down the foot's slope: three bronze grating treads on stringers
    for k in range(4):
        rr = face + 1.4 + k * 1.25
        zt = zf - k * 1.25
        out.append(obox(f"d1_stair{k}", polar(c, rr, a), a + 90.0, 1.5, 0.62, zt - 0.25, zt, "rail", 0.04))
    for s in (-1, 1):
        p0, p1 = polar(c, face + 0.8, a + s * 5.4, zf + 0.1), polar(c, face + 6.2, a + s * 4.0, 0.1)
        out.append(beam(f"d1_stair_str{s}", p0, p1, 0.3, 0.45, "bronze_dk"))
        out.append(beam(f"d1_stair_rail{s}", (p0[0], p0[1], p0[2] + 2.2), (p1[0], p1[1], p1[2] + 2.2), 0.24, 0.24, "rail"))
        out.append(beam(f"d1_stair_post{s}", p1, (p1[0], p1[1], p1[2] + 2.2), 0.24, 0.24, "rail"))
    # a ladder up the foot and the wall over the rim, grab rails onto the deck
    la = 321.5
    prof = [(r + 5.4, 0.15), (r + 2.2, zf), (r + 2.0, h - 1.8), (r + 1.9, h + 0.95)]
    HC.round_ladder(out, "d1_lad", c, la, prof, stand=[(r - 0.4, r + 2.0, 8.0)])
    for s in (-1, 1):
        aa = la + s * 2.4
        pts = [polar(c, r + 1.9, aa, h + 0.95), polar(c, r + 1.9, aa, h + 2.6), polar(c, r - 0.6, aa, h + 2.6), polar(c, r - 0.6, aa, h + 0.6)]
        for k, (p0, p1) in enumerate(zip(pts[:-1], pts[1:])):
            out.append(beam(f"d1_lad_grab{s}_{k}", p0, p1, 0.24, 0.24, "rail"))
    rim_rail(out, "d1_rail", c, r, h, 278.0, 316.0)
    HC.number(out, "d1_num", HC.Round(c, 292.0, r + 0.85, h + 0.1), "01", w=1.15, h=1.8, lift=0.3)
    deck_fan(out, moving, anchors, "d1", c, r, h, P["dome1"], 258.75, 12.0, "fan_0", 0)
    main.extend(keep(out, "west drum"))


def north_drum(main, moving, anchors):
    out = []
    c, r, h = P["d2"], P["r2"], P["h2"]
    la = 36.0
    prof = [(r + 4.4, 0.15), (r + 2.2, 4.4), (r + 2.0, h - 1.8), (r + 1.9, h + 0.95)]
    HC.round_ladder(out, "d2_lad", c, la, prof, stand=[(r - 0.4, r + 2.0, z) for z in (8.0, 16.0, 22.5)])
    for k, z in enumerate((9.0, 12.0, 15.0, 18.0, 21.0, 24.0)):              # a safety cage: hoops round the ladder
        pts = [polar(c, r + 1.6 + 1.8 * math.sin(math.radians(t)), la + 3.6 * math.cos(math.radians(t)), z) for t in range(0, 181, 30)]
        for j, (p0, p1) in enumerate(zip(pts[:-1], pts[1:])):
            out.append(beam(f"d2_cage{k}_{j}", p0, p1, 0.16, 0.16, "rail"))
    for s in (-1, 1):
        aa = la + s * 2.4
        pts = [polar(c, r + 1.9, aa, h + 0.95), polar(c, r + 1.9, aa, h + 2.6), polar(c, r - 0.6, aa, h + 2.6), polar(c, r - 0.6, aa, h + 0.6)]
        for k, (p0, p1) in enumerate(zip(pts[:-1], pts[1:])):
            out.append(beam(f"d2_lad_grab{s}_{k}", p0, p1, 0.24, 0.24, "rail"))
    rim_rail(out, "d2_rail", c, r, h, 196.0, 262.0)
    HC.number(out, "d2_num", HC.Round(c, 248.0, r + 0.85, h + 0.1), "02", w=1.15, h=1.8, lift=0.3)
    deck_fan(out, moving, anchors, "d2", c, r, h, P["dome2"], 213.75, 13.0, "fan_1", 1)
    # the weather mast on the deck (north-west, behind the dome)
    m = polar(c, 13.4, 146.25)
    zm = deck_z(c, r, h, P["dome2"], 13.4)
    HC.weather_mast(out, moving, anchors, (m[0], m[1], zm), zm + 11.0, BC.unit(146.25 + 90.0))
    # rungs up the tall stack, a red lamp on its rim
    z1 = P["stack2"]
    HC.rungs(out, "d2_stack_rung", c, 1.7, 0.0, h + 2.4 + P["dome2"] * 0.85 + 2.5, z1 - 3.0)
    bq = (c[0] + 3.0, c[1], z1 - 0.8)
    out.append(beam("d2_beacon_arm", (c[0] + 1.9, c[1], z1 - 1.3), (c[0] + 3.0, c[1], z1 - 1.3), 0.3, 0.25, "bronze_dk"))
    out.append(K.cyl("d2_beacon_s", bq[:2], 0.36, z1 - 1.4, z1 - 1.05, "bronze_dk", 8))
    out.append(K.ball("d2_beacon", bq, 0.42, "red", 8))
    anchors.append(("fx_beacon_1", bq, 0.4))
    main.extend(keep(out, "north drum"))


# ------------------------------------------------------------------------------------------------
# The yard between the drums, the standpipe


def yard(main, moving, anchors):
    out = []
    d1, d2 = P["d1"], P["d2"]
    zp = 3.2
    p0 = polar(d2, P["r2"] + 3.8, 262.0, zp)
    p2 = polar(d1, P["r1"] + 5.0, 20.0, zp)
    elbow = (-1.2, 2.6)
    BC.flanged_pipe(out, "yard_pipe", [p0, (*elbow, zp), p2], 0.85, "o_pale", flange="bronze_dk")
    out.append(K.cyl("yard_valve", elbow, 1.4, 1.8, 4.6, "bronze", 10))
    BC.handwheel(out, "yard_valve_w", elbow, 5.6, 1.15)
    for k, (a, b) in enumerate(((p0, elbow), (elbow, p2))):
        mm = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
        out.append(obox(f"yard_support{k}", mm, 0.0, 0.5, 0.5, 0.0, zp - 0.6, "bronze_dk"))
    HC.crate(out, "yard_crate0", (-0.6, -2.6), 15.0, 1.4, 1.2, 2.4)
    HC.crate(out, "yard_crate1", (-0.2, -5.6), 35.0, 1.1, 0.9, 1.8)
    HC.crate(out, "yard_crate2", (-0.6, -2.6), 40.0, 0.9, 0.8, 1.4, 2.4)
    main.extend(keep(out, "yard"))


def standpipe(main, moving, anchors):
    out = []
    d2, r2 = P["d2"], P["r2"]
    sp = HC.RDK.nook(d2, r2 + 2.8 + 3.2 + 0.4, HC.RDK.K_LOW + 3.2 + 1.2)    # (ordos_refinery.build: the standpipe)
    HC.rungs(out, "sp_rung", sp, 2.3, 90.0, 2.0, 17.6)
    out.extend(OK.orb("sp_orb", (sp[0], sp[1], 20.1 + 0.6), 1.4))
    main.extend(keep(out, "standpipe"))
    return sp


# ------------------------------------------------------------------------------------------------
# The free north-east corner: the cooling pit and the kiosk


def pit(main, moving, anchors):
    out = []
    x0, x1, y0, y1 = 30.6, 47.4, 33.6, 47.4
    HC.slab(out, "slab", x0, x1, y0, y1, material="grey")
    HC.hazard_edge(out, "slab_hz", 36.0, x1 - 0.3, y0, 0.3, 0.85, n=6)
    pc, pr = (41.4, 40.6), 5.6
    # a twelve-sided stone plinth with vents, a bronze drum with a gold rim
    out.append(K.cyl("pit_plinth", pc, pr, 0.9, 3.0, "o_plinth", 12, pr - 0.3))
    for k in range(4):
        a = -105.0 + 30.0 * k
        out.extend(K.vent(f"pit_vent{k}", polar(pc, pr - 0.25, a), a + 90.0, 1.0, 1.4, 2.5, 0.25, 2, "bronze_dk"))
    out.append(K.lathe_loop("pit_drum", pc, [(3.6, 3.0), (4.2, 3.0), (4.2, 5.2), (3.6, 5.2)], "bronze", 24))
    out.append(K.lathe_loop("pit_rim", pc, [(3.5, 5.1), (4.45, 5.1), (4.45, 5.6), (3.5, 5.6)], "gold", 24))
    out.append(K.cyl("pit_well", pc, 3.6, 2.9, 3.05, "duct_dk", 24))
    out.append(K.lathe_loop("pit_ring", pc, [(1.2, 3.05), (2.9, 3.05), (2.9, 3.2), (1.2, 3.2)], "o_ring", 24))
    for k in range(3):                                    # the three-spoke guard
        a = 90.0 + 120.0 * k
        out.append(beam(f"pit_guard{k}", (pc[0], pc[1], 5.55), polar(pc, 4.0, a, 5.55), 0.3, 0.22, "bronze_dk"))
    out.append(K.cyl("pit_guard_hub", pc, 0.6, 5.4, 5.75, "gold", 10))
    parts = BC.rotor("fan_2", 5, 0.45, 3.3, 1.0, 1.6, 0.14, 22.0, "blade", hub=(0.6, -0.1, 0.15, 0.4), tips=0.7, tip_mat="o_tip")
    origin = (pc[0], pc[1], 4.0)
    keep(parts, "fan_2", origin)
    moving.append((parts, "fan_2", origin, (0, 0, 1)))
    anchors.append(("fx_vent_2", (pc[0], pc[1], 5.0), 0.5))
    # the kiosk: a lacquered brass cabinet with bronze corner pilasters, a gold lid, a teal door with a lamp
    kx0, kx1, ky0, ky1, kz = 31.2, 35.6, 39.4, 45.4, 8.0
    out.append(K.box("kiosk", kx0, kx1, ky0, ky1, 0.9, kz, "o_kiosk", 0.2, 0.97))
    out.append(K.box("kiosk_lid", kx0 - 0.25, kx1 + 0.25, ky0 - 0.25, ky1 + 0.25, kz, kz + 0.55, "gold", 0.15))
    for k, (x, y) in enumerate(((kx0, ky0), (kx1, ky0), (kx0, ky1), (kx1, ky1))):
        out.append(K.box(f"kiosk_pil{k}", x - 0.4, x + 0.4, y - 0.4, y + 0.4, 0.9, kz + 0.2, "bronze_dk", 0.1))
    lamp = BC.door(out, "ks_door", (33.4, ky0), -90.0, 0.9, 2.3, 4.8)
    anchors.append(("fx_light_1", lamp, 0.6))
    out.extend(K.vent("ks_vent", (kx1, 43.4), 90.0, 1.0, 3.0, 5.6, 0.25, 3, "bronze_dk"))
    out.extend(OK.orb("ks_orb", (kx0 + 1.4, ky1 - 1.4, kz + 0.55 + 0.9), 0.9))
    # the pale gold pipe from the standpipe to the pit, a valve with a red hand wheel
    pa, pb, pc2 = (20.6, 29.8, 3.0), (27.0, 35.8, 3.0), (37.0, 37.4, 3.0)
    BC.flanged_pipe(out, "pit_pipe", [pa, pb, pc2], 0.8, "o_pale", flange="bronze_dk")
    v = (pa[0] + (pb[0] - pa[0]) * 0.6, pa[1] + (pb[1] - pa[1]) * 0.6)
    out.append(K.cyl("pit_valve", v, 1.3, 1.7, 4.3, "bronze", 10))
    BC.handwheel(out, "pit_valve_w", v, 5.3, 1.1)
    # a lamp post with a teal orb, cargo crates
    HC.lamp_post(out, anchors, "post", (31.8, 35.0), 0.9, 7.4, "fx_light_2", material="bronze")
    HC.crate(out, "slab_crate0", (34.2, 46.2), 0.0, 1.3, 1.0, 2.2, 0.9)
    HC.crate(out, "slab_crate1", (46.0, 34.9), 90.0, 1.1, 0.9, 1.8, 0.9)
    main.extend(keep(out, "cooling pit"))


def pad(main, moving, anchors):
    out = []
    HC.pad_studs(out, P["pad_c"], P["pad_h"], light="cyan", socket="bronze_dk")
    main.extend(out)


# ------------------------------------------------------------------------------------------------

REVIEW = dict(dist=9.5, target=(0.0, 0.3, 0.5),
              closeups=[("closeup_drums", -70, 30, 5.2, 70, (-0.5, -0.2, 0.5)), ("closeup_pad", -50, 34, 5.0, 70, (0.75, 0.6, 0.35)),
                        ("closeup_game", -90, 45, 8.0, 60, (0.0, 0.3, 0.5))])
PREVIEW_VIEWS = ((-70, 30, 5.2, (-0.5, -0.2, 0.5)), (-50, 34, 5.0, (0.75, 0.6, 0.35)), (-90, 45, 8.0, (0.0, 0.3, 0.5)),
                 (-120, 30, 4.0, (-0.6, -0.6, 0.3)), (-60, 35, 3.5, (1.2, 1.2, 0.3)))
FLUE_TOP = [(P["d1"][0], P["d1"][1], P["stack1"]), (P["d2"][0], P["d2"][1], P["stack2"])]

BC.setup(KEY, [("the approved model", approved), ("west drum", west_drum), ("north drum", north_drum), ("yard", yard),
               ("standpipe", standpipe), ("cooling pit", pit), ("pad studs", pad)],
         col=COL, spec=SPEC, emit=EMIT, uv_scale=UV_SCALE, kind=KIND, wear=WEAR, grime_w=GRIME_W, POLISH=("steel", "brass"),
         NODES=NODES, ANCHOR_DOC=ANCHOR_DOC, FLUE_TOP=FLUE_TOP, SHELL_MATS=(), SHELL_STREAKS=None, MAT_GRIME=MAT_GRIME,
         SURFACE_EXTRA=SPICE, STAIN=STAIN, RUNOFF=RUNOFF, RUST=RUST, RUST_DK=RUST_DK, LOW=LOW, SOOT=SOOT, CAVITY=CAVITY, DUST=DUST,
         SAND=SAND, REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=9.5)

# the owner (2026-11-19, on the Atreides refinery v2): "we need to add dirt for sure" - the same level here
BC.WEATHERING, BC.MOTTLE = 1.6, 1.8

if __name__ == "__main__":
    BC.main()
