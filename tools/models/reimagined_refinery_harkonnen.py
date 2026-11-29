"""Reimagined Harkonnen refinery, redesign v2 - the wind trap recipe (docs/3d-models.md "Harkonnen and Ordos refinery /
construction yard v2"), the Harkonnen twin of reimagined_refinery_v2.py: the approved model EXACTLY as it is, plus
human-scale detail, real materials and lived-in dirt in the Harkonnen dress of the Harkonnen wind trap v2.

Nothing of the approved model is re-formed. Every part is built by its own generator (harkonnen_refinery.py on its 3D
layout: the two blackened plated drums with the gun-metal domes and brass meridian ribs, the house armour patch and
marks, the house door and bar, the three heavy chimneys - the east one with its double disc, the tallest on the
near-black tank -, the bridge with the house-colour roof, the small dome tank in the crook, the unloading pad on the
dock cell, the inlet socket) - same shapes, places and colours, same nodes `base` / `main`, same anchors
fx_flue_0..2 / fx_inlet_0 (the main pack's [HARKONNEN_REFINERY] section still applies). One approved part is gone:
the small rubble heap at the west drum's south foot (3 rocks): the steps up to the house door stand there now. What
is new (all of it outside the harvester's reach, ho_common.dock_keep_out):

  * west drum: the house door gets an armoured frame with a lamp, a buttress on each side and three steps up from
    the ground; a ladder up the wall and over the brass eave with grab rails; a black spike on the eave at every
    meridian rib; an extractor fan in a cowl on the dome (`fan_0`); the unit number `01` stencilled on the wall;
  * east drum: the same ladder, spikes and an extractor (`fan_1`);
  * the bridge (its south-east wall faces the yard and the camera): an armoured door with a lamp under the wall vent,
    a warning plate, three lit slit windows under the roof, a railing with spiked corner posts along the roof's free
    edge, a weather mast (vane, anemometer, beacon, whip antenna);
  * the yard in front of the bridge: a flanged brass pipe from drum to drum with a valve and a hazard-yellow hand
    wheel, oil drums and a crate;
  * the tall chimney: rungs up its east side and a red lamp on its rim; a ladder and a gauge on the tank, a brass pipe
    with a valve to the bunker;
  * the free north-east corner: a PUMP BUNKER on a slab with hazard edges - battered soot-dark plating with corner
    straps, an armoured door with a lamp in a porch, a railed roof with a ladder, a dark dome with a brass ring and a
    red lamp, and a big extractor fan in a round cowl (`fan_2`: the moving part seen at the default zoom); a lamp
    post, drums, the unit number `02`;
  * eight small lit studs in the pad's floor just inside the rims (below them: nothing on the pad is higher).
Materials and dirt: building_common's surface pass at the Atreides refinery v2's level (WEATHERING 1.6, MOTTLE 1.8)
with the Harkonnen wind trap's grime colours for dark metal (oil-dark stains, pale dusty run-off and foot), soot
round the three chimney tops, spice dust round the pad and down the wall under the inlet (SURFACE_EXTRA).

    blender -b --factory-startup --python tools/models/reimagined_refinery_harkonnen.py -- --out DIR [--work DIR]
        [--no-bake] [--bake-size 2048] [--lod 0.34] [--weathering 1.6] [--mottle 1.8] [--preview DIR] [--tris]
    install: copy DIR/models/building/HARKONNEN_REFINERY*.glb into artpacks/models-reimagined/models/building/
             (tools/models/wind_trap_check/install.sh DIR artpacks/models-reimagined HARKONNEN_REFINERY)
    check:   .venv/bin/python -I tools/models/refinery_dock_check.py artpacks/models-reimagined \
                 --refinery DIR/models/building/HARKONNEN_REFINERY.glb --scale 1.25 --allow-turn 5

Everything is in ORIGINAL SPRITE PIXELS (1 px = 1/32 tile; x east, y north of the footprint centre, z up).
Nothing is copied from the original art.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import building_common as BC  # noqa: E402  (helpers, the surface / weathering pass, build, run)
import harkonnen_kit as HK  # noqa: E402,F401  (the Harkonnen palette on the shared material names)
import harkonnen_refinery as HR  # noqa: E402  (the approved model)
import ho_common as HC  # noqa: E402

K, PX = BC.K, BC.PX
beam, tube, obox, polar = BC.beam, BC.tube, BC.obox, BC.polar
P = HR.P
HR.layout_3d()                       # the 3D layout (the pack's glb): every place below is the laid-out one

KEY = "HARKONNEN_REFINERY"

NODES = dict(
    base="the approved model's ground parts (drum walls, tank, pad), as before",
    main="everything else that does not move",
    fan_0="the extractor fan on the west drum's dome (vertical axis)",
    fan_1="the extractor fan on the east drum's dome",
    fan_2="the big extractor fan on the pump bunker in the north-east corner (the one seen at the default zoom)",
    vane="the wind vane on the bridge's weather mast",
    anemometer="the cup anemometer on the mast's arm",
)
ANCHOR_DOC = dict(
    fx_flue_0="..2: the three chimney tops, unchanged (the refinery vent effect)", fx_inlet_0="the harvester inlet, unchanged",
    fx_vent_0="the west dome's extractor", fx_vent_1="the east dome's extractor", fx_vent_2="the bunker's big fan",
    fx_beacon_0="the red beacon on the bridge's weather mast", fx_beacon_1="the red lamp on the tall chimney's rim",
    fx_light_0="the lamp over the bridge's door", fx_light_1="the lamp over the west drum's house door",
    fx_light_2="the lamp over the bunker's door", fx_light_3="the lamp post by the bunker",
)


def keep(objs, label, origin=(0.0, 0.0, 0.0)):
    return HC.dock_keep_out(objs, label, P["pad_h"], origin)


# ------------------------------------------------------------------------------------------------
# Palette: the Harkonnen kit's tones on the approved parts (harkonnen_kit.HCOL); the fittings re-coloured as on the
# Harkonnen wind trap v2 (dark iron doors, grey rails, hazard-yellow hand wheels - red is the house colour here)

COL = dict(
    door=(0.250, 0.235, 0.230),         # door leaves: dark iron paint
    door_fr=(0.520, 0.500, 0.470),      # frames, handles, small fittings
    rail=(0.500, 0.480, 0.440),         # railings, ladders
    stencil_lt=(0.760, 0.720, 0.640),   # stencilled numbers: pale on the dark plates
    red_p=(0.850, 0.640, 0.130),        # hand wheels, the vane's fin: hazard yellow
    h_bunker=(0.420, 0.385, 0.360),     # the bunker, porches: soot-dark plating
    h_bunker_dk=(0.310, 0.285, 0.270),
    h_strap=(0.215, 0.200, 0.195),      # corner straps, spikes: blackened plating
    barrel=(0.280, 0.270, 0.260),       # oil drums: black-grey
    crate=(0.420, 0.360, 0.290),
    crate_dk=(0.250, 0.210, 0.170),
)
SPEC = dict(door=(0.1, 0.5, "paint"), door_fr=(0.7, 0.38, "steel"), rail=(0.6, 0.42, "steel"), stencil_lt=(0.0, 0.55, "paint"),
            red_p=(0.0, 0.45, "paint"), h_bunker=(0.0, 0.60, "paint"), h_bunker_dk=(0.0, 0.62, "paint"), h_strap=(0.3, 0.6, "dark"),
            barrel=(0.0, 0.5, "paint"), crate=(0.0, 0.75, "paint"), crate_dk=(0.0, 0.8, "paint"))
UV_SCALE = dict(h_strap=0.6)
# the grime that reads on dark metal (the Harkonnen wind trap's): oil-dark stains, pale dusty run-off and foot
STAIN = (0.200, 0.168, 0.140)
RUNOFF = (0.470, 0.400, 0.315)      # (pale dusty, but darker than the wind trap's: no grey wash)
LOW = (0.420, 0.355, 0.280)
CAVITY = (0.085, 0.072, 0.062)
# the pad: the pale tray keeps its colour (swept: little film / top dust), its dark frame takes the full grime
KIND = dict(pad_rim="signal")
# Dark steel stays dark (the brief: "heavy, dark-steel"): the shared rows' dust film, top dust and blown sand suit cream
# paint and turned the first build's gun-metal pale grey; here they are low (as the Atreides yard v2 did for its browns)
# and the dirt is the dark kind - stains, run-off, grime at the foot.
#                 mottle film  soft  cavity wear chips grime streak dust  sand
DARK_WEAR = dict(paint=(0.100, 0.10, 0.36, 0.60, 0.35, 0.20, 0.30, 0.26, 0.10, 0.28),
                 steel=(0.090, 0.05, 0.35, 0.60, 0.50, 0.00, 0.28, 0.14, 0.05, 0.22),
                 dark=(0.040, 0.00, 0.10, 0.40, 0.00, 0.00, 0.00, 0.00, 0.06, 0.12))
#                    blotch run-off low  soot  rust  recess sand
DARK_GRIME_W = dict(paint=(0.85, 0.55, 0.55, 0.80, 0.75, 0.18), steel=(0.75, 0.32, 0.45, 0.80, 0.00, 0.10))
WEAR = dict(signal=(0.040, 0.20, 0.34, 0.60, 0.35, 0.25, 0.22, 0.16, 0.16, 0.22), **DARK_WEAR)
GRIME_W = dict(signal=(0.65, 0.35, 0.25, 0.15, 0.00, 0.30), **DARK_GRIME_W)
MAT_GRIME = dict(white=0.8, steel_dk=0.45)       # (the pad's dark frame stays dark: first build had it dusted pale)
SPICE = HC.spice_extra(P["inlet_3d"], dict(pad_rim=0.60, pad_dk=0.90, steel_dk=0.0, inlet=0.22, recess=0.0, burnt=0.0, soot=0.0),
                       dict(paint=0.6, steel=0.5, dark=0.3, rubber=0.3), skip=("HOUSE",))


# ------------------------------------------------------------------------------------------------
# The approved model, part by part (harkonnen_refinery.build without its node / export code)

PROBE = None


def approved(main, moving, anchors):
    global PROBE
    built = HR.build(False)
    base, mn = built["nodes"]["base"], built["nodes"]["main"]
    import bpy
    for o in [o for o in base if o.name.startswith("rub_s_")]:      # the steps up to the house door stand here now
        base.remove(o)
        bpy.data.objects.remove(o)
    PROBE = HC.Probe(base + mn)
    main.extend(mn)
    moving.append((base, "base", (0.0, 0.0, 0.0), None))
    anchors.extend(built["anchors"])


def dome_z(c, r):
    return P["wall_h"] + 0.6 + P["dome_h"] * math.sqrt(max(0.02, 1 - (r / P["r_dome"]) ** 2))


# ------------------------------------------------------------------------------------------------
# The drums


def eave_spikes(out, tag, c):
    """A short black spike on the brass eave at the foot of every meridian rib."""
    for k in range(8):
        a = 22.5 + 45.0 * k
        p = polar(c, P["r_wall"] + 0.4, a)
        if HC.RDK.dist(p, HC.RDK.DOCK) < HC.KEEP_HIGH + 2.0:     # (none over the dock: the harvester turns there)
            continue
        out.append(K.cyl(f"{tag}_spike{k}_s", p, 0.62, P["wall_h"] + 0.8, P["wall_h"] + 1.3, "hk_brass", 8))
        out.append(K.cyl(f"{tag}_spike{k}", p, 0.5, P["wall_h"] + 1.3, P["wall_h"] + 3.0, "h_strap", 8, 0.05))


def drum_ladder(out, tag, c, az):
    """From the ground up the wall (between two piers) and over the brass eave, grab rails onto the dome."""
    rw, wh = P["r_wall"], P["wall_h"]
    prof = [(P["r_foot"] + 1.3, 0.15), (P["r_foot"] + 0.75, 2.8), (rw + 2.0, wh - 0.4), (rw + 1.6, wh + 1.25)]
    HC.round_ladder(out, f"{tag}_lad", c, az, prof, stand=[(rw + 0.6, rw + 2.0, 6.0)])
    for s in (-1, 1):
        a = az + s * 2.4
        pts = [polar(c, rw + 1.6, a, wh + 1.25), polar(c, rw + 1.6, a, wh + 2.9), polar(c, P["r_dome"] + 0.45, a, wh + 2.9),
               polar(c, P["r_dome"] + 0.45, a, wh + 0.95)]          # (onto the eave's walkway, outside the dome)
        for k, (p0, p1) in enumerate(zip(pts[:-1], pts[1:])):
            out.append(beam(f"{tag}_lad_grab{s}_{k}", p0, p1, 0.24, 0.24, "rail"))


def dome_fan(out, moving, anchors, tag, c, az, node, vent):
    """An extractor in a cowl on the dome, between two meridian ribs, clear of the hub and the ring."""
    r_at, fr = 7.3, 1.6
    p = polar(c, r_at, az)
    br = fr + 0.75
    z_hi, z_lo = dome_z(c, r_at - br), dome_z(c, r_at + br)
    HC.fan(out, moving, anchors, f"{tag}_fan", p, z_hi + 0.1, node, vent, keep, r=fr, base_r=br, foot=z_hi - z_lo + 0.3,
           cowl="hk_shell", base="hk_black", guard="door_fr")


def west_drum(main, moving, anchors):
    out = []
    c = P["d1"]
    rw, wh = P["r_wall"], P["wall_h"]
    # the house door (approved: az 262-276, 2.6..9.6 px) in an armoured frame, a lamp, buttresses, steps up to it
    a = 269.0
    for k, (da, half) in enumerate(((-7.6, 0.5), (7.6, 0.5))):
        out.append(obox(f"dw_door_jamb{k}", polar(c, rw + 1.65, a + da), a + da + 90.0, half, 0.45, 2.4, 10.1, "door_fr", 0.05))
    out.append(obox("dw_door_lintel", polar(c, rw + 1.7, a), a + 90.0, 2.85, 0.5, 9.6, 10.25, "door_fr", 0.05))
    out.append(obox("dw_door_hood", polar(c, rw + 2.45, a), a + 90.0, 1.0, 0.5, 10.45, 10.7, "h_strap"))
    lamp = polar(c, rw + 2.5, a, 9.95)
    out.append(K.ball("dw_door_lamp", lamp, 0.42, "lamp", 8))
    anchors.append(("fx_light_1", lamp, 0.6))
    for k, s in enumerate((-1, 1)):                       # battered steel buttresses beside the frame
        da = s * 10.5
        out.append(beam(f"dw_buttress{k}", polar(c, rw + 4.2, a + da, 0.0), polar(c, rw + 1.2, a + da, 7.5), 1.3, 1.1, "h_bunker_dk", 0.1))
    rf = P["r_foot"]                                      # three steps from the ground up to the door's sill (2.6 px)
    for k, (rc, z1) in enumerate(((rf + 2.7, 0.87), (rf + 1.6, 1.73), (rf + 0.15, 2.6))):
        out.append(obox(f"dw_step{k}", polar(c, rc, a), a + 90.0, 2.4, 0.55 if k < 2 else 0.9, 0.0, z1, "concrete", 0.05))
    for k in range(5):                                    # hazard edge on the lowest step's front
        da = (k - 2) * 1.0
        out.append(obox(f"dw_step_hz{k}", polar(c, rf + 3.3, a + da * 2.3), a + 90.0, 0.5, 0.12, 0.1, 0.8, "hz_y" if k % 2 else "hz_k"))
    drum_ladder(out, "dw", c, 285.0)
    eave_spikes(out, "dw", c)
    # the unit number on the wall between two piers (south-east face)
    HC.number(out, "dw_num", HC.Round(c, 300.0, 19.0, 8.6), "01", lift=0.35)
    dome_fan(out, moving, anchors, "dw", c, 270.0, "fan_0", 0)
    main.extend(keep(out, "west drum"))


def east_drum(main, moving, anchors):
    out = []
    c = P["d2"]
    drum_ladder(out, "de", c, 30.0)
    eave_spikes(out, "de", c)
    dome_fan(out, moving, anchors, "de", c, 180.0, "fan_1", 1)
    main.extend(keep(out, "east drum"))


# ------------------------------------------------------------------------------------------------
# The bridge between the drums: its south-east wall faces the yard and the camera (free between the drums' walls:
# about +-4.3 px along it; the approved vent is in the middle, 11.6..18.4 px)


def bridge(main, moving, anchors):
    out = []
    c, d1, d2 = P["bridge_c"], P["d1"], P["d2"]
    ang = math.degrees(math.atan2(d2[1] - d1[1], d2[0] - d1[0]))
    ax, ay = BC.unit(ang)
    nx, ny = BC.unit(ang - 90.0)                          # out of the south-east face
    hw, bh = P["bridge_w"], P["bridge_h"]

    def bp(e, d, z=None):
        q = (c[0] + ax * e + nx * (hw + d), c[1] + ay * e + ny * (hw + d))
        return q if z is None else (q[0], q[1], z)
    lamp = HC.wall_door(out, PROBE, "br_door", bp(0.0, -0.3), ang - 90.0, 0.0, "h_bunker")
    anchors.append(("fx_light_0", lamp, 0.6))
    BC.warning_plate(out, "br_warn", bp(2.9, PROBE.snap(bp(2.9, -0.3), ang - 90.0, (3.0, 4.0)) - 0.3), ang - 90.0, 3.0, 1.3)
    # three lit slit windows under the roof (the wall leans in: 0.94 at the top)
    for k in (-1, 0, 1):
        e = 2.4 * k
        d = PROBE.snap(bp(e, -0.6), ang - 90.0, (21.0, 22.5, 24.0)) - 0.6
        out.append(obox(f"br_win_fr{k}", bp(e, d + 0.05), ang, 0.85, 0.12, 21.2, 23.6, "door_fr"))
        out.append(obox(f"br_win{k}", bp(e, d + 0.14), ang, 0.6, 0.08, 21.5, 23.3, "win_lit"))
    # the roof: a railing along the free south-east edge with spiked corner posts, the weather mast at the north end
    el = P["bridge_half"] - 1.4
    zr = max(PROBE.top(*bp(e, -2.2)) for e in [-el + 2 * el * k / 12 for k in range(13)]) + 0.02
    rail = [bp(-el, -2.2, zr), bp(el, -2.2, zr)]
    BC.railing(out, "br_rail", rail, 2.0)
    for k, p in enumerate(rail):
        out.append(K.cyl(f"br_rail_spike{k}", p[:2], 0.32, zr + 2.0, zr + 3.4, "h_strap", 6, 0.04))
    m = bp(el - 0.6, -2.0 * hw + 1.6)
    zm = PROBE.top(*m)
    HC.weather_mast(out, moving, anchors, (m[0], m[1], zm), zm + 11.0, (ax, ay))
    main.extend(keep(out, "bridge"))


# ------------------------------------------------------------------------------------------------
# The yard in front of the bridge: a brass pipe from drum to drum, oil drums and a crate


def yard(main, moving, anchors):
    out = []
    d1, d2 = P["d1"], P["d2"]
    zp = 3.2
    p0 = polar(d2, P["r_foot"] + 0.9, 288.0, zp)
    p2 = polar(d1, P["r_foot"] + 0.9, 12.0, zp)
    elbow = (-1.6, 0.2)
    BC.flanged_pipe(out, "yard_pipe", [p0, (*elbow, zp), p2], 0.9, "hk_brass", flange="copper_dk")
    out.append(K.cyl("yard_valve", elbow, 1.45, 1.8, 4.7, "steel_dk", 10))
    BC.handwheel(out, "yard_valve_w", elbow, 5.7, 1.2)
    for k, (a, b) in enumerate(((p0, elbow), (elbow, p2))):
        mm = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
        out.append(obox(f"yard_support{k}", mm, 0.0, 0.5, 0.5, 0.0, zp - 0.6, "steel_dk"))
    HC.barrel(out, "yard_barrel0", (-0.4, -7.6), "rust")
    HC.barrel(out, "yard_barrel1", (1.2, -6.2), "barrel")
    HC.barrel(out, "yard_barrel2", (-2.6, -8.9), "barrel")
    HC.crate(out, "yard_crate0", (1.2, -9.4), 20.0, 1.2, 1.0, 2.0)
    main.extend(keep(out, "yard"))


# ------------------------------------------------------------------------------------------------
# The tall chimney and its tank


def tank(main, moving, anchors):
    out = []
    tk, th = P["tank"], P["tank_h"]
    sc = (tk[0] + 0.6, tk[1])
    HC.rungs(out, "pt_rung", sc, 2.4, 0.0, th + 2.5, 62.0)
    z1 = P["stack_t"]
    bq = (sc[0] + 3.9, sc[1], z1 - 0.9)
    out.append(beam("pt_beacon_arm", (sc[0] + 2.6, sc[1], z1 - 1.4), (sc[0] + 3.9, sc[1], z1 - 1.4), 0.3, 0.25, "steel_dk"))
    out.append(K.cyl("pt_beacon_s", bq[:2], 0.36, z1 - 1.5, z1 - 1.15, "steel_dk", 8))
    out.append(K.ball("pt_beacon", bq, 0.42, "red", 8))
    anchors.append(("fx_beacon_1", bq, 0.4))
    la = 20.0
    BC.ladder(out, "tank_ladder", [polar(tk, P["tank_r"] + 1.2, la - 6.5, 0.15), polar(tk, P["tank_r"] + 1.2, la - 6.5, th + 1.7)],
              [polar(tk, P["tank_r"] + 1.2, la + 6.5, 0.15), polar(tk, P["tank_r"] + 1.2, la + 6.5, th + 1.7)])
    g = polar(tk, 3.6, 300.0)
    out.append(K.cyl("tank_gauge", g, 0.6, th + 1.0, th + 2.2, "door_fr", 8))
    out.append(K.cyl("tank_gauge_glass", g, 0.45, th + 2.2, th + 2.28, "glass", 8))
    pa, pb, pc = polar(tk, P["tank_r"] + 0.8, 40.0, 3.0), (29.6, 36.6, 3.0), (36.6, 40.4, 3.0)
    BC.flanged_pipe(out, "tank_pipe", [pa, pb, pc], 0.9, "hk_brass", flange="copper_dk")
    v = (pa[0] + (pb[0] - pa[0]) * 0.55, pa[1] + (pb[1] - pa[1]) * 0.55)
    out.append(K.cyl("tank_valve", v, 1.35, 1.7, 4.4, "steel_dk", 10))
    BC.handwheel(out, "tank_valve_w", v, 5.4, 1.15)
    main.extend(keep(out, "tank"))


# ------------------------------------------------------------------------------------------------
# The free north-east corner: the pump bunker


def bunker(main, moving, anchors):
    out = []
    x0, x1, y0, y1 = 30.6, 47.4, 33.6, 47.4
    HC.slab(out, "slab", x0, x1, y0, y1)
    HC.hazard_edge(out, "slab_hz", x0 + 0.3, x1 - 0.3, y0, 0.3, 0.85)
    bx0, bx1, by0, by1, bz = 36.8, 46.6, 36.6, 46.6, 8.6
    out.append(K.box("bunker", bx0, bx1, by0, by1, 0.9, bz, "h_bunker", 0.25, 0.95))
    out.append(K.box("bunker_cap", bx0 - 0.2, bx1 + 0.2, by0 - 0.2, by1 + 0.2, bz, bz + 0.7, "h_bunker_dk", 0.1))
    for k, (x, y) in enumerate(((bx0, by0), (bx1, by0), (bx0, by1), (bx1, by1))):      # corner straps
        out.append(K.box(f"bunker_strap{k}", x - 0.45, x + 0.45, y - 0.45, y + 0.45, 0.9, bz + 0.4, "h_strap", 0.08))
    for k, z in enumerate((3.0, 6.2)):                    # a riveted band round the walls
        out.append(K.box(f"bunker_band{k}", bx0 - 0.15, bx1 + 0.15, by0 - 0.15, by1 + 0.15, z, z + 0.55, "h_strap"))
    # the armoured door in a porch on the south face, the unit number beside it
    out.append(K.box("porch", 38.4, 42.6, by0 - 2.0, by0 + 0.2, 0.9, 7.3, "h_bunker_dk", 0.15))
    out.append(K.box("porch_roof", 38.1, 42.9, by0 - 2.3, by0 + 0.2, 7.3, 7.8, "h_strap"))
    lamp = BC.door(out, "bk_door", (40.5, by0 - 2.0), -90.0, 0.9, 2.4, 4.9)
    anchors.append(("fx_light_2", lamp, 0.6))
    HC.number(out, "bk_num", HC.Flat((44.6, by0), 0.0, -90.0, 6.4), "02", lift=0.12)
    BC.warning_plate(out, "bk_warn", (44.0, by0), -90.0, 2.0, 1.2)
    # the roof: a railing on three sides, a ladder up the west face, a dark dome with a brass ring and a red lamp
    zr = bz + 0.7
    BC.railing(out, "bk_rail", [(bx0 + 0.4, by1 - 0.4, zr), (bx1 - 0.4, by1 - 0.4, zr), (bx1 - 0.4, by0 + 0.4, zr), (bx0 + 3.5, by0 + 0.4, zr)], 2.0)
    HC.wall_ladder(out, PROBE_BUNKER(out), "bk_ladder", (bx0, 44.4), 180.0, 0.9, zr, grab_in=1.2)
    dc = (bx1 - 1.9, by1 - 1.9)
    out.append(K.cyl("bk_dome_ring", dc, 1.3, zr, zr + 0.5, "hk_brass", 14))
    out.append(K.dome("bk_dome", dc, 1.15, zr + 0.4, 1.1, "hk_shell", 14))
    out.append(K.ball("bk_dome_lamp", (dc[0], dc[1], zr + 1.7), 0.36, "red", 8))
    # the big extractor fan in a round cowl on the roof (the moving part seen at the default zoom)
    HC.fan(out, moving, anchors, "bk_fan", (40.6, 41.2), zr + 0.1, "fan_2", 2, keep, r=2.6, base_r=3.3, cowl="hk_shell", base="h_strap")
    # a lamp post at the front corner, oil drums
    HC.lamp_post(out, anchors, "post", (32.0, 35.2), 0.9, 7.6, "fx_light_3")
    HC.barrel(out, "slab_barrel0", (32.6, 45.4), "barrel", 0.9)
    HC.barrel(out, "slab_barrel1", (34.9, 46.0), "rust", 0.9)
    HC.barrel(out, "slab_barrel2", (33.4, 43.1), "barrel", 0.9)
    main.extend(keep(out, "bunker"))


def PROBE_BUNKER(parts):
    """A probe on the bunker's own walls (its ladder snaps to them)."""
    return HC.Probe([o for o in parts if o.name.startswith("bunker")])


