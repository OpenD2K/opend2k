"""Reimagined Atreides light factory, redesign v2 - the wind trap recipe (docs/3d-models.md "Atreides barracks, light
factory, heavy factory v2"): the approved model EXACTLY as it is, plus human-scale detail, real materials and
lived-in dirt.

    blender -b --factory-startup --python tools/models/reimagined_light_factory_v2.py -- --out DIR [--work DIR] [--lod 0.36]
        [--no-bake] [--bake-size 2048] [--weathering 1.6] [--mottle 1.8] [--preview DIR] [--tris]
    install: tools/models/wind_trap_check/install.sh DIR artpacks/models-reimagined ATREIDES_LIGHT_FACTORY

Everything is in ORIGINAL SPRITE PIXELS (1 px = 1/32 tile; x east, y north of the footprint centre, z up).
Nothing is copied from the original art.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import building_common as BC  # noqa: E402
import factory_v2_common as FC  # noqa: E402
import ho_common as HC  # noqa: E402
import atreides_light_factory as L  # noqa: E402  (the approved model)

K, PX = BC.K, BC.PX
beam, tube, obox, polar = BC.beam, BC.tube, BC.obox, BC.polar
P = L.P
KEY = "ATREIDES_LIGHT_FACTORY"

PROBE = None
# Graphics: 3D shows the model 1.1 px west and 13.3 px south of its authored place (fitToFootprint), so the walkable
# front row (cells y < -16) is model y < -2.7; the dark exit floor under the east eave (the base node's ramp) stays clear
RAMP = [(20.0 + dx * math.cos(math.radians(38.0)) - dy * math.sin(math.radians(38.0)),
         19.0 + dx * math.sin(math.radians(38.0)) + dy * math.cos(math.radians(38.0))) for dx, dy in ((-12, -5), (12, -5), (12, 5), (-12, 5))]
KEEP = FC.FootKeep([("on the walkable row", FC.rect(-60.0, 60.0, -60.0, -2.7), 0.45), ("on the exit floor", RAMP, 1.6)])
TOPS = []


def keep(objs, label, origin=(0.0, 0.0, 0.0)):
    return KEEP(objs, label, origin)


def approved(main, moving, anchors):
    global PROBE
    built = FC.approved(L, 10866)
    nodes = built["nodes"]
    PROBE = HC.Probe(nodes["base"] + nodes["main"])
    KEEP.bounds = HC.plan_bounds(nodes["base"] + nodes["main"])
    BC.log(f"plan bounds {[round(v, 1) for v in KEEP.bounds]}")
    main.extend(nodes["main"])
    moving.append((nodes["base"], "base", (0.0, 0.0, 0.0), "fixed"))
    anchors.extend(built["anchors"])
    TOPS[:] = [list(p) for (n, p, s) in built["anchors"] if n.startswith("fx_flue")]


# ------------------------------------------------------------------------------------------------
# The roof: a roof ladder beside the middle rib from the west edge up to the crown


def roof(main, moving, anchors):
    out = []
    th = P["th"][2] - 0.75                                 # beside the rib between the middle and the south panel
    r1 = L.rout(th) - 1.0
    r0 = L.rin(th) + P["tc"] * (L.rout(th) - L.rin(th)) + 4.0      # just west of the crown
    n = 18
    half = 0.65 / (math.pi / 180.0)                        # (angle per px at r: 0.65 px / r rad)

    def side(s):
        return [L.roof_pt(th + s * half / (r1 + (r0 - r1) * k / n), r1 + (r0 - r1) * k / n, 0.45) for k in range(n + 1)]
    BC.ladder(out, "roof_ladder", side(-1), side(1), rung=1.25)
    for s in (-1, 1):                                     # feet: short posts down onto the panel every few px
        for k in range(0, n + 1, 4):
            r = r1 + (r0 - r1) * k / n
            a, b = L.roof_pt(th + s * half / r, r, 0.45), L.roof_pt(th + s * half / r, r, -0.2)
            out.append(beam(f"roof_ladder_ft{s}_{k}", a, b, 0.2, 0.2, "rail"))
    main.extend(keep(out, "roof"))


# ------------------------------------------------------------------------------------------------
# Behind the roof: a weather mast on the hood's tower, rungs and a lamp on the tall flue, the east block's door,
# drums and a lamp post in the open strip between the roof and the east block; drums by the west edge


def behind(main, moving, anchors):
    out = []
    hc = P["hood"]
    t = (hc[0] + 4.0, hc[1] + 7.0)
    zt = PROBE.top(*t)
    HC.weather_mast(out, moving, anchors, (t[0], t[1], zt - 0.3), zt + 8.0, BC.unit(10.0))
    f0 = P["flue0"]
    HC.rungs(out, "flue_rung", f0, 3.2, -125.0, 7.4, 12.6)
    bq = BC.polar(f0, 4.2, -60.0, 13.4)
    out.append(beam("flue_beacon_arm", BC.polar(f0, 3.4, -60.0, 13.0), (bq[0], bq[1], 13.0), 0.3, 0.25, "steel_dk"))
    out.append(K.cyl("flue_beacon_s", bq[:2], 0.36, 12.9, 13.25, "steel_dk", 8))
    out.append(K.ball("flue_beacon", bq, 0.42, "red", 8))
    anchors.append(("fx_beacon_1", bq, 0.4))
    lamp = HC.wall_door(out, PROBE, "eb_door", (25.5, 37.0), -80.0, 0.0, "skirt", w=2.4, h=4.6)
    anchors.append(("fx_light_0", lamp, 0.6))
    lift = PROBE.snap((31.0, 37.9), -80.0, (3.0, 4.0, 5.0), 1.4) + 0.12
    ux, uy = BC.unit(10.0)
    HC.number(out, "eb_num", HC.Flat((31.0, 37.9), 10.0, -80.0, 5.6), "02", w=1.0, h=1.8, lift=lift)
    HC.barrel(out, "barrel0", (33.4, 32.4), "barrel")
    HC.barrel(out, "barrel1", (31.2, 31.8), "rust")
    HC.crate(out, "crate0", (35.6, 33.6), 10.0, 1.2, 1.0, 2.0)
    HC.lamp_post(out, anchors, "post", (22.6, 33.0), 0.0, 7.0, "fx_light_1")
    HC.barrel(out, "barrel2", (-42.6, 6.0), "barrel")
    HC.barrel(out, "barrel3", (-42.8, 8.4), "barrel")
    HC.crate(out, "crate1", (-42.4, 11.4), 80.0, 1.3, 1.0, 2.2)
    main.extend(keep(out, "behind the roof"))


# ------------------------------------------------------------------------------------------------

PREVIEW_VIEWS = ((-60, 30, 3.8, (0.0, 0.1, 0.25)), (-120, 30, 3.8, (-0.4, 0.3, 0.25)), (-90, 85, 4.0, (0.0, 0.3, 0.2)),
                 (30, 30, 3.8, (0.4, 0.6, 0.25)), (130, 30, 3.8, (-0.4, 0.8, 0.25)))
REVIEW = dict(dist=6.5, target=(0.0, 0.3, 0.3),
              closeups=[("closeup_front", -70, 28, 4.0, 70, (0.0, 0.0, 0.3)), ("closeup_flank", -125, 26, 3.6, 70, (-0.7, 0.5, 0.3)),
                        ("closeup_game", -90, 50, 5.4, 60, (0.0, 0.3, 0.3))])

FC.setup(KEY, [("the approved model", approved), ("roof", roof), ("behind the roof", behind)],
         NODES=dict(main="everything that does not move", base="the exit floor and the boulders (drawn under units in 2D)",
                    vane="the wind vane on the hood tower's mast", anemometer="the cup anemometer on the mast's arm"),
         ANCHOR_DOC=dict(fx_flue_0="..1: the two white flues' tops, unchanged", fx_light_0="over the east block's door",
                         fx_light_1="the lamp post in the open strip", fx_beacon_0="the mast's beacon",
                         fx_beacon_1="the red lamp on the tall flue"),
         FLUE_TOP=TOPS, SURFACE_EXTRA=FC.floor_stains(), REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=6.0)

if __name__ == "__main__":
    BC.main()
