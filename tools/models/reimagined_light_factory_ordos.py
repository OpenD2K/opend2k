"""Reimagined Ordos light factory, redesign v2 - the wind trap recipe in the Ordos dress (docs/3d-models.md "Harkonnen
and Ordos barracks, light factory, heavy factory v2"): the approved model EXACTLY as it is, plus small human-scale
detail, real materials and lived-in dirt.

    blender -b --factory-startup --python tools/models/reimagined_light_factory_ordos.py -- --out DIR [--work DIR] [--lod 0.36]
        [--no-bake] [--bake-size 2048] [--weathering 1.6] [--mottle 1.8] [--preview DIR] [--tris]
    install: tools/models/wind_trap_check/install.sh DIR artpacks/models-reimagined ORDOS_LIGHT_FACTORY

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
import ordos_light_factory as M  # noqa: E402  (the approved model)

K, PX = BC.K, BC.PX
beam, tube, obox, polar = BC.beam, BC.tube, BC.obox, BC.polar
P = M.P
KEY = "ORDOS_LIGHT_FACTORY"
HOUSE = "ORDOS"
FIT_S = 10.0                                        # Graphics: 3D shows the model this many px south (fitToFootprint)
KEEP = FC.light_factory_keep(10.0, [])
A = FC.Approved(M, KEEP, expect_main=8516, prepare=None)
TOPS = []


def keep(objs, label, origin=(0.0, 0.0, 0.0)):
    return KEEP(objs, label, origin)


def floors(main, moving, anchors):
    """The exit floor under units (the base node's floor parts) joins the keep-outs."""
    for o in A.nodes["base"]:
        if o.name.startswith(("ramp", "sill", "floor")):                 # (each part's box, up to under the eaves)
            KEEP.zones.append(("on the exit floor", FC.rect(*FC.obj_box([o])), 1.6, 10.0))
            BC.log(f"exit floor {o.name} {[round(v, 1) for v in FC.obj_box([o])]}")


# ------------------------------------------------------------------------------------------------
# The canopy: a ladder over its gold west end and up its back towards the cabin


def canopy(main, moving, anchors):
    out = []
    pr = A.probe
    y = 40.0
    xs = [-46.4 + 2.0 * k for k in range(15)]
    top = [(x, pr.top(x, y)) for x in xs]
    x0 = -47.9
    prof = [(x0, 0.3), (x0 + 0.4, top[0][1] * 0.55), (top[0][0] - 0.3, top[0][1] + 0.45)] + [(x, z + 0.45) for x, z in top[1:]]
    BC.ladder(out, "canopy_ladder", [(x, y - 0.65, z) for x, z in prof], [(x, y + 0.65, z) for x, z in prof], rung=1.25)
    for k in range(3, len(prof), 3):
        x, z = prof[k]
        for s_ in (-1, 1):
            out.append(beam(f"canopy_ladder_ft{k}{s_}", (x, y + s_ * 0.65, z), (x, y + s_ * 0.65, z - 0.7), 0.2, 0.2, "rail"))
    main.extend(keep(out, "canopy"))


# ------------------------------------------------------------------------------------------------
# The cabin across the canopy: a cooling fan, the weather mast and a brass railing on its roof


def cabin(main, moving, anchors):
    out = []
    pr = A.probe
    c, ang, hl, hw = P["cabin"], P["cabin_ang"], P["cabin_hl"], P["cabin_hw"]
    u, n = BC.unit(ang), BC.unit(ang + 90.0)

    def at(t, s_):
        return (c[0] + u[0] * t + n[0] * s_, c[1] + u[1] * t + n[1] * s_)
    fp, zf = pr.spot([at(t, s_) for t in (-12.0, -9.0, 9.0, 12.0, -15.0, 15.0, -6.0, 6.0) for s_ in (-3.5, -3.0, -2.0, 3.5, 3.0, 2.0, 0.0)],
                     1.9, "cooling fan", tol=0.7)
    HC.fan(out, moving, anchors, "cabin_fan", fp, zf, "fan_0", 0, keep, r=1.3, cowl="o_kiosk", guard="door_fr", base="o_plinth",
           tip_mat="o_tip", foot=0.7)
    m, zm = pr.spot([at(t, s_) for t in (-17.0, -16.0, -18.0, 17.0, 16.0, -14.0, 14.0) for s_ in (2.5, -2.5, 3.5, -3.5, 0.0)], 0.8,
                    "weather mast", tol=0.5)
    HC.weather_mast(out, moving, anchors, (m[0], m[1], zm), zm + 8.0, u, fin="o_tip", mast="door_fr")
    zr = pr.top(*at(-4.0, -hw + 1.2))
    BC.railing(out, "cabin_rail", [(*at(-hl + 2.0, -hw + 0.7), zr), (*at(-6.0, -hw + 0.7), zr)], 1.8)
    BC.railing(out, "cabin_rail_b", [(*at(6.0, -hw + 0.7), zr), (*at(hl - 2.0, -hw + 0.7), zr)], 1.8)
    main.extend(keep(out, "cabin"))


# ------------------------------------------------------------------------------------------------
# South of the canopy's west end: teal drums, a crate, a brass lamp post


def yard(main, moving, anchors):
    out = []
    pr = A.probe
    for k, q in enumerate(((-42.0, -2.6), (-39.8, -3.4), (-41.2, -0.4))):
        HC.barrel(out, f"barrel{k}", q, "barrel", pr.top(*q))
    q = (-44.2, -2.2)
    HC.crate(out, "crate0", q, 10.0, 1.1, 1.0, 1.9, z0=pr.top(*q))
    q = (-36.6, -4.0)
    HC.lamp_post(out, anchors, "post", q, pr.top(*q), 6.4, "fx_light_0", material="door_fr")
    main.extend(keep(out, "yard"))


# ------------------------------------------------------------------------------------------------

PREVIEW_VIEWS = ((-60, 30, 4.0, (0.0, 0.3, 0.3)), (-120, 30, 4.0, (-0.3, 0.4, 0.3)), (-90, 85, 4.2, (0.0, 0.4, 0.2)),
                 (30, 30, 4.0, (0.3, 0.6, 0.3)), (130, 30, 4.0, (-0.3, 0.7, 0.3)))
REVIEW = dict(dist=6.5, target=(0.0, 0.3, 0.35),
              closeups=[("closeup_front", -70, 28, 4.0, 70, (0.0, 0.1, 0.3)), ("closeup_flank", -125, 26, 3.6, 70, (-0.5, 0.3, 0.3)),
                        ("closeup_game", -90, 50, 5.4, 60, (0.0, 0.3, 0.3))])
NODES = dict(main="everything that does not move", base="the sill and the rubble (drawn under units in 2D)",
             fan_0="the cooling fan on the cabin", vane="the wind vane on the cabin's mast", anemometer="its cup anemometer")
ANCHOR_DOC = dict(fx_light_0="the brass lamp post", fx_vent_0="the cooling fan", fx_beacon_0="the mast's beacon")

FC.setup(KEY, [("the approved model", A), ("exit floor", floors), ("canopy", canopy), ("cabin", cabin), ("yard", yard)], house=HOUSE,
         NODES=NODES, ANCHOR_DOC=ANCHOR_DOC, FLUE_TOP=TOPS, SURFACE_EXTRA=FC.floor_stains(grit=FC.STYLES[HOUSE]["grit"]),
         REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=6.0)

if __name__ == "__main__":
    BC.main()
