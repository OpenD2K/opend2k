"""Reimagined Ordos barracks, redesign v2 - the wind trap recipe in the Ordos dress (docs/3d-models.md "Harkonnen
and Ordos barracks, light factory, heavy factory v2"): the approved model EXACTLY as it is, plus small human-scale
detail, real materials and lived-in dirt.

    blender -b --factory-startup --python tools/models/reimagined_barracks_ordos.py -- --out DIR [--work DIR] [--lod 0.36]
        [--no-bake] [--bake-size 2048] [--weathering 1.6] [--mottle 1.8] [--preview DIR] [--tris]
    install: tools/models/wind_trap_check/install.sh DIR artpacks/models-reimagined ORDOS_BARRACKS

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
import ordos_barracks as M  # noqa: E402  (the approved model)

K, PX = BC.K, BC.PX
beam, tube, obox, polar = BC.beam, BC.tube, BC.obox, BC.polar
P = M.P
KEY = "ORDOS_BARRACKS"
HOUSE = "ORDOS"
FIT_S = 7.5                                        # Graphics: 3D shows the model this many px south (fitToFootprint)
KEEP = FC.barracks_keep(7.5)
A = FC.Approved(M, KEEP, expect_main=28250, prepare=lambda: M.BD.install(K, path=(0.760, 0.720, 0.640)))
TOPS = []


def keep(objs, label, origin=(0.0, 0.0, 0.0)):
    return KEEP(objs, label, origin)


# ------------------------------------------------------------------------------------------------
# The path's mouth: two brass lamp posts left and right of it; teal drums and crates east of it


def path_mouth(main, moving, anchors):
    out = []
    pr = A.probe
    for k, q in enumerate(((-0.8, -7.4), (14.8, -7.4))):
        HC.lamp_post(out, anchors, f"post{k}", q, pr.top(*q), 6.2, f"fx_light_{2 + k}", material="door_fr")
    for k, (q, mt) in enumerate((((23.4, -5.6), "barrel"), ((25.6, -4.4), "barrel"))):
        HC.barrel(out, f"barrel{k}", q, mt, pr.top(*q))
    q = (25.0, -7.0)
    HC.crate(out, "crate0", q, 12.0, 1.3, 1.0, 2.0, z0=pr.top(*q))
    main.extend(keep(out, "path mouth"))


# ------------------------------------------------------------------------------------------------
# The root mound: a teal door low on its west flank, a cooling fan in a brass ring on its flat top; a brass finial
# with a cyan lamp on the serpent's loop


def mound(main, moving, anchors):
    out = []
    pr = A.probe
    lamp = HC.wall_door(out, pr, "mound_door", (-22.6, -3.2), -135.0, pr.top(-26.4, -6.9), "o_plinth", w=2.4, h=4.4)
    anchors.append(("fx_light_4", lamp, 0.6))
    fp, zf = pr.spot([(x, y) for y in (-6.0, -5.5, -7.0) for x in (-9.0, -10.0, -8.0, -11.0)], 2.2, "cooling fan")
    HC.fan(out, moving, anchors, "mound_fan", fp, zf, "fan_0", 0, keep, r=1.5, cowl="o_kiosk", guard="door_fr", base="o_plinth",
           tip_mat="o_tip")
    xs = [(x, y) for x in (-8.0, -7.0, -9.0, -6.0, -10.0) for y in (29.0, 30.0, 28.0, 31.0)]
    top = max(xs, key=lambda q: pr.top(*q))
    zt = pr.top(*top)
    out.append(K.cyl("finial_foot", top, 0.9, zt - 0.4, zt + 0.4, "door_fr", 10))
    out.append(tube("finial", (top[0], top[1], zt), (top[0], top[1], zt + 3.2), 0.28, "door_fr", 8))
    out.append(K.cyl("finial_cup", top, 0.6, zt + 3.0, zt + 3.4, "door_fr", 10))
    out.append(K.ball("finial_lamp", (top[0], top[1], zt + 3.9), 0.6, "o_tip", 10))
    anchors.append(("fx_beacon_0", (top[0], top[1], zt + 3.9), 0.5))
    main.extend(keep(out, "mound"))


# ------------------------------------------------------------------------------------------------

PREVIEW_VIEWS = ((-60, 30, 4.0, (0.0, 0.3, 0.3)), (-120, 30, 4.0, (-0.3, 0.4, 0.3)), (-90, 85, 4.2, (0.0, 0.4, 0.2)),
                 (30, 30, 4.0, (0.3, 0.6, 0.3)), (130, 30, 4.0, (-0.3, 0.7, 0.3)))
REVIEW = dict(dist=6.5, target=(0.0, 0.3, 0.35),
              closeups=[("closeup_front", -70, 28, 4.0, 70, (0.0, 0.1, 0.3)), ("closeup_flank", -125, 26, 3.6, 70, (-0.5, 0.3, 0.3)),
                        ("closeup_game", -90, 50, 5.4, 60, (0.0, 0.3, 0.3))])
NODES = dict(main="everything that does not move", glow="the doorway's lights (not baked: real emission)",
             fan_0="the cooling fan on the root mound")
ANCHOR_DOC = dict(fx_light_0="the doorway's ceiling strip, unchanged", fx_light_2="..3: the brass lamp posts at the path's mouth",
                  fx_light_4="over the mound's door", fx_vent_0="the cooling fan", fx_beacon_0="the cyan lamp on the serpent's loop")

FC.setup(KEY, [("the approved model", A), ("path mouth", path_mouth), ("mound", mound)], house=HOUSE,
         NODES=NODES, ANCHOR_DOC=ANCHOR_DOC, FLUE_TOP=TOPS, SURFACE_EXTRA=FC.floor_stains(grit=FC.STYLES[HOUSE]["grit"]),
         REVIEW=REVIEW, PREVIEW_VIEWS=PREVIEW_VIEWS, PREVIEW_DIST=6.0)

if __name__ == "__main__":
    BC.main()