def pad(main, moving, anchors):
    out = []
    HC.pad_studs(out, P["pad_c"], P["pad_h"])
    main.extend(out)


# ------------------------------------------------------------------------------------------------

FLUE_TOP = None


def flue_tops():
    return [(P["d1"][0], P["d1"][1], P["stack_w"]), (P["d2"][0], P["d2"][1], P["stack_e"]), (P["tank"][0] + 0.6, P["tank"][1], P["stack_t"])]


REVIEW = dict(dist=9.5, target=(0.0, 0.3, 0.5),
              closeups=[("closeup_drums", -70, 30, 5.2, 70, (-0.5, -0.2, 0.5)), ("closeup_pad", -50, 34, 5.0, 70, (0.75, 0.6, 0.35)),
                        ("closeup_game", -90, 45, 8.0, 60, (0.0, 0.3, 0.5))])
PREVIEW_VIEWS = ((-70, 30, 5.2, (-0.5, -0.2, 0.5)), (-50, 34, 5.0, (0.75, 0.6, 0.35)), (-90, 45, 8.0, (0.0, 0.3, 0.5)),
                 (-120, 30, 4.0, (-0.6, -0.6, 0.3)), (-60, 35, 3.5, (1.2, 1.2, 0.3)))

BC.setup(KEY, [("the approved model", approved), ("west drum", west_drum), ("east drum", east_drum), ("bridge", bridge),
               ("yard", yard), ("tank", tank), ("bunker", bunker), ("pad studs", pad)],
         col=COL, spec=SPEC, uv_scale=UV_SCALE, kind=KIND, wear=WEAR, grime_w=GRIME_W, NODES=NODES, ANCHOR_DOC=ANCHOR_DOC,
         FLUE_TOP=flue_tops(), SHELL_MATS=(), SHELL_STREAKS=None, MAT_GRIME=MAT_GRIME, SURFACE_EXTRA=SPICE,
         STAIN=STAIN, RUNOFF=RUNOFF, LOW=LOW, CAVITY=CAVITY, REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=9.5)

# the owner (2026-11-19, on the Atreides refinery v2): "we need to add dirt for sure" - the same level here
BC.WEATHERING, BC.MOTTLE = 1.6, 1.8

if __name__ == "__main__":
    BC.main()
