"""Reimagined Harkonnen outpost (radar), redesign v2 - the wind trap recipe (docs/3d-models.md "Silos, outposts and the
repair pad v2"): the main pack's model (its generator; the triangle count checked against the main pack glb) + the round-2 detail pass, EXACTLY as it is, plus small human-scale detail, real materials and lived-in dirt.

    blender -b --factory-startup --python tools/models/reimagined_outpost_harkonnen.py -- --out DIR [--work DIR] [--lod 0.36]
        [--no-bake] [--bake-size 2048] [--weathering 1.6] [--mottle 1.8] [--preview DIR] [--tris]
    install: tools/models/wind_trap_check/install.sh DIR artpacks/models-reimagined HARKONNEN_OUTPOST   (+ OUT/variants/ if any)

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
import harkonnen_outpost as M  # noqa: E402  (the approved model)

K, PX = BC.K, BC.PX
beam, tube, obox, polar = BC.beam, BC.tube, BC.obox, BC.polar
P = M.P
KEY = "HARKONNEN_OUTPOST"
HOUSE = "HARKONNEN"
FIT_S = 20.3                                        # Graphics: 3D shows the model this many px south (fitToFootprint)
KEEP = FC.FootKeep([("on the walkable row", FC.rect(-80.0, 80.0, -80.0, -16.0 + FIT_S), 0.45)])
A = FC.Approved(M, KEEP, expect_main=18552, skip=("glow",), over=None)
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


def spike(out, name, p, z0, h=1.8, r=0.42):
    out.append(K.cyl(name + "_s", p, r + 0.14, z0 - 0.05, z0 + 0.4, "hk_brass", 8))
    out.append(K.cyl(name, p, r, z0 + 0.4, z0 + 0.4 + h, "h_strap", 6, 0.05))


# ------------------------------------------------------------------------------------------------
# The hall: the weather mast and an extractor on its roof, black spikes on the roof's corners, a ladder up its
# south-west face; oil drums and a crate on open ground


def outpost_fittings(main, moving, anchors):
    out = []
    pr = A.probe
    H = Frame(P["hall"], P["ang"])
    hl, hw = P["hall_hl"], P["hall_hw"]
    cands = [H.at(t, s_) for t in (-9.0, -6.0, -3.0, 0.0, 3.0, 6.0, 9.0) for s_ in (-9.0, -6.0, -3.0, 0.0, 3.0, 6.0, 9.0)]
    m, zm = pr.spot(cands, 0.8, "weather mast", tol=0.3)
    HC.weather_mast(out, moving, anchors, (m[0], m[1], zm), zm + 9.0, H.u, fin="h_strap")
    fp, zf = pr.spot([q for q in cands if math.hypot(q[0] - m[0], q[1] - m[1]) > 5.0], 2.4, "extractor")
    HC.fan(out, moving, anchors, "hall_fan", fp, zf, "fan_0", 0, keep, r=1.6, cowl="hk_shell", base="h_strap")
    for k, (t, s_) in enumerate(((-hl + 1.0, -hw + 1.0), (hl - 1.0, -hw + 1.0), (-hl + 1.0, hw - 1.0), (hl - 1.0, hw - 1.0))):
        q = H.at(t, s_)
        spike(out, f"hall_spike{k}", q, pr.top(*q))
    sw = H.at(-4.0, -hw)
    zg = pr.top(*H.at(-4.0, -hw - 3.0))
    HC.wall_ladder(out, pr, "hall_ladder", sw, P["ang"] - 90.0, zg + 0.1, pr.top(*H.at(-4.0, -hw + 2.0)), grab_in=1.4)
    spots = ground(pr, [(x, y) for y in (12.0, 16.0, 20.0, 8.0, 24.0, 28.0, 32.0) for x in (-40.0, -36.0, -32.0, -28.0, 36.0, 40.0, 32.0, 28.0)], 4)
    for k, q in enumerate(spots[:3]):
        HC.barrel(out, f"barrel{k}", q, "barrel" if k % 2 else "rust", 0.0)
    if len(spots) > 3:
        HC.crate(out, "crate0", spots[3], P["ang"], 1.3, 1.1, 2.2)
    main.extend(keep(out, "outpost"))


# ------------------------------------------------------------------------------------------------

PREVIEW_VIEWS = ((-60, 30, 3.0, (0.0, 0.0, 0.25)), (-120, 30, 3.0, (-0.2, 0.2, 0.25)), (-90, 85, 3.2, (0.0, 0.2, 0.2)),
                 (30, 30, 3.0, (0.2, 0.4, 0.25)), (130, 30, 3.0, (-0.2, 0.5, 0.25)))
REVIEW = dict(dist=5.0, target=(0.0, 0.2, 0.3),
              closeups=[("closeup_front", -70, 28, 3.0, 70, (0.0, 0.0, 0.25)), ("closeup_flank", -125, 26, 3.0, 70, (-0.3, 0.2, 0.25)),
                        ("closeup_game", -90, 50, 4.0, 60, (0.0, 0.2, 0.25))])
NODES = dict(main="everything that does not move", dish="the radar dish (turned by the poses)", fan_0="the extractor on the hall", vane="the wind vane on the hall's mast", anemometer="its cup anemometer")
ANCHOR_DOC = dict(fx_vent_0="the extractor", fx_beacon_0="the mast's beacon")

FC.setup(KEY, [("the approved model", A), ("outpost", outpost_fittings)], house=HOUSE,
         spec=dict(hk_plate=(0.15, 0.50, "paint")),
         NODES=NODES, ANCHOR_DOC=ANCHOR_DOC, FLUE_TOP=None, SURFACE_EXTRA=FC.floor_stains(grit=FC.STYLES[HOUSE]["grit"]),
         REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=6.0, REST=REST, POSES=POSES, POSE_SPEC=POSE_SPEC)

if __name__ == "__main__":
    BC.main()
