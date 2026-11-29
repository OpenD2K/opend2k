"""Reimagined Atreides outpost (radar), redesign v2 - the wind trap recipe (docs/3d-models.md "Silos, outposts and the
repair pad v2"): the round-2 Reimagined model (its generator + the detail pass of reimagined_build, the same triangles), EXACTLY as it is, plus small human-scale detail, real materials and lived-in dirt.

    blender -b --factory-startup --python tools/models/reimagined_outpost_v2.py -- --out DIR [--work DIR] [--lod 0.36]
        [--no-bake] [--bake-size 2048] [--weathering 1.6] [--mottle 1.8] [--preview DIR] [--tris]
    install: tools/models/wind_trap_check/install.sh DIR artpacks/models-reimagined ATREIDES_OUTPOST   (+ OUT/variants/ if any)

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
import atreides_outpost as M  # noqa: E402  (the approved model)

K, PX = BC.K, BC.PX
beam, tube, obox, polar = BC.beam, BC.tube, BC.obox, BC.polar
P = M.P
KEY = "ATREIDES_OUTPOST"
HOUSE = "ATREIDES"
FIT_S = 26.9                                        # Graphics: 3D shows the model this many px south (fitToFootprint)
KEEP = FC.FootKeep([("on the walkable row", FC.rect(-80.0, 80.0, -80.0, -16.0 + FIT_S), 0.45)])
A = FC.Approved(M, KEEP, expect=13778, skip=("glow",), over=None)
REST = None
POSES = [M.turn(360.0 * k / M.N) for k in range(1, M.N)]
POSE_SPEC = dict(anim_frames=[-1] + list(range(M.N - 1)))


def keep(objs, label, origin=(0.0, 0.0, 0.0)):
    return KEEP(objs, label, origin)

NUMBER = "01"
PIT_FLOOR = (21.0, 33.0)                            # a point on the pit court's floor (height grid)

# ------------------------------------------------------------------------------------------------
# The walled outpost: the weather mast on the west tower, a ladder down into the pit court with drums and crates,
# a railing along the north-east wall's inner edge, a door into the central block from the radar court, the number


def outpost_fittings(main, moving, anchors):
    out = []
    pr = A.probe
    c, ang, hl, hw, wall = P["c"], P["ang"], P["hl"], P["hw"], P["wall"]
    u, n = BC.unit(ang), BC.unit(ang + 90.0)

    def at(t, s_):
        return (c[0] + u[0] * t + n[0] * s_, c[1] + u[1] * t + n[1] * s_)
    m, zm = pr.spot([at(-hl + wall / 2, s_) for s_ in (4.0, 2.0, 6.0, 0.0, 8.0, -2.0, 10.0, -4.0)], 0.8, "weather mast", tol=0.4)
    HC.weather_mast(out, moving, anchors, (m[0], m[1], zm), zm + 9.0, u)
    pit = PIT_FLOOR                                   # (a point on the pit court's floor, from the height grid)
    zf = pr.top(*pit)
    lad = None
    for d_ in [k * 0.5 for k in range(4, 24)]:        # the court's wall towards -u: a ladder on its inner face
        q = (pit[0] - u[0] * d_, pit[1] - u[1] * d_)
        if pr.top(*q) > zf + 6.0:
            lad = q
            break
    if lad:
        HC.wall_ladder(out, pr, "pit_ladder", lad, ang, zf + 0.05, pr.top(lad[0] - u[0] * 1.5, lad[1] - u[1] * 1.5), grab_in=1.4, half=0.65)
    for k, (dt, ds, mt) in enumerate(((2.0, 2.5, "barrel"), (2.4, 0.3, "rust"), (4.2, 2.8, "barrel"))):
        q = (pit[0] + u[0] * dt + n[0] * ds, pit[1] + u[1] * dt + n[1] * ds)
        HC.barrel(out, f"pit_barrel{k}", q, mt, pr.top(*q))
    q = (pit[0] + u[0] * 3.0 - n[0] * 2.6, pit[1] + u[1] * 3.0 - n[1] * 2.6)
    HC.crate(out, "pit_crate", q, ang, 1.3, 1.1, 2.2, z0=pr.top(*q))
    zw = pr.top(*at(hl - wall / 2, 10.0))
    BC.railing(out, "wall_rail", [(*at(hl - wall + 0.6, 0.5), zw), (*at(hl - wall + 0.6, hw - wall - 2.0), zw)], 2.0)
    sw = at(-20.0, -hw)
    lift = pr.snap(sw, ang - 90.0, (10.0, 11.0, 12.0), 1.4) + 0.12
    HC.number(out, "wall_num", HC.Flat(sw, ang, ang - 90.0, 12.6), NUMBER, w=1.3, h=2.2, lift=lift)
    main.extend(keep(out, "outpost"))


# ------------------------------------------------------------------------------------------------

PREVIEW_VIEWS = ((-60, 30, 3.0, (0.0, 0.0, 0.25)), (-120, 30, 3.0, (-0.2, 0.2, 0.25)), (-90, 85, 3.2, (0.0, 0.2, 0.2)),
                 (30, 30, 3.0, (0.2, 0.4, 0.25)), (130, 30, 3.0, (-0.2, 0.5, 0.25)))
REVIEW = dict(dist=5.0, target=(0.0, 0.2, 0.3),
              closeups=[("closeup_front", -70, 28, 3.0, 70, (0.0, 0.0, 0.25)), ("closeup_flank", -125, 26, 3.0, 70, (-0.3, 0.2, 0.25)),
                        ("closeup_game", -90, 50, 4.0, 60, (0.0, 0.2, 0.25))])
NODES = dict(main="everything that does not move", dish="the radar dish (turned by the poses)", vane="the wind vane on the tower's mast", anemometer="its cup anemometer")
ANCHOR_DOC = dict(fx_light_0="over the radar court's door", fx_beacon_0="the mast's beacon")

FC.setup(KEY, [("the approved model", A), ("outpost", outpost_fittings)], house=HOUSE,
         NODES=NODES, ANCHOR_DOC=ANCHOR_DOC, FLUE_TOP=None, SURFACE_EXTRA=FC.floor_stains(grit=FC.STYLES[HOUSE]["grit"]),
         REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=6.0, REST=REST, POSES=POSES, POSE_SPEC=POSE_SPEC)

if __name__ == "__main__":
    BC.main()
