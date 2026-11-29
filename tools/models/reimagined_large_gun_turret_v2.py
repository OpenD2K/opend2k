"""Reimagined large gun (rocket) turret, redesign v2 - the wind trap recipe (docs/3d-models.md "Gun turrets and
star ports v2"): the approved model EXACTLY as it is, plus small human-scale detail, real materials and lived-in dirt.
The turret keys are shared by the three houses (one model, the house colour from the mask), as in the main pack.

    blender -b --factory-startup --python tools/models/reimagined_large_gun_turret_v2.py -- --out DIR [--work DIR] [--lod 0.36]
        [--no-bake] [--bake-size 2048] [--weathering 1.6] [--mottle 1.8] [--preview DIR] [--tris]
    install: tools/models/wind_trap_check/install.sh DIR artpacks/models-reimagined LARGE_GUN_TURRET   (+ OUT/variants/ if any)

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
import atreides_large_gun_turret as M  # noqa: E402  (the approved model)

K, PX = BC.K, BC.PX
beam, tube, obox, polar = BC.beam, BC.tube, BC.obox, BC.polar
P = M.P
KEY = "LARGE_GUN_TURRET"
HOUSE = "ATREIDES"

HEAD_R = 0.0                                          # the head's swing radius round the pivot (set from the turret node)
HEAD_Z = 99.0                                         # its underside
KEEP = FC.FootKeep()
A = FC.Approved(M, KEEP, expect=6818, over=dict(rails=False, antenna=False, pipes=0, hatches=0))
REST = K.link_pose("")                                # the wall stubs hidden; per wall-link frame the stubs shown
POSES = [K.link_pose(c) for c in K.LINK_POSES]
POSE_SPEC = dict(levels=[K.LINK_POSES.index(c) if c else -1 for c in K.LINK_FRAMES], turret_shadow=False)


def head_zone(main, moving, anchors):
    """The head's swing: nothing new within its radius round the pivot above the deck."""
    global HEAD_R, HEAD_Z
    t = A.nodes["turret"]
    piv = [o for o in moving if o[1] == "turret"][0][2]
    HEAD_R = max(math.hypot(v.co.x - piv[0], v.co.y - piv[1]) for o in t for v in o.data.vertices) + 0.6
    zd = min(v.co.z for o in t for v in o.data.vertices) - 0.3
    HEAD_Z = zd + 0.3
    KEEP.zones.append(("in the head's swing", [polar(piv[:2], HEAD_R, 11.25 * k) for k in range(32)], zd))
    BC.log(f"head swing r {HEAD_R:.1f} px above {zd:.1f} px")


def keep(objs, label, origin=(0.0, 0.0, 0.0)):
    return KEEP(objs, label, origin)


# ------------------------------------------------------------------------------------------------
# The pedestal: a ladder up its drum on the side away from the gun's usual line, an ammo box at its foot,
# a hazard band round the deck's rim, a small red lamp on the drum; nothing within the head's swing (HEAD_R round the
# pivot, above the deck - the head turns to aim)


def pedestal(main, moving, anchors):
    out = []
    pr = A.probe
    c, r0, r1, h = K.PEDESTAL["c"], K.PEDESTAL["r0"], K.PEDESTAL["r1"], K.PEDESTAL["h"]
    az = 235.0
    zt = pr.top(*polar(c, r1 - 0.6, az))
    zh = min(zt + 0.6, HEAD_Z - 0.4)                   # (the head turns just above the deck)
    HC.round_ladder(out, "ped_ladder", c, az, [(r0 + 1.4, 0.2), (r1 + 1.0, zt - 0.4), (r1 + 0.4, zh)], half_deg=5.0,
                    stand=[(r0 + 0.4, r0 + 1.4, 1.6)])
    q = polar(c, r0 + 1.6, 300.0)
    HC.crate(out, "ammo", q, 300.0 + 90.0, 1.2, 0.8, 1.3, z0=pr.top(*q), body="crate_dk", band="steel_dk")
    zl = HEAD_Z - 4.0                                   # a red lamp on the drum's face under the deck (the head sweeps the deck)
    rl = r0 - (r0 - r1) * zl / h
    lp = polar(c, rl + 0.6, 20.0)
    out.append(beam("drum_lamp_arm", polar(c, rl - 0.2, 20.0, zl), (lp[0], lp[1], zl), 0.3, 0.25, "steel_dk"))
    out.append(K.ball("drum_lamp", (lp[0], lp[1], zl + 0.2), 0.4, "red", 8))
    anchors.append(("fx_beacon_0", (lp[0], lp[1], zl + 0.2), 0.35))
    main.extend(keep(out, "pedestal"))


# ------------------------------------------------------------------------------------------------

PREVIEW_VIEWS = ((-60, 30, 2.2, (0.0, 0.0, 0.2)), (-120, 30, 2.2, (0.0, 0.1, 0.2)),
                 (-90, 85, 2.4, (0.0, 0.1, 0.2)), (30, 30, 2.2, (0.0, 0.2, 0.2)),
                 (130, 30, 2.2, (0.0, 0.3, 0.2)))
REVIEW = dict(dist=3.5, target=(0.0, 0.1, 0.25),
              closeups=[("closeup_front", -70, 28, 2.5, 70, (0.0, 0.0, 0.2)),
                        ("closeup_game", -90, 50, 3.0, 60, (0.0, 0.1, 0.2))])
NODES = dict(main="the pedestal", turret="the head (turned by the game to aim; origin = the pivot)", link_e="..link_w, link_s: the wall stubs (shown per wall-link frame: pose variants)")
ANCHOR_DOC = dict(fx_muzzle_0="the muzzle, on the turret node, unchanged", fx_beacon_0="the red lamp on the drum")

FC.setup(KEY, [("the approved model", A), ("head zone", head_zone), ("pedestal", pedestal)], house=HOUSE,
         NODES=NODES, ANCHOR_DOC=ANCHOR_DOC, FLUE_TOP=None, SURFACE_EXTRA=FC.floor_stains(grit=FC.STYLES[HOUSE]["grit"]),
         REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=3.0, REST=REST, POSES=POSES, POSE_SPEC=POSE_SPEC)

if __name__ == "__main__":
    BC.main()
