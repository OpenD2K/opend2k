"""Reimagined star port (Ordos), redesign v2 - the wind trap recipe (docs/3d-models.md "Gun turrets and
star ports v2"): the approved model EXACTLY as it is, plus small human-scale detail, real materials and lived-in dirt.


    blender -b --factory-startup --python tools/models/reimagined_star_port_ordos.py -- --out DIR [--work DIR] [--lod 0.36]
        [--no-bake] [--bake-size 2048] [--weathering 1.6] [--mottle 1.8] [--preview DIR] [--tris]
    install: tools/models/wind_trap_check/install.sh DIR artpacks/models-reimagined ORDOS_STAR_PORT   (+ OUT/variants/ if any)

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
import ordos_star_port as M  # noqa: E402  (the approved model)

K, PX = BC.K, BC.PX
beam, tube, obox, polar = BC.beam, BC.tube, BC.obox, BC.polar
P = M.P
KEY = "ORDOS_STAR_PORT"
HOUSE = "ORDOS"

PIT_C, PIT_R = M.P["pad"], M.P["pad_r"] + 0.5                    # the pit / pad the frigate lands on (+0.5 px)
PIT_Z = M.P["pit"]
LADDER_AZ = 150.0
MAST_KW = dict(fin="o_tip", mast="door_fr")
KEEP = FC.FootKeep([("on the landing pit", [polar(PIT_C, PIT_R, 11.25 * k) for k in range(32)], PIT_Z + 0.05)])
def pit_drop(o):
    """A detail-pass part in the landing pit (the frigate's deck stays as the approved model has it)."""
    return any(math.hypot(v.co.x - PIT_C[0], v.co.y - PIT_C[1]) < PIT_R and v.co.z > PIT_Z + 0.05 for v in o.data.vertices)


A = FC.Approved(M, KEEP, drop=pit_drop, expect_main=17070)
REST, POSES, POSE_SPEC = None, (), None


def keep(objs, label, origin=(0.0, 0.0, 0.0)):
    return KEEP(objs, label, origin)


# ------------------------------------------------------------------------------------------------
# Round the pit: the weather mast on the wall's crest, a ladder from the ground up the wall's outer face, a railing
# along the crest, drums and crates outside the wall; nothing inside the pit (the frigate lands there)


def pit_fittings(main, moving, anchors):
    out = []
    pr = A.probe
    c, rp = PIT_C, PIT_R
    crest = []
    for a in range(0, 360, 6):                         # the wall's crest: the highest ring just outside the pit
        best = max(((rr, pr.top(*polar(c, rr, a))) for rr in [rp + 1.5 + 0.5 * k for k in range(20)]), key=lambda t: t[1])
        crest.append((a, best[0], best[1]))
    m = None
    for a_m, r_m, z_m in sorted(crest, key=lambda t: -t[2]):     # the highest crest spot that is level (wall, not a dome)
        try:
            m, zm = pr.spot([polar(c, r_m + dr, a_m) for dr in (0.0, -1.0, 1.0, -2.0)], 0.8, "weather mast", tol=0.3)
            break
        except SystemExit:
            continue
    if m is None:
        raise SystemExit("weather mast: no level spot on the crest")
    HC.weather_mast(out, moving, anchors, (m[0], m[1], zm), zm + 9.0, BC.unit(a_m + 90.0), **MAST_KW)
    seg = sorted([t for t in crest if abs(((t[0] - (a_m + 40.0) + 180.0) % 360.0) - 180.0) < 22.0], key=lambda t: t[0])
    if len(seg) > 2 and min(t[2] for t in seg) > 4.0:
        BC.railing(out, "crest_rail", [(*polar(c, t[1] - 0.3, t[0]), t[2]) for t in seg], 1.8)
    a_l = LADDER_AZ
    r_out = max(rr for rr in [rp + 1.5 + 0.5 * k for k in range(30)] if pr.top(*polar(c, rr, a_l)) > 1.0)
    zt = pr.top(*polar(c, r_out - 1.2, a_l))
    HC.round_ladder(out, "wall_ladder", c, a_l, [(r_out + 1.2, 0.2), (r_out + 1.0, zt - 0.3), (r_out - 0.4, zt + 1.2)], half_deg=1.4,
                    stand=[(r_out, r_out + 1.2, 2.0)])
    b = KEEP.bounds
    spots = []                                         # open ground just outside the wall near the ladder, inside the plan
    for da in (8.0, -8.0, 14.0, -14.0, 20.0, -20.0, 26.0, -26.0, 32.0, -32.0):
        for dr in (3.0, 5.0):
            q = polar(c, r_out + dr, a_l + da)
            if pr.top(*q) < 0.3 and b[0] + 2.0 <= q[0] <= b[1] - 2.0 and b[2] + 2.0 <= q[1] <= b[3] - 2.0 and                     all(math.hypot(q[0] - s_[0], q[1] - s_[1]) > 2.6 for s_ in spots):
                spots.append(q)
    for k, q in enumerate(spots[:3]):
        HC.barrel(out, f"barrel{k}", q, ("barrel", "rust", "barrel")[k], 0.0)
    if len(spots) > 3:
        HC.crate(out, "crate0", spots[3], a_l, 1.3, 1.1, 2.2)
    main.extend(keep(out, "pit"))


# ------------------------------------------------------------------------------------------------

PREVIEW_VIEWS = ((-60, 30, 4.0, (0.0, 0.0, 0.2)), (-120, 30, 4.0, (0.0, 0.1, 0.2)),
                 (-90, 85, 4.2, (0.0, 0.1, 0.2)), (30, 30, 4.0, (0.0, 0.2, 0.2)),
                 (130, 30, 4.0, (0.0, 0.3, 0.2)))
REVIEW = dict(dist=6.0, target=(0.0, 0.1, 0.25),
              closeups=[("closeup_front", -70, 28, 4.0, 70, (0.0, 0.0, 0.2)),
                        ("closeup_game", -90, 50, 5.0, 60, (0.0, 0.1, 0.2))])
NODES = dict(main="everything that does not move", vane="the wind vane on the wall's mast", anemometer="its cup anemometer")
ANCHOR_DOC = dict(fx_beacon_0="the mast's beacon")

FC.setup(KEY, [("the approved model", A), ("pit", pit_fittings)], house=HOUSE,
         # the landing pit stays near-black (the frigate's floor): the fine grit and the dark rows' top dust / sand
         # turned it pale brown-grey on the first build - its floor materials take little of the weathering
         MAT_GRIME=dict(FC.STYLES[HOUSE]["settings"]["MAT_GRIME"], burnt=0.15, recess=0.15, block_dk=0.3, grey_dk=0.25,
                        concrete_dk=0.3),
         #         mottle film  soft  cavity wear chips grime streak dust  sand
         wear=dict(dark=(0.040, 0.00, 0.10, 0.40, 0.00, 0.00, 0.00, 0.00, 0.03, 0.05)),
         kind=dict(grey_dk="dark", concrete_dk="dark"),
         NODES=NODES, ANCHOR_DOC=ANCHOR_DOC, FLUE_TOP=None, SURFACE_EXTRA=FC.floor_stains(grit=FC.STYLES[HOUSE]["grit"]),
         REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=6.0, REST=REST, POSES=POSES, POSE_SPEC=POSE_SPEC)

if __name__ == "__main__":
    BC.main()
