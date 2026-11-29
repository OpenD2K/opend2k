"""Reimagined Ordos outpost (radar), redesign v2 - the wind trap recipe (docs/3d-models.md "Silos, outposts and the
repair pad v2"): the main pack's model (its generator; the triangle count checked against the main pack glb) + the round-2 detail pass, EXACTLY as it is, plus small human-scale detail, real materials and lived-in dirt.

    blender -b --factory-startup --python tools/models/reimagined_outpost_ordos.py -- --out DIR [--work DIR] [--lod 0.36]
        [--no-bake] [--bake-size 2048] [--weathering 1.6] [--mottle 1.8] [--preview DIR] [--tris]
    install: tools/models/wind_trap_check/install.sh DIR artpacks/models-reimagined ORDOS_OUTPOST   (+ OUT/variants/ if any)

Everything is in ORIGINAL SPRITE PIXELS (1 px = 1/32 tile; x east, y north of the model's origin, z up).
Nothing is copied from the original art.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import building_common as BC  # noqa: E402  (first: the fittings' palette, the surface pass)
import ordos_kit as HK  # noqa: E402,F401  (the house palette on the shared material names)
import factory_v2_common as FC  # noqa: E402
import ho_common as HC  # noqa: E402
import ordos_outpost as M  # noqa: E402  (the approved model)

K, PX = BC.K, BC.PX
beam, tube, obox, polar = BC.beam, BC.tube, BC.obox, BC.polar
P = M.P
KEY = "ORDOS_OUTPOST"
HOUSE = "ORDOS"
FIT_S = 20.6                                        # Graphics: 3D shows the model this many px south (fitToFootprint)
KEEP = FC.FootKeep([("on the walkable row", FC.rect(-80.0, 80.0, -80.0, -16.0 + FIT_S), 0.45)])
A = FC.Approved(M, KEEP, expect_main=21000, skip=("glow",), over=None)
REST = None
POSES = [M.turn(360.0 * k / M.N) for k in range(1, M.N)]
POSE_SPEC = dict(anim_frames=[-1] + list(range(M.N - 1)))


def keep(objs, label, origin=(0.0, 0.0, 0.0)):
    return KEEP(objs, label, origin)


class Frame:
    def __init__(self, c, ang):
        self.c, self.u, self.n = c, BC.unit(ang), BC.unit(ang + 90.0)

    def at(self, t, s_, z=None):
        p = (self.c[0] + self.u[0] * t + self.n[0] * s_, self.c[1] + self.u[1] * t + self.n[1] * s_)
        return p if z is None else (p[0], p[1], z)


def ground(pr, cands, k, margin=2.2):
    """The first k candidates on open ground, off the walkable row and inside the plan."""
    b = KEEP.bounds
    got = []
    for q in cands:
        if pr.top(*q) > 0.3 or q[1] < -16.0 + FIT_S + margin:
            continue
        if not (b[0] + margin <= q[0] <= b[1] - margin and b[2] + margin <= q[1] <= b[3] - margin):
            continue
        if all(abs(q[0] - g[0]) + abs(q[1] - g[1]) > 2.4 for g in got):
            got.append(q)
        if len(got) == k:
            break
    return got


# ------------------------------------------------------------------------------------------------
# The court block: the weather mast on its west wall, a cooling fan and teal crates in its court, a brass lamp post


def outpost_fittings(main, moving, anchors):
    out = []
    pr = A.probe
    Fa = Frame(P["a"], P["ang"])
    hl, hw, wt = P["a_hl"], P["a_hw"], P["wall_t"]
    m, zm = pr.spot([Fa.at(-hl + wt / 2, s_) for s_ in (0.0, 3.0, -3.0, 6.0, -6.0, 9.0, -9.0, 12.0)], 0.8, "weather mast", tol=0.4)
    HC.weather_mast(out, moving, anchors, (m[0], m[1], zm), zm + 9.0, Fa.u, fin="o_tip", mast="door_fr")
    court = [Fa.at(t, s_) for t in (-12.0, -8.0, -4.0, 0.0, 4.0, 8.0, 12.0) for s_ in (-14.0, -10.0, -6.0, 6.0, 10.0, 14.0, 0.0)]
    fp, zf = pr.spot(court, 2.4, "cooling fan")
    HC.fan(out, moving, anchors, "court_fan", fp, zf, "fan_0", 0, keep, r=1.6, cowl="o_kiosk", guard="door_fr", base="o_plinth", tip_mat="o_tip")
    free = []
    for q in court:
        if abs(pr.top(*q) - zf) < 0.2 and math.hypot(q[0] - fp[0], q[1] - fp[1]) > 4.5:
            free.append(q)
    for k, q in enumerate(free[:2]):
        HC.crate(out, f"court_crate{k}", q, P["ang"] + 8.0 * k, 1.2, 1.0, 2.0, z0=pr.top(*q))
    if len(free) > 2:
        HC.lamp_post(out, anchors, "post", free[2], pr.top(*free[2]), 6.0, "fx_light_0", material="door_fr")
    main.extend(keep(out, "outpost"))


# ------------------------------------------------------------------------------------------------

PREVIEW_VIEWS = ((-60, 30, 3.0, (0.0, 0.0, 0.25)), (-120, 30, 3.0, (-0.2, 0.2, 0.25)), (-90, 85, 3.2, (0.0, 0.2, 0.2)),
                 (30, 30, 3.0, (0.2, 0.4, 0.25)), (130, 30, 3.0, (-0.2, 0.5, 0.25)))
REVIEW = dict(dist=5.0, target=(0.0, 0.2, 0.3),
              closeups=[("closeup_front", -70, 28, 3.0, 70, (0.0, 0.0, 0.25)), ("closeup_flank", -125, 26, 3.0, 70, (-0.3, 0.2, 0.25)),
                        ("closeup_game", -90, 50, 4.0, 60, (0.0, 0.2, 0.25))])
NODES = dict(main="everything that does not move", dish="the radar dish (turned by the poses)", fan_0="the cooling fan in the court", vane="the wind vane on the wall's mast", anemometer="its cup anemometer")
ANCHOR_DOC = dict(fx_light_0="the court's lamp post", fx_vent_0="the cooling fan", fx_beacon_0="the mast's beacon")

FC.setup(KEY, [("the approved model", A), ("outpost", outpost_fittings)], house=HOUSE,
         NODES=NODES, ANCHOR_DOC=ANCHOR_DOC, FLUE_TOP=None, SURFACE_EXTRA=FC.floor_stains(grit=FC.STYLES[HOUSE]["grit"]),
         REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=6.0, REST=REST, POSES=POSES, POSE_SPEC=POSE_SPEC)

if __name__ == "__main__":
    BC.main()
