"""Reimagined Atreides repair pad, redesign v2 - the wind trap recipe (docs/3d-models.md "Silos, outposts and the
repair pad v2"): the round-2 Reimagined model (its generator + the detail pass of reimagined_build, the same triangles), EXACTLY as it is, plus small human-scale detail, real materials and lived-in dirt.

    blender -b --factory-startup --python tools/models/reimagined_repair_pad_v2.py -- --out DIR [--work DIR] [--lod 0.36]
        [--no-bake] [--bake-size 2048] [--weathering 1.6] [--mottle 1.8] [--preview DIR] [--tris]
    install: tools/models/wind_trap_check/install.sh DIR artpacks/models-reimagined REPAIR_PAD   (+ OUT/variants/ if any)

Everything is in ORIGINAL SPRITE PIXELS (1 px = 1/32 tile; x east, y north of the model's origin, z up).
Nothing is copied from the original art.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import building_common as BC  # noqa: E402  (first: the fittings' palette, the surface pass)
import factory_v2_common as FC  # noqa: E402
import ho_common as HC  # noqa: E402
import atreides_repair_pad as M  # noqa: E402  (the approved model)

K, PX = BC.K, BC.PX
beam, tube, obox, polar = BC.beam, BC.tube, BC.obox, BC.polar
P = M.P
KEY = "REPAIR_PAD"
HOUSE = "ATREIDES"
FIT_S = -5.1                                        # Graphics: 3D shows the model this many px south (fitToFootprint)
KEEP = FC.FootKeep([("on the pad's deck", [polar(M.P["c"], 41.0, 11.25 * k) for k in range(32)], M.P["floor"] + 0.05)])
A = FC.Approved(M, KEEP, expect=9044, skip=("glow",), over=dict(rails=False, antenna=False, pipes=0))
REST = None
POSES = ()
POSE_SPEC = None


def keep(objs, label, origin=(0.0, 0.0, 0.0)):
    return KEEP(objs, label, origin)


# ------------------------------------------------------------------------------------------------
# The pad: hazard stripes on the rim between the balls, the weather mast beside the north ball, a control kiosk
# outside the rim to the north-east


def pad_fittings(main, moving, anchors):
    out = []
    pr = A.probe
    c, r = P["c"], P["r"]
    zr = pr.top(*polar(c, r + 0.9, 90.0 + 45.0))
    for arm, a0 in enumerate((22.0, 112.0, 200.0, 292.0)):
        for k in range(6):
            a, b = a0 + 3.0 * k, a0 + 3.0 * k + 2.4
            if any(abs(((x - y + 180.0) % 360.0) - 180.0) < 7.0 for x in (a, b) for y in (P["ball_w"], P["ball_e"] % 360.0, P["ball_s"], 82.0)):
                continue
            q0, q1 = polar(c, r + 0.9, a), polar(c, r + 0.9, b)
            z = max(pr.top(*q0), pr.top(*q1))
            out.append(K.arc(f"hz{arm}_{k}", c, r + 0.25, r + 1.55, a, b, z - 0.02, z + 0.08, "hz_y" if k % 2 else "hz_k", 3))
    mp = polar(c, r + 4.4, 72.0)                       # beside the north ball's drum, on the ground outside the rim
    HC.weather_mast(out, moving, anchors, (mp[0], mp[1], pr.top(*mp)), pr.top(*mp) + 13.0, BC.unit(0.0))
    kc = polar(c, r + 6.2, 52.0)
    out.append(obox("kiosk", kc, 52.0, 1.6, 1.4, 0.0, 4.2, "skirt", 0.2))
    out.append(obox("kiosk_roof", kc, 52.0, 2.0, 1.8, 4.2, 4.7, "steel_dk", 0.1))
    out.append(obox("kiosk_panel", polar(c, r + 4.5, 52.0), 52.0, 0.12, 1.0, 1.6, 3.2, "glow_a"))
    out.extend(K.lamp("kiosk_lamp", (*polar(c, r + 4.6, 58.0), 4.0), 0.4))
    anchors.append(("fx_light_0", (*polar(c, r + 4.6, 58.0), 4.2), 0.5))
    main.extend(keep(out, "pad"))


# ------------------------------------------------------------------------------------------------

PREVIEW_VIEWS = ((-60, 30, 3.0, (0.0, 0.0, 0.25)), (-120, 30, 3.0, (-0.2, 0.2, 0.25)), (-90, 85, 3.2, (0.0, 0.2, 0.2)),
                 (30, 30, 3.0, (0.2, 0.4, 0.25)), (130, 30, 3.0, (-0.2, 0.5, 0.25)))
REVIEW = dict(dist=5.0, target=(0.0, 0.2, 0.3),
              closeups=[("closeup_front", -70, 28, 3.0, 70, (0.0, 0.0, 0.25)), ("closeup_flank", -125, 26, 3.0, 70, (-0.3, 0.2, 0.25)),
                        ("closeup_game", -90, 50, 4.0, 60, (0.0, 0.2, 0.25))])
NODES = dict(main="everything that does not move", vane="the wind vane beside the north ball", anemometer="its cup anemometer")
ANCHOR_DOC = dict(fx_light_0="the kiosk's lamp", fx_beacon_0="the mast's beacon")

FC.setup(KEY, [("the approved model", A), ("pad", pad_fittings)], house=HOUSE,
         # the deck is one big upward floor: the Atreides rows' dust film / top dust turned it pale beside the round-2
         # pad (first build) - low here, the dirt is stains, grime and the floor's own oil
         #          mottle film  soft  cavity wear chips grime streak dust  sand
         wear=dict(paint=(0.100, 0.08, 0.36, 0.60, 0.30, 0.15, 0.30, 0.20, 0.06, 0.18),
                   steel=(0.090, 0.04, 0.35, 0.60, 0.45, 0.00, 0.28, 0.14, 0.04, 0.15)),
         # the deck's seams and sockets stay crisp near-black lines (the approved look): no dust or grime on them
         kind=dict(recess="glass", seam="glass"),
         NODES=NODES, ANCHOR_DOC=ANCHOR_DOC, FLUE_TOP=None, SURFACE_EXTRA=FC.floor_stains(grit=FC.STYLES[HOUSE]["grit"]),
         REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=6.0, REST=REST, POSES=POSES, POSE_SPEC=POSE_SPEC)

if __name__ == "__main__":
    BC.main()
