"""Reimagined Harkonnen spice silo, redesign v2 - the wind trap recipe (docs/3d-models.md "Silos, outposts and the
repair pad v2"): the main pack's model (its generator; the triangle count checked against the main pack glb) + the round-2 detail pass, EXACTLY as it is, plus small human-scale detail, real materials and lived-in dirt.

    blender -b --factory-startup --python tools/models/reimagined_silo_harkonnen.py -- --out DIR [--work DIR] [--lod 0.36]
        [--no-bake] [--bake-size 2048] [--weathering 1.6] [--mottle 1.8] [--preview DIR] [--tris]
    install: tools/models/wind_trap_check/install.sh DIR artpacks/models-reimagined HARKONNEN_SILO   (+ OUT/variants/ if any)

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
import atreides_silo  # noqa: E402,F401  (the FROZEN copy harkonnen_kit put first on the path: the H generator uses it)
import harkonnen_silo as M  # noqa: E402  (the approved model)

K, PX = BC.K, BC.PX
beam, tube, obox, polar = BC.beam, BC.tube, BC.obox, BC.polar
P = M.P
KEY = "HARKONNEN_SILO"
HOUSE = "HARKONNEN"
FIT_S = -6.6                                        # Graphics: 3D shows the model this many px south (fitToFootprint)
KEEP = FC.FootKeep()
A = FC.Approved(M, KEEP, expect_main=6498, skip=("glow", "fill"), over=dict(antenna=False, pipes=1))
lvl = getattr(M, "level", None) or M.A.level
REST = lvl(0.001)
POSES = [lvl(0.36), lvl(0.68), lvl(1.0)]
POSE_SPEC = dict(levels=[-1, 0, 1, 2])


def keep(objs, label, origin=(0.0, 0.0, 0.0)):
    return KEEP(objs, label, origin)

SILO_LADDER_AZ = 15.0
SPIKES = True

def spike(out, name, p, z0, h=1.6, r=0.38):
    out.append(K.cyl(name + "_s", p, r + 0.14, z0 - 0.05, z0 + 0.35, "hk_brass", 8))
    out.append(K.cyl(name, p, r, z0 + 0.35, z0 + 0.35 + h, "h_strap", 6, 0.05))


# ------------------------------------------------------------------------------------------------
# A ladder from the ring up a pier onto the dome; a red lamp on the crown (Harkonnen: black spikes on the eave)


def silo_fittings(main, moving, anchors):
    out = []
    pr = A.probe
    c, r = P["c"], P["r"]
    az = SILO_LADDER_AZ
    zr = pr.top(*polar(c, r + 1.5, az))
    zh = P["ring_h"]
    HC.round_ladder(out, "silo_ladder", c, az, [(r + 1.3, zr), (r + 1.3, zh + 0.3), (r + 0.4, zh + 1.6)], half_deg=2.6,
                    stand=[(r + 0.2, r + 1.3, zr + 1.6), (r + 0.2, r + 1.3, zh - 1.6)])
    zt = pr.top(*c)
    out.append(K.cyl("crown_lamp_s", c, 0.5, zt - 0.1, zt + 0.35, "steel_dk", 8))
    out.append(K.ball("crown_lamp", (c[0], c[1], zt + 0.75), 0.5, "red", 8))
    anchors.append(("fx_beacon_0", (c[0], c[1], zt + 0.75), 0.4))
    if SPIKES:
        for k, a in enumerate((60.0, 150.0, 240.0, 300.0)):
            q = polar(c, r - 0.2, a)
            spike(out, f"eave_spike{k}", q, pr.top(*q) - 0.2)
    main.extend(keep(out, "silo"))


# ------------------------------------------------------------------------------------------------

PREVIEW_VIEWS = ((-60, 30, 3.0, (0.0, 0.0, 0.25)), (-120, 30, 3.0, (-0.2, 0.2, 0.25)), (-90, 85, 3.2, (0.0, 0.2, 0.2)),
                 (30, 30, 3.0, (0.2, 0.4, 0.25)), (130, 30, 3.0, (-0.2, 0.5, 0.25)))
REVIEW = dict(dist=5.0, target=(0.0, 0.2, 0.3),
              closeups=[("closeup_front", -70, 28, 3.0, 70, (0.0, 0.0, 0.25)), ("closeup_flank", -125, 26, 3.0, 70, (-0.3, 0.2, 0.25)),
                        ("closeup_game", -90, 50, 4.0, 60, (0.0, 0.2, 0.25))])
NODES = dict(main="everything that does not move", fill="the spice behind the window (scaled by the fill-level poses)")
ANCHOR_DOC = dict(fx_beacon_0="the red lamp on the crown")

FC.setup(KEY, [("the approved model", A), ("silo", silo_fittings)], house=HOUSE,
         spec=dict(hk_plate=(0.15, 0.50, "paint")),
         NODES=NODES, ANCHOR_DOC=ANCHOR_DOC, FLUE_TOP=None, SURFACE_EXTRA=FC.floor_stains(grit=FC.STYLES[HOUSE]["grit"]),
         REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=4.0, REST=REST, POSES=POSES, POSE_SPEC=POSE_SPEC)

if __name__ == "__main__":
    BC.main()
