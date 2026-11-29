"""Reimagined Atreides heavy factory, redesign v2 - the wind trap recipe (docs/3d-models.md "Atreides barracks, light
factory, heavy factory v2"): the approved model EXACTLY as it is, plus human-scale detail, real materials and
lived-in dirt.

    blender -b --factory-startup --python tools/models/reimagined_heavy_factory_v2.py -- --out DIR [--work DIR] [--lod 0.36]
        [--no-bake] [--bake-size 2048] [--weathering 1.6] [--mottle 1.8] [--preview DIR] [--tris]
    install: tools/models/wind_trap_check/install.sh DIR artpacks/models-reimagined ATREIDES_HEAVY_FACTORY

Everything is in ORIGINAL SPRITE PIXELS (1 px = 1/32 tile; x east, y north of the footprint centre, z up).
Nothing is copied from the original art.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import building_common as BC  # noqa: E402
import factory_v2_common as FC  # noqa: E402
import ho_common as HC  # noqa: E402
import heavy_factory_kit as HF  # noqa: E402
import atreides_heavy_factory as H  # noqa: E402  (the approved model)

K, PX = BC.K, BC.PX
beam, tube, obox, polar = BC.beam, BC.tube, BC.obox, BC.polar
KEY = "ATREIDES_HEAVY_FACTORY"
P = HF.derive(H.P)                                   # the layout's numbers as the build has them (hall, bay)
CX = HF.Ctx(K, P, False, {})                         # its axes: R(t, s) / ts(x, y)

PROBE = None
# the cells (heavy_factory_kit docstring): a unit appears on exit point 1 and drives through the bay door, the
# forecourt and over the apron to exit point 2 - nothing new below the bay's ceiling along that line; the two top
# corner cells are free (another building may stand there: nothing above 2 px), the front row (y < -22.4) is walkable
KEEP = FC.FootKeep([("in the unit's way out", FC.corridor(HF.SPAWN, (-40.0, -14.4), 13.0), 0.6, P["bay_h"] + 0.6),
                    ("on a free cell", FC.rect(-80.0, P["free_w"][0], P["free_w"][1], 120.0), 2.0),
                    ("on a free cell", FC.rect(P["free_e"][0], 80.0, P["free_e"][1], 120.0), 2.0),
                    ("on the walkable row", FC.rect(-80.0, 80.0, -80.0, -22.4), 0.6)])
TOPS = []


def keep(objs, label, origin=(0.0, 0.0, 0.0)):
    return KEEP(objs, label, origin)


def approved(main, moving, anchors):
    global PROBE
    built = FC.approved(H, 18030)
    nodes = built["nodes"]
    PROBE = HC.Probe(nodes["base"] + nodes["main"])
    KEEP.bounds = HC.plan_bounds(nodes["base"] + nodes["main"])
    BC.log(f"plan bounds {[round(v, 1) for v in KEEP.bounds]}; hall {P['hall']}, bay {P['bay']}")
    main.extend(nodes["main"])
    moving.append((nodes["base"], "base", (0.0, 0.0, 0.0), "fixed"))
    moving.append((nodes["glow"], "glow", (0.0, 0.0, 0.0), "fixed"))
    anchors.extend(built["anchors"])
    TOPS[:] = [list(p) for (n, p, s) in built["anchors"] if n.startswith("fx_flue")]


# ------------------------------------------------------------------------------------------------
# The hall: a door from the terrace and a ladder up the south-east wall to the roof, the unit number, a railing
# along the roof's south-east edge, a roof extractor; the tower's weather mast; rungs and a lamp up the chimney


def hall(main, moving, anchors):
    out = []
    h0, h1, hs0, hs1 = P["hall"]
    ph, H = P["ph"], P["hall_h"]
    se = P["ang"]                                          # the south-east wall faces along +t
    lamp = HC.wall_door(out, PROBE, "hall_door", CX.R(h1, 8.0), se, ph, "wall", w=2.6, h=5.0)
    anchors.append(("fx_light_2", lamp, 0.6))
    zr = PROBE.top(*CX.R(h1 - 3.0, 12.0))
    HC.wall_ladder(out, PROBE, "hall_ladder", CX.R(h1, 12.2), se, ph + 0.1, zr, grab_in=1.4)
    for k, z in enumerate(range(int(ph + 7), int(zr) - 1, 3)):           # a safety cage round the upper part
        a, b = CX.R(h1 + 0.9, 12.2 - 1.0, z), CX.R(h1 + 0.9, 12.2 + 1.0, z)
        c, d = CX.R(h1 + 2.6, 12.2 - 1.0, z), CX.R(h1 + 2.6, 12.2 + 1.0, z)
        for i, (p0, p1) in enumerate(((a, c), (c, d), (d, b))):
            out.append(beam(f"hall_cage{k}_{i}", p0, p1, 0.16, 0.16, "rail"))
    for i, ss in enumerate((-1.0, 1.0)):
        out.append(beam(f"hall_cage_v{i}", CX.R(h1 + 2.6, 12.2 + ss, ph + 7), CX.R(h1 + 2.6, 12.2 + ss, zr - 0.5), 0.16, 0.16, "rail"))
    lift = PROBE.snap(CX.R(h1, 18.5), se, (31.0, 32.0, 33.0), 1.6) + 0.12
    HC.number(out, "hall_num", HC.Flat(CX.R(h1, 18.5), se + 90.0, se, 33.4), "03", w=1.3, h=2.2, lift=lift)
    BC.railing(out, "roof_rail", [CX.R(h1 - 1.0, hs0 + 2.0, zr), CX.R(h1 - 1.0, 10.0, zr)], 2.0)
    BC.railing(out, "roof_rail_b", [CX.R(h1 - 1.0, 14.5, zr), CX.R(h1 - 1.0, hs1 - 7.5, zr)], 2.0)
    fp, zf = PROBE.spot([(3.0, 21.0), (0.0, 21.0), (-3.0, 24.0), (0.0, 18.0), (-6.0, 27.0)], 2.6, "extractor")
    HC.fan(out, moving, anchors, "roof_fan", fp, zf, "fan_0", 0, keep, r=1.8, cowl="wall", base="steel_dk")
    tp = CX.R(h1 - 17.0, hs1 - 4.6)
    zt = PROBE.top(*tp)
    HC.weather_mast(out, moving, anchors, (tp[0], tp[1], zt - 0.3), zt + 7.5, BC.unit(P["ang"]))
    sp = CX.R(h1 - 9.0, hs1 - 2.6)
    HC.rungs(out, "stack_rung", sp, 1.5, -100.0, zr + 7.0, H + 18.0)
    bq = BC.polar(sp, 2.6, -40.0, H + 19.0)
    out.append(beam("stack_beacon_arm", BC.polar(sp, 1.5, -40.0, H + 18.6), (bq[0], bq[1], H + 18.6), 0.3, 0.25, "steel_dk"))
    out.append(K.cyl("stack_beacon_s", bq[:2], 0.36, H + 18.5, H + 18.85, "steel_dk", 8))
    out.append(K.ball("stack_beacon", bq, 0.42, "red", 8))
    anchors.append(("fx_beacon_1", bq, 0.4))
    main.extend(keep(out, "hall"))


# ------------------------------------------------------------------------------------------------
# The terrace (the podium's deck south-east of the hall): drums, crates, a lamp post


def terrace(main, moving, anchors):
    out = []
    ph = P["ph"]
    HC.barrel(out, "barrel0", (24.4, 2.6), "barrel", ph)
    HC.barrel(out, "barrel1", (26.4, 1.0), "rust", ph)
    HC.barrel(out, "barrel2", (22.6, 4.4), "barrel", ph)
    HC.crate(out, "crate0", (36.0, 21.0), -40.0, 1.4, 1.2, 2.4, z0=ph)
    HC.crate(out, "crate1", (35.6, 18.6), -28.0, 1.0, 0.9, 1.6, z0=ph)
    HC.lamp_post(out, anchors, "post", (34.6, 12.4), ph, 7.0, "fx_light_3")
    main.extend(keep(out, "terrace"))


# ------------------------------------------------------------------------------------------------

PREVIEW_VIEWS = ((-60, 30, 4.0, (0.0, 0.5, 0.45)), (-120, 30, 4.0, (-0.3, 0.6, 0.45)), (-90, 85, 4.2, (0.0, 0.7, 0.3)),
                 (30, 30, 4.0, (0.3, 0.9, 0.45)), (130, 30, 4.0, (-0.3, 1.0, 0.45)))
REVIEW = dict(dist=7.0, target=(0.0, 0.6, 0.5),
              closeups=[("closeup_front", -70, 28, 4.4, 70, (0.0, 0.4, 0.5)), ("closeup_flank", -20, 26, 4.0, 70, (0.6, 0.6, 0.5)),
                        ("closeup_game", -90, 50, 6.0, 60, (0.0, 0.6, 0.5))])

FC.setup(KEY, [("the approved model", approved), ("hall", hall), ("terrace", terrace)],
         NODES=dict(main="everything that does not move", base="garage floor, apron, the bay's inner walls (2D: under units)",
                    glow="the bay's lights and the lit windows (not baked: real emission)", fan_0="the roof extractor",
                    vane="the wind vane on the tower's mast", anemometer="the cup anemometer on the mast's arm"),
         ANCHOR_DOC=dict(fx_flue_0="the chimney's top, unchanged", fx_light_0="..1: the bay's ceiling strips, unchanged",
                         fx_light_2="over the terrace door", fx_light_3="the terrace's lamp post", fx_vent_0="the roof extractor",
                         fx_beacon_0="the tower mast's beacon", fx_beacon_1="the red lamp on the chimney"),
         FLUE_TOP=TOPS, SURFACE_EXTRA=FC.floor_stains(), REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=7.0)

if __name__ == "__main__":
    BC.main()
