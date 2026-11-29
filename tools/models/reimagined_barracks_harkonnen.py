"""Reimagined Harkonnen barracks, redesign v2 - the wind trap recipe in the Harkonnen dress (docs/3d-models.md "Harkonnen
and Ordos barracks, light factory, heavy factory v2"): the approved model EXACTLY as it is, plus small human-scale
detail, real materials and lived-in dirt.

    blender -b --factory-startup --python tools/models/reimagined_barracks_harkonnen.py -- --out DIR [--work DIR] [--lod 0.36]
        [--no-bake] [--bake-size 2048] [--weathering 1.6] [--mottle 1.8] [--preview DIR] [--tris]
    install: tools/models/wind_trap_check/install.sh DIR artpacks/models-reimagined HARKONNEN_BARRACKS

Everything is in ORIGINAL SPRITE PIXELS (1 px = 1/32 tile; x east, y north of the model's origin, z up).
Nothing is copied from the original art.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import building_common as BC  # noqa: E402  (first: the fittings' palette, the surface pass)
import harkonnen_kit as HK  # noqa: E402,F401  (the house palette on the shared material names)
import factory_v2_common as FC  # noqa: E402
import ho_common as HC  # noqa: E402
import harkonnen_barracks as M  # noqa: E402  (the approved model)

K, PX = BC.K, BC.PX
beam, tube, obox, polar = BC.beam, BC.tube, BC.obox, BC.polar
P = M.P
KEY = "HARKONNEN_BARRACKS"
HOUSE = "HARKONNEN"
FIT_S = 6.8                                        # Graphics: 3D shows the model this many px south (fitToFootprint)
KEEP = FC.barracks_keep(6.8)
A = FC.Approved(M, KEEP, expect_main=9594, prepare=lambda: M.BD.install(K, path=(0.740, 0.720, 0.680)))
TOPS = []


def keep(objs, label, origin=(0.0, 0.0, 0.0)):
    return KEEP(objs, label, origin)


class Frame:
    """A block's own axes: t along ang (deg), s to its left."""

    def __init__(self, c, ang):
        self.c, self.u, self.n = c, BC.unit(ang), BC.unit(ang + 90.0)

    def at(self, t, s, z=None):
        p = (self.c[0] + self.u[0] * t + self.n[0] * s, self.c[1] + self.u[1] * t + self.n[1] * s)
        return p if z is None else (p[0], p[1], z)


WING = Frame(P["wing"], -20.0)


def spike(out, name, p, z0, h=1.8, r=0.42):
    out.append(K.cyl(name + "_s", p, r + 0.14, z0 - 0.05, z0 + 0.4, "hk_brass", 8))
    out.append(K.cyl(name, p, r, z0 + 0.4, z0 + 0.4 + h, "h_strap", 6, 0.05))


# ------------------------------------------------------------------------------------------------
# The east wing: an armoured door, the unit number, a ladder up its east end, black spikes on its roof corners, an
# extractor and the weather mast on its roof


def wing(main, moving, anchors):
    out = []
    pr = A.probe
    sf = -110.0                                           # the wing's south face looks this way
    zp = pr.top(*WING.at(-3.0, -8.2))
    lamp = HC.wall_door(out, pr, "wing_door", WING.at(-3.4, -6.5), sf, zp, "h_bunker", w=2.4, h=4.6)
    anchors.append(("fx_light_2", lamp, 0.6))
    lift = pr.snap(WING.at(1.8, -6.5), sf, (5.0, 6.0, 7.0), 1.4) + 0.12
    HC.number(out, "wing_num", HC.Flat(WING.at(1.8, -6.5), sf + 90.0, sf, 7.4), "01", w=1.0, h=1.8, lift=lift)
    zr = pr.top(*WING.at(6.0, 0.0))
    zg = pr.top(*WING.at(6.6, -8.4))
    HC.wall_ladder(out, pr, "wing_ladder", WING.at(6.6, -6.5), sf, zg + 0.1, zr, grab_in=1.3, half=0.65)
    for k, (t, ss) in enumerate(((-8.3, -5.9), (8.3, -5.9), (-8.3, 5.9), (8.3, 5.9))):
        q = WING.at(t, ss)
        spike(out, f"wing_spike{k}", q, pr.top(*q))
    m, zm = pr.spot([WING.at(t, ss) for t in (6.0, 5.0, 4.0, -5.5, -6.0) for ss in (3.0, 2.0, 4.0, 1.0)], 0.8, "weather mast")
    HC.weather_mast(out, moving, anchors, (m[0], m[1], zm), zm + 10.0, WING.u, fin="h_strap")
    fp, zf = pr.spot([WING.at(t, ss) for t in (-4.0, -2.5, -5.0, 0.0, 1.0) for ss in (2.0, 1.0, 3.0, 0.0)], 2.3, "extractor")
    HC.fan(out, moving, anchors, "wing_fan", fp, zf, "fan_0", 0, keep, r=1.5, cowl="hk_shell", base="h_strap")
    main.extend(keep(out, "wing"))


