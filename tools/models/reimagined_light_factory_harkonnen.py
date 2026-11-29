"""Reimagined Harkonnen light factory, redesign v2 - the wind trap recipe in the Harkonnen dress (docs/3d-models.md "Harkonnen
and Ordos barracks, light factory, heavy factory v2"): the approved model EXACTLY as it is, plus small human-scale
detail, real materials and lived-in dirt.

    blender -b --factory-startup --python tools/models/reimagined_light_factory_harkonnen.py -- --out DIR [--work DIR] [--lod 0.36]
        [--no-bake] [--bake-size 2048] [--weathering 1.6] [--mottle 1.8] [--preview DIR] [--tris]
    install: tools/models/wind_trap_check/install.sh DIR artpacks/models-reimagined HARKONNEN_LIGHT_FACTORY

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
import atreides_light_factory  # noqa: E402,F401  (the FROZEN copy harkonnen_kit put first on the path: the H generator uses it)
import harkonnen_light_factory as M  # noqa: E402  (the approved model)

K, PX = BC.K, BC.PX
beam, tube, obox, polar = BC.beam, BC.tube, BC.obox, BC.polar
P = M.P
KEY = "HARKONNEN_LIGHT_FACTORY"
HOUSE = "HARKONNEN"
FIT_S = 12.5                                        # Graphics: 3D shows the model this many px south (fitToFootprint)
KEEP = FC.light_factory_keep(12.5, [])
A = FC.Approved(M, KEEP, expect_main=8424, prepare=None)
TOPS = []


def keep(objs, label, origin=(0.0, 0.0, 0.0)):
    return KEEP(objs, label, origin)


def floors(main, moving, anchors):
    """The exit floor under units (the base node's floor parts) joins the keep-outs."""
    for o in A.nodes["base"]:
        if o.name.startswith(("ramp", "sill", "floor")):                 # (each part's box, up to under the eaves)
            KEEP.zones.append(("on the exit floor", FC.rect(*FC.obj_box([o])), 1.6, 10.0))
            BC.log(f"exit floor {o.name} {[round(v, 1) for v in FC.obj_box([o])]}")


def spike(out, name, p, z0, h=1.8, r=0.42):
    out.append(K.cyl(name + "_s", p, r + 0.14, z0 - 0.05, z0 + 0.4, "hk_brass", 8))
    out.append(K.cyl(name, p, r, z0 + 0.4, z0 + 0.4 + h, "h_strap", 6, 0.05))


# ------------------------------------------------------------------------------------------------
# The arch and the ball tanks: the weather mast on the arch's crown, black spikes on the ball tanks


def arch(main, moving, anchors):
    out = []
    pr = A.probe
    m = atreides_light_factory.lerp2(*P["vb"], 0.42)
    a, b = (m[0] - 8.0, m[1] + 17.0), (m[0] + 3.0, m[1] - 9.0)
    c = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
    cands = [(c[0] + dx, c[1] + dy) for dx in (-1.0, 0.0, 1.0, -2.0, 2.0) for dy in (-1.0, 0.0, 1.0)]
    top = max(cands, key=lambda q: pr.top(*q))
    zt = pr.top(*top)
    HC.weather_mast(out, moving, anchors, (top[0], top[1], zt - 0.3), zt + 8.0, BC.unit(P["ang"] if "ang" in P else 0.0), fin="h_strap")
    for k, (q, r) in enumerate((((-35.0, 47.0), 4.6), ((-30.0, 38.0), 4.4), ((-40.0, 31.0), 4.2))):
        spike(out, f"ball_spike{k}", q, pr.top(*q) - 0.3, h=2.0, r=0.5)
    main.extend(keep(out, "arch"))


# ------------------------------------------------------------------------------------------------
# The dark hood behind: a door in its east side, an extractor on its crown; oil drums and a crate by the west edge,
# a lamp post at the north-east


def hood(main, moving, anchors):
    out = []
    pr = A.probe
    hc, hr = P["hood_c"], P["hood_r"]
    dp = polar(hc, hr, -10.0)
    lamp = HC.wall_door(out, pr, "hood_door", dp, -10.0, pr.top(*polar(hc, hr + 3.0, -10.0)), "h_bunker", w=2.4, h=4.4)
    anchors.append(("fx_light_0", lamp, 0.6))
    fp, zf = pr.spot([polar(hc, r, a) for r in (0.0, 2.0, 3.5, 5.0) for a in (90.0, 45.0, 135.0, 0.0, 180.0)], 2.2, "extractor", tol=0.6)
    HC.fan(out, moving, anchors, "hood_fan", fp, zf, "fan_0", 0, keep, r=1.5, cowl="hk_shell", base="h_strap", foot=0.6)
    for k, (q, mt) in enumerate((((-42.0, 4.0), "barrel"), ((-43.4, 6.4), "rust"), ((-41.0, 6.8), "barrel"))):
        HC.barrel(out, f"barrel{k}", q, mt, pr.top(*q))
    q = (-42.0, 9.6)
    HC.crate(out, "crate0", q, 80.0, 1.3, 1.0, 2.2, z0=pr.top(*q))
    q = (19.0, 46.0)
    HC.lamp_post(out, anchors, "post", q, pr.top(*q), 7.0, "fx_light_1")
    main.extend(keep(out, "hood"))


# ------------------------------------------------------------------------------------------------

PREVIEW_VIEWS = ((-60, 30, 4.0, (0.0, 0.3, 0.3)), (-120, 30, 4.0, (-0.3, 0.4, 0.3)), (-90, 85, 4.2, (0.0, 0.4, 0.2)),
                 (30, 30, 4.0, (0.3, 0.6, 0.3)), (130, 30, 4.0, (-0.3, 0.7, 0.3)))
REVIEW = dict(dist=6.5, target=(0.0, 0.3, 0.35),
              closeups=[("closeup_front", -70, 28, 4.0, 70, (0.0, 0.1, 0.3)), ("closeup_flank", -125, 26, 3.6, 70, (-0.5, 0.3, 0.3)),
                        ("closeup_game", -90, 50, 5.4, 60, (0.0, 0.3, 0.3))])
NODES = dict(main="everything that does not move", base="the exit floor and the ramp (drawn under units in 2D)",
             fan_0="the extractor on the dark hood", vane="the wind vane on the arch's mast", anemometer="its cup anemometer")
ANCHOR_DOC = dict(fx_light_0="over the hood's door", fx_light_1="the lamp post at the north-east", fx_vent_0="the extractor",
                  fx_beacon_0="the mast's beacon")

FC.setup(KEY, [("the approved model", A), ("exit floor", floors), ("arch", arch), ("hood", hood)], house=HOUSE,
         spec=dict(hk_plate=(0.15, 0.50, "paint")),
         # the dark plated base as dark as the main pack's: almost no top dust / blown sand on the steel kind (its podium
         # and terrace face up), and a darker foot grime than the Harkonnen pale-tan LOW
         #          mottle film  soft  cavity wear chips grime streak dust  sand
         wear=dict(steel=(0.090, 0.02, 0.35, 0.60, 0.45, 0.00, 0.28, 0.14, 0.02, 0.06)), LOW=(0.300, 0.255, 0.215),
         NODES=NODES, ANCHOR_DOC=ANCHOR_DOC, FLUE_TOP=TOPS, SURFACE_EXTRA=FC.floor_stains(grit=FC.STYLES[HOUSE]["grit"]),
         REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=6.0)

if __name__ == "__main__":
    BC.main()