# ------------------------------------------------------------------------------------------------
# The helmet and the chimney: black spikes on the brass brow, rungs and a red lamp up the chimney


def helmet(main, moving, anchors):
    out = []
    hc, hr, hz = P["head"], P["head_r"], P["head_z"]
    for k, a in enumerate((168.0, 190.0, 212.0, 234.0, 252.0)):
        q = polar(hc, hr + 0.5, a)
        spike(out, f"brow_spike{k}", q, hz + 1.1, h=2.2, r=0.5)
    sx, sy, sh = P["stack"]
    HC.rungs(out, "stack_rung", (sx, sy), 1.9, -100.0, 6.0, sh - 3.0)
    bq = polar((sx, sy), 3.2, -40.0, sh - 1.2)
    out.append(beam("stack_beacon_arm", polar((sx, sy), 1.9, -40.0, sh - 1.6), (bq[0], bq[1], sh - 1.6), 0.3, 0.25, "steel_dk"))
    out.append(K.cyl("stack_beacon_s", bq[:2], 0.36, sh - 1.7, sh - 1.35, "steel_dk", 8))
    out.append(K.ball("stack_beacon", bq, 0.42, "red", 8))
    anchors.append(("fx_beacon_1", bq, 0.4))
    main.extend(keep(out, "helmet"))


# ------------------------------------------------------------------------------------------------
# The plinth east of the gate: oil drums, a crate, a lamp post


def plinth(main, moving, anchors):
    out = []
    pr = A.probe
    for k, (q, mt) in enumerate((((15.6, 13.4), "barrel"), ((17.8, 12.6), "rust"), ((16.2, 11.0), "barrel"))):
        HC.barrel(out, f"barrel{k}", q, mt, pr.top(*q))
    q = (20.6, 14.6)
    HC.crate(out, "crate0", q, -20.0, 1.3, 1.1, 2.2, z0=pr.top(*q))
    q = (19.2, 8.8)
    HC.lamp_post(out, anchors, "post", q, pr.top(*q), 7.0, "fx_light_3")
    main.extend(keep(out, "plinth"))


# ------------------------------------------------------------------------------------------------

PREVIEW_VIEWS = ((-60, 30, 4.0, (0.0, 0.3, 0.3)), (-120, 30, 4.0, (-0.3, 0.4, 0.3)), (-90, 85, 4.2, (0.0, 0.4, 0.2)),
                 (30, 30, 4.0, (0.3, 0.6, 0.3)), (130, 30, 4.0, (-0.3, 0.7, 0.3)))
REVIEW = dict(dist=6.5, target=(0.0, 0.3, 0.35),
              closeups=[("closeup_front", -70, 28, 4.0, 70, (0.0, 0.1, 0.3)), ("closeup_flank", -125, 26, 3.6, 70, (-0.5, 0.3, 0.3)),
                        ("closeup_game", -90, 50, 5.4, 60, (0.0, 0.3, 0.3))])
NODES = dict(main="everything that does not move", glow="the doorway's lights (not baked: real emission)",
             fan_0="the extractor on the east wing's roof", vane="the wind vane on the wing's mast", anemometer="its cup anemometer")
ANCHOR_DOC = dict(fx_flue_0="the chimney's top, unchanged", fx_light_0="the doorway's ceiling strip, unchanged",
                  fx_light_2="over the wing's door", fx_light_3="the lamp post on the plinth", fx_vent_0="the extractor",
                  fx_beacon_0="the mast's beacon", fx_beacon_1="the red lamp on the chimney")

FC.setup(KEY, [("the approved model", A), ("wing", wing), ("helmet", helmet), ("plinth", plinth)], house=HOUSE,
         NODES=NODES, ANCHOR_DOC=ANCHOR_DOC, FLUE_TOP=[list(M.P['stack'])], SURFACE_EXTRA=FC.floor_stains(grit=FC.STYLES[HOUSE]["grit"]),
         REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=6.0)

if __name__ == "__main__":
    BC.main()
